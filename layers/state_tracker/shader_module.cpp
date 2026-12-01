/* Copyright (c) 2021-2026 The Khronos Group Inc.
 * Copyright (c) 2025 Arm Limited.
 * Copyright (C) 2026 Qualcomm Technologies, Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "state_tracker/shader_module.h"
#include "containers/custom_containers.h"
#include "state_tracker/shader_instruction.h"

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <string>
#include <queue>

#include <vulkan/utility/vk_format_utils.h>
#include "layer_options.h"
#include "utils/assert_utils.h"
#include "utils/hash_util.h"
#include "utils/shader_utils.h"
#include "utils/descriptor_utils.h"
#include "generated/spirv_grammar_helper.h"
#include "generated/spirv_validation_helper.h"

#include <spirv/unified1/spirv.hpp>
#include <spirv/1.2/GLSL.std.450.h>
#include <spirv/unified1/NonSemanticShaderDebugInfo.h>
#include <vulkan/vulkan_core.h>
#include "error_message/spirv_logging.h"
#include "utils/math_utils.h"
#include "containers/container_utils.h"

namespace spirv {

void DecorationBase::Add(uint32_t decoration, uint32_t value) {
    switch (decoration) {
        case spv::DecorationLocation:
            location = value;
            break;
        case spv::DecorationPatch:
            flags |= patch_bit;
            break;
        case spv::DecorationBlock:
            flags |= block_bit;
            break;
        case spv::DecorationBufferBlock:
            flags |= buffer_block_bit;
            break;
        case spv::DecorationComponent:
            component = value;
            break;
        case spv::DecorationIndex:
            index = value;
            break;
        case spv::DecorationNonWritable:
            flags |= nonwritable_bit;
            break;
        case spv::DecorationBuiltIn:
            assert(built_in == kInvalidBuiltIn);  // being over written - not valid
            built_in = (spv::BuiltIn)value;
            break;
        case spv::DecorationNonReadable:
            flags |= nonreadable_bit;
            break;
        case spv::DecorationPerVertexKHR:  // VK_KHR_fragment_shader_barycentric
            flags |= per_vertex_bit;
            break;
        case spv::DecorationPassthroughNV:  // VK_NV_geometry_shader_passthrough
            flags |= passthrough_bit;
            break;
        case spv::DecorationAliased:
            flags |= aliased_bit;
            break;
        case spv::DecorationPerTaskNV:  // VK_NV_mesh_shader
            flags |= per_task_nv;
            break;
        case spv::DecorationPerPrimitiveEXT:  // VK_EXT_mesh_shader
            flags |= per_primitive_ext;
            break;
        case spv::DecorationFlat:
            flags |= flat_bit;
            break;
        case spv::DecorationNoPerspective:
            flags |= no_perspective_bit;
            break;
        case spv::DecorationOffset:
            offset = value;
            break;
        case spv::DecorationArrayStride:
            array_stride = value;
            break;
        default:
            break;
    }
}

void DecorationBase::AddId(uint32_t decoration, uint32_t id) {
    switch (decoration) {
        case spv::DecorationOffsetIdEXT:
            offset = id;
            is_offset_id = true;
            break;
        case spv::DecorationArrayStrideIdEXT:
            array_stride = id;
            is_array_stride_id = true;
            break;
        default:
            break;
    }
}

uint32_t DecorationBase::GetOffset(const Module& module_state, const CachedDescriptorSize& descriptor_sizes) const {
    if (!is_offset_id) {
        return offset;  // Offset
    }
    // Using OffsetIdEXT
    const spirv::Instruction* inst = module_state.FindDef(offset);
    return module_state.GetHeapUntypedSize(descriptor_sizes, *inst);
}

uint32_t DecorationBase::GetArrayStride(const Module& module_state, const CachedDescriptorSize& descriptor_sizes) const {
    if (!is_array_stride_id) {
        return array_stride;  // ArrayStride
    }
    // Using ArrayStrideIdEXT
    const spirv::Instruction* inst = module_state.FindDef(array_stride);
    return module_state.GetHeapUntypedSize(descriptor_sizes, *inst);
}

// Some decorations are only avaiable for variables, so can't be in OpMemberDecorate
void DecorationSet::Add(uint32_t decoration, uint32_t value) {
    switch (decoration) {
        case spv::DecorationDescriptorSet:
            flags |= descriptor_set_bit;
            set = value;
            break;
        case spv::DecorationBinding:
            flags |= binding_bit;
            binding = value;
            break;
        case spv::DecorationInputAttachmentIndex:
            flags |= input_attachment_bit;
            input_attachment_index_start = value;
            break;
        case spv::DecorationSample:
            flags |= sample_bit;
            break;
        default:
            DecorationBase::Add(decoration, value);
    }
}

bool DecorationSet::HasAnyBuiltIn() const {
    if (built_in != kInvalidBuiltIn) {
        return true;
    } else if (!member_decorations.empty()) {
        for (const auto& member : member_decorations) {
            if (member.second.built_in != kInvalidBuiltIn) {
                return true;
            }
        }
    }
    return false;
}

// Assumes is being called from a OpTypeStruct
bool DecorationSet::HasInMember(FlagBit flag_bit) const {
    for (const auto& decoration : member_decorations) {
        if (decoration.second.Has(flag_bit)) {
            return true;
        }
    }
    return false;
}

bool DecorationSet::AllMemberHave(FlagBit flag_bit) const {
    for (const auto& decoration : member_decorations) {
        if (!decoration.second.Has(flag_bit)) {
            return false;
        }
    }
    return true;
}

void ExecutionModeSet::Add(const Instruction& insn) {
    const uint32_t execution_mode = insn.Word(2);
    const uint32_t value = insn.Length() > 3u ? insn.Word(3) : 0u;
    switch (execution_mode) {
        case spv::ExecutionModeOutputPoints:  // Geometry / Mesh
            flags |= output_points_bit;
            break;
        case spv::ExecutionModeOutputLineStrip:  // Geometry
        case spv::ExecutionModeOutputLinesEXT:   // Mesh (alias ExecutionModeOutputLinesNV)
            flags |= output_lines_bit;
            break;
        case spv::ExecutionModeOutputTriangleStrip:  // Geometry
        case spv::ExecutionModeOutputTrianglesEXT:   // Mesh (alias ExecutionModeOutputTrianglesNV)
            flags |= output_triangle_bit;
            break;
        case spv::ExecutionModeInputPoints:  // Geometry
            flags |= geometry_input_points_bit;
            break;
        case spv::ExecutionModeInputLines:  // Geometry
            flags |= geometry_input_line_bit;
            break;
        case spv::ExecutionModeInputLinesAdjacency:  // Geometry
            flags |= geometry_input_line_adjacency_bit;
            break;
        case spv::ExecutionModeInputTrianglesAdjacency:  // Geometry
            flags |= geometry_input_triangle_adjacency_bit;
            break;
        case spv::ExecutionModePointMode:  // Tessellation
            flags |= point_mode_bit;
            break;
        case spv::ExecutionModeIsolines:  // Tessellation
            flags |= subdivision_iso_lines_bit;
            break;
        case spv::ExecutionModeTriangles:  // Tessellation and Geometry
            flags |= subdivision_triangle_bit;
            flags |= geometry_input_triangle_bit;
            break;
        case spv::ExecutionModeQuads:  // Tessellation
            flags |= subdivision_quad_bit;
            break;
        case spv::ExecutionModeSpacingEqual:  // Tessellation
            flags |= spacing_equal_bit;
            break;
        case spv::ExecutionModeSpacingFractionalEven:  // Tessellation
            flags |= spacing_fractional_even_bit;
            break;
        case spv::ExecutionModeSpacingFractionalOdd:  // Tessellation
            flags |= spacing_fractional_odd_bit;
            break;
        case spv::ExecutionModeVertexOrderCw:  // Tessellation
            flags |= vertex_order_cw_bit;
            break;
        case spv::ExecutionModeVertexOrderCcw:  // Tessellation
            flags |= vertex_order_ccw_bit;
            break;
        case spv::ExecutionModePostDepthCoverage:  // VK_EXT_post_depth_coverage
            flags |= post_depth_coverage_bit;
            break;
        case spv::ExecutionModeLocalSizeId:
            flags |= local_size_id_bit;
            // Store ID here, will use flag to know to pull then out
            local_size.x = insn.Word(3);
            local_size.y = insn.Word(4);
            local_size.z = insn.Word(5);
            break;
        case spv::ExecutionModeLocalSize:
            flags |= local_size_bit;
            local_size.x = insn.Word(3);
            local_size.y = insn.Word(4);
            local_size.z = insn.Word(5);
            break;
        case spv::ExecutionModeTileShadingRateQCOM:
            flags |= tile_shading_rate_bit;
            local_size.x = insn.Word(3);
            local_size.y = insn.Word(4);
            local_size.z = insn.Word(5);
            break;
        case spv::ExecutionModeOutputVertices:
            output_vertices = value;
            break;
        case spv::ExecutionModeOutputPrimitivesEXT:  // alias ExecutionModeOutputPrimitivesNV
            output_primitives = value;
            break;
        case spv::ExecutionModeXfb:  // TransformFeedback
            flags |= xfb_bit;
            break;
        case spv::ExecutionModeInvocations:
            invocations = value;
            break;
        case spv::ExecutionModeSignedZeroInfNanPreserve:  // VK_KHR_shader_float_controls
            if (value == 16) {
                flags |= signed_zero_inf_nan_preserve_width_16;
            } else if (value == 32) {
                flags |= signed_zero_inf_nan_preserve_width_32;
            } else if (value == 64) {
                flags |= signed_zero_inf_nan_preserve_width_64;
            }
            break;
        case spv::ExecutionModeDenormPreserve:  // VK_KHR_shader_float_controls
            if (value == 16) {
                flags |= denorm_preserve_width_16;
            } else if (value == 32) {
                flags |= denorm_preserve_width_32;
            } else if (value == 64) {
                flags |= denorm_preserve_width_64;
            }
            break;
        case spv::ExecutionModeDenormFlushToZero:  // VK_KHR_shader_float_controls
            if (value == 16) {
                flags |= denorm_flush_to_zero_width_16;
            } else if (value == 32) {
                flags |= denorm_flush_to_zero_width_32;
            } else if (value == 64) {
                flags |= denorm_flush_to_zero_width_64;
            }
            break;
        case spv::ExecutionModeRoundingModeRTE:  // VK_KHR_shader_float_controls
            if (value == 16) {
                flags |= rounding_mode_rte_width_16;
            } else if (value == 32) {
                flags |= rounding_mode_rte_width_32;
            } else if (value == 64) {
                flags |= rounding_mode_rte_width_64;
            }
            break;
        case spv::ExecutionModeRoundingModeRTZ:  // VK_KHR_shader_float_controls
            if (value == 16) {
                flags |= rounding_mode_rtz_width_16;
            } else if (value == 32) {
                flags |= rounding_mode_rtz_width_32;
            } else if (value == 64) {
                flags |= rounding_mode_rtz_width_64;
            }
            break;
        case spv::ExecutionModeFPFastMathDefault:  // VK_KHR_shader_float_controls2
            // This is to indicate the mode was used
            // Will look up the ID later as need the entire module parsed first
            flags |= fp_fast_math_default;
            break;
        case spv::ExecutionModeEarlyFragmentTests:
            flags |= early_fragment_test_bit;
            break;
        case spv::ExecutionModeSubgroupUniformControlFlowKHR:  // VK_KHR_shader_subgroup_uniform_control_flow
            flags |= subgroup_uniform_control_flow_bit;
            break;
        case spv::ExecutionModeDepthReplacing:
            flags |= depth_replacing_bit;
            break;
        case spv::ExecutionModeStencilRefReplacingEXT:
            flags |= stencil_ref_replacing_bit;
            break;
        case spv::ExecutionModeDerivativeGroupLinearKHR:
            flags |= derivative_group_linear;
            break;
        case spv::ExecutionModeDerivativeGroupQuadsKHR:
            flags |= derivative_group_quads;
            break;
        case spv::ExecutionModeShader64BitIndexingEXT:
            flags |= shader_64bit_indexing;
            break;
        case spv::ExecutionModeOpacityMicromapIdKHR:
            flags |= opacity_micromap_khr;
            break;
        default:
            break;
    }
}

uint32_t ExecutionModeSet::GetTessellationSubdivision() const {
    uint32_t tessellation_subdivision = kInvalidValue;
    if (Has(subdivision_iso_lines_bit)) {
        tessellation_subdivision = spv::ExecutionModeIsolines;
    } else if (Has(subdivision_triangle_bit)) {
        tessellation_subdivision = spv::ExecutionModeTriangles;
    } else if (Has(subdivision_quad_bit)) {
        tessellation_subdivision = spv::ExecutionModeQuads;
    }
    return tessellation_subdivision;
}

uint32_t ExecutionModeSet::GetTessellationOrientation() const {
    uint32_t tessellation_orientation = kInvalidValue;
    if (Has(vertex_order_cw_bit)) {
        tessellation_orientation = spv::ExecutionModeVertexOrderCw;
    } else if (Has(vertex_order_ccw_bit)) {
        tessellation_orientation = spv::ExecutionModeVertexOrderCcw;
    }
    return tessellation_orientation;
}

uint32_t ExecutionModeSet::GetTessellationSpacing() const {
    uint32_t tessellation_spacing = kInvalidValue;
    if (Has(spacing_equal_bit)) {
        tessellation_spacing = spv::ExecutionModeSpacingEqual;
    } else if (Has(spacing_fractional_even_bit)) {
        tessellation_spacing = spv::ExecutionModeSpacingFractionalEven;
    } else if (Has(spacing_fractional_odd_bit)) {
        tessellation_spacing = spv::ExecutionModeSpacingFractionalOdd;
    }
    return tessellation_spacing;
}

VkPrimitiveTopology ExecutionModeSet::GetTessellationEvalOutputTopology() const {
    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    if (Has(subdivision_iso_lines_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    } else if (Has(subdivision_quad_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    } else if (Has(subdivision_triangle_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
    return topology;
}

VkPrimitiveTopology ExecutionModeSet::GetGeometryInputTopology() const {
    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    if (Has(geometry_input_points_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    } else if (Has(geometry_input_line_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    } else if (Has(geometry_input_line_adjacency_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY;
    } else if (Has(geometry_input_triangle_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    } else if (Has(geometry_input_triangle_adjacency_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST_WITH_ADJACENCY;
    }
    return topology;
}

VkPrimitiveTopology ExecutionModeSet::GetGeometryMeshOutputTopology() const {
    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    if (Has(output_points_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    } else if (Has(output_lines_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    } else if (Has(output_triangle_bit)) {
        topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
    return topology;
}

// TODO: The set of interesting opcodes here was determined by eyeballing the SPIRV spec. It might be worth
// converting parts of this to be generated from the machine-readable spec instead.
static void FindPointersAndObjects(const Instruction& insn, vvl::unordered_set<uint32_t>& result) {
    switch (insn.Opcode()) {
        case spv::OpGraphInputARM:
            result.insert(insn.Word(2));  // ptr
            break;
        case spv::OpGraphConstantARM:
            result.insert(insn.Word(3));
            break;
        case spv::OpLoad:
            result.insert(insn.Word(3));  // ptr
            break;
        case spv::OpGraphSetOutputARM:
        case spv::OpStore:
            result.insert(insn.Word(1));  // ptr
            break;
        case spv::OpAccessChain:
        case spv::OpInBoundsAccessChain:
        case spv::OpPtrAccessChain:
        case spv::OpInBoundsPtrAccessChain:
            result.insert(insn.Word(3));  // base ptr
            break;
        case spv::OpUntypedAccessChainKHR:
        case spv::OpUntypedInBoundsAccessChainKHR:
        case spv::OpUntypedPtrAccessChainKHR:
        case spv::OpUntypedInBoundsPtrAccessChainKHR:
            result.insert(insn.Word(4));  // base ptr
            break;
        case spv::OpArrayLength:
            // This is not an access of memory, but counts as static usage of the variable
            result.insert(insn.Word(3));
            break;
        case spv::OpUntypedArrayLengthKHR:
            result.insert(insn.Word(4));  // ptr
            break;
        case spv::OpFunctionCall:
            for (uint32_t i = 3; i < insn.Length(); i++) {
                result.insert(insn.Word(i));  // fn itself, and all args
            }
            break;

        case spv::OpExtInst:
            for (uint32_t i = 5; i < insn.Length(); i++) {
                result.insert(insn.Word(i));  // Operands to ext inst
            }
            break;
        case spv::OpGraphEntryPointARM: {
            for (uint32_t i = 3; i < insn.Length(); i++) {
                result.insert(insn.Word(i));  // Operands to graph entrypoint
            }
            break;
        }
        default: {
            if (AtomicOperation(insn.Opcode())) {
                result.insert(insn.Operand(0));  // ptr
            } else {
                // Note: we only explore parts of the image which might actually contain ids we care about for the above analyses.
                //  - NOT the shader input/output interfaces.
                uint32_t image_access = OpcodeImageAccessPosition(insn.Opcode());
                if (image_access != 0) {
                    result.insert(insn.Word(image_access));  // Image or sampled image
                }
            }

            break;
        }
    }
}

// Mapping of < variable ID, AccessBit >
using VariableAccessMap = vvl::unordered_map<uint32_t, uint32_t>;
// <Image OpVariable Result ID, [StaticImageAccess, StaticImageAccess, etc] > - used for faster lookup
// Many StaticImageAccess can point to a single Image Variable
using StaticImageAccessMap = vvl::unordered_map<uint32_t, std::vector<std::shared_ptr<const StaticImageAccess>>>;
// < Variable ID, [ OpAccessChain ] >
// Allows for grouping the access chains by which variables they are actually accessing
using AccessChainVariableMap = vvl::unordered_map<uint32_t, std::vector<const Instruction*>>;
// Mapping of OpName instructions
using DebugNameMap = vvl::unordered_map<uint32_t, const Instruction*>;

// This is a way to pass a single struct along the various places that need all the information while parsing data.
// These are all data structures we build up on the stack, then release when done parsing the SPIR-V
struct ParsedInfo {
    std::vector<std::shared_ptr<StaticImageAccess>> image_accesses;
    StaticImageAccessMap image_access_map;

    VariableAccessMap variable_access_map;
    AccessChainVariableMap access_chain_map;
    DebugNameMap debug_name_map;

    std::vector<const Instruction*> debug_global_variables;

    bool has_graph_constant_arm = false;  // detects if any are found OpGraphConstantARM
    bool uses_tosa_1_0 = false;

    uint32_t total_entry_points = 0;
};

// Built-in can be both on the OpVariable or a inside a OpTypeStruct for Block built-in.
bool EntryPoint::IsBuiltInWritten(spv::BuiltIn built_in, const Module& module_state, const StageInterfaceVariable& variable,
                                  const ParsedInfo& parsed) {
    if (!variable.IsWrittenTo()) {
        return false;
    }
    if (built_in == variable.decorations.built_in) {
        return true;  // The built-in is on the Variable
    } else if (!variable.type_struct_info || variable.type_struct_info->decorations.member_decorations.empty()) {
        return false;
    }

    for (const auto& member : variable.type_struct_info->decorations.member_decorations) {
        if (built_in != member.second.built_in) {
            continue;
        }

        // We have confirmed the Block variable was written to, now need to confirm an access to.
        // Because Built-in can't both be the input and output at the same time, we can confirm all accesses are either all
        // loads or all stores.
        const auto it = parsed.access_chain_map.find(variable.id);
        if (it == parsed.access_chain_map.end()) {
            return false;
        }
        const uint32_t member_index = member.first;
        for (const auto access_chain_insn : it->second) {
            const uint32_t first_index_word = access_chain_insn->IsUntypedAccessChain() ? 5 : 4;
            if (access_chain_insn->Length() <= first_index_word) {
                continue;
            }

            // We know for sure any built-in inside a block are only 1-element deep so can just check the "Indexes 0" operand
            // Also no built-in we are dealing with are inside array-of-structs
            const Instruction* value_def = module_state.GetAnyConstantDef(access_chain_insn->Word(first_index_word));
            // Very very low chance using a spec constant to dynamically pick which built-in member of a struct to access
            if (value_def && value_def->Opcode() == spv::OpConstant) {
                const uint32_t value = value_def->GetConstantValue();
                if (value == member_index) {
                    return true;
                }
            }
        }
        break;
    }
    return false;
}

bool EntryPoint::HasBuiltIn(spv::BuiltIn built_in) const {
    for (const auto* variable : built_in_variables) {
        if (variable->decorations.built_in == built_in) {
            return true;
        }
        for (const spv::BuiltIn member_built_in : variable->built_in_block) {
            if (member_built_in == built_in) {
                return true;
            }
        }
    }
    return false;
}

std::string EntryPoint::Describe() const {
    std::stringstream ss;
    ss << "[";
    // For the common single shader, listing the name is not useful
    if (!only_entry_point) {
        ss << "EntryPoint \"" << name << "\", ";
    }

    if (is_data_graph) {
        ss << "DataGraph";
    } else {
        ss << string_VkShaderStageFlagBits(stage);
    }
    ss << ']';
    return ss.str().c_str();
}

EntryPoint::Accessible EntryPoint::GetAccessibleIds(const Module& module_state, EntryPoint& entrypoint) {
    Accessible accessible;

    const bool is_untyped = module_state.HasCapability(spv::CapabilityUntypedPointersKHR);

    vvl::unordered_set<uint32_t> seen_ids;

    // For some analyses, we need to know about all ids referenced by the static call tree of a particular entrypoint.
    // This is important for identifying the set of shader resources actually used by an entrypoint.
    vvl::unordered_set<uint32_t> worklist;

    if (entrypoint.entrypoint_insn.Opcode() == spv::OpGraphEntryPointARM) {
        // Note - graph entry will not find untyped pointer memory access
        FindPointersAndObjects(entrypoint.entrypoint_insn, worklist);
    }

    std::unordered_map<uint32_t, uint32_t> entry_exit_pairs = {
        {spv::OpFunction, spv::OpFunctionEnd},
        {spv::OpGraphARM, spv::OpGraphEndARM},
    };
    worklist.insert(entrypoint.id);
    while (!worklist.empty()) {
        auto worklist_id_iter = worklist.begin();
        const uint32_t worklist_id = *worklist_id_iter;
        worklist.erase(worklist_id_iter);

        if (!seen_ids.insert(worklist_id).second) {
            continue;  // If we already saw this id, we don't want to walk it again.
        }

        const Instruction* next_insn = module_state.FindDef(worklist_id);
        if (!next_insn) {
            // ID is something we didn't collect in SpirvStaticData. that's OK -- we'll stumble across all kinds of things here
            // that we may not care about.
            continue;
        }
        const uint32_t next_opcode = next_insn->Opcode();

        if (next_insn->IsAccessChain()) {
            accessible.access_chains.insert(next_insn);
        } else if (next_opcode == spv::OpVariable || next_opcode == spv::OpUntypedVariableKHR) {
            accessible.variables.insert(next_insn);
        } else if (next_opcode == spv::OpGraphConstantARM) {
            accessible.graph_constant.insert(next_insn);
        }

        if (entry_exit_pairs.find(next_opcode) != entry_exit_pairs.end()) {
            const uint32_t exit = entry_exit_pairs[next_opcode];
            // Scan whole body of the function
            while (++next_insn, next_insn->Opcode() != exit) {
                const Instruction& insn = *next_insn;
                // Build up list of accessible ID
                FindPointersAndObjects(insn, worklist);

                // The way FindPointersAndObjects function works is we find things "up" in the SSA and return it back. For memory
                // accesses, this is where things "start" and will never be added to |worklist|
                if (is_untyped && insn.IsMemoryAccess()) {
                    accessible.memory_accesses.insert(&insn);
                }

                // Gather any instructions info that is only for the EntryPoint and not whole module
                switch (insn.Opcode()) {
                    case spv::OpEmitVertex:
                    case spv::OpEmitStreamVertex:
                        entrypoint.emit_vertex_geometry = true;
                        break;
                    default:
                        break;
                }
            }
        }
    }

    return accessible;
}

std::vector<StageInterfaceVariable> EntryPoint::GetStageInterfaceVariables(const Module& module_state, EntryPoint& entrypoint,
                                                                           const ParsedInfo& parsed) {
    std::vector<StageInterfaceVariable> variables;

    // spirv-val validates that any Input/Output used in the entrypoint is listed in as interface IDs
    uint32_t word = entrypoint.entrypoint_insn.GetEntryPointInterfaceStart();

    vvl::unordered_set<uint32_t> unique_interface_id;
    for (; word < entrypoint.entrypoint_insn.Length(); word++) {
        const uint32_t interface_id = entrypoint.entrypoint_insn.Word(word);
        if (unique_interface_id.insert(interface_id).second == false) {
            continue;  // Before SPIR-V 1.4 duplicates of these IDs are allowed
        };
        // guaranteed by spirv-val to be a OpVariable
        const Instruction& insn = *module_state.FindDef(interface_id);
        const spv::StorageClass storage_class = insn.StorageClass();

        if (storage_class == spv::StorageClassInput || storage_class == spv::StorageClassOutput) {
            variables.emplace_back(module_state, insn, entrypoint.stage, parsed);
        }
    }
    return variables;
}

std::vector<ResourceInterfaceVariable> EntryPoint::GetResourceInterfaceVariables(const Module& module_state, EntryPoint& entrypoint,
                                                                                 const ParsedInfo& parsed) {
    std::vector<ResourceInterfaceVariable> interface_variables;

    // Ensure deterministic iteration order for interface variables. This order is used to compare
    // syncval error messages, and it is also good UX: the first reported error is the same between runs.
    // Sort a vector of instruction pointers (8-byte elements) instead of sorting interface_variables,
    // whose ResourceInterfaceVariable elements are large
    std::vector<const Instruction*> ordered_variables(entrypoint.accessible.variables.begin(),
                                                      entrypoint.accessible.variables.end());
    std::sort(ordered_variables.begin(), ordered_variables.end(),
              [](const Instruction* a, const Instruction* b) { return a->ResultId() < b->ResultId(); });

    // Now that the accessible list is known, fill in any information that can be statically known per EntryPoint
    for (const Instruction* insn : ordered_variables) {
        const uint32_t storage_class = insn->StorageClass();
        // These are the only storage classes that interface with a descriptor
        // see vkspec.html#interfaces-resources-descset
        if (storage_class == spv::StorageClassUniform || storage_class == spv::StorageClassUniformConstant ||
            storage_class == spv::StorageClassStorageBuffer || storage_class == spv::StorageClassTileAttachmentQCOM) {
            interface_variables.emplace_back(module_state, entrypoint, *insn, parsed);
        } else if (storage_class == spv::StorageClassPushConstant) {
            entrypoint.push_constant_variable =
                std::make_shared<PushConstantVariable>(module_state, *insn, entrypoint.stage, parsed);
        }
    }
    return interface_variables;
}

StaticImageAccess::StaticImageAccess(const Module& module_state, const Instruction& insn,
                                     const FuncParameterMap& func_parameter_map)
    : image_insn(insn.GetRawBytes()) {
    const uint32_t image_opcode = insn.Opcode();

    if (image_opcode == spv::OpImageWrite) {
        texel_component_count = module_state.GetTexelComponentCount(insn);
    }

    // There is only one way to write to images, everything else is considered a read access
    access_mask |= (image_opcode == spv::OpImageWrite) ? AccessBit::image_write : AccessBit::image_read;

    // Do sampler searching as separate walk to not have the "visited" loop protection be falsely triggered
    std::vector<const Instruction*> sampler_insn_to_search;

    auto walk_to_variables = [this, &module_state, &func_parameter_map, &sampler_insn_to_search](const Instruction* find_insn,
                                                                                                 bool sampler) {
        // Protect from loops
        vvl::unordered_set<uint32_t> visited;

        // stack of function call sites to search through
        std::queue<const Instruction*> insn_to_search;
        insn_to_search.push(find_insn);
        bool new_func = false;

        // Keep walking down until get to variables
        while (!insn_to_search.empty()) {
            // for debugging, easier if only search one function at a time
            if (new_func) {
                // If any function can't resolve to a variable, by design,
                // it will kill searching other functions and those before it are now invalidated.
                new_func = false;
                find_insn = insn_to_search.front();
                // spirv-val makes sure functions-to-functions are not recursive
                visited.clear();
            }

            const uint32_t current_id = find_insn->ResultId();
            const auto visited_iter = visited.find(current_id);
            if (visited_iter != visited.end()) {
                valid_access = false;  // Caught in a loop
                return;
            }
            visited.insert(current_id);

            switch (find_insn->Opcode()) {
                case spv::OpSampledImage:
                    // If there is a OpSampledImage we will need to split off and walk down to get the sampler variable
                    sampler_insn_to_search.push_back(module_state.FindDef(find_insn->Word(4)));
                    find_insn = module_state.FindDef(find_insn->Word(3));
                    break;
                case spv::OpImage:
                    // OpImageFetch grabs OpImage before OpLoad
                    find_insn = module_state.FindDef(find_insn->Word(3));
                    break;
                case spv::OpLoad:
                    // Follow the pointer being loaded
                    find_insn = module_state.FindDef(find_insn->Word(3));
                    break;
                case spv::OpCopyObject:
                    // Follow the object being copied.
                    find_insn = module_state.FindDef(find_insn->Word(3));
                    break;
                case spv::OpAccessChain:
                case spv::OpInBoundsAccessChain:
                case spv::OpPtrAccessChain:
                case spv::OpInBoundsPtrAccessChain: {
                    // If Image is an array (but not descriptor indexing), then need to get the index if possible.
                    const Instruction* const_def =
                        (find_insn->Length() > 4) ? module_state.GetAnyConstantDef(find_insn->Word(4)) : nullptr;
                    if (const_def && const_def->IsConstant()) {
                        const bool spec_const = const_def->IsSpecConstant();
                        if (sampler) {
                            sampler_access_chain_index = spec_const ? kSpecConstant : const_def->GetConstantValue();
                        } else {
                            image_access_chain_index = spec_const ? kSpecConstant : const_def->GetConstantValue();
                        }
                    }
                    find_insn = module_state.FindDef(find_insn->Word(3));
                    break;
                }
                case spv::OpFunctionParameter: {
                    // might be dead-end, but end searching in this Function block
                    insn_to_search.pop();
                    new_func = true;

                    auto it = func_parameter_map.find(find_insn->ResultId());
                    if (it != func_parameter_map.end()) {
                        for (uint32_t arg : it->second) {
                            insn_to_search.push(module_state.FindDef(arg));
                        }
                    }
                    break;
                }
                case spv::OpVariable: {
                    if (sampler) {
                        variable_sampler_insn.push_back(find_insn);
                    } else {
                        variable_image_insn.push_back(find_insn);
                    }
                    insn_to_search.pop();
                    new_func = true;  // keep searching if more functions
                    break;
                }
                default:
                    // Hit invalid (or unsupported) opcode
                    valid_access = false;
                    return;
            }
        }
    };

    // VK_QCOM_image_processing
    const bool has_image_proc = ((image_insn.image_proc_usage_mask & ImageProcUsageBit::kImageSampled) != 0);

    const uint32_t image_operand = has_image_proc ? 3 : OpcodeImageAccessPosition(image_opcode);
    assert(image_operand != 0);
    const Instruction* find_insn = module_state.FindDef(insn.Word(image_operand));
    walk_to_variables(find_insn, false);
    for (const auto* sampler_insn : sampler_insn_to_search) {
        walk_to_variables(sampler_insn, true);
    }

    // Need to walk again for the reference/weights
    if (has_image_proc && ((image_insn.image_proc_usage_mask & ImageProcUsageBit::kNonBoxFilter) != 0)) {
        const Instruction* ref_insn = module_state.FindDef(insn.Word(5));
        walk_to_variables(ref_insn, false);
        for (const auto* sampler_insn : sampler_insn_to_search) {
            walk_to_variables(sampler_insn, true);
        }
    }
}

EntryPoint::EntryPoint(const Module& module_state, const Instruction& entrypoint_insn, const ParsedInfo& parsed)
    : entrypoint_insn(entrypoint_insn),
      is_data_graph(entrypoint_insn.Opcode() == spv::OpGraphEntryPointARM),
      execution_model(is_data_graph ? spv::ExecutionModelGLCompute : spv::ExecutionModel(entrypoint_insn.Word(1))),
      stage(is_data_graph ? VK_SHADER_STAGE_ALL : ExecutionModelToShaderStageFlagBits(execution_model)),
      id(is_data_graph ? entrypoint_insn.Word(1) : entrypoint_insn.Word(2)),
      name(is_data_graph ? entrypoint_insn.GetAsString(2) : entrypoint_insn.GetAsString(3)),
      execution_mode(module_state.GetExecutionModeSet(id)),
      emit_vertex_geometry(false),
      accessible(GetAccessibleIds(module_state, *this)),
      resource_interface_variables(GetResourceInterfaceVariables(module_state, *this, parsed)),
      stage_interface_variables(GetStageInterfaceVariables(module_state, *this, parsed)),
      uses_tosa_1_0(parsed.uses_tosa_1_0),
      only_entry_point(parsed.total_entry_points == 1) {
    // Tried to just create this map in GetResourceInterfaceVariables() but ran into errors because the function is static
    for (const auto& variable : resource_interface_variables) {
        resource_interface_variable_map[variable.id] = &variable;

        if (stage == VK_SHADER_STAGE_FRAGMENT_BIT && variable.decorations.Has(spirv::DecorationSet::input_attachment_bit)) {
            has_input_attachment = true;
        }
    }

    // After all variables are made, can get references from them
    // Also can set per-Entrypoint values now
    for (const auto& variable : stage_interface_variables) {
        if (variable.is_per_task_nv) {
            continue;  // SPV_NV_mesh_shader has a PerTaskNV which is not a builtin or interface
        }
        has_passthrough |= variable.decorations.Has(DecorationSet::passthrough_bit);

        if (variable.is_built_in) {
            built_in_variables.push_back(&variable);

            if (variable.storage_class == spv::StorageClassInput) {
                built_in_input_components += variable.total_built_in_components;
            } else if (variable.storage_class == spv::StorageClassOutput) {
                built_in_output_components += variable.total_built_in_components;
            }

            if (IsBuiltInWritten(spv::BuiltInPrimitiveShadingRateKHR, module_state, variable, parsed)) {
                written_built_in_primitive_shading_rate_khr = true;
            }
            if (IsBuiltInWritten(spv::BuiltInViewportIndex, module_state, variable, parsed)) {
                written_built_in_viewport_index = true;
            }
            if (IsBuiltInWritten(spv::BuiltInPointSize, module_state, variable, parsed)) {
                written_built_in_point_size = true;
            }
            if (IsBuiltInWritten(spv::BuiltInLayer, module_state, variable, parsed)) {
                written_built_in_layer = true;
            }
            if (IsBuiltInWritten(spv::BuiltInViewportMaskNV, module_state, variable, parsed)) {
                written_built_in_viewport_mask_nv = true;
            }
        } else {
            user_defined_interface_variables.push_back(&variable);

            if (variable.base_type.StorageClass() == spv::StorageClassPhysicalStorageBuffer) {
                has_physical_storage_buffer_interface = true;
            }

            // After creating, make lookup table
            if (variable.interface_slots.empty()) {
                continue;  // will skip for things like PhysicalStorageBuffer
            }
            for (const auto& slot : variable.interface_slots) {
                if (variable.storage_class == spv::StorageClassInput) {
                    input_interface_slots[slot] = &variable;
                    input_interface_locations.insert(slot.Location());
                    if (!max_input_slot || slot.slot > max_input_slot->slot) {
                        max_input_slot = &slot;
                        max_input_slot_variable = &variable;
                    }
                } else if (variable.storage_class == spv::StorageClassOutput) {
                    output_interface_slots[slot] = &variable;
                    if (!max_output_slot || slot.slot > max_output_slot->slot) {
                        max_output_slot = &slot;
                        max_output_slot_variable = &variable;
                    }
                    // Dual source blending can use a non-index of zero here
                    if (slot.Location() == 0 && slot.Component() == 3 && variable.decorations.index == 0) {
                        has_alpha_to_coverage_variable = true;
                    }
                }
            }
        }
    }
}

Module::StaticData::StaticData(const Module& module_state, bool parse, StatelessData* stateless_data) {
    // If parse is set off, save time because StaticData is never accessed
    if (!module_state.valid_spirv || !parse) {
        return;
    }

    // Parse the words first so we have instruction class objects to use
    {
        std::vector<uint32_t>::const_iterator it = module_state.words_.cbegin();
        it += 5;  // skip first 5 word of header
        // We can never have more instructions than word, so this should be less... but how much less?
        // Using a _LARGE_ shader database, found the average dwords-per-instruction
        // is around 4.5 where 95% of shaders had over 4.0
        // The absolute the lowest of any of the shaders the average was 3 (dwords-per-instruction)
        instructions.reserve(module_state.words_.size() / 3);
        while (it != module_state.words_.cend()) {
            const Instruction& new_insn = instructions.emplace_back(it);
            const uint32_t opcode = new_insn.Opcode();

            // Check for opcodes that would require reparsing of the words
            if (opcode == spv::OpGroupDecorate || opcode == spv::OpDecorationGroup || opcode == spv::OpGroupMemberDecorate) {
                if (stateless_data) {
                    assert(stateless_data->has_group_decoration == false);  // if assert, spirv-opt didn't flatten it
                    stateless_data->has_group_decoration = true;
                    return;  // no need to continue parsing
                }
            }

            it += new_insn.Length();
        }
        instructions.shrink_to_fit();
    }

    // We build up a lot of information in an initial pass of the SPIR-V so we can build up data structures around it
    ParsedInfo parsed;

    // These have their own object class, but need entire module parsed first
    std::vector<const Instruction*> entry_point_instructions;
    std::vector<const Instruction*> type_struct_instructions;
    std::vector<const Instruction*> image_instructions;
    std::vector<const Instruction*> func_call_instructions;
    // both OpDecorate and OpMemberDecorate builtin instructions
    std::vector<const Instruction*> built_in_decoration_instructions;

    std::vector<uint32_t> store_pointer_ids;
    std::vector<uint32_t> load_pointer_ids;
    std::vector<uint32_t> atomic_store_pointer_ids;
    std::vector<uint32_t> atomic_load_pointer_ids;
    std::vector<uint32_t> cooperative_matrix_store_pointer_ids;
    std::vector<uint32_t> cooperative_matrix_load_pointer_ids;

    uint32_t last_func_id = 0;
    // < Function ID, OpFunctionParameter Ids >
    vvl::unordered_map<uint32_t, std::vector<uint32_t>> func_parameter_list;
    vvl::unordered_set<uint32_t> func_parameter_types;

    // Loop through once and build up the static data
    // Also process the entry points
    for (const Instruction& insn : instructions) {
        // Build definition list
        const uint32_t result_id = insn.ResultId();
        if (result_id != 0) {
            definitions[result_id] = &insn;
        }

        const uint32_t opcode = insn.Opcode();
        switch (opcode) {
            // Specialization constants
            case spv::OpSpecConstantTrue:
            case spv::OpSpecConstantFalse:
            case spv::OpSpecConstant:
            case spv::OpSpecConstantComposite:
            case spv::OpSpecConstantOp:
            case spv::OpSpecConstantDataKHR:
                has_specialization_constants = true;
                break;

            // Decorations
            case spv::OpDecorate: {
                const uint32_t target_id = insn.Word(1);
                decorations[target_id].Add(insn.Word(2), insn.Length() > 3u ? insn.Word(3) : 0u);
                decoration_inst.push_back(&insn);
                if (insn.Word(2) == spv::DecorationBuiltIn) {
                    built_in_decoration_instructions.push_back(&insn);
                } else if (insn.Word(2) == spv::DecorationSpecId) {
                    id_to_spec_id[target_id] = insn.Word(3);
                }
            } break;
            case spv::OpDecorateId: {
                const uint32_t target_id = insn.Word(1);
                decorations[target_id].AddId(insn.Word(2), insn.Word(3));
                // TODO - Not adding to decoration_inst until find a reason
                // (loops using it likely assume it is only OpDecorate)
            } break;
            case spv::OpMemberDecorate: {
                const uint32_t target_id = insn.Word(1);
                const uint32_t member_index = insn.Word(2);
                decorations[target_id].member_decorations[member_index].Add(insn.Word(3), insn.Length() > 4u ? insn.Word(4) : 0u);
                if (insn.Word(3) == spv::DecorationBuiltIn) {
                    built_in_decoration_instructions.push_back(&insn);
                }
            } break;
            case spv::OpMemberDecorateIdEXT: {
                const uint32_t target_id = insn.Word(1);
                const uint32_t member_index = insn.Word(2);
                decorations[target_id].member_decorations[member_index].AddId(insn.Word(3), insn.Word(4));
            } break;

            case spv::OpCapability:
                capability_list.insert(static_cast<spv::Capability>(insn.Word(1)));
                break;

            case spv::OpVariable:
            case spv::OpUntypedVariableKHR:
                variable_inst.push_back(&insn);
                break;

            case spv::OpEmitStreamVertex:
            case spv::OpEndStreamPrimitive:
                if (stateless_data) {
                    stateless_data->transform_feedback_stream_inst.push_back(&insn);
                }
                break;

            case spv::OpLoopMerge:
                if (stateless_data) {
                    stateless_data->loop_merge_inst.push_back(&insn);
                }
                break;

            case spv::OpAbortKHR:
                if (stateless_data) {
                    stateless_data->abort_inst.push_back(&insn);
                }
                break;

            // Execution Mode
            case spv::OpExecutionMode:
            case spv::OpExecutionModeId: {
                execution_modes[insn.Word(1)].Add(insn);

                // Some OpExecutionModeId will have IDs after that need the entire module parsed first,
                if (stateless_data && opcode == spv::OpExecutionModeId) {
                    stateless_data->execution_mode_id_inst.push_back(&insn);
                }
            } break;
            // Listed from vkspec.html#ray-tracing-repack
            case spv::OpTraceRayKHR:
            case spv::OpTraceRayMotionNV:
            case spv::OpReportIntersectionKHR:
            case spv::OpExecuteCallableKHR:
                if (stateless_data) {
                    stateless_data->has_invocation_repack_instruction = true;
                }
                break;

            case spv::OpExtInstWithForwardRefsKHR:
                if (stateless_data) {
                    stateless_data->has_ext_inst_with_forward_refs = true;
                }
                break;

            // Entry points
            case spv::OpGraphEntryPointARM:
            case spv::OpEntryPoint: {
                entry_point_instructions.push_back(&insn);
                break;
            }

            // Shader Tile image instructions
            case spv::OpDepthAttachmentReadEXT:
                has_shader_tile_image_depth_read = true;
                break;
            case spv::OpStencilAttachmentReadEXT:
                has_shader_tile_image_stencil_read = true;
                break;
            case spv::OpColorAttachmentReadEXT:
                has_shader_tile_image_color_read = true;
                break;

            // Access operations
            case spv::OpImageSampleImplicitLod:
            case spv::OpImageSampleProjImplicitLod:
            case spv::OpImageSampleProjExplicitLod:
            case spv::OpImageSparseSampleImplicitLod:
            case spv::OpImageSparseSampleProjImplicitLod:
            case spv::OpImageSparseSampleProjExplicitLod:
            case spv::OpImageDrefGather:
            case spv::OpImageSparseDrefGather:
            case spv::OpImageSampleDrefImplicitLod:
            case spv::OpImageSampleDrefExplicitLod:
            case spv::OpImageSampleProjDrefImplicitLod:
            case spv::OpImageSampleProjDrefExplicitLod:
            case spv::OpImageSparseSampleDrefImplicitLod:
            case spv::OpImageSparseSampleDrefExplicitLod:
            case spv::OpImageSparseSampleProjDrefImplicitLod:
            case spv::OpImageSparseSampleProjDrefExplicitLod:
            case spv::OpImageSampleExplicitLod:
            case spv::OpImageSparseSampleExplicitLod:
            case spv::OpImageRead:
            case spv::OpImageSparseRead:
            case spv::OpImageFetch:
            case spv::OpImageGather:
            case spv::OpImageQueryLod:
            case spv::OpImageSparseFetch:
            case spv::OpImageSparseGather:
            case spv::OpFragmentFetchAMD:
            case spv::OpFragmentMaskFetchAMD:
            case spv::OpImageSampleWeightedQCOM:
            case spv::OpImageBoxFilterQCOM:
            case spv::OpImageBlockMatchSADQCOM:
            case spv::OpImageBlockMatchSSDQCOM:
            case spv::OpImageBlockMatchGatherSADQCOM:
            case spv::OpImageBlockMatchGatherSSDQCOM:
            case spv::OpImageBlockMatchWindowSADQCOM:
            case spv::OpImageBlockMatchWindowSSDQCOM: {
                image_instructions.push_back(&insn);
                break;
            }
            case spv::OpImageQuerySizeLod:
            case spv::OpImageQuerySize:
            case spv::OpImageQueryLevels:
            case spv::OpImageQuerySamples:
                // from spec "return properties of the image descriptor that would be accessed. The image itself is not accessed."
                break;
            case spv::OpStore: {
                store_pointer_ids.emplace_back(insn.Word(1));  // object id or AccessChain id
                break;
            }
            case spv::OpImageWrite: {
                image_instructions.push_back(&insn);
                image_write_load_id_map.emplace(&insn, insn.Word(1));
                break;
            }
            case spv::OpLoad: {
                load_pointer_ids.emplace_back(insn.Word(3));  // object id or AccessChain id
                break;
            }

            case spv::OpGraphConstantARM:
                parsed.has_graph_constant_arm = true;
                break;

            case spv::OpAccessChain:
            case spv::OpInBoundsAccessChain:
            case spv::OpPtrAccessChain:
            case spv::OpInBoundsPtrAccessChain:
            case spv::OpUntypedAccessChainKHR:
            case spv::OpUntypedInBoundsAccessChainKHR:
            case spv::OpUntypedPtrAccessChainKHR:
            case spv::OpUntypedInBoundsPtrAccessChainKHR: {
                const uint32_t base_id = insn.Word(insn.IsUntypedAccessChain() ? 4 : 3);
                parsed.access_chain_map[base_id].push_back(&insn);
                break;
            }
            case spv::OpImageTexelPointer: {
                // All Image atomics go through here.
                // Currrently only interested if used/accessed
                image_instructions.push_back(&insn);
                if (stateless_data) {
                    stateless_data->image_texel_pointer_inst.push_back(&insn);
                }
                break;
            }
            case spv::OpUntypedImageTexelPointerEXT: {
                if (stateless_data) {
                    stateless_data->image_texel_pointer_inst.push_back(&insn);
                }
                break;
            }
            case spv::OpTypeStruct: {
                type_struct_instructions.push_back(&insn);
                break;
            }
            case spv::OpReadClockKHR: {
                if (stateless_data) {
                    stateless_data->read_clock_inst.push_back(&insn);
                }
                break;
            }
            case spv::OpFmaKHR: {
                if (stateless_data) {
                    stateless_data->fma_inst.push_back(&insn);
                }
                break;
            }
            case spv::OpCooperativeMatrixLoadKHR:
            case spv::OpCooperativeMatrixLoadNV:
            case spv::OpCooperativeMatrixLoadTensorNV:
                cooperative_matrix_load_pointer_ids.emplace_back(insn.Word(3));  // object id or AccessChain id
                cooperative_matrix_inst.push_back(&insn);
                break;
            case spv::OpCooperativeMatrixStoreKHR:
            case spv::OpCooperativeMatrixStoreNV:
            case spv::OpCooperativeMatrixStoreTensorNV:
                cooperative_matrix_store_pointer_ids.emplace_back(insn.Word(1));  // object id or AccessChain id
                cooperative_matrix_inst.push_back(&insn);
                break;
            case spv::OpTypeCooperativeMatrixNV:
            case spv::OpCooperativeMatrixMulAddNV:
            case spv::OpTypeCooperativeMatrixKHR:
            case spv::OpCooperativeMatrixLengthKHR:
            case spv::OpCooperativeMatrixMulAddKHR: {
                cooperative_matrix_inst.push_back(&insn);
                break;
            }

            case spv::OpTypeCooperativeVectorNV:  // aka OpTypeVectorIdEXT
            case spv::OpCooperativeVectorLoadNV:
            case spv::OpCooperativeVectorStoreNV:
            case spv::OpCooperativeVectorMatrixMulNV:
            case spv::OpCooperativeVectorMatrixMulAddNV:
            case spv::OpCooperativeVectorReduceSumAccumulateNV:
            case spv::OpCooperativeVectorOuterProductAccumulateNV: {
                cooperative_vector_inst.push_back(&insn);
                if (opcode == spv::OpTypeVectorIdEXT) {
                    vector_type_inst.push_back(&insn);
                }
                break;
            }
            case spv::OpTypeVector:
                vector_type_inst.push_back(&insn);
                break;
            case spv::OpEmitMeshTasksEXT:
                emit_mesh_tasks_inst.push_back(&insn);
                break;
            case spv::OpConstantSizeOfEXT:
                constant_heap_inst.push_back(&insn);
                break;

            case spv::OpExtInst: {
                const uint32_t set = insn.Word(3);
                const uint32_t ext_instruction = insn.Word(4);
                if (set == extended.glsl_std450) {
                    if (ext_instruction == GLSLstd450InterpolateAtSample) {
                        uses_interpolate_at_sample = true;
                    }
                } else if (set == extended.shader_debug_info) {
                    if (ext_instruction == NonSemanticShaderDebugInfoDebugGlobalVariable) {
                        parsed.debug_global_variables.emplace_back(&insn);
                    }
                } else if (set == extended.tosa_001000_1) {
                    parsed.uses_tosa_1_0 = true;
                }
                break;
            }

            case spv::OpName: {
                parsed.debug_name_map[insn.Word(1)] = &insn;
                break;
            }

            case spv::OpLine:
                using_legacy_debug_info = true;
                break;

            case spv::OpSource:
                // We might just have "OpSource GLSL 450", but we want to know if it is making use of the File/Source operands
                if (insn.Length() > 3) {
                    using_legacy_debug_info = true;
                }
                // It would be very cursed to have OpSource from multiple shader languages at once
                source_language = (spv::SourceLanguage)insn.Word(1);
                break;

            case spv::OpExtInstImport: {
                const char* ext_name = insn.GetAsString(2);
                if (strcmp(ext_name, "GLSL.std.450") == 0) {
                    extended.glsl_std450 = insn.ResultId();
                } else if (strncmp(ext_name, "NonSemantic.Shader.DebugInfo.", 29) == 0) {
                    extended.shader_debug_info = insn.ResultId();
                } else if (strncmp(ext_name, "TOSA.001000.1", 13) == 0) {
                    extended.tosa_001000_1 = insn.ResultId();
                }
                break;
            }

            // Build up Function mappings
            case spv::OpFunction:
                last_func_id = insn.ResultId();
                func_parameter_list[last_func_id];  // create empty vector list
                break;
            case spv::OpFunctionParameter:
                func_parameter_list[last_func_id].push_back(insn.ResultId());
                func_parameter_types.insert(insn.TypeId());
                break;
            case spv::OpFunctionCall:
                func_call_instructions.push_back(&insn);
                break;

            case spv::OpArrayLength:
            case spv::OpUntypedArrayLengthKHR:
                array_length_inst.push_back(&insn);
                break;

            case spv::OpTypeTensorARM:
            case spv::OpTensorReadARM:
            case spv::OpTensorWriteARM:
            case spv::OpTensorQuerySizeARM:
                if (stateless_data) {
                    stateless_data->tensor_inst.push_back(&insn);
                }
                break;
            default:
                if (AtomicOperation(opcode)) {
                    if (stateless_data) {
                        stateless_data->atomic_inst.push_back(&insn);
                    }
                    if (opcode == spv::OpAtomicStore) {
                        atomic_store_pointer_ids.emplace_back(insn.Operand(0));
                    } else {
                        atomic_load_pointer_ids.emplace_back(insn.Operand(0));
                    }
                }
                if (GroupOperation(opcode)) {
                    if (stateless_data) {
                        stateless_data->group_inst.push_back(&insn);
                    }
                }
                // We don't care about any other defs for now.
                break;
        }

        if (stateless_data && (opcode == spv::OpVariable || module_state.UsesStorageCapabilityStorageClass(insn))) {
            // Capture non-explicit layout variables here too.
            stateless_data->explicit_memory_inst.push_back(&insn);
        }
    }

    FuncParameterMap func_parameter_map;
    const uint32_t first_arg_word = 4;

    for (const Instruction* func_call : func_call_instructions) {
        const auto func_def = func_parameter_list.find(func_call->Word(3));
        if (func_def == func_parameter_list.end()) {
            continue;  // spirv-val should guarantees the callee exists, but being safe
        }
        // guaranteed number of args/params is same
        const uint32_t arg_count = (func_call->Length() - first_arg_word);
        for (uint32_t i = 0; i < arg_count && i < func_def->second.size(); i++) {
            const uint32_t arg = func_call->Word(first_arg_word + i);
            const uint32_t param = func_def->second[i];
            func_parameter_map[param].push_back(arg);
        }
    }

    if (module_state.HasCapability(spv::CapabilityUntypedPointersKHR)) {
        for (uint32_t param_type : func_parameter_types) {
            if (module_state.FindDef(param_type)->Opcode() == spv::OpTypeUntypedPointerKHR) {
                has_untyped_pointer_function_params = true;
                break;
            }
        }
    }

    // parsing, take every load/store find the variable it touches
    // (image access are done later)
    auto mark_variable_access = [&module_state, &parsed](const std::vector<uint32_t>& ids, uint32_t access) {
        for (const auto& object_id : ids) {
            uint32_t variable_id = object_id;
            const Instruction* insn = module_state.FindDef(object_id);
            while (insn) {
                switch (insn->Opcode()) {
                    case spv::OpImageTexelPointer:  // used for atomics
                    case spv::OpAccessChain:
                    case spv::OpInBoundsAccessChain:
                    case spv::OpCopyObject:
                        variable_id = insn->Word(3);
                        insn = module_state.FindDef(variable_id);
                        break;
                    case spv::OpVariable:
                    case spv::OpUntypedVariableKHR:
                        parsed.variable_access_map[variable_id] |= access;
                        insn = nullptr;
                        break;
                    default:
                        insn = nullptr;
                        break;
                }
            }
        }
    };

    mark_variable_access(store_pointer_ids, AccessBit::write);
    mark_variable_access(load_pointer_ids, AccessBit::read);
    mark_variable_access(atomic_store_pointer_ids, AccessBit::atomic_write);
    mark_variable_access(atomic_load_pointer_ids, AccessBit::atomic_read);
    mark_variable_access(cooperative_matrix_store_pointer_ids, AccessBit::write | AccessBit::cooperative_matrix);
    mark_variable_access(cooperative_matrix_load_pointer_ids, AccessBit::read | AccessBit::cooperative_matrix);

    for (const Instruction* decoration_inst : built_in_decoration_instructions) {
        const spv::BuiltIn built_in = decoration_inst->GetBuiltIn();
        if (built_in == spv::BuiltInLayer) {
            has_built_in_layer = true;
        } else if (built_in == spv::BuiltInFullyCoveredEXT) {
            if (stateless_data) {
                stateless_data->has_built_in_fully_covered = true;
            }
        } else if (built_in == spv::BuiltInWorkgroupSize) {
            has_built_in_workgroup_size = true;
            built_in_workgroup_size_id = decoration_inst->Word(1);
        } else if (built_in == spv::BuiltInDrawIndex) {
            has_built_in_draw_index = true;
        } else if (built_in == spv::BuiltInSamplerHeapEXT || built_in == spv::BuiltInResourceHeapEXT) {
            has_descriptor_heap = true;
        }
    }

    // Need to get struct first and EntryPoint's variables depend on it
    for (const auto& insn : type_struct_instructions) {
        auto new_struct = type_structs.emplace_back(std::make_shared<TypeStructInfo>(module_state, *insn));
        type_struct_map[new_struct->id] = new_struct;
    }

    // Need to get ImageAccesses as EntryPoint's variables depend on it
    for (const auto& insn : image_instructions) {
        auto new_access =
            parsed.image_accesses.emplace_back(std::make_shared<StaticImageAccess>(module_state, *insn, func_parameter_map));
        if (!new_access->variable_image_insn.empty() && new_access->valid_access) {
            for (const Instruction* image_insn : new_access->variable_image_insn) {
                parsed.image_access_map[image_insn->ResultId()].push_back(new_access);
            }
        }
    }

    // Need to build the definitions table for FindDef before looking for which instructions each entry point uses
    parsed.total_entry_points = (uint32_t)entry_point_instructions.size();
    entry_points.reserve(parsed.total_entry_points);
    for (const auto& insn : entry_point_instructions) {
        entry_points.emplace_back(std::make_shared<EntryPoint>(module_state, *insn, parsed));
    }
}

std::shared_ptr<const TypeStructInfo> Module::GetTypeStructInfo(const Instruction* insn) const {
    while (true) {
        if (insn->Opcode() == spv::OpVariable) {
            insn = FindDef(insn->TypeId());
        } else if (insn->Opcode() == spv::OpUntypedVariableKHR && insn->Length() > 4) {
            insn = FindDef(insn->Word(4));
        } else if (insn->Opcode() == spv::OpTypePointer) {
            insn = FindDef(insn->Word(3));
        } else if (insn->IsArray()) {
            insn = FindDef(insn->Word(2));
        } else if (insn->Opcode() == spv::OpTypeStruct) {
            // return the actual execution modes for this id, or a default empty set.
            const auto it = static_data_.type_struct_map.find(insn->ResultId());
            return (it != static_data_.type_struct_map.end()) ? it->second : nullptr;
        } else {
            return nullptr;
        }
    }
}

// Follows access chains and OpCopyObject from a pointer back to its OpVariable/OpUntypedVariable
// This is only really needed because of Untyped Pointers and only used in cases where we need to global lookup
// (which is rare for the core validation checks that are normally tied to something already)
const Instruction* Module::FindVariable(uint32_t pointer_id) const {
    const Instruction* insn = FindDef(pointer_id);
    while (insn) {
        const uint32_t opcode = insn->Opcode();
        if (opcode == spv::OpVariable || opcode == spv::OpUntypedVariableKHR) {
            return insn;
        } else if (insn->IsAccessChain()) {
            insn = FindDef(insn->Word(insn->IsUntypedAccessChain() ? 4 : 3));
        } else if (opcode == spv::OpCopyObject) {
            insn = FindDef(insn->Word(3));
        } else {
            return nullptr;
        }
    }
    return nullptr;
}

// https://docs.vulkan.org/guide/latest/extensions/shader_features.html#VK_KHR_storage_buffer_storage_class
bool Module::IsBufferBlock(uint32_t pointer_id) const {
    const Instruction* variable = FindVariable(pointer_id);
    if (!variable || variable->StorageClass() != spv::StorageClassUniform) {
        return false;
    }
    std::shared_ptr<const TypeStructInfo> struct_info = GetTypeStructInfo(variable);
    return struct_info && struct_info->decorations.Has(DecorationSet::buffer_block_bit);
}

std::string Module::GetDecorations(uint32_t id) const {
    std::ostringstream ss;
    for (const spirv::Instruction& insn : GetInstructions()) {
        if (insn.Opcode() == spv::OpFunction) {
            break;  // decorations are found before first function block
        } else if (insn.Opcode() == spv::OpDecorate && insn.Word(1) == id) {
            ss << " " << spv::DecorationToString(static_cast<spv::Decoration>(insn.Word(2)));
        }
    }
    return ss.str();
}

std::string Module::GetName(uint32_t id) const {
    for (const spirv::Instruction& insn : GetInstructions()) {
        if (insn.Opcode() == spv::OpFunction) {
            break;  // names are found before first function block
        } else if (insn.Opcode() == spv::OpName && insn.Word(1) == id) {
            return insn.GetAsString(2);
        }
    }
    return "";
}

std::string Module::GetMemberName(uint32_t id, uint32_t member_index) const {
    for (const spirv::Instruction& insn : GetInstructions()) {
        if (insn.Opcode() == spv::OpFunction) {
            break;  // names are found before first function block
        } else if (insn.Opcode() == spv::OpMemberName && insn.Word(1) == id && insn.Word(2) == member_index) {
            return insn.GetAsString(3);
        }
    }
    return "";
}

// Used to pretty-print the OpType* for an error message
void Module::DescribeTypeInner(std::ostringstream& ss, uint32_t type, uint32_t indent) const {
    const Instruction* insn = FindDef(type);
    auto indent_by = [&ss](uint32_t i) {
        for (uint32_t x = 0; x < i; x++) {
            ss << '\t';
        }
    };

    switch (insn->Opcode()) {
        case spv::OpTypeBool:
            ss << "bool";
            break;
        case spv::OpTypeInt:
            ss << (insn->Word(3) ? 's' : 'u') << "int" << insn->Word(2);
            break;
        case spv::OpTypeFloat:
            ss << "float" << insn->Word(2);
            break;
        case spv::OpTypeVector:
            ss << "vec" << insn->Word(3) << " of ";
            DescribeTypeInner(ss, insn->Word(2), indent);
            break;
        case spv::OpTypeVectorIdEXT:
            ss << "vec" << GetConstantValueById(insn->Word(3)) << " of ";
            DescribeTypeInner(ss, insn->Word(2), indent);
            break;
        case spv::OpTypeMatrix:
            ss << "mat" << insn->Word(3) << " of ";
            DescribeTypeInner(ss, insn->Word(2), indent);
            break;
        case spv::OpTypeArray:
            ss << "array[" << GetConstantValueById(insn->Word(3)) << "] of ";
            DescribeTypeInner(ss, insn->Word(2), indent);
            break;
        case spv::OpTypeRuntimeArray:
            ss << "runtime array[] of ";
            DescribeTypeInner(ss, insn->Word(2), indent);
            break;
        case spv::OpTypePointer:
            ss << "pointer to " << spv::StorageClassToString(static_cast<spv::StorageClass>(insn->Word(2))) << " -> ";
            DescribeTypeInner(ss, insn->Word(3), indent);
            break;
        case spv::OpTypeStruct: {
            ss << "struct of {\n";
            indent++;
            for (uint32_t i = 2; i < insn->Length(); i++) {
                indent_by(indent);
                ss << "- ";
                DescribeTypeInner(ss, insn->Word(i), indent);

                auto name = GetMemberName(type, i - 2);
                if (!name.empty()) {
                    ss << " \"" << name << "\"";
                }

                ss << '\n';
            }
            indent--;
            indent_by(indent);
            ss << '}';

            auto name = GetName(type);
            if (!name.empty()) {
                ss << " \"" << name << "\"";
            }
            break;
        }
        case spv::OpTypeSampler:
            ss << "sampler";
            break;
        case spv::OpTypeSampledImage:
            ss << "sampler+";
            DescribeTypeInner(ss, insn->Word(2), indent);
            break;
        case spv::OpTypeImage:
            ss << "image(dim=" << insn->Word(3) << ", sampled=" << insn->Word(7) << ")";
            break;
        case spv::OpTypeAccelerationStructureKHR:
            ss << "accelerationStruture";
            break;
        default:
            ss << "unknown type";
            break;
    }
}

std::string Module::DescribeType(uint32_t type) const {
    std::ostringstream ss;
    DescribeTypeInner(ss, type, 0);
    return ss.str();
}

// TODO - Remove, only used in 1 shader interface check
std::string Module::DescribeVariable(uint32_t id) const {
    std::ostringstream ss;
    auto name = GetName(id);
    if (!name.empty()) {
        ss << "Variable \"" << name << "\"";
        auto decorations = GetDecorations(id);
        if (!decorations.empty()) {
            ss << " (Decorations:" << decorations << ')';
        }
        ss << '\n';
    }
    return ss.str();
}

std::string Module::DescribeInstruction(const Instruction& error_insn) const {
    if (static_data_.extended.shader_debug_info == 0 && !static_data_.using_legacy_debug_info) {
        return error_insn.Describe();
    }

    const Instruction* last_line_inst = nullptr;
    for (const auto& insn : static_data_.instructions) {
        const uint32_t opcode = insn.Opcode();
        if (opcode == spv::OpExtInst && insn.Word(3) == static_data_.extended.shader_debug_info &&
            insn.Word(4) == NonSemanticShaderDebugInfoDebugLine) {
            last_line_inst = &insn;
        } else if (opcode == spv::OpLine) {
            last_line_inst = &insn;
        } else if (opcode == spv::OpFunctionEnd) {
            last_line_inst = nullptr;  // debug lines can't cross functions boundaries
        }

        if (insn == error_insn) {
            break;
        }
    }
    if (!last_line_inst) {
        return error_insn.Describe();  // can't find a suitable line above instruciton
    }

    std::ostringstream ss;
    ss << error_insn.Describe();
    ss << "\nError occurred at ";
    GetShaderSourceInfo(ss, words_, *last_line_inst);
    return ss.str();
}

std::string Module::DescribeTypeInstruction(const Instruction& type_instr) const {
    const NumericType numeric_type = GetNumericType(type_instr);
    const uint32_t bit_width = type_instr.GetBitWidth();
    const spv::FPEncoding encoding = type_instr.GetFPEncoding();

    std::stringstream ss;
    ss << "[" << string_NumericType(numeric_type) << ", " << bit_width;
    // Currently (in SPIR-V) 8-bit floats must have an encoding, 16-bit can have it
    if (numeric_type == NumericTypeFloat && (bit_width == 8 || bit_width == 16)) {
        ss << ", " << string_SpvFPEncoding(encoding);
    }
    ss << "]";
    return ss.str();
}

std::shared_ptr<const EntryPoint> Module::FindEntrypoint(const char* name, VkShaderStageFlagBits stageBits) const {
    if (!name) return nullptr;
    for (const auto& entry_point : static_data_.entry_points) {
        if (entry_point->name.compare(name) == 0 && entry_point->stage == stageBits) {
            return entry_point;
        }
    }
    return nullptr;
}

// Because the following is legal, need the entry point
//    OpEntryPoint GLCompute %main "name_a"
//    OpEntryPoint GLCompute %main "name_b"
// Assumes shader module contains no spec constants used to set the local size values
LocalSize Module::FindLocalSize(const EntryPoint& entrypoint) const {
    LocalSize local_size;
    // "If an object is decorated with the WorkgroupSize decoration, this takes precedence over any LocalSize or LocalSizeId
    // execution mode."
    if (static_data_.has_built_in_workgroup_size) {
        const Instruction* composite_def = FindDef(static_data_.built_in_workgroup_size_id);
        if (composite_def->Opcode() == spv::OpConstantComposite) {
            // VUID-WorkgroupSize-WorkgroupSize-04427 makes sure this is a OpTypeVector of int32
            local_size.x = GetConstantValueById(composite_def->Word(3));
            local_size.y = GetConstantValueById(composite_def->Word(4));
            local_size.z = GetConstantValueById(composite_def->Word(5));
            return local_size;
        }
    }

    if (entrypoint.execution_mode.Has(ExecutionModeSet::local_size_bit)) {
        local_size = entrypoint.execution_mode.local_size;
    } else if (entrypoint.execution_mode.Has(ExecutionModeSet::local_size_id_bit)) {
        // Uses ExecutionModeLocalSizeId so need to resolve ID value
        local_size.x = GetConstantValueById(entrypoint.execution_mode.local_size.x);
        local_size.y = GetConstantValueById(entrypoint.execution_mode.local_size.y);
        local_size.z = GetConstantValueById(entrypoint.execution_mode.local_size.z);
    }

    return local_size;
}

uint32_t Module::CalculateWorkgroupSharedMemory(const EntryPoint& entrypoint) const {
    uint32_t total_size = 0;
    // when using WorkgroupMemoryExplicitLayoutKHR
    // either all or none the structs are decorated with Block,
    // if using block, all must decorated with Aliased.
    // In this case we want to find the MAX not ADD the block sizes
    bool find_max_block = false;

    constexpr uint32_t spirv_version_1_4 = 0x00010400;
    const bool spirv_1_4_or_later = words_[1] >= spirv_version_1_4;

    for (const Instruction* insn : static_data_.variable_inst) {
        if (insn->StorageClass() != spv::StorageClassWorkgroup) {
            continue;  // "shared memory" == the Workgroup storage class
        }

        // Starting in SPIR-V 1.4, only the Workgroup variables listed in the OpEntryPoint interface are counted
        // https://gitlab.khronos.org/vulkan/vulkan/-/merge_requests/8678
        if (spirv_1_4_or_later) {
            const Instruction& entry_point = entrypoint.entrypoint_insn;
            uint32_t word = entry_point.GetEntryPointInterfaceStart();
            const uint32_t total_words = entrypoint.entrypoint_insn.Length();
            bool in_interface = false;
            for (; word < total_words; word++) {
                if (entry_point.Word(word) == insn->ResultId()) {
                    in_interface = true;
                    break;
                }
            }
            if (!in_interface) {
                continue;
            }
        }

        if (GetDecorationSet(insn->Word(2)).Has(DecorationSet::aliased_bit)) {
            find_max_block = true;
        }

        const Instruction* type = GetVariablePointerType(*insn);

        // structs might have an offset padding
        const uint32_t variable_shared_size =
            (type->Opcode() == spv::OpTypeStruct) ? GetTypeStructInfo(type)->GetSize(*this).size : GetTypeBytesSize(type);

        if (find_max_block) {
            total_size = std::max(total_size, variable_shared_size);
        } else {
            total_size += variable_shared_size;
        }
    }
    return total_size;
}

// For both Task and Mesh entry point, there can be one TaskPayloadWorkgroupEXT variable listed in the interface
// We do here to handle spec constant
uint32_t Module::CalculateTaskPayloadSize(const EntryPoint& entrypoint) const {
    const Instruction& entry_point = entrypoint.entrypoint_insn;
    // We could save the variable when looping this prior, but this list should be short this check is only done once per shader
    for (uint32_t word = entry_point.GetEntryPointInterfaceStart(); word < entry_point.Length(); word++) {
        const Instruction* insn = FindDef(entry_point.Word(word));
        if (insn && insn->Opcode() == spv::OpVariable && insn->StorageClass() == spv::StorageClassTaskPayloadWorkgroupEXT) {
            return GetTypeBytesSize(GetVariablePointerType(*insn));
        }
    }
    return 0;
}

// See https://gitlab.khronos.org/vulkan/vulkan/-/issues/4858
// When we hit a OpConstantSizeOfEXT, we get the <Type ID> and use this function to map it to the correct value
uint32_t Module::ResolveDescriptorConstant(const CachedDescriptorSize& descriptor_sizes, const spirv::Instruction& inst) const {
    const spirv::Instruction* type_inst = FindDef(inst.Word(3));
    VkDescriptorType descriptor_type;
    switch (type_inst->Opcode()) {
        case spv::OpTypeSampler:
            descriptor_type = VK_DESCRIPTOR_TYPE_SAMPLER;
            break;
        case spv::OpTypeImage:
            descriptor_type = type_inst->GetImageType();
            break;
        case spv::OpTypeBufferEXT:
            descriptor_type = type_inst->Word(2) == spv::StorageClassUniform ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                                                             : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            break;
        case spv::OpTypeAccelerationStructureKHR:
            descriptor_type = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
            break;
        case spv::OpTypeTensorARM:
            descriptor_type = VK_DESCRIPTOR_TYPE_TENSOR_ARM;
            break;
        default:
            assert(false);  // spirv-val checks it is a descriptor type
            return 0;
    }

    assert(inst.Opcode() == spv::OpConstantSizeOfEXT);
    return static_cast<uint32_t>(descriptor_sizes.GetConstantSizeOf(descriptor_type));
}

static bool IsDescriptorConstant(uint32_t opcode) { return opcode == spv::OpConstantSizeOfEXT; }

static uint32_t ResolveConstantFoldOperand(const Module& module, const Instruction& operand_inst,
                                           const CachedDescriptorSize& descriptor_sizes) {
    if (IsDescriptorConstant(operand_inst.Opcode())) {
        return module.ResolveDescriptorConstant(descriptor_sizes, operand_inst);
    } else if (operand_inst.Opcode() == spv::OpSpecConstantOp) {
        return module.ResolveConstantFoldHeaps(descriptor_sizes, operand_inst);
    }
    return operand_inst.GetConstantValue();
}

// if we hit this, its because of OpConstantSizeOfEXT can't be folded (https://godbolt.org/z/3z6Pao4sf)
// TODO - We will need some sort of internal constant folding here... fun!
// ... for now lets make assumption only thing people will use here is IMul/IAdd/Isub and just do some folding
//
// Slang with -spirv-unified-descriptor-heap-stride will do a OpSelect/OpUGreaterThan to get a max(buffer, image)
uint32_t Module::ResolveConstantFoldHeaps(const CachedDescriptorSize& descriptor_sizes,
                                          const spirv::Instruction& spec_constant_op) const {
    assert(spec_constant_op.Opcode() == spv::OpSpecConstantOp);
    const uint32_t spec_op = spec_constant_op.Word(3);
    if (!IsValueIn((spv::Op)spec_op, {spv::OpIMul, spv::OpIAdd, spv::OpISub, spv::OpUDiv, spv::OpUMod, spv::OpNot,
                                      spv::OpBitwiseAnd, spv::OpBitwiseOr, spv::OpUGreaterThan, spv::OpUGreaterThanEqual,
                                      spv::OpULessThan, spv::OpULessThanEqual, spv::OpSelect})) {
        assert(false);  // hit another case
        return 0;
    }

    const spirv::Instruction* operand_0_inst = FindDef(spec_constant_op.Word(4));
    const spirv::Instruction* operand_1_inst = spec_constant_op.Length() > 5 ? FindDef(spec_constant_op.Word(5)) : nullptr;
    const spirv::Instruction* operand_2_inst = spec_constant_op.Length() > 6 ? FindDef(spec_constant_op.Word(6)) : nullptr;

    const uint32_t operand_0 = ResolveConstantFoldOperand(*this, *operand_0_inst, descriptor_sizes);
    const uint32_t operand_1 = operand_1_inst ? ResolveConstantFoldOperand(*this, *operand_1_inst, descriptor_sizes) : 0;
    const uint32_t operand_2 = operand_2_inst ? ResolveConstantFoldOperand(*this, *operand_2_inst, descriptor_sizes) : 0;

    if (spec_op == spv::OpIMul) {
        return operand_0 * operand_1;
    } else if (spec_op == spv::OpIAdd) {
        return operand_0 + operand_1;
    } else if (spec_op == spv::OpISub) {
        return operand_0 - operand_1;
    } else if (spec_op == spv::OpUDiv) {
        return operand_1 != 0 ? operand_0 / operand_1 : 0;
    } else if (spec_op == spv::OpUMod) {
        return operand_1 != 0 ? operand_0 % operand_1 : 0;
    } else if (spec_op == spv::OpNot) {
        return ~operand_0;
    } else if (spec_op == spv::OpBitwiseAnd) {
        return operand_0 & operand_1;
    } else if (spec_op == spv::OpBitwiseOr) {
        return operand_0 | operand_1;
    } else if (spec_op == spv::OpUGreaterThan) {
        return operand_0 > operand_1;
    } else if (spec_op == spv::OpUGreaterThanEqual) {
        return operand_0 >= operand_1;
    } else if (spec_op == spv::OpULessThan) {
        return operand_0 < operand_1;
    } else if (spec_op == spv::OpULessThanEqual) {
        return operand_0 <= operand_1;
    } else if (spec_op == spv::OpSelect) {
        return operand_0 != 0 ? operand_1 : operand_2;
    }
    assert(false);
    return 0;
}

uint32_t Module::GetHeapUntypedSize(const CachedDescriptorSize& descriptor_sizes, const spirv::Instruction& inst) const {
    const spv::Op opcode = (spv::Op)inst.Opcode();
    if (IsDescriptorConstant(opcode)) {
        return ResolveDescriptorConstant(descriptor_sizes, inst);
    } else if (opcode == spv::OpConstant) {
        return inst.GetConstantValue();
    } else if (opcode == spv::OpSpecConstantOp) {
        return ResolveConstantFoldHeaps(descriptor_sizes, inst);
    }
    assert(false);  // assumptions
    return 0;
}

// If the instruction at |id| is a OpConstant or copy of a constant, returns the instruction
// Cases such as runtime arrays, will not find a constant and return NULL
// Might return a OpSpecConstant
const Instruction* Module::GetAnyConstantDef(uint32_t id) const {
    const Instruction* value = FindDef(id);

    // If id is a copy, see where it was copied from
    if (value && ((value->Opcode() == spv::OpCopyObject) || (value->Opcode() == spv::OpCopyLogical))) {
        id = value->Word(3);
        value = FindDef(id);
    }
    return value;
}

// Returns the constant value described by the instruction at |id|
//
// If the id is a OpSpecConstant (or OpSpecConstantTrue/False) the default value in the SPIR-V is returned. This is only hit when
// looking at a module that has not been specialized yet (vkCreateShaderModule time), once a pipeline/shader object applies the
// VkSpecializationInfo the module is re-parsed with the real values (see CoreChecks::ValidateShaderStage).
//
// A OpSpecConstantOp/OpSpecConstantComposite can't be resolved here and returns 1 as a "safe" value, callers that care should check
// Instruction::IsSpecConstant() on the definition first (see ResourceInterfaceVariable::FindBaseType).
// https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/6293
uint32_t Module::GetConstantValueById(uint32_t id) const {
    const Instruction* value = GetAnyConstantDef(id);

    if (!value) {
        return 1;  // not a valid id, spirv-val will catch
    }

    switch (value->Opcode()) {
        case spv::OpConstant:
        case spv::OpConstantNull:
            return value->GetConstantValue();
        case spv::OpSpecConstant:
            return value->Word(3);  // default value
        case spv::OpSpecConstantTrue:
            return 1;
        case spv::OpSpecConstantFalse:
            return 0;
        default:
            // Most likely a runtime array (probably from VK_EXT_descriptor_indexing) or a OpSpecConstantOp
            return 1;
    }
}

bool Module::GetBoolIfConstant(const spirv::Instruction& insn, bool* value) const {
    const spirv::Instruction* type_id = FindDef(insn.Word(1));
    if (type_id->Opcode() != spv::OpTypeBool) {
        return false;
    }
    // Spec constants should be frozen/folded before calling this
    assert(insn.Opcode() != spv::OpSpecConstantTrue && insn.Opcode() != spv::OpSpecConstantFalse);

    if (insn.Opcode() == spv::OpConstantFalse || insn.Opcode() == spv::OpConstantNull) {
        *value = false;
        return true;
    } else if (insn.Opcode() == spv::OpConstantTrue) {
        *value = true;
        return true;
    }

    // This means the value is not known until runtime and will need to be checked in GPU-AV
    return false;
}

bool Module::GetInt32IfConstant(const spirv::Instruction& insn, uint32_t* value) const {
    const spirv::Instruction* type_id = FindDef(insn.Word(1));
    // TODO - Need to handle 64-bit ints
    if (type_id->Opcode() != spv::OpTypeInt || type_id->Word(2) > 32) {
        return false;
    }
    // Spec constants should be frozen/folded before calling this
    assert(insn.Opcode() != spv::OpSpecConstant && insn.Opcode() != spv::OpSpecConstantComposite);

    if (insn.Opcode() == spv::OpConstant) {
        *value = insn.Word(3);
        return true;
    } else if (insn.Opcode() == spv::OpConstantNull) {
        *value = 0;
        return true;
    }

    // This means the value is not known until runtime and will need to be checked in GPU-AV
    return false;
}

// Returns the number of Location slots used for a given ID reference to a OpType*
// More info found at https://docs.vulkan.org/guide/latest/location_component_interface.html
uint32_t Module::GetLocationsConsumedByType(const Instruction* insn) const {
    switch (insn->Opcode()) {
        case spv::OpTypePointer:
            // See through the ptr -- this is only ever at the toplevel for graphics shaders we're never actually passing
            // pointers around.
            return GetLocationsConsumedByType(FindDef(insn->Word(3)));
        case spv::OpTypeArray: {
            // Spec: "If an array of size n and each element takes m locations,
            // it will be assigned m × n consecutive locations starting with the location specified"
            const uint32_t locations = GetLocationsConsumedByType(FindDef(insn->Word(2)));
            const uint32_t array_size = GetConstantValueById(insn->Word(3));
            return locations * array_size;
        }
        case spv::OpTypeMatrix: {
            // Spec: "if n × m matrix, the number of locations assigned for each matrix will be the same as for an n-element array
            // of m-component vectors"
            const Instruction* column_type = FindDef(insn->Word(2));
            const uint32_t column_count = insn->Word(3);
            return column_count * GetLocationsConsumedByType(column_type);
        }
        case spv::OpTypeVector:
        case spv::OpTypeVectorIdEXT: {
            const Instruction* scalar_type = FindDef(insn->Word(2));
            const uint32_t width = scalar_type->GetByteWidth();
            const uint32_t vector_length = GetNumComponentsInBaseType(insn);
            const uint32_t components = width * vector_length;
            // Locations are 128-bit wide (4 components)
            // 3- and 4-component vectors of 64 bit types require two.
            return (components / 5) + 1;
        }
        case spv::OpTypeStruct: {
            uint32_t sum = 0;
            // first 2 words of struct are not the elements to check
            for (uint32_t i = 2; i < insn->Length(); i++) {
                sum += GetLocationsConsumedByType(FindDef(insn->Word(i)));
            }
            return sum;
        }
        default:
            // Scalars (Int, Float, Bool, etc) are are just 1.
            return 1;
    }
}

// Returns the number of Components slots used for a given ID reference to a OpType*
// More info found at https://docs.vulkan.org/guide/latest/location_component_interface.html
uint32_t Module::GetComponentsConsumedByType(const Instruction* insn) const {
    switch (insn->Opcode()) {
        case spv::OpTypePointer:
            // See through the ptr -- this is only ever at the toplevel for graphics shaders we're never actually passing
            // pointers around.
            return GetComponentsConsumedByType(FindDef(insn->Word(3)));
        case spv::OpTypeArray:
            // Skip array as each array element is a whole new Location and we care only about the base type
            // ex. vec3[5] will only return 3
            return GetComponentsConsumedByType(FindDef(insn->Word(2)));
        case spv::OpTypeMatrix: {
            const Instruction* column_type = FindDef(insn->Word(2));
            const uint32_t column_count = insn->Word(3);
            return column_count * GetComponentsConsumedByType(column_type);
        }
        case spv::OpTypeVector:
        case spv::OpTypeVectorIdEXT: {
            const Instruction* scalar_type = FindDef(insn->Word(2));
            const uint32_t width = scalar_type->GetByteWidth();
            const uint32_t vector_length = GetNumComponentsInBaseType(insn);
            return width * vector_length;  // One component is 32-bit
        }
        case spv::OpTypeStruct: {
            uint32_t sum = 0;
            // first 2 words of struct are not the elements to check
            for (uint32_t i = 2; i < insn->Length(); i++) {
                sum += GetComponentsConsumedByType(FindDef(insn->Word(i)));
            }
            return sum;
        }
        default:
            // Int, Float, Bool, etc
            return insn->GetByteWidth();
    }
}

// "Numeric Type" is the spec language to help map a SPIR-V format to a VkFormat
// Currently only used in
// 1. Vertex Input
// 2. Fragment Output
// 3. Tensor interface
NumericType Module::GetNumericType(const Instruction& insn) const {
    switch (insn.Opcode()) {
        case spv::OpTypeBool:
            return NumericTypeBool;
        case spv::OpTypeInt:
            return insn.Word(3) ? NumericTypeSint : NumericTypeUint;
        case spv::OpTypeFloat:
            return NumericTypeFloat;
        case spv::OpTypeVector:
        case spv::OpTypeVectorIdEXT:
        case spv::OpTypeMatrix:
        case spv::OpTypeArray:
        case spv::OpTypeRuntimeArray:
        case spv::OpTypeImage:
            return GetNumericType(*FindDef(insn.Word(2)));
        case spv::OpTypePointer:
            return GetNumericType(*FindDef(insn.Word(3)));
        case spv::OpTypeStruct:
            // TODO - // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12281
            return NumericTypeUnknown;
        default:
            return NumericTypeUnknown;
    }
}

// See compatibility table: vkspec.html#spirvenv-tensor-formats
bool Module::IsTensorFormatCompatible(VkFormat format, const spirv::Instruction& type_inst) const {
    NumericType numeric_type = GetNumericType(type_inst);
    uint32_t bit_width = type_inst.GetBitWidth();
    // Spirv uint is really "signless", i.e. we don't care about the sign
    if (numeric_type == NumericTypeUint) {
        if (bit_width == 8) {
            return (format == VK_FORMAT_R8_UINT || format == VK_FORMAT_R8_SINT);
        } else if (bit_width == 16) {
            return (format == VK_FORMAT_R16_UINT || format == VK_FORMAT_R16_SINT);
        } else if (bit_width == 32) {
            return (format == VK_FORMAT_R32_UINT || format == VK_FORMAT_R32_SINT);
        } else if (bit_width == 64) {
            return (format == VK_FORMAT_R64_UINT || format == VK_FORMAT_R64_SINT);
        }
    }
    // for non-int types sign isn't an issue and there is 1-to-1 correspondence
    return format == GetTensorFormat(type_inst);
}

VkFormat Module::GetTensorFormat(const spirv::Instruction& type_inst) const {
    NumericType numeric_type = GetNumericType(type_inst);
    uint32_t bit_width = type_inst.GetBitWidth();
    spv::FPEncoding encoding = type_inst.GetFPEncoding();

    if (numeric_type == NumericTypeBool) {
        return VK_FORMAT_R8_BOOL_ARM;
    } else if (numeric_type == NumericTypeFloat) {
        if (bit_width == 8) {
            if (encoding == spv::FPEncodingFloat8E4M3EXT) {
                return VK_FORMAT_R8_SFLOAT_FPENCODING_FLOAT8E4M3_ARM;
            } else if (encoding == spv::FPEncodingFloat8E5M2EXT) {
                return VK_FORMAT_R8_SFLOAT_FPENCODING_FLOAT8E5M2_ARM;
            }
        } else if (bit_width == 16) {
            if (encoding == spv::FPEncodingBFloat16KHR) {
                return VK_FORMAT_R16_SFLOAT_FPENCODING_BFLOAT16_ARM;
            } else if (encoding == spv::FPEncodingMax) {
                // encoding undefined for regular FP16
                return VK_FORMAT_R16_SFLOAT;
            }
        } else if (bit_width == 32) {
            return VK_FORMAT_R32_SFLOAT;
        } else if (bit_width == 64) {
            return VK_FORMAT_R64_SFLOAT;
        }
    } else if (numeric_type == NumericTypeSint) {
        if (bit_width == 8) {
            return VK_FORMAT_R8_SINT;
        } else if (bit_width == 16) {
            return VK_FORMAT_R16_SINT;
        } else if (bit_width == 32) {
            return VK_FORMAT_R32_SINT;
        } else if (bit_width == 64) {
            return VK_FORMAT_R64_SINT;
        }
    } else if (numeric_type == NumericTypeUint) {
        if (bit_width == 8) {
            return VK_FORMAT_R8_UINT;
        } else if (bit_width == 16) {
            return VK_FORMAT_R16_UINT;
        } else if (bit_width == 32) {
            return VK_FORMAT_R32_UINT;
        } else if (bit_width == 64) {
            return VK_FORMAT_R64_UINT;
        }
    }
    // invalid [type, width, encoding] combination
    assert(false);
    return VK_FORMAT_UNDEFINED;
}

std::string InterfaceSlot::Describe() const {
    std::ostringstream msg;
    msg << "Location = " << Location() << " | Component = " << Component()
        << " | Type = " << spv::OpToString(static_cast<spv::Op>(type)) << " " << bit_width << " bits";
    return msg.str();
}

uint32_t GetFormatNumericType(VkFormat format) {
    if (vkuFormatIsSINT(format)) return NumericTypeSint;
    if (vkuFormatIsUINT(format)) return NumericTypeUint;
    if (vkuFormatIsBOOL(format)) return NumericTypeBool;
    // Formats such as VK_FORMAT_D16_UNORM_S8_UINT are both
    if (vkuFormatIsDepthAndStencil(format)) return NumericTypeFloat | NumericTypeUint;
    if (format == VK_FORMAT_UNDEFINED) return NumericTypeUnknown;
    // everything else -- UNORM/SNORM/FLOAT/USCALED/SSCALED is all float in the shader.
    return NumericTypeFloat;
}

const char* string_NumericType(uint32_t type) {
    if (type == NumericTypeSint) return "SINT";
    if (type == NumericTypeUint) return "UINT";
    if (type == NumericTypeBool) return "BOOL";
    if (type == NumericTypeFloat) return "FLOAT";
    return "(none)";
}

// When we want to check a OpVariable that has a OpTypeStruct on it
bool VariableBase::HasInMember(DecorationSet::FlagBit flag_bit) const {
    if (!type_struct_info) {
        return false;
    }
    return type_struct_info->decorations.HasInMember(flag_bit);
}

const Instruction* VariableBase::FindDebugGlobalVariable(const VariableBase& variable, const Module& module_state,
                                                         const ParsedInfo& parsed) {
    for (const auto& insn : parsed.debug_global_variables) {
        // this will either be the Variable Id, DebugInfoNone or DebugExpression if the variable was optimized out.
        // If the variable is optimized out, we wouldn't know about it, so safe to just do a quick ID compare
        const uint32_t variable_id = insn->Word(12);
        if (variable_id == variable.id) {
            return insn;
        }
    }
    return nullptr;
}

const char* VariableBase::FindDebugName(const VariableBase& variable, const Module& module_state, const ParsedInfo& parsed) {
    const char* name = "";
    // We prefer to always get the variable name if it has it
    auto name_it = parsed.debug_name_map.find(variable.id);
    if (name_it != parsed.debug_name_map.end()) {
        name = name_it->second->GetAsString(2);
    }
    // if the shader looks like
    //     layout(binding=0) uniform StructName { vec4 x };
    // The variable name will be an empty string, for this, grab the struct name instead
    if (!name[0] && variable.type_struct_info) {
        name_it = parsed.debug_name_map.find(variable.type_struct_info->id);
        if (name_it != parsed.debug_name_map.end()) {
            name = name_it->second->GetAsString(2);
        }
    }

    // If the OpName is gone, but has Shader.DebugInfo, get it from there
    if (!name[0] && variable.debug_global_variable) {
        const Instruction* string_insn = module_state.FindDef(variable.debug_global_variable->Word(5));
        assert(string_insn->Opcode() == spv::OpString);
        name = string_insn->GetAsString(2);
    }

    return name;
}

VariableBase::VariableBase(const Module& module_state, const Instruction& insn, VkShaderStageFlagBits stage,
                           const ParsedInfo& parsed)
    : id(insn.ResultId()),
      type_id(insn.TypeId()),
      data_type_id((insn.Opcode() == spv::OpUntypedVariableKHR && insn.Length() > 4) ? insn.Word(4) : 0),
      storage_class(static_cast<spv::StorageClass>(insn.Word(3))),
      decorations(module_state.GetDecorationSet(id)),
      type_struct_info(module_state.GetTypeStructInfo(&insn)),
      access_mask(AccessBit::empty),
      stage(stage),
      debug_global_variable(FindDebugGlobalVariable(*this, module_state, parsed)),
      debug_name(FindDebugName(*this, module_state, parsed)) {
    assert(insn.Opcode() == spv::OpVariable || insn.Opcode() == spv::OpUntypedVariableKHR);

    // Finding the access of an image is more complex we will set that using the StaticImageAccessMap later
    // (Also there are no images for push constant or stage interface variables)
    auto access_it = parsed.variable_access_map.find(id);
    if (access_it != parsed.variable_access_map.end()) {
        access_mask = access_it->second;
    }
}

std::string ResourceInterfaceVariable::DescribeDescriptor() const {
    std::ostringstream ss;
    if (!IsHeap()) {
        ss << "[Set " << decorations.set << ", Binding " << decorations.binding;
    } else {
        ss << "[" << (is_sampler_heap ? "Sampler" : "Resource") << " Heap";
    }
    if (!debug_name.empty()) {
        ss << ", variable \"" << debug_name << "\"";
    }
    ss << "]";
    return ss.str();
}

std::string StageInterfaceVariable::Describe() const {
    assert(!is_built_in);
    std::ostringstream ss;
    ss << "[" << spv::StorageClassToString(storage_class) << " variable";

    if (type_struct_info) {
        // is a struct where each field has it's own location
        if (!debug_name.empty()) {
            ss << " \"" << debug_name << "\"";
        }
        // TODO - We don't track details about the member variables here (Location, Name)
        // GLSL/HLSL/Slang seem to all generate non-structs anyway in practice
        // If we decide to add, various test targeting VU 08733 can be used
        ss << " is a struct with " << type_struct_info->members.size() << " members";
    } else if (decorations.location != spirv::kInvalidValue) {
        ss << ", Location " << decorations.location;
        if (!debug_name.empty()) {
            ss << ", \"" << debug_name << "\"";
        }
    } else {
        assert(false);
        ss << "INVALID, no location or struct";
    }

    ss << "]";
    return ss.str();
}

bool StageInterfaceVariable::IsPerTaskNV(const StageInterfaceVariable& variable) {
    // will always be in a struct member
    if ((variable.stage == VK_SHADER_STAGE_MESH_BIT_EXT || variable.stage == VK_SHADER_STAGE_TASK_BIT_EXT)) {
        return variable.HasInMember(DecorationSet::per_task_nv);
    }
    return false;
}

// Some cases there is an array that is there to be "per-vertex" (or related)
// We want to remove this as it is not part of the Location caluclation or true type of variable
bool StageInterfaceVariable::IsArrayInterface(const StageInterfaceVariable& variable) {
    switch (variable.stage) {
        case VK_SHADER_STAGE_GEOMETRY_BIT:
            return variable.storage_class == spv::StorageClassInput;
        case VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT:
            return !variable.is_patch;
        case VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT:
            return !variable.is_patch && (variable.storage_class == spv::StorageClassInput);
        case VK_SHADER_STAGE_FRAGMENT_BIT:
            // VK_KHR_fragment_shader_barycentric
            return variable.decorations.Has(DecorationSet::per_vertex_bit) && (variable.storage_class == spv::StorageClassInput);
        case VK_SHADER_STAGE_MESH_BIT_EXT:
            return !variable.is_per_task_nv && (variable.storage_class == spv::StorageClassOutput);
        default:
            break;
    }
    return false;
}

const Instruction& StageInterfaceVariable::FindBaseType(StageInterfaceVariable& variable, const Module& module_state) {
    // base type is always just grabbing the type of the OpTypePointer tied to the variables
    // This is allowed only here because interface variables are never Phyiscal pointers
    const Instruction* base_type = module_state.FindDef(module_state.FindDef(variable.type_id)->Word(3));

    // Strip away the first array, if any, if special interface array
    // Most times won't be anything to strip
    if (variable.is_array_interface && base_type->IsArray()) {
        const uint32_t type_id = base_type->Word(2);
        base_type = module_state.FindDef(type_id);
    }

    while (base_type->Opcode() == spv::OpTypeArray) {
        variable.array_size *= module_state.GetConstantValueById(base_type->Word(3));
        base_type = module_state.FindDef(base_type->Word(2));
    }

    return *base_type;
}

bool StageInterfaceVariable::IsBuiltIn(const StageInterfaceVariable& variable, const Module& module_state) {
    const auto decoration_set = module_state.GetDecorationSet(variable.id);
    // If OpTypeStruct, will grab it's own decoration set
    return decoration_set.HasAnyBuiltIn() || (variable.type_struct_info && variable.type_struct_info->decorations.HasAnyBuiltIn());
}

// This logic is based off assumption that the Location are implicit and not member decorations
// when we have structs-of-structs, only the top struct can have explicit locations given
static uint32_t GetStructInterfaceSlots(const Module& module_state, std::shared_ptr<const TypeStructInfo> type_struct_info,
                                        std::vector<InterfaceSlot>& slots, uint32_t starting_location) {
    uint32_t locations_added = 0;
    for (uint32_t i = 0; i < type_struct_info->length; i++) {
        const auto& member = type_struct_info->members[i];

        // Keep walking down nested structs
        if (member.type_struct_info) {
            const uint32_t array_size = module_state.GetFlattenArraySize(*member.insn);
            for (uint32_t j = 0; j < array_size; j++) {
                locations_added +=
                    GetStructInterfaceSlots(module_state, member.type_struct_info, slots, starting_location + locations_added);
            }
            continue;
        }

        const uint32_t member_id = member.id;
        const Instruction* member_type = module_state.FindDef(member_id);
        const uint32_t components = module_state.GetComponentsConsumedByType(member_type);
        const uint32_t locations = module_state.GetLocationsConsumedByType(member_type);

        // If we have a |mat4x3| it is 12 components, but spread over the first 3 components of each Location
        uint32_t column_components = 0;
        if (member_type->Opcode() == spv::OpTypeMatrix) {
            const Instruction* column_type = module_state.FindDef(member_type->Word(2));
            column_components = module_state.GetComponentsConsumedByType(column_type);
        }
        const uint32_t padding_components = (4 - column_components % 4) % 4;

        // Info needed to test type matching later
        const Instruction* numerical_type = module_state.GetBaseTypeInstruction(member_type);
        const uint32_t numerical_type_opcode = numerical_type->Opcode();
        const uint32_t numerical_type_width = numerical_type->GetBitWidth();

        for (uint32_t j = 0; j < locations; j++) {
            for (uint32_t k = 0; k < components; k++) {
                // Skip padding for matrix columns
                uint32_t component_offset = 0;
                if (padding_components != 0) {
                    component_offset = padding_components * (k / column_components);
                }
                slots.emplace_back(starting_location + locations_added, k + component_offset, numerical_type_opcode,
                                   numerical_type_width);
            }
            locations_added++;
        }
    }
    return locations_added;
}

std::vector<InterfaceSlot> StageInterfaceVariable::GetInterfaceSlots(StageInterfaceVariable& variable, const Module& module_state) {
    std::vector<InterfaceSlot> slots;
    if (variable.is_built_in || variable.is_per_task_nv) {
        // SPV_NV_mesh_shader has a PerTaskNV which is not a builtin or interface
        return slots;
    }

    if (variable.base_type.StorageClass() == spv::StorageClassPhysicalStorageBuffer) {
        // PhysicalStorageBuffer interfaces not supported (https://gitlab.khronos.org/spirv/SPIR-V/-/issues/779)
        return slots;
    }

    if (variable.type_struct_info) {
        // Structs has two options being labeled
        // 1. The block is given a Location, need to walk though and add up starting for that value
        // 2. The block is NOT given a Location, each member has dedicated decoration
        const bool block_decorated_with_location = variable.decorations.location != kInvalidValue;
        if (block_decorated_with_location) {
            // In case of option 1, need to keep track as we go
            uint32_t base_location = variable.decorations.location;
            for (const auto& members : variable.type_struct_info->members) {
                const uint32_t member_id = members.id;
                const Instruction* member_type = module_state.FindDef(member_id);
                const uint32_t components = module_state.GetComponentsConsumedByType(member_type);

                // If we have a |mat4x3| it is 12 components, but spread over the first 3 components of each Location
                uint32_t column_components = 0;
                if (member_type->Opcode() == spv::OpTypeMatrix) {
                    const Instruction* column_type = module_state.FindDef(member_type->Word(2));
                    column_components = module_state.GetComponentsConsumedByType(column_type);
                }
                const uint32_t padding_components = (4 - column_components % 4) % 4;

                // Info needed to test type matching later
                const Instruction* numerical_type = module_state.GetBaseTypeInstruction(member_type);
                ASSERT_AND_CONTINUE(numerical_type);

                const uint32_t numerical_type_opcode = numerical_type->Opcode();
                // TODO - Handle nested structs
                if (numerical_type_opcode == spv::OpTypeStruct) {
                    variable.nested_struct = true;
                    break;
                }
                const uint32_t numerical_type_width = numerical_type->GetBitWidth();

                for (uint32_t j = 0; j < components; j++) {
                    // Skip padding for matrix columns
                    uint32_t component_offset = 0;
                    if (padding_components != 0) {
                        component_offset = padding_components * (j / column_components);
                    }
                    slots.emplace_back(base_location, j + component_offset, numerical_type_opcode, numerical_type_width,
                                       variable.decorations.flags | (members.decorations ? members.decorations->flags : 0));
                }
                base_location++;  // If using, each members starts a new Location
            }
        } else {
            // Option 2
            for (uint32_t i = 0; i < variable.type_struct_info->length; i++) {
                const auto& member = variable.type_struct_info->members[i];
                const uint32_t member_id = member.id;
                // Location/Components cant be decorated in nested structs, so no need to keep checking further
                // The spec says all or non of the member variables must have Location
                const auto member_decoration = variable.type_struct_info->decorations.member_decorations.at(i);
                uint32_t location = member_decoration.location;
                const uint32_t starting_component = member_decoration.component;

                if (member.type_struct_info) {
                    const uint32_t array_size = module_state.GetFlattenArraySize(*member.insn);
                    for (uint32_t j = 0; j < array_size; j++) {
                        location += GetStructInterfaceSlots(module_state, member.type_struct_info, slots, location);
                    }
                } else {
                    const Instruction* member_type = module_state.FindDef(member_id);
                    const uint32_t components = module_state.GetComponentsConsumedByType(member_type);

                    // If we have a |mat4x3| it is 12 components, but spread over the first 3 components of each Location
                    uint32_t column_components = 0;
                    if (member_type->Opcode() == spv::OpTypeMatrix) {
                        const Instruction* column_type = module_state.FindDef(member_type->Word(2));
                        column_components = module_state.GetComponentsConsumedByType(column_type);
                    }
                    const uint32_t padding_components = (4 - column_components % 4) % 4;

                    // Info needed to test type matching later
                    const Instruction* numerical_type = module_state.GetBaseTypeInstruction(member_type);
                    const uint32_t numerical_type_opcode = numerical_type->Opcode();
                    const uint32_t numerical_type_width = numerical_type->GetBitWidth();

                    for (uint32_t j = 0; j < components; j++) {
                        // Skip padding for matrix columns
                        uint32_t component_offset = 0;
                        if (padding_components != 0) {
                            component_offset = padding_components * (j / column_components);
                        }
                        slots.emplace_back(location, starting_component + j + component_offset, numerical_type_opcode,
                                           numerical_type_width, variable.decorations.flags | member_decoration.flags);
                    }
                }
            }
        }
    } else {
        uint32_t locations = 0;
        // Will have array peeled off already
        const uint32_t type_id = variable.base_type.ResultId();
        const Instruction* type_insn = module_state.FindDef(type_id);

        locations = module_state.GetLocationsConsumedByType(type_insn);
        const uint32_t components = module_state.GetComponentsConsumedByType(type_insn);

        // If we have a |mat4x3| it is 12 components, but spread over the first 3 components of each Location
        uint32_t vector_components = 0;
        if (type_insn->Opcode() == spv::OpTypeMatrix) {
            const Instruction* column_type = module_state.FindDef(type_insn->Word(2));
            vector_components = module_state.GetComponentsConsumedByType(column_type);
        }

        // Info needed to test type matching later
        const Instruction* numerical_type = module_state.GetBaseTypeInstruction(type_insn);
        const uint32_t numerical_type_opcode = numerical_type->Opcode();
        const uint32_t numerical_type_width = numerical_type->GetBitWidth();

        const uint32_t starting_location = variable.decorations.location;
        const uint32_t starting_component = variable.decorations.component;
        for (uint32_t array_index = 0; array_index < variable.array_size; array_index++) {
            // Matrix don't consume the entire location
            uint32_t matrix_offset = 0;
            // offet into array if there is one
            const uint32_t location = starting_location + (locations * array_index);
            for (uint32_t component = 0; component < components; component++) {
                if (vector_components != 0 && component != 0 && component % vector_components == 0) {
                    matrix_offset += (4 - vector_components);  // skip to next Location
                }
                slots.emplace_back(location, component + starting_component + matrix_offset, numerical_type_opcode,
                                   numerical_type_width, variable.decorations.flags);
            }
        }
    }
    return slots;
}

std::vector<spv::BuiltIn> StageInterfaceVariable::GetBuiltInBlock(const StageInterfaceVariable& variable,
                                                                  const Module& module_state) {
    // Built-in Location slot will always be [zero, size]
    std::vector<spv::BuiltIn> built_ins;
    // Only check block built-ins - many builtin are non-block and not used between shaders
    if (!variable.is_built_in || !variable.type_struct_info) {
        return built_ins;
    }

    const auto& decoration_set = variable.type_struct_info->decorations;
    if (decoration_set.Has(DecorationSet::block_bit)) {
        for (uint32_t i = 0; i < variable.type_struct_info->length; i++) {
            built_ins.emplace_back(decoration_set.member_decorations.at(i).built_in);
        }
    }
    return built_ins;
}

uint32_t StageInterfaceVariable::GetBuiltInComponents(const StageInterfaceVariable& variable, const Module& module_state) {
    uint32_t count = 0;
    if (!variable.is_built_in) {
        return count;
    }
    if (variable.type_struct_info) {
        for (const auto& members : variable.type_struct_info->members) {
            const Instruction* member_type = module_state.FindDef(members.id);
            count += module_state.GetComponentsConsumedByType(member_type);
        }
    } else {
        const uint32_t base_type_id = variable.base_type.ResultId();
        const Instruction* base_type = module_state.FindDef(base_type_id);
        count += module_state.GetComponentsConsumedByType(base_type);
    }
    return count;
}

StageInterfaceVariable::StageInterfaceVariable(const Module& module_state, const Instruction& insn, VkShaderStageFlagBits stage,
                                               const ParsedInfo& parsed)
    : VariableBase(module_state, insn, stage, parsed),
      is_patch(decorations.Has(DecorationSet::patch_bit)),
      is_per_primitive_ext(decorations.Has(DecorationSet::per_primitive_ext)),
      is_per_task_nv(IsPerTaskNV(*this)),
      is_array_interface(IsArrayInterface(*this)),
      base_type(FindBaseType(*this, module_state)),
      is_built_in(IsBuiltIn(*this, module_state)),
      nested_struct(false),
      interface_slots(GetInterfaceSlots(*this, module_state)),
      built_in_block(GetBuiltInBlock(*this, module_state)),
      total_built_in_components(GetBuiltInComponents(*this, module_state)) {}

bool ResourceInterfaceVariable::IsImageAtIndexStaticallyAccessed(uint32_t index) const {
    if (!IsImageAccessed()) {
        return false;
    }
    // Non-array image is statically accessed (IsImageAccessed() == true)
    if (!IsArray()) {
        return true;
    }
    // With dynamic indexing or unresolved spec constants, any element may be accessed
    if (!all_constant_integral_expressions || vvl::Contains(image_array_indices_accessed, kSpecConstant)) {
        return true;
    }
    // Check whether this array element was accessed with a constant index
    return vvl::Contains(image_array_indices_accessed, index);
}

bool ResourceInterfaceVariable::IsHeap() const {
    // It is only legal to not have a set/binding for descriptors if they are the heap
    // We might one day want to know which heap it is, and could just check for |ResourceHeapEXT| or |SamplerHeapEXT| but that will
    // for sure require more testing
    return !(decorations.Has(DecorationBase::descriptor_set_bit) && decorations.Has(DecorationBase::binding_bit));
}

const Instruction& ResourceInterfaceVariable::FindBaseType(ResourceInterfaceVariable& variable, const Module& module_state) {
    // Takes a OpVariable and looks at the descriptor type it uses. This will find things such as if the variable is writable,
    // image atomic operation, matching images to samplers, etc
    const Instruction* type = module_state.FindDef(variable.type_id);
    assert(type->Opcode() == spv::OpTypePointer || type->Opcode() == spv::OpTypeUntypedPointerKHR);

    if (variable.data_type_id != 0) {
        type = module_state.FindDef(variable.data_type_id);
    }

    // Strip off any array or ptrs. Where we remove array levels, adjust the  descriptor count for each dimension.
    while (type->IsArray() || type->Opcode() == spv::OpTypePointer) {
        // currently just tracks 1D arrays
        if (type->Opcode() == spv::OpTypeArray && variable.array_length == 0) {
            const Instruction* length_def = module_state.GetAnyConstantDef(type->Word(3));
            if (length_def && length_def->IsSpecConstant()) {
                // The real length is only known once the pipeline/shader object has applied the VkSpecializationInfo
                variable.array_length = spirv::kSpecConstant;
            } else {
                variable.array_length = module_state.GetConstantValueById(type->Word(3));
            }
            type = module_state.FindDef(type->Word(2));  // Element type
        } else if (type->Opcode() == spv::OpTypeRuntimeArray) {
            variable.array_length = spirv::kRuntimeArray;
            type = module_state.FindDef(type->Word(2));  // Element type
        } else {
            type = module_state.FindDef(type->Word(3));  // Pointer type
        }
    }
    return *type;
}

// Used for things that just want to report the error message with "some" type
// should NOT be used for checking the shader interface (use GetAllDescriptorTypes instead)
VkDescriptorType ResourceInterfaceVariable::GetPotentialDescriptorType() const {
    if (is_storage_image) {
        return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    } else if (is_storage_texel_buffer) {
        return VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER;
    } else if (is_uniform_texel_buffer) {
        return VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
    } else if (is_storage_buffer) {
        return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    } else if (is_uniform_buffer) {
        return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    } else if (is_input_attachment) {
        return VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
    } else if (is_storage_tensor) {
        return VK_DESCRIPTOR_TYPE_TENSOR_ARM;
    } else if (is_sampler) {
        return VK_DESCRIPTOR_TYPE_SAMPLER;
    } else if (is_sampled_image) {
        if ((info.image_insn.image_proc_usage_mask & ImageProcUsageBit::kBlockMatch) != 0) {
            return VK_DESCRIPTOR_TYPE_BLOCK_MATCH_IMAGE_QCOM;
        } else if ((info.image_insn.image_proc_usage_mask & ImageProcUsageBit::kSampleWeighted) != 0 &&
                   info.is_image_array) {
            return VK_DESCRIPTOR_TYPE_SAMPLE_WEIGHT_IMAGE_QCOM;
        }
        return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    } else if (is_combined_image_sampler) {
        return VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    } else if (is_acceleration_structure) {
        return VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    }
    return VK_DESCRIPTOR_TYPE_MAX_ENUM;
}

vvl::unordered_set<VkDescriptorType> ResourceInterfaceVariable::GetAllDescriptorTypes() const {
    vvl::unordered_set<VkDescriptorType> types;

    if (is_combined_image_sampler) {
        types.insert(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
    } else if (is_sampler) {
        types.insert(VK_DESCRIPTOR_TYPE_SAMPLER);
        // See PositivePipeline.CombinedImageSamplerConsumedAsSampler
        types.insert(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
    } else if (is_sampled_image) {
        if ((info.image_insn.image_proc_usage_mask & ImageProcUsageBit::kBlockMatch) != 0) {
            types.insert(VK_DESCRIPTOR_TYPE_BLOCK_MATCH_IMAGE_QCOM);
        } else if ((info.image_insn.image_proc_usage_mask & ImageProcUsageBit::kSampleWeighted) != 0 &&
                   info.is_image_array) {
            types.insert(VK_DESCRIPTOR_TYPE_SAMPLE_WEIGHT_IMAGE_QCOM);
        } else {
            types.insert(VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE);
            // See PositivePipeline.CombinedImageSamplerConsumedAsImage
            types.insert(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
        }
    } else if (is_storage_buffer) {
        types.insert(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
        types.insert(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC);
    } else if (is_uniform_buffer) {
        types.insert(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
        types.insert(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC);
        types.insert(VK_DESCRIPTOR_TYPE_INLINE_UNIFORM_BLOCK);
    } else if (is_storage_image) {
        types.insert(VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
    } else if (is_storage_texel_buffer) {
        types.insert(VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER);
    } else if (is_uniform_texel_buffer) {
        types.insert(VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER);
    } else if (is_input_attachment) {
        types.insert(VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT);
    } else if (is_storage_tensor) {
        types.insert(VK_DESCRIPTOR_TYPE_TENSOR_ARM);
    } else if (is_acceleration_structure) {
        types.insert(VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR);
        types.insert(VK_DESCRIPTOR_TYPE_PARTITIONED_ACCELERATION_STRUCTURE_NV);
    }

    assert(!types.empty() || IsHeap());
    return types;
}

ResourceInterfaceVariable::ResourceInterfaceVariable(const Module& module_state, const EntryPoint& entrypoint,
                                                     const Instruction& insn, const ParsedInfo& parsed)
    : VariableBase(module_state, insn, entrypoint.stage, parsed), base_type(FindBaseType(*this, module_state)) {
    // to make sure no padding in-between the struct produce noise and force same data to become a different hash
    info = {};  // will be cleared with c++11 initialization

    const uint32_t base_type_opcode = base_type.Opcode();
    if (base_type_opcode == spv::OpTypeStruct) {
        assert(type_struct_info);
        // Block/BufferBlock are always on the OpTypeStruct
        if (type_struct_info->decorations.Has(DecorationSet::block_bit)) {
            if (storage_class == spv::StorageClassStorageBuffer) {
                is_storage_buffer = true;
            } else {
                is_uniform_buffer = true;
            }
        } else if (type_struct_info->decorations.Has(DecorationSet::buffer_block_bit)) {
            is_buffer_block = true;
            is_storage_buffer = true;
        }
    } else if (base_type_opcode == spv::OpTypeImage || base_type_opcode == spv::OpTypeSampledImage) {
        // OpTypeSamplerImage == CombinedImageSampler, so we want the image information from it still
        const spirv::Instruction& image_type =
            (base_type_opcode == spv::OpTypeImage) ? base_type : *module_state.FindDef(base_type.Word(2));

        const spirv::Instruction& element_type_instr = *module_state.FindDef(image_type.Word(2));
        info.numeric_type = module_state.GetNumericType(element_type_instr);
        info.bit_width = static_cast<uint8_t>(element_type_instr.GetBitWidth());
        info.vk_format = CompatibleSpirvImageFormat(image_type.Word(8));
        info.image_dim = spv::Dim(image_type.Word(3));
        info.is_image_array = image_type.Word(5) != 0;
        // spirv-val makes sure that the MS operand is only non-zero when possible to be Multisampled
        info.is_multisampled = image_type.Word(6) != 0;
        const bool is_sampled_without_sampler = image_type.Word(7) == 2;  // Word(7) == Sampled

        if (base_type_opcode == spv::OpTypeSampledImage) {
            // Slight relaxation for some GLSL historical madness: samplerBuffer doesn't really have a sampler, and a texel
            // buffer descriptor doesn't really provide one. Allow this slight mismatch.
            const uint32_t dim = image_type.Word(3);
            const uint32_t sampled = image_type.Word(7);
            if (dim == spv::DimBuffer && sampled == 1) {
                is_uniform_texel_buffer = true;
            } else {
                is_combined_image_sampler = true;
            }
        } else if (base_type_opcode == spv::OpTypeImage) {
            if (is_sampled_without_sampler) {
                if (info.image_dim == spv::DimSubpassData) {
                    is_input_attachment = true;
                } else if (info.image_dim == spv::DimBuffer) {
                    is_storage_texel_buffer = true;
                } else {
                    is_storage_image = true;
                }
            } else if (info.image_dim == spv::DimBuffer) {
                is_uniform_texel_buffer = true;
            } else {
                is_sampled_image = true;
            }
        }

        const auto image_access_it = parsed.image_access_map.find(id);
        if (image_access_it != parsed.image_access_map.end()) {
            for (const auto& image_access_ptr : image_access_it->second) {
                const auto& image_access = *image_access_ptr;

                // This is only needed for non-descriptor indexing where all accesses must be valid
                // For descriptor indexing, we will override this when we know the exact image to use
                info.image_insn.is_dref |= image_access.image_insn.is_dref;
                info.image_insn.is_sampler_implicitLod_dref_proj |= image_access.image_insn.is_sampler_implicitLod_dref_proj;
                info.image_insn.is_sampler_sampled |= image_access.image_insn.is_sampler_sampled;
                info.image_insn.is_sampler_bias_offset |= image_access.image_insn.is_sampler_bias_offset;
                info.image_insn.is_sampler_offset |= image_access.image_insn.is_sampler_offset;
                info.image_insn.is_sign_extended |= image_access.image_insn.is_sign_extended;
                info.image_insn.is_zero_extended |= image_access.image_insn.is_zero_extended;
                info.image_insn.image_proc_usage_mask |= image_access.image_insn.image_proc_usage_mask;

                access_mask |= image_access.access_mask;

                const bool is_image_without_format =
                    ((is_sampled_without_sampler) && (image_type.Word(8) == spv::ImageFormatUnknown));
                if (image_access.access_mask & AccessBit::image_write) {
                    if (is_image_without_format) {
                        info.is_write_without_format |= true;
                        if (image_access.texel_component_count != kInvalidValue) {
                            write_without_formats_component_count_list.push_back(image_access.texel_component_count);
                        }
                    }
                }

                if (image_access.access_mask & AccessBit::image_read) {
                    if (is_image_without_format) {
                        info.is_read_without_format |= true;
                    }

                    // Track all array index statically known being accessed
                    if (is_input_attachment) {
                        if (!IsArray()) {
                            input_attachment_index_read.emplace(0);
                        } else {
                            // Might be kInvalidValue, but handled from the code accessing it
                            input_attachment_index_read.emplace(image_access.image_access_chain_index);
                        }
                    }
                }

                // Only tied to the image (not the sampler when using non-COMBINED_IMAGE_SAMPLER)
                if (IsArray() && image_access.image_access_chain_index == kInvalidValue) {
                    all_constant_integral_expressions = false;
                }

                // Track array elements accessed with a statically known constant index,
                // or kSpecConstant when indexing uses an unresolved spec constant
                if (IsArray() && image_access.image_access_chain_index != kInvalidValue) {
                    image_array_indices_accessed.emplace(image_access.image_access_chain_index);
                }

                // if not CombinedImageSampler, need to find all Samplers that were accessed with the image
                if (!image_access.variable_sampler_insn.empty() && !is_combined_image_sampler) {
                    // if no AccessChain, it is same conceptually as being zero
                    // TODO - Handle Spec Constants
                    const uint32_t image_index = (image_access.image_access_chain_index != kInvalidValue &&
                                                  image_access.image_access_chain_index != kSpecConstant)
                                                     ? image_access.image_access_chain_index
                                                     : 0;
                    const uint32_t sampler_index = (image_access.sampler_access_chain_index != kInvalidValue &&
                                                    image_access.sampler_access_chain_index != kSpecConstant)
                                                       ? image_access.sampler_access_chain_index
                                                       : 0;

                    if (image_index >= samplers_used_by_image.size()) {
                        samplers_used_by_image.resize(image_index + 1);
                    }

                    for (const Instruction* sampler_insn : image_access.variable_sampler_insn) {
                        const uint32_t sampler_variable_id = sampler_insn->ResultId();

                        const auto& decoration_set = module_state.GetDecorationSet(sampler_variable_id);
                        samplers_used_by_image[image_index].emplace(
                            SamplerUsedByImage{DescriptorSlot{decoration_set.set, decoration_set.binding}, sampler_index});
                    }
                }
            }
        }
    } else if (base_type_opcode == spv::OpTypeTensorARM) {
        is_storage_tensor = true;
        const spirv::Instruction& element_type_instr = *module_state.FindDef(base_type.Word(2));
        info.numeric_type = module_state.GetNumericType(element_type_instr);
        info.bit_width = static_cast<uint8_t>(element_type_instr.GetBitWidth());
        info.vk_format = module_state.GetTensorFormat(element_type_instr);
        info.tensor_rank = module_state.GetConstantValueById(base_type.Word(3));
    } else if (base_type_opcode == spv::OpTypeSampler) {
        is_sampler = true;
    } else if (base_type_opcode == spv::OpTypeAccelerationStructureKHR) {
        is_acceleration_structure = true;
    }

    // "constant integral expressions" only matters for arrays of descriptors
    // |access_chain_map| is keyed by the variable the access chain is rooted at
    // only looks at the access chains for this variable instead of every access chain in the entry point
    const auto access_chain_it = parsed.access_chain_map.find(id);
    if (IsArray() && access_chain_it != parsed.access_chain_map.end()) {
        for (const Instruction* pointer : access_chain_it->second) {
            const uint32_t first_index_word = pointer->IsUntypedAccessChain() ? 5 : 4;
            if (pointer->Length() <= first_index_word) {
                continue;  // Empty access chain with no indexes
            } else if (entrypoint.accessible.access_chains.find(pointer) == entrypoint.accessible.access_chains.end()) {
                continue;  // not reachable from this entry point
            }
            // Taking only the first index as that one is used to access arrays of descriptors
            const spirv::Instruction* access_op = module_state.FindDef(pointer->Word(first_index_word));
            const auto access_opcode = (spv::Op)access_op->Opcode();
            if (!IsValueIn(access_opcode, {spv::OpConstant, spv::OpSpecConstant, spv::OpConstantComposite})) {
                all_constant_integral_expressions = false;
                non_constant_id = pointer->ResultId();
                break;
            }
        }
    }

    if (IsHeap()) {
        // Should only be possible with VK_EXT_descriptor_heap + Untyped Pointers
        assert(module_state.static_data_.has_descriptor_heap);
        // TODO - This works for GLSL, make sure this catches all uses
        is_sampler_heap = decorations.built_in == spv::BuiltInSamplerHeapEXT;
        is_resource_heap = decorations.built_in == spv::BuiltInResourceHeapEXT;
    }

    info.access_mask = access_mask;
    descriptor_hash = hash_util::Hash64(&info, sizeof(info));
}

PushConstantVariable::PushConstantVariable(const Module& module_state, const Instruction& insn, VkShaderStageFlagBits stage,
                                           const ParsedInfo& parsed)
    : VariableBase(module_state, insn, stage, parsed), offset(vvl::kNoIndex32), size(0) {
    assert(type_struct_info != nullptr);  // Push Constants need to be structs

    auto struct_size = type_struct_info->GetSize(module_state);
    offset = struct_size.offset;
    size = struct_size.size;
}

TypeStructInfo::TypeStructInfo(const Module& module_state, const Instruction& struct_insn)
    : id(struct_insn.Word(1)),
      length(struct_insn.Length() - 2),
      decorations(module_state.GetDecorationSet(id)),
      has_runtime_array(false),
      has_descriptor_type(false) {
    members.resize(length);
    for (uint32_t i = 0; i < length; i++) {
        Member& member = members[i];
        member.id = struct_insn.Word(2 + i);
        member.insn = module_state.FindDef(member.id);
        member.type_struct_info = module_state.GetTypeStructInfo(member.insn);

        const auto it = decorations.member_decorations.find(i);
        if (it != decorations.member_decorations.end()) {
            member.decorations = &it->second;
        }

        const spv::Op member_opcode = (spv::Op)member.insn->Opcode();
        if (member_opcode == spv::OpTypeRuntimeArray) {
            has_runtime_array = true;
        } else if (member.insn->IsDescriptorType()) {
            has_descriptor_type = true;
        }
    }
}

TypeStructSize TypeStructInfo::GetSize(const Module& module_state) const {
    uint32_t offset = vvl::kNoIndex32;
    uint32_t size = 0;

    // Non-Blocks don't have offset so can get packed size
    if (!decorations.Has(DecorationSet::block_bit)) {
        offset = 0;
        size = module_state.GetTypeBytesSize(module_state.FindDef(id));
        return {offset, size};
    }

    // Currently to know the range we only need to know
    // - The lowest offset element is in root struct
    // - how large the highest offset element is in root struct
    //
    // Note structs don't have to be ordered, the following is legal
    //    OpMemberDecorate %x 1 Offset 0
    //    OpMemberDecorate %x 0 Offset 4
    //
    // Info at https://gitlab.khronos.org/spirv/SPIR-V/-/issues/763
    uint32_t highest_element_index = 0;
    uint32_t highest_element_offset = 0;

    for (uint32_t i = 0; i < members.size(); i++) {
        const auto& member = members[i];
        // all struct elements are required to have offset decorations in Block
        const uint32_t member_offset = member.decorations->offset;
        if (member_offset == spirv::kInvalidValue) {
            // This will occur if using OffsetIdEXT... currently no reason we should need a size for these case.
            // If we find a case, see GetHeapUntypedSize()
            continue;
        }
        offset = std::min(offset, member_offset);
        if (member_offset > highest_element_offset) {
            highest_element_index = i;
            highest_element_offset = member_offset;
        }
    }

    const auto& highest_member = members[highest_element_index];
    const uint32_t highest_element_size = module_state.GetTypeBytesSize(highest_member.insn);
    size = (highest_element_size + highest_element_offset) - offset;

    return {offset, size};
}

uint32_t Module::GetNumComponentsInBaseType(const Instruction* insn) const {
    const uint32_t opcode = insn->Opcode();
    uint32_t component_count = 0;
    if (opcode == spv::OpTypeFloat || opcode == spv::OpTypeInt) {
        component_count = 1;
    } else if (opcode == spv::OpTypeVector) {
        component_count = insn->Word(3);
    } else if (opcode == spv::OpTypeVectorIdEXT) {
        component_count = GetConstantValueById(insn->Word(3));
    } else if (opcode == spv::OpTypeMatrix) {
        const Instruction* column_type = FindDef(insn->Word(2));
        // Because we are calculating components for a single location we do not care about column count
        component_count = GetNumComponentsInBaseType(column_type);  // vector length
    } else if (opcode == spv::OpTypeArray) {
        const Instruction* element_type = FindDef(insn->Word(2));
        component_count = GetNumComponentsInBaseType(element_type);  // element length
    } else if (opcode == spv::OpTypeStruct) {
        for (uint32_t i = 2; i < insn->Length(); ++i) {
            component_count += GetNumComponentsInBaseType(FindDef(insn->Word(i)));
        }
    } else if (opcode == spv::OpTypePointer) {
        const Instruction* type = FindDef(insn->Word(3));
        component_count = GetNumComponentsInBaseType(type);
    }
    return component_count;
}

// Returns the total size in 'bits' of any OpType*
uint32_t Module::GetTypeBitsSize(const Instruction* insn) const {
    const uint32_t opcode = insn->Opcode();
    uint32_t bit_size = 0;
    if (insn->IsVector()) {
        const Instruction* component_type = FindDef(insn->Word(2));
        uint32_t scalar_width = GetTypeBitsSize(component_type);
        uint32_t component_count = GetNumComponentsInBaseType(insn);
        bit_size = scalar_width * component_count;
    } else if (opcode == spv::OpTypeMatrix) {
        const Instruction* column_type = FindDef(insn->Word(2));
        uint32_t vector_width = GetTypeBitsSize(column_type);
        uint32_t column_count = insn->Word(3);
        bit_size = vector_width * column_count;
    } else if (opcode == spv::OpTypeArray) {
        const Instruction* element_type = FindDef(insn->Word(2));
        const uint32_t element_width = GetTypeBitsSize(element_type);

        // If a spec constant is used to size the array, the default value is used, it will get reevaluated once specialized
        const uint32_t length = GetConstantValueById(insn->Word(3));

        // ArrayStride is only between element, not applied on the end of last element
        // Things like Private variable don't have explicit layout and can use element size
        uint32_t array_stride = element_width;
        const DecorationSet& array_decorations = GetDecorationSet(insn->ResultId());
        if (array_decorations.array_stride != kInvalidValue && !array_decorations.is_array_stride_id) {
            // Need to represent as bits here
            array_stride = array_decorations.array_stride * 8;
        }

        bit_size = ((length - 1) * array_stride) + element_width;
    } else if (opcode == spv::OpTypeStruct) {
        // Will not consider any possible Offset, gets size of a packed struct
        for (uint32_t i = 2; i < insn->Length(); ++i) {
            bit_size += GetTypeBitsSize(FindDef(insn->Word(i)));
        }
    } else if (opcode == spv::OpTypePointer) {
        if (insn->StorageClass() == spv::StorageClassPhysicalStorageBuffer) {
            // All PhysicalStorageBuffer are just 64-bit pointers
            // We don't need to go chasing it to find the size, as it is not calculated for any VUs
            bit_size = 64;
        } else {
            const Instruction* type = FindDef(insn->Word(3));
            bit_size = GetTypeBitsSize(type);
        }
    } else if (opcode == spv::OpVariable || opcode == spv::OpUntypedVariableKHR) {
        const Instruction* type = FindDef(insn->TypeId());
        bit_size = GetTypeBitsSize(type);
    } else if (opcode == spv::OpTypeImage) {
        const Instruction* type = FindDef(insn->Word(2));
        bit_size = GetTypeBitsSize(type);
    } else if (opcode == spv::OpTypeTensorARM) {
        const Instruction* type = FindDef(insn->Word(2));
        bit_size = type->GetBitWidth();
    } else if (opcode == spv::OpTypeVoid) {
        // Sampled Type of OpTypeImage can be a void
        bit_size = 0;
    } else if (opcode == spv::OpTypeSampler) {
        bit_size = 0;
    } else {
        bit_size = insn->GetBitWidth();
    }

    return bit_size;
}

// Returns the total size in 'bytes' of any OpType*
uint32_t Module::GetTypeBytesSize(const Instruction* insn) const { return GetTypeBitsSize(insn) / 8; }

// Returns the base type (float, int or unsigned int) or struct (can have multiple different base types inside)
// Will return 0 if it can not be determined
uint32_t Module::GetBaseType(const Instruction* insn) const {
    const uint32_t opcode = insn->Opcode();
    if (opcode == spv::OpTypeFloat || opcode == spv::OpTypeInt || opcode == spv::OpTypeBool || opcode == spv::OpTypeStruct) {
        // point to itself as its the base type (or a struct that needs to be traversed still)
        return insn->Word(1);
    } else if (insn->IsVector()) {
        const Instruction* component_type = FindDef(insn->Word(2));
        return GetBaseType(component_type);
    } else if (opcode == spv::OpTypeMatrix) {
        const Instruction* column_type = FindDef(insn->Word(2));
        return GetBaseType(column_type);
    } else if (opcode == spv::OpTypeArray || opcode == spv::OpTypeRuntimeArray) {
        const Instruction* element_type = FindDef(insn->Word(2));
        return GetBaseType(element_type);
    } else if (opcode == spv::OpTypePointer) {
        const auto& storage_class = insn->StorageClass();
        const Instruction* type = FindDef(insn->Word(3));
        if (storage_class == spv::StorageClassPhysicalStorageBuffer && type->Opcode() == spv::OpTypeStruct) {
            // A physical storage buffer to a struct has a chance to point to itself and can't resolve a baseType
            // GLSL example:
            // layout(buffer_reference) buffer T1 {
            //     T1 b[2];
            // };
            return 0;
        }
        return GetBaseType(type);
    }
    // If we assert here, we are missing a valid base type that must be handled. Without this assert, a return value of 0 will
    // produce a hard bug to track
    assert(false);
    return 0;
}

const Instruction* Module::GetBaseTypeInstruction(const Instruction* insn) const {
    const uint32_t base_insn_id = GetBaseType(insn);
    // Will return end() if an invalid/unknown base_insn_id is returned
    return FindDef(base_insn_id);
}

// For typed pointers, return %A in:
//   %B = OpTypePointer Input %A
//   %C = OpVariable %B Input
// For untyped pointers, return %B in:
//   %C = OpUntypedVariableKHR %A Input %B
const Instruction* Module::GetVariablePointerType(const spirv::Instruction& var_insn) const {
    assert(var_insn.Opcode() == spv::OpVariable || var_insn.Opcode() == spv::OpUntypedVariableKHR);
    if (var_insn.Opcode() == spv::OpVariable) {
        const uint32_t result_type_id = var_insn.TypeId();
        const Instruction* type_pointer = FindDef(result_type_id);
        return FindDef(type_pointer->Word(3));
    } else {
        return FindDef(var_insn.Word(4));
    }
}

// Returns type_id if id has type or zero otherwise
uint32_t Module::GetTypeId(uint32_t id) const {
    const Instruction* type = FindDef(id);
    return type ? type->TypeId() : 0;
}

// Return zero if nothing is found
uint32_t Module::GetTexelComponentCount(const Instruction& insn) const {
    uint32_t texel_component_count = 0;
    switch (insn.Opcode()) {
        case spv::OpImageWrite: {
            const Instruction* texel_def = FindDef(insn.Word(3));
            const Instruction* texel_type = FindDef(texel_def->Word(1));
            texel_component_count = GetNumComponentsInBaseType(texel_type);
            break;
        }
        default:
            break;
    }
    return texel_component_count;
}

// Takes an array like [3][2][4] and returns 24
// If not an array, returns 1
uint32_t Module::GetFlattenArraySize(const Instruction& insn) const {
    uint32_t array_size = 1;
    if (insn.Opcode() == spv::OpTypeArray) {
        array_size = GetConstantValueById(insn.Word(3));
        const Instruction* element_insn = FindDef(insn.Word(2));
        if (element_insn->Opcode() == spv::OpTypeArray) {
            array_size *= GetFlattenArraySize(*element_insn);
        }
    }
    return array_size;
}

AtomicInstructionInfo Module::GetAtomicInfo(const Instruction& insn) const {
    AtomicInstructionInfo info;

    // All atomics have a pointer referenced
    const uint32_t pointer_index = insn.Opcode() == spv::OpAtomicStore ? 1 : 3;
    const Instruction* access = FindDef(insn.Word(pointer_index));
    const Instruction* pointer = FindDef(access->Word(1));
    info.storage_class = pointer->StorageClass();

    const bool is_untyped = (pointer->Opcode() == spv::OpTypeUntypedPointerKHR);

    const Instruction* data_type = nullptr;
    if (is_untyped) {
        if (insn.Opcode() == spv::OpAtomicStore) {
            const Instruction* value_id = FindDef(insn.Word(4));
            data_type = FindDef(value_id->TypeId());
        } else {
            data_type = FindDef(insn.TypeId());
        }
    } else {
        data_type = FindDef(pointer->Word(3));
    }

    if (data_type->IsVector()) {
        info.vector_size = GetNumComponentsInBaseType(data_type);
        data_type = FindDef(data_type->Word(2));
    }

    info.type = data_type->Opcode();
    info.bit_width = data_type->GetBitWidth();

    return info;
}

spv::StorageClass Module::StorageClass(const Instruction& insn) const {
    spv::StorageClass storage_class = spv::StorageClassMax;
    uint32_t ptr_id = 0;
    // TODO: this could be expanded to many more opcodes,
    // but only contains minimally necessary ones right now.
    switch (insn.Opcode()) {
        case spv::OpVariable:
        case spv::OpUntypedVariableKHR:
        case spv::OpTypePointer:
        case spv::OpTypeForwardPointer:
        case spv::OpTypeUntypedPointerKHR:
            storage_class = insn.StorageClass();
            break;
        case spv::OpLoad:
        case spv::OpAtomicLoad:
        case spv::OpAtomicExchange:
        case spv::OpAtomicCompareExchange:
        case spv::OpAtomicIIncrement:
        case spv::OpAtomicIDecrement:
        case spv::OpAtomicIAdd:
        case spv::OpAtomicISub:
        case spv::OpAtomicSMin:
        case spv::OpAtomicSMax:
        case spv::OpAtomicUMin:
        case spv::OpAtomicUMax:
        case spv::OpAtomicAnd:
        case spv::OpAtomicOr:
        case spv::OpAtomicFMinEXT:
        case spv::OpAtomicFMaxEXT:
        case spv::OpAtomicFAddEXT:
            ptr_id = insn.Word(3);
            break;
        case spv::OpStore:
        case spv::OpAtomicStore:
            ptr_id = insn.Word(1);
            break;
        default:
            break;
    }

    if (ptr_id != 0) {
        const uint32_t ptr_ty_id = GetTypeId(ptr_id);
        const Instruction* ptr_insn = FindDef(ptr_ty_id);
        storage_class = ptr_insn->StorageClass();
    }

    return storage_class;
}

bool Module::UsesStorageCapabilityStorageClass(const Instruction& insn) const {
    switch (StorageClass(insn)) {
        case spv::StorageClassStorageBuffer:
        case spv::StorageClassPhysicalStorageBuffer:
        case spv::StorageClassShaderRecordBufferKHR:
        case spv::StorageClassUniform:
        case spv::StorageClassPushConstant:
        case spv::StorageClassInput:
        case spv::StorageClassOutput:
        case spv::StorageClassWorkgroup:  // with additional feature
            return true;
        default:
            return false;
    }
}

}  // namespace spirv

namespace vvl {
// Need to allow a way to not waste time copying over to spirv::Module::words_ when we don't want to store the SPIR-V
std::shared_ptr<spirv::Module> CreateSpirvModuleState(size_t codeSize, const uint32_t* pCode, const GlobalSettings& global_settings,
                                                      spirv::StatelessData* stateless_data) {
    const bool is_valid_spirv = (pCode && pCode[0] == spv::MagicNumber && IsIntegerMultipleOf(codeSize, 4));
    if (!global_settings.spirv_store) {
        return std::make_shared<spirv::Module>(is_valid_spirv);
    }
    return std::make_shared<spirv::Module>(codeSize, pCode, is_valid_spirv, global_settings.spirv_parse, stateless_data);
}
}  // namespace vvl
