/* Copyright (c) 2018-2026 The Khronos Group Inc.
 * Copyright (c) 2018-2026 Valve Corporation
 * Copyright (c) 2018-2026 LunarG, Inc.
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

#include <vulkan/vulkan_core.h>
#include <cstdint>
#include <mutex>
#include "containers/container_utils.h"
#include "generated/dispatch_functions.h"
#include "gpuav/resources/gpuav_state_trackers.h"
#include "gpuav/descriptor_validation/gpuav_descriptor_validation.h"
#include "gpuav/instrumentation/gpuav_instrumentation.h"
#include "gpuav/core/gpuav.h"
#include "gpuav/shaders/gpuav_error_header.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"
#include "gpuav/resources/gpuav_vulkan_objects.h"
#include "gpuav/shaders/validation_cmd/build_acceleration_structures.h"
#include "gpuav/syncval/gpuav_syncval.h"
#include "gpuav/validation_cmd/gpuav_draw.h"

#include "gpuav/validation_cmd/gpuav_ray_tracing.h"
#include "profiling/profiling.h"
#include "state_tracker/cmd_buffer_state.h"
#include "state_tracker/last_bound_state.h"
#include "state_tracker/pipeline_layout_state.h"
#include "state_tracker/submission_reference.h"
#include "utils/ray_tracing_utils.h"
#include "utils/vk_api_utils.h"

#include <mutex>

namespace gpuav {

CommandBufferSubState::CommandBufferSubState(Validator& gpuav, vvl::CommandBuffer& cb)
    : vvl::CommandBufferSubState(cb),
      gpu_resources_manager(gpuav, false),
      cmd_errors_counts_buffer_(gpuav),
      gpuav_(gpuav),
      internal_descriptor_buffer_(gpuav) {
    Location loc(vvl::Func::vkAllocateCommandBuffers);
    AllocateResources(loc);
}

CommandBufferSubState::~CommandBufferSubState() { ResetCBState(true); }

void CommandBufferSubState::AllocateResources(const Location& loc) {
    VkResult result = VK_SUCCESS;

    // Instrumentation descriptor set layout
    if (instrumentation_desc_set_layout_ == VK_NULL_HANDLE) {
        assert(!gpuav_.instrumentation_bindings_.empty());
        VkDescriptorSetLayoutCreateInfo instrumentation_desc_set_layout_ci = vku::InitStructHelper();
        instrumentation_desc_set_layout_ci.bindingCount = static_cast<uint32_t>(gpuav_.instrumentation_bindings_.size());
        instrumentation_desc_set_layout_ci.pBindings = gpuav_.instrumentation_bindings_.data();
        result = DispatchCreateDescriptorSetLayout(gpuav_.device, &instrumentation_desc_set_layout_ci, nullptr,
                                                   &instrumentation_desc_set_layout_);
        if (result != VK_SUCCESS) {
            gpuav_.InternalError(gpuav_.device, loc, "Unable to create instrumentation descriptor set layout.");
            return;
        }
    }

    // Error output buffer
    {
        error_output_buffer_range_ = gpu_resources_manager.GetHostCoherentBufferRange(shader::kErrorBufferByteSize);
        if (error_output_buffer_range_.buffer == VK_NULL_HANDLE) {
            return;
        }

        memset(error_output_buffer_range_.offset_mapped_ptr, 0, (size_t)error_output_buffer_range_.size);

        ((uint32_t*)error_output_buffer_range_.offset_mapped_ptr)[shader::error_buffer_u32_size_member_offset] =
            uint32_t(error_output_buffer_range_.size / sizeof(uint32_t));

        cmd_buffer_id_ = gpuav_.next_cmd_buffer_id_++;
        ((uint32_t*)error_output_buffer_range_.offset_mapped_ptr)[shader::error_buffer_cmd_buffer_id_member_offset] =
            cmd_buffer_id_;

        if (gpuav_.gpuav_settings.shader_instrumentation.descriptor_checks) {
            ((uint32_t*)error_output_buffer_range_.offset_mapped_ptr)[shader::error_buffer_flags_member_offset] =
                shader::inst_buffer_oob_enabled;
        }
    }

    // Commands errors counts buffer
    {
        if (cmd_errors_counts_buffer_.IsDestroyed()) {
            VkBufferCreateInfo buffer_info = vku::InitStructHelper();
            buffer_info.size = GetCmdErrorsCountsBufferByteSize();
            buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
            VmaAllocationCreateInfo alloc_info = {};
            alloc_info.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            alloc_info.preferredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
            result = cmd_errors_counts_buffer_.Create(&buffer_info, &alloc_info);
            if (result != VK_SUCCESS) {
                return;
            }
        }

        cmd_errors_counts_buffer_.Clear();
    }
}

// Common logic after any draw/dispatch/traceRays
void CommandBufferSubState::RecordActionCommand(LastBound& last_bound, const Location&) {
    PostCallSetupShaderInstrumentationResources(gpuav_, *this, last_bound);
    IncrementActionCommandCount(last_bound.bind_point);

    push_data_updated = false;
}

void CommandBufferSubState::UpdateLastBoundDescriptorSets(VkPipelineBindPoint bind_point, const Location& loc) {
    descriptor::UpdateBoundDescriptors(gpuav_, *this, bind_point, loc);
}

void CommandBufferSubState::Destroy() { ResetCBState(true); }

void CommandBufferSubState::Reset(const Location& loc) {
    ResetCBState(false);
    // TODO: Calling AllocateResources in Reset like so is a kind of a hack,
    // relying on CommandBuffer internal logic to work.
    // Tried to call it in ResetCBState, hang on command buffer mutex :/
    AllocateResources(loc);
}

void CommandBufferSubState::RecordPushConstants(VkPipelineLayout layout, VkShaderStageFlags stage_flags, uint32_t offset,
                                                uint32_t size, const void* values) {
    PushConstantData push_constant_data;
    push_constant_data.layout = layout;
    push_constant_data.stage_flags = stage_flags;
    push_constant_data.offset = offset;
    push_constant_data.values.resize(size);
    auto byte_values = static_cast<const std::byte*>(values);
    std::copy(byte_values, byte_values + size, push_constant_data.values.data());
    // Always add submitted push constant values, even if the same data is already stored.
    // Storing duplicated data, or data submitted by one vkCmdPushConstants call
    // and overridden by a subsequent one is not a problem.
    // push_constant_data_chunks is intended to be parsed from 0 to N,
    // thus going through the history in order, so even though it is
    // possibly suboptimal push constant data is correct.
    push_constant_data_chunks.emplace_back(push_constant_data);
}

void CommandBufferSubState::ClearPushConstants() { push_constant_data_chunks.clear(); }

void CommandBufferSubState::RecordPushData(const VkPushDataInfoEXT& push_data_info) {
    if (push_data_value.empty()) {
        push_data_value.resize((size_t)base.dev_data.phys_dev_ext_props.descriptor_heap_props.maxPushDataSize);
    }

    memcpy(push_data_value.data() + push_data_info.offset, push_data_info.data.address, push_data_info.data.size);
    push_data_updated = true;
}

void CommandBufferSubState::ClearPushData() { push_data_value.clear(); }

void CommandBufferSubState::RecordBindResourceHeap() { descriptor::UpdateBoundDescriptorHeap(gpuav_, *this, false); }

void CommandBufferSubState::RecordBindSamplerHeap() { descriptor::UpdateBoundDescriptorHeap(gpuav_, *this, true); }

void CommandBufferSubState::RecordEndRendering(const VkRenderingEndInfoEXT*) {
    syncval::CopyDrawCounts(*this);
    valcmd::FlushValidationCmds(gpuav_, *this);
}

void CommandBufferSubState::RecordEndRenderPass(const VkSubpassEndInfo*, const Location&) {
    syncval::CopyDrawCounts(*this);
    valcmd::FlushValidationCmds(gpuav_, *this);
}

// For things like vkCmdCopyImage there is no "last bound" as not shaders are attached to it
void CommandBufferSubState::AddCommandErrorLogger(const Location& loc, const LastBound* last_bound, ErrorLoggerFunc func) {
    if (command_error_loggers_.size() == gpuav_.gpuav_settings.invalid_index_command) {
        return;
    }

    const uint32_t label_command_i = base.GetLastLabelCommandIndex();
    command_error_loggers_.emplace_back(CommandBufferSubState::CommandErrorLogger{
        loc, last_bound ? last_bound->cb_state.GetObjectList(last_bound->bind_point) : LogObjectList{VkHandle()}, std::move(func),
        label_command_i});
}

void CommandBufferSubState::ResetCBState(bool should_destroy) {
    // Free or return to cache GPU resources

    on_instrumentation_error_logger_register_functions.clear();
    on_instrumentation_common_desc_update_functions.clear();
    on_cb_completion_functions.clear();
    on_post_cb_submission_functions.clear();
    on_pre_cb_submission_functions.clear();
    pending_submissions_.clear();
    shared_resources_cache.Clear();

    if (should_destroy) {
        gpu_resources_manager.DestroyResources();
    } else {
        gpu_resources_manager.ReturnResources();
    }
    command_error_loggers_.clear();

    if (should_destroy && instrumentation_desc_set_layout_ != VK_NULL_HANDLE) {
        DispatchDestroyDescriptorSetLayout(gpuav_.device, instrumentation_desc_set_layout_, nullptr);
        instrumentation_desc_set_layout_ = VK_NULL_HANDLE;
    }

    if (should_destroy) {
        error_output_buffer_range_ = {};
        cmd_errors_counts_buffer_.Destroy();

        internal_descriptor_buffer_.Destroy();
    }

    draw_index = 0;
    compute_index = 0;
    trace_rays_index = 0;

    resource_descriptor_buffer_index_ = 0;

    push_data_updated = false;

    ClearPushConstants();
}

void CommandBufferSubState::IncrementActionCommandCount(VkPipelineBindPoint bind_point) {
    if (bind_point == VK_PIPELINE_BIND_POINT_GRAPHICS) {
        draw_index++;
        if (draw_index > gpuav_.gpuav_settings.invalid_index_command) {
            draw_index = gpuav_.gpuav_settings.invalid_index_command;
        }
    } else if (bind_point == VK_PIPELINE_BIND_POINT_COMPUTE) {
        compute_index++;
        if (compute_index > gpuav_.gpuav_settings.invalid_index_command) {
            compute_index = gpuav_.gpuav_settings.invalid_index_command;
        }
    } else if (bind_point == VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR) {
        trace_rays_index++;
        if (trace_rays_index > gpuav_.gpuav_settings.invalid_index_command) {
            trace_rays_index = gpuav_.gpuav_settings.invalid_index_command;
        }
    }
}

uint32_t CommandBufferSubState::GetActionCommandIndex(VkPipelineBindPoint bind_point) const {
    return (bind_point == VK_PIPELINE_BIND_POINT_GRAPHICS)          ? draw_index
           : (bind_point == VK_PIPELINE_BIND_POINT_COMPUTE)         ? compute_index
           : (bind_point == VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR) ? trace_rays_index
                                                                    : 0;
}

uint32_t CommandBufferSubState::GetTotalActionCommandCount() const { return draw_index + compute_index + trace_rays_index; }

vko::Buffer& CommandBufferSubState::GetInternalDescriptorBuffer() {
    if (internal_descriptor_buffer_.IsDestroyed()) {
        VkBufferCreateInfo buffer_info = vku::InitStructHelper();
        // TODO - This is about 6MB and need a fraction of this if using DebugPrintf only
        buffer_info.size = gpuav_.resource_descriptor_buffer_stride_ * gpuav_.gpuav_settings.indices_buffer_count;
        buffer_info.usage = VK_BUFFER_USAGE_RESOURCE_DESCRIPTOR_BUFFER_BIT_EXT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        VmaAllocationCreateInfo alloc_info = {};
        alloc_info.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        alloc_info.preferredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        const VkResult result = internal_descriptor_buffer_.Create(&buffer_info, &alloc_info);
        if (result != VK_SUCCESS) {
            gpuav_.InternalVmaError(base.Handle(), result, "Failed to create an internal resource Descriptor Buffer.");
        }
    }
    return internal_descriptor_buffer_;
}

struct FenceWaiter {
    // FenceWaiter is accessed by PostSubmit and by queue thread's Retire at the same time.
    std::mutex lock;
    std::vector<VkFence> fences;
};

bool CommandBufferSubState::PreSubmit(QueueSubState& queue, uint64_t seq, const Location& loc,
                                      gpuav::QueueSubmission& queue_submission, gpuav::CommandBufferSubmitInfo& cb_submit_info,
                                      const vvl::CommandBufferSubmitInfo& cb_info) {
    VVL_ZoneScoped;
    if (!on_pre_cb_submission_functions.empty()) {
        // Tying submission.gpuav allocation to work to be executed by the
        // on_pre_cb_submission_functions lambdas is maybe a bit funky,
        // given on_post_cb_submission_functions and on_cb_completion_functions
        // also may need to access submission.gpuav
        // For now in practice it is fine:
        // Lambdas in on_post_cb_submission_functions and on_cb_completion_functions
        // assume work previously done in corresponding on_pre_cb_submission_functions
        // lambdas => they will always see a valid submission.gpuav
        //
        // If this assumption is to breack, it will fail loudly anyway
        if (!queue_submission.resources_manager) {
            vko::GpuResourcesManagerCache& cache = queue.shared_resources_cache.GetOrCreate<vko::GpuResourcesManagerCache>(gpuav_);
            queue_submission.resources_manager = cache.Get();
        }

        vko::CommandPool& cb_pool =
            queue.shared_resources_cache.GetOrCreate<vko::CommandPool>(gpuav_, queue.base.queue_family_index);
        auto [per_pre_submission_cb, fence] = cb_pool.GetCommandBuffer(loc);
        if (per_pre_submission_cb == VK_NULL_HANDLE) {
            return false;
        }
        DispatchResetCommandBuffer(per_pre_submission_cb, 0);
        VkCommandBufferBeginInfo cb_bi = vku::InitStructHelper();
        cb_bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        DispatchBeginCommandBuffer(per_pre_submission_cb, &cb_bi);
        for (auto& pre_submission_func : on_pre_cb_submission_functions) {
            pre_submission_func(gpuav_, *this, per_pre_submission_cb, queue_submission, cb_submit_info);
        }
        DispatchEndCommandBuffer(per_pre_submission_cb);

        VkSubmitInfo submit_info = vku::InitStructHelper();
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &per_pre_submission_cb;
        const VkResult result = DispatchQueueSubmit(queue.base.VkHandle(), 1, &submit_info, fence);
        if (result == VK_ERROR_DEVICE_LOST) {
            gpuav_.PublishDeviceLost(Location(vvl::Func::vkQueueSubmit));
            return false;
        } else if (result != VK_SUCCESS) {
            gpuav_.InternalError(queue.Handle(), loc, "Failed to submit per pre submission command buffer");
            return false;
        }
    }

    AddSubmissionCompletion(queue.VkHandle(), seq, loc, queue_submission, cb_submit_info, cb_info);

    return true;
}

bool CommandBufferSubState::PostSubmit(QueueSubState& queue, const Location& loc, gpuav::QueueSubmission& queue_submission,
                                       gpuav::CommandBufferSubmitInfo& cb_submit_info) {
    VVL_ZoneScoped;
    if (!on_post_cb_submission_functions.empty()) {
        vko::CommandPool& cb_pool =
            queue.shared_resources_cache.GetOrCreate<vko::CommandPool>(gpuav_, queue.base.queue_family_index);
        auto [per_post_submission_cb, fence] = cb_pool.GetCommandBuffer(loc);
        if (per_post_submission_cb == VK_NULL_HANDLE) {
            return false;
        }
        DispatchResetCommandBuffer(per_post_submission_cb, 0);
        VkCommandBufferBeginInfo cb_bi = vku::InitStructHelper();
        cb_bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        DispatchBeginCommandBuffer(per_post_submission_cb, &cb_bi);
        for (auto& post_submission_func : on_post_cb_submission_functions) {
            post_submission_func(gpuav_, *this, per_post_submission_cb, queue_submission, cb_submit_info);
        }
        DispatchEndCommandBuffer(per_post_submission_cb);

        VkSubmitInfo submit_info = vku::InitStructHelper();
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &per_post_submission_cb;
        // On failure the fence never gets signaled, so it must not be handed to the FenceWaiter
        const VkResult result = DispatchQueueSubmit(queue.base.VkHandle(), 1, &submit_info, fence);
        if (result == VK_ERROR_DEVICE_LOST) {
            gpuav_.PublishDeviceLost(Location(vvl::Func::vkQueueSubmit));
            return false;
        } else if (result != VK_SUCCESS) {
            gpuav_.InternalError(queue.Handle(), loc, "Failed to submit per post submission command buffer");
            return false;
        }

        FenceWaiter& fence_waiter = queue.shared_resources_cache.GetOrCreate<FenceWaiter>();
        std::lock_guard<std::mutex> fence_waiter_guard(fence_waiter.lock);
        fence_waiter.fences.emplace_back(fence);
    }

    return true;
}

void CommandBufferSubState::AddSubmissionCompletion(VkQueue queue, uint64_t seq, const Location& loc,
                                                    const gpuav::QueueSubmission& queue_submission,
                                                    const gpuav::CommandBufferSubmitInfo& cb_submit_info,
                                                    const vvl::CommandBufferSubmitInfo& cb_info) {
    pending_submissions_.emplace_back(SubmissionInfo{queue, seq, loc, queue_submission, cb_submit_info, cb_info});
}

void CommandBufferSubState::CompleteAllSubmissions() {
    for (SubmissionInfo& info : pending_submissions_) {
        OnCompletion(info.queue, info.queue_submission, vvl::kU64Max, info.cb_submit_info, info.cb_info, info.loc.Get());
    }
    pending_submissions_.clear();
}

// For the given command buffer, map its debug data buffers and read their contents for analysis.
void CommandBufferSubState::OnCompletion(VkQueue queue, gpuav::QueueSubmission& queue_submission, uint64_t submission_seq,
                                         gpuav::CommandBufferSubmitInfo& cb_submit_info_gpuav,
                                         const vvl::CommandBufferSubmitInfo& cb_submit_info_vvl, const Location& submission_loc) {
    VVL_ZoneScoped;

    if (gpuav_.aborted_) {
        return;
    }

    // Remove current command buffer submission from pending list
    if (submission_seq != vvl::kU64Max) {
        vvl::erase_if(pending_submissions_, [queue, submission_seq](const CommandBufferSubState::SubmissionInfo& info) {
            return info.queue == queue && info.seq == submission_seq;
        });
    }

    // CommandBuffer::Destroy can happen on an other thread,
    // so when getting here after acquiring command buffer's lock,
    // make sure there are still things to process
    if (error_output_buffer_range_.buffer == VK_NULL_HANDLE) {
        return;
    }

    {
        GpuError gpu_error{};
        const bool is_device_lost = gpuav_.device_state->dispatch_device_->is_device_lost;

        auto error_output_buffer_ptr = (uint32_t*)error_output_buffer_range_.offset_mapped_ptr;

        // The second word in the debug output buffer is the number of words that would have
        // been written by the shader instrumentation, if there was enough room in the buffer we provided.
        // The number of words actually written by the shaders is determined by the size of the buffer
        // we provide via the descriptor. So, we process only the number of words that can fit in the
        // buffer.
        uint32_t total_words = error_output_buffer_ptr[shader::error_buffer_used_size_member_offset];
        const uint32_t* error_records_start = &error_output_buffer_ptr[shader::error_buffer_data_member_offset];
        const uint32_t* error_records_end = error_output_buffer_ptr + shader::kErrorBufferDataLength;

        // With shader abort, the error records are read from the abort messages instead of the error buffer
        std::vector<uint32_t> abort_error_records;
        if (is_device_lost && gpuav_.gpuav_settings.shader_abort) {
            abort_error_records = gpuav_.FindShaderAbortErrorRecords(cmd_buffer_id_, submission_loc);
        }

        if (!abort_error_records.empty()) {
            total_words = uint32_t(abort_error_records.size());
            // a record size of zero ends the loop below
            abort_error_records.push_back(0);

            error_records_start = abort_error_records.data();
            error_records_end = error_records_start + abort_error_records.size();

            gpu_error.error_msg_prefix =
                "GPU-AV injected an OpAbortKHR and an error was found, which is the reason the device was lost "
                "(VK_ERROR_DEVICE_LOST).\n";
        } else if (is_device_lost) {
            gpu_error.error_msg_prefix =
                "[WARNING] A device lost occurred. Trying to print an error GPU-AV might have gathered. Since GPU buffers storing "
                "GPU-AV errors are in theory undefined in this context, error messages may be inaccurate or wrongly report a "
                "nonexistent error. In practice, memory tends to hold up, and reads are fine.\n";
        }

        // A zero here means that the shader instrumentation didn't write anything.
        if (total_words != 0) {
            const uint32_t* error_record_ptr = error_records_start;
            uint32_t record_size = error_record_ptr[shader::kHeader_ErrorRecordSizeOffset];
            assert(record_size == shader::kErrorRecordDwordSize || is_device_lost);

            while (record_size > 0 && (error_record_ptr + record_size) <= error_records_end) {
                const uint32_t error_logger_i =
                    error_record_ptr[shader::kHeader_ActionIdErrorLoggerIdOffset] & shader::kErrorLoggerId_Mask;

                if (error_logger_i >= gpuav_.gpuav_settings.indices_buffer_count) {
                    assert(is_device_lost);
                    if (!is_device_lost) {
                        const LogObjectList objlist(queue, VkHandle());
                        gpuav_.InternalError(objlist, submission_loc,
                                             "Out of bound error logger access, but no device loss was detected.");
                    }
                    break;
                } else if (error_logger_i == gpuav_.gpuav_settings.invalid_index_command) {
                    const LogObjectList objlist(queue, VkHandle());
                    gpuav_.LogGpuError(
                        gpu_error, "GPUAV-Overflow-Unknown", queue, submission_loc,
                        "An error was detected, but after internal limit of %" PRIu32
                        " action commands in a command buffer, we are unable to track which validation error "
                        "occurred.\nThis can be adjusted setting env var VK_LAYER_GPUAV_MAX_INDICES_COUNT to a higher value.",
                        gpuav_.gpuav_settings.invalid_index_command);
                    break;  // only report once
                } else {
                    // normal case
                    const CommandErrorLogger& error_logger = GetErrorLogger(error_logger_i);
                    const LogObjectList objlist(queue, error_logger.objlist);

                    std::string debug_region_name = vvl::CommandBuffer::GetDebugRegionName(
                        base.GetLabelCommands(), error_logger.label_cmd_i, cb_submit_info_vvl.initial_label_stack);
                    Location loc_with_debug_region(error_logger.loc.Get(), debug_region_name, submission_loc.frame_id);
                    error_logger.func({error_record_ptr, loc_with_debug_region, objlist, gpu_error});
                }

                // Next record
                error_record_ptr += record_size;
                record_size = error_record_ptr[shader::kHeader_ErrorRecordSizeOffset];
            }

            VVL_TracyPlot("GPU-AV errors count", int64_t(total_words / shader::kErrorRecordDwordSize));

            // Clear the written size and any error messages. Note that this preserves the first word, which contains flags.
            assert(shader::kErrorBufferByteSize > shader::error_buffer_data_member_offset);
            error_output_buffer_ptr[shader::error_buffer_used_size_member_offset] = 0;
            memset(&error_output_buffer_ptr[shader::error_buffer_data_member_offset], 0,
                   size_t(error_output_buffer_range_.size) - (shader::error_buffer_data_member_offset * sizeof(uint32_t)));
        }
        error_output_buffer_ptr[shader::error_buffer_used_size_member_offset] = 0;
    }

    cmd_errors_counts_buffer_.Clear();

    bool success = true;
    for (auto& on_cb_completion_func : on_cb_completion_functions) {
        success = on_cb_completion_func(gpuav_, *this, queue_submission, cb_submit_info_gpuav, cb_submit_info_vvl, submission_loc);
        if (!success) {
            break;
        }
    }
}

QueueSubState::QueueSubState(Validator& gpuav, vvl::Queue& q) : vvl::QueueSubState(q), gpuav_(gpuav), timeline_khr_(false) {}

QueueSubState::~QueueSubState() { Destroy(); }

void QueueSubState::Destroy() {
    shared_resources_cache.Clear();

    if (barrier_command_buffer_) {
        DispatchFreeCommandBuffers(gpuav_.device, barrier_command_pool_, 1, &barrier_command_buffer_);
        barrier_command_buffer_ = VK_NULL_HANDLE;
    }
    if (barrier_command_pool_) {
        DispatchDestroyCommandPool(gpuav_.device, barrier_command_pool_, nullptr);
        barrier_command_pool_ = VK_NULL_HANDLE;
    }
    if (barrier_sem_) {
        DispatchDestroySemaphore(gpuav_.device, barrier_sem_, nullptr);
        barrier_sem_ = VK_NULL_HANDLE;
    }
}

// #ARNO_TODO do we still need that?
// Submit a memory barrier on graphics queues.
// Lazy-create and record the needed command buffer.
// Called from PostSubmit, so with the queue lock held
void QueueSubState::SubmitBarrier(const Location& loc, uint64_t seq) {
    if (barrier_command_pool_ == VK_NULL_HANDLE) {
        VkResult result = VK_SUCCESS;

        VkCommandPoolCreateInfo pool_create_info = vku::InitStructHelper();
        pool_create_info.queueFamilyIndex = base.queue_family_index;
        result = DispatchCreateCommandPool(gpuav_.device, &pool_create_info, nullptr, &barrier_command_pool_);
        if (result != VK_SUCCESS) {
            gpuav_.InternalError(VkHandle(), loc, "Unable to create command pool for barrier CB.");
            barrier_command_pool_ = VK_NULL_HANDLE;
            return;
        }

        VkCommandBufferAllocateInfo buffer_alloc_info = vku::InitStructHelper();
        buffer_alloc_info.commandPool = barrier_command_pool_;
        buffer_alloc_info.commandBufferCount = 1;
        buffer_alloc_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        result = DispatchAllocateCommandBuffers(gpuav_.device, &buffer_alloc_info, &barrier_command_buffer_);
        if (result != VK_SUCCESS) {
            gpuav_.InternalError(VkHandle(), loc, "Unable to create barrier command buffer.");
            DispatchDestroyCommandPool(gpuav_.device, barrier_command_pool_, nullptr);
            barrier_command_pool_ = VK_NULL_HANDLE;
            barrier_command_buffer_ = VK_NULL_HANDLE;
            return;
        }

        VkSemaphoreTypeCreateInfo semaphore_type_create_info = vku::InitStructHelper();
        semaphore_type_create_info.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        semaphore_type_create_info.initialValue = 0;

        VkSemaphoreCreateInfo semaphore_create_info = vku::InitStructHelper(&semaphore_type_create_info);

        result = DispatchCreateSemaphore(gpuav_.device, &semaphore_create_info, nullptr, &barrier_sem_);
        if (result != VK_SUCCESS) {
            gpuav_.InternalError(gpuav_.device, loc, "Unable to create barrier semaphore.");
            DispatchDestroyCommandPool(gpuav_.device, barrier_command_pool_, nullptr);
            barrier_command_pool_ = VK_NULL_HANDLE;
            barrier_command_buffer_ = VK_NULL_HANDLE;
            return;
        }

        // Hook up command buffer dispatch
        gpuav_.vk_set_device_loader_data_(gpuav_.device, barrier_command_buffer_);

        // Record a global memory barrier to force availability of device memory operations to the host domain.
        VkCommandBufferBeginInfo barrier_cmd_buffer_begin_info = vku::InitStructHelper();
        barrier_cmd_buffer_begin_info.flags |= VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;
        result = DispatchBeginCommandBuffer(barrier_command_buffer_, &barrier_cmd_buffer_begin_info);
        if (result == VK_SUCCESS) {
            VkMemoryBarrier memory_barrier = vku::InitStructHelper();
            memory_barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
            memory_barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            DispatchCmdPipelineBarrier(barrier_command_buffer_, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0,
                                       1, &memory_barrier, 0, nullptr, 0, nullptr);
            DispatchEndCommandBuffer(barrier_command_buffer_);
        }
    }

    if (barrier_command_buffer_ != VK_NULL_HANDLE) {
        VkTimelineSemaphoreSubmitInfo timeline_semaphore_submit_info = vku::InitStructHelper();
        timeline_semaphore_submit_info.signalSemaphoreValueCount = 1;
        timeline_semaphore_submit_info.pSignalSemaphoreValues = &seq;

        VkSubmitInfo submit_info = vku::InitStructHelper(&timeline_semaphore_submit_info);

        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &barrier_command_buffer_;
        submit_info.signalSemaphoreCount = 1;
        submit_info.pSignalSemaphores = &barrier_sem_;

        if (DispatchQueueSubmit(VkHandle(), 1, &submit_info, VK_NULL_HANDLE) == VK_ERROR_DEVICE_LOST) {
            gpuav_.PublishDeviceLost(Location(vvl::Func::vkQueueSubmit));
        }
    }
}

void QueueSubState::PreSubmit(std::vector<vvl::QueueSubmission>& submissions) {
    // The helper can remove this substate if GPU-AV aborts
    auto& gpuav = gpuav_;
    if (gpuav.device_state->dispatch_device_->is_device_lost) {
        gpuav.ReportDeviceLostErrors();
        return;
    }
    if (gpuav.aborted_) {
        return;
    }
    PreSubmitCommandBuffers(submissions);
    // The command buffer locks have been released, including on failure
    if (gpuav.device_state->dispatch_device_->is_device_lost) {
        gpuav.ReportDeviceLostErrors();
    }
}

void QueueSubState::PreSubmitCommandBuffers(std::vector<vvl::QueueSubmission>& submissions) {
    const bool syncval_enabled = syncval::IsEnabled(gpuav_);
    bool success = true;
    for (auto& submission : submissions) {
        auto loc = submission.loc.Get();

        for (auto [cb_info_i, cb_info] : vvl::enumerate(submission.cb_infos)) {
            // Write lock, PreSubmit stores the submission in the command buffer
            auto guard = cb_info.cb->WriteLock();
            auto& gpu_cb = SubState(*cb_info.cb);

            {
                auto& cb_submission = submission.gpuav.cb_infos.emplace_back();
                if (syncval_enabled) {
                    syncval::PrepareData(gpu_cb, base, submission, uint32_t(cb_info_i));
                }
                success = gpu_cb.PreSubmit(*this, submission.seq, loc, submission.gpuav.queue, cb_submission, cb_info);
                if (!success) {
                    return;
                }
            }

            for (auto* secondary_cb : gpu_cb.base.linked_command_buffers) {
                auto secondary_guard = secondary_cb->WriteLock();
                auto& secondary_gpu_cb = SubState(*secondary_cb);
                auto& cb_submission = submission.gpuav.cb_infos.emplace_back();
                success = secondary_gpu_cb.PreSubmit(*this, submission.seq, loc, submission.gpuav.queue, cb_submission, cb_info);
                if (!success) {
                    return;
                }
            }
        }
    }
}

bool QueueSubState::PostSubmit(vvl::QueueSubmission& submission) {
    // The helper can remove this substate if GPU-AV aborts
    auto& gpuav = gpuav_;
    if (gpuav.device_state->dispatch_device_->is_device_lost) {
        gpuav.ReportDeviceLostErrors();
        return false;
    }
    if (gpuav.aborted_) {
        return false;
    }
    const bool success = PostSubmitCommandBuffers(submission);
    // The command buffer locks have been released, including on failure
    if (gpuav.device_state->dispatch_device_->is_device_lost) {
        gpuav.ReportDeviceLostErrors();
        return false;
    }
    return success;
}

bool QueueSubState::PostSubmitCommandBuffers(vvl::QueueSubmission& submission) {
    auto loc = submission.loc.Get();
    if (loc.function == vvl::Func::vkQueuePresentKHR) {
        // Present batches have no GPU-AV work and more importantly, they
        // must not submit the barrier (the same check as in Retire).
        return true;
    }
    size_t cb_submission_i = 0;
    for (auto [cb_info_i, cb_info] : vvl::enumerate(submission.cb_infos)) {
        auto guard = cb_info.cb->ReadLock();
        auto& gpu_cb = SubState(*cb_info.cb);

        {
            auto& cb_submission = submission.gpuav.cb_infos[cb_submission_i++];
            if (!gpu_cb.PostSubmit(*this, loc, submission.gpuav.queue, cb_submission)) {
                return false;
            }
        }
        for (auto* secondary_cb : gpu_cb.base.linked_command_buffers) {
            auto secondary_guard = secondary_cb->ReadLock();
            auto& secondary_gpu_cb = SubState(*secondary_cb);
            auto& cb_submission = submission.gpuav.cb_infos[cb_submission_i++];
            if (!secondary_gpu_cb.PostSubmit(*this, loc, submission.gpuav.queue, cb_submission)) {
                return false;
            }
        }
    }
    if (submission.is_last_submission) {
        SubmitBarrier(loc, submission.seq);
    }
    return true;
}

void QueueSubState::Retire(vvl::QueueSubmission& submission) {
    VVL_ZoneScoped;

    if (submission.loc.Get().function == vvl::Func::vkQueuePresentKHR) {
        // Present batch does not have any GPU-AV work to post process, skip it.
        // This is also needed for correctness. QueuePresent does not have a PostSubmit call
        // that signals barrier_sem_. The following timeline wait must not be called.
        return;
    }

    retiring_.emplace_back(
        QueueSubmitInfo{submission.cb_infos, submission.gpuav, submission.gpuav_to_syncval_data, submission.seq});
    if (submission.is_last_submission) {
        VkSemaphoreWaitInfo wait_info = vku::InitStructHelper();
        wait_info.semaphoreCount = 1;
        wait_info.pSemaphores = &barrier_sem_;
        wait_info.pValues = &submission.seq;

        // Skip syncval readback on timeout because the data may not be ready
        bool barrier_wait_succeeded = false;

        if (!gpuav_.device_state->dispatch_device_->is_device_lost) {
            if (timeline_khr_) {
                const VkResult result = DispatchWaitSemaphoresKHR(gpuav_.device, &wait_info, 1'000'000'000);
                barrier_wait_succeeded = result == VK_SUCCESS;
                if (result == VK_ERROR_DEVICE_LOST) {
                    gpuav_.PublishDeviceLost(Location(vvl::Func::vkWaitSemaphoresKHR));
                }
            } else {
                const VkResult result = DispatchWaitSemaphores(gpuav_.device, &wait_info, 1'000'000'000);
                barrier_wait_succeeded = result == VK_SUCCESS;
                if (result == VK_ERROR_DEVICE_LOST) {
                    gpuav_.PublishDeviceLost(Location(vvl::Func::vkWaitSemaphores));
                }
            }
        }

        if (FenceWaiter* fence_waiter = shared_resources_cache.TryGet<FenceWaiter>()) {
            std::vector<VkFence> fences;
            // Lock for a short time just to move the fences, so DispatchWaitForFences
            // below does not block PostSubmit from adding new fences.
            {
                std::lock_guard<std::mutex> fence_waiter_guard(fence_waiter->lock);
                fences = std::move(fence_waiter->fences);
                fence_waiter->fences.clear();
            }
            if (!fences.empty() && !gpuav_.device_state->dispatch_device_->is_device_lost) {
                if (DispatchWaitForFences(gpuav_.device, uint32_t(fences.size()), fences.data(), VK_TRUE, UINT64_MAX) ==
                    VK_ERROR_DEVICE_LOST) {
                    gpuav_.PublishDeviceLost(Location(vvl::Func::vkWaitForFences));
                }
            }
        }

        for (auto [retiring_i, submit_info] : vvl::enumerate(retiring_)) {
            size_t cb_submission_i = 0;
            for (auto [cb_info_i, cb_info] : vvl::enumerate(submit_info.cb_submit_infos)) {
                auto guard = cb_info.cb->WriteLock();
                auto& gpu_cb = SubState(*cb_info.cb);
                auto submission_loc = submission.loc.Get();
                {
                    auto& cb_submission_gpuav = submit_info.gpuav.cb_infos[cb_submission_i++];
                    gpu_cb.OnCompletion(VkHandle(), submission.gpuav.queue, submit_info.seq, cb_submission_gpuav, cb_info,
                                        submission_loc);
                    if (barrier_wait_succeeded && !submit_info.syncval_data.empty()) {
                        if (const auto& syncval_data = submit_info.syncval_data[cb_info_i]) {
                            syncval::CollectData(gpu_cb, {&base, submit_info.seq}, *syncval_data);
                        }
                    }
                }

                for (vvl::CommandBuffer* secondary_cb : gpu_cb.base.linked_command_buffers) {
                    auto secondary_guard = secondary_cb->WriteLock();
                    auto& secondary_gpu_cb = SubState(*secondary_cb);
                    auto& cb_submission_gpuav = submit_info.gpuav.cb_infos[cb_submission_i++];
                    secondary_gpu_cb.OnCompletion(VkHandle(), submission.gpuav.queue, submit_info.seq, cb_submission_gpuav, cb_info,
                                                  submission_loc);
                }
            }

            if (submit_info.gpuav.queue.resources_manager) {
                vko::GpuResourcesManagerCache* cache = shared_resources_cache.TryGet<vko::GpuResourcesManagerCache>();
                cache->Return(submit_info.gpuav.queue.resources_manager);
            }
        }

        // The errors of the earlier batches are read now.
        // Erase what this queue held on to unless another queue still holds it
        {
            std::lock_guard<std::mutex> lock(gpuav_.held_shader_ids_mutex_);
            if (auto held = gpuav_.held_shader_ids_.find(this); held != gpuav_.held_shader_ids_.end()) {
                const std::vector<uint32_t> held_ids = std::move(held->second);
                gpuav_.held_shader_ids_.erase(held);
                for (const uint32_t unique_shader_id : held_ids) {
                    bool held_by_other_queue = false;
                    for (const auto& other : gpuav_.held_shader_ids_) {
                        held_by_other_queue |= vvl::Contains(other.second, unique_shader_id);
                    }
                    if (!held_by_other_queue) {
                        gpuav_.instrumented_shaders_map_.erase(unique_shader_id);
                    }
                }
            }
        }

        retiring_.clear();
    } else {
        // The app can already see this batch completed, but its command buffers are only processed with the last batch
        std::lock_guard<std::mutex> lock(gpuav_.held_shader_ids_mutex_);
        gpuav_.held_shader_ids_.try_emplace(this);
    }
}

ImageSubState::ImageSubState(vvl::Image& obj, DescriptorIdPool& id_pool)
    : vvl::ImageSubState(obj), id_tracker(std::in_place, id_pool) {}

void ImageSubState::Destroy() { id_tracker.reset(); }

void ImageSubState::NotifyInvalidate(const vvl::StateObject::NodeList& invalid_nodes, bool unlink) { id_tracker.reset(); }

ImageViewSubState::ImageViewSubState(vvl::ImageView& obj, DescriptorIdPool& id_pool)
    : vvl::ImageViewSubState(obj), id_tracker(std::in_place, id_pool) {}

void ImageViewSubState::Destroy() { id_tracker.reset(); }

void ImageViewSubState::NotifyInvalidate(const vvl::StateObject::NodeList& invalid_nodes, bool unlink) { id_tracker.reset(); }

BufferSubState::BufferSubState(vvl::Buffer& obj, DescriptorIdPool& id_pool)
    : vvl::BufferSubState(obj), id_tracker(std::in_place, id_pool) {}

void BufferSubState::Destroy() { id_tracker.reset(); }

void BufferSubState::NotifyInvalidate(const vvl::StateObject::NodeList& invalid_nodes, bool unlink) { id_tracker.reset(); }

BufferViewSubState::BufferViewSubState(vvl::BufferView& obj, DescriptorIdPool& id_pool)
    : vvl::BufferViewSubState(obj), id_tracker(std::in_place, id_pool) {}

void BufferViewSubState::Destroy() { id_tracker.reset(); }

void BufferViewSubState::NotifyInvalidate(const vvl::StateObject::NodeList& invalid_nodes, bool unlink) { id_tracker.reset(); }

SamplerSubState::SamplerSubState(vvl::Sampler& obj, DescriptorIdPool& id_pool)
    : vvl::SamplerSubState(obj), id_tracker(std::in_place, id_pool) {}

void SamplerSubState::Destroy() { id_tracker.reset(); }

void SamplerSubState::NotifyInvalidate(const vvl::StateObject::NodeList& invalid_nodes, bool unlink) { id_tracker.reset(); }

AccelerationStructureKHRSubState::AccelerationStructureKHRSubState(Validator& validator, vvl::AccelerationStructureKHR& obj,
                                                                   DescriptorIdPool& id_pool)
    : vvl::AccelerationStructureKHRSubState(obj), id_tracker(std::in_place, id_pool), validator(validator) {
    gpu_state = validator.gpu_resources_manager_.GetHostCoherentBufferRange(sizeof(uint32_t));
    gpu_state.Clear();

    last_build_cmd_ptr = validator.gpu_resources_manager_.GetHostCoherentBufferRange(sizeof(VkDeviceAddress));
    last_build_cmd_ptr.Clear();
}

AccelerationStructureKHRSubState::LockedBuildStateGpuBuffers AccelerationStructureKHRSubState::AllocateBuildStateGpuBuffer(
    const VkAccelerationStructureBuildGeometryInfoKHR& build_info,
    const VkAccelerationStructureBuildRangeInfoKHR* build_range_infos) {
    std::unique_lock<std::mutex> lock(build_state_gpu_mutex);

    if (!validator.gpuav_settings.ray_tracing_buffers_consistency ||
        build_info.mode != VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR) {
        return {std::move(lock), build_state_gpu_buffers};
    }

    const VkDeviceSize build_cmd_copy_size =
        2 * sizeof(uint32_t) + build_info.geometryCount * sizeof(shader::AccelerationStructureGeometryGPU);
    if (build_state_gpu_buffers.build_cmd_copy.size < build_cmd_copy_size) {
        retired_build_buffers.emplace_back(build_state_gpu_buffers.build_cmd_copy);
        build_state_gpu_buffers.build_cmd_copy = validator.gpu_resources_manager_.GetDeviceLocalBufferRange(build_cmd_copy_size);
    }

    if ((build_info.flags & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR)) {
        build_state_gpu_buffers.geometries_x_component_copies.resize(
            std::max(build_state_gpu_buffers.geometries_x_component_copies.size(), size_t(build_info.geometryCount)));
        build_state_gpu_buffers.index_buffer_copies.resize(
            std::max(build_state_gpu_buffers.index_buffer_copies.size(), size_t(build_info.geometryCount)));

        for (uint32_t geom_i = 0; geom_i < build_info.geometryCount; ++geom_i) {
            const VkAccelerationStructureGeometryKHR& geom = rt::GetGeometry(build_info, geom_i);

            {
                const VkDeviceSize geometry_x_component_copy_size = [&]() -> VkDeviceSize {
                    if (geom.geometryType == VK_GEOMETRY_TYPE_TRIANGLES_KHR &&
                        geom.geometry.triangles.vertexFormat == VK_FORMAT_R32G32B32_SFLOAT) {
                        return (geom.geometry.triangles.maxVertex + 1) * sizeof(float);
                    } else if (geom.geometryType == VK_GEOMETRY_TYPE_AABBS_KHR) {
                        return build_range_infos[geom_i].primitiveCount * sizeof(float);
                    }
                    return 0;
                }();

                vko::BufferRange& stored_geom_x_copy = build_state_gpu_buffers.geometries_x_component_copies[geom_i];
                if (stored_geom_x_copy.size < geometry_x_component_copy_size) {
                    retired_build_buffers.emplace_back(stored_geom_x_copy);
                    stored_geom_x_copy = validator.gpu_resources_manager_.GetDeviceLocalBufferRange(geometry_x_component_copy_size);
                }
            }

            {
                const VkDeviceSize index_buffer_copy_size = [&]() -> VkDeviceSize {
                    if (geom.geometryType == VK_GEOMETRY_TYPE_TRIANGLES_KHR) {
                        if (geom.geometry.triangles.indexType != VK_INDEX_TYPE_NONE_KHR) {
                            return VkDeviceSize(3) * build_range_infos[geom_i].primitiveCount *
                                   IndexTypeByteSize(geom.geometry.triangles.indexType);
                        }
                    }
                    return 0;
                }();

                vko::BufferRange& stored_index_buffer_copy = build_state_gpu_buffers.index_buffer_copies[geom_i];
                if (stored_index_buffer_copy.size < index_buffer_copy_size) {
                    retired_build_buffers.emplace_back(stored_index_buffer_copy);
                    stored_index_buffer_copy = validator.gpu_resources_manager_.GetDeviceLocalBufferRange(index_buffer_copy_size);
                }
            }
        }
    }

    return {std::move(lock), build_state_gpu_buffers};
}

void AccelerationStructureKHRSubState::Destroy() {
    id_tracker.reset();

    if (build_state_gpu_buffers.build_cmd_copy.Valid()) {
        validator.gpu_resources_manager_.ReturnDeviceLocalBufferRange(build_state_gpu_buffers.build_cmd_copy);
    }

    for (vko::BufferRange& br : build_state_gpu_buffers.geometries_x_component_copies) {
        if (br.Valid()) {
            validator.gpu_resources_manager_.ReturnDeviceLocalBufferRange(br);
        }
    }

    for (vko::BufferRange& br : build_state_gpu_buffers.index_buffer_copies) {
        if (br.Valid()) {
            validator.gpu_resources_manager_.ReturnDeviceLocalBufferRange(br);
        }
    }

    for (vko::BufferRange& br : retired_build_buffers) {
        if (br.Valid()) {
            validator.gpu_resources_manager_.ReturnDeviceLocalBufferRange(br);
        }
    }

    validator.gpu_resources_manager_.ReturnHostCoherentBufferRange(last_build_cmd_ptr);
    validator.gpu_resources_manager_.ReturnHostCoherentBufferRange(gpu_state);
}

void AccelerationStructureKHRSubState::NotifyInvalidate(const vvl::StateObject::NodeList& invalid_nodes, bool unlink) {
    id_tracker.reset();
}

TensorSubState::TensorSubState(vvl::Tensor& obj, DescriptorIdPool& id_pool)
    : vvl::TensorSubState(obj), id_tracker(std::in_place, id_pool) {}

void TensorSubState::Destroy() { id_tracker.reset(); }

void TensorSubState::NotifyInvalidate(const vvl::StateObject::NodeList& invalid_nodes, bool unlink) { id_tracker.reset(); }

TensorViewSubState::TensorViewSubState(vvl::TensorView& obj, DescriptorIdPool& id_pool)
    : vvl::TensorViewSubState(obj), id_tracker(std::in_place, id_pool) {}

void TensorViewSubState::Destroy() { id_tracker.reset(); }

void TensorViewSubState::NotifyInvalidate(const vvl::StateObject::NodeList& invalid_nodes, bool unlink) { id_tracker.reset(); }

ShaderObjectSubState::ShaderObjectSubState(Validator& gpuav, vvl::ShaderObject& obj)
    : vvl::ShaderObjectSubState(obj), gpuav_(gpuav) {}

PipelineSubState::PipelineSubState(Validator& gpuav, vvl::Pipeline& pipeline) : vvl::PipelineSubState(pipeline), gpuav_(gpuav) {}

VkPipelineLayout PipelineSubState::GetPipelineLayoutUnion(const Location& loc, vvl::DescriptorMode mode) const {
    std::unique_lock<std::mutex> recreated_layout_lock(mutex_);
    if (recreated_layout_ != VK_NULL_HANDLE) {
        return recreated_layout_;
    }

    const std::shared_ptr<const vvl::PipelineLayout> pipeline_layout_state = base.PipelineLayoutState();
    assert(pipeline_layout_state->set_layouts.list.size() <= gpuav_.instrumentation_desc_set_bind_index_);
    if (pipeline_layout_state->set_layouts.list.size() > gpuav_.instrumentation_desc_set_bind_index_) {
        gpuav_.InternalError(LogObjectList(base.VkHandle()), loc,
                             "Trying to recreate a pipeline layout with no room for the instrumentation descriptor set.");
        return VK_NULL_HANDLE;
    }

    std::vector<VkDescriptorSetLayout> set_layout_handles;
    set_layout_handles.reserve(gpuav_.instrumentation_desc_set_bind_index_ + 1);
    std::vector<size_t> recreated_desc_set_layouts_indices;

    for (size_t set_layout_i = 0; set_layout_i < pipeline_layout_state->set_layouts.list.size(); ++set_layout_i) {
        const auto& set_layout = pipeline_layout_state->set_layouts.list[set_layout_i];
        if (!set_layout) {
            set_layout_handles.emplace_back(VK_NULL_HANDLE);
        } else {
            VkDescriptorSetLayout recreated_desc_set_layout = VK_NULL_HANDLE;

            vku::safe_VkDescriptorSetLayoutCreateInfo dsl_ci = set_layout->GetCreateInfo();

            // Recreate immutable samplers, from the pipeline layout
            // (Maintenance 4 allows them to be destroyed at this point)
            if (pipeline_layout_state->has_immutable_samplers) {
                // Each descriptor set layout can specify an array of immutable samplers.
                // To tighten memory usage, all these arrays are stored in one recreated_immutable_samplers_ flat array.
                // sampler_sub_arrays_starts stores the start of each of those arrays.
                std::vector<size_t> sampler_sub_arrays_starts;

                for (uint32_t binding = 0; binding < dsl_ci.bindingCount; ++binding) {
                    if (set_layout->HasImmutableSamplersAtBinding(binding)) {
                        const auto& sampler_cis = set_layout->GetImmutableSamplerCreateInfos(binding);
                        sampler_sub_arrays_starts.emplace_back(recreated_immutable_samplers_.size());
                        for (uint32_t s_i = 0; s_i < dsl_ci.pBindings[binding].descriptorCount; ++s_i) {
                            VkSampler sampler = VK_NULL_HANDLE;
                            const VkResult result = DispatchCreateSampler(gpuav_.device, sampler_cis[s_i].ptr(), nullptr, &sampler);
                            (void)result;
                            if (result == VK_SUCCESS) {
                                recreated_immutable_samplers_.emplace_back(sampler);
                            }
                        }
                    }
                }

                uint32_t sampler_start_i = 0;
                for (uint32_t binding = 0; binding < dsl_ci.bindingCount; ++binding) {
                    if (set_layout->HasImmutableSamplersAtBinding(binding)) {
                        dsl_ci.pBindings[binding].pImmutableSamplers =
                            recreated_immutable_samplers_.data() + sampler_sub_arrays_starts[sampler_start_i];
                        ++sampler_start_i;
                    }
                }
            }

            const VkResult result =
                DispatchCreateDescriptorSetLayout(gpuav_.device, dsl_ci.ptr(), nullptr, &recreated_desc_set_layout);
            (void)result;
            assert(result == VK_SUCCESS);

            if (pipeline_layout_state->has_immutable_samplers) {
                for (uint32_t binding = 0; binding < dsl_ci.bindingCount; ++binding) {
                    dsl_ci.pBindings[binding].pImmutableSamplers = nullptr;
                }
            }

            set_layout_handles.emplace_back(recreated_desc_set_layout);
            recreated_desc_set_layouts_indices.emplace_back(set_layout_i);
        }
    }

    for (size_t i = set_layout_handles.size(); i < gpuav_.instrumentation_desc_set_bind_index_; ++i) {
        set_layout_handles.emplace_back(gpuav_.dummy_desc_layout_[mode]);
    }
    set_layout_handles.emplace_back(gpuav_.GetInstrumentationDescriptorSetLayout(mode));

    VkPipelineLayoutCreateInfo pipeline_layout_ci = vku::InitStructHelper();
    pipeline_layout_ci.flags = pipeline_layout_state->create_flags;
    pipeline_layout_ci.setLayoutCount = uint32_t(set_layout_handles.size());
    pipeline_layout_ci.pSetLayouts = set_layout_handles.data();
    if (pipeline_layout_state->push_constant_ranges_layout) {
        pipeline_layout_ci.pushConstantRangeCount = uint32_t(pipeline_layout_state->push_constant_ranges_layout->size());
        pipeline_layout_ci.pPushConstantRanges = pipeline_layout_state->push_constant_ranges_layout->data();
    }

    const VkResult result = DispatchCreatePipelineLayout(gpuav_.device, &pipeline_layout_ci, nullptr, &recreated_layout_);
    (void)result;
    assert(result == VK_SUCCESS);

    for (size_t i : recreated_desc_set_layouts_indices) {
        DispatchDestroyDescriptorSetLayout(gpuav_.device, set_layout_handles[i], nullptr);
    }

    return recreated_layout_;
}

void PipelineSubState::Destroy() {
    std::unique_lock<std::mutex> recreated_layout_lock(mutex_);
    if (recreated_layout_ != VK_NULL_HANDLE) {
        DispatchDestroyPipelineLayout(gpuav_.device, recreated_layout_, nullptr);
        recreated_layout_ = VK_NULL_HANDLE;
    }
    for (auto sampler : recreated_immutable_samplers_) {
        DispatchDestroySampler(gpuav_.device, sampler, nullptr);
    }
    recreated_immutable_samplers_.clear();
    if (uninstrumented_pipeline != VK_NULL_HANDLE) {
        // vkDestroyPipeline expects an unwrapped handle,
        // so cannot use DispatchDestroyPipeline as it will try to unwrap supplied pipeline handle
        auto layer_data = vvl::GetDispatchDevice(gpuav_.device);
        layer_data->device_dispatch_table.DestroyPipeline(gpuav_.device, uninstrumented_pipeline, nullptr);
    }
}

void PipelineSubState::AddHandleToDestroy(VkPipeline pipeline) {
    std::unique_lock<std::mutex> lock(mutex_);
    assert(uninstrumented_pipeline == VK_NULL_HANDLE);
    uninstrumented_pipeline = pipeline;
}

void ShaderObjectSubState::Destroy() {
    std::unique_lock<std::mutex> lock(mutex_);
    for (VkPipelineLayout& pipeline_layout : instrumentation_pipeline_layouts_) {
        if (pipeline_layout != VK_NULL_HANDLE) {
            DispatchDestroyPipelineLayout(gpuav_.device, pipeline_layout, nullptr);
            pipeline_layout = VK_NULL_HANDLE;
        }
    }
    if (stale_handle != VK_NULL_HANDLE) {
        // vkDestroyShaderEXT expects an unwrapped handle,
        // so cannot use DispatchDestroyPipeline as it will try to unwrap supplied pipeline handle
        auto layer_data = vvl::GetDispatchDevice(gpuav_.device);
        layer_data->device_dispatch_table.DestroyShaderEXT(gpuav_.device, stale_handle, nullptr);
    }
}

VkPipelineLayout ShaderObjectSubState::GetPipelineLayoutUnion(const LastBound& last_bound, const Location& loc,
                                                              vvl::DescriptorMode mode) const {
    std::unique_lock<std::mutex> lock(mutex_);
    VkPipelineLayout& pipe_layout = instrumentation_pipeline_layouts_[mode];
    if (pipe_layout != VK_NULL_HANDLE) {
        return pipe_layout;
    }

    // Vulkan states:
    // VUID-vkCmdDraw-None-08878
    // - All bound graphics shader objects must have been created with identical or identically defined push constant ranges
    // VUID-vkCmdDraw-None-08879
    // - All bound graphics shader objects must have been created with identical or identically defined arrays of descriptor set
    // layouts
    // => To create a VkPipelineLayout, only need to get compute or vertex/mesh shader and look at their bindings
    const vvl::DescriptorSetLayoutList& set_layouts = base.set_layouts;
    PushConstantRangesId push_constants_layouts = base.push_constant_ranges;

    VkPipelineLayoutCreateInfo pipe_layout_ci = vku::InitStructHelper();
    if (last_bound.desc_set_pipeline_layout) {
        pipe_layout_ci.flags = last_bound.desc_set_pipeline_layout->CreateFlags();
    }
    std::vector<VkDescriptorSetLayout> set_layout_handles;
    {
        set_layout_handles.reserve(gpuav_.instrumentation_desc_set_bind_index_ + 1);
        for (const auto& set_layout : set_layouts.list) {
            set_layout_handles.push_back(set_layout->VkHandle());
        }
        for (uint32_t set_i = static_cast<uint32_t>(set_layouts.list.size()); set_i < gpuav_.instrumentation_desc_set_bind_index_;
             ++set_i) {
            set_layout_handles.push_back(gpuav_.dummy_desc_layout_[mode]);
        }
        set_layout_handles.push_back(gpuav_.GetInstrumentationDescriptorSetLayout(mode));
        pipe_layout_ci.setLayoutCount = static_cast<uint32_t>(set_layout_handles.size());
        pipe_layout_ci.pSetLayouts = set_layout_handles.data();
    }

    if (push_constants_layouts) {
        pipe_layout_ci.pushConstantRangeCount = static_cast<uint32_t>(push_constants_layouts->size());
        pipe_layout_ci.pPushConstantRanges = push_constants_layouts->data();
    }
    VkResult result = DispatchCreatePipelineLayout(gpuav_.device, &pipe_layout_ci, VK_NULL_HANDLE, &pipe_layout);
    if (result != VK_SUCCESS) {
        pipe_layout = VK_NULL_HANDLE;
        gpuav_.InternalError(gpuav_.device, loc, "Failed to create instrumentation pipeline layout");
        return VK_NULL_HANDLE;
    }

    return pipe_layout;
}

void ShaderObjectSubState::AddHandleToDestroy(VkShaderEXT shader) {
    std::unique_lock<std::mutex> lock(mutex_);
    assert(stale_handle == VK_NULL_HANDLE);
    stale_handle = shader;
}

}  // namespace gpuav
