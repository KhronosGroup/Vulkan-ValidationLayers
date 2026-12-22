/* Copyright (c) 2024-2026 LunarG, Inc.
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

#include "pass.h"
#include <vulkan/vulkan_core.h>
#include <cstdint>
#include <spirv/unified1/spirv.hpp>
#include "cooperative_matrix.h"
#include "function_basic_block.h"
#include "generated/spirv_grammar_helper.h"
#include "link.h"
#include "state_tracker/shader_instruction.h"
#include "module.h"
#include "gpuav/shaders/gpuav_error_codes.h"
#include "gpuav/shaders/gpuav_error_buffer.h"
#include "type_manager.h"

namespace gpuav {
namespace spirv {

Pass::Pass(Module& module, const OfflineModule& offline)
    : module_(module), type_manager_(module_.type_manager_), link_info_(offline) {}

bool Pass::Run() {
    const bool modified = Instrument();
    if (module_.settings_.print_debug_info) {
        PrintDebugInfo();
    }
    if (modified) {
        PostProcess();
    }

    // Detect if any functions were applied that we need to add now
    if (modified && !link_info_.functions.empty()) {
        module_.link_infos_.emplace_back(link_info_);
    }
    return modified;
}

// Special function to map to the internal representation of the execution models used for GenerateStageMessage()
static uint32_t GetNormalizedExecutionModel(VkShaderStageFlagBits shader_stage) {
    switch (shader_stage) {
        case VK_SHADER_STAGE_VERTEX_BIT:
            return shader::kExecutionModel_Vertex;
        case VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT:
            return shader::kExecutionModel_TessellationControl;
        case VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT:
            return shader::kExecutionModel_TessellationEvaluation;
        case VK_SHADER_STAGE_GEOMETRY_BIT:
            return shader::kExecutionModel_Geometry;
        case VK_SHADER_STAGE_FRAGMENT_BIT:
            return shader::kExecutionModel_Fragment;
        case VK_SHADER_STAGE_COMPUTE_BIT:
            return shader::kExecutionModel_GLCompute;
        case VK_SHADER_STAGE_RAYGEN_BIT_KHR:
            return shader::kExecutionModel_RayGenerationKHR;
        case VK_SHADER_STAGE_ANY_HIT_BIT_KHR:
            return shader::kExecutionModel_AnyHitKHR;
        case VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR:
            return shader::kExecutionModel_ClosestHitKHR;
        case VK_SHADER_STAGE_MISS_BIT_KHR:
            return shader::kExecutionModel_MissKHR;
        case VK_SHADER_STAGE_INTERSECTION_BIT_KHR:
            return shader::kExecutionModel_IntersectionKHR;
        case VK_SHADER_STAGE_CALLABLE_BIT_KHR:
            return shader::kExecutionModel_CallableKHR;
        case VK_SHADER_STAGE_TASK_BIT_EXT:
            return shader::kExecutionModel_TaskEXT;
        case VK_SHADER_STAGE_MESH_BIT_EXT:
            return shader::kExecutionModel_MeshEXT;
        case VK_SHADER_STAGE_SUBPASS_SHADING_BIT_HUAWEI:
        case VK_SHADER_STAGE_CLUSTER_CULLING_BIT_HUAWEI:
        case VK_SHADER_STAGE_ALL_GRAPHICS:
        case VK_SHADER_STAGE_ALL:
            break;
    }
    return shader::kExecutionModel_Unknown;
}

// To reduce having to load this information every time we do a OpFunctionCall, instead just create it once per Function block and
// reference it each time
uint32_t Pass::GetStageInfo(Function& function, const BasicBlock& target_block_it, InstructionIt& out_inst_it) {
    // Cached so only need to compute this once
    if (function.stage_info_id_ != 0) {
        return function.stage_info_id_;
    }

    // Save original for later to restore
    const Instruction& target_instruction = *out_inst_it->get();

    BasicBlock& block = function.GetFirstBlock();
    InstructionIt inst_it = block.GetFirstInjectableInstrution();

    // Stage info is always passed in as a uvec4
    const Type& uint32_type = type_manager_.GetTypeInt(32, false);
    const Type& uvec4_type = type_manager_.GetTypeVector(uint32_type, 4);
    const uint32_t uint32_0_id = type_manager_.GetConstantZeroUint32().Id();
    uint32_t stage_info[4] = {uint32_0_id, uint32_0_id, uint32_0_id, uint32_0_id};

    const uint32_t execution_model = GetNormalizedExecutionModel(module_.interface_.entry_point_stage);
    stage_info[0] = type_manager_.GetConstantUInt32(execution_model).Id();

    // Gets BuiltIn variable and creates a valid OpLoad of it
    auto create_load = [this, &block, &inst_it](spv::BuiltIn built_in) {
        const Variable& variable = module_.GetBuiltInVariable(built_in);
        const Type* pointer_type = variable.PointerType(type_manager_);
        const uint32_t load_id = module_.TakeNextId();
        block.CreateInstruction(spv::OpLoad, {pointer_type->Id(), load_id, variable.Id()}, &inst_it);
        return load_id;
    };

    switch (module_.interface_.entry_point_stage) {
        case VK_SHADER_STAGE_VERTEX_BIT: {
            uint32_t load_id = create_load(spv::BuiltInVertexIndex);
            stage_info[1] = CastToUint32(load_id, block, &inst_it);
            load_id = create_load(spv::BuiltInInstanceIndex);
            stage_info[2] = CastToUint32(load_id, block, &inst_it);
        } break;
        case VK_SHADER_STAGE_FRAGMENT_BIT: {
            const uint32_t load_id = create_load(spv::BuiltInFragCoord);
            // convert vec4 to uvec4
            const uint32_t bitcast_id = module_.TakeNextId();
            block.CreateInstruction(spv::OpBitcast, {uvec4_type.Id(), bitcast_id, load_id}, &inst_it);

            for (uint32_t i = 0; i < 2; i++) {
                const uint32_t extract_id = module_.TakeNextId();
                block.CreateInstruction(spv::OpCompositeExtract, {uint32_type.Id(), extract_id, bitcast_id, i}, &inst_it);
                stage_info[i + 1] = extract_id;
            }
        } break;
        case VK_SHADER_STAGE_RAYGEN_BIT_KHR:
        case VK_SHADER_STAGE_ANY_HIT_BIT_KHR:
        case VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR:
        case VK_SHADER_STAGE_MISS_BIT_KHR:
        case VK_SHADER_STAGE_INTERSECTION_BIT_KHR:
        case VK_SHADER_STAGE_CALLABLE_BIT_KHR: {
            const uint32_t load_id = create_load(spv::BuiltInLaunchIdKHR);

            for (uint32_t i = 0; i < 3; i++) {
                const uint32_t extract_id = module_.TakeNextId();
                block.CreateInstruction(spv::OpCompositeExtract, {uint32_type.Id(), extract_id, load_id, i}, &inst_it);
                stage_info[i + 1] = extract_id;
            }
        } break;
        case VK_SHADER_STAGE_COMPUTE_BIT:
        case VK_SHADER_STAGE_TASK_BIT_NV:
        case VK_SHADER_STAGE_MESH_BIT_NV: {
            // This can be both a uvec3 or ivec3 so need to cast if ivec3
            const Variable& variable = module_.GetBuiltInVariable(spv::BuiltInGlobalInvocationId);
            const Type* pointer_type = variable.PointerType(type_manager_);
            const uint32_t load_id = module_.TakeNextId();
            block.CreateInstruction(spv::OpLoad, {pointer_type->Id(), load_id, variable.Id()}, &inst_it);
            uint32_t final_load_id = load_id;

            if (pointer_type->IsIVec3(type_manager_)) {
                const Type& vec3_type = type_manager_.GetTypeVector(uint32_type, 3);
                final_load_id = module_.TakeNextId();
                block.CreateInstruction(spv::OpBitcast, {vec3_type.Id(), final_load_id, load_id}, &inst_it);
            }

            for (uint32_t i = 0; i < 3; i++) {
                const uint32_t extract_id = module_.TakeNextId();
                block.CreateInstruction(spv::OpCompositeExtract, {uint32_type.Id(), extract_id, final_load_id, i}, &inst_it);
                stage_info[i + 1] = extract_id;
            }
        } break;
        case VK_SHADER_STAGE_GEOMETRY_BIT: {
            const uint32_t primitive_id = create_load(spv::BuiltInPrimitiveId);
            stage_info[1] = CastToUint32(primitive_id, block, &inst_it);
            const uint32_t load_id = create_load(spv::BuiltInInvocationId);
            stage_info[2] = CastToUint32(load_id, block, &inst_it);
        } break;
        case VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT: {
            const uint32_t load_id = create_load(spv::BuiltInInvocationId);
            stage_info[1] = CastToUint32(load_id, block, &inst_it);
            const uint32_t primitive_id = create_load(spv::BuiltInPrimitiveId);
            stage_info[2] = CastToUint32(primitive_id, block, &inst_it);
        } break;
        case VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT: {
            const uint32_t primitive_id = create_load(spv::BuiltInPrimitiveId);
            stage_info[1] = CastToUint32(primitive_id, block, &inst_it);

            // convert vec3 to uvec3
            const Type& uvec3_type = type_manager_.GetTypeVector(uint32_type, 3);
            const uint32_t load_id = create_load(spv::BuiltInTessCoord);
            const uint32_t bitcast_id = module_.TakeNextId();
            block.CreateInstruction(spv::OpBitcast, {uvec3_type.Id(), bitcast_id, load_id}, &inst_it);

            // TessCoord.uv values from it
            for (uint32_t i = 0; i < 2; i++) {
                const uint32_t extract_id = module_.TakeNextId();
                block.CreateInstruction(spv::OpCompositeExtract, {uint32_type.Id(), extract_id, bitcast_id, i}, &inst_it);
                stage_info[i + 2] = extract_id;
            }
        } break;
        default:
            module_.InternalError(Name(), "GetStageInfo has unsupported stage");
            break;
    }

    function.stage_info_id_ = module_.TakeNextId();
    block.CreateInstruction(spv::OpCompositeConstruct,
                            {uvec4_type.Id(), function.stage_info_id_, stage_info[0], stage_info[1], stage_info[2], stage_info[3]},
                            &inst_it);

    function.stage_info_x_id_ = stage_info[0];
    function.stage_info_y_id_ = stage_info[1];
    function.stage_info_z_id_ = stage_info[2];
    function.stage_info_w_id_ = stage_info[3];

    // because we are injecting things in the first block, there is a chance we just destroyed the iterator if the target
    // instruction was also in the first block, so need to regain it for the caller
    if (target_block_it.GetLabelId() == block.GetLabelId()) {
        out_inst_it = FindTargetInstruction(block, target_instruction);
    }

    return function.stage_info_id_;
}

// In an ideal world, this would be baked into the Type class when we construct it. The core issue is OpTypeMatrix size can be
// different depending where it is used. Because of this, we need to have a higher level view what is going on in order to correctly
// figure out the size of a given type.
uint32_t Pass::FindTypeByteSize(uint32_t type_id, uint32_t matrix_stride, bool col_major, bool in_matrix) const {
    const Type& type = *type_manager_.FindTypeById(type_id);
    switch (type.spv_type_) {
        case SpvType::kPointer:
            return 8;  // Assuming PhysicalStorageBuffer pointer
            break;
        case SpvType::kMatrix: {
            if (matrix_stride == 0) {
                module_.InternalError("FindTypeByteSize", "missing matrix stride");
            }
            if (col_major) {
                return type.meta_.matrix.component_count * matrix_stride;
            } else {
                const Type* vector_type = type_manager_.FindTypeById(type.inst_.Word(2));
                return vector_type->meta_.vector.component_count * matrix_stride;
            }
        }
        case SpvType::kVector: {
            uint32_t size = type.meta_.vector.component_count;
            const Type* component_type = type_manager_.FindTypeById(type.inst_.Word(2));
            // if vector in row major matrix, the vector is strided so return the number of bytes spanned by the vector
            if (in_matrix && !col_major && matrix_stride > 0) {
                return (size - 1) * matrix_stride + FindTypeByteSize(component_type->Id());
            } else if (component_type->spv_type_ == SpvType::kFloat || component_type->spv_type_ == SpvType::kInt) {
                const uint32_t width = component_type->meta_.scalar.bit_width;
                size *= width;
            } else {
                module_.InternalError("FindTypeByteSize", "unexpected vector type");
            }
            return size / 8;
        }
        case SpvType::kFloat:
        case SpvType::kInt: {
            return type.meta_.scalar.bit_width / 8u;
        }
        case SpvType::kArray: {
            const uint32_t array_stride = module_.GetDecoration(type_id, spv::DecorationArrayStride)->Word(3);
            return type.meta_.array.length * array_stride;
        }
        case SpvType::kStruct: {
            const uint32_t struct_length = type.inst_.Length() - 2;
            const uint32_t struct_id = type.inst_.ResultId();
            // We do our best to find the "size" of the struct (see https://gitlab.khronos.org/spirv/SPIR-V/-/issues/763)
            uint32_t highest_element_index = 0;
            uint32_t highest_element_offset = 0;

            for (uint32_t i = 0; i < struct_length; i++) {
                for (const auto& annotation : module_.annotations_) {
                    if (annotation->Opcode() == spv::OpMemberDecorate && annotation->Word(1) == struct_id &&
                        annotation->Word(2) == i && spv::Decoration(annotation->Word(3)) == spv::DecorationOffset) {
                        const uint32_t member_offset = annotation->Word(4);
                        if (member_offset > highest_element_offset) {
                            highest_element_index = i;
                            highest_element_offset = member_offset;
                        }
                        break;
                    }
                }
            }

            const uint32_t last_offset_id = type.inst_.Operand(highest_element_index);
            const Type* last_offset_type = type_manager_.FindTypeById(last_offset_id);
            uint32_t highest_element_size = 0;
            if (last_offset_type->spv_type_ == SpvType::kMatrix) {
                // TODO - We need a better way to handle Matrix at the end of structs
                const Instruction* decoration_matrix_stride =
                    module_.GetMemberDecoration(struct_id, highest_element_index, spv::DecorationMatrixStride);
                matrix_stride = decoration_matrix_stride ? decoration_matrix_stride->Word(4) : 0;
                const Instruction* decoration_col_major =
                    module_.GetMemberDecoration(struct_id, highest_element_index, spv::DecorationColMajor);
                col_major = decoration_col_major != nullptr;
                highest_element_size = FindTypeByteSize(last_offset_id, matrix_stride, col_major, true);
            } else {
                highest_element_size = FindTypeByteSize(last_offset_id);
            }
            return highest_element_offset + highest_element_size;
        }
        default:
            break;
    }
    return 1;
}

// Find outermost buffer type and its access chain index.
// Because access chains indexes can be runtime values, we need to build arithmetic logic in the SPIR-V to get the runtime value of
// the indexing
uint32_t Pass::GetLastByte(const AccessPath& access_path, BasicBlock& block, InstructionIt* inst_it) {
    assert(!access_path.ac_indexes.empty());
    uint32_t current_type_id = 0;
    auto index_it = access_path.ac_indexes.begin();

    const Type& descriptor_type = *access_path.pointer_type;
    if (descriptor_type.IsArray()) {
        current_type_id = descriptor_type.inst_.Operand(0);
        ++index_it;  // this jumps over the array of descriptors so we first start on the descriptor itself
    } else if (descriptor_type.spv_type_ == SpvType::kStruct) {
        current_type_id = descriptor_type.Id();
    } else {
        module_.InternalError(Name(), "GetLastByte has unexpected descriptor type");
        return 0;
    }

    const uint32_t uint32_type_id = type_manager_.GetTypeInt(32, false).Id();

    // instruction that will have calculated the sum of the byte offset
    uint32_t sum_id = 0;

    uint32_t matrix_stride = 0;
    bool col_major = false;
    uint32_t matrix_stride_id = 0;
    bool in_matrix = false;

    // This loop gets use to the last element, so if we have something like
    //
    // Struct foo {
    //   uint a; // 4 bytes
    //   vec4 b; // 16 bytes
    //   float c; <--- accessing
    // }
    //
    // it will get us to 20 bytes
    for (; index_it != access_path.ac_indexes.end(); ++index_it) {
        const uint32_t ac_index_id = *index_it;
        uint32_t current_offset_id = 0;

        const Type* current_type = type_manager_.FindTypeById(current_type_id);
        switch (current_type->spv_type_) {
            case SpvType::kArray:
            case SpvType::kRuntimeArray: {
                // Get array stride and multiply by current index
                const uint32_t array_stride = module_.GetDecoration(current_type_id, spv::DecorationArrayStride)->Word(3);
                const uint32_t array_stride_id = type_manager_.GetConstantUInt32(array_stride).Id();
                const uint32_t ac_index_id_32 = ConvertTo32(ac_index_id, block, inst_it);

                current_offset_id = module_.TakeNextId();
                block.CreateInstruction(spv::OpIMul, {uint32_type_id, current_offset_id, array_stride_id, ac_index_id_32}, inst_it);

                // Get element type for next step
                current_type_id = current_type->inst_.Operand(0);
            } break;
            case SpvType::kMatrix: {
                if (matrix_stride == 0) {
                    module_.InternalError(Name(), "GetLastByte is missing matrix stride");
                }
                matrix_stride_id = type_manager_.GetConstantUInt32(matrix_stride).Id();
                uint32_t vec_type_id = current_type->inst_.Operand(0);

                // If column major, multiply column index by matrix stride, otherwise by vector component size and save matrix
                // stride for vector (row) index
                uint32_t col_stride_id = 0;
                if (col_major) {
                    col_stride_id = matrix_stride_id;
                } else {
                    const uint32_t component_type_id = type_manager_.FindTypeById(vec_type_id)->inst_.Operand(0);
                    const uint32_t col_stride = FindTypeByteSize(component_type_id);
                    col_stride_id = type_manager_.GetConstantUInt32(col_stride).Id();
                }

                const uint32_t ac_index_id_32 = ConvertTo32(ac_index_id, block, inst_it);
                current_offset_id = module_.TakeNextId();
                block.CreateInstruction(spv::OpIMul, {uint32_type_id, current_offset_id, col_stride_id, ac_index_id_32}, inst_it);

                // Get element type for next step
                current_type_id = vec_type_id;
                in_matrix = true;
            } break;
            case SpvType::kVector: {
                // If inside a row major matrix type, multiply index by matrix stride,
                // else multiply by component size
                const uint32_t component_type_id = current_type->inst_.Operand(0);
                const uint32_t ac_index_id_32 = ConvertTo32(ac_index_id, block, inst_it);
                if (in_matrix && !col_major) {
                    current_offset_id = module_.TakeNextId();
                    block.CreateInstruction(spv::OpIMul, {uint32_type_id, current_offset_id, matrix_stride_id, ac_index_id_32},
                                            inst_it);
                } else {
                    const uint32_t component_type_size = FindTypeByteSize(component_type_id);
                    const uint32_t size_id = type_manager_.GetConstantUInt32(component_type_size).Id();

                    current_offset_id = module_.TakeNextId();
                    block.CreateInstruction(spv::OpIMul, {uint32_type_id, current_offset_id, size_id, ac_index_id_32}, inst_it);
                }
                // Get element type for next step
                current_type_id = component_type_id;
            } break;
            case SpvType::kStruct: {
                // Get buffer byte offset for the referenced member
                const Constant* member_constant = type_manager_.FindConstantById(ac_index_id);
                assert(!member_constant->is_spec_constant_);
                uint32_t member_index = member_constant->inst_.Operand(0);
                uint32_t member_offset = module_.GetMemberDecoration(current_type_id, member_index, spv::DecorationOffset)->Word(4);
                current_offset_id = type_manager_.GetConstantUInt32(member_offset).Id();

                // Look for matrix stride for this member if there is one. The matrix
                // stride is not on the matrix type, but in a OpMemberDecorate on the
                // enclosing struct type at the member index. If none found, reset
                // stride to 0.
                const Instruction* decoration_matrix_stride =
                    module_.GetMemberDecoration(current_type_id, member_index, spv::DecorationMatrixStride);
                matrix_stride = decoration_matrix_stride ? decoration_matrix_stride->Word(4) : 0;

                const Instruction* decoration_col_major =
                    module_.GetMemberDecoration(current_type_id, member_index, spv::DecorationColMajor);
                col_major = decoration_col_major != nullptr;

                // Get element type for next step
                current_type_id = current_type->inst_.Operand(member_index);
            } break;
            default: {
                module_.InternalError(Name(), "GetLastByte has unexpected non-composite type");
            } break;
        }

        if (sum_id == 0) {
            sum_id = current_offset_id;
        } else {
            const uint32_t new_sum_id = module_.TakeNextId();
            block.CreateInstruction(spv::OpIAdd, {uint32_type_id, new_sum_id, sum_id, current_offset_id}, inst_it);
            sum_id = new_sum_id;
        }
    }

    // Offset of the last byte inside the accessed object
    uint32_t last_byte_in_access_id = 0;

    // For CooperativeMatrix the |current_type_id| will be an Int, Float or Vector as that is the element type being accessed
    if (access_path.coop_mat.used) {
        const CooperativeMatrixAccess& coop_mat_access = access_path.coop_mat;
        // The stride here could be constant, so if it is, just use it, otherwise will need to build it via SPIR-V
        if (coop_mat_access.stride_value != 0) {
            last_byte_in_access_id = type_manager_.GetConstantUInt32(coop_mat_access.Size() - 1).Id();
        } else {
            // equation: (outer - 1) * stride * element_size + (inner * component_size - 1)
            // Stride is in units of the Pointer's pointee type, the contiguous row/column is in units of the component type
            const uint32_t outer = coop_mat_access.is_row_major ? coop_mat_access.rows : coop_mat_access.columns;
            const uint32_t inner = coop_mat_access.is_row_major ? coop_mat_access.columns : coop_mat_access.rows;
            const uint32_t outer_bytes_id = type_manager_.GetConstantUInt32((outer - 1) * coop_mat_access.element_size).Id();
            const uint32_t inner_last_byte_id = type_manager_.GetConstantUInt32(inner * coop_mat_access.component_size - 1).Id();
            const uint32_t stride_32_id = ConvertTo32(coop_mat_access.stride_id, block, inst_it);

            const uint32_t stride_bytes_id = module_.TakeNextId();
            last_byte_in_access_id = module_.TakeNextId();
            block.CreateInstruction(spv::OpIMul, {uint32_type_id, stride_bytes_id, stride_32_id, outer_bytes_id}, inst_it);
            block.CreateInstruction(spv::OpIAdd, {uint32_type_id, last_byte_in_access_id, stride_bytes_id, inner_last_byte_id},
                                    inst_it);
        }
    } else {
        const uint32_t accessed_type_size = FindTypeByteSize(current_type_id, matrix_stride, col_major, in_matrix);
        last_byte_in_access_id = type_manager_.GetConstantUInt32(accessed_type_size - 1).Id();
    }

    const uint32_t last_byte_id = module_.TakeNextId();
    block.CreateInstruction(spv::OpIAdd, {uint32_type_id, last_byte_id, sum_id, last_byte_in_access_id}, inst_it);
    return last_byte_id;
}

// Finds the range of bytes into the struct an instruction would access
// If it is a non-constant value, will return an empty range to indicate its a runtime value
//
// If shader looks for 'b' in a descriptor like
//
// struct X {
//    uint a;
//    uint b;
//    uint c;
// }
//
// it will return [4, 8) because it covers [4, 7] bytes of the descriptor
// (This matches the GetLastByte() check)
vvl::range<uint32_t> Pass::FindOffsetInStruct(uint32_t struct_id, const CooperativeMatrixAccess* coop_mat_access,
                                              bool is_descriptor_array, const std::vector<uint32_t>& ac_indexes) const {
    assert(!ac_indexes.empty());
    uint32_t last_byte_offset = 0;
    auto index_it = ac_indexes.begin();

    if (is_descriptor_array) {
        ++index_it;  // this jumps over the array of descriptors so we first start on the descriptor itself
    }

    uint32_t known_access_size = 0;
    if (coop_mat_access && coop_mat_access->used) {
        known_access_size = coop_mat_access->Size();
        if (known_access_size == 0) {
            // If size is known to be dynamic don't spend more time
            return {};
        }
    }

    uint32_t matrix_stride = 0;
    bool col_major = false;
    bool in_matrix = false;

    uint32_t current_type_id = struct_id;
    // Walk down access chains to build up the offset
    for (; index_it != ac_indexes.end(); ++index_it) {
        const uint32_t ac_index_id = *index_it;
        const Constant* index_constant = type_manager_.FindConstantById(ac_index_id);
        if (!index_constant || index_constant->inst_.Opcode() != spv::OpConstant) {
            return {};  // Access Chain has dynamic value
        }
        const uint32_t constant_value = index_constant->GetValueUint32();

        uint32_t current_offset = 0;

        const Type* current_type = type_manager_.FindTypeById(current_type_id);
        switch (current_type->spv_type_) {
            case SpvType::kArray:
            case SpvType::kRuntimeArray: {
                // Get array stride and multiply by current index
                const uint32_t array_stride = module_.GetDecoration(current_type_id, spv::DecorationArrayStride)->Word(3);
                current_offset = constant_value * array_stride;

                current_type_id = current_type->inst_.Operand(0);  // Get element type for next step
            } break;
            case SpvType::kMatrix: {
                if (matrix_stride == 0) {
                    module_.InternalError(Name(), "FindOffsetInStruct is missing matrix stride");
                }
                in_matrix = true;
                uint32_t vec_type_id = current_type->inst_.Operand(0);

                // If column major, multiply column index by matrix stride, otherwise by vector component size and save matrix
                // stride for vector (row) index
                uint32_t col_stride = 0;
                if (col_major) {
                    col_stride = matrix_stride;
                } else {
                    const uint32_t component_type_id = type_manager_.FindTypeById(vec_type_id)->inst_.Operand(0);
                    col_stride = FindTypeByteSize(component_type_id);
                }

                current_offset = constant_value * col_stride;

                current_type_id = vec_type_id;  // Get element type for next step
            } break;
            case SpvType::kVector: {
                // If inside a row major matrix type, multiply index by matrix stride,
                // else multiply by component size
                const uint32_t component_type_id = current_type->inst_.Operand(0);

                if (in_matrix && !col_major) {
                    current_offset = constant_value * matrix_stride;
                } else {
                    const uint32_t component_type_size = FindTypeByteSize(component_type_id);
                    current_offset = constant_value * component_type_size;
                }

                current_type_id = component_type_id;  // Get element type for next step
            } break;
            case SpvType::kStruct: {
                // Get buffer byte offset for the referenced member
                current_offset = module_.GetMemberDecoration(current_type_id, constant_value, spv::DecorationOffset)->Word(4);

                // Look for matrix stride for this member if there is one. The matrix
                // stride is not on the matrix type, but in a OpMemberDecorate on the
                // enclosing struct type at the member index. If none is found, reset
                // stride to 0.
                const Instruction* decoration_matrix_stride =
                    module_.GetMemberDecoration(current_type_id, constant_value, spv::DecorationMatrixStride);
                matrix_stride = decoration_matrix_stride ? decoration_matrix_stride->Word(4) : 0;

                const Instruction* decoration_col_major =
                    module_.GetMemberDecoration(current_type_id, constant_value, spv::DecorationColMajor);
                col_major = decoration_col_major != nullptr;

                current_type_id = current_type->inst_.Operand(constant_value);  // Get element type for next step
            } break;
            case SpvType::kPointer: {
                // So what this means is we have a pointer of structs, found in Slang doing something like
                //
                //     struct PerFrame {};
                //     PerFrame* bufPerFrame;
                //
                // And the first PtrAccessChain is going to try and index into.
                // There should be ArrayStride to know how large the Struct is
                const uint32_t array_stride = module_.GetDecoration(current_type_id, spv::DecorationArrayStride)->Word(3);
                current_offset = constant_value * array_stride;

                current_type_id = current_type->inst_.Word(3);  // Get pointer type
            } break;
            default: {
                module_.InternalError(Name(), "FindOffsetInStruct has unexpected non-composite type");
            } break;
        }

        last_byte_offset += current_offset;
    }

    const uint32_t first_byte_offset = last_byte_offset;

    // Add in offset of last byte of referenced object
    // Things like CooperativeMatrix will have the size calculated already
    const uint32_t accessed_type_size =
        (known_access_size != 0) ? known_access_size : FindTypeByteSize(current_type_id, matrix_stride, col_major, in_matrix);
    const uint32_t last_byte_index = accessed_type_size - 1;
    last_byte_offset += last_byte_index;

    return {first_byte_offset, last_byte_offset + 1};
}

// Generate code to convert integer id to 32bit, if needed.
uint32_t Pass::ConvertTo32(uint32_t id, BasicBlock& block, InstructionIt* inst_it) const {
    // Find type doing the indexing into the access chain
    const Type* type = type_manager_.FindTypeGlobal(*block.function_, id);
    if (!type) {
        return id;
    }
    assert(type->spv_type_ == SpvType::kInt);
    if (type->inst_.Word(2) == 32) {
        return id;
    }

    const bool is_signed = type->inst_.Word(3) != 0;
    const uint32_t new_id = module_.TakeNextId();
    const Type& uint32_type = type_manager_.GetTypeInt(32, false);
    if (is_signed) {
        block.CreateInstruction(spv::OpSConvert, {uint32_type.Id(), new_id, id}, inst_it);
    } else {
        block.CreateInstruction(spv::OpUConvert, {uint32_type.Id(), new_id, id}, inst_it);
    }
    return new_id;  // Return an id to the 32bit equivalent.
}

// Generate code to cast integer id to 32bit unsigned, if needed.
uint32_t Pass::CastToUint32(uint32_t id, BasicBlock& block, InstructionIt* inst_it) const {
    const Type* type = type_manager_.FindTypeGlobal(*block.function_, id);
    if (!type) {
        return id;
    }
    assert(type->spv_type_ == SpvType::kInt);
    const uint32_t bit_width = type->inst_.Word(2);
    const bool is_signed = type->inst_.Word(3) != 0;
    if (bit_width == 32 && !is_signed) {
        // common case, its already a uint32 so find the type, confirm, and return
        return id;
    }

    const spv::Op opcode = bit_width == 32 ? spv::OpBitcast : (is_signed ? spv::OpSConvert : spv::OpUConvert);
    const Type& uint32_type = type_manager_.GetTypeInt(32, false);
    const uint32_t new_id = module_.TakeNextId();
    block.CreateInstruction(opcode, {uint32_type.Id(), new_id, id}, inst_it);
    return new_id;
}

InstructionIt Pass::FindTargetInstruction(BasicBlock& block, const Instruction& target_instruction) const {
    const uint32_t target_id = target_instruction.ResultId();
    for (auto inst_it = block.instructions_.begin(); inst_it != block.instructions_.end(); ++inst_it) {
        // This has to re-loop the entire block to find the instruction, using the ResultID, we can quickly compare
        if ((*inst_it)->ResultId() == target_id) {
            // Things like OpStore will have a result id of zero, so need to do deep instruction comparison
            if (*(*inst_it) == target_instruction) {
                return inst_it;
            }
        }
    }

    module_.InternalError(Name(), "failed to find instruction");
    return block.instructions_.end();
}

bool Pass::MaxInstrumentationsCountReached() const {
    return (module_.settings_.max_instrumentations_count != 0) &&
           (instrumentations_count_ >= module_.settings_.max_instrumentations_count);
}

// A type of common pass that will inject a function call and link it up later,
// We will have wrap the checks to be safe from bad values crashing things
// For OpStore we will just ignore the store if it is invalid, example:
// Before:
//     bda.data[index] = value;
// After:
//    if (isValid(bda.data, index)) {
//         bda.data[index] = value;
//    }
//
// For OpLoad we replace the value with Zero (via Phi node) if it is invalid, example
// Before:
//     int X = bda.data[index];
//     int Y = bda.data[X];
// After:
//    if (isValid(bda.data, index)) {
//         int X = bda.data[index];
//    } else {
//         int X = 0;
//    }
//    if (isValid(bda.data, X)) {
//         int Y = bda.data[X];
//    } else {
//         int Y = 0;
//    }
InjectConditionalData Pass::InjectFunctionPre(Function& function, const BasicBlockIt original_block_it, InstructionIt inst_it) {
    // We turn the block into 4 separate blocks
    BasicBlock& original_block = **original_block_it;
    const uint32_t original_label = original_block.GetLabelId();
    if (original_block.IsLoopHeader()) {
        SplitLoopHeader(function, original_block_it, inst_it);
    }

    // Done before splitting the block as it might inject into the first block and needs to fix up inst_it
    const bool shader_abort = module_.settings_.shader_abort;
    const uint32_t stage_info_id = shader_abort ? GetStageInfo(function, original_block, inst_it) : 0;

    // Where we call targeted instruction if it is valid
    BasicBlockIt valid_block_it = function.InsertNewBlock(original_block_it);
    BasicBlock& valid_block = **valid_block_it;
    const uint32_t valid_block_label = valid_block.GetLabelId();

    // will be an empty block, used for the Phi node, even if no result, create for simplicity
    BasicBlockIt invalid_block_it = function.InsertNewBlock(valid_block_it);
    BasicBlock& invalid_block = **invalid_block_it;
    const uint32_t invalid_block_label = invalid_block.GetLabelId();

    // All the remaining block instructions after targeted instruction
    BasicBlockIt merge_block_it = function.InsertNewBlock(invalid_block_it);
    BasicBlock& merge_block = **merge_block_it;
    const uint32_t merge_block_label = merge_block.GetLabelId();

    // need to preserve the control-flow of how things, like a OpPhi, are accessed from a predecessor block
    function.ReplaceAllUsesWith(original_label, merge_block_label);

    // Move the targeted instruction to a valid block
    const Instruction& target_inst = *valid_block.instructions_.emplace_back(std::move(*inst_it));
    inst_it = original_block.instructions_.erase(inst_it);
    valid_block.CreateInstruction(spv::OpBranch, {merge_block_label});

    // If there is a result, we need to create an additional BasicBlock to hold the |else| case, then after we create a Phi node to
    // hold the result
    const uint32_t target_inst_id = target_inst.ResultId();
    if (shader_abort) {
        CreateAbortBlock(invalid_block, stage_info_id);
    } else if (target_inst_id != 0) {
        const uint32_t phi_id = module_.TakeNextId();
        const Type& phi_type = *type_manager_.FindTypeById(target_inst.TypeId());
        uint32_t null_id = 0;
        // Can't create ConstantNull of pointer type, so convert uint64 zero to pointer
        if (phi_type.spv_type_ == SpvType::kPointer) {
            const Type& uint64_type = type_manager_.GetTypeInt(64, false);
            const Constant& null_constant = type_manager_.GetConstantNull(uint64_type);
            null_id = module_.TakeNextId();
            // We need to put any intermittent instructions here so Phi is first in the merge block
            invalid_block.CreateInstruction(spv::OpConvertUToPtr, {phi_type.Id(), null_id, null_constant.Id()});
            module_.AddCapability(spv::CapabilityInt64);
        } else if (phi_type.spv_type_ == SpvType::kAccelerationStructureKHR) {
            // Can't create ConstantNull of acceleration structure type either, so convert uvec2 zero (no Int64 needed)
            const Type& uvec2_type = type_manager_.GetTypeVector(type_manager_.GetTypeInt(32, false), 2);
            const Constant& null_constant = type_manager_.GetConstantNull(uvec2_type);
            null_id = module_.TakeNextId();
            invalid_block.CreateInstruction(spv::OpConvertUToAccelerationStructureKHR,
                                            {phi_type.Id(), null_id, null_constant.Id()});
        } else {
            if ((phi_type.spv_type_ == SpvType::kInt || phi_type.spv_type_ == SpvType::kFloat) &&
                phi_type.meta_.scalar.bit_width < 32) {
                // You can't make a constant of a 8-int, 16-int, 16-float without having the capability
                // The only way this situation occurs if they use something like
                //     OpCapability StorageBuffer8BitAccess
                // but there is not explicit Int8
                // It should be more than safe to inject it for them
                spv::Capability capability = (phi_type.spv_type_ == SpvType::kFloat)   ? spv::CapabilityFloat16
                                             : (phi_type.meta_.scalar.bit_width == 16) ? spv::CapabilityInt16
                                                                                       : spv::CapabilityInt8;
                module_.AddCapability(capability);
            }

            null_id = type_manager_.GetConstantNull(phi_type).Id();
        }

        // replace before creating instruction, otherwise will over-write itself
        function.ReplaceAllUsesWith(target_inst_id, phi_id);
        module_.ReplaceAccessPathIds(target_inst_id, phi_id);
        merge_block.CreateInstruction(spv::OpPhi,
                                      {phi_type.Id(), phi_id, target_inst_id, valid_block_label, null_id, invalid_block_label});
    }

    if (!shader_abort) {
        // When skipping some instructions, we need something valid to replace it
        if (target_inst.Opcode() == spv::OpRayQueryInitializeKHR) {
            // Currently assume the RayQuery object was valid already
            // The AS object is not, as it might have been loaded from an invalid descriptor, so use a null one
            const Type& uvec2_type = type_manager_.GetTypeVector(type_manager_.GetTypeInt(32, false), 2);
            const Constant& null_constant = type_manager_.GetConstantNull(uvec2_type);
            const uint32_t null_as_id = module_.TakeNextId();
            invalid_block.CreateInstruction(spv::OpConvertUToAccelerationStructureKHR,
                                            {type_manager_.GetTypeAccelerationStructure().Id(), null_as_id, null_constant.Id()});

            const uint32_t uint32_0_id = type_manager_.GetConstantZeroUint32().Id();
            const uint32_t float32_0_id = type_manager_.GetConstantZeroFloat32().Id();
            const uint32_t vec3_0_id = type_manager_.GetConstantZeroVec3().Id();
            invalid_block.CreateInstruction(
                spv::OpRayQueryInitializeKHR,
                {target_inst.Operand(0), null_as_id, uint32_0_id, uint32_0_id, vec3_0_id, float32_0_id, vec3_0_id, float32_0_id});
        }

        invalid_block.CreateInstruction(spv::OpBranch, {merge_block_label});
    }

    // move all remaining instructions to the newly created merge block
    merge_block.instructions_.insert(merge_block.instructions_.end(), std::make_move_iterator(inst_it),
                                     std::make_move_iterator(original_block.instructions_.end()));
    original_block.instructions_.erase(inst_it, original_block.instructions_.end());

    CloneSampledImages(original_block, valid_block);
    CloneSampledImages(original_block, merge_block);

    return InjectConditionalData{merge_block_label, valid_block_label, invalid_block_label, 0, merge_block_it};
}

// "All OpSampledImage instructions must be in the same block in which their Result <id> are consumed"
// Splitting a block can move a consumer away from its OpSampledImage, so recreate the OpSampledImage in front of the consumer
void Pass::CloneSampledImages(const BasicBlock& original_block, BasicBlock& new_block) {
    for (const auto& sampled_image : original_block.instructions_) {
        if (sampled_image->Opcode() != spv::OpSampledImage) {
            continue;
        }
        const uint32_t original_id = sampled_image->ResultId();
        uint32_t clone_id = 0;
        for (auto inst_it = new_block.instructions_.begin(); inst_it != new_block.instructions_.end(); ++inst_it) {
            for (uint32_t i = 1; clone_id == 0 && i < (*inst_it)->Length(); i++) {
                if ((*inst_it)->Word(i) == original_id) {
                    clone_id = module_.TakeNextId();
                    new_block.CreateInstruction(
                        spv::OpSampledImage,
                        {sampled_image->TypeId(), clone_id, sampled_image->Operand(0), sampled_image->Operand(1)}, &inst_it);
                }
            }
            if (clone_id != 0) {
                (*inst_it)->ReplaceOperandId(original_id, clone_id);
            }
        }
    }
}

// Don't worry, this isn't a compiler, but it is possible (but rare) to need to validate in the loop header which break when we want
// to try and wrap the check for safe mode.
//
// The issues is the loop header can't also be a selection header, so before splitting it we move the label, OpPhi and OpLoopMerge
// into a new header block placed before it. The original block (still holding the terminator) becomes a normal block in the loop
//
// here is some LLM generated ascii visual I had generated:
//
//     %header = OpLabel           %header = OpLabel
//     OpPhi                       OpPhi
//     <instructions>      ->      OpLoopMerge %merge %continue
//     OpLoopMerge                 OpBranch %body
//     OpBranchConditional         %body = OpLabel
//                                 <instructions>
//                                 OpBranchConditional
void Pass::SplitLoopHeader(Function& function, BasicBlockIt block_it, InstructionIt& inst_it) {
    BasicBlock& block = **block_it;
    InstructionList& insts = block.instructions_;
    const uint32_t header_label = block.GetLabelId();
    const uint32_t body_label = module_.TakeNextId();
    const size_t inst_index = inst_it - insts.begin();

    auto header = std::make_unique<BasicBlock>(std::move(insts[0]));
    header->function_ = &function;
    size_t moved_count = 1;
    while (insts[moved_count]->Opcode() == spv::OpPhi) {
        header->instructions_.push_back(std::move(insts[moved_count]));
        moved_count++;
    }

    auto loop_merge_it = insts.end() - 2;
    if ((*loop_merge_it)->Word(2) == header_label) {
        // was its own continue target
        (*loop_merge_it)->UpdateWord(2, body_label);
    }
    header->instructions_.push_back(std::move(*loop_merge_it));
    header->CreateInstruction(spv::OpBranch, {body_label});
    header->loop_header_merge_target_ = block.loop_header_merge_target_;
    block.loop_header_merge_target_ = 0;

    insts.erase(loop_merge_it);
    insts.erase(insts.begin(), insts.begin() + moved_count);
    InstructionIt front = insts.begin();
    block.CreateInstruction(spv::OpLabel, {body_label}, &front);
    inst_it = insts.begin() + (inst_index - moved_count + 1);

    function.blocks_.insert(block_it, std::move(header));
}

void Pass::InjectFunctionPost(BasicBlock& original_block, const InjectConditionalData& ic_data) {
    original_block.CreateInstruction(spv::OpSelectionMerge, {ic_data.merge_block_label, spv::SelectionControlMaskNone});
    original_block.CreateInstruction(spv::OpBranchConditional,
                                     {ic_data.function_result_id, ic_data.valid_block_label, ic_data.invalid_block_label});
}

void Pass::CreateAbortBlock(BasicBlock& abort_block, uint32_t stage_info_id) {
    if (module_.abort_message_function_id_ == 0) {
        module_.abort_message_function_id_ = module_.TakeNextId();
        module_.AddCapability(spv::CapabilityAbortKHR);
        module_.AddExtension("SPV_KHR_abort");

        // Need 2 identical structs, OpAbortKHR requires an explicit layout but values can't have one
        const uint32_t uint32_type_id = type_manager_.GetTypeInt(32, false).Id();
        const std::vector<uint32_t> members(shader::kAbortMessageDwordSize, uint32_type_id);
        const uint32_t struct_word_count = uint32_t(members.size() + 2);

        {
            module_.abort_message_type_id_ = module_.TakeNextId();
            auto new_inst = std::make_unique<Instruction>(struct_word_count, spv::OpTypeStruct);
            new_inst->Fill({module_.abort_message_type_id_});
            new_inst->Fill(members);
            const Type& value_type = type_manager_.AddType(std::move(new_inst), SpvType::kStruct);
            type_manager_.AddStructTypeForLinking(&value_type);
        }

        // The OpAbortKHR Message Type
        {
            module_.abort_message_layout_type_id_ = module_.TakeNextId();
            auto new_inst = std::make_unique<Instruction>(struct_word_count, spv::OpTypeStruct);
            new_inst->Fill({module_.abort_message_layout_type_id_});
            new_inst->Fill(members);
            type_manager_.AddType(std::move(new_inst), SpvType::kStruct);
            for (uint32_t i = 0; i < shader::kAbortMessageDwordSize; i++) {
                module_.AddMemberDecoration(module_.abort_message_layout_type_id_, i, spv::DecorationOffset, {i * 4});
            }
        }
    }

    // Still need the error payload variable the check function writes to
    module_.need_log_error_ = true;

    const uint32_t message_id = module_.TakeNextId();
    abort_block.CreateInstruction(spv::OpFunctionCall,
                                  {module_.abort_message_type_id_, message_id, module_.abort_message_function_id_, stage_info_id});
    abort_block.CreateInstruction(spv::OpAbortKHR, {module_.abort_message_layout_type_id_, message_id});
}

void Pass::ControlFlow::Update(const BasicBlock& block) {
    if (in_loop) {
        if (block.GetLabelId() == merge_target_id) {
            in_loop = false;
            merge_target_id = 0;
        }
    } else if (block.IsLoopHeader()) {
        in_loop = true;
        merge_target_id = block.loop_header_merge_target_;
    }
}

// Helper for passes with multiple linked functions they may grab
// Pass in cached link_function_id and only update it the first time
uint32_t Pass::GetLinkFunction(uint32_t& link_function_id, const OfflineFunction& offline) {
    if (link_function_id == 0) {
        link_function_id = module_.TakeNextId();
        link_info_.functions.emplace_back(LinkFunction{offline, link_function_id});
    }
    return link_function_id;
}

void DescriptroIndexPushConstantAccess::Update(const Module& module, InstructionIt inst_it) {
    if (!(*inst_it)->IsNonPtrAccessChain()) {
        return;
    }

    const Variable* pc_variable = module.type_manager_.FindPushConstantVariable();
    if (!pc_variable) {
        return;  // shader doesn't use Push Constant
    }

    if ((*inst_it)->Operand(0) != pc_variable->Id()) {
        return;  // Access chain is not aimed at the Push Constant
    }

    const Constant* member_index_constant = module.type_manager_.FindConstantById((*inst_it)->Operand(1));
    if (!member_index_constant) {
        return;  // dynamic access into Push Constant (which is crazy and not likely)
    }
    const uint32_t found_member_index = member_index_constant->Id();

    // We save memory/time tracking every instruction and know from viewing SPIR-V this pattern always will look like
    // %a = OpAccessChain %ptr %pc %uint_x
    // %b = OpLoad %uint %a
    // %c = OpIAdd %uint %b %uint_y (optional)
    //
    // We use this and just do a quick look ahead for load
    const uint32_t access_chain_id = (*inst_it)->ResultId();
    inst_it++;
    if ((*inst_it)->Opcode() != spv::OpLoad || (*inst_it)->Operand(0) != access_chain_id) {
        return;
    }

    const Type* access_type = module.type_manager_.FindTypeById((*inst_it)->TypeId());
    if (!access_type || access_type->spv_type_ != SpvType::kInt) {
        return;  // might be grabbing a uvec2 or float instead we want to ignore
    }

    uint32_t found_descriptor_index_id = (*inst_it)->ResultId();
    uint32_t found_add_id_value = 0;
    inst_it++;

    if ((*inst_it)->Opcode() == spv::OpIAdd) {
        const uint32_t add_0_id = (*inst_it)->Operand(0);
        const uint32_t add_1_id = (*inst_it)->Operand(1);
        // Might be (pc + constant) or (constant + pc)
        if (add_0_id == found_descriptor_index_id) {
            found_add_id_value = add_1_id;
        } else if (add_1_id == found_descriptor_index_id) {
            found_add_id_value = add_0_id;
        } else {
            return;  // we have hit a strange case and rather be safe and exit
        }
        found_descriptor_index_id = (*inst_it)->ResultId();
    }

    next_alias_id = found_descriptor_index_id;
    if (add_id_value != found_add_id_value || member_index != found_member_index) {
        // First time seeing the Push Constant, set starting values.
        // Also if found a new uint being used, need to reset.
        descriptor_index_id = found_descriptor_index_id;
        add_id_value = found_add_id_value;
        member_index = found_member_index;
    }
}

bool FunctionDuplicateTracker::FindAndUpdate(BlockDuplicateTracker& block, uint32_t hash) {
    // Subtle, but important, if you have
    //
    // inst_post_process(hash) A
    // if (x)
    //   inst_post_process(hash) B
    //   if (x)
    //     inst_post_process(hash) C
    //
    // A, B, and C are the same, we will be adding the hash here still for B, but never add the actual OpFunctionCall, then C will
    // detect the block B is in and also do the same. This means we create a Post-Dominated chain effect without having to store any
    // list of some sort.
    auto insert_pair = block.hashes.insert(hash);
    if (!insert_pair.second) {
        return true;  // found in this block
    }

    // Here we look back and see if this block is post-dominated by something with same instrumentation already
    if (block.merge_select_predecessor != 0) {
        BlockDuplicateTracker& predecessor_tracker = blocks_[block.merge_select_predecessor];
        if (predecessor_tracker.hashes.find(hash) != predecessor_tracker.hashes.end()) {
            return true;
        }
    }
    if (block.branch_conditional_predecessor != 0) {
        BlockDuplicateTracker& predecessor_tracker = blocks_[block.branch_conditional_predecessor];
        if (predecessor_tracker.hashes.find(hash) != predecessor_tracker.hashes.end()) {
            return true;
        }
    }
    if (block.switch_cases_predecessor != 0) {
        BlockDuplicateTracker& predecessor_tracker = blocks_[block.switch_cases_predecessor];
        if (predecessor_tracker.hashes.find(hash) != predecessor_tracker.hashes.end()) {
            return true;
        }
    }

    return false;
}

// If the block is terminating, mark the post-dominated blocks
BlockDuplicateTracker& FunctionDuplicateTracker::GetAndUpdate(BasicBlock& block) {
    const uint32_t current_block_id = block.GetLabelId();

    if (block.selection_merge_target_) {
        blocks_[block.selection_merge_target_].merge_select_predecessor = current_block_id;
    }

    if (block.branch_conditional_true_) {
        blocks_[block.branch_conditional_true_].branch_conditional_predecessor = current_block_id;
    }
    if (block.branch_conditional_false_) {
        blocks_[block.branch_conditional_false_].branch_conditional_predecessor = current_block_id;
    }

    if (block.switch_default_) {
        blocks_[block.switch_default_].switch_cases_predecessor = current_block_id;
    }
    for (uint32_t switch_case_id : block.switch_cases_) {
        blocks_[switch_case_id].switch_cases_predecessor = current_block_id;
    }

    return blocks_[current_block_id];
}

}  // namespace spirv
}  // namespace gpuav