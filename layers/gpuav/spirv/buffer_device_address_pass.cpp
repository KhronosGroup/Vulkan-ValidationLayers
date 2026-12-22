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

#include "buffer_device_address_pass.h"
#include "access_path.h"
#include "containers/container_utils.h"
#include "link.h"
#include "module.h"
#include <cassert>
#include <spirv/unified1/spirv.hpp>
#include <iostream>
#include "gpuav/shaders/gpuav_error_header.h"
#include "generated/spirv_grammar_helper.h"

#include "generated/gpuav_offline_spirv.h"

namespace gpuav {
namespace spirv {

const static OfflineModule kOfflineModule = {instrumentation_buffer_device_address_comp,
                                             instrumentation_buffer_device_address_comp_size,
                                             ZeroInitializeUintPrivateVariables | UseErrorPayloadVariable};

const static OfflineFunction kOfflineFunctionRange = {"inst_buffer_device_address_range",
                                                      instrumentation_buffer_device_address_comp_function_0_offset};
const static OfflineFunction kOfflineFunctionAlign = {"inst_buffer_device_address_align",
                                                      instrumentation_buffer_device_address_comp_function_1_offset};

BufferDeviceAddressPass::BufferDeviceAddressPass(Module& module) : Pass(module, kOfflineModule) { module.use_bda_ = true; }

uint32_t BufferDeviceAddressPass::CreateFunctionCall(BasicBlock& block, InstructionIt* inst_it, const InstructionMeta& meta) {
    // The Pointer ID Operand is always the first operand for Load/Store/Atomics
    // We can just take it and cast to a uint64 here to examine the ptr value
    const uint32_t pointer_id = meta.target_instruction->Operand(0);

    // Convert reference pointer to uint64
    const Type& uint64_type = type_manager_.GetTypeInt(64, 0);
    const uint32_t address_id = module_.TakeNextId();
    block.CreateInstruction(spv::OpConvertPtrToU, {uint64_type.Id(), address_id, pointer_id}, inst_it);

    const uint32_t opcode = meta.target_instruction->Opcode();

    uint32_t access_type_value = 0;
    if (opcode == spv::OpStore) {
        access_type_value |= 1 << shader::kInst_BuffAddrAccess_PayloadShiftIsWrite;
    } else if (AtomicOperation(opcode)) {
        access_type_value |= 1 << shader::kInst_BuffAddrAccess_PayloadShiftIsAtomic;
    }
    if (meta.type_is_struct) {
        access_type_value |= 1 << shader::kInst_BuffAddrAccess_PayloadShiftIsStruct;
    }
    const Constant& access_type = type_manager_.GetConstantUInt32(access_type_value);
    const uint32_t bool_type = type_manager_.GetTypeBool().Id();

    const uint32_t inst_position = meta.target_instruction->GetPositionOffset();
    const uint32_t inst_position_id = type_manager_.CreateConstantUInt32(inst_position).Id();

    // In unsafe mode, accesses through the same pointer share one range check (see FindMergedRanges())
    const auto merged_it = block_merge_.range_sizes.find(inst_position);
    const bool merged = merged_it != block_merge_.range_sizes.end();
    // Zero if the range check of another access covers this one
    const uint32_t range_size = merged ? merged_it->second : meta.access_size;

    uint32_t function_range_result = 0;  // only take next ID if needed
    if (!merged || range_size != 0) {
        const uint32_t function_range_id = GetLinkFunction(function_range_id_, kOfflineFunctionRange);
        const uint32_t range_size_id = type_manager_.GetConstantUInt32(range_size).Id();
        function_range_result = module_.TakeNextId();
        block.CreateInstruction(
            spv::OpFunctionCall,
            {bool_type, function_range_result, function_range_id, inst_position_id, address_id, access_type.Id(), range_size_id},
            inst_it);
        range_checks_count_++;
    }

    uint32_t function_align_result = 0;
    if (!vvl::Contains(block_merge_.aligned_by_other, inst_position)) {
        const Constant& alignment_constant = type_manager_.GetConstantUInt32(meta.access_path->bda_alignment);
        function_align_result = module_.TakeNextId();
        const uint32_t function_align_id = GetLinkFunction(function_align_id_, kOfflineFunctionAlign);
        block.CreateInstruction(spv::OpFunctionCall,
                                {bool_type, function_align_result, function_align_id, inst_position_id, address_id,
                                 access_type.Id(), alignment_constant.Id()},
                                inst_it);
    }

    module_.need_log_error_ = true;

    // Will return bool that will look like (FuncRange() && FuncAlign()) { }
    if (module_.settings_.WrapCheck()) {
        const uint32_t logical_and_id = module_.TakeNextId();
        block.CreateInstruction(spv::OpLogicalAnd, {bool_type, logical_and_id, function_range_result, function_align_result},
                                inst_it);
        return logical_and_id;
    }
    return 0;  // unsafe mode, we don't care what this is
}

bool BufferDeviceAddressPass::RequiresInstrumentation(const Function& function, const Instruction& inst, InstructionMeta& meta) {
    meta.access_path = module_.GetAccessPath(function, inst);
    if (!meta.access_path || !meta.access_path->IsValidBda()) {
        return false;
    }

    // This might be an OpTypeStruct, even if some compilers are smart enough (know Mesa is) to detect only the first part of a
    // struct is loaded, we have to assume the entire struct is loaded and the entire memory is accessed (see
    // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/8089)
    meta.access_size = type_manager_.GetTypeBytesSize(*meta.access_path->access_type);
    // Will mark this is a struct access to inform the user
    meta.type_is_struct = meta.access_path->access_type->spv_type_ == SpvType::kStruct;

    meta.target_instruction = &inst;
    return true;
}

// Only accesses from the same pointer can share a range check, if we can't tell they are the same, keep them separate.
// This returns an ID that is the same for two pointers we know have the same value
// https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12629#issuecomment-4904640251
//
// This is only in the BDA pass, not AccessPath.
// AccessPath describes a single access on its own and is used by every pass,
// this needs the state of the block being instrumented (stores and loads seen so far)
// and is only used to decide if two BDA accesses can share a range check.
uint32_t BufferDeviceAddressPass::GetPointerKey(const Function& function, uint32_t pointer_id) {
    // An OpBitcast/OpConvertUToPtr of the same value is the same pointer (vkd3d-proton will bitcast for every access)
    const Instruction* pointer_inst = function.FindInstruction(pointer_id);
    while (pointer_inst &&
           IsValueIn((spv::Op)(pointer_inst->Opcode()), {spv::OpBitcast, spv::OpConvertUToPtr, spv::OpCopyObject})) {
        pointer_id = pointer_inst->Operand(0);
        pointer_inst = function.FindInstruction(pointer_id);
    }

    if (!pointer_inst || pointer_inst->Opcode() != spv::OpLoad) {
        // Otherwise it has to be the exact same SSA ID
        return pointer_id;
    }

    // An OpLoad of a Function variable with no OpStore to it in between is the same pointer
    // (glslang does this for local variables)
    auto load_it = block_merge_.pointer_keys.find(pointer_id);
    if (load_it != block_merge_.pointer_keys.end()) {
        return load_it->second;
    }

    // An OpLoad from the same spot in the push constant is the same pointer (glslang will reload it for every access, but push
    // constants can't change)
    const AccessPath* load_path = module_.GetAccessPath(function, *pointer_inst);
    if (!load_path || !load_path->IsValid(spv::StorageClassPushConstant)) {
        return pointer_id;
    }
    // The same indexes into a different untyped Base Type are a different spot
    for (const Instruction* ac : load_path->ac_list) {
        if (ac->IsUntypedAccessChain()) {
            return pointer_id;
        }
    }

    for (const Instruction* prev_load : block_merge_.push_constant_loads) {
        const AccessPath* prev_path = module_.GetAccessPath(function, *prev_load);
        if (prev_path->variable == load_path->variable && prev_path->ac_indexes == load_path->ac_indexes) {
            return prev_load->ResultId();
        }
    }
    block_merge_.push_constant_loads.push_back(pointer_inst);
    return pointer_id;
}

// Tracks the value held by each Function variable holding a BDA pointer
// Needs to be called in order for every instruction in the block
void BufferDeviceAddressPass::TrackFunctionVariable(const Function& function, const Instruction& inst) {
    const uint32_t opcode = inst.Opcode();
    if (opcode == spv::OpFunctionCall) {
        // The called function can only write to the variables through a pointer passed to it
        for (uint32_t i = 4; i < inst.Length(); i++) {
            const Type* pointee_type = type_manager_.FindPointeeType(function, inst.Word(i));
            if (pointee_type && pointee_type->IsBDA()) {
                block_merge_.pointer_keys.clear();
                break;
            }
        }
    } else if (opcode == spv::OpCopyMemory || opcode == spv::OpCopyMemorySized) {
        block_merge_.pointer_keys.clear();
    } else if (opcode == spv::OpLoad || opcode == spv::OpStore) {
        const uint32_t pointer_id = inst.Operand(0);
        const Type* pointee_type = type_manager_.FindPointeeType(function, pointer_id);  // null if untyped
        if (pointee_type && !pointee_type->IsBDA()) {
            return;
        }
        const Instruction* pointer_inst = function.FindInstruction(pointer_id);
        // Only Function variables are found in the function
        const bool is_variable = pointer_inst && pointer_inst->Opcode() == spv::OpVariable;

        if (pointee_type && is_variable) {
            if (opcode == spv::OpStore) {
                block_merge_.pointer_keys[pointer_id] = GetPointerKey(function, inst.Operand(1));
            } else {
                // If not written to yet in this block, the first load is the key
                const uint32_t key = block_merge_.pointer_keys.emplace(pointer_id, inst.ResultId()).first->second;
                block_merge_.pointer_keys[inst.ResultId()] = key;
            }
        } else if (opcode == spv::OpStore) {
            // Could be to one of the variables through another pointer (function parameter, OpCopyObject, untyped pointer)
            block_merge_.pointer_keys.clear();
        }
    }
}

// Pre-Pass optimization for unsafe mode where we detect statically all the offsets inside a BDA Struct that are accessed.
// From here we can create a range and only do the check once since there is no real way to split a VkBuffer mid struct.
void BufferDeviceAddressPass::FindMergedRanges(const Function& function, const BasicBlock& block) {
    block_merge_ = {};

    // For each pointer, the offsets into it that are statically accessed
    struct Access {
        uint32_t instruction;
        uint32_t offset;
        uint32_t alignment;
    };
    struct Range {
        uint32_t min_instruction = 0;           // used to only instrument at the lowest offset
        uint32_t min_offset = vvl::kNoIndex32;  // first byte accessed
        uint32_t max_offset = 0;                // one past the last byte accessed
        std::vector<Access> accesses;
    };
    vvl::unordered_map<uint32_t, Range> pointer_ranges;

    for (const auto& inst : block.instructions_) {
        TrackFunctionVariable(function, *inst);

        InstructionMeta meta;
        if (!RequiresInstrumentation(function, *inst, meta)) {
            continue;
        }

        const AccessPath& access_path = *meta.access_path;
        if (access_path.ac_indexes.empty() || !access_path.bda_base_pointer) {
            continue;
        }

        // Untyped pointers will not be a typed BDA pointer, these just get the normal check
        const Type* base_pointer_type = type_manager_.FindTypeById(access_path.bda_base_pointer->TypeId());
        if (!base_pointer_type || !base_pointer_type->IsBDA()) {
            continue;
        }
        const Type* struct_type = type_manager_.FindTypeById(base_pointer_type->inst_.Operand(1));
        if (!struct_type || struct_type->spv_type_ != SpvType::kStruct) {
            continue;
        }

        // The "Element" index of an OpPtrAccessChain steps over the ArrayStride of its base pointer type.
        // Slang does this as the first access chain for a pointer-of-structs, so start from the pointer type.
        // Once the indexes are flattened we can't tell where a later OpPtrAccessChain was, so skip those.
        // An untyped access chain has its own Base Type, not the struct of the base pointer.
        const std::vector<const Instruction*>& ac_list = access_path.ac_list;
        bool unknown_layout = false;
        for (size_t i = 0; i < ac_list.size(); i++) {
            unknown_layout |= ac_list[i]->IsUntypedAccessChain() || (i > 0 && !ac_list[i]->IsNonPtrAccessChain());
        }
        if (unknown_layout) {
            continue;
        }

        const uint32_t root_type_id = ac_list.front()->IsNonPtrAccessChain() ? struct_type->Id() : base_pointer_type->Id();

        // The check is done at the address of |min_instruction|, so we need its first byte, not its last
        const vvl::range<uint32_t> offsets = FindOffsetInStruct(root_type_id, nullptr, false, access_path.ac_indexes);
        if (offsets.empty()) {
            continue;  // dynamic index
        }
        // A negative OpPtrAccessChain Element wraps around, and the range size has to fit in the error payload
        if (uint64_t(offsets.begin) + meta.access_size > shader::kInst_BuffAddrAccess_PayloadMaskAccessInfo) {
            continue;
        }
        const uint32_t inst_position = meta.target_instruction->GetPositionOffset();
        block_merge_.range_sizes.emplace(inst_position, 0);

        const uint32_t pointer_key = GetPointerKey(function, access_path.bda_base_pointer->ResultId());
        Range& range = pointer_ranges[pointer_key];
        if (offsets.begin < range.min_offset) {
            range.min_instruction = inst_position;
            range.min_offset = offsets.begin;
        }
        // Use the same size as the normal check, so the range is the union of the checks it replaces
        range.max_offset = std::max(range.max_offset, offsets.begin + meta.access_size);
        range.accesses.push_back({inst_position, offsets.begin, access_path.bda_alignment});
    }

    for (const auto& [pointer_key, range] : pointer_ranges) {
        block_merge_.range_sizes[range.min_instruction] = range.max_offset - range.min_offset;

        // The accesses are all a known offset from the same pointer, so only need to check the alignment of the largest one.
        // Alignments are a power of two, if the largest is aligned, any other access that is a multiple of its own alignment away
        // from it has to be aligned as well.
        const Access* largest = nullptr;
        for (const Access& access : range.accesses) {
            if (!largest || access.alignment > largest->alignment) {
                largest = &access;
            }
        }
        for (const Access& access : range.accesses) {
            if (&access == largest || access.alignment == 0) {
                continue;
            }
            const uint32_t distance =
                (access.offset > largest->offset) ? (access.offset - largest->offset) : (largest->offset - access.offset);
            if ((distance % access.alignment) == 0) {
                block_merge_.aligned_by_other.insert(access.instruction);
            }
        }
    }
}

bool BufferDeviceAddressPass::Instrument() {
    // Can safely loop function list as there is no injecting of new Functions until linking time
    for (Function& function : module_.functions_) {
        if (!function.called_from_target_) {
            continue;
        }
        for (auto block_it = function.blocks_.begin(); block_it != function.blocks_.end(); ++block_it) {
            BasicBlock& current_block = **block_it;

            cf_.Update(current_block);
            if (debug_disable_loops_ && cf_.in_loop) {
                continue;
            }

            auto& block_instructions = current_block.instructions_;

            if (!module_.settings_.WrapCheck()) {
                FindMergedRanges(function, current_block);
            }

            for (auto inst_it = block_instructions.begin(); inst_it != block_instructions.end(); ++inst_it) {
                InstructionMeta meta;
                // Every instruction is analyzed by the specific pass and lets us know if we need to inject a function or not
                if (!RequiresInstrumentation(function, *(inst_it->get()), meta)) {
                    continue;
                }

                if (MaxInstrumentationsCountReached()) {
                    return instrumentations_count_ != 0;
                }
                instrumentations_count_++;

                if (!module_.settings_.WrapCheck()) {
                    CreateFunctionCall(current_block, &inst_it, meta);
                } else {
                    InjectConditionalData ic_data = InjectFunctionPre(function, block_it, inst_it);
                    ic_data.function_result_id = CreateFunctionCall(current_block, nullptr, meta);
                    InjectFunctionPost(current_block, ic_data);
                    // Skip the newly added valid and invalid block. Start searching again from newly split merge block
                    block_it++;
                    block_it++;
                    break;
                }
            }
        }
    }

    return instrumentations_count_ != 0;
}

void BufferDeviceAddressPass::PrintDebugInfo() const {
    std::cout << "BufferDeviceAddressPass instrumentation count: " << instrumentations_count_ << '\n';
    std::cout << "BufferDeviceAddressPass range check count: " << range_checks_count_ << '\n';
}

}  // namespace spirv
}  // namespace gpuav