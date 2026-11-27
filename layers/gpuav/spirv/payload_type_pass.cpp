/* Copyright (C) 2026 Advanced Micro Devices, Inc. All rights reserved.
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
#include "payload_type_pass.h"

#include "module.h"
#include "type_manager.h"
#include "gpuav/shaders/gpuav_error_codes.h"
#include "gpuav/shaders/gpuav_error_header.h"

#include <spirv/unified1/spirv.hpp>
#include <iostream>

namespace gpuav {
namespace spirv {

PayloadTypePass::PayloadTypePass(Module& module) : Pass(module, kNullOffline) {}

bool PayloadTypePass::IsPayloadStorageClass(spv::StorageClass storage_class) {
    return storage_class == spv::StorageClassRayPayloadKHR || storage_class == spv::StorageClassIncomingRayPayloadKHR ||
           storage_class == spv::StorageClassCallableDataKHR || storage_class == spv::StorageClassIncomingCallableDataKHR;
}

bool PayloadTypePass::IsOutgoingStorageClass(spv::StorageClass storage_class) {
    return storage_class == spv::StorageClassRayPayloadKHR || storage_class == spv::StorageClassCallableDataKHR;
}

bool PayloadTypePass::IsIncomingStorageClass(spv::StorageClass storage_class) {
    return storage_class == spv::StorageClassIncomingRayPayloadKHR || storage_class == spv::StorageClassIncomingCallableDataKHR;
}

void PayloadTypePass::CollectPayloadVariables(std::vector<PayloadVariableMeta>& out_payloads) {
    for (const auto& inst : module_.types_values_constants_) {
        if (inst->Opcode() != spv::OpVariable) {
            continue;
        }

        const spv::StorageClass storage_class = static_cast<spv::StorageClass>(inst->Word(3));
        if (!IsPayloadStorageClass(storage_class)) {
            continue;
        }

        PayloadVariableMeta payload{};
        payload.variable_id = inst->ResultId();
        payload.variable_ptr_type_id = inst->TypeId();
        payload.storage_class = storage_class;

        const Type* ptr_type = type_manager_.FindTypeById(payload.variable_ptr_type_id);
        if (!ptr_type || ptr_type->spv_type_ != SpvType::kPointer) {
            continue;
        }

        payload.payload_type_id = ptr_type->inst_.Word(3);
        payload.expected_tag = ComputePayloadTypeTag(payload);
        out_payloads.emplace_back(payload);
    }
}

uint32_t PayloadTypePass::ComputePayloadTypeTag(const PayloadVariableMeta& payload) const {
    // Deterministic placeholder hash for incremental implementation.
    uint32_t h = 2166136261u;
    h ^= payload.payload_type_id;
    h *= 16777619u;
    h ^= static_cast<uint32_t>(payload.storage_class);
    h *= 16777619u;
    return h;
}

bool PayloadTypePass::RewriteVariableType(PayloadVariableMeta& payload) {
    const Type* payload_type = type_manager_.FindTypeById(payload.payload_type_id);
    if (!payload_type) {
        return false;
    }

    // Create wrapper struct: struct { uint tag; T payload; }
    const Type& uint32_type = type_manager_.GetTypeInt(32, false);

    const uint32_t wrapped_struct_type_id = module_.TakeNextId();
    auto wrapped_struct_inst = std::make_unique<Instruction>(4, spv::OpTypeStruct);
    wrapped_struct_inst->Fill({ wrapped_struct_type_id, uint32_type.Id(), payload_type->Id() });
    const Type& wrapped_struct_type = type_manager_.AddType(std::move(wrapped_struct_inst), SpvType::kStruct);

    const Type& wrapped_ptr_type = type_manager_.GetTypePointer(payload.storage_class, wrapped_struct_type, false);

    // Update OpVariable result type to ptr<StorageClass, WrappedStruct>.
    auto var_it = module_.types_values_constants_.end();
    for (auto it = module_.types_values_constants_.begin(); it != module_.types_values_constants_.end(); ++it) {
        if ((*it)->Opcode() == spv::OpVariable && (*it)->ResultId() == payload.variable_id) {
            var_it = it;
            break;
        }
    }

    if (var_it == module_.types_values_constants_.end()) {
        return false;
    }

    (*var_it)->UpdateWord(1, wrapped_ptr_type.Id());

    // Ensure the updated OpVariable appears after any newly created type ids it now references.
    // This keeps "definition before use" valid for spirv-val.
    if (std::next(var_it) != module_.types_values_constants_.end()) {
        std::unique_ptr<Instruction> moved_var = std::move(*var_it);
        module_.types_values_constants_.erase(var_it);
        module_.types_values_constants_.emplace_back(std::move(moved_var));
    }

    payload.wrapped_struct_type_id = wrapped_struct_type.Id();
    payload.wrapped_ptr_type_id = wrapped_ptr_type.Id();
    payload.variable_ptr_type_id = wrapped_ptr_type.Id();

    ++instrumentations_count_;
    return true;
}

bool PayloadTypePass::RewritePayloadAccesses(Function& function, const PayloadVariableMeta& payload) {
    const Type* payload_type = type_manager_.FindTypeById(payload.payload_type_id);
    if (!payload_type) {
        return false;
    }

    const uint32_t payload_ptr_type_id = type_manager_.GetTypePointer(payload.storage_class, *payload_type, false).Id();
    const uint32_t payload_member_index_id = type_manager_.GetConstantOneUint32().Id();

    bool modified = false;

    for (auto block_it = function.blocks_.begin(); block_it != function.blocks_.end(); ++block_it) {
        BasicBlock& block = **block_it;
        auto& block_instructions = block.instructions_;

        for (auto inst_it = block_instructions.begin(); inst_it != block_instructions.end(); ++inst_it) {
            Instruction& inst = **inst_it;
            const spv::Op opcode = static_cast<spv::Op>(inst.Opcode());

            auto create_payload_member_ptr = [&]() -> uint32_t {
                const uint32_t payload_member_ptr_id = module_.TakeNextId();
                block.CreateInstruction(spv::OpAccessChain,
                                        {payload_ptr_type_id, payload_member_ptr_id, payload.variable_id, payload_member_index_id},
                                        &inst_it);
                return payload_member_ptr_id;
            };

            if (opcode == spv::OpAccessChain || opcode == spv::OpInBoundsAccessChain) {
                if (inst.Word(3) == payload.variable_id) {
                    std::vector<uint32_t> new_words;
                    new_words.reserve(inst.Length());
                    new_words.push_back(inst.Word(1));
                    new_words.push_back(inst.Word(2));
                    new_words.push_back(inst.Word(3));
                    new_words.push_back(payload_member_index_id);
                    for (uint32_t i = 4; i < inst.Length(); ++i) {
                        new_words.push_back(inst.Word(i));
                    }

                    const uint32_t result_id = inst.ResultId();
                    auto new_inst = std::make_unique<Instruction>(inst.Length() + 1, opcode);
                    new_inst->Fill(new_words);
                    *inst_it = std::move(new_inst);
                    if (result_id != 0) {
                        function.inst_map_[result_id] = inst_it->get();
                    }

                    modified = true;
                    ++instrumentations_count_;
                }
                continue;
            }

            if (opcode == spv::OpLoad) {
                if (inst.Word(3) == payload.variable_id) {
                    inst.UpdateWord(3, create_payload_member_ptr());
                    modified = true;
                    ++instrumentations_count_;
                }
                continue;
            }

            if (opcode == spv::OpStore) {
                if (inst.Word(1) == payload.variable_id) {
                    inst.UpdateWord(1, create_payload_member_ptr());
                    modified = true;
                    ++instrumentations_count_;
                }
                continue;
            }

            if (opcode == spv::OpFunctionCall) {
                for (uint32_t i = 4; i < inst.Length(); ++i) {
                    if (inst.Word(i) == payload.variable_id) {
                        inst.UpdateWord(i, create_payload_member_ptr());
                        modified = true;
                        ++instrumentations_count_;
                    }
                }
                continue;
            }

            // IMPORTANT:
            // Do NOT rewrite OpTraceRayKHR / OpExecuteCallableKHR payload operands to access-chain ids.
            // SPIR-V requires these operands to be the result id of OpVariable.
        }
    }

    return modified;
}

bool PayloadTypePass::InsertOutgoingTagInit(Function& function, const PayloadVariableMeta& payload) {
    // Initialize once in entry point only. Doing this in helper functions could overwrite app state.
    if (function.id_ != module_.target_entry_point_id_) {
        return false;
    }
    if (function.blocks_.empty()) {
        return false;
    }
    if (payload.wrapped_struct_type_id == 0 || payload.variable_id == 0) {
        return false;
    }

    BasicBlock& entry_block = function.GetFirstBlock();
    InstructionIt insert_it = entry_block.GetFirstInjectableInstrution();

    // Build pointer type for wrapper member[0] "tag": ptr<storage_class, uint>.
    const Type& uint32_type = type_manager_.GetTypeInt(32, false);
    const Type& uint32_ptr_type = type_manager_.GetTypePointer(payload.storage_class, uint32_type, false);

    const uint32_t tag_ptr_id = module_.TakeNextId();
    const uint32_t tag_member_index_id = type_manager_.GetConstantZeroUint32().Id();
    const uint32_t expected_tag_id = type_manager_.GetConstantUInt32(payload.expected_tag).Id();

    // %tag_ptr = OpAccessChain %ptr_uint %payload_var %uint_0
    entry_block.CreateInstruction(spv::OpAccessChain,
                                  {uint32_ptr_type.Id(), tag_ptr_id, payload.variable_id, tag_member_index_id}, &insert_it);

    // OpStore %tag_ptr %expected_tag
    entry_block.CreateInstruction(spv::OpStore, {tag_ptr_id, expected_tag_id}, &insert_it);

    ++instrumentations_count_;
    return true;
}

uint32_t PayloadTypePass::EnsureErrorPayloadVariable() {
    if (module_.error_payload_variable_id_ != 0) {
        return module_.error_payload_variable_id_;
    }

    // Mirror LogErrorPass payload layout:
    // struct ErrorPayload { uint inst_offset; uint shader_error_encoding; uint p0; uint p1; uint p2; }
    const Type& uint32_type = type_manager_.GetTypeInt(32, false);

    const uint32_t struct_type_id = module_.TakeNextId();
    auto new_struct_inst = std::make_unique<Instruction>(7, spv::OpTypeStruct);
    new_struct_inst->Fill({
        struct_type_id,
        uint32_type.Id(),
        uint32_type.Id(),
        uint32_type.Id(),
        uint32_type.Id(),
        uint32_type.Id(),
    });
    const Type& struct_type = type_manager_.AddType(std::move(new_struct_inst), SpvType::kStruct);
    type_manager_.AddStructTypeForLinking(&struct_type);

    const Type& pointer_type = type_manager_.GetTypePointer(spv::StorageClassPrivate, struct_type);
    module_.error_payload_variable_id_ = module_.TakeNextId();

    auto new_var_inst = std::make_unique<Instruction>(4, spv::OpVariable);
    new_var_inst->Fill({pointer_type.Id(), module_.error_payload_variable_id_, spv::StorageClassPrivate});
    type_manager_.AddVariable(std::move(new_var_inst), pointer_type);

    return module_.error_payload_variable_id_;
}

uint32_t PayloadTypePass::GetIncomingMismatchSubCode(const PayloadVariableMeta& payload) const {
    if (payload.storage_class == spv::StorageClassIncomingCallableDataKHR) {
        return glsl::kErrorSubCode_CallableData_TypeTagMismatch;
    }
    // IncomingRayPayloadKHR
    return glsl::kErrorSubCode_RayPayload_TypeTagMismatch;
}

bool PayloadTypePass::InsertIncomingTagCheck(Function& function, const PayloadVariableMeta& payload) {
    // Validate in entry point only.
    if (function.id_ != module_.target_entry_point_id_) {
        return false;
    }
    if (function.blocks_.empty()) {
        return false;
    }
    if (payload.wrapped_struct_type_id == 0 || payload.variable_id == 0) {
        return false;
    }

    BasicBlock& entry_block = function.GetFirstBlock();
    InstructionIt insert_it = entry_block.GetFirstInjectableInstrution();

    // Capture once before any CFG/vector mutations.
    // 0 is reserved by LogErrorPass clear-state semantics, so force non-zero.
    uint32_t inst_position = 0u;
    if (insert_it != entry_block.instructions_.end()) {
        inst_position = (*insert_it)->GetPositionOffset();
    }
    if (inst_position == 0u) {
        inst_position = 1u;
    }

    // Build ptr<storage_class, uint> for wrapper member[0] tag.
    const Type& uint32_type = type_manager_.GetTypeInt(32, false);
    const Type& uint32_ptr_type = type_manager_.GetTypePointer(payload.storage_class, uint32_type, false);
    const uint32_t tag_member_index_id = type_manager_.GetConstantZeroUint32().Id();
    const uint32_t expected_tag_id = type_manager_.GetConstantUInt32(payload.expected_tag).Id();

    // %tag_ptr = OpAccessChain %ptr_uint %payload_var %uint_0
    const uint32_t tag_ptr_id = module_.TakeNextId();
    entry_block.CreateInstruction(spv::OpAccessChain,
                                  {uint32_ptr_type.Id(), tag_ptr_id, payload.variable_id, tag_member_index_id}, &insert_it);

    // %actual_tag = OpLoad %uint %tag_ptr
    const uint32_t actual_tag_id = module_.TakeNextId();
    entry_block.CreateInstruction(spv::OpLoad, {uint32_type.Id(), actual_tag_id, tag_ptr_id}, &insert_it);

    // %is_match = OpIEqual %bool %actual_tag %expected_tag
    const uint32_t bool_type_id = type_manager_.GetTypeBool().Id();
    const uint32_t is_match_id = module_.TakeNextId();
    entry_block.CreateInstruction(spv::OpIEqual, {bool_type_id, is_match_id, actual_tag_id, expected_tag_id}, &insert_it);

    auto entry_block_it = function.blocks_.begin();

    BasicBlockIt mismatch_block_it = function.InsertNewBlock(entry_block_it);
    BasicBlock& mismatch_block = **mismatch_block_it;
    const uint32_t mismatch_label = mismatch_block.GetLabelId();

    BasicBlockIt continue_block_it = function.InsertNewBlock(mismatch_block_it);
    BasicBlock& continue_block = **continue_block_it;
    const uint32_t continue_label = continue_block.GetLabelId();

    // Move all original instructions after the injected check into continue block.
    continue_block.instructions_.insert(continue_block.instructions_.end(), std::make_move_iterator(insert_it),
                                        std::make_move_iterator(entry_block.instructions_.end()));
    entry_block.instructions_.erase(insert_it, entry_block.instructions_.end());

    entry_block.CreateInstruction(spv::OpSelectionMerge, {continue_label, spv::SelectionControlMaskNone});
    entry_block.CreateInstruction(spv::OpBranchConditional, {is_match_id, continue_label, mismatch_label});

    // Mismatch block: emit error payload.
    const uint32_t error_payload_var_id = EnsureErrorPayloadVariable();
    const Variable* error_payload_var = type_manager_.FindVariableById(error_payload_var_id);
    if (error_payload_var) {
        const Type* payload_struct_type = type_manager_.FindTypeById(error_payload_var->type_.inst_.Word(3));
        if (payload_struct_type) {
            const uint32_t sub_code = GetIncomingMismatchSubCode(payload);
            const uint32_t shader_error_encoding =
                module_.interface_.unique_shader_id | (glsl::kErrorGroup_TraceRay << glsl::kErrorGroup_Shift) |
                (sub_code << glsl::kErrorSubCode_Shift);

            const uint32_t inst_offset_id = type_manager_.GetConstantUInt32(inst_position).Id();
            const uint32_t encoding_id = type_manager_.GetConstantUInt32(shader_error_encoding).Id();
            const uint32_t param_2_id = type_manager_.GetConstantUInt32(static_cast<uint32_t>(payload.storage_class)).Id();

            const uint32_t payload_value_id = module_.TakeNextId();
            mismatch_block.CreateInstruction(spv::OpCompositeConstruct,
                                             {payload_struct_type->Id(), payload_value_id, inst_offset_id, encoding_id, actual_tag_id,
                                              expected_tag_id, param_2_id});
            mismatch_block.CreateInstruction(spv::OpStore, {error_payload_var_id, payload_value_id});
            module_.need_log_error_ = true;
        }
    }

    if (module_.settings_.safe_mode) {
        mismatch_block.CreateInstruction(spv::OpBranch, {continue_label});
    } else {
        mismatch_block.CreateInstruction(spv::OpReturn, {});
    }

    ++instrumentations_count_;
    return true;
}

bool PayloadTypePass::Instrument() {
    std::vector<PayloadVariableMeta> payloads;
    CollectPayloadVariables(payloads);
    if (payloads.empty()) {
        return false;
    }

    bool modified = false;

    for (auto& payload : payloads) {
        modified |= RewriteVariableType(payload);
    }

    for (Function& function : module_.functions_) {
        if (!function.called_from_target_) {
            continue;
        }

        for (const auto& payload : payloads) {
            modified |= RewritePayloadAccesses(function, payload);

            if (IsOutgoingStorageClass(payload.storage_class)) {
                modified |= InsertOutgoingTagInit(function, payload);
            }
            if (IsIncomingStorageClass(payload.storage_class)) {
                modified |= InsertIncomingTagCheck(function, payload);
            }
        }
    }

    return modified;
}

void PayloadTypePass::PrintDebugInfo() const {
    std::cout << "PayloadTypePass instrumentation count: " << instrumentations_count_ << '\n';
}

}  // namespace spirv
}  // namespace gpuav