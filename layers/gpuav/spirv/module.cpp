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

#include "module.h"
#include <cassert>
#include <memory>
#include <spirv/unified1/spirv.hpp>
#include "containers/container_utils.h"
#include "containers/custom_containers.h"
#include "containers/limits.h"
#include "function_basic_block.h"
#include "generated/device_features.h"
#include "generated/spirv_grammar_helper.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"
#include "error_message/logging.h"
#include "error_message/log_message_type.h"
#include "utils/shader_utils.h"

#include <iostream>

#include "utils/vk_api_utils.h"

namespace gpuav {
namespace spirv {

static constexpr uint32_t kLinkedInstruction = vvl::kNoIndex32;

// This constructor is really our "parse incoming SPIR-V" logic for GPU-AV
// It will build up the Module object which will be modified, and when done, dumped back out to SPIR-V
Module::Module(vvl::span<const uint32_t> words, DebugReport* debug_report, const DeviceSettings& settings,
               const InstrumentationInterface& interface, spirv::InstrumentationStatus& out_status)
    : type_manager_(*this),
      settings_(settings),
      interface_(interface),
      has_bindless_descriptors_(interface.instrumentation_dsl.has_bindless_descriptors),
      debug_report_(debug_report),
      out_status(out_status) {
    spirv_iterator it = words.begin();
    header_.magic_number = *it++;
    header_.version = *it++;
    header_.generator = *it++;
    header_.bound = *it++;
    header_.schema = *it++;

    // We do the equivalent of SetSpecConstantDefaultValuePass and FreezeSpecConstantValuePass spirv-opt pass here. These are simple
    // and we don't need spirv-opt overhead to do it. Unfortunately this is a bit duplicated from Core Validation, but that code
    // needs to validate the VkSpecializationInfo struct.
    //
    // [OpSpecConstant Result ID -> OpDecorate SpecID value] mapping
    vvl::unordered_map<uint32_t, uint32_t> id_to_spec_id;

    // Parse everything up until the first function and sort into separate lists
    while (it != words.end()) {
        const uint32_t opcode = *it & 0x0ffffu;
        const uint32_t length = *it >> 16;
        if (opcode == spv::OpFunction) {
            break;
        }

        const uint32_t position_offset = static_cast<uint32_t>(it - words.begin());
        auto new_inst = std::make_unique<Instruction>(it, position_offset);

        switch (opcode) {
            case spv::OpCapability:
                capabilities_.emplace_back(std::move(new_inst));
                break;
            case spv::OpExtension:
                extensions_.emplace_back(std::move(new_inst));
                break;
            case spv::OpExtInstImport:
                ext_inst_imports_.emplace_back(std::move(new_inst));
                break;
            case spv::OpMemoryModel:
                memory_model_.emplace_back(std::move(new_inst));
                break;
            case spv::OpEntryPoint:
                if (interface.entry_point_stage == ExecutionModelToShaderStageFlagBits(new_inst->Word(1))) {
                    if (strcmp(interface.entry_point_name, new_inst->GetAsString(3)) == 0) {
                        target_entry_point_id_ = new_inst->Word(2);
                    }
                }
                entry_points_.emplace_back(std::move(new_inst));
                break;
            case spv::OpExecutionMode:
            case spv::OpExecutionModeId:
                execution_modes_.emplace_back(std::move(new_inst));
                break;
            case spv::OpString:
            case spv::OpSourceExtension:
            case spv::OpSource:
            case spv::OpSourceContinued:
                debug_source_.emplace_back(std::move(new_inst));
                break;
            case spv::OpName:
            case spv::OpMemberName:
                debug_name_.emplace_back(std::move(new_inst));
                break;
            case spv::OpModuleProcessed:
                debug_module_processed_.emplace_back(std::move(new_inst));
                break;
            case spv::OpLine:
            case spv::OpNoLine:
                // OpLine must not be grouped in between other debug operations
                // https://github.com/KhronosGroup/SPIRV-Tools/issues/5513
                types_values_constants_.emplace_back(std::move(new_inst));
                break;
            case spv::OpMemberDecorate:
            case spv::OpMemberDecorateIdEXT:
            case spv::OpDecorationGroup:
            case spv::OpGroupDecorate:
            case spv::OpGroupMemberDecorate:
            case spv::OpDecorateId:
            case spv::OpDecorateString:
            case spv::OpMemberDecorateString:
                annotations_.emplace_back(std::move(new_inst));
                break;

            case spv::OpDecorate: {
                if (new_inst->Word(2) == spv::DecorationSpecId) {
                    const uint32_t target_id = new_inst->Word(1);
                    // This will get filled before seeing any spec constant
                    id_to_spec_id[target_id] = new_inst->Word(3);
                    // We don't add because after we set/freeze the SpecConstant these can be removed
                } else {
                    if (new_inst->Word(2) == spv::DecorationWeightTextureQCOM ||
                        new_inst->Word(2) == spv::DecorationBlockMatchTextureQCOM) {
                        image_processing_decorated_ids_.insert(new_inst->Word(1));
                    }
                    annotations_.emplace_back(std::move(new_inst));
                }
                break;
            }

            case spv::OpUndef:
                type_manager_.AddUndef(std::move(new_inst));
                break;

            case spv::OpSpecConstantTrue:
            case spv::OpSpecConstantFalse:
            case spv::OpConstantTrue:
            case spv::OpConstantFalse: {
                const Type& type = type_manager_.GetTypeBool();
                if (opcode == spv::OpSpecConstantTrue || opcode == spv::OpSpecConstantFalse) {
                    SetSpecConstantValue(new_inst.get(), type, id_to_spec_id);
                }
                type_manager_.AddConstant(std::move(new_inst), type);
                break;
            }
            case spv::OpSpecConstant:
            case spv::OpSpecConstantComposite:
            case spv::OpConstant:
            case spv::OpConstantNull:
            case spv::OpConstantComposite: {
                const Type* type = type_manager_.FindTypeById(new_inst->TypeId());
                if (opcode == spv::OpSpecConstant || opcode == spv::OpSpecConstantComposite) {
                    SetSpecConstantValue(new_inst.get(), *type, id_to_spec_id);
                }
                type_manager_.AddConstant(std::move(new_inst), *type);
                break;
            }
            case spv::OpConstantSizeOfEXT: {
                // We know the value, so replace it with a OpConstant and the rest of GPU-AV only needs to handle that
                const Type* type = type_manager_.FindTypeById(new_inst->TypeId());
                type_manager_.CreateConstantScalar(ResolveDescriptorConstant(*new_inst), *type, new_inst->ResultId());
                break;
            }
            case spv::OpVariable:
            case spv::OpUntypedVariableKHR: {
                const Type* type = type_manager_.FindTypeById(new_inst->TypeId());
                const Variable& new_var = type_manager_.AddVariable(std::move(new_inst), *type);

                // While adding the global variables, detect if descriptors is bindless or not
                spv::StorageClass storage_class = new_var.StorageClass();
                // These are the only storage classes that interface with a descriptor
                // see vkspec.html#interfaces-resources-descset
                if (opcode == spv::OpVariable &&
                    IsValueIn(storage_class,
                              {spv::StorageClassUniform, spv::StorageClassUniformConstant, spv::StorageClassStorageBuffer})) {
                    const Type* ptr_type = new_var.PointerType(type_manager_);
                    // The shader will also have OpCapability RuntimeDescriptorArray
                    if (ptr_type->spv_type_ == SpvType::kRuntimeArray) {
                        // TODO - This might not actually need to be marked as bindless
                        has_bindless_descriptors_ = true;
                    }
                }

                break;
            }
            case spv::OpSpecConstantOp: {
                const Type* type = type_manager_.FindTypeById(new_inst->TypeId());
                // If folded, we drop the |new_inst| as we will add it inside the function
                const bool folded = ConstantFold(new_inst.get(), *type);
                if (!folded) {
                    // Even if we can't fold, we need to keep the instruction in the constant section to maintain being valid
                    types_values_constants_.emplace_back(std::move(new_inst));
                }
                break;
            }
            default: {
                SpvType spv_type = GetSpvType(new_inst->Opcode());
                // OpTypeForwardPointer has no result id, so there is no Type to track
                if (spv_type != SpvType::Empty && spv_type != SpvType::kForwardPointer) {
                    type_manager_.AddType(std::move(new_inst), spv_type);
                } else {
                    // unknown instruction, try and just keep in last section to not just crash
                    types_values_constants_.emplace_back(std::move(new_inst));
                }
                break;
            }
        }

        it += length;
    }

    // If multiple entrypoints, need to resolve which is the real push constant for it
    if (type_manager_.FindPushConstantVariable() && entry_points_.size() > 1) {
        const uint32_t spirv_version_1_4 = 0x00010400;
        if (header_.version < spirv_version_1_4) {
            // will just use the 2nd one found to not blow up
            InternalWarning("Module",
                            "Found 2 different OpVariable, can't determine which entrypoint, can be fixed updating SPIR-V to 1.4+");
        } else {
            const Instruction* entry_point = GetTargetEntryPoint();
            uint32_t word = entry_point->GetEntryPointInterfaceStart();
            const uint32_t total_words = entry_point->Length();
            for (; word < total_words; word++) {
                const uint32_t interface_id = entry_point->Word(word);
                const Variable* variable = type_manager_.FindVariableById(interface_id);
                if (variable && variable->StorageClass() == spv::StorageClassPushConstant) {
                    type_manager_.OverridePushConstantVariable(variable);
                    break;
                }
            }
        }
    }

    // From a dump of 400k production shaders found
    //   - the most OpFunction created was 135, the mean was 2.4
    //   - the most Instruction count was 125k, the mean was 1500
    //
    // The Function struct is only ~160 bytes so it should be better to just expand it (if needed) and loop through the function
    // list if we need to find a certain function
    //
    // Function is empty here, we want to reserve 3 for incoming functions and 5 (to make a power of two) for future functions
    // GPU-AV will insert at linking time
    functions_.reserve(8);

    // < function id, [ OpFunctionCall ids ]
    // (we use a set because Function A might call Function B multiple times)
    vvl::unordered_map<uint32_t, vvl::unordered_set<uint32_t>> function_call_map;

    // each function is broken up to 3 stage, pre/during/post basic_blocks
    BasicBlock* current_block = nullptr;
    Function* current_function = nullptr;
    bool block_found = false;
    bool function_end_found = false;
    while (it != words.end()) {
        const uint32_t opcode = *it & 0x0ffffu;
        const uint32_t length = *it >> 16;
        const uint32_t position_offset = static_cast<uint32_t>(it - words.begin());
        auto new_inst = std::make_unique<Instruction>(it, position_offset);

        const uint32_t result_id = new_inst->ResultId();
        if (opcode == spv::OpFunction) {
            Function& new_function = functions_.emplace_back(*this, std::move(new_inst));
            current_function = &new_function;
            block_found = false;
            function_end_found = false;
            it += length;
            continue;
        }

        if (result_id != 0) {
            current_function->inst_map_[result_id] = new_inst.get();
        }

        const uint32_t called_function_id = new_inst->GetCalledFunctionId();
        if (called_function_id != 0) {
            function_call_map[current_function->id_].insert(called_function_id);
        }

        if (opcode == spv::OpFunctionEnd) {
            function_end_found = true;
        } else if (opcode == spv::OpAssumeTrueKHR) {
            has_assume_true_ = true;
        } else if (opcode == spv::OpControlBarrier && !has_subgroup_shared_memory_barrier_) {
            const Constant* scope = type_manager_.FindConstantById(new_inst->Word(1));
            const Constant* semantics = type_manager_.FindConstantById(new_inst->Word(3));
            if (scope && semantics && scope->GetValueUint32() == spv::ScopeSubgroup &&
                (semantics->GetValueUint32() & spv::MemorySemanticsWorkgroupMemoryMask) != 0) {
                has_subgroup_shared_memory_barrier_ = true;
            }
        }

        if (opcode == spv::OpLoopMerge) {
            current_block->loop_header_merge_target_ = new_inst->Word(1);
        }

        if (opcode == spv::OpSelectionMerge) {
            current_block->selection_merge_target_ = new_inst->Word(1);
        }

        if (opcode == spv::OpSwitch) {
            current_block->switch_default_ = new_inst->Word(2);
            for (uint32_t i = 4; i < new_inst->Length(); i++) {
                current_block->switch_cases_.push_back(new_inst->Word(i));
            }
        }

        if (opcode == spv::OpBranchConditional) {
            current_block->branch_conditional_true_ = new_inst->Word(2);
            current_block->branch_conditional_false_ = new_inst->Word(3);
        }

        if (opcode == spv::OpLabel) {
            block_found = true;
            auto new_block = std::make_unique<BasicBlock>(std::move(new_inst));
            auto& added_block = current_function->blocks_.emplace_back(std::move(new_block));
            current_block = &(*added_block);
        } else if (function_end_found) {
            current_function->post_block_inst_.emplace_back(std::move(new_inst));
        } else if (block_found) {
            current_block->instructions_.emplace_back(std::move(new_inst));
        } else {
            current_function->pre_block_inst_.emplace_back(std::move(new_inst));
        }

        it += length;
    }

    // Quick lookup map to avoid the nested loop
    // (Can only be done after we know the |functions_| is done growing
    vvl::unordered_map<uint32_t, Function*> id_to_func;
    for (Function& func : functions_) {
        id_to_func[func.id_] = &func;
    }

    // Go through all the function calls and mark which are seen (statically) from the target entry point
    // (Note - recursion isn't allowed, but still watch out for it)
    std::vector<uint32_t> worklist;
    worklist.push_back(target_entry_point_id_);
    assert(target_entry_point_id_ != 0);

    vvl::unordered_set<uint32_t> seen_functions;

    while (!worklist.empty()) {
        const uint32_t current_id = worklist.back();
        worklist.pop_back();

        if (!seen_functions.insert(current_id).second) {
            continue;
        }
        Function* next_function = id_to_func[current_id];
        next_function->called_from_target_ = true;

        auto func_it = function_call_map.find(current_id);
        if (func_it != function_call_map.end()) {
            for (uint32_t callee_id : func_it->second) {
                if (seen_functions.find(callee_id) == seen_functions.end()) {
                    worklist.push_back(callee_id);
                }
            }
        }
    }

    // This is all in effort to have |functions_| not be a vector<std::unique_ptr<Function>>
    // (Because it shouldn't need to be!!)
    // From here, the |functions_| vector is not going to change until we link (when it is safe too)
    for (Function& function : functions_) {
        for (auto& block : function.blocks_) {
            block->function_ = &function;
        }
    }
}

bool Module::HasCapability(spv::Capability capability) {
    for (const auto& inst : capabilities_) {
        if (spv::Capability(inst->Word(1)) == capability) {
            return true;
        }
    }
    return false;
}

static void StringToSpirv(const char* input, std::vector<uint32_t>& output) {
    uint32_t i = 0;
    while (*input != '\0') {
        uint32_t new_word = 0;
        for (i = 0; i < 4; i++) {
            if (*input == '\0') break;
            uint32_t value = static_cast<uint32_t>(*input);
            new_word |= value << (8 * i);
            input++;
        }
        output.push_back(new_word);
    }
    // add full null pad if word didn't end with null
    if (i == 4) {
        output.push_back(0);
    }
}

// Will only add if not already added
void Module::AddCapability(spv::Capability capability) {
    if (!HasCapability(capability)) {
        auto new_inst = std::make_unique<Instruction>(2, spv::OpCapability);
        new_inst->Fill({(uint32_t)capability});
        capabilities_.emplace_back(std::move(new_inst));
    }
}

void Module::RemoveCapability(spv::Capability capability) {
    for (auto it = capabilities_.begin(); it != capabilities_.end();) {
        if (spv::Capability(it->get()->Word(1)) == capability) {
            it = capabilities_.erase(it);
            return;
        } else {
            ++it;
        }
    }
}
void Module::AddExtension(const char* extension) {
    std::vector<uint32_t> words;
    StringToSpirv(extension, words);
    auto new_inst = std::make_unique<Instruction>((uint32_t)(words.size() + 1), spv::OpExtension);
    new_inst->Fill(words);
    extensions_.emplace_back(std::move(new_inst));
}

void Module::AddDebugName(const char* name, uint32_t id) {
    std::vector<uint32_t> words = {id};
    StringToSpirv(name, words);
    auto new_inst = std::make_unique<Instruction>((uint32_t)(words.size() + 1), spv::OpName);
    new_inst->Fill(words);
    debug_name_.emplace_back(std::move(new_inst));
}

void Module::AddDecoration(uint32_t target_id, spv::Decoration decoration, const std::vector<uint32_t>& operands) {
    auto new_inst = std::make_unique<Instruction>((uint32_t)(operands.size() + 3), spv::OpDecorate);
    new_inst->Fill({target_id, (uint32_t)decoration});
    if (!operands.empty()) {
        new_inst->Fill(operands);
    }
    annotations_.emplace_back(std::move(new_inst));
}

void Module::AddMemberDecoration(uint32_t target_id, uint32_t index, spv::Decoration decoration,
                                 const std::vector<uint32_t>& operands) {
    auto new_inst = std::make_unique<Instruction>((uint32_t)(operands.size() + 4), spv::OpMemberDecorate);
    new_inst->Fill({target_id, index, (uint32_t)decoration});
    if (!operands.empty()) {
        new_inst->Fill(operands);
    }
    annotations_.emplace_back(std::move(new_inst));
}

const Instruction* Module::GetDecoration(uint32_t id, spv::Decoration decoration) const {
    for (const auto& annotation : annotations_) {
        const uint32_t opcode = annotation->Opcode();
        if ((opcode == spv::OpDecorate || opcode == spv::OpDecorateId) && annotation->Word(1) == id &&
            spv::Decoration(annotation->Word(2)) == decoration) {
            return annotation.get();
        }
    }
    return nullptr;
}

const Instruction* Module::GetMemberDecoration(uint32_t id, uint32_t member_index, spv::Decoration decoration) const {
    for (const auto& annotation : annotations_) {
        const uint32_t opcode = annotation->Opcode();
        if ((opcode == spv::OpMemberDecorate || opcode == spv::OpMemberDecorateIdEXT) && annotation->Word(1) == id &&
            annotation->Word(2) == member_index && spv::Decoration(annotation->Word(3)) == decoration) {
            return annotation.get();
        }
    }
    return nullptr;
}

const Variable& Module::GetBuiltInVariable(uint32_t built_in) {
    uint32_t variable_id = 0;
    for (const auto& annotation : annotations_) {
        if (annotation->Opcode() == spv::OpDecorate && annotation->Word(2) == spv::DecorationBuiltIn &&
            annotation->Word(3) == built_in) {
            variable_id = annotation->Word(1);
            break;
        }
    }

    if (variable_id == 0) {
        variable_id = TakeNextId();
        auto new_inst = std::make_unique<Instruction>(4, spv::OpDecorate);
        new_inst->Fill({variable_id, spv::DecorationBuiltIn, built_in});
        annotations_.emplace_back(std::move(new_inst));
    }

    // Currently we only ever needed Input variables and the built-ins we are using are not those that can be used by both Input and
    // Output storage classes
    const Variable* built_in_variable = type_manager_.FindVariableById(variable_id);
    if (!built_in_variable) {
        const Type& pointer_type = type_manager_.GetTypePointerBuiltInInput(spv::BuiltIn(built_in));
        auto new_inst = std::make_unique<Instruction>(4, spv::OpVariable);
        new_inst->Fill({pointer_type.Id(), variable_id, spv::StorageClassInput});
        built_in_variable = &type_manager_.AddVariable(std::move(new_inst), pointer_type);
        AddInterfaceVariables(built_in_variable->Id(), spv::StorageClassInput);
    } else {
        // Slang with the --preserve-params option will leave built-in variables that aren't in any interface.
        const uint32_t built_in_variable_id = built_in_variable->Id();
        const Instruction* entry_point = GetTargetEntryPoint();

        bool found_variable = false;
        uint32_t word = entry_point->GetEntryPointInterfaceStart();
        const uint32_t total_words = entry_point->Length();
        for (; word < total_words; word++) {
            const uint32_t interface_id = entry_point->Word(word);
            if (interface_id == built_in_variable_id) {
                found_variable = true;
                break;
            }
        }

        if (!found_variable) {
            AddInterfaceVariables(variable_id, spv::StorageClassInput);
        }
    }

    return *built_in_variable;
}

const AccessPath* Module::GetAccessPath(const Function& function, const Instruction& inst) {
    // Access path is only for memory accesses
    if (!inst.IsMemoryAccess() && OpcodeAccelerationStructureAccessPosition(inst.Opcode()) == 0) {
        return nullptr;
    }

    auto it = access_path_cache_.find(&inst);
    if (it != access_path_cache_.end()) {
        return it->second.get();
    }

    auto path = std::make_unique<AccessPath>(*this, type_manager_, function, inst);
    if (!path->is_valid) {
        return nullptr;
    }

    const AccessPath* path_ptr = path.get();
    access_path_cache_[&inst] = std::move(path);
    return path_ptr;
}

void Module::ReplaceAccessPathIds(uint32_t old_id, uint32_t new_id) {
    for (auto& [inst, path] : access_path_cache_) {
        path->ReplaceId(old_id, new_id);
    }
}

// Found in extreme cases production shaders have maybe 5 entrypoints
// From 400k shaders dumped, the average was 1.01 entry points per shader
Instruction* Module::GetTargetEntryPoint() const {
    for (const auto& entry_point : entry_points_) {
        if (entry_point->Word(2) == target_entry_point_id_) {
            return entry_point.get();
        }
    }
    assert(false);
    return nullptr;
}

uint32_t Module::TakeNextId() {
    // SPIR-V limit.
    assert(header_.bound < 0x3FFFFF);
    return header_.bound++;
}

// walk through each list and append the buffer
void Module::ToBinary(std::vector<uint32_t>& out) const {
    out.clear();
    out.push_back(header_.magic_number);
    out.push_back(header_.version);
    out.push_back(header_.generator);
    out.push_back(header_.bound);
    out.push_back(header_.schema);

    for (const auto& inst : capabilities_) {
        inst->ToBinary(out);
    }
    for (const auto& inst : extensions_) {
        inst->ToBinary(out);
    }
    for (const auto& inst : ext_inst_imports_) {
        inst->ToBinary(out);
    }
    for (const auto& inst : memory_model_) {
        inst->ToBinary(out);
    }
    for (const auto& inst : entry_points_) {
        inst->ToBinary(out);
    }
    for (const auto& inst : execution_modes_) {
        inst->ToBinary(out);
    }
    for (const auto& inst : debug_source_) {
        inst->ToBinary(out);
    }
    for (const auto& inst : debug_name_) {
        inst->ToBinary(out);
    }
    for (const auto& inst : debug_module_processed_) {
        inst->ToBinary(out);
    }
    for (const auto& inst : annotations_) {
        inst->ToBinary(out);
    }
    for (const auto& inst : types_values_constants_) {
        inst->ToBinary(out);
    }
    for (const Function& function : functions_) {
        function.ToBinary(out);
    }
}

// We need to apply variable to the Entry Point interface if using SPIR-V 1.4+ (or input/output)
void Module::AddInterfaceVariables(uint32_t id, spv::StorageClass storage_class) {
    const uint32_t spirv_version_1_4 = 0x00010400;
    if (header_.version >= spirv_version_1_4 || storage_class == spv::StorageClassInput ||
        storage_class == spv::StorageClassOutput) {
        // Prevent duplicate from being added
        const auto insert_pair = added_interface_variables_.insert(id);
        if (!insert_pair.second) {
            return;
        }

        GetTargetEntryPoint()->AppendWord(id);
    }
}

// Link functions into this module
// First, any new Types/Constants/Variables are inserted, then functions' instructions
void Module::LinkFunctions(const LinkInfo& info) {
    // track the incoming SSA IDs with what they are in the module
    // < old_id, new_id >
    vvl::unordered_map<uint32_t, uint32_t> id_swap_map;
    // If we have 2 functions in our GLSL, we need to map the OpTypeFunction later
    vvl::unordered_map<uint32_t, uint32_t> function_type_id_map;

    // Track all decorations and add after when have full id_swap_map
    InstructionList decorations;

    // Structs in the linked module that have an explicit layout
    vvl::unordered_set<uint32_t> explicit_layout_structs;

    // find all constant and types, add any the module doesn't have
    uint32_t offset = 5;  // skip header
    while (offset < info.module.word_count) {
        const uint32_t* inst_word = &info.module.words[offset];
        const uint32_t opcode = *inst_word & 0x0ffffu;
        const uint32_t length = *inst_word >> 16;
        if (opcode == spv::OpFunction) {
            break;
        }

        auto new_inst = std::make_unique<Instruction>(inst_word, kLinkedInstruction);
        uint32_t old_result_id = new_inst->ResultId();

        SpvType spv_type = GetSpvType(opcode);
        if (spv_type != SpvType::Empty) {
            // will find (or create if not found) the matching OpType
            uint32_t type_id = 0;
            switch (spv_type) {
                case SpvType::kVoid:
                    type_id = type_manager_.GetTypeVoid().Id();
                    break;
                case SpvType::kBool:
                    type_id = type_manager_.GetTypeBool().Id();
                    break;
                case SpvType::kSampler:
                    type_id = type_manager_.GetTypeSampler().Id();
                    break;
                case SpvType::kRayQueryKHR:
                    type_id = type_manager_.GetTypeRayQuery().Id();
                    break;
                case SpvType::kAccelerationStructureKHR:
                    type_id = type_manager_.GetTypeAccelerationStructure().Id();
                    break;
                case SpvType::kInt: {
                    uint32_t bit_width = new_inst->Word(2);
                    bool is_signed = new_inst->Word(3) != 0;
                    type_id = type_manager_.GetTypeInt(bit_width, is_signed).Id();
                    break;
                }
                case SpvType::kFloat: {
                    uint32_t bit_width = new_inst->Word(2);
                    type_id = type_manager_.GetTypeFloat(bit_width).Id();
                    break;
                }
                case SpvType::kArray:
                case SpvType::kRuntimeArray: {
                    // Arrays are never passed between the shader and the linked functions, so like structs, always add them.
                    // Reusing an existing array would mix our ArrayStride with the one (or lack of one) the shader has.
                    type_id = TakeNextId();
                    new_inst->ReplaceResultId(type_id);
                    new_inst->ReplaceLinkedId(id_swap_map);
                    type_manager_.AddType(std::move(new_inst), spv_type);
                    break;
                }
                case SpvType::kVector: {
                    const Type* component_type = type_manager_.FindTypeById(id_swap_map[new_inst->Word(2)]);
                    uint32_t component_count = new_inst->Word(3);
                    type_id = type_manager_.GetTypeVector(*component_type, component_count).Id();
                    break;
                }
                case SpvType::kMatrix: {
                    const Type* column_type = type_manager_.FindTypeById(id_swap_map[new_inst->Word(2)]);
                    uint32_t column_count = new_inst->Word(3);
                    type_id = type_manager_.GetTypeMatrix(*column_type, column_count).Id();
                    break;
                }
                case SpvType::kSampledImage: {
                    const Type* image_type = type_manager_.FindTypeById(id_swap_map[new_inst->Word(2)]);
                    type_id = type_manager_.GetTypeSampledImage(*image_type).Id();
                    break;
                }
                case SpvType::kPointer: {
                    auto it = id_swap_map.find(new_inst->ResultId());
                    if (it != id_swap_map.end()) {
                        // already had a OpTypeForwardPointer, so will automatically need a new OpTypePointer
                        type_id = it->second;  // id_swap_map will just update with same value
                        new_inst->ReplaceResultId(type_id);
                        new_inst->ReplaceLinkedId(id_swap_map);
                        type_manager_.AddType(std::move(new_inst), spv_type).Id();
                    } else {
                        spv::StorageClass storage_class = spv::StorageClass(new_inst->Word(2));
                        const Type* pointer_type = type_manager_.FindTypeById(id_swap_map[new_inst->Word(3)]);
                        type_id = type_manager_.GetTypePointer(storage_class, *pointer_type, false).Id();
                    }
                    break;
                }
                case SpvType::kForwardPointer: {
                    // forward reference id swap
                    type_id = TakeNextId();
                    old_result_id = new_inst->Word(1);
                    new_inst->UpdateWord(1, type_id);
                    types_values_constants_.emplace_back(std::move(new_inst));
                    break;
                }
                case SpvType::kStruct: {
                    // For OpTypeStruct, always add them.
                    // Only try to look for definition duplication if asked explicitly.
                    // Chances of adding a struct already defined in original SPIR-V are low, and struct definitions exploration can
                    // be expensive
                    //
                    // Exception: because things like |GpuAvRecordHeader| and |ErrorPayload| look the same we can hit cases where we
                    // will try and link in a Private struct with Offset causeing invalid SPIR-V The simplest solution is just track
                    // explicit layout structs we know we created
                    if (explicit_layout_structs.find(old_result_id) == explicit_layout_structs.end()) {
                        type_id = type_manager_.FindLinkingStructType(*new_inst, id_swap_map);
                    }
                    if (type_id == 0) {
                        type_id = TakeNextId();
                        new_inst->ReplaceResultId(type_id);
                        new_inst->ReplaceLinkedId(id_swap_map);
                        type_manager_.AddType(std::move(new_inst), spv_type).Id();
                    }
                    break;
                }
                case SpvType::kFunction: {
                    // It is not valid to have duplicate OpTypeFunction and some linked in functions will have the same signature
                    new_inst->ReplaceLinkedId(id_swap_map);
                    // First swap out IDs so comparison will be the same
                    const Type* function_type = type_manager_.FindFunctionType(*new_inst.get());
                    const uint32_t old_function_type_id = new_inst->ResultId();
                    if (function_type) {
                        // Just reuse non-unique OpTypeFunction
                        function_type_id_map[old_function_type_id] = function_type->Id();
                    } else {
                        type_id = TakeNextId();
                        function_type_id_map[old_function_type_id] = type_id;
                        new_inst->ReplaceResultId(type_id);
                        type_manager_.AddType(std::move(new_inst), spv_type).Id();
                    }
                    break;
                }
                default:
                    break;
            }

            id_swap_map[old_result_id] = type_id;

        } else if (ConstantOperation(opcode) || IsSpecConstant(opcode)) {
            if (opcode == spv::OpSpecConstant) {
                // Replace LinkConstants with a OpConstant
                uint32_t new_op_constant[4];
                new_op_constant[0] = (4 << 16) | spv::OpConstant;
                new_op_constant[1] = new_inst->Word(1);
                new_op_constant[2] = new_inst->Word(2);
                const uint32_t value = new_inst->Word(3);
                if (value == shader::kLinkShaderId) {
                    new_op_constant[3] = interface_.unique_shader_id;
                } else if (value == shader::kInstErrorBufferLengthId) {
                    new_op_constant[3] = settings_.error_records_count;
                } else if (value == shader::kDescriptorHashingCapacity) {
                    new_op_constant[3] = settings_.descriptor_hashing_total_descriptors;
                }
                new_inst.reset(new Instruction(new_op_constant, kLinkedInstruction));
            } else if (opcode == spv::OpSpecConstantOp) {
                // Apply the SpecConstantOp and generate a new OpConstant
                uint32_t new_op_constant[4];
                new_op_constant[0] = (4 << 16) | spv::OpConstant;
                new_op_constant[1] = new_inst->Word(1);
                new_op_constant[2] = new_inst->Word(2);
                const uint32_t operation = new_inst->Word(3);
                if (operation == spv::OpBitwiseOr) {
                    const Constant* op_1 = type_manager_.FindConstantById(id_swap_map[new_inst->Word(4)]);
                    const Constant* op_2 = type_manager_.FindConstantById(id_swap_map[new_inst->Word(5)]);
                    new_op_constant[3] = op_1->GetValueUint32() | op_2->GetValueUint32();
                } else {
                    assert(false);  // Missing support
                }
                new_inst.reset(new Instruction(new_op_constant, kLinkedInstruction));
            }

            const Type& type = *type_manager_.FindTypeById(id_swap_map[new_inst->TypeId()]);
            const Constant* constant = nullptr;
            // for simplicity, just create a new constant for things other than 32-bit OpConstant as there are rarely-to-none
            // composite/null/true/false constants in linked functions. The extra logic to try and find them is much larger and cost
            // time failing most the searches.
            //
            // If length is 5, it is a 64-bit constant, which we don't care about
            // (we want length of 4 as that means it is 32-bit)
            if (opcode == spv::OpConstant && new_inst->Length() == 4) {
                const uint32_t constant_value = new_inst->Word(3);
                if (type.spv_type_ == SpvType::kInt && type.meta_.scalar.bit_width == 32) {
                    constant = type_manager_.FindConstantInt32(type.Id(), constant_value);
                } else if (type.spv_type_ == SpvType::kFloat && type.meta_.scalar.bit_width == 32) {
                    constant = type_manager_.FindConstantFloat32(type.Id(), constant_value);
                }
            }

            if (!constant) {
                const uint32_t new_result_id = TakeNextId();
                new_inst->ReplaceResultId(new_result_id);
                new_inst->ReplaceLinkedId(id_swap_map);
                constant = &type_manager_.AddConstant(std::move(new_inst), type);
            }
            id_swap_map[old_result_id] = constant->Id();
        } else if (opcode == spv::OpVariable) {
            const spv::StorageClass storage_class = new_inst->StorageClass();
            const bool is_private_var = storage_class == spv::StorageClassPrivate;

            new_inst->ReplaceLinkedId(id_swap_map);  // replace so we can grab the type
            const Type* type = type_manager_.FindTypeById(new_inst->TypeId());
            assert(type->spv_type_ == SpvType::kPointer);
            const Type* pointer_type = type_manager_.FindTypeById(type->inst_.Word(3));

            // Currently we use the fact the only private variable that are struct are for error payload
            if (pointer_type->spv_type_ == SpvType::kStruct && is_private_var &&
                ((info.module.flags & UseErrorPayloadVariable) != 0)) {
                // TODO - This is a hack because SharedMemoryDataRace can inject init_shadow, but never have anything to
                // validate, so we don't actually need the error logging
                if (error_payload_variable_id_ != 0) {
                    // Variable already is in shader, just mark the new result ID
                    AddInterfaceVariables(error_payload_variable_id_, storage_class);
                    id_swap_map[old_result_id] = error_payload_variable_id_;
                }
            } else if (pointer_type->spv_type_ == SpvType::kArray && storage_class == spv::StorageClassWorkgroup &&
                       ((info.module.flags & SharedMemoryDataRace) != 0)) {
                assert(shared_memory_shadow_variable_id_ != 0);
                id_swap_map[old_result_id] = shared_memory_shadow_variable_id_;
                AddInterfaceVariables(shared_memory_shadow_variable_id_, storage_class);
            } else if (storage_class == spv::StorageClassInput && ((info.module.flags & SharedMemoryDataRace) != 0)) {
                uint32_t builtin = 0;
                for (auto& decoration : decorations) {
                    if (decoration->Opcode() == spv::OpDecorate && decoration->Word(1) == old_result_id &&
                        decoration->Word(2) == spv::DecorationBuiltIn &&
                        (decoration->Word(3) == spv::BuiltInLocalInvocationIndex ||
                         decoration->Word(3) == spv::BuiltInSubgroupLocalInvocationId ||
                         decoration->Word(3) == spv::BuiltInSubgroupSize)) {
                        builtin = decoration->Word(3);
                        break;
                    }
                }

                // Can't have duplicate builtin inputs.
                // (We need to replace the gl_LocalInvocationIndex/etc for the incoming shader)
                const Variable& builtin_var = GetBuiltInVariable(builtin);
                id_swap_map[old_result_id] = builtin_var.Id();
            } else {
                const uint32_t new_result_id = TakeNextId();
                AddInterfaceVariables(new_result_id, storage_class);
                id_swap_map[old_result_id] = new_result_id;
                new_inst->ReplaceResultId(new_result_id);

                if (is_private_var && ((info.module.flags & ZeroInitializeUintPrivateVariables) != 0)) {
                    // If we hit this assert, we need to add support for another type
                    if (pointer_type->spv_type_ == SpvType::kInt) {
                        const uint32_t uint32_0_id = type_manager_.GetConstantZeroUint32().Id();
                        new_inst->AppendWord(uint32_0_id);
                    }
                }

                type_manager_.AddVariable(std::move(new_inst), *type);
            }
        } else if (opcode == spv::OpDecorate || opcode == spv::OpMemberDecorate) {
            // We want to drop any SpecId we added
            if (opcode != spv::OpDecorate || new_inst->Word(2) != spv::DecorationSpecId) {
                if (opcode == spv::OpMemberDecorate) {
                    // We have the luxury of knowing our internal structs only get an explicit layout from
                    // |OpMemberDecorate Offset| so no need to check which decoration it is.
                    explicit_layout_structs.insert(new_inst->Word(1));
                }
                decorations.emplace_back(std::move(new_inst));
            }
        } else if (opcode == spv::OpCapability) {
            spv::Capability capability = spv::Capability(new_inst->Word(1));
            // Shader is required and we want to remove Linkage from final shader
            if (capability != spv::CapabilityShader && capability != spv::CapabilityLinkage) {
                // It is valid to have duplicated Capabilities
                capabilities_.emplace_back(std::move(new_inst));
            }
        } else if (opcode == spv::OpExtInstImport) {
            const uint32_t new_result_id = TakeNextId();
            id_swap_map[old_result_id] = new_result_id;
            new_inst->ReplaceResultId(new_result_id);
            ext_inst_imports_.emplace_back(std::move(new_inst));
        } else if (opcode == spv::OpString) {
            const uint32_t new_result_id = TakeNextId();
            id_swap_map[old_result_id] = new_result_id;
            new_inst->ReplaceResultId(new_result_id);
            debug_source_.emplace_back(std::move(new_inst));
        } else if (opcode == spv::OpExtension) {
            extensions_.emplace_back(std::move(new_inst));
        }

        offset += length;
    }

    // because flow-control instructions (ex. OpBranch) do forward references to IDs, do an initial loop to get all OpLabel to have
    // in id_swap_map
    while (offset < info.module.word_count) {
        const uint32_t* inst_word = &info.module.words[offset];
        const uint32_t opcode = *inst_word & 0x0ffffu;
        const uint32_t length = *inst_word >> 16;
        if (opcode == spv::OpLabel) {
            Instruction inst(inst_word, kLinkedInstruction);
            uint32_t new_result_id = TakeNextId();
            id_swap_map[inst.ResultId()] = new_result_id;
        }
        offset += length;
    }

    for (const LinkFunction& link_function : info.functions) {
        AddDebugName(link_function.offline.opname, link_function.id);

        // Add function and copy all instructions to it, while adjusting any IDs
        Function& new_function = functions_.emplace_back(*this);
        // We make things simpler by just putting everything in the first BasicBlock
        // (We need it in a block in case we want to alter this function later with something like DebugPrintf)
        BasicBlock* link_basic_block = nullptr;
        offset = link_function.offline.offset;
        while (offset < info.module.word_count) {
            const uint32_t* inst_word = &info.module.words[offset];
            auto new_inst = std::make_unique<Instruction>(inst_word, kLinkedInstruction);
            const uint32_t opcode = new_inst->Opcode();
            const uint32_t length = new_inst->Length();

            if (opcode == spv::OpFunction) {
                new_inst->UpdateWord(1, id_swap_map[new_inst->Word(1)]);
                new_inst->UpdateWord(2, link_function.id);
                // We originally tried to use DontInline...
                // - Most drivers don't actually support it (NVIDIA 553.31+ supports it)
                // - There is zero way to truly check if it supported or not
                // - We reworked our functions to be smaller because we have to assume it will be inlined
                //
                // ... With all of that, we still "try" as it "should" be faster if it is not inlined
                if (interface_.entry_point_stage & kShaderStageAllRayTracing) {
                    // Found on NVIDIA there are nasty bugs/behavior using this in RTX stages
                    // (clearly no CTS is written to use it)
                    new_inst->UpdateWord(3, spv::FunctionControlMaskNone);
                } else if (settings_.disable_dontinline) {
                    // We have found on some drivers (RTX 5090 with 610.62 driver) will crash on some shaders
                    // This is here to provide a way to turn off DontInline if needed for unblocking people
                    new_inst->UpdateWord(3, spv::FunctionControlMaskNone);
                } else {
                    new_inst->UpdateWord(3, spv::FunctionControlDontInlineMask);
                }
                new_inst->UpdateWord(4, function_type_id_map[new_inst->Word(4)]);
            } else if (opcode == spv::OpLabel) {
                uint32_t new_result_id = id_swap_map[new_inst->ResultId()];
                new_inst->ReplaceResultId(new_result_id);

                // Only do on first label at top of function
                if (!link_basic_block) {
                    auto new_block = std::make_unique<BasicBlock>(std::move(new_inst));
                    auto& added_block = new_function.blocks_.emplace_back(std::move(new_block));
                    link_basic_block = &(*added_block);
                    offset += length;
                    continue;  // prevent adding a null new_inst below
                }
            } else {
                uint32_t result_id = new_inst->ResultId();
                if (result_id != 0) {
                    uint32_t new_result_id = TakeNextId();
                    id_swap_map[result_id] = new_result_id;
                    new_inst->ReplaceResultId(new_result_id);
                }
                new_inst->ReplaceLinkedId(id_swap_map);
            }

            // For a future FindInstruction() make sure everything is added to the inst_map
            const uint32_t result_id = new_inst->ResultId();
            if (result_id != 0) {
                new_function.inst_map_[result_id] = new_inst.get();
            }

            if (link_basic_block) {
                // Need for a possible FindInstruction() lookup
                link_basic_block->instructions_.emplace_back(std::move(new_inst));
            } else {
                new_function.pre_block_inst_.emplace_back(std::move(new_inst));
            }

            if (opcode == spv::OpFunctionEnd) {
                break;
            }

            offset += length;
        }
    }

    // if 2 pointer types are combined, we can't have ArrayStride twice
    vvl::unordered_set<uint32_t> array_strides;
    for (const auto& annotation : annotations_) {
        if (annotation->Opcode() == spv::OpDecorate && annotation->Word(2) == spv::DecorationArrayStride) {
            array_strides.insert(annotation->Word(1));
        }
    }

    for (auto& decoration : decorations) {
        // member decorations have different operand offsets and don't need these checks.
        if (decoration->Opcode() == spv::OpDecorate) {
            if (decoration->Word(2) == spv::DecorationRelaxedPrecision) {
                continue;
            } else if (decoration->Word(2) == spv::DecorationLinkageAttributes) {
                continue;  // remove linkage info
            } else if (decoration->Word(2) == spv::DecorationAliasedPointer) {
                // The way descriptor_heap.comp has to choose between the heap/sampler causes these to be generated, while we know
                // they are not going to be aliased and the 'restrict' keyword seems to not be working as desired
                continue;
            } else if (decoration->Word(2) == spv::DecorationDescriptorSet) {
                // only should be one DescriptorSet to update
                decoration->UpdateWord(3, settings_.output_buffer_descriptor_set);
            } else if (decoration->Word(2) == spv::DecorationBuiltIn &&
                       (decoration->Word(3) == spv::BuiltInLocalInvocationIndex ||
                        decoration->Word(3) == spv::BuiltInSubgroupLocalInvocationId ||
                        decoration->Word(3) == spv::BuiltInSubgroupSize)) {
                // look for a duplicate decoration and don't apply it if found
                auto id = decoration->Word(1);
                id = id_swap_map[id];
                bool found = false;
                for (const auto& annotation : annotations_) {
                    if (annotation->Opcode() == spv::OpDecorate && annotation->Word(1) == id &&
                        annotation->Word(2) == decoration->Word(2) && annotation->Word(3) == decoration->Word(3)) {
                        found = true;
                        break;
                    }
                }
                if (found) {
                    continue;
                }
            }
        }

        decoration->ReplaceLinkedId(id_swap_map);

        if (decoration->Word(2) == spv::DecorationArrayStride) {
            if (!array_strides.insert(decoration->Word(1)).second) {
                continue;
            }
        }

        annotations_.emplace_back(std::move(decoration));
    }
}

// Things that need to be done once if there is any instrumentation.
void Module::PostProcess() {
    if (use_bda_) {
        // Adjust the original addressing model to be PhysicalStorageBuffer64 if not already.
        // A module can only have one OpMemoryModel
        memory_model_[0]->UpdateWord(1, spv::AddressingModelPhysicalStorageBuffer64);
        if (!HasCapability(spv::CapabilityPhysicalStorageBufferAddresses)) {
            AddCapability(spv::CapabilityPhysicalStorageBufferAddresses);
            AddExtension("SPV_KHR_physical_storage_buffer");
        }
    }

    // The instrumentation code has atomicAdd() to update the output buffer
    // If the incoming code only has VulkanMemoryModel it will need to support device scope
    //
    // Found that QueueFamily was added to mostly solve this, if a device doesn't support Device scope we could use QueueFamily, the
    // issue is that the GLSL we have is static and if we use QueueFamily then we "need" the MemoryModel enabled
    if (HasCapability(spv::CapabilityVulkanMemoryModel)) {
        if (!settings_.enabled_features->vulkanMemoryModelDeviceScope) {
            InternalError(
                "GPU-SHADER-INSTRUMENT-SUPPORT",
                "vulkanMemoryModelDeviceScope feature is not supported, but need to let us call atomicAdd to the output buffer");
        }
        AddCapability(spv::CapabilityVulkanMemoryModelDeviceScope);
    }

    // Vulkan 1.1 is required, so if incoming SPIR-V is 1.0, might need to adjust it
    const uint32_t spirv_version_1_0 = 0x00010000;
    if (header_.version == spirv_version_1_0) {
        // SPV_KHR_storage_buffer_storage_class is needed, but glslang removes it from linking functions
        AddExtension("SPV_KHR_storage_buffer_storage_class");

        // Subgroups where added in Vulkan 1.1, so SPIR-V 1.0 can't use them
        // This is a bad hack around for someone using a SPIR-V 1.0
        RemoveCapability(spv::CapabilityGroupNonUniform);
    }
}

void Module::InternalWarning(const char* tag, const std::string& message) {
    if (debug_report_) {
        debug_report_->LogMessage(kWarningBit, tag, {}, interface_.loc, message);
    } else {
        std::cout << "[" << tag << "] " << message << '\n';
    }
}

void Module::InternalError(const char* tag, const std::string& message) {
    if (debug_report_) {
        debug_report_->LogMessage(kErrorBit, tag, {}, interface_.loc, message);
    } else {
        std::cerr << "[" << tag << "] " << message << '\n';
    }
}

}  // namespace spirv
}  // namespace gpuav