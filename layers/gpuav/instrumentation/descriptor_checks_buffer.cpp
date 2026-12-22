/* Copyright (c) 2026 LunarG, Inc.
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

#include <vulkan/vk_enum_string_helper.h>
#include <vulkan/vulkan_core.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include <vulkan/utility/vk_struct_helper.hpp>
#include "drawdispatch/drawdispatch_vuids.h"
#include "gpuav/core/gpuav.h"
#include "gpuav/descriptor_validation/gpuav_descriptor_validation.h"
#include "gpuav/resources/gpuav_state_trackers.h"
#include "gpuav/resources/gpuav_shader_resources.h"
#include "gpuav/resources/gpuav_vulkan_objects.h"
#include "gpuav/shaders/gpuav_error_codes.h"
#include "gpuav/shaders/gpuav_error_header.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"
#include "gpuav/shaders/instrumentation/descriptor_buffer.h"
#include "state_tracker/cmd_buffer_state.h"
#include "state_tracker/descriptor_hashing.h"
#include "utils/descriptor_utils.h"
#include "utils/lock_utils.h"

namespace gpuav {

// We hope people don't ever use Descriptor Buffer and Heap together or we will have double allocation for no reason
struct DescriptorChecksBufferHashTable {
    DescriptorChecksBufferHashTable(CommandBufferSubState& cb, VkDeviceSize slot_count) {
        gpu_slots = cb.gpu_resources_manager.GetArrayBufferRange<shader::DescriptorHashTableSlots>(
            vko::BufferCacheType::DeviceLocal, slot_count);
    }
    vko::BufferRange<shader::DescriptorHashTableSlots> gpu_slots{};
};

void RegisterDescriptorChecksBufferValidation(Validator& gpuav, CommandBufferSubState& cb) {
    if (!gpuav.gpuav_settings.shader_instrumentation.descriptor_checks) {
        return;
    }
    if (!gpuav.enabled_features.descriptorBuffer) {
        return;
    }
    // The only check requires descriptor hashing
    if (!gpuav.global_settings.descriptor_hashing) {
        return;
    }

    cb.on_instrumentation_common_desc_update_functions.emplace_back([&gpuav](CommandBufferSubState& cb, const LastBound& last_bound,
                                                                             const Location&,
                                                                             CommonDescriptorUpdate& out_update) mutable {
        if (out_update.mode != vvl::DescriptorModeBuffer) {
            return;
        }
        // Only way this can happen if you have no descriptor (push constant only)
        // in which case, no one will care about this buffer so can skip
        if (last_bound.ds_slots.empty()) {
            return;
        }

        assert(last_bound.desc_set_pipeline_layout);
        const vvl::PipelineLayout& pipeline_layout = *last_bound.desc_set_pipeline_layout;

        vko::BufferRange<shader::DescriptorBufferEncoding> output_range =
            cb.gpu_resources_manager.GetBufferRange<shader::DescriptorBufferEncoding>(vko::BufferCacheType::HostCoherent);
        shader::DescriptorBufferEncoding* buffer_encoding = output_range.mapped_ptr;

        vko::BufferRange<shader::DescriptorBufferSets> buffer_sets_range =
            cb.gpu_resources_manager.GetArrayBufferRange<shader::DescriptorBufferSets>(vko::BufferCacheType::HostCoherent,
                                                                                       last_bound.ds_slots.size());
        buffer_encoding->descriptors = buffer_sets_range.DeviceAddress();
        vko::GpuPointer<shader::DescriptorBufferSetEncoding>* buffer_sets_ptr = buffer_sets_range.mapped_ptr->sets();

        for (uint32_t ds_i = 0; ds_i < last_bound.ds_slots.size(); ds_i++) {
            const auto& ds_slot = last_bound.ds_slots[ds_i];

            bool skip_set = false;
            // Compatible sets bound with an earlier, larger layout can be past the last layout's set count
            const vvl::DescriptorSetLayout* dsl_state =
                ds_i < pipeline_layout.set_layouts.list.size() ? pipeline_layout.set_layouts.list[ds_i].get() : nullptr;

            if (!dsl_state || dsl_state->Destroyed()) {
                // PositiveDescriptorBuffer.DestroyDescriptor
                // TODO - Handle this as the information should be saved somewhere (GPU Dump has same issue)
                skip_set = true;
            } else {
                const bool is_embedded =
                    (dsl_state->GetCreateFlags() & VK_DESCRIPTOR_SET_LAYOUT_CREATE_EMBEDDED_IMMUTABLE_SAMPLERS_BIT_EXT) != 0;
                const bool is_push_descriptor =
                    (dsl_state->GetCreateFlags() & VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR) != 0;
                if (is_embedded || is_push_descriptor) {
                    skip_set = true;
                }

                if (!ds_slot.descriptor_buffer_binding.has_value() && !is_push_descriptor) {
                    // This means this is just not a proper Descriptor Buffer set
                    // Also happens if they only have a Set = 1 and Set = 0 is empty/null
                    continue;
                }
            }

            vko::BufferRange<shader::DescriptorBufferSetEncoding> set_encoding_range =
                cb.gpu_resources_manager.GetBufferRange<shader::DescriptorBufferSetEncoding>(vko::BufferCacheType::HostCoherent);
            shader::DescriptorBufferSetEncoding* set_encoding_ptr = set_encoding_range.mapped_ptr;

            if (skip_set) {
                // Need way to skip in shader which won't know this information
                set_encoding_ptr->skip = 1;
            } else {
                VkDeviceAddress buffer_address =
                    cb.base.descriptor_buffer.binding_info[ds_slot.descriptor_buffer_binding->index].address;
                buffer_address += ds_slot.descriptor_buffer_binding->offset;

                const VkDescriptorSetLayout dsl_handle = dsl_state->VkHandle();

                std::vector<shader::DescriptorBufferBindingEncoding> binding_encoding;
                for (const auto& dsl_binding : dsl_state->GetBindings()) {
                    VkDeviceSize binding_offset = 0;
                    DispatchGetDescriptorSetLayoutBindingOffsetEXT(gpuav.device, dsl_handle, dsl_binding.binding, &binding_offset);
                    // there is no practical way the offset can be over 4GB
                    binding_encoding.emplace_back(
                        shader::DescriptorBufferBindingEncoding{dsl_binding.binding, (uint32_t)binding_offset});
                }

                if (binding_encoding.empty()) {
                    continue;  // The layout has no descriptors, so nothing at this offset can be out of bounds
                }

                const size_t binding_encoding_size = sizeof(shader::DescriptorBufferBindingEncoding) * binding_encoding.size();
                vko::BufferRange<shader::DescriptorBufferBindingEncodings> binding_encoding_range =
                    cb.gpu_resources_manager.GetArrayBufferRange<shader::DescriptorBufferBindingEncodings>(
                        vko::BufferCacheType::HostCoherent, binding_encoding.size());
                memcpy(binding_encoding_range.mapped_ptr->data(), binding_encoding.data(), binding_encoding_size);

                set_encoding_ptr->buffer_address = buffer_address;
                set_encoding_ptr->bindings = binding_encoding_range.DeviceAddress();
                set_encoding_ptr->binding_count = (uint32_t)binding_encoding.size();
                set_encoding_ptr->skip = 0;
            }

            buffer_sets_ptr[ds_i] = set_encoding_range.DeviceAddress();
        }

        {
            assert(gpuav.global_settings.descriptor_hashing);
            ReadLockGuard guard(gpuav.device_state->descriptor_hashing->map_lock);
            DescriptorChecksBufferHashTable& hash_table_state =
                cb.shared_resources_cache.GetOrCreate<DescriptorChecksBufferHashTable>(
                    cb, gpuav.device_state->descriptor_hashing->table.capacity);
            buffer_encoding->hash_table = hash_table_state.gpu_slots.DeviceAddress();
        }

        out_update.buffer = output_range.buffer;
        out_update.offset = output_range.byte_offset;
        out_update.range = output_range.byte_size;
        out_update.address = output_range.device_address;
        out_update.binding = shader::kBindingInstDescriptorChecks;
    });

    cb.on_pre_cb_submission_functions.emplace_back([](Validator& gpuav, CommandBufferSubState& cb,
                                                      VkCommandBuffer per_submission_cb, gpuav::QueueSubmission& queue_submission,
                                                      gpuav::CommandBufferSubmitInfo& cb_submit_info) {
        if (!gpuav.global_settings.descriptor_hashing) {
            return;
        }

        DescriptorChecksBufferHashTable* hash_table_state = cb.shared_resources_cache.TryGet<DescriptorChecksBufferHashTable>();
        if (!hash_table_state) {
            return;
        }

        // Same as |descriptor_checks_heap.cpp|
        vvl::DescriptorHashing& descriptor_hashing = *gpuav.device_state->descriptor_hashing;
        ReadLockGuard guard(descriptor_hashing.map_lock);
        const VkDeviceSize table_size = descriptor_hashing.table.Size();

        vko::BufferRange<shader::DescriptorHashTableSlots> staging_buffer =
            queue_submission.resources_manager->GetArrayBufferRange<shader::DescriptorHashTableSlots>(
                vko::BufferCacheType::HostCached, descriptor_hashing.table.capacity);
        memcpy(staging_buffer.mapped_ptr->slots(), descriptor_hashing.table.slots.data(), static_cast<size_t>(table_size));
        queue_submission.resources_manager->FlushAllocation(staging_buffer);

        vko::CmdSynchronizedCopyBufferRange(per_submission_cb, hash_table_state->gpu_slots, staging_buffer);
    });

    cb.on_instrumentation_error_logger_register_functions.emplace_back(
        [](Validator& gpuav, CommandBufferSubState& cb, const LastBound& last_bound) {
            CommandBufferSubState::InstrumentationErrorLogger inst_error_logger =
                [](Validator& gpuav, const Location& loc, const shader::ErrorRecord* error_record,
                   const InstrumentedShader* instrumented_shader, InstrumentationError& out_error) {
                    using namespace shader;

                    bool error_found = false;
                    if (shader::GetErrorGroup(error_record) != kErrorGroup_InstDescriptorBuffer) {
                        return error_found;
                    }
                    ReadLockGuard guard(gpuav.device_state->descriptor_hashing->map_lock);
                    if (gpuav.device_state->descriptor_hashing->table.limit_reported) {
                        // If we have hit the limit, we are likely going to spam errors and want them to see
                        // the DESCRIPTOR-HASHING-LIMIT only instead
                        return error_found;
                    }

                    std::ostringstream ss;

                    const uint32_t encoded_set_index = error_record->payload[1];
                    const uint32_t descriptor_set = encoded_set_index >> kInst_DescriptorIndexing_SetShift;
                    const uint32_t descriptor_index = encoded_set_index & kInst_DescriptorIndexing_IndexMask;
                    const uint32_t descriptor_binding = error_record->payload[2];
                    // TODO - Get the OpVariable out as well
                    ss << "[Set " << std::dec << descriptor_set << ", Binding " << descriptor_binding << ", Index "
                       << descriptor_index << "] ";

                    const uint32_t error_sub_code = shader::GetSubError(error_record);
                    // TODO - Print the actual address and how it got to it (similar to GPU Dump)
                    switch (error_sub_code) {
                        case kErrorSubCode_DescriptorBuffer_DescriptorHashing_None: {
                            ss << "is accessing the descriptor buffer but there is no valid descriptor at that location.";
                            out_error.vuid = vvl::CreateActionVuid(loc.function, vvl::ActionVUID::DESCRIPTOR_BUFFER_08116);
                            error_found = true;
                        } break;
                        case kErrorSubCode_DescriptorBuffer_DescriptorHashing_Wrong: {
                            const uint32_t slot_index = error_record->payload[0];
                            const auto& entry = gpuav.device_state->descriptor_hashing->table.slots[slot_index].entry;
                            ss << "is accessing the  descriptor buffer but there is a descriptor there of the wrong type: \n";
                            entry.Describe(*gpuav.device_state, ss);
                            out_error.vuid = vvl::CreateActionVuid(loc.function, vvl::ActionVUID::DESCRIPTOR_BUFFER_08116);
                            error_found = true;
                        } break;
                    }
                    ss << '\n';
                    out_error.message += ss.str();
                    return error_found;
                };

            return inst_error_logger;
        });
}

}  // namespace gpuav
