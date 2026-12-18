/* Copyright (c) 2015-2026 The Khronos Group Inc.
 * Copyright (c) 2015-2026 Valve Corporation
 * Copyright (c) 2015-2026 LunarG, Inc.
 * Copyright (C) 2015-2026 Google Inc.
 * Modifications Copyright (C) 2020-2022,2025-2026 Advanced Micro Devices, Inc. All rights reserved.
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

#include <assert.h>
#include <string>
#include <sstream>

#include <vulkan/vk_enum_string_helper.h>
#include <vulkan/utility/vk_format_utils.h>
#include "core_checks/cc_state_tracker.h"
#include "error_message/error_strings.h"
#include "state_tracker/image_state.h"
#include "state_tracker/buffer_state.h"
#include "state_tracker/render_pass_state.h"
#include "state_tracker/shader_module.h"
#include "state_tracker/cmd_buffer_state.h"
#include "state_tracker/pipeline_state.h"
#include "core_validation.h"
#include "cc_buffer_address.h"
#include "generated/command_validation.h"
#include "generated/enum_flag_bits.h"
#include "containers/container_utils.h"
#include "utils/image_layout_utils.h"
#include "utils/image_utils.h"
#include "utils/math_utils.h"
#include "utils/vk_api_utils.h"

// Ran on all vkCmd* commands
// Because it validate the implicit VUs that stateless can't, if this fails, it is likely
// the input is very bad and other checks will crash dereferencing null pointers
bool CoreChecks::ValidateCmd(const vvl::CommandBuffer& cb_state, const Location& loc) const {
    bool skip = false;

    const CommandValidationInfo& info = GetCommandValidationInfo(loc.function);

    // Validate the given command being added to the specified cmd buffer,
    // flagging errors if CB is not in the recording state or if there's an issue with the Cmd ordering
    switch (cb_state.state) {
        case CbState::Recording:
            skip |= ValidateCmdSubpassState(cb_state, loc, info.recording_vuid);
            break;

        case CbState::InvalidIncomplete:
            skip |= ReportInvalidCommandBuffer(cb_state, loc, info.recording_vuid);
            break;

        case CbState::New:
            skip |= LogError(info.recording_vuid, cb_state.Handle(), loc, "was called before vkBeginCommandBuffer().");
            break;

        case CbState::Recorded:
        case CbState::InvalidComplete:
            assert(loc.function != Func::Empty);
            skip |= LogError(info.recording_vuid, cb_state.Handle(), loc,
                             "was recorded, but vkBeginCommandBuffer() was not called prior to this command.");
            break;
    }

    // Validate the command pool from which the command buffer is from that the command is allowed for queue type
    if (!HasRequiredQueueFlags(cb_state, *physical_device_state, info.queue_flags)) {
        const LogObjectList objlist(cb_state.Handle(), cb_state.command_pool.Handle());
        skip |= LogError(info.queue_vuid, objlist, loc, "%s",
                         DescribeRequiredQueueFlag(cb_state, *physical_device_state, info.queue_flags).c_str());
    }

    // Validate if command has to be recorded in a primary command buffer
    if (info.buffer_level_vuid != nullptr) {
        skip |= ValidatePrimaryCommandBuffer(cb_state, loc, info.buffer_level_vuid);
    }

    // Validate if command is inside or outside a render pass if applicable
    if (info.render_pass_scope == CommandScope::Inside) {
        skip |= OutsideRenderPass(cb_state, loc, info.render_pass_vuid);
    } else if (info.render_pass_scope == CommandScope::Outside) {
        skip |= InsideRenderPass(cb_state, loc, info.render_pass_vuid);
    }

    // Check for allowed commands when render pass instance is suspended.
    const bool is_command_between_suspend_and_resume = cb_state.last_suspend_state == vvl::CommandBuffer::SuspendState::Suspended &&
                                                       !cb_state.active_render_pass &&
                                                       HasActionOrSyncCommandBeforeBeginRendering(loc.function);
    if (is_command_between_suspend_and_resume && (info.action || info.synchronization)) {
        skip |=
            LogError(info.suspended_vuid, cb_state.Handle(), loc, "was recorded, but there is a suspended render pass instance.");
    }

    // Validate if command is inside or outside a video coding scope if applicable
    if (info.video_coding_scope == CommandScope::Inside) {
        skip |= OutsideVideoCodingScope(cb_state, loc, info.video_coding_vuid);
    } else if (info.video_coding_scope == CommandScope::Outside) {
        skip |= InsideVideoCodingScope(cb_state, loc, info.video_coding_vuid);
    }

    return skip;
}

// This is a single location to report when a command buffer is invalid (which means it is not in a "recording state")
bool CoreChecks::ReportInvalidCommandBuffer(const vvl::CommandBuffer& cb_state, const Location& loc, const char* vuid) const {
    std::ostringstream ss;
    ss << "was called in " << FormatHandle(cb_state) << " which ";

    assert(cb_state.state == CbState::InvalidIncomplete || cb_state.state == CbState::InvalidComplete);
    if (cb_state.state == CbState::InvalidIncomplete) {
        ss << "is now in an invalid state (instead of recording state) ";
    } else {
        ss << "was recorded but now has become invalid to use ";
    }

    ss << "because the following objects bound to the command buffer were invalidated:\n";
    LogObjectList objlist(cb_state.Handle());
    bool print_internal_device_range = false;
    for (const auto& entry : cb_state.broken_bindings) {
        if (entry.first.type == kVulkanObjectTypeInternalDeviceRange) {
            print_internal_device_range = true;
            continue;
        }
        ss << "- " << FormatHandle(entry.first) << " was ";
        if (entry.first.type == kVulkanObjectTypeDescriptorSet) {
            ss << "destroyed or updated without UPDATE_AFTER_BIND\n";
        } else if (entry.first.type == kVulkanObjectTypeCommandBuffer) {
            ss << "destroyed or rerecorded\n";
        } else {
            ss << "destroyed\n";
        }

        for (const auto& obj : entry.second.object_list) {
            objlist.add(obj);
            if (obj == entry.first || obj.type == kVulkanObjectTypeInternalDeviceRange || obj.handle == 0) {
                continue;
            }
            ss << "   which was used by " << FormatHandle(obj) << "\n";
        }
    }

    // Current way around the fact we only save one possible broken internal device range
    if (print_internal_device_range) {
        // use cb_state.broken_internal_device_range as the casted pointer will be garbage
        ss << " All possible VkBuffer from which " << string_range_hex(cb_state.broken_internal_device_range->range) << " (with "
           << string_VkBufferUsageFlags2(cb_state.broken_internal_device_range->usage) << ") "
           << "was retrieved were destroyed\n";
        for (VkBuffer buffer : cb_state.broken_internal_device_range->invalidated_handles) {
            ss << "  - " << FormatHandle(buffer) << "\n";
        }
    }

    return LogError(vuid, objlist, loc, "%s", ss.str().c_str());
}

bool CoreChecks::PreCallValidateFreeCommandBuffers(VkDevice device, VkCommandPool commandPool, uint32_t commandBufferCount,
                                                   const VkCommandBuffer* pCommandBuffers, const ErrorObject& error_obj) const {
    bool skip = false;
    if (device_state->dispatch_device_->is_device_lost) {
        return skip;  // In case of DEVICE_LOST, all execution is considered over
    }

    for (uint32_t i = 0; i < commandBufferCount; i++) {
        auto cb_state = GetRead<vvl::CommandBuffer>(pCommandBuffers[i]);
        // Delete CB information structure, and remove from commandBufferMap
        if (cb_state && cb_state->InUse()) {
            const LogObjectList objlist(pCommandBuffers[i], commandPool);
            skip |= LogError("VUID-vkFreeCommandBuffers-pCommandBuffers-00047", objlist,
                             error_obj.location.dot(Field::pCommandBuffers, i), "(%s) is in use.",
                             FormatHandle(pCommandBuffers[i]).c_str());
        }
    }
    return skip;
}

bool CoreChecks::PreCallValidateBeginCommandBuffer(VkCommandBuffer commandBuffer, const VkCommandBufferBeginInfo* pBeginInfo,
                                                   const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);

    if (cb_state->InUse()) {
        skip |=
            LogError("VUID-vkBeginCommandBuffer-commandBuffer-00049", commandBuffer, error_obj.location,
                     "%s is still in use (pending state) and you may not begin again before it has completed. You must check the "
                     "command buffer fence before this call.%s",
                     FormatHandle(commandBuffer).c_str(),
                     device_state->dispatch_device_->is_device_lost
                         ? "\n(a VK_ERROR_DEVICE_LOST has occurred, the command buffer must be freed)"
                         : "");
    }
    const Location begin_info_loc = error_obj.location.dot(Field::pBeginInfo);
    if (cb_state->IsPrimary()) {
        const VkCommandBufferUsageFlags invalid_usage =
            (VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT | VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT);
        if ((pBeginInfo->flags & invalid_usage) == invalid_usage) {
            skip |= LogError("VUID-vkBeginCommandBuffer-commandBuffer-02840", commandBuffer, begin_info_loc.dot(Field::flags),
                             "is %s for Primary %s (can't have both ONE_TIME_SUBMIT and SIMULTANEOUS_USE).",
                             string_VkCommandBufferUsageFlags(pBeginInfo->flags).c_str(), FormatHandle(commandBuffer).c_str());
        }
    } else if (!pBeginInfo->pInheritanceInfo) {
        skip |=
            LogError("VUID-vkBeginCommandBuffer-commandBuffer-00051", commandBuffer, begin_info_loc.dot(Field::pInheritanceInfo),
                     "is null for Secondary %s.", FormatHandle(commandBuffer).c_str());
    } else {
        const VkCommandBufferInheritanceInfo& info = *pBeginInfo->pInheritanceInfo;
        const Location inheritance_loc = begin_info_loc.dot(Field::pInheritanceInfo);
        skip |= ValidateBeginCommandBufferInheritanceInfo(*cb_state, info, pBeginInfo->flags, inheritance_loc);
    }

    if (!(VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT & cb_state->command_pool.createFlags)) {
        if (IsRecording(cb_state->state)) {
            const LogObjectList objlist(commandBuffer, cb_state->allocate_info.commandPool);
            skip |= LogError("VUID-vkBeginCommandBuffer-commandBuffer-00050", objlist, error_obj.location,
                             "Cannot be called for %s while it is still in the recording state. You must first call "
                             "vkEndCommandBuffer() before begining again.\nThis is only valid if "
                             "VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT is used, which %s was not created with.",
                             FormatHandle(commandBuffer).c_str(), FormatHandle(cb_state->allocate_info.commandPool).c_str());
        } else if (IsRecorded(cb_state->state)) {
            const LogObjectList objlist(commandBuffer, cb_state->allocate_info.commandPool);
            skip |= LogError("VUID-vkBeginCommandBuffer-commandBuffer-00050", objlist, error_obj.location,
                             "%s was recorded and now in the executable state. You must call vkResetCommandBuffer() before calling "
                             "vkBeginCommandBuffer() again.\nTo implicitly reset the command buffer, "
                             "%s must have the VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT set.",
                             FormatHandle(commandBuffer).c_str(), FormatHandle(cb_state->allocate_info.commandPool).c_str());
        }
    }

    if (auto chained_device_group_struct = vku::FindStructInPNextChain<VkDeviceGroupCommandBufferBeginInfo>(pBeginInfo->pNext)) {
        const LogObjectList objlist(commandBuffer);
        skip |= ValidateDeviceMaskToPhysicalDeviceCount(
            chained_device_group_struct->deviceMask, objlist,
            begin_info_loc.pNext(Struct::VkDeviceGroupCommandBufferBeginInfo, Field::deviceMask),
            "VUID-VkDeviceGroupCommandBufferBeginInfo-deviceMask-00106");
        skip |= ValidateDeviceMaskToZero(chained_device_group_struct->deviceMask, objlist,
                                         begin_info_loc.pNext(Struct::VkDeviceGroupCommandBufferBeginInfo, Field::deviceMask),
                                         "VUID-VkDeviceGroupCommandBufferBeginInfo-deviceMask-00107");
    }
    if ((pBeginInfo->flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT) != 0) {
        if ((cb_state->command_pool.queue_flags & VK_QUEUE_GRAPHICS_BIT) == 0) {
            const LogObjectList objlist(commandBuffer, cb_state->command_pool.Handle());
            skip |= LogError("VUID-VkCommandBufferBeginInfo-flags-09123", objlist, begin_info_loc.dot(Field::flags),
                             "contain VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT, but the command pool (created with "
                             "queueFamilyIndex %" PRIu32 ") the command buffer %s was allocated from only supports %s.",
                             cb_state->command_pool.queueFamilyIndex, FormatHandle(commandBuffer).c_str(),
                             string_VkQueueFlags(cb_state->command_pool.queue_flags).c_str());
        }
    }
    return skip;
}

bool CoreChecks::ValidateBeginCommandBufferInheritanceInfo(const vvl::CommandBuffer& cb_state,
                                                           const VkCommandBufferInheritanceInfo& info,
                                                           const VkCommandBufferUsageFlags begin_flags,
                                                           const Location& inheritance_loc) const {
    bool skip = false;

    auto inherited_rendering_info = vku::FindStructInPNextChain<VkCommandBufferInheritanceRenderingInfo>(info.pNext);
    if (inherited_rendering_info) {
        skip |= ValidateBeginCommandBufferRenderingInheritanceInfo(cb_state, info, *inherited_rendering_info, inheritance_loc);
    }

    if (begin_flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT) {
        if (info.renderPass != VK_NULL_HANDLE) {
            auto render_pass = Get<vvl::RenderPass>(info.renderPass);
            if (!render_pass) {
                skip |= LogError("VUID-VkCommandBufferBeginInfo-flags-06000", cb_state.Handle(),
                                 inheritance_loc.dot(Field::renderPass), "is not a valid VkRenderPass.");
            } else {
                if (info.subpass >= render_pass->create_info.subpassCount) {
                    skip |= LogError("VUID-VkCommandBufferBeginInfo-flags-06001", cb_state.Handle(),
                                     inheritance_loc.dot(Field::subpass),
                                     "(%" PRIu32 ") is not valid, renderPass was created with subpassCount %" PRIu32 ".",
                                     info.subpass, render_pass->create_info.subpassCount);
                }

                if (auto framebuffer = Get<vvl::Framebuffer>(info.framebuffer)) {
                    if (framebuffer->create_info.renderPass != info.renderPass) {
                        // renderPass that framebuffer was created with must be compatible with local renderPass
                        skip |= ValidateRenderPassCompatibility(framebuffer->Handle(), *framebuffer->rp_state.get(),
                                                                cb_state.Handle(), *render_pass.get(), inheritance_loc);
                    }
                }
            }
        } else {
            if (!inherited_rendering_info) {
                skip |= LogError("VUID-VkCommandBufferBeginInfo-flags-06002", cb_state.Handle(), inheritance_loc.dot(Field::pNext),
                                 "chain must include a VkCommandBufferInheritanceRenderingInfo structure.\n%s",
                                 PrintPNextChain(Struct::VkCommandBufferInheritanceInfo, info.pNext).c_str());
            }

            if ((api_version < VK_API_VERSION_1_3) && (!enabled_features.dynamicRendering)) {
                skip |=
                    LogError("VUID-VkCommandBufferBeginInfo-flags-09240", cb_state.Handle(), inheritance_loc.dot(Field::renderPass),
                             "is VK_NULL_HANDLE and VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT is set, but the "
                             "dynamicRendering feature was not enabled.");
            }
        }
    }

    if ((!info.occlusionQueryEnable || !enabled_features.occlusionQueryPrecise) &&
        (info.queryFlags & VK_QUERY_CONTROL_PRECISE_BIT)) {
        skip |= LogError(
            "VUID-vkBeginCommandBuffer-commandBuffer-00052", cb_state.Handle(), inheritance_loc.dot(Field::queryFlags),
            "includes VK_QUERY_CONTROL_PRECISE_BIT, but %s.",
            !info.occlusionQueryEnable ? "occlusionQueryEnable is VK_FALSE" : "the occlusionQueryPrecise feature was not enabled");
    }
    auto p_inherited_viewport_scissor_info =
        vku::FindStructInPNextChain<VkCommandBufferInheritanceViewportScissorInfoNV>(info.pNext);
    if (p_inherited_viewport_scissor_info != nullptr && p_inherited_viewport_scissor_info->viewportScissor2D) {
        if (!enabled_features.inheritedViewportScissor2D) {
            skip |=
                LogError("VUID-VkCommandBufferInheritanceViewportScissorInfoNV-viewportScissor2D-04782", cb_state.Handle(),
                         inheritance_loc.pNext(Struct::VkCommandBufferInheritanceViewportScissorInfoNV, Field::viewportScissor2D),
                         "is VK_TRUE, but the inheritedViewportScissor2D feature was not enabled.");
        }
        if (!(begin_flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT)) {
            skip |=
                LogError("VUID-VkCommandBufferInheritanceViewportScissorInfoNV-viewportScissor2D-04786", cb_state.Handle(),
                         inheritance_loc.pNext(Struct::VkCommandBufferInheritanceViewportScissorInfoNV, Field::viewportScissor2D),
                         "is VK_TRUE, but VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT was missing(%s).",
                         string_VkCommandBufferUsageFlags(begin_flags).c_str());
        }
        if (p_inherited_viewport_scissor_info->viewportDepthCount == 0) {
            skip |=
                LogError("VUID-VkCommandBufferInheritanceViewportScissorInfoNV-viewportScissor2D-04784", cb_state.Handle(),
                         inheritance_loc.pNext(Struct::VkCommandBufferInheritanceViewportScissorInfoNV, Field::viewportDepthCount),
                         "is zero, but viewportScissor2D is VK_TRUE.");
        }
    }

    if (const auto custom_resolve = vku::FindStructInPNextChain<VkCustomResolveCreateInfoEXT>(info.pNext)) {
        skip |= ValidateCustomResolveCreateInfoEXT(*custom_resolve, inheritance_loc);
    }

    if (const auto tile_memory_bind = vku::FindStructInPNextChain<VkTileMemoryBindInfoQCOM>(info.pNext)) {
        skip |= ValidateTileMemoryBindInfo(*tile_memory_bind, inheritance_loc);
    }

    if (auto descriptor_heap_info = vku::FindStructInPNextChain<VkCommandBufferInheritanceDescriptorHeapInfoEXT>(info.pNext)) {
        if (descriptor_heap_info->pSamplerHeapBindInfo) {
            const Location sampler_heap_loc =
                inheritance_loc.pNext(Struct::VkCommandBufferInheritanceDescriptorHeapInfoEXT, Field::pSamplerHeapBindInfo);
            if (!enabled_features.descriptorHeap) {
                skip |= LogError("VUID-VkCommandBufferInheritanceDescriptorHeapInfoEXT-descriptorHeap-11200", cb_state.Handle(),
                                 sampler_heap_loc, "(%p) is not null, but the descriptorHeap feature was not enabled.",
                                 descriptor_heap_info->pSamplerHeapBindInfo);
            }

            const auto& heap_range = descriptor_heap_info->pSamplerHeapBindInfo->heapRange;
            if (heap_range.address == 0) {
                skip |= LogError("VUID-VkCommandBufferInheritanceDescriptorHeapInfoEXT-pSamplerHeapBindInfo-11470",
                                 cb_state.Handle(), sampler_heap_loc.dot(Field::heapRange).dot(Field::address),
                                 "is zero, but it must be a device address range allocated from a buffer created with "
                                 "VK_BUFFER_USAGE_DESCRIPTOR_HEAP_BIT_EXT.");
            }
            skip |= ValidateDeviceAddressRange(heap_range.address, heap_range.size, false, sampler_heap_loc.dot(Field::heapRange),
                                               LogObjectList(cb_state.Handle()), VK_BUFFER_USAGE_2_DESCRIPTOR_HEAP_BIT_EXT,
                                               "VUID-VkCommandBufferInheritanceDescriptorHeapInfoEXT-pSamplerHeapBindInfo-11470");
        }
        if (descriptor_heap_info->pResourceHeapBindInfo) {
            const Location resource_heap_loc =
                inheritance_loc.pNext(Struct::VkCommandBufferInheritanceDescriptorHeapInfoEXT, Field::pResourceHeapBindInfo);
            if (!enabled_features.descriptorHeap) {
                skip |= LogError("VUID-VkCommandBufferInheritanceDescriptorHeapInfoEXT-descriptorHeap-11201", cb_state.Handle(),
                                 resource_heap_loc, "(%p) is not null, but the descriptorHeap feature was not enabled.",
                                 descriptor_heap_info->pResourceHeapBindInfo);
            }

            const auto& heap_range = descriptor_heap_info->pResourceHeapBindInfo->heapRange;
            if (heap_range.address == 0) {
                skip |= LogError("VUID-VkCommandBufferInheritanceDescriptorHeapInfoEXT-pResourceHeapBindInfo-11471",
                                 cb_state.Handle(), resource_heap_loc.dot(Field::heapRange).dot(Field::address),
                                 "is zero, but it must be a device address range allocated from a buffer created with "
                                 "VK_BUFFER_USAGE_DESCRIPTOR_HEAP_BIT_EXT.");
            }
            skip |= ValidateDeviceAddressRange(heap_range.address, heap_range.size, false, resource_heap_loc.dot(Field::heapRange),
                                               LogObjectList(cb_state.Handle()), VK_BUFFER_USAGE_2_DESCRIPTOR_HEAP_BIT_EXT,
                                               "VUID-VkCommandBufferInheritanceDescriptorHeapInfoEXT-pResourceHeapBindInfo-11471");
        }
    }

    if (enabled_features.tileShading) {
        skip |= ValidateBeginCommandBufferRenderPassTileShadingCreateInfo(cb_state, info, begin_flags, inheritance_loc);
    }

    return skip;
}

bool CoreChecks::ValidateBeginCommandBufferRenderingInheritanceInfo(const vvl::CommandBuffer& cb_state,
                                                                    const VkCommandBufferInheritanceInfo& info,
                                                                    const VkCommandBufferInheritanceRenderingInfo& rendering_info,
                                                                    const Location& inheritance_loc) const {
    bool skip = false;

    auto p_attachment_sample_count_info_amd = vku::FindStructInPNextChain<VkAttachmentSampleCountInfoAMD>(info.pNext);
    if (p_attachment_sample_count_info_amd &&
        p_attachment_sample_count_info_amd->colorAttachmentCount != rendering_info.colorAttachmentCount) {
        skip |= LogError("VUID-VkCommandBufferBeginInfo-flags-06003", cb_state.Handle(),
                         inheritance_loc.pNext(Struct::VkAttachmentSampleCountInfoAMD, Field::colorAttachmentCount),
                         "(%" PRIu32 ") must equal VkCommandBufferInheritanceRenderingInfo::colorAttachmentCount (%" PRIu32 ").",
                         p_attachment_sample_count_info_amd->colorAttachmentCount, rendering_info.colorAttachmentCount);
    }

    if ((rendering_info.colorAttachmentCount != 0) && (rendering_info.rasterizationSamples & AllVkSampleCountFlagBits) == 0) {
        skip |=
            LogError("VUID-VkCommandBufferInheritanceRenderingInfo-colorAttachmentCount-06004", cb_state.Handle(),
                     inheritance_loc.pNext(Struct::VkCommandBufferInheritanceRenderingInfo, Field::colorAttachmentCount),
                     "(%" PRIu32 ") is not 0, so rasterizationSamples (0x%" PRIx32 ") must be a valid VkSampleCountFlagBits value.",
                     rendering_info.colorAttachmentCount, rendering_info.rasterizationSamples);
    }

    if ((!enabled_features.variableMultisampleRate) && (rendering_info.rasterizationSamples & AllVkSampleCountFlagBits) == 0) {
        skip |= LogError("VUID-VkCommandBufferInheritanceRenderingInfo-variableMultisampleRate-06005", cb_state.Handle(),
                         inheritance_loc.pNext(Struct::VkCommandBufferInheritanceRenderingInfo, Field::rasterizationSamples),
                         "is not valid (0x%" PRIx32 ") and the variableMultisampleRate feature was not enabled.",
                         rendering_info.rasterizationSamples);
    }

    for (uint32_t i = 0; i < rendering_info.colorAttachmentCount; ++i) {
        if (rendering_info.pColorAttachmentFormats != nullptr) {
            const VkFormat attachment_format = rendering_info.pColorAttachmentFormats[i];
            if (attachment_format != VK_FORMAT_UNDEFINED) {
                const VkFormatFeatureFlags2 potential_format_features = GetPotentialFormatFeatures(attachment_format);
                if ((potential_format_features &
                     (VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_2_LINEAR_COLOR_ATTACHMENT_BIT_NV)) == 0) {
                    skip |= LogError(
                        "VUID-VkCommandBufferInheritanceRenderingInfo-pColorAttachmentFormats-06492", cb_state.Handle(),
                        inheritance_loc.pNext(Struct::VkCommandBufferInheritanceRenderingInfo, Field::pColorAttachmentFormats, i),
                        "(%s) doesn't support VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BIT\n(supported features: %s)",
                        string_VkFormat(attachment_format), string_VkFormatFeatureFlags2(potential_format_features).c_str());
                }
            }
        }
    }

    const VkFormat depth_format = rendering_info.depthAttachmentFormat;
    if (depth_format != VK_FORMAT_UNDEFINED) {
        const VkFormatFeatureFlags2 potential_format_features = GetPotentialFormatFeatures(depth_format);
        if ((potential_format_features & VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
            skip |= LogError("VUID-VkCommandBufferInheritanceRenderingInfo-depthAttachmentFormat-06007", cb_state.Handle(),
                             inheritance_loc.pNext(Struct::VkCommandBufferInheritanceRenderingInfo, Field::depthAttachmentFormat),
                             "(%s) doesn't support VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT\n(supported features: %s)",
                             string_VkFormat(depth_format), string_VkFormatFeatureFlags2(potential_format_features).c_str());
        }
        if (!vkuFormatHasDepth(depth_format)) {
            skip |= LogError("VUID-VkCommandBufferInheritanceRenderingInfo-depthAttachmentFormat-06540", cb_state.Handle(),
                             inheritance_loc.pNext(Struct::VkCommandBufferInheritanceRenderingInfo, Field::depthAttachmentFormat),
                             "%s is not a depth format.", string_VkFormat(depth_format));
        }
    }

    const VkFormat stencil_format = rendering_info.stencilAttachmentFormat;
    if (stencil_format != VK_FORMAT_UNDEFINED) {
        const VkFormatFeatureFlags2 potential_format_features = GetPotentialFormatFeatures(stencil_format);
        if ((potential_format_features & VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
            skip |= LogError("VUID-VkCommandBufferInheritanceRenderingInfo-stencilAttachmentFormat-06199", cb_state.Handle(),
                             inheritance_loc.pNext(Struct::VkCommandBufferInheritanceRenderingInfo, Field::stencilAttachmentFormat),
                             "(%s) doesn't support VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT\n(supported features: %s)",
                             string_VkFormat(stencil_format), string_VkFormatFeatureFlags2(potential_format_features).c_str());
        }
        if (!vkuFormatHasStencil(stencil_format)) {
            skip |= LogError("VUID-VkCommandBufferInheritanceRenderingInfo-stencilAttachmentFormat-06541", cb_state.Handle(),
                             inheritance_loc.pNext(Struct::VkCommandBufferInheritanceRenderingInfo, Field::stencilAttachmentFormat),
                             "%s is not a stencil format.", string_VkFormat(stencil_format));
        }
    }

    if ((depth_format != VK_FORMAT_UNDEFINED && stencil_format != VK_FORMAT_UNDEFINED) && (depth_format != stencil_format)) {
        skip |= LogError("VUID-VkCommandBufferInheritanceRenderingInfo-depthAttachmentFormat-06200", cb_state.Handle(),
                         inheritance_loc.pNext(Struct::VkCommandBufferInheritanceRenderingInfo, Field::depthAttachmentFormat),
                         "(%s) is not the same as stencilAttachmentFormat (%s).", string_VkFormat(depth_format),
                         string_VkFormat(stencil_format));
    }

    if ((!enabled_features.multiview) && (rendering_info.viewMask != 0)) {
        skip |= LogError("VUID-VkCommandBufferInheritanceRenderingInfo-multiview-06008", cb_state.Handle(),
                         inheritance_loc.pNext(Struct::VkCommandBufferInheritanceRenderingInfo, Field::viewMask),
                         "is 0x%" PRIx32 ", but the multiview feature was not enabled.", rendering_info.viewMask);
    }

    if (MostSignificantBit(rendering_info.viewMask) >= static_cast<int32_t>(phys_dev_props_core11.maxMultiviewViewCount)) {
        skip |= LogError("VUID-VkCommandBufferInheritanceRenderingInfo-viewMask-06009", cb_state.Handle(),
                         inheritance_loc.pNext(Struct::VkCommandBufferInheritanceRenderingInfo, Field::viewMask),
                         "(0x%" PRIx32 ") most significant bit is greater than or equal to maxMultiviewViewCount (%" PRIu32 ").",
                         rendering_info.viewMask, phys_dev_props_core11.maxMultiviewViewCount);
    }
    return skip;
}

bool CoreChecks::ValidateBeginCommandBufferRenderPassTileShadingCreateInfo(const vvl::CommandBuffer& cb_state,
                                                                           const VkCommandBufferInheritanceInfo& info,
                                                                           const VkCommandBufferUsageFlags begin_flags,
                                                                           const Location& inheritance_loc) const {
    bool skip = false;
    const bool has_rp_continue_bit = (begin_flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT) != 0;
    const auto* rp_tile_shading_ci = vku::FindStructInPNextChain<VkRenderPassTileShadingCreateInfoQCOM>(info.pNext);
    const bool has_rp_enable_bit = rp_tile_shading_ci ?
                                   (rp_tile_shading_ci->flags & VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM) != 0 : false;
    const auto rp_state = Get<vvl::RenderPass>(info.renderPass);
    const bool rp_enabled_tile_shading = rp_state ? rp_state->has_tile_shading_enabled : false;

    if (has_rp_continue_bit && rp_enabled_tile_shading && !has_rp_enable_bit) {
        std::stringstream conditional_ss{};
        if (rp_tile_shading_ci) {
            conditional_ss << "(" << string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci->flags)
                           << ")" << " doesn't contain VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM bit, ";
        }
        else {
            conditional_ss << "doesn't include VkRenderPassTileShadingCreateInfoQCOM instance, ";
        }
        conditional_ss << "but VkCommandBufferBeginInfo::flags (" << string_VkCommandBufferUsageFlags(begin_flags)
                       << ") contains VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT bit and "
                       << "VkCommandBufferInheritanceInfo::renderPass has been created with tile shading enabled.";

        const LogObjectList objlist(cb_state.Handle(), rp_state->Handle());
        const Location error_loc = rp_tile_shading_ci ?
                inheritance_loc.pNext(Struct::VkRenderPassTileShadingCreateInfoQCOM, Field::flags) : inheritance_loc.dot(Field::pNext);
        skip |= LogError("VUID-VkCommandBufferBeginInfo-flags-10617", objlist, error_loc,
                         "%s", conditional_ss.str().c_str());
    }

    if (!has_rp_continue_bit && !rp_enabled_tile_shading && has_rp_enable_bit) {
        std::stringstream conditional_ss{};
        conditional_ss << "but VkCommandBufferBeginInfo::flags is ( " << string_VkCommandBufferUsageFlags(begin_flags) << ")";
        if (!info.renderPass) {
            conditional_ss << " and VkCommandBufferInheritanceInfo::renderPass is VK_NULL_HANDLE.";
        }
        else {
            conditional_ss << " and VkCommandBufferInheritanceInfo::renderPass hasn't been created with tile shading enabled. "
                              "(Can be enabled by using VkRenderPassTileShadingCreateInfoQCOM)";
        }

        skip |= LogError("VUID-VkCommandBufferBeginInfo-flags-10618", cb_state.Handle(),
                         inheritance_loc.pNext(Struct::VkRenderPassTileShadingCreateInfoQCOM, Field::flags),
                         "(%s) contains VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM bit, %s",
                         string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci->flags).c_str(),
                         conditional_ss.str().c_str());
    }

    if (has_rp_enable_bit && rp_enabled_tile_shading) {
        const auto* rp_tile_shading_ci_of_rp =
                vku::FindStructInPNextChain<VkRenderPassTileShadingCreateInfoQCOM>(rp_state->create_info.pNext);
        if (rp_tile_shading_ci->tileApronSize.width != rp_tile_shading_ci_of_rp->tileApronSize.width ||
            rp_tile_shading_ci->tileApronSize.height != rp_tile_shading_ci_of_rp->tileApronSize.height) {
        const LogObjectList objlist(cb_state.Handle(), rp_state->Handle());
        skip |= LogError("VUID-VkCommandBufferBeginInfo-flags-10619", objlist,
                         inheritance_loc.pNext(Struct::VkRenderPassTileShadingCreateInfoQCOM, Field::flags),
                         "(%s) contains VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM bit, but "
                         "tileApronSize (%s) is not equal to the "
                         "tileApronSize (%s) used to create VkCommandBufferInheritanceInfo::renderPass.",
                         string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci->flags).c_str(),
                         string_VkExtent2D(rp_tile_shading_ci->tileApronSize).c_str(),
                         string_VkExtent2D(rp_tile_shading_ci_of_rp->tileApronSize).c_str());
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateEndCommandBuffer(VkCommandBuffer commandBuffer, const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state_ptr = GetRead<vvl::CommandBuffer>(commandBuffer);

    const vvl::CommandBuffer& cb_state = *cb_state_ptr;
    if (cb_state.IsPrimary() || !(cb_state.begin_info_flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT)) {
        skip |= InsideRenderPass(cb_state, error_obj.location);
    }

    if (cb_state.state == CbState::InvalidIncomplete) {
        skip |= ReportInvalidCommandBuffer(cb_state, error_obj.location, "VUID-vkEndCommandBuffer-commandBuffer-00059");
    } else if (!IsRecording(cb_state.state)) {
        skip |=
            LogError("VUID-vkEndCommandBuffer-commandBuffer-00059", commandBuffer, error_obj.location,
                     "Cannot be called for %s when it is not in a recording state, vkBeginCommandBuffer() must first be called.",
                     FormatHandle(commandBuffer).c_str());
    }

    for (const auto& query_obj : cb_state.active_queries) {
        skip |= LogError("VUID-vkEndCommandBuffer-commandBuffer-00061", commandBuffer, error_obj.location,
                         "Ending command buffer with a query in progress: query %" PRIu32 " in %s.", query_obj.slot,
                         FormatHandle(query_obj.pool).c_str());
    }
    if (cb_state.conditional_rendering_active) {
        skip |= LogError("VUID-vkEndCommandBuffer-None-01978", commandBuffer, error_obj.location,
                         "Ending command buffer with active conditional rendering.");
    }

    skip |= InsideVideoCodingScope(cb_state, error_obj.location, "VUID-vkEndCommandBuffer-None-06991");

    return skip;
}

bool CoreChecks::PreCallValidateResetCommandBuffer(VkCommandBuffer commandBuffer, VkCommandBufferResetFlags flags,
                                                   const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);

    VkCommandPool cmd_pool = cb_state->allocate_info.commandPool;

    if (!(VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT & cb_state->command_pool.createFlags)) {
        const LogObjectList objlist(commandBuffer, cmd_pool);
        skip |=
            LogError("VUID-vkResetCommandBuffer-commandBuffer-00046", objlist, error_obj.location,
                     "%s was created from %s which was created with %s (missing VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT).",
                     FormatHandle(commandBuffer).c_str(), FormatHandle(cmd_pool).c_str(),
                     string_VkCommandPoolCreateFlags(cb_state->command_pool.createFlags).c_str());
    }

    if (cb_state->InUse()) {
        const LogObjectList objlist(commandBuffer, cmd_pool);
        skip |= LogError("VUID-vkResetCommandBuffer-commandBuffer-00045", objlist, error_obj.location,
                         "(%s) is in use (pending state).%s", FormatHandle(commandBuffer).c_str(),
                         device_state->dispatch_device_->is_device_lost
                             ? "\n(a VK_ERROR_DEVICE_LOST has occurred, the command buffers must be freed)"
                             : "");
    }

    return skip;
}

bool CoreChecks::ValidateCmdBindIndexBuffer(const vvl::CommandBuffer& cb_state, VkBuffer buffer, VkDeviceSize offset,
                                            VkIndexType indexType, const Location& loc) const {
    bool skip = false;
    const bool is_2 = loc.function == Func::vkCmdBindIndexBuffer2KHR || loc.function == Func::vkCmdBindIndexBuffer2;
    const char* vuid;

    auto buffer_state = Get<vvl::Buffer>(buffer);
    if (!buffer_state) return skip;  // if using nullDescriptors
    const LogObjectList objlist(cb_state.Handle(), buffer);

    vuid = is_2 ? "VUID-vkCmdBindIndexBuffer2-buffer-08784" : "VUID-vkCmdBindIndexBuffer-buffer-08784";
    skip |=
        ValidateBufferUsageFlags(objlist, *buffer_state, VK_BUFFER_USAGE_2_INDEX_BUFFER_BIT, true, vuid, loc.dot(Field::buffer));
    vuid = is_2 ? "VUID-vkCmdBindIndexBuffer2-buffer-08785" : "VUID-vkCmdBindIndexBuffer-buffer-08785";
    skip |= ValidateMemoryIsBoundToBuffer(cb_state.Handle(), *buffer_state, loc.dot(Field::buffer), vuid);

    const uint32_t index_type_size = IndexTypeByteSize(indexType);
    if (!IsIntegerMultipleOf(offset, index_type_size)) {
        vuid = is_2 ? "VUID-vkCmdBindIndexBuffer2-offset-08783" : "VUID-vkCmdBindIndexBuffer-offset-08783";
        skip |= LogError(vuid, objlist, loc.dot(Field::offset),
                         "(%" PRIu64 ") is not a multiple of %" PRIu32 " (the alignment for %s).", offset, index_type_size,
                         string_VkIndexType(indexType));
    }
    if (offset >= buffer_state->GetSize()) {
        vuid = is_2 ? "VUID-vkCmdBindIndexBuffer2-offset-08782" : "VUID-vkCmdBindIndexBuffer-offset-08782";
        skip |= LogError(vuid, objlist, loc.dot(Field::offset), "(%" PRIu64 ") is not less than the VkBuffer size (%" PRIu64 ").",
                         offset, buffer_state->GetSize());
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBindIndexBuffer(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset,
                                                   VkIndexType indexType, const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    bool skip = false;
    skip |= ValidateCmd(*cb_state, error_obj.location);
    skip |= ValidateCmdBindIndexBuffer(*cb_state, buffer, offset, indexType, error_obj.location);
    return skip;
}

bool CoreChecks::PreCallValidateCmdBindIndexBuffer2(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset,
                                                    VkDeviceSize size, VkIndexType indexType, const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    bool skip = false;
    skip |= ValidateCmd(*cb_state, error_obj.location);
    skip |= ValidateCmdBindIndexBuffer(*cb_state, buffer, offset, indexType, error_obj.location);

    if (size != VK_WHOLE_SIZE && buffer != VK_NULL_HANDLE) {
        auto buffer_state = Get<vvl::Buffer>(buffer);
        if (!buffer_state) return skip;  // if using nullDescriptors

        const uint32_t index_type_size = IndexTypeByteSize(indexType);
        if (!IsIntegerMultipleOf(size, index_type_size)) {
            const LogObjectList objlist(commandBuffer, buffer);
            skip |= LogError("VUID-vkCmdBindIndexBuffer2-size-08767", objlist, error_obj.location.dot(Field::size),
                             "(%" PRIu64 ") is not a multiple of %" PRIu32 " (the alignment for %s).", size, index_type_size,
                             string_VkIndexType(indexType));
        }
        if ((offset + size) > buffer_state->GetSize()) {
            const LogObjectList objlist(commandBuffer, buffer);
            skip |= LogError("VUID-vkCmdBindIndexBuffer2-size-08768", objlist, error_obj.location.dot(Field::size),
                             "(%" PRIu64 ") + offset (%" PRIu64 ") is larger than the buffer size (%" PRIu64 ").", size, offset,
                             buffer_state->GetSize());
        }
    }
    return skip;
}

bool CoreChecks::PreCallValidateCmdBindIndexBuffer2KHR(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset,
                                                       VkDeviceSize size, VkIndexType indexType,
                                                       const ErrorObject& error_obj) const {
    return PreCallValidateCmdBindIndexBuffer2(commandBuffer, buffer, offset, size, indexType, error_obj);
}

bool CoreChecks::PreCallValidateCmdBindIndexBuffer3KHR(VkCommandBuffer commandBuffer, const VkBindIndexBuffer3InfoKHR* pInfo,
                                                       const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);
    const Location info_loc = error_obj.location.dot(Field::pInfo);

    skip |= ValidateDeviceAddressRange(pInfo->addressRange.address, pInfo->addressRange.size, false,
                                       info_loc.dot(Field::addressRange), LogObjectList(commandBuffer),
                                       VK_BUFFER_USAGE_2_INDEX_BUFFER_BIT, "VUID-VkBindIndexBuffer3InfoKHR-addressRange-13051");

    skip |= ValidateDeviceAddressCommands(commandBuffer, pInfo->addressRange.address, pInfo->addressRange.size, pInfo->addressFlags,
                                          info_loc.dot(Field::addressRange));

    return skip;
}

bool CoreChecks::PreCallValidateCmdBindVertexBuffers(VkCommandBuffer commandBuffer, uint32_t firstBinding, uint32_t bindingCount,
                                                     const VkBuffer* pBuffers, const VkDeviceSize* pOffsets,
                                                     const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);

    bool skip = false;
    skip |= ValidateCmd(*cb_state, error_obj.location);
    for (uint32_t i = 0; i < bindingCount; ++i) {
        auto buffer_state = Get<vvl::Buffer>(pBuffers[i]);
        if (!buffer_state) continue;  // if using nullDescriptors

        const LogObjectList objlist(commandBuffer, buffer_state->Handle());
        skip |= ValidateBufferUsageFlags(objlist, *buffer_state, VK_BUFFER_USAGE_2_VERTEX_BUFFER_BIT, true,
                                         "VUID-vkCmdBindVertexBuffers-pBuffers-00627", error_obj.location.dot(Field::pBuffers, i));
        skip |= ValidateMemoryIsBoundToBuffer(commandBuffer, *buffer_state, error_obj.location.dot(Field::pBuffers, i),
                                              "VUID-vkCmdBindVertexBuffers-pBuffers-00628");
        if (pOffsets[i] >= buffer_state->GetSize()) {
            skip |= LogError("VUID-vkCmdBindVertexBuffers-pOffsets-00626", objlist, error_obj.location.dot(Field::pOffsets, i),
                             "(%" PRIu64 ") is larger than the buffer size (%" PRIu64 ").", pOffsets[i], buffer_state->GetSize());
        }
    }
    return skip;
}

bool CoreChecks::PreCallValidateCmdUpdateBuffer(VkCommandBuffer commandBuffer, VkBuffer dstBuffer, VkDeviceSize dstOffset,
                                                VkDeviceSize dataSize, const void* pData, const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    auto dst_buffer_state = Get<vvl::Buffer>(dstBuffer);
    ASSERT_AND_RETURN_SKIP(dst_buffer_state);

    const LogObjectList objlist(commandBuffer, dstBuffer);
    const Location buffer_loc = error_obj.location.dot(Field::dstBuffer);

    skip |= ValidateMemoryIsBoundToBuffer(commandBuffer, *dst_buffer_state, buffer_loc, "VUID-vkCmdUpdateBuffer-dstBuffer-00035");
    // Validate that DST buffer has correct usage flags set
    skip |= ValidateBufferUsageFlags(objlist, *dst_buffer_state, VK_BUFFER_USAGE_2_TRANSFER_DST_BIT, true,
                                     "VUID-vkCmdUpdateBuffer-dstBuffer-00034", buffer_loc);
    skip |= ValidateCmd(*cb_state, error_obj.location);
    skip |= ValidateProtectedBuffer(*cb_state, *dst_buffer_state, buffer_loc);
    skip |= ValidateUnprotectedBuffer(*cb_state, *dst_buffer_state, buffer_loc);
    if (dstOffset >= dst_buffer_state->GetSize()) {
        skip |= LogError("VUID-vkCmdUpdateBuffer-dstOffset-00032", objlist, error_obj.location.dot(Field::dstOffset),
                         "(%" PRIu64 ") is not less than the size (%" PRIu64 ").", dstOffset, dst_buffer_state->GetSize());
    } else if (dataSize > dst_buffer_state->GetSize() - dstOffset) {
        skip |= LogError("VUID-vkCmdUpdateBuffer-dataSize-00033", objlist, error_obj.location.dot(Field::dataSize),
                         "(%" PRIu64 ") is greater than the buffer size (%" PRIu64 ") minus dstOffset (%" PRIu64 ").", dataSize,
                         dst_buffer_state->GetSize(), dstOffset);
    }
    return skip;
}

bool CoreChecks::PreCallValidateCmdUpdateMemoryKHR(VkCommandBuffer commandBuffer, const VkDeviceAddressRangeKHR* pDstRange,
                                                   VkAddressCommandFlagsKHR dstFlags, VkDeviceSize dataSize, const void* pData,
                                                   const ErrorObject& error_obj) const {
    bool skip = false;

    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(cb_state, error_obj.location);

    skip |= ValidateDeviceAddressCommands(commandBuffer, pDstRange->address, pDstRange->size, dstFlags,
                                          error_obj.location.dot(Field::pDstRange));

    skip |= ValidateDeviceAddressRange(pDstRange->address, pDstRange->size, false, error_obj.location.dot(Field::pDstRange),
                                       LogObjectList(commandBuffer), VK_BUFFER_USAGE_2_TRANSFER_DST_BIT,
                                       "VUID-vkCmdUpdateMemoryKHR-dstRange-13005");

    if (!phys_dev_props_core11.protectedNoFault) {
        if (cb_state.unprotected) {
            if ((dstFlags & VK_ADDRESS_COMMAND_PROTECTED_BIT_KHR) != 0) {
                skip |= LogError("VUID-vkCmdUpdateMemoryKHR-commandBuffer-13010", commandBuffer,
                                 error_obj.location.dot(Field::dstFlags),
                                 "(%s) contains VK_ADDRESS_COMMAND_PROTECTED_BIT_KHR, but command buffer (%s) is unprotected and "
                                 "protectedNoFault is not supported.",
                                 string_VkAddressCommandFlagsKHR(dstFlags).c_str(), FormatHandle(commandBuffer).c_str());
            }
        } else {
            if ((dstFlags & VK_ADDRESS_COMMAND_PROTECTED_BIT_KHR) == 0) {
                skip |= LogError(
                    "VUID-vkCmdUpdateMemoryKHR-commandBuffer-13011", commandBuffer, error_obj.location.dot(Field::dstFlags),
                    "(%s) does not include VK_ADDRESS_COMMAND_PROTECTED_BIT_KHR, but command buffer (%s) is protected and "
                    "protectedNoFault is not supported.",
                    string_VkAddressCommandFlagsKHR(dstFlags).c_str(), FormatHandle(commandBuffer).c_str());
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidatePrimaryCommandBuffer(const vvl::CommandBuffer& cb_state, const Location& loc, const char* vuid) const {
    bool skip = false;
    if (cb_state.IsSecondary()) {
        skip |= LogError(vuid, cb_state.Handle(), loc, "command can't be executed on a secondary command buffer.");
    }
    return skip;
}

bool CoreChecks::ValidateSecondaryCommandBufferDescriptorHeapInheritance(const vvl::CommandBuffer& cb_state,
                                                                         const vvl::CommandBuffer& secondary_cb_state,
                                                                         const Location& secondary_cb_loc) const {
    bool skip = false;
    if (!secondary_cb_state.has_inheritance) {
        return skip;
    }

    if (secondary_cb_state.descriptor_heap.is_sampler_inherited) {
        if (cb_state.descriptor_heap.sampler_bound) {
            const bool same_range = cb_state.descriptor_heap.sampler_range == secondary_cb_state.descriptor_heap.sampler_range;
            const bool same_reserved =
                cb_state.descriptor_heap.sampler_reserved == secondary_cb_state.descriptor_heap.sampler_reserved;
            if (!same_range || !same_reserved) {
                const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle());
                skip |= LogError(
                    "VUID-vkCmdExecuteCommands-commandBuffer-11351", objlist, secondary_cb_loc,
                    "was recorded with VkBindHeapInfoEXT, which does not match the currently bound sampler descriptor heap.\n"
                    "Executed VkBindHeapInfoEXT: %s\n"
                    "Current  VkBindHeapInfoEXT: %s",
                    secondary_cb_state.descriptor_heap.Describe(true).c_str(), cb_state.descriptor_heap.Describe(true).c_str());
            }
        } else if (cb_state.IsPrimary()) {
            const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle());
            skip |= LogError("VUID-vkCmdExecuteCommands-commandBuffer-11473", objlist, secondary_cb_loc,
                             "was recorded with VkCommandBufferInheritanceDescriptorHeapInfoEXT::pSamplerHeapBindInfo (%s), but "
                             "sampler descriptor heap is not bound to the primary command buffer.\nHint: You are only allowed to "
                             "inherit the exact same heap bound in the primary command buffer. Either set pSamplerHeapBindInfo to "
                             "null or call vkCmdBindSamplerHeapEXT in the primary command buffer before this call.",
                             secondary_cb_state.descriptor_heap.Describe(true).c_str());
        }
    }
    if (secondary_cb_state.descriptor_heap.is_resource_inherited) {
        if (cb_state.descriptor_heap.resource_bound) {
            const bool same_range = cb_state.descriptor_heap.resource_range == secondary_cb_state.descriptor_heap.resource_range;
            const bool same_reserved =
                cb_state.descriptor_heap.resource_reserved == secondary_cb_state.descriptor_heap.resource_reserved;

            if (!same_range || !same_reserved) {
                const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle());
                skip |= LogError(
                    "VUID-vkCmdExecuteCommands-commandBuffer-11352", objlist, secondary_cb_loc,
                    "was recorded with VkBindHeapInfoEXT, which does not match the currently bound resource descriptor heap.\n"
                    "Executed VkBindHeapInfoEXT: %s\n"
                    "Current  VkBindHeapInfoEXT: %s",
                    secondary_cb_state.descriptor_heap.Describe(false).c_str(), cb_state.descriptor_heap.Describe(false).c_str());
            }
        } else if (cb_state.IsPrimary()) {
            const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle());
            skip |= LogError("VUID-vkCmdExecuteCommands-commandBuffer-11474", objlist, secondary_cb_loc,
                             "was recorded with VkCommandBufferInheritanceDescriptorHeapInfoEXT::pResourceHeapBindInfo (%s), but "
                             "resource descriptor heap is not bound to the primary command buffer.\nHint: You are only allowed to "
                             "inherit the exact same heap bound in the primary command buffer. Either set pResourceHeapBindInfo to "
                             "null or call vkCmdBindResourceHeapEXT in the primary command buffer before this call.",
                             secondary_cb_state.descriptor_heap.Describe(false).c_str());
        }
    }

    return skip;
}

bool CoreChecks::ValidateSecondaryCommandBufferCustomResolve(const core::CommandBufferSubState& cb_sub_state,
                                                             const core::CommandBufferSubState& secondary_sub_state,
                                                             const vvl::RenderPass& rp_state,
                                                             const Location& secondary_cb_loc) const {
    bool skip = false;
    if (!rp_state.UsesDynamicRendering()) {
        return skip;
    }
    const bool rp_has_custom_resolve = (rp_state.GetRenderingFlags() & VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT) != 0;
    if (rp_has_custom_resolve) {
        if (!secondary_sub_state.custom_resolve.inherited_struct) {
            const LogObjectList objlist(cb_sub_state.Handle(), secondary_sub_state.Handle());
            skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-11500", objlist, secondary_cb_loc,
                             "%s was not recorded with VkCustomResolveCreateInfoEXT chained in "
                             "VkCommandBufferInheritanceInfo::pNext, but this render pass instance begin with "
                             "VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT in VkRenderingInfo::flags.",
                             FormatHandle(secondary_sub_state.base).c_str());
        } else if (cb_sub_state.custom_resolve.started && !secondary_sub_state.custom_resolve.inherited_resolve) {
            const LogObjectList objlist(cb_sub_state.Handle(), secondary_sub_state.Handle());
            skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-11502", objlist, secondary_cb_loc,
                             "%s was recorded with VkCustomResolveCreateInfoEXT::customResolve as VK_FALSE chained in "
                             "VkCommandBufferInheritanceInfo::pNext but vkCmdBeginCustomResolveEXT has been called so it "
                             "must be VK_TRUE.",
                             FormatHandle(secondary_sub_state.base).c_str());
        } else if (!cb_sub_state.custom_resolve.started && secondary_sub_state.custom_resolve.inherited_resolve) {
            const LogObjectList objlist(cb_sub_state.Handle(), secondary_sub_state.Handle());
            skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-11503", objlist, secondary_cb_loc,
                             "%s was recorded with VkCustomResolveCreateInfoEXT::customResolve as VK_TRUE chained in "
                             "VkCommandBufferInheritanceInfo::pNext but vkCmdBeginCustomResolveEXT has not been called so "
                             "it must be VK_FALSE.",
                             FormatHandle(secondary_sub_state.base).c_str());
        }
    } else if (secondary_sub_state.custom_resolve.inherited_struct) {
        const LogObjectList objlist(cb_sub_state.Handle(), secondary_sub_state.Handle());
        skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-11501", objlist, secondary_cb_loc,
                         "%s was recorded with VkCustomResolveCreateInfoEXT chained in "
                         "VkCommandBufferInheritanceInfo::pNext, but this render pass instance did not begin with "
                         "VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT in VkRenderingInfo::flags.",
                         FormatHandle(secondary_sub_state.base).c_str());
    }
    return skip;
}

bool CoreChecks::ValidateSecondaryCommandBufferState(const vvl::CommandBuffer& cb_state,
                                                     const core::CommandBufferSubState& secondary_sub_state,
                                                     const Location& secondary_cb_loc) const {
    bool skip = false;
    const vvl::CommandPool& primary_pool = cb_state.command_pool;
    const vvl::CommandPool& secondary_pool = secondary_sub_state.base.command_pool;
    if (primary_pool.queueFamilyIndex != secondary_pool.queueFamilyIndex) {
        const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle());
        skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-00094", objlist, secondary_cb_loc,
                         "(%s) was created in queue family %" PRIu32
                         " but the primary command buffer (%s) was created in queue family %" PRIu32 ".",
                         FormatHandle(secondary_sub_state.base).c_str(), secondary_pool.queueFamilyIndex,
                         FormatHandle(cb_state).c_str(), primary_pool.queueFamilyIndex);
    }

    // All commands buffers involved must be protected or unprotected
    if ((cb_state.unprotected == false) && (secondary_sub_state.base.unprotected == true)) {
        const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle());
        skip |= LogError("VUID-vkCmdExecuteCommands-commandBuffer-01820", objlist, secondary_cb_loc,
                         "(%s) is unprotected while primary command buffer (%s) is protected.",
                         FormatHandle(secondary_sub_state.Handle()).c_str(), FormatHandle(cb_state.Handle()).c_str());
    } else if ((cb_state.unprotected == true) && (secondary_sub_state.base.unprotected == false)) {
        const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle());
        skip |= LogError("VUID-vkCmdExecuteCommands-commandBuffer-01821", objlist, secondary_cb_loc,
                         "(%s) is protected while primary command buffer (%s) is unprotected.",
                         FormatHandle(secondary_sub_state.Handle()).c_str(), FormatHandle(cb_state.Handle()).c_str());
    }

    if (cb_state.IsSecondary()) {
        // spec: "A maxCommandBufferNestingLevel of UINT32_MAX means there is no limit to the nesting level"
        if (enabled_features.nestedCommandBuffer &&
            phys_dev_ext_props.nested_command_buffer_props.maxCommandBufferNestingLevel != UINT32_MAX) {
            if (secondary_sub_state.nesting_level >= phys_dev_ext_props.nested_command_buffer_props.maxCommandBufferNestingLevel) {
                const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle());
                skip |= LogError("VUID-vkCmdExecuteCommands-nestedCommandBuffer-09376", objlist, secondary_cb_loc,
                                 "(%s) has a nesting level of %" PRIu32
                                 " which is not less than maxCommandBufferNestingLevel (%" PRIu32 ").",
                                 FormatHandle(secondary_sub_state.Handle()).c_str(), secondary_sub_state.nesting_level,
                                 phys_dev_ext_props.nested_command_buffer_props.maxCommandBufferNestingLevel);
            }
        }

        if ((secondary_sub_state.base.begin_info_flags & VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT) &&
            !enabled_features.nestedCommandBufferSimultaneousUse) {
            const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle());
            skip |= LogError("VUID-vkCmdExecuteCommands-nestedCommandBufferSimultaneousUse-09378", objlist, secondary_cb_loc,
                             "(%s) was recorded with VkCommandBufferBeginInfo::flags including "
                             "VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT, but the nestedCommandBufferSimultaneousUse feature "
                             "was not enabled.",
                             FormatHandle(secondary_sub_state.Handle()).c_str());
        }
    }

    return skip;
}

bool CoreChecks::ValidateSecondaryCommandBufferQuery(const vvl::CommandBuffer& cb_state,
                                                     const vvl::CommandBuffer& secondary_cb_state,
                                                     const Location& secondary_cb_loc) const {
    bool skip = false;
    if (disabled[query_validation]) {
        return skip;
    }

    if (!secondary_cb_state.has_inheritance && secondary_cb_state.started_queries.empty()) {
        return skip;
    }

    // Originally tried to do this once and not need to recall for each secondary command buffer, but since we already need to loop
    // to make sure the pipelineStatistics match, it was easier to just do it each time here... also the query list should hopefully
    // not be
    vvl::unordered_set<VkQueryType> active_types;
    for (const auto& active_query : cb_state.active_queries) {
        auto query_pool_state = Get<vvl::QueryPool>(active_query.pool);
        if (!query_pool_state) {
            continue;
        }

        const VkQueryType query_type = query_pool_state->create_info.queryType;
        active_types.insert(query_pool_state->create_info.queryType);

        if (query_type != VK_QUERY_TYPE_OCCLUSION && query_type != VK_QUERY_TYPE_PIPELINE_STATISTICS) {
            const Location top_loc(secondary_cb_loc.function);
            skip |= LogError(
                "VUID-vkCmdExecuteCommands-commandBuffer-07594", cb_state.Handle(), top_loc,
                "query %" PRIu32
                " in %s with type %s is active. Only VK_QUERY_TYPE_OCCLUSION or VK_QUERY_TYPE_PIPELINE_STATISTICS are allowed.",
                active_query.slot, FormatHandle(active_query.pool).c_str(), string_VkQueryType(query_type));
            return skip;
        }

        if (!secondary_cb_state.has_inheritance) {
            continue;
        }

        if (query_type == VK_QUERY_TYPE_OCCLUSION) {
            if (secondary_cb_state.inheritance_info.occlusionQueryEnable != VK_TRUE) {
                const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle());
                skip |= LogError("VUID-vkCmdExecuteCommands-commandBuffer-00102", objlist, secondary_cb_loc,
                                 "(%s) was recorded with VkCommandBufferInheritanceInfo::occlusionQueryEnable set to VK_FALSE, but "
                                 "primary %s has query %" PRIu32 " in %s with VK_QUERY_TYPE_OCCLUSION that is still active.",
                                 FormatHandle(secondary_cb_state.Handle()).c_str(), FormatHandle(cb_state.Handle()).c_str(),
                                 active_query.slot, FormatHandle(active_query.pool).c_str());
            }
            if ((secondary_cb_state.inheritance_info.queryFlags & active_query.control_flags) != active_query.control_flags) {
                const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle());
                skip |=
                    LogError("VUID-vkCmdExecuteCommands-commandBuffer-00103", objlist, secondary_cb_loc,
                             "(%s) was recorded with VkCommandBufferInheritanceInfo::queryFlags %s, but primary "
                             "%s has query %" PRIu32
                             " in %s with VK_QUERY_TYPE_OCCLUSION that is still active but with VkQueryControlFlags %s.",
                             FormatHandle(secondary_cb_state.Handle()).c_str(),
                             string_VkQueryControlFlags(secondary_cb_state.inheritance_info.queryFlags).c_str(),
                             FormatHandle(cb_state.Handle()).c_str(), active_query.slot, FormatHandle(active_query.pool).c_str(),
                             string_VkQueryControlFlags(active_query.control_flags).c_str());
            }
        } else if (query_type == VK_QUERY_TYPE_PIPELINE_STATISTICS) {
            VkQueryPipelineStatisticFlags cmd_buf_statistics = secondary_cb_state.inheritance_info.pipelineStatistics;
            if ((cmd_buf_statistics & query_pool_state->create_info.pipelineStatistics) !=
                query_pool_state->create_info.pipelineStatistics) {
                const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle(), active_query.pool);
                skip |=
                    LogError("VUID-vkCmdExecuteCommands-commandBuffer-00104", objlist, secondary_cb_loc,
                             "was recorded with pInheritanceInfo::pipelineStatistics %s, but primary %s has query %" PRIu32
                             " in %s with VK_QUERY_TYPE_PIPELINE_STATISTICS that is still active and was created with %s.",
                             string_VkQueryPipelineStatisticFlags(cmd_buf_statistics).c_str(),
                             FormatHandle(cb_state.Handle()).c_str(), active_query.slot, FormatHandle(active_query.pool).c_str(),
                             string_VkQueryPipelineStatisticFlags(query_pool_state->create_info.pipelineStatistics).c_str());
            }
        }
    }

    for (const auto& query_object : secondary_cb_state.started_queries) {
        if (auto query_pool_state = Get<vvl::QueryPool>(query_object.pool)) {
            if (active_types.count(query_pool_state->create_info.queryType)) {
                const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle(), query_object.pool);
                skip |=
                    LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-00105", objlist, secondary_cb_loc,
                             "(%s) is trying to begin a %s query in %s, but that is already active in the primary %s.",
                             FormatHandle(secondary_cb_state).c_str(), string_VkQueryType(query_pool_state->create_info.queryType),
                             FormatHandle(query_object.pool).c_str(), FormatHandle(cb_state).c_str());
            }
        }
    }

    return skip;
}

// TODO: move logic to cc_image_layout.cpp and reuse existing image layout helpers
bool CoreChecks::ValidateSecondaryCommandBufferLayout(
    const vvl::CommandBuffer& cb_state, const vvl::CommandBuffer& secondary_cb_state, const Location& secondary_cb_loc,
    vvl::unordered_map<const ImageLayoutMap*, CommandBufferImageLayoutMap>& local_layout_maps, bool has_next_secondary) const {
    bool skip = false;

    // Validate each secondary's initial expected layouts against the primary CB and earlier secondaries
    vvl::unordered_set<const ImageLayoutMap*> seen_aliases;
    for (const auto& [image, secondary_layout_map_ptr] : secondary_cb_state.image_layout_registry) {
        ASSERT_AND_CONTINUE(secondary_layout_map_ptr);
        const auto image_state = Get<vvl::Image>(image);
        if (!image_state || !image_state->layout_map) {
            continue;
        }
        const ImageLayoutMap* layout_map_key = image_state->layout_map.get();
        if (image_state->CanAlias() && !seen_aliases.insert(layout_map_key).second) {
            continue;
        }
        const auto& secondary_layout_map = *secondary_layout_map_ptr;

        auto local_it = local_layout_maps.find(layout_map_key);
        std::shared_ptr<const CommandBufferImageLayoutMap> primary_layout_map;
        const CommandBufferImageLayoutMap* cb_layout_map = nullptr;
        if (local_it != local_layout_maps.end()) {
            cb_layout_map = &local_it->second;
        } else {
            primary_layout_map = cb_state.GetImageLayoutMap(image);
            if (!primary_layout_map && image_state->CanAlias()) {
                if (const auto* alias_map = vvl::Find(cb_state.aliased_image_layout_map, layout_map_key)) {
                    primary_layout_map = *alias_map;
                }
            }
            cb_layout_map = primary_layout_map.get();
        }

        if (cb_layout_map) {
            sparse_container::parallel_iterator<const CommandBufferImageLayoutMap> iter(secondary_layout_map, *cb_layout_map, 0);
            for (; !iter->range.empty(); ++iter) {
                if (!iter->pos_A->valid || !iter->pos_B->valid) {
                    continue;
                }

                // pos_A denotes the secondary CB map in the parallel iterator
                const ImageLayoutState& secondary_layout_state = iter->pos_A->lower_bound->second;
                VkImageLayout secondary_layout = secondary_layout_state.first_layout;
                // secondary doesn't care about current or first
                if (secondary_layout == VK_IMAGE_LAYOUT_UNDEFINED || secondary_layout == kInvalidLayout) {
                    continue;
                }

                // pos_B denotes the primary/earlier CB map in the parallel iterator
                const ImageLayoutState& cb_layout_state = iter->pos_B->lower_bound->second;
                VkImageLayout cb_layout = kInvalidLayout;
                const char* layout_type;
                if (cb_layout_state.current_layout != kInvalidLayout) {
                    layout_type = "current layout";
                    cb_layout = cb_layout_state.current_layout;
                } else if (cb_layout_state.first_layout != kInvalidLayout &&
                           cb_layout_state.first_layout != VK_IMAGE_LAYOUT_UNDEFINED) {
                    layout_type = "previously specified layout";
                    cb_layout = cb_layout_state.first_layout;
                } else {
                    continue;
                }

                if (secondary_layout == cb_layout) {
                    continue;
                }

                const VkImageLayout normalized_secondary_layout =
                    NormalizeSynchronization2Layout(secondary_layout_state.aspect_mask, secondary_layout);
                const VkImageLayout normalized_cb_layout = NormalizeSynchronization2Layout(cb_layout_state.aspect_mask, cb_layout);

                if (normalized_secondary_layout != normalized_cb_layout) {
                    const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle());
                    const char* vuid = secondary_layout_state.submit_time_layout_mismatch_vuid
                                           ? secondary_layout_state.submit_time_layout_mismatch_vuid
                                           // VU being worked on https://gitlab.khronos.org/vulkan/vulkan/-/issues/2456
                                           : "UNASSIGNED-vkCmdExecuteCommands-commandBuffer-00001";
                    for (auto index = iter->range.begin; index < iter->range.end; index++) {
                        const auto subresource = image_state->subresource_encoder.Decode(index);
                        if (ImageLayoutMatches(subresource.aspectMask, secondary_layout, cb_layout)) {
                            continue;
                        }
                        skip |= LogError(vuid, objlist, secondary_cb_loc,
                                         "was executed using %s (subresource: aspectMask %s, array layer %" PRIu32
                                         ", mip level %" PRIu32 ") which expects layout %s, but image %s is %s.",
                                         FormatHandle(image).c_str(), string_VkImageAspectFlags(subresource.aspectMask).c_str(),
                                         subresource.arrayLayer, subresource.mipLevel, string_VkImageLayout(secondary_layout),
                                         layout_type, string_VkImageLayout(cb_layout));
                    }
                }
            }
        }

        if (has_next_secondary) {
            if (local_it == local_layout_maps.end()) {
                if (primary_layout_map) {
                    local_it = local_layout_maps.emplace(layout_map_key, *primary_layout_map).first;
                } else {
                    local_layout_maps.emplace(layout_map_key, secondary_layout_map);
                    continue;
                }
            }
            struct Updater {
                void update(ImageLayoutState& dst, const ImageLayoutState& src) const {
                    if (src.current_layout != kInvalidLayout && src.current_layout != dst.current_layout) {
                        dst.current_layout = src.current_layout;
                        dst.current_layout_command = src.current_layout_command;
                        dst.aspect_mask = src.aspect_mask;
                    }
                }
                std::optional<ImageLayoutState> insert(const ImageLayoutState& src) const {
                    return std::optional<ImageLayoutState>(vvl::in_place, src);
                }
            };
            sparse_container::splice(local_it->second, secondary_layout_map, Updater());
        }
    }
    return skip;
}

bool CoreChecks::ValidateSecondaryCommandBufferWaitEvents(const core::CommandBufferSubState& secondary_cb_sub_state,
                                                          const Location& secondary_cb_loc,
                                                          EventSignalStateMap& local_signal_states) const {
    bool skip = false;
    for (const WaitEventSubmitInfo& secondary_wait : secondary_cb_sub_state.wait_event_submit_infos) {
        VkPipelineStageFlags signals_src_stage_mask = VK_PIPELINE_STAGE_NONE;
        bool can_validate_stage_mask = true;
        bool set_wait_version_mismatch = false;
        bool found_signals = false;

        for (VkEvent event : secondary_wait.wait_events) {
            const EventSignalState* local_state = vvl::Find(local_signal_states, event);
            const EventSignalState* secondary_state = vvl::Find(secondary_wait.signal_states, event);
            const EventSignalState* known_state = ResolveSecondarySignal(local_state, secondary_state);

            if (known_state) {
                // Validate set-wait version mismatch
                if (IsValueIn(known_state->last_signaling_command, {vvl::Func::vkCmdSetEvent2, vvl::Func::vkCmdSetEvent2KHR})) {
                    skip |= LogError("VUID-vkCmdWaitEvents-pEvents-03847", event, secondary_cb_loc, "%s: %s was set by %s.",
                                     vvl::String(secondary_wait.wait_command), FormatHandle(event).c_str(),
                                     vvl::String(known_state->last_signaling_command));
                    set_wait_version_mismatch = true;
                }
                // Collect source stages from all known signals
                if (known_state->signaled) {
                    signals_src_stage_mask |= known_state->signal_src_stage_mask;
                    found_signals = true;
                }
            } else {
                // Can't validate at secondary command buffer execution time
                // because the signal's state is not known yet
                can_validate_stage_mask = false;
            }
        }
        // Validate state mask
        if (!set_wait_version_mismatch && can_validate_stage_mask && secondary_wait.wait_src_stage_mask != signals_src_stage_mask) {
            const LogObjectList objlist(secondary_cb_sub_state.Handle());
            if (found_signals) {
                std::ostringstream ss;
                ss << "(" << FormatHandle(secondary_cb_sub_state.Handle()) << ") contains vkCmdWaitEvents with srcStageMask "
                   << string_VkPipelineStageFlags(secondary_wait.wait_src_stage_mask)
                   << ", but the bitwise OR of stageMask values from the most recent vkCmdSetEvent calls is "
                   << string_VkPipelineStageFlags(signals_src_stage_mask);
                skip |= LogError("VUID-vkCmdWaitEvents-srcStageMask-01158", objlist, secondary_cb_loc, "%s", ss.str().c_str());
            } else {
                std::ostringstream ss;
                ss << "(" << FormatHandle(secondary_cb_sub_state.Handle()) << ") contains vkCmdWaitEvents with srcStageMask "
                   << string_VkPipelineStageFlags(secondary_wait.wait_src_stage_mask)
                   << ", but the waited events are known to be unsignaled at this point. The wait does not have a corresponding "
                      "vkCmdSetEvent signal.";
                skip |= LogError("VUID-vkCmdWaitEvents-srcStageMask-01158", objlist, secondary_cb_loc, "%s", ss.str().c_str());
            }
        }
    }
    for (const WaitEvent2SubmitInfo& secondary_wait : secondary_cb_sub_state.wait_event2_submit_infos) {
        const EventSignalState* local_state = vvl::Find(local_signal_states, secondary_wait.wait_event);
        const EventSignalState* secondary_state = secondary_wait.signal_state.has_value() ? &*secondary_wait.signal_state : nullptr;
        const EventSignalState* known_state = ResolveSecondarySignal(local_state, secondary_state);

        if (!known_state) {
            continue;
        }
        if (known_state->last_signaling_command == vvl::Func::vkCmdSetEvent) {
            skip |= LogError("VUID-vkCmdWaitEvents2-pEvents-03837", secondary_wait.wait_event, secondary_cb_loc,
                             "%s: %s was set by %s.", vvl::String(secondary_wait.wait_command),
                             FormatHandle(secondary_wait.wait_event).c_str(), vvl::String(known_state->last_signaling_command));
        } else {
            const VkPipelineStageFlags2 union_src_stage_mask =
                sync_utils::GetExecScopes(*secondary_wait.wait_dependency_info.ptr()).src;

            if ((union_src_stage_mask & VK_PIPELINE_STAGE_2_HOST_BIT) == 0) {
                if (!IsValueIn(known_state->last_signaling_command, {vvl::Func::vkCmdSetEvent2, vvl::Func::vkCmdSetEvent2KHR})) {
                    const LogObjectList objlist(secondary_cb_sub_state.Handle(), secondary_wait.wait_event);
                    skip |= LogError("VUID-vkCmdWaitEvents2-pEvents-03841", objlist, secondary_cb_loc,
                                     "contains %s but %s was not set by vkCmdSetEvent2.", vvl::String(secondary_wait.wait_command),
                                     FormatHandle(secondary_wait.wait_event).c_str());
                }
            } else if (union_src_stage_mask == VK_PIPELINE_STAGE_2_HOST_BIT) {
                if (!known_state->signaled) {
                    const LogObjectList objlist(secondary_cb_sub_state.Handle(), secondary_wait.wait_event);
                    skip |= LogError("VUID-vkCmdWaitEvents2-pEvents-03840", objlist, secondary_cb_loc,
                                     "contains %s and the first synchronization scope specified by pDependencyInfos is "
                                     "VK_PIPELINE_STAGE_2_HOST_BIT but %s is not signaled",
                                     vvl::String(secondary_wait.wait_command), FormatHandle(secondary_wait.wait_event).c_str());
                }
            }
        }
    }
    UpdateEventSignalStates(local_signal_states, secondary_cb_sub_state.event_signal_states);
    return skip;
}

// Object that simulates the inherited viewport/scissor state as the device executes the called secondary command buffers.
// Visit the calling primary command buffer first, then the called secondaries in order.
// Contact David Zhao Akeley <dakeley@nvidia.com> for clarifications and bug fixes.
class CoreChecks::ViewportScissorInheritanceTracker {
    static_assert(4 == sizeof(core::CommandBufferSubState::Viewport::mask), "Adjust max_viewports to match viewportMask bit width");
    static constexpr uint32_t kMaxViewports = 32, kNotTrashed = uint32_t(-2), kTrashedByPrimary = uint32_t(-1);

    const Logger& log_;
    const vvl::CommandBuffer* primary_state_ = nullptr;
    uint32_t viewport_mask_;
    uint32_t scissor_mask_;
    uint32_t viewport_trashed_by_[kMaxViewports];  // filled in VisitPrimary.
    uint32_t scissor_trashed_by_[kMaxViewports];
    VkViewport viewports_to_inherit_[kMaxViewports];
    uint32_t viewport_count_to_inherit_;  // 0 if viewport count (EXT state) has never been defined (but not trashed)
    uint32_t scissor_count_to_inherit_;   // 0 if scissor count (EXT state) has never been defined (but not trashed)
    uint32_t viewport_count_trashed_by_;
    uint32_t scissor_count_trashed_by_;

  public:
    ViewportScissorInheritanceTracker(const Logger& log) : log_(log) {}

    bool VisitPrimary(const core::CommandBufferSubState& primary_state) {
        assert(!primary_state_);
        primary_state_ = &primary_state.base;

        viewport_mask_ = primary_state.viewport.mask | primary_state.viewport.count_mask;
        scissor_mask_ = primary_state.scissor.mask | primary_state.scissor.count_mask;

        for (uint32_t n = 0; n < kMaxViewports; ++n) {
            uint32_t bit = uint32_t(1) << n;
            viewport_trashed_by_[n] = primary_state.viewport.trashed_mask & bit ? kTrashedByPrimary : kNotTrashed;
            scissor_trashed_by_[n] = primary_state.scissor.trashed_mask & bit ? kTrashedByPrimary : kNotTrashed;
            if (n < primary_state.base.dynamic_state_value.viewports.size() && viewport_mask_ & bit) {
                viewports_to_inherit_[n] = primary_state.base.dynamic_state_value.viewports[n];
            }
        }

        viewport_count_to_inherit_ = primary_state.base.dynamic_state_value.viewport_count;
        scissor_count_to_inherit_ = primary_state.base.dynamic_state_value.scissor_count;
        viewport_count_trashed_by_ = primary_state.viewport.trashed_count ? kTrashedByPrimary : kNotTrashed;
        scissor_count_trashed_by_ = primary_state.scissor.trashed_count ? kTrashedByPrimary : kNotTrashed;
        return false;
    }

    bool VisitSecondary(uint32_t cmd_buffer_idx, const Location& secondary_cb_loc,
                        const core::CommandBufferSubState& secondary_state) {
        bool skip = false;
        if (secondary_state.viewport.inherited_depths.empty()) {
            skip |= VisitSecondaryNoInheritance(cmd_buffer_idx, secondary_state);
        } else {
            skip |= VisitSecondaryInheritance(cmd_buffer_idx, secondary_cb_loc, secondary_state);
        }

        // See note at end of VisitSecondaryNoInheritance.
        if (secondary_state.viewport.trashed_count) {
            viewport_count_trashed_by_ = cmd_buffer_idx;
        }
        if (secondary_state.scissor.trashed_count) {
            scissor_count_trashed_by_ = cmd_buffer_idx;
        }
        return skip;
    }

  private:
    // Track state inheritance as specified by VK_NV_inherited_scissor_viewport, including states
    // overwritten to undefined value by bound pipelines with non-dynamic state.
    bool VisitSecondaryNoInheritance(uint32_t cmd_buffer_idx, const core::CommandBufferSubState& secondary_state) {
        viewport_mask_ |= secondary_state.viewport.mask | secondary_state.viewport.count_mask;
        scissor_mask_ |= secondary_state.scissor.mask | secondary_state.scissor.count_mask;

        for (uint32_t n = 0; n < kMaxViewports; ++n) {
            uint32_t bit = uint32_t(1) << n;
            if ((secondary_state.viewport.mask | secondary_state.viewport.count_mask) & bit) {
                if (n < secondary_state.base.dynamic_state_value.viewports.size()) {
                    viewports_to_inherit_[n] = secondary_state.base.dynamic_state_value.viewports[n];
                }
                viewport_trashed_by_[n] = kNotTrashed;
            }
            if ((secondary_state.scissor.mask | secondary_state.scissor.count_mask) & bit) {
                scissor_trashed_by_[n] = kNotTrashed;
            }
            if (secondary_state.base.dynamic_state_value.viewport_count != 0) {
                viewport_count_to_inherit_ = secondary_state.base.dynamic_state_value.viewport_count;
                viewport_count_trashed_by_ = kNotTrashed;
            }
            if (secondary_state.base.dynamic_state_value.scissor_count != 0) {
                scissor_count_to_inherit_ = secondary_state.base.dynamic_state_value.scissor_count;
                scissor_count_trashed_by_ = kNotTrashed;
            }
            // Order of above vs below matters here.
            if (secondary_state.viewport.trashed_mask & bit) {
                viewport_trashed_by_[n] = cmd_buffer_idx;
            }
            if (secondary_state.scissor.trashed_mask & bit) {
                scissor_trashed_by_[n] = cmd_buffer_idx;
            }
            // Check trashing dynamic viewport/scissor count in VisitSecondary (at end) as even secondary command buffers enabling
            // viewport/scissor state inheritance may define this state statically in bound graphics pipelines.
        }
        return false;
    }

    // Validate needed inherited state as specified by VK_NV_inherited_scissor_viewport.
    bool VisitSecondaryInheritance(uint32_t cmd_buffer_idx, const Location& cb_loc,
                                   const core::CommandBufferSubState& secondary_state) {
        bool skip = false;
        uint32_t check_viewport_count = 0, check_scissor_count = 0;

        // Common code for reporting missing inherited state (for a myriad of reasons).
        auto check_missing_inherit = [&](uint32_t was_ever_defined, uint32_t trashed_by, VkDynamicState state, uint32_t index = 0,
                                         uint32_t static_use_count = 0, const VkViewport* inherited_viewport = nullptr,
                                         const VkViewport* expected_viewport_depth = nullptr) {
            if (was_ever_defined && trashed_by == kNotTrashed) {
                if (state != VK_DYNAMIC_STATE_VIEWPORT) return false;

                assert(inherited_viewport != nullptr && expected_viewport_depth != nullptr);
                if (inherited_viewport->minDepth != expected_viewport_depth->minDepth ||
                    inherited_viewport->maxDepth != expected_viewport_depth->maxDepth) {
                    return log_.LogError("VUID-vkCmdDraw-None-07850", primary_state_->Handle(), cb_loc,
                                         "(%s) consumes inherited viewport %" PRIu32
                                         " %s"
                                         "but this state was not inherited as its depth range [%f, %f] does not match "
                                         "pViewportDepths[%" PRIu32 "] = [%f, %f]",
                                         log_.FormatHandle(secondary_state.Handle()).c_str(), unsigned(index),
                                         index >= static_use_count ? "(with count) " : "", inherited_viewport->minDepth,
                                         inherited_viewport->maxDepth, unsigned(cmd_buffer_idx), expected_viewport_depth->minDepth,
                                         expected_viewport_depth->maxDepth);
                    // akeley98 note: This VUID is not ideal; however, there isn't a more relevant VUID as
                    // it isn't illegal in itself to have mismatched inherited viewport depths.
                    // The error only occurs upon attempting to consume the viewport.
                } else {
                    return false;
                }
            }

            const char* state_name;
            bool format_index = false;

            switch (state) {
                case VK_DYNAMIC_STATE_SCISSOR:
                    state_name = "scissor";
                    format_index = true;
                    break;
                case VK_DYNAMIC_STATE_VIEWPORT:
                    state_name = "viewport";
                    format_index = true;
                    break;
                case VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT:
                    state_name = "dynamic viewport count";
                    break;
                case VK_DYNAMIC_STATE_SCISSOR_WITH_COUNT:
                    state_name = "dynamic scissor count";
                    break;
                default:
                    assert(false);
                    state_name = "<unknown state, report bug>";
                    break;
            }

            std::ostringstream ss;
            ss << "(" << log_.FormatHandle(secondary_state.Handle()).c_str() << ") consumes inherited " << state_name << " ";
            if (format_index) {
                if (index >= static_use_count) {
                    ss << "(with count) ";
                }
                ss << index << " ";
            }
            ss << "but this state ";
            if (!was_ever_defined) {
                ss << "was never defined.";
            } else if (trashed_by == kTrashedByPrimary) {
                ss << "was left undefined after vkCmdExecuteCommands or vkCmdBindPipeline (with non-dynamic state) in "
                      "the calling primary command buffer.";
            } else {
                ss << "was left undefined after vkCmdBindPipeline (with non-dynamic state) in pCommandBuffers[" << trashed_by
                   << "].";
            }
            return log_.LogError("VUID-vkCmdDraw-None-07850", primary_state_->Handle(), cb_loc, "%s", ss.str().c_str());
        };

        // Check if secondary command buffer uses viewport/scissor-with-count state, and validate this state if so.
        if (secondary_state.viewport.used_dynamic_count) {
            if (viewport_count_to_inherit_ == 0 || viewport_count_trashed_by_ != kNotTrashed) {
                skip |= check_missing_inherit(viewport_count_to_inherit_, viewport_count_trashed_by_,
                                              VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT);
            } else {
                check_viewport_count = viewport_count_to_inherit_;
            }
        }
        if (secondary_state.scissor.used_dynamic_count) {
            if (scissor_count_to_inherit_ == 0 || scissor_count_trashed_by_ != kNotTrashed) {
                skip |= check_missing_inherit(scissor_count_to_inherit_, scissor_count_trashed_by_,
                                              VK_DYNAMIC_STATE_SCISSOR_WITH_COUNT);
            } else {
                check_scissor_count = scissor_count_to_inherit_;
            }
        }

        // Check the maximum of (viewports used by pipelines with static viewport count, "" dynamic viewport count)
        // but limit to length of viewport.inherited_depths array and uint32_t bit width (validation layer limit).
        check_viewport_count = std::min(std::min(kMaxViewports, uint32_t(secondary_state.viewport.inherited_depths.size())),
                                        std::max(check_viewport_count, secondary_state.used_viewport_scissor_count));
        check_scissor_count = std::min(kMaxViewports, std::max(check_scissor_count, secondary_state.used_viewport_scissor_count));

        if (secondary_state.viewport.used_dynamic_count &&
            viewport_count_to_inherit_ > secondary_state.viewport.inherited_depths.size()) {
            skip |= log_.LogError("VUID-vkCmdDraw-None-07850", primary_state_->Handle(), cb_loc,
                                  "(%s) consumes inherited dynamic viewport with count state "
                                  "but the dynamic viewport count (%" PRIu32
                                  ") exceeds the inheritance limit (viewportDepthCount=%" PRIu32 ").",
                                  log_.FormatHandle(secondary_state.Handle()).c_str(), unsigned(viewport_count_to_inherit_),
                                  unsigned(secondary_state.viewport.inherited_depths.size()));
        }

        for (uint32_t n = 0; n < check_viewport_count; ++n) {
            skip |= check_missing_inherit(viewport_mask_ & uint32_t(1) << n, viewport_trashed_by_[n], VK_DYNAMIC_STATE_VIEWPORT, n,
                                          secondary_state.used_viewport_scissor_count, &viewports_to_inherit_[n],
                                          &secondary_state.viewport.inherited_depths[n]);
        }

        for (uint32_t n = 0; n < check_scissor_count; ++n) {
            skip |= check_missing_inherit(scissor_mask_ & uint32_t(1) << n, scissor_trashed_by_[n], VK_DYNAMIC_STATE_SCISSOR, n,
                                          secondary_state.used_viewport_scissor_count);
        }
        return skip;
    }
};

constexpr uint32_t CoreChecks::ViewportScissorInheritanceTracker::kMaxViewports;
constexpr uint32_t CoreChecks::ViewportScissorInheritanceTracker::kNotTrashed;
constexpr uint32_t CoreChecks::ViewportScissorInheritanceTracker::kTrashedByPrimary;

bool CoreChecks::PreCallValidateCmdExecuteCommands(VkCommandBuffer commandBuffer, uint32_t commandBuffersCount,
                                                   const VkCommandBuffer* pCommandBuffers, const ErrorObject& error_obj) const {
    bool skip = false;
    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    auto& cb_sub_state = core::SubState(cb_state);
    skip |= ValidateCmd(cb_state, error_obj.location);
    ViewportScissorInheritanceTracker viewport_scissor_inheritance{*device_state};

    if (enabled_features.inheritedViewportScissor2D) {
        skip |= viewport_scissor_inheritance.VisitPrimary(cb_sub_state);
    }

    if (!cb_state.IsPrimary()) {
        if (!enabled_features.nestedCommandBuffer) {
            skip |= LogError("VUID-vkCmdExecuteCommands-commandBuffer-09375", commandBuffer,
                             error_obj.location.dot(Field::commandBuffer),
                             "is a secondary command buffer (and the nestedCommandBuffer feature was not enabled).");
        } else if (!enabled_features.nestedCommandBufferRendering &&
                   ((cb_state.begin_info_flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT) != 0)) {
            skip |= LogError(
                "VUID-vkCmdExecuteCommands-nestedCommandBufferRendering-09377", commandBuffer,
                error_obj.location.dot(Field::commandBuffer),
                "is a secondary command buffer and was recorded with VkCommandBufferBeginInfo::flags including "
                "VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT, but the nestedCommandBufferRendering feature was not enabled.");
        }
    }

    if (!cb_state.active_queries.empty() && !enabled_features.inheritedQueries) {
        skip |=
            LogError("VUID-vkCmdExecuteCommands-commandBuffer-00101", commandBuffer, error_obj.location.dot(Field::commandBuffer),
                     "has an active query, but the inheritedQueries feature was not enabled.");
    }

    const vvl::RenderPass* rp_state = cb_state.active_render_pass.get();
    if (rp_state) {
        skip |= ValidateCmdExecuteCommandsRenderPass(cb_state, *rp_state, error_obj.location);
    }

    if (cb_state.transform_feedback_active) {
        skip |= LogError("VUID-vkCmdExecuteCommands-None-02286", commandBuffer, error_obj.location.dot(Field::commandBuffer),
                         "has active transform feedback.");
    }

    vvl::unordered_map<VkCommandBuffer, uint32_t> duplicate_secondary_cb;
    EventSignalStateMap local_signal_states = cb_sub_state.event_signal_states;
    vvl::unordered_map<const ImageLayoutMap*, CommandBufferImageLayoutMap> local_layout_maps;
    bool suspended_render_pass_instance =
        cb_state.last_suspend_state == vvl::CommandBuffer::SuspendState::Suspended && !cb_state.active_render_pass;

    // Who suspended the render pass instance that is currently open
    // kNoIndex32 means the primary command buffer itself suspended it, otherwise it is the index into pCommandBuffers
    uint32_t suspend_source_index = vvl::kNoIndex32;

    const VkRenderingInfo* last_rendering_info =
        cb_state.last_rendering_info.has_value() ? cb_state.last_rendering_info.value().ptr() : nullptr;
    for (uint32_t i = 0; i < commandBuffersCount; i++) {
        const VkCommandBuffer secondary_cb = pCommandBuffers[i];
        const auto& secondary_cb_state = *GetRead<vvl::CommandBuffer>(secondary_cb);
        auto& secondary_sub_state = core::SubState(secondary_cb_state);
        const Location secondary_cb_loc = error_obj.location.dot(Field::pCommandBuffers, i);

        if (enabled_features.inheritedViewportScissor2D) {
            skip |= viewport_scissor_inheritance.VisitSecondary(i, secondary_cb_loc, secondary_sub_state);
        }

        if (!secondary_cb_state.IsSecondary()) {
            const LogObjectList objlist(commandBuffer, secondary_cb);
            skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-00088", objlist, secondary_cb_loc,
                             "(%s) is not VK_COMMAND_BUFFER_LEVEL_SECONDARY.", FormatHandle(secondary_cb).c_str());
        } else if (!rp_state) {
            if (secondary_cb_state.begin_info_flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT) {
                const LogObjectList objlist(commandBuffer, secondary_cb);
                skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-00100", objlist, secondary_cb_loc,
                                 "(%s) is executed outside a render pass "
                                 "instance scope, but the Secondary Command Buffer does have the "
                                 "VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT set in VkCommandBufferBeginInfo::flags when "
                                 "the vkBeginCommandBuffer() was called.",
                                 FormatHandle(secondary_cb).c_str());
            }
            if (secondary_cb_state.has_inheritance) {
                const auto* rp_tile_shading_ci =
                        vku::FindStructInPNextChain<VkRenderPassTileShadingCreateInfoQCOM>(secondary_cb_state.inheritance_info.pNext);
                if (rp_tile_shading_ci &&
                    (rp_tile_shading_ci->tileApronSize.width != 0 || rp_tile_shading_ci->tileApronSize.height != 0)) {
                    const LogObjectList objlist(commandBuffer, secondary_cb);
                    skip |= LogError("VUID-vkCmdExecuteCommands-tileApronSize-10625", objlist, secondary_cb_loc,
                                     "has been recorded with VkRenderPassTileShadingCreateInfoQCOM::tileApronSize "
                                     "(%s) for non-render-pass scenario.",
                                     string_VkExtent2D(rp_tile_shading_ci->tileApronSize).c_str());
                }
            }
        } else if (rp_state) {
            const vvl::RenderPass* secondary_rp_state = secondary_cb_state.active_render_pass.get();
            if (secondary_rp_state) {
                if (cb_state.has_render_pass_instance && rp_state->UsesDynamicRendering() &&
                    secondary_rp_state->UsesDynamicRendering()) {
                    skip |= ValidateCmdExecuteCommandsDynamicRenderingSecondary(cb_state, secondary_cb_state, *secondary_rp_state,
                                                                                secondary_cb_loc);
                }
            }

            if (secondary_cb_state.has_inheritance) {
                skip |= ValidateCmdExecuteCommandsRenderPassInheritance(
                    cb_state, *rp_state, secondary_sub_state, *secondary_cb_state.inheritance_info.ptr(), secondary_cb_loc);

                if (rp_state->use_dynamic_rendering && secondary_rp_state && secondary_rp_state->use_dynamic_rendering_inherited) {
                    skip |= ValidateCmdExecuteCommandsDynamicRenderingInherited(cb_sub_state, *rp_state, secondary_cb_state,
                                                                                *secondary_rp_state, secondary_cb_loc);
                }
            }

            skip |= ValidateSecondaryCommandBufferCustomResolve(cb_sub_state, secondary_sub_state, *rp_state, secondary_cb_loc);
        }

        if (!(secondary_cb_state.begin_info_flags & VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT)) {
            if (secondary_cb_state.InUse()) {
                const LogObjectList objlist(commandBuffer, secondary_cb);
                skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-00091", objlist, secondary_cb_loc,
                                 "(%s) is pending and can't execute again because it was not recorded with "
                                 "VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT.%s",
                                 FormatHandle(secondary_cb).c_str(),
                                 device_state->dispatch_device_->is_device_lost
                                     ? "\n(a VK_ERROR_DEVICE_LOST has occurred, the command buffer must be freed)"
                                     : "");
            }
            // We use an const_cast, because one cannot query a container keyed on a non-const pointer using a const pointer
            if (cb_state.linked_command_buffers.count(const_cast<vvl::CommandBuffer*>(&secondary_cb_state))) {
                const LogObjectList objlist(commandBuffer, secondary_cb);
                skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-00092", objlist, secondary_cb_loc,
                                 "%s was recorded without VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT "
                                 "set, but was previously executed in %s",
                                 FormatHandle(secondary_cb).c_str(), FormatHandle(commandBuffer).c_str());
            }

            auto it = duplicate_secondary_cb.find(secondary_cb);
            if (it == duplicate_secondary_cb.end()) {
                duplicate_secondary_cb[secondary_cb] = i;
            } else {
                const LogObjectList objlist(commandBuffer, secondary_cb);
                skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-00093", objlist, secondary_cb_loc,
                                 "%s was not recorded with VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT but was already used in "
                                 "pCommandBuffers[%" PRIu32 "].",
                                 FormatHandle(secondary_cb).c_str(), it->second);
            }
        }

        // Validate dynamic rendering suspended state
        if (suspended_render_pass_instance) {
            if (HasActionOrSyncCommandBeforeBeginRendering(secondary_cb_state.first_action_or_sync_command)) {
                const LogObjectList objlist(commandBuffer, secondary_cb);
                std::ostringstream ss;
                ss << "records " << String(secondary_cb_state.first_action_or_sync_command)
                   << ", but the render pass instance suspended by ";
                if (suspend_source_index == vvl::kNoIndex32) {
                    ss << "commandBuffer";
                } else {
                    ss << "pCommandBuffers[" << suspend_source_index << "]";
                }
                ss << " has not been resumed yet.";
                skip |=
                    LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-06021", objlist, secondary_cb_loc, "%s", ss.str().c_str());
            }
            if (secondary_cb_state.has_render_pass_instance && !secondary_cb_state.resumes_render_pass_instance) {
                const LogObjectList objlist(commandBuffer, secondary_cb);
                std::ostringstream ss;
                ss << "starts a render pass instance that does not resume the render pass instance suspended by ";
                if (suspend_source_index == vvl::kNoIndex32) {
                    ss << "commandBuffer";
                } else {
                    ss << "pCommandBuffers[" << suspend_source_index << "]";
                }
                skip |=
                    LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-06022", objlist, secondary_cb_loc, "%s", ss.str().c_str());
            }
        }
        if (secondary_cb_state.last_suspend_state != vvl::CommandBuffer::SuspendState::Empty) {
            suspended_render_pass_instance = (secondary_cb_state.last_suspend_state == vvl::CommandBuffer::SuspendState::Suspended);
            suspend_source_index = i;
        }
        if (secondary_cb_state.first_rendering_info.has_value() && last_rendering_info) {
            const LogObjectList objlist(commandBuffer, secondary_cb);
            const VkRenderingInfo& rendering_info = *secondary_cb_state.first_rendering_info.value().ptr();
            // TODO: VUID is being discussed https://gitlab.khronos.org/vulkan/vulkan/-/issues/4554
            skip |= ValidateSuspendResumeMismatch("UNASSIGNED-RenderingInfo-SuspendResume-Mismatch", objlist, rendering_info,
                                                  *last_rendering_info, secondary_cb_state.first_rendering_info_loc->Get());
        }
        if (secondary_cb_state.last_rendering_info.has_value()) {
            last_rendering_info = secondary_cb_state.last_rendering_info.value().ptr();
        }

        const char* cb_state_vuid = "VUID-vkCmdExecuteCommands-pCommandBuffers-00089";
        skip |= ValidateCommandBufferState(secondary_cb_state, secondary_cb_loc, 0, cb_state_vuid);
        skip |= ValidateSecondaryCommandBufferDescriptorHeapInheritance(cb_state, secondary_cb_state, secondary_cb_loc);
        skip |= ValidateSecondaryCommandBufferState(cb_state, secondary_sub_state, secondary_cb_loc);
        skip |= ValidateSecondaryCommandBufferQuery(cb_state, secondary_cb_state, secondary_cb_loc);
        const bool has_next_secondary = i + 1 < commandBuffersCount;
        skip |= ValidateSecondaryCommandBufferLayout(cb_state, secondary_cb_state, secondary_cb_loc, local_layout_maps,
                                                     has_next_secondary);
        skip |= ValidateSecondaryCommandBufferWaitEvents(secondary_sub_state, secondary_cb_loc, local_signal_states);
    }

    return skip;
}

bool CoreChecks::ValidateCmdExecuteCommandsRenderPass(const vvl::CommandBuffer& cb_state, const vvl::RenderPass& rp_state,
                                                      const Location& loc) const {
    bool skip = false;
    if (!rp_state.UsesDynamicRendering() && cb_state.IsPrimary()) {
        // check if first subpass
        if (cb_state.active_subpass_contents != VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS &&
            cb_state.active_subpass_contents != VK_SUBPASS_CONTENTS_INLINE_AND_SECONDARY_COMMAND_BUFFERS_KHR) {
            if (cb_state.GetActiveSubpass() == 0) {
                const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
                skip |= LogError("VUID-vkCmdExecuteCommands-contents-09680", objlist, loc,
                                 "contents of the vkCmdBeginRenderPass() call was %s but must be "
                                 "VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS or "
                                 "VK_SUBPASS_CONTENTS_INLINE_AND_SECONDARY_COMMAND_BUFFERS_KHR "
                                 "when calling vkCmdExecuteCommands() within the first subpass.",
                                 string_VkSubpassContents(cb_state.active_subpass_contents));
            } else {
                const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
                skip |= LogError("VUID-vkCmdExecuteCommands-None-09681", objlist, loc,
                                 "contents of the last vkCmdNextSubpass() call was %s but must be "
                                 "VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS or "
                                 "VK_SUBPASS_CONTENTS_INLINE_AND_SECONDARY_COMMAND_BUFFERS_KHR "
                                 "when calling vkCmdExecuteCommands() within a non-first subpass (currently subpass %" PRIu32 ").",
                                 string_VkSubpassContents(cb_state.active_subpass_contents), cb_state.GetActiveSubpass());
            }
        }
    }

    if (cb_state.has_render_pass_instance && rp_state.UsesDynamicRendering()) {
        const VkRenderingFlags flags = rp_state.GetRenderingFlags();
        if ((flags & VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT) == 0) {
            const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
            skip |=
                LogError("VUID-vkCmdExecuteCommands-flags-06024", objlist, loc,
                         "%s::flags must include "
                         "VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT when calling vkCmdExecuteCommands() within a "
                         "render pass instance begun with vkCmdBeginRendering().",
                         rp_state.use_dynamic_rendering_inherited ? "VkCommandBufferInheritanceRenderingInfo" : "VkRenderingInfo");
        }
    }
    return skip;
}

bool CoreChecks::ValidateCmdExecuteCommandsDynamicRenderingSecondary(const vvl::CommandBuffer& cb_state,
                                                                     const vvl::CommandBuffer& secondary_cb_state,
                                                                     const vvl::RenderPass& secondary_rp_state,
                                                                     const Location& secondary_cb_loc) const {
    bool skip = false;
    const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle(), secondary_rp_state.Handle());
    if (const auto* location_info =
            vku::FindStructInPNextChain<VkRenderingAttachmentLocationInfo>(secondary_cb_state.inheritance_info.pNext)) {
        skip |= ValidateRenderingAttachmentLocations(*location_info, objlist, secondary_cb_loc.dot(Field::pNext));

        const bool cmd_set = cb_state.rendering_attachments.set_color_locations;
        if (location_info->colorAttachmentCount != cb_state.rendering_attachments.color_locations.size()) {
            skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-09504", objlist, secondary_cb_loc,
                             "was recorded with VkRenderingAttachmentLocationInfo::colorAttachmentCount (%" PRIu32
                             ") which does not match the primary command buffer ("
                             "%" PRIu32 ") %s.",
                             location_info->colorAttachmentCount, uint32_t(cb_state.rendering_attachments.color_locations.size()),
                             cmd_set ? "explicitly set by vkCmdSetRenderingAttachmentLocationsKHR"
                                     : "the implicit value because vkCmdSetRenderingAttachmentLocationsKHR was not recorded in the "
                                       "current renderpass");
        } else if (location_info->pColorAttachmentLocations) {
            for (uint32_t idx = 0; idx < location_info->colorAttachmentCount; idx++) {
                if (location_info->pColorAttachmentLocations[idx] != cb_state.rendering_attachments.color_locations[idx]) {
                    skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-09504", objlist, secondary_cb_loc,
                                     "was recorded with VkRenderingAttachmentLocationInfo::pColorAttachmentLocations[%" PRIu32
                                     "] (%s) which does not match the primary command buffer (%s) %s.",
                                     idx, string_Attachment(location_info->pColorAttachmentLocations[idx]).c_str(),
                                     string_Attachment(cb_state.rendering_attachments.color_locations[idx]).c_str(),
                                     cmd_set ? "explicitly set by vkCmdSetRenderingAttachmentLocationsKHR"
                                             : "the implicit value because vkCmdSetRenderingAttachmentLocationsKHR was not "
                                               "recorded in the current renderpass");
                }
            }
        }
    }

    if (const auto* index_info =
            vku::FindStructInPNextChain<VkRenderingInputAttachmentIndexInfo>(secondary_cb_state.inheritance_info.pNext)) {
        skip |= ValidateRenderingInputAttachmentIndices(*index_info, objlist, secondary_cb_loc.dot(Field::pNext));

        const bool cmd_set = cb_state.rendering_attachments.set_color_indexes;
        if (index_info->colorAttachmentCount != cb_state.rendering_attachments.color_indexes.size()) {
            skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-09505", objlist, secondary_cb_loc,
                             "was recorded with VkRenderingInputAttachmentIndexInfo::colorAttachmentCount (%" PRIu32
                             ") which does not match the primary command buffer ("
                             "%" PRIu32 ") %s.",
                             index_info->colorAttachmentCount, uint32_t(cb_state.rendering_attachments.color_indexes.size()),
                             cmd_set ? "explicitly set by vkCmdSetRenderingInputAttachmentIndicesKHR"
                                     : "the implicit value because vkCmdSetRenderingInputAttachmentIndicesKHR was not recorded in "
                                       "the current renderpass");
        } else if (index_info->pColorAttachmentInputIndices) {
            for (uint32_t idx = 0; idx < index_info->colorAttachmentCount; idx++) {
                if (index_info->pColorAttachmentInputIndices[idx] != cb_state.rendering_attachments.color_indexes[idx]) {
                    skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-09505", objlist, secondary_cb_loc,
                                     "was recorded with VkRenderingInputAttachmentIndexInfo::pColorAttachmentInputIndices[%" PRIu32
                                     "] (%s) which does not match the primary command "
                                     "buffer (%s) %s.",
                                     idx, string_Attachment(index_info->pColorAttachmentInputIndices[idx]).c_str(),
                                     string_Attachment(cb_state.rendering_attachments.color_indexes[idx]).c_str(),
                                     cmd_set ? "explicitly set by vkCmdSetRenderingInputAttachmentIndicesKHR"
                                             : "the implicit value because vkCmdSetRenderingInputAttachmentIndicesKHR was not "
                                               "recorded in the current renderpass");
                }
            }
        }

        if (!EqualValuesOrBothNull(cb_state.rendering_attachments.depth_index, index_info->pDepthInputAttachmentIndex)) {
            skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-09505", objlist, secondary_cb_loc,
                             "was recorded with VkRenderingInputAttachmentIndexInfo::pDepthInputAttachmentIndex (%s) which does "
                             "not match the primary command buffer (%s) %s.",
                             string_AttachmentPointer(index_info->pDepthInputAttachmentIndex).c_str(),
                             string_AttachmentPointer(cb_state.rendering_attachments.depth_index).c_str(),
                             cmd_set ? "explicitly set by vkCmdSetRenderingInputAttachmentIndicesKHR"
                                     : "the implicit value because vkCmdSetRenderingInputAttachmentIndicesKHR was not recorded in "
                                       "the current renderpass");
        }

        if (!EqualValuesOrBothNull(cb_state.rendering_attachments.stencil_index, index_info->pStencilInputAttachmentIndex)) {
            skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-09505", objlist, secondary_cb_loc,
                             "was recorded with VkRenderingInputAttachmentIndexInfo::pStencilInputAttachmentIndex (%s) which does "
                             "not match the primary command buffer (%s) %s.",
                             string_AttachmentPointer(index_info->pStencilInputAttachmentIndex).c_str(),
                             string_AttachmentPointer(cb_state.rendering_attachments.stencil_index).c_str(),
                             cmd_set ? "explicitly set by vkCmdSetRenderingInputAttachmentIndicesKHR"
                                     : "the implicit value because vkCmdSetRenderingInputAttachmentIndicesKHR was not recorded in "
                                       "the current renderpass");
        }
    }
    return skip;
}

bool CoreChecks::ValidateCmdExecuteCommandsRenderPassInheritance(const vvl::CommandBuffer& cb_state,
                                                                 const vvl::RenderPass& rp_state,
                                                                 const core::CommandBufferSubState& secondary_sub_state,
                                                                 const VkCommandBufferInheritanceInfo& inheritance_info,
                                                                 const Location& secondary_cb_loc) const {
    bool skip = false;
    bool is_dynamic_rendering = rp_state.UsesDynamicRendering();

    const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle(), rp_state.Handle());

    if (!(secondary_sub_state.base.begin_info_flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT)) {
        skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-00096", objlist, secondary_cb_loc,
                         "(%s) is executed within a %s "
                         "instance scope, but the Secondary Command Buffer was not recorded with "
                         "VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT set in VkCommandBufferBeginInfo::flags when "
                         "the vkBeginCommandBuffer() was called.",
                         FormatHandle(secondary_sub_state.Handle()).c_str(), FormatHandle(rp_state.Handle()).c_str());
    } else {
        if (!is_dynamic_rendering) {
            // Make sure render pass is compatible with parent command buffer pass if secondary command buffer has
            // "render pass continue" usage flag
            auto inherit_rp_state = Get<vvl::RenderPass>(inheritance_info.renderPass);
            if (inherit_rp_state && (rp_state.VkHandle() != inherit_rp_state->VkHandle())) {
                skip |= ValidateRenderPassCompatibility(cb_state.Handle(), rp_state, inherit_rp_state->Handle(),
                                                        *inherit_rp_state.get(), secondary_cb_loc);
            }
            //  If framebuffer for secondary CB is not NULL, then it must match active FB from primaryCB
            skip |= ValidateInheritanceInfoFramebuffer(cb_state, secondary_sub_state, inheritance_info, secondary_cb_loc);
        }
        // Inherit primary's activeFramebuffer, or null if using dynamic rendering,
        // and while running validate functions
        for (auto& function : secondary_sub_state.cmd_execute_commands_functions) {
            skip |= function(secondary_sub_state.base, &cb_state, cb_state.active_framebuffer.get());
        }
    }

    if (!is_dynamic_rendering && (cb_state.GetActiveSubpass() != inheritance_info.subpass)) {
        skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-06019", objlist, secondary_cb_loc,
                         "(%s) is executed within a %s "
                         "instance scope begun by vkCmdBeginRenderPass(), but "
                         "VkCommandBufferInheritanceInfo::subpass (%" PRIu32
                         ") does not "
                         "match the current subpass (%" PRIu32 ").",
                         FormatHandle(secondary_sub_state.Handle()).c_str(), FormatHandle(rp_state.Handle()).c_str(),
                         inheritance_info.subpass, cb_state.GetActiveSubpass());
    } else if (is_dynamic_rendering) {
        if (inheritance_info.renderPass != VK_NULL_HANDLE) {
            skip |= LogError("VUID-vkCmdExecuteCommands-pBeginInfo-06025", objlist, secondary_cb_loc,
                             "(%s) is executed within a dynamic renderpass instance scope begun "
                             "by vkCmdBeginRendering(), but "
                             "VkCommandBufferInheritanceInfo::pInheritanceInfo::renderPass is not VK_NULL_HANDLE.",
                             FormatHandle(secondary_sub_state.Handle()).c_str());
        }
    }

    skip |= ValidateCmdExecuteCommandsRenderPassInheritanceCustomResolve(objlist, rp_state, secondary_sub_state, inheritance_info,
                                                                         secondary_cb_loc);
    skip |= ValidateCmdExecuteCommandsRenderPassInheritanceTileShading(cb_state, rp_state, secondary_sub_state, inheritance_info,
                                                                       secondary_cb_loc);

    return skip;
}

bool CoreChecks::ValidateCmdExecuteCommandsRenderPassInheritanceCustomResolve(
    const LogObjectList& objlist, const vvl::RenderPass& rp_state, const core::CommandBufferSubState& secondary_sub_state,
    const VkCommandBufferInheritanceInfo& inheritance_info, const Location& secondary_cb_loc) const {
    bool skip = false;

    const bool rp_has_custom_resolve = (rp_state.GetRenderingFlags() & VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT) != 0;
    if (!rp_has_custom_resolve || !secondary_sub_state.custom_resolve.inherited_struct) {
        return skip;
    }

    const auto rendering_info = rp_state.dynamic_rendering_begin_rendering_info;
    if (const auto inheritance_cr_info = vku::FindStructInPNextChain<VkCustomResolveCreateInfoEXT>(inheritance_info.pNext)) {
        if (rendering_info.colorAttachmentCount != inheritance_cr_info->colorAttachmentCount) {
            skip |= LogError(
                "VUID-vkCmdExecuteCommands-colorAttachmentCount-11532", objlist, secondary_cb_loc,
                "(%s) is executed within a dynamic renderpass instance with VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT, but "
                "VkRenderingInfo::colorAttachmentCount (%" PRIu32
                ") which doesn't match the pInheritanceInfo->pNext<VkCustomResolveCreateInfoEXT>::colorAttachmentCount (%" PRIu32
                ")",
                FormatHandle(secondary_sub_state.Handle()).c_str(), rendering_info.colorAttachmentCount,
                inheritance_cr_info->colorAttachmentCount);
        } else if (rendering_info.colorAttachmentCount > 0) {
            for (uint32_t i = 0; i < rendering_info.colorAttachmentCount; i++) {
                const VkImageView resolve_image_view = rendering_info.pColorAttachments[i].resolveImageView;
                if (resolve_image_view != VK_NULL_HANDLE) {
                    auto resolve_image_view_state = Get<vvl::ImageView>(resolve_image_view);
                    ASSERT_AND_RETURN_SKIP(resolve_image_view_state);
                    if (inheritance_cr_info->pColorAttachmentFormats[i] != resolve_image_view_state->create_info.format) {
                        skip |= LogError(
                            "VUID-vkCmdExecuteCommands-resolveImageView-11533", objlist, secondary_cb_loc,
                            "(%s) is executed within a dynamic renderpass instance with VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT, "
                            "but VkRenderingInfo::pColorAttachments[%" PRIu32
                            "]->resolveImageView (%s) created with %s doesn't match the "
                            "pInheritanceInfo->pNext<VkCustomResolveCreateInfoEXT>::pColorAttachmentFormats[%" PRIu32 "] (%s)",
                            FormatHandle(secondary_sub_state.Handle()).c_str(), i,
                            FormatHandle(resolve_image_view_state->Handle()).c_str(),
                            string_VkFormat(resolve_image_view_state->create_info.format), i,
                            string_VkFormat(inheritance_cr_info->pColorAttachmentFormats[i]));
                    }
                } else if (inheritance_cr_info->pColorAttachmentFormats[i] != VK_FORMAT_UNDEFINED) {
                    skip |=
                        LogError("VUID-vkCmdExecuteCommands-resolveImageView-11534", objlist, secondary_cb_loc,
                                 "(%s) is executed within a dynamic renderpass instance with VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT, "
                                 "but VkRenderingInfo::pColorAttachments[%" PRIu32
                                 "]->resolveImageView is VK_NULL_HANDLE and the "
                                 "pInheritanceInfo->pNext<VkCustomResolveCreateInfoEXT>::pColorAttachmentFormats[%" PRIu32
                                 "] (%s) is not VK_FORMAT_UNDEFINED",
                                 FormatHandle(secondary_sub_state.Handle()).c_str(), i, i,
                                 string_VkFormat(inheritance_cr_info->pColorAttachmentFormats[i]));
                }
            }
        }

        if (rendering_info.pDepthAttachment) {
            VkImageView resolve_image_view = rendering_info.pDepthAttachment->resolveImageView;
            if (resolve_image_view != VK_NULL_HANDLE) {
                auto resolve_image_view_state = Get<vvl::ImageView>(resolve_image_view);
                ASSERT_AND_RETURN_SKIP(resolve_image_view_state);
                if (inheritance_cr_info->depthAttachmentFormat != resolve_image_view_state->create_info.format) {
                    skip |=
                        LogError("VUID-vkCmdExecuteCommands-pDepthAttachment-11535", objlist, secondary_cb_loc,
                                 "(%s) is executed within a dynamic renderpass instance with VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT, "
                                 "but VkRenderingInfo::pDepthAttachment->resolveImageView (%s) created with %s doesn't match the "
                                 "pInheritanceInfo->pNext<VkCustomResolveCreateInfoEXT>::depthAttachmentFormat (%s)",
                                 FormatHandle(secondary_sub_state.Handle()).c_str(), FormatHandle(resolve_image_view).c_str(),
                                 string_VkFormat(resolve_image_view_state->create_info.format),
                                 string_VkFormat(inheritance_cr_info->depthAttachmentFormat));
                }
            } else {
                if (inheritance_cr_info->depthAttachmentFormat != VK_FORMAT_UNDEFINED) {
                    skip |=
                        LogError("VUID-vkCmdExecuteCommands-pDepthAttachment-11537", objlist, secondary_cb_loc,
                                 "(%s) is executed within a dynamic renderpass instance with VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT, "
                                 "but VkRenderingInfo::pDepthAttachment->resolveImageView is VK_NULL_HANDLE and the "
                                 "pInheritanceInfo->pNext<VkCustomResolveCreateInfoEXT>::depthAttachmentFormat (%s) is not "
                                 "VK_FORMAT_UNDEFINED",
                                 FormatHandle(secondary_sub_state.Handle()).c_str(),
                                 string_VkFormat(inheritance_cr_info->depthAttachmentFormat));
                }
            }
        }

        if (rendering_info.pStencilAttachment) {
            VkImageView resolve_image_view = rendering_info.pStencilAttachment->resolveImageView;
            if (resolve_image_view != VK_NULL_HANDLE) {
                auto resolve_image_view_state = Get<vvl::ImageView>(resolve_image_view);
                ASSERT_AND_RETURN_SKIP(resolve_image_view_state);
                if (inheritance_cr_info->stencilAttachmentFormat != resolve_image_view_state->create_info.format) {
                    skip |=
                        LogError("VUID-vkCmdExecuteCommands-pStencilAttachment-11536", objlist, secondary_cb_loc,
                                 "(%s) is executed within a dynamic renderpass instance with VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT, "
                                 "but VkRenderingInfo::pStencilAttachment->resolveImageView (%s) created with %s doesn't match the "
                                 "pInheritanceInfo->pNext<VkCustomResolveCreateInfoEXT>::stencilAttachmentFormat (%s)",
                                 FormatHandle(secondary_sub_state.Handle()).c_str(), FormatHandle(resolve_image_view).c_str(),
                                 string_VkFormat(resolve_image_view_state->create_info.format),
                                 string_VkFormat(inheritance_cr_info->stencilAttachmentFormat));
                }
            } else {
                if (inheritance_cr_info->stencilAttachmentFormat != VK_FORMAT_UNDEFINED) {
                    skip |=
                        LogError("VUID-vkCmdExecuteCommands-pStencilAttachment-11538", objlist, secondary_cb_loc,
                                 "(%s) is executed within a dynamic renderpass instance with VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT, "
                                 "but VkRenderingInfo::pStencilAttachment->resolveImageView is VK_NULL_HANDLE and the "
                                 "pInheritanceInfo->pNext<VkCustomResolveCreateInfoEXT>::stencilAttachmentFormat (%s) is not "
                                 "VK_FORMAT_UNDEFINED",
                                 FormatHandle(secondary_sub_state.Handle()).c_str(),
                                 string_VkFormat(inheritance_cr_info->stencilAttachmentFormat));
                }
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidateCmdExecuteCommandsRenderPassInheritanceTileShading(const vvl::CommandBuffer& cb_state,
                                                                            const vvl::RenderPass& rp_state,
                                                                            const core::CommandBufferSubState& secondary_sub_state,
                                                                            const VkCommandBufferInheritanceInfo& inheritance_info,
                                                                            const Location& secondary_cb_loc) const {
    bool skip = false;

    if (auto* tile_mem_bind_info = vku::FindStructInPNextChain<VkTileMemoryBindInfoQCOM>(inheritance_info.pNext)) {
        VulkanTypedHandle active_tile_memory_handle = {};
        VkDeviceSize active_tile_mem_size = 0;
        if (cb_state.bound_tile_memory) {
            active_tile_memory_handle = cb_state.bound_tile_memory->Handle();
            active_tile_mem_size = cb_state.bound_tile_memory->allocate_info.allocationSize;
        }
        if (const auto tile_mem_bind_mem = Get<vvl::DeviceMemory>(tile_mem_bind_info->memory)) {
            const VkDeviceSize tile_mem_bind_size = tile_mem_bind_mem->allocate_info.allocationSize;

            if (active_tile_mem_size != tile_mem_bind_size) {
                const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle(), rp_state.Handle(),
                                            active_tile_memory_handle, tile_mem_bind_mem->Handle());
                skip |= LogError("VUID-vkCmdExecuteCommands-memory-10724", objlist, secondary_cb_loc,
                                 "began recording with a VkTileMemoryBindInfoQCOM::memory of size (%" PRIu64
                                 ") which"
                                 " is not equal to (%" PRIu64
                                 ") from the size of memory set in the primary command buffer's"
                                 " last call to vkCmdBindTileMemoryQCOM",
                                 tile_mem_bind_size, active_tile_mem_size);
            }
        }
    }

    const auto* rp_tile_shading_ci = vku::FindStructInPNextChain<VkRenderPassTileShadingCreateInfoQCOM>(inheritance_info.pNext);
    const bool has_rp_enable_bit = (rp_tile_shading_ci) ?
                                   (rp_tile_shading_ci->flags & VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM) != 0 : false;
    const bool has_rp_per_tile_exec_bit = (rp_tile_shading_ci) ?
                                          (rp_tile_shading_ci->flags & VK_TILE_SHADING_RENDER_PASS_PER_TILE_EXECUTION_BIT_QCOM) != 0 : false;
    if (rp_state.has_tile_shading_enabled) {
        if (!has_rp_enable_bit) {
            std::stringstream conditional_ss{};
            if (rp_tile_shading_ci) {
                conditional_ss << "has been recorded with VkRenderPassTileShadingCreateInfoQCOM::flags ("
                               << string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci->flags)
                               << ") doesn't include VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM bit, ";
            } else {
                conditional_ss << "hasn't been recorded with VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM bit since "
                               << "VkCommandBufferInheritanceInfo::pNext doesn't include "
                               << "VkRenderPassTileShadingCreateInfoQCOM instance, ";
            }
            conditional_ss << "but the render pass has tile shading enabled.";
            const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle(), rp_state.Handle());
            skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-10620", objlist, secondary_cb_loc,
                             "%s", conditional_ss.str().c_str());
        }

        const auto *rp_tile_shading_ci_of_rp =
                vku::FindStructInPNextChain<VkRenderPassTileShadingCreateInfoQCOM>(rp_state.create_info.pNext);
        if (rp_tile_shading_ci &&
            (rp_tile_shading_ci_of_rp->tileApronSize.width != rp_tile_shading_ci->tileApronSize.width ||
             rp_tile_shading_ci_of_rp->tileApronSize.height != rp_tile_shading_ci->tileApronSize.height)) {
            const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle(), rp_state.Handle());
            skip |= LogError("VUID-vkCmdExecuteCommands-tileApronSize-10622", objlist, secondary_cb_loc,
                             "has been recorded with VkRenderPassTileShadingCreateInfoQCOM::tileApronSize "
                             "(%s) that isn't equal to the tileApronSize (%s) used to create the render pass.",
                             string_VkExtent2D(rp_tile_shading_ci->tileApronSize).c_str(),
                             string_VkExtent2D(rp_tile_shading_ci_of_rp->tileApronSize).c_str());
        }
    }

    if (has_rp_enable_bit && !rp_state.has_tile_shading_enabled) {
        const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle(), rp_state.Handle());
        skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-10623", objlist, secondary_cb_loc,
                         "has been recorded with VkRenderPassTileShadingCreateInfoQCOM::flags (%s) "
                         "that includes VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM bit, but "
                         "the render pass doesn't have tile shading enabled. "
                         "(Can be enabled by using VkRenderPassTileShadingCreateInfoQCOM)",
                         string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci->flags).c_str());
    }

    if (cb_state.per_tile_execution_model_enabled && !has_rp_per_tile_exec_bit) {
        std::stringstream conditional_ss{};
        if (rp_tile_shading_ci) {
            conditional_ss << "has been recorded with VkRenderPassTileShadingCreateInfoQCOM::flags ("
                           << string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci->flags)
                           << ") doesn't include VK_TILE_SHADING_RENDER_PASS_PER_TILE_EXECUTION_BIT_QCOM bit, ";
        } else {
            conditional_ss << "hasn't been recorded with VK_TILE_SHADING_RENDER_PASS_PER_TILE_EXECUTION_BIT_QCOM "
                           << "bit since VkCommandBufferInheritanceInfo::pNext doesn't include "
                           << "VkRenderPassTileShadingCreateInfoQCOM instance, ";
        }
        conditional_ss << "but the per-tile execution model is enabled in the command buffer.";
        const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle(), rp_state.Handle());
        skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-10621", objlist, secondary_cb_loc,
                         "%s", conditional_ss.str().c_str());
    } else if (!cb_state.per_tile_execution_model_enabled && has_rp_per_tile_exec_bit) {
        const LogObjectList objlist(cb_state.Handle(), secondary_sub_state.Handle(), rp_state.Handle());
        skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-10624", objlist, secondary_cb_loc,
                         "has been recorded with VkRenderPassTileShadingCreateInfoQCOM::flags (%s) that "
                         "includes VK_TILE_SHADING_RENDER_PASS_PER_TILE_EXECUTION_BIT_QCOM bit, but "
                         "the per-tile execution model isn't enabled in the command buffer. "
                         "(Can be enabled by calling vkCmdBeginPerTileExecutionQCOM)",
                         string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci->flags).c_str());
    }

    return skip;
}

bool CoreChecks::ValidateCmdExecuteCommandsDynamicRenderingInherited(const core::CommandBufferSubState& cb_sub_state,
                                                                     const vvl::RenderPass& rp_state,
                                                                     const vvl::CommandBuffer& secondary_cb_state,
                                                                     const vvl::RenderPass& secondary_rp_state,
                                                                     const Location& secondary_cb_loc) const {
    bool skip = false;

    const auto rendering_info = rp_state.dynamic_rendering_begin_rendering_info;
    const auto inheritance_rendering_info = secondary_rp_state.inheritance_rendering_info;
    if ((inheritance_rendering_info.flags &
         ~(VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT | VK_RENDERING_CONTENTS_INLINE_BIT_KHR)) !=
        (rendering_info.flags & ~(VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT | VK_RENDERING_CONTENTS_INLINE_BIT_KHR))) {
        const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
        skip |= LogError("VUID-vkCmdExecuteCommands-flags-06026", objlist, secondary_cb_loc,
                         "(%s) is executed within a dynamic renderpass instance scope begun "
                         "by vkCmdBeginRendering(), but VkCommandBufferInheritanceRenderingInfo::flags (%s) does "
                         "not match VkRenderingInfo::flags (%s)\n(this comparison is excluding "
                         "VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT or "
                         "VK_RENDERING_CONTENTS_INLINE_BIT_KHR).",
                         FormatHandle(secondary_cb_state.Handle()).c_str(),
                         string_VkRenderingFlags(inheritance_rendering_info.flags).c_str(),
                         string_VkRenderingFlags(rendering_info.flags).c_str());
    }

    if (inheritance_rendering_info.colorAttachmentCount != rendering_info.colorAttachmentCount) {
        const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
        skip |= LogError("VUID-vkCmdExecuteCommands-colorAttachmentCount-06027", objlist, secondary_cb_loc,
                         "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::colorAttachmentCount (%" PRIu32
                         ") which does not match the current render pass that called vkCmdBeginRendering with "
                         "VkRenderingInfo::colorAttachmentCount (%" PRIu32 ").",
                         FormatHandle(secondary_cb_state.Handle()).c_str(), inheritance_rendering_info.colorAttachmentCount,
                         rendering_info.colorAttachmentCount);
    }

    for (uint32_t color_i = 0,
                  count = std::min(inheritance_rendering_info.colorAttachmentCount, rendering_info.colorAttachmentCount);
         color_i < count; color_i++) {
        const VkImageView color_image_view = rendering_info.pColorAttachments[color_i].imageView;
        if (color_image_view == VK_NULL_HANDLE) {
            if (inheritance_rendering_info.pColorAttachmentFormats[color_i] != VK_FORMAT_UNDEFINED) {
                const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
                skip |= LogError("VUID-vkCmdExecuteCommands-imageView-07606", objlist, secondary_cb_loc,
                                 "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::pColorAttachmentFormats[%" PRIu32
                                 "] (%s) which does not match the current render pass that called vkCmdBeginRendering with "
                                 "VkRenderingInfo::pColorAttachments[%" PRIu32 "].imageView of VK_NULL_HANDLE.",
                                 FormatHandle(secondary_cb_state.Handle()).c_str(), color_i,
                                 string_VkFormat(inheritance_rendering_info.pColorAttachmentFormats[color_i]), color_i);
            }
        } else {
            auto image_view_state = Get<vvl::ImageView>(color_image_view);
            if (image_view_state &&
                image_view_state->create_info.format != inheritance_rendering_info.pColorAttachmentFormats[color_i]) {
                const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
                skip |= LogError("VUID-vkCmdExecuteCommands-imageView-06028", objlist, secondary_cb_loc,
                                 "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::pColorAttachmentFormats[%" PRIu32
                                 "] (%s) which does not match the current render pass that called vkCmdBeginRendering with "
                                 "VkRenderingInfo::pColorAttachments[%" PRIu32 "].imageView (%s).",
                                 FormatHandle(secondary_cb_state.Handle()).c_str(), color_i,
                                 string_VkFormat(inheritance_rendering_info.pColorAttachmentFormats[color_i]), color_i,
                                 string_VkFormat(image_view_state->create_info.format));
            }
        }
    }

    if ((rendering_info.pDepthAttachment != nullptr) && rendering_info.pDepthAttachment->imageView != VK_NULL_HANDLE) {
        auto image_view_state = Get<vvl::ImageView>(rendering_info.pDepthAttachment->imageView);

        if (image_view_state && image_view_state->create_info.format != inheritance_rendering_info.depthAttachmentFormat) {
            const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
            skip |= LogError(
                "VUID-vkCmdExecuteCommands-pDepthAttachment-06029", objlist, secondary_cb_loc,
                "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::depthAttachmentFormat (%s) which does not match "
                "the current render pass that called vkCmdBeginRendering with VkRenderingInfo::pDepthAttachment->imageView (%s).",
                FormatHandle(secondary_cb_state.Handle()).c_str(),
                string_VkFormat(inheritance_rendering_info.depthAttachmentFormat),
                string_VkFormat(image_view_state->create_info.format));
        }
    }

    if ((rendering_info.pStencilAttachment != nullptr) && rendering_info.pStencilAttachment->imageView != VK_NULL_HANDLE) {
        auto image_view_state = Get<vvl::ImageView>(rendering_info.pStencilAttachment->imageView);

        if (image_view_state && image_view_state->create_info.format != inheritance_rendering_info.stencilAttachmentFormat) {
            const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
            skip |= LogError(
                "VUID-vkCmdExecuteCommands-pStencilAttachment-06030", objlist, secondary_cb_loc,
                "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::stencilAttachmentFormat (%s) which does not match "
                "the current render pass that called vkCmdBeginRendering with VkRenderingInfo::pStencilAttachment->imageView (%s).",
                FormatHandle(secondary_cb_state.Handle()).c_str(),
                string_VkFormat(inheritance_rendering_info.stencilAttachmentFormat),
                string_VkFormat(image_view_state->create_info.format));
        }
    }

    if (rendering_info.pDepthAttachment == nullptr || rendering_info.pDepthAttachment->imageView == VK_NULL_HANDLE) {
        VkFormat format = inheritance_rendering_info.depthAttachmentFormat;
        if (format != VK_FORMAT_UNDEFINED) {
            const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
            skip |= LogError("VUID-vkCmdExecuteCommands-pDepthAttachment-06774", objlist, secondary_cb_loc,
                             "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::depthAttachmentFormat (%s) instead "
                             "of VK_FORMAT_UNDEFINED since the current render pass called vkCmdBeginRendering with "
                             "VkRenderingInfo::pDepthAttachment as NULL.",
                             FormatHandle(secondary_cb_state.Handle()).c_str(), string_VkFormat(format));
        }
    }

    if (rendering_info.pStencilAttachment == nullptr || rendering_info.pStencilAttachment->imageView == VK_NULL_HANDLE) {
        VkFormat format = inheritance_rendering_info.stencilAttachmentFormat;
        if (format != VK_FORMAT_UNDEFINED) {
            const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
            skip |= LogError("VUID-vkCmdExecuteCommands-pStencilAttachment-06775", objlist, secondary_cb_loc,
                             "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::stencilAttachmentFormat (%s) instead "
                             "of VK_FORMAT_UNDEFINED since the current render pass called vkCmdBeginRendering with "
                             "VkRenderingInfo::pStencilAttachment as NULL.",
                             FormatHandle(secondary_cb_state.Handle()).c_str(), string_VkFormat(format));
        }
    }

    if (rendering_info.viewMask != inheritance_rendering_info.viewMask) {
        const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
        skip |= LogError("VUID-vkCmdExecuteCommands-viewMask-06031", objlist, secondary_cb_loc,
                         "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::viewMask (0x%" PRIx32
                         ") which does not match the current render pass called vkCmdBeginRendering with "
                         "VkRenderingInfo::viewMask (0x%" PRIx32 ").",
                         FormatHandle(secondary_cb_state.Handle()).c_str(), inheritance_rendering_info.viewMask,
                         rendering_info.viewMask);
    }

    // VkAttachmentSampleCountInfoAMD == VkAttachmentSampleCountInfoNV
    if (const auto amd_sample_count =
            vku::FindStructInPNextChain<VkAttachmentSampleCountInfoAMD>(inheritance_rendering_info.pNext)) {
        for (uint32_t index = 0; index < rendering_info.colorAttachmentCount; index++) {
            const VkImageView color_image_view = rendering_info.pColorAttachments[index].imageView;
            if (color_image_view == VK_NULL_HANDLE) {
                continue;
            }
            auto image_view_state = Get<vvl::ImageView>(color_image_view);
            if (image_view_state && image_view_state->samples != amd_sample_count->pColorAttachmentSamples[index]) {
                const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
                skip |= LogError(
                    "VUID-vkCmdExecuteCommands-pNext-06032", objlist, secondary_cb_loc,
                    "(%s) is executed within a dynamic renderpass instance "
                    "scope begun by vkCmdBeginRenderingKHR(), but "
                    "VkAttachmentSampleCountInfo(AMD/NV)::pColorAttachmentSamples[%" PRIu32
                    "] (%s) does not match the sample count of the imageView in VkRenderingInfo::pColorAttachments[%" PRIu32
                    "] (%s).",
                    FormatHandle(secondary_cb_state.Handle()).c_str(), index,
                    string_VkSampleCountFlagBits(amd_sample_count->pColorAttachmentSamples[index]), index,
                    string_VkSampleCountFlagBits(image_view_state->samples));
            }
        }

        if ((rendering_info.pDepthAttachment != nullptr) && rendering_info.pDepthAttachment->imageView != VK_NULL_HANDLE) {
            auto image_view_state = Get<vvl::ImageView>(rendering_info.pDepthAttachment->imageView);

            if (image_view_state && image_view_state->samples != amd_sample_count->depthStencilAttachmentSamples) {
                const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
                skip |= LogError("VUID-vkCmdExecuteCommands-pNext-06033", objlist, secondary_cb_loc,
                                 "(%s) is executed within a dynamic renderpass instance "
                                 "scope begun by vkCmdBeginRenderingKHR(), but "
                                 "VkAttachmentSampleCountInfo(AMD/NV)::depthStencilAttachmentSamples (%s) does "
                                 "not match the sample count of the imageView in VkRenderingInfo::pDepthAttachment (%s).",
                                 FormatHandle(secondary_cb_state.Handle()).c_str(),
                                 string_VkSampleCountFlagBits(amd_sample_count->depthStencilAttachmentSamples),
                                 string_VkSampleCountFlagBits(image_view_state->samples));
            }
        }

        if ((rendering_info.pStencilAttachment != nullptr) && rendering_info.pStencilAttachment->imageView != VK_NULL_HANDLE) {
            auto image_view_state = Get<vvl::ImageView>(rendering_info.pStencilAttachment->imageView);

            if (image_view_state && image_view_state->samples != amd_sample_count->depthStencilAttachmentSamples) {
                const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
                skip |= LogError("VUID-vkCmdExecuteCommands-pNext-06034", objlist, secondary_cb_loc,
                                 "(%s) is executed within a dynamic renderpass instance "
                                 "scope begun "
                                 "by vkCmdBeginRenderingKHR(), but "
                                 "VkAttachmentSampleCountInfo(AMD/NV)::depthStencilAttachmentSamples (%s) does "
                                 "not match the sample count of the imageView in VkRenderingInfo::pStencilAttachment (%s).",
                                 FormatHandle(secondary_cb_state.Handle()).c_str(),
                                 string_VkSampleCountFlagBits(amd_sample_count->depthStencilAttachmentSamples),
                                 string_VkSampleCountFlagBits(image_view_state->samples));
            }
        }
    } else if (!cb_sub_state.custom_resolve.started) {
        for (uint32_t index = 0; index < rendering_info.colorAttachmentCount; index++) {
            const VkImageView color_image_view = rendering_info.pColorAttachments[index].imageView;
            if (color_image_view == VK_NULL_HANDLE) {
                continue;
            }
            auto image_view_state = Get<vvl::ImageView>(color_image_view);

            if (image_view_state && image_view_state->samples != inheritance_rendering_info.rasterizationSamples) {
                const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle(),
                                            color_image_view);
                skip |= LogError(
                    "VUID-vkCmdExecuteCommands-pNext-06035", objlist, secondary_cb_loc,
                    "(%s) is executed within a dynamic renderpass instance "
                    "scope begun by vkCmdBeginRenderingKHR(), but the sample count at VkRenderingInfo::pColorAttachments[%" PRIu32
                    "] (%s) does not match VkCommandBufferInheritanceRenderingInfo::rasterizationSamples (%s).",
                    FormatHandle(secondary_cb_state.Handle()).c_str(), index,
                    string_VkSampleCountFlagBits(image_view_state->samples),
                    string_VkSampleCountFlagBits(inheritance_rendering_info.rasterizationSamples));
            }
        }

        if ((rendering_info.pDepthAttachment != nullptr) && rendering_info.pDepthAttachment->imageView != VK_NULL_HANDLE) {
            auto image_view_state = Get<vvl::ImageView>(rendering_info.pDepthAttachment->imageView);

            if (image_view_state && image_view_state->samples != inheritance_rendering_info.rasterizationSamples) {
                const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle(),
                                            rendering_info.pDepthAttachment->imageView);
                skip |= LogError(
                    "VUID-vkCmdExecuteCommands-pNext-06036", objlist, secondary_cb_loc,
                    "(%s) is executed within a dynamic renderpass "
                    "instance scope begun by vkCmdBeginRenderingKHR(), but the sample count at VkRenderingInfo::pDepthAttachment "
                    "(%s) does not match VkCommandBufferInheritanceRenderingInfo::rasterizationSamples (%s).",
                    FormatHandle(secondary_cb_state.Handle()).c_str(), string_VkSampleCountFlagBits(image_view_state->samples),
                    string_VkSampleCountFlagBits(inheritance_rendering_info.rasterizationSamples));
            }
        }

        if ((rendering_info.pStencilAttachment != nullptr) && rendering_info.pStencilAttachment->imageView != VK_NULL_HANDLE) {
            auto image_view_state = Get<vvl::ImageView>(rendering_info.pStencilAttachment->imageView);

            if (image_view_state && image_view_state->samples != inheritance_rendering_info.rasterizationSamples) {
                const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle(),
                                            rendering_info.pStencilAttachment->imageView);
                skip |= LogError(
                    "VUID-vkCmdExecuteCommands-pNext-06037", objlist, secondary_cb_loc,
                    "(%s) is executed within a dynamic renderpass "
                    "instance scope begun by vkCmdBeginRenderingKHR(), but the sample count at VkRenderingInfo::pStencilAttachment "
                    "(%s) does not match VkCommandBufferInheritanceRenderingInfo::rasterizationSamples (%s).",
                    FormatHandle(secondary_cb_state.Handle()).c_str(), string_VkSampleCountFlagBits(image_view_state->samples),
                    string_VkSampleCountFlagBits(inheritance_rendering_info.rasterizationSamples));
            }
        }
    }

    if (cb_sub_state.custom_resolve.started) {
        for (uint32_t i = 0; i < rendering_info.colorAttachmentCount; i++) {
            const VkImageView resolve_image_view = rendering_info.pColorAttachments[i].resolveImageView;
            if (resolve_image_view != VK_NULL_HANDLE) {
                auto resolve_image_view_state = Get<vvl::ImageView>(resolve_image_view);
                ASSERT_AND_RETURN_SKIP(resolve_image_view_state);
                if (inheritance_rendering_info.rasterizationSamples != resolve_image_view_state->image_state->GetSamples()) {
                    const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle());
                    skip |= LogError("VUID-vkCmdExecuteCommands-resolveImageView-11526", objlist, secondary_cb_loc,
                                     "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::rasterizationSamples (%s) "
                                     "which does not match VkRenderingInfo::pColorAttachments[%" PRIu32
                                     "].resolveImageView (%s created with %s) created with %s.",
                                     FormatHandle(secondary_cb_state.Handle()).c_str(),
                                     string_VkSampleCountFlagBits(inheritance_rendering_info.rasterizationSamples), i,
                                     FormatHandle(resolve_image_view).c_str(),
                                     FormatHandle(resolve_image_view_state->image_state->Handle()).c_str(),
                                     string_VkSampleCountFlagBits(resolve_image_view_state->image_state->GetSamples()));
                }
            }
        }
        if (rendering_info.pDepthAttachment) {
            VkImageView resolve_image_view = rendering_info.pDepthAttachment->resolveImageView;
            if (resolve_image_view != VK_NULL_HANDLE) {
                auto resolve_image_view_state = Get<vvl::ImageView>(resolve_image_view);
                ASSERT_AND_RETURN_SKIP(resolve_image_view_state);
                if (inheritance_rendering_info.rasterizationSamples != resolve_image_view_state->image_state->GetSamples()) {
                    const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle());
                    skip |= LogError(
                        "VUID-vkCmdExecuteCommands-pDepthAttachment-11527", objlist, secondary_cb_loc,
                        "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::rasterizationSamples (%s) which does not "
                        "match VkRenderingInfo::pDepthAttachment->resolveImageView (%s created with %s) created with %s.",
                        FormatHandle(secondary_cb_state.Handle()).c_str(),
                        string_VkSampleCountFlagBits(inheritance_rendering_info.rasterizationSamples),
                        FormatHandle(resolve_image_view).c_str(),
                        FormatHandle(resolve_image_view_state->image_state->Handle()).c_str(),
                        string_VkSampleCountFlagBits(resolve_image_view_state->image_state->GetSamples()));
                }
            }
        }
        if (rendering_info.pStencilAttachment) {
            VkImageView resolve_image_view = rendering_info.pStencilAttachment->resolveImageView;
            if (resolve_image_view != VK_NULL_HANDLE) {
                auto resolve_image_view_state = Get<vvl::ImageView>(resolve_image_view);
                ASSERT_AND_RETURN_SKIP(resolve_image_view_state);
                if (inheritance_rendering_info.rasterizationSamples != resolve_image_view_state->image_state->GetSamples()) {
                    const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle());
                    skip |= LogError(
                        "VUID-vkCmdExecuteCommands-pStencilAttachment-11528", objlist, secondary_cb_loc,
                        "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::rasterizationSamples (%s) which does not "
                        "match VkRenderingInfo::pStencilAttachment->resolveImageView (%s created with %s) created with %s.",
                        FormatHandle(secondary_cb_state.Handle()).c_str(),
                        string_VkSampleCountFlagBits(inheritance_rendering_info.rasterizationSamples),
                        FormatHandle(resolve_image_view).c_str(),
                        FormatHandle(resolve_image_view_state->image_state->Handle()).c_str(),
                        string_VkSampleCountFlagBits(resolve_image_view_state->image_state->GetSamples()));
                }
            }
        }
    }

    // extra loop of attachments for VK_ANDROID_external_format_resolve
    if (enabled_features.externalFormatResolve) {
        for (uint32_t i = 0; i < rendering_info.colorAttachmentCount; i++) {
            if (rendering_info.pColorAttachments[i].resolveMode != VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID) {
                continue;
            }

            uint64_t resolve_external_format = 0;
            if (auto resolve_image_view_state = Get<vvl::ImageView>(rendering_info.pColorAttachments[i].resolveImageView)) {
                resolve_external_format = resolve_image_view_state->image_state->ahb_format;
            }
            const void* inheritance_pnext = secondary_cb_state.inheritance_info.pNext;
            const uint64_t inheritance_external_format = GetExternalFormat(inheritance_pnext);
            if (inheritance_external_format != resolve_external_format) {
                const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
                skip |= LogError("VUID-vkCmdExecuteCommands-pNext-09299", objlist, secondary_cb_loc,
                                 "(%s) was recorded with a VkCommandBufferInheritanceInfo pNext chain with an externalFormat of "
                                 "%" PRIu64 ", but VkRenderingInfo::pColorAttachments[%" PRIu32
                                 "] uses VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID with a resolve attachment created "
                                 "with an externalFormat of %" PRIu64 ".%s",
                                 FormatHandle(secondary_cb_state.Handle()).c_str(), inheritance_external_format, i,
                                 resolve_external_format,
                                 inheritance_external_format == 0
                                     ? "\nNo VkExternalFormatANDROID was found in the VkCommandBufferInheritanceInfo pNext chain."
                                     : "");
            }

            if (!vku::FindStructInPNextChain<VkAttachmentSampleCountInfoAMD>(inheritance_pnext) &&
                inheritance_rendering_info.rasterizationSamples != VK_SAMPLE_COUNT_1_BIT) {
                const LogObjectList objlist(cb_sub_state.Handle(), secondary_cb_state.Handle(), rp_state.Handle());
                skip |=
                    LogError("VUID-vkCmdExecuteCommands-pNext-09300", objlist, secondary_cb_loc,
                             "(%s) was recorded with VkCommandBufferInheritanceRenderingInfo::rasterizationSamples (%s), but "
                             "VkRenderingInfo::pColorAttachments[%" PRIu32
                             "] uses VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID and there is no "
                             "VkAttachmentSampleCountInfo(AMD/NV) in the VkCommandBufferInheritanceInfo pNext chain, so it must "
                             "be VK_SAMPLE_COUNT_1_BIT.",
                             FormatHandle(secondary_cb_state.Handle()).c_str(),
                             string_VkSampleCountFlagBits(inheritance_rendering_info.rasterizationSamples), i);
            }
            break;
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBeginPerTileExecutionQCOM(VkCommandBuffer commandBuffer,
                                                            const VkPerTileBeginInfoQCOM* pPerTileBeginInfo,
                                                            const ErrorObject& error_obj) const {
    bool skip = false;
    const auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    const auto rp_state = cb_state->active_render_pass;

    if (rp_state && !rp_state->has_tile_shading_enabled) {
        const LogObjectList objlist(cb_state->Handle(), rp_state->Handle());
        skip |= LogError("VUID-vkCmdBeginPerTileExecutionQCOM-None-10664", objlist, error_obj.location,
                         "current render pass doesn't have tile shading enabled. (Can be enabled by using "
                         "VkRenderPassTileShadingCreateInfoQCOM)");
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdEndPerTileExecutionQCOM(VkCommandBuffer commandBuffer,
                                                           const VkPerTileEndInfoQCOM* pPerTileEndInfo,
                                                           const ErrorObject& error_obj) const {
    bool skip = false;
    const auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    const auto rp_state = cb_state->active_render_pass;

    if (rp_state) {
        if (!cb_state->per_tile_execution_model_enabled) {
            const LogObjectList objlist(cb_state->Handle(), rp_state->Handle());
            skip |= LogError("VUID-vkCmdEndPerTileExecutionQCOM-None-10666", objlist, error_obj.location,
                             "the command buffer doesn't have the per-tile execution model enabled "
                             "in the current render pass. (Did you forget to call vkCmdBeginPerTileExecutionQCOM)");
        }

        if (!rp_state->has_tile_shading_enabled) {
            const LogObjectList objlist(cb_state->Handle(), rp_state->Handle());
            skip |= LogError("VUID-vkCmdEndPerTileExecutionQCOM-None-10667", objlist, error_obj.location,
                             "current render pass doesn't have tile shading enabled. (Can be enabled by using "
                             "VkRenderPassTileShadingCreateInfoQCOM)");
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdDebugMarkerBeginEXT(VkCommandBuffer commandBuffer, const VkDebugMarkerMarkerInfoEXT* pMarkerInfo,
                                                       const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    bool skip = ValidateCmd(*cb_state, error_obj.location);

    if (cb_state->per_tile_execution_model_enabled) {
        skip |= LogError("VUID-vkCmdDebugMarkerBeginEXT-None-10614", commandBuffer, error_obj.location,
                         "the per-tile execution model has been enabled in this command buffer. "
                         "(Don't call vkCmdBeginPerTileExecutionQCOM before vkCmdDebugMarkerBeginEXT)");
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdDebugMarkerEndEXT(VkCommandBuffer commandBuffer, const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    bool skip = ValidateCmd(*cb_state, error_obj.location);

    if (cb_state->per_tile_execution_model_enabled) {
        skip |= LogError("VUID-vkCmdDebugMarkerEndEXT-None-10615", commandBuffer, error_obj.location,
                         "the per-tile execution model has been enabled in this command buffer. "
                         "(Don't call vkCmdBeginPerTileExecutionQCOM before vkCmdDebugMarkerEndEXT)");
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdDebugMarkerInsertEXT(VkCommandBuffer commandBuffer,
                                                        const VkDebugMarkerMarkerInfoEXT* pMarkerInfo,
                                                        const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    return ValidateCmd(*cb_state, error_obj.location);
}

bool CoreChecks::PreCallValidateCmdBeginDebugUtilsLabelEXT(VkCommandBuffer commandBuffer, const VkDebugUtilsLabelEXT* pLabelInfo,
                                                           const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    return ValidateCmd(*cb_state, error_obj.location);
}

bool CoreChecks::PreCallValidateCmdInsertDebugUtilsLabelEXT(VkCommandBuffer commandBuffer, const VkDebugUtilsLabelEXT* pLabelInfo,
                                                            const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    return ValidateCmd(*cb_state, error_obj.location);
}

bool CoreChecks::PreCallValidateCmdEndDebugUtilsLabelEXT(VkCommandBuffer commandBuffer, const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);

    if (cb_state->IsPrimary() || enabled_features.nestedCommandBuffer) {
        return skip;
    }

    if (cb_state->GetLabelStackDepth() < 1) {
        skip |= LogError("VUID-vkCmdEndDebugUtilsLabelEXT-commandBuffer-01913", commandBuffer, error_obj.location,
                         "called without a corresponding vkCmdBeginDebugUtilsLabelEXT first");
    }
    return skip;
}

bool CoreChecks::ValidateCmdDrawStrideWithStruct(const vvl::CommandBuffer& cb_state, const std::string& vuid, const uint32_t stride,
                                                 Struct struct_name, const uint32_t struct_size, const Location& loc) const {
    bool skip = false;
    static const int condition_multiples = 0b0011;
    if ((stride & condition_multiples) || (stride < struct_size)) {
        skip |= LogError(vuid, cb_state.GetObjectList(VK_PIPELINE_BIND_POINT_GRAPHICS), loc.dot(Field::stride),
                         "%" PRIu32 " is invalid or less than sizeof(%s) %" PRIu32 ".", stride, String(struct_name), struct_size);
    }
    return skip;
}

bool CoreChecks::ValidateCmdDrawStrideWithBuffer(const vvl::CommandBuffer& cb_state, const std::string& vuid, const uint32_t stride,
                                                 Struct struct_name, const uint32_t struct_size, const uint32_t drawCount,
                                                 const VkDeviceSize offset, const vvl::Buffer& buffer_state,
                                                 const Location& loc) const {
    bool skip = false;
    uint64_t validation_value = uint64_t(stride) * (drawCount - 1) + offset + struct_size;
    if (validation_value > buffer_state.GetSize()) {
        LogObjectList objlist = cb_state.GetObjectList(VK_PIPELINE_BIND_POINT_GRAPHICS);
        objlist.add(buffer_state.Handle());
        skip |=
            LogError(vuid, objlist, loc,
                     "stride (%" PRIu32 ") * [drawCount (%" PRIu32 ") - 1] + offset (%" PRIu64 ") + sizeof(%s) (%" PRIu32
                     ") is %" PRIu64 ", which is greater than the buffer size (%" PRIu64 ").",
                         stride, drawCount, offset, String(struct_name), struct_size, validation_value, buffer_state.GetSize());
    }
    return skip;
}

bool CoreChecks::PreCallValidateCmdBindTransformFeedbackBuffersEXT(VkCommandBuffer commandBuffer, uint32_t firstBinding,
                                                                   uint32_t bindingCount, const VkBuffer* pBuffers,
                                                                   const VkDeviceSize* pOffsets, const VkDeviceSize* pSizes,
                                                                   const ErrorObject& error_obj) const {
    bool skip = false;

    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);

    if (cb_state->transform_feedback_active) {
        skip |= LogError("VUID-vkCmdBindTransformFeedbackBuffersEXT-None-02365", commandBuffer, error_obj.location,
                         "transform feedback is active.");
    }

    for (uint32_t i = 0; i < bindingCount; ++i) {
        const Location buffer_loc = error_obj.location.dot(Field::pBuffers, i);
        auto buffer_state = Get<vvl::Buffer>(pBuffers[i]);
        ASSERT_AND_CONTINUE(buffer_state);

        if (pOffsets[i] >= buffer_state->GetSize()) {
            const LogObjectList objlist(commandBuffer, pBuffers[i]);
            skip |= LogError("VUID-vkCmdBindTransformFeedbackBuffersEXT-pOffsets-02358", objlist,
                             error_obj.location.dot(Field::pOffsets, i),
                             "(%" PRIu64 ") is greater than or equal to the size of pBuffers[%" PRIu32 "] (%" PRIu64 ").",
                             pOffsets[i], i, buffer_state->GetSize());
        }

        if ((buffer_state->usage & VK_BUFFER_USAGE_2_TRANSFORM_FEEDBACK_BUFFER_BIT_EXT) == 0) {
            const LogObjectList objlist(commandBuffer, pBuffers[i]);
            skip |= LogError("VUID-vkCmdBindTransformFeedbackBuffersEXT-pBuffers-02360", objlist, buffer_loc,
                             "was created with %s.", string_VkBufferUsageFlags2(buffer_state->usage).c_str());
        }

        if (pSizes != nullptr && pSizes[i] != VK_WHOLE_SIZE && pOffsets[i] + pSizes[i] > buffer_state->GetSize()) {
            const LogObjectList objlist(commandBuffer, pBuffers[i]);
            skip |= LogError("VUID-vkCmdBindTransformFeedbackBuffersEXT-pOffsets-02363", objlist, error_obj.location,
                             "The sum of pOffsets[%" PRIu32 "] (%" PRIu64 ") and pSizes[%" PRIu32 "] (%" PRIu64
                             ") is greater than the size of pBuffers[%" PRIu32 "] (%" PRIu64 ").",
                             i, pOffsets[i], i, pSizes[i], i, buffer_state->GetSize());
        }

        skip |= ValidateMemoryIsBoundToBuffer(commandBuffer, *buffer_state, buffer_loc,
                                              "VUID-vkCmdBindTransformFeedbackBuffersEXT-pBuffers-02364");
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBindTransformFeedbackBuffers2EXT(VkCommandBuffer commandBuffer, uint32_t firstBinding,
                                                                    uint32_t bindingCount,
                                                                    const VkBindTransformFeedbackBuffer2InfoEXT* pBindingInfos,
                                                                    const ErrorObject& error_obj) const {
    bool skip = false;

    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);

    if (cb_state->transform_feedback_active) {
        skip |= LogError("VUID-vkCmdBindTransformFeedbackBuffers2EXT-None-02365", commandBuffer, error_obj.location,
                         "transform feedback is active.");
    }
    for (uint32_t i = 0; i < bindingCount; i++) {
        const Location info_loc = error_obj.location.dot(Field::pBindingInfos, i);
        const VkBindTransformFeedbackBuffer2InfoEXT& binding_info = pBindingInfos[i];

        skip |= ValidateDeviceAddressRange(binding_info.addressRange.address, binding_info.addressRange.size, false,
                                           info_loc.dot(Field::addressRange), LogObjectList(commandBuffer),
                                           VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_BUFFER_BIT_EXT,
                                           "VUID-vkCmdBindTransformFeedbackBuffers2EXT-addressRange-13091");

        skip |= ValidateDeviceAddressCommands(commandBuffer, binding_info.addressRange.address, binding_info.addressRange.size,
                                              binding_info.addressFlags, info_loc.dot(Field::addressRange));
    }

    return skip;
}

bool CoreChecks::ValidateCmdBeginTransformFeedback(const vvl::CommandBuffer& cb_state, const ErrorObject& error_obj) const {
    bool skip = false;
    skip |= ValidateCmd(cb_state, error_obj.location);

    const bool is_xfb_2 = error_obj.location.function == Func::vkCmdBeginTransformFeedback2EXT;
    if (cb_state.transform_feedback_active) {
        const char* vuid =
            is_xfb_2 ? "VUID-vkCmdBeginTransformFeedback2EXT-None-02367" : "VUID-vkCmdBeginTransformFeedbackEXT-None-02367";
        skip |= LogError(vuid, cb_state.VkHandle(), error_obj.location, "transform feedback is active.");
    }

    const auto* pipe = cb_state.GetLastBoundGraphics().pipeline_state;
    if (!pipe && !enabled_features.shaderObject) {
        const char* vuid =
            is_xfb_2 ? "VUID-vkCmdBeginTransformFeedback2EXT-None-06233" : "VUID-vkCmdBeginTransformFeedbackEXT-None-06233";
        skip |= LogError(vuid, cb_state.VkHandle(), error_obj.location, "No graphics pipeline has been bound yet.");
    } else if (pipe && pipe->pre_raster_state) {
        const ShaderStageState* stage_state = pipe->GetShaderStageState(pipe->pre_raster_state->last_stage);
        if (stage_state && stage_state->HasSpirv()) {
            if (!stage_state->entrypoint->execution_mode.Has(spirv::ExecutionModeSet::xfb_bit)) {
                const LogObjectList objlist(cb_state.VkHandle(), pipe->Handle());
                const char* vuid =
                    is_xfb_2 ? "VUID-vkCmdBeginTransformFeedback2EXT-None-04128" : "VUID-vkCmdBeginTransformFeedbackEXT-None-04128";
                skip |=
                    LogError(vuid, objlist, error_obj.location, "The last bound pipeline (%s) has no Xfb Execution Mode for %s.",
                             FormatHandle(pipe->Handle()).c_str(), stage_state->entrypoint->Describe().c_str());
            }
        }
    }

    if (cb_state.active_render_pass) {
        const auto& rp_ci = cb_state.active_render_pass->create_info;
        for (uint32_t i = 0; i < rp_ci.subpassCount; ++i) {
            // When a subpass uses a non-zero view mask, multiview functionality is considered to be enabled
            if (rp_ci.pSubpasses[i].viewMask > 0) {
                const char* vuid =
                    is_xfb_2 ? "VUID-vkCmdBeginTransformFeedback2EXT-None-02373" : "VUID-vkCmdBeginTransformFeedbackEXT-None-02373";
                skip |= LogError(vuid, cb_state.VkHandle(), error_obj.location, "active render pass (%s) has multiview enabled.",
                                 FormatHandle(cb_state.active_render_pass->Handle()).c_str());
                break;
            }
        }
    }

    if (cb_state.per_tile_execution_model_enabled) {
        const char* vuid =
            is_xfb_2 ? "VUID-vkCmdBeginTransformFeedback2EXT-None-10656" : "VUID-vkCmdBeginTransformFeedbackEXT-None-10656";
        skip |= LogError(vuid, cb_state.VkHandle(), error_obj.location,
                         "the per-tile execution model has been enabled in this command buffer. "
                         "(Don't call vkCmdBeginPerTileExecutionQCOM before %s)",
                         String(error_obj.location.function));
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBeginTransformFeedbackEXT(VkCommandBuffer commandBuffer, uint32_t firstCounterBuffer,
                                                             uint32_t counterBufferCount, const VkBuffer* pCounterBuffers,
                                                             const VkDeviceSize* pCounterBufferOffsets,
                                                             const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);

    skip |= ValidateCmdBeginTransformFeedback(*cb_state, error_obj);

    if ((counterBufferCount + firstCounterBuffer) > cb_state->transform_feedback_buffers_bound) {
        skip |= LogError("VUID-vkCmdBeginTransformFeedbackEXT-firstCounter-09630", commandBuffer,
                         error_obj.location.dot(Field::firstCounterBuffer),
                         "is %" PRIu32 " and counterBufferCount is %" PRIu32
                         " but vkCmdBindTransformFeedbackBuffersEXT has only bound buffers to the first %" PRIu32 " bindings.",
                         firstCounterBuffer, counterBufferCount, cb_state->transform_feedback_buffers_bound);
    }

    // pCounterBuffers and pCounterBufferOffsets are optional and may be nullptr. Additionaly, pCounterBufferOffsets must be nullptr
    // if pCounterBuffers is nullptr.
    if (pCounterBuffers == nullptr) {
        if (pCounterBufferOffsets != nullptr) {
            skip |= LogError("VUID-vkCmdBeginTransformFeedbackEXT-pCounterBuffer-02371", commandBuffer,
                             error_obj.location.dot(Field::pCounterBuffers), "is NULL but pCounterBufferOffsets (%p) is not NULL.",
                             pCounterBufferOffsets);
        }
    } else {
        for (uint32_t i = 0; i < counterBufferCount; ++i) {
            if (pCounterBuffers[i] == VK_NULL_HANDLE) {
                continue;
            }
            auto buffer_state = Get<vvl::Buffer>(pCounterBuffers[i]);
            ASSERT_AND_CONTINUE(buffer_state);

            if (pCounterBufferOffsets != nullptr && pCounterBufferOffsets[i] + 4 > buffer_state->GetSize()) {
                const LogObjectList objlist(commandBuffer, pCounterBuffers[i]);
                skip |= LogError("VUID-vkCmdBeginTransformFeedbackEXT-pCounterBufferOffsets-02370", objlist,
                                 error_obj.location.dot(Field::pCounterBuffers, i),
                                 "have a VkBuffer of size %" PRIu64
                                 " which is not large enough to hold 4 bytes at pCounterBufferOffsets[%" PRIu32 "](0x%" PRIx64 ").",
                                 buffer_state->GetSize(), i, pCounterBufferOffsets[i]);
            }

            if ((buffer_state->usage & VK_BUFFER_USAGE_2_TRANSFORM_FEEDBACK_COUNTER_BUFFER_BIT_EXT) == 0) {
                const LogObjectList objlist(commandBuffer, pCounterBuffers[i]);
                skip |= LogError(
                    "VUID-vkCmdBeginTransformFeedbackEXT-pCounterBuffers-02372", objlist,
                    error_obj.location.dot(Field::pCounterBuffers, i),
                    "was created without VK_BUFFER_USAGE_2_TRANSFORM_FEEDBACK_COUNTER_BUFFER_BIT_EXT (usage created with %s).",
                    string_VkBufferUsageFlags2(buffer_state->usage).c_str());
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBeginTransformFeedback2EXT(VkCommandBuffer commandBuffer, uint32_t firstCounterRange,
                                                              uint32_t counterRangeCount,
                                                              const VkBindTransformFeedbackBuffer2InfoEXT* pCounterInfos,
                                                              const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);

    skip |= ValidateCmdBeginTransformFeedback(*cb_state, error_obj);

    if ((counterRangeCount + firstCounterRange) > cb_state->transform_feedback_buffers_bound) {
        skip |= LogError("VUID-vkCmdBeginTransformFeedback2EXT-firstCounter-09630", commandBuffer,
                         error_obj.location.dot(Field::firstCounterRange),
                         "is %" PRIu32 " and counterBufferCount is %" PRIu32
                         " but vkCmdBindTransformFeedbackBuffersEXT has only bound buffers to the first %" PRIu32 " bindings.",
                         firstCounterRange, counterRangeCount, cb_state->transform_feedback_buffers_bound);
    }

    for (uint32_t i = 0; i < counterRangeCount; i++) {
        const Location loc = error_obj.location.dot(Field::pCounterInfos, i);
        skip |= ValidateDeviceAddressRange(pCounterInfos[i].addressRange.address, pCounterInfos[i].addressRange.size, false,
                                           loc.dot(Field::addressRange), LogObjectList(commandBuffer),
                                           VK_BUFFER_USAGE_2_TRANSFORM_FEEDBACK_COUNTER_BUFFER_BIT_EXT,
                                           "VUID-vkCmdBeginTransformFeedback2EXT-pCounterInfos-13094");
    }

    return skip;
}

bool CoreChecks::ValidateCmdEndTransformFeedback(const vvl::CommandBuffer& cb_state, const ErrorObject& error_obj) const {
    bool skip = false;
    skip |= ValidateCmd(cb_state, error_obj.location);

    const bool is_xfb_2 = error_obj.location.function == Func::vkCmdEndTransformFeedback2EXT;

    if (!cb_state.transform_feedback_active) {
        const char* vuid =
            is_xfb_2 ? "VUID-vkCmdEndTransformFeedback2EXT-None-02375" : "VUID-vkCmdEndTransformFeedbackEXT-None-02375";
        skip |= LogError(vuid, cb_state.VkHandle(), error_obj.location, "transform feedback is not active.");
    }

    if (cb_state.per_tile_execution_model_enabled) {
        const char* vuid =
            is_xfb_2 ? "VUID-vkCmdEndTransformFeedback2EXT-None-10657" : "VUID-vkCmdEndTransformFeedbackEXT-None-10657";

        skip |= LogError(vuid, cb_state.VkHandle(), error_obj.location,
                         "the per-tile execution model has been enabled in this command buffer. "
                         "(Don't call vkCmdBeginPerTileExecutionQCOM before %s)",
                         String(error_obj.location.function));
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdEndTransformFeedbackEXT(VkCommandBuffer commandBuffer, uint32_t firstCounterBuffer,
                                                           uint32_t counterBufferCount, const VkBuffer* pCounterBuffers,
                                                           const VkDeviceSize* pCounterBufferOffsets,
                                                           const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);

    skip |= ValidateCmdEndTransformFeedback(*cb_state, error_obj);

    if (pCounterBuffers) {
        for (uint32_t i = 0; i < counterBufferCount; ++i) {
            if (pCounterBuffers[i] == VK_NULL_HANDLE) {
                continue;
            }
            auto buffer_state = Get<vvl::Buffer>(pCounterBuffers[i]);
            ASSERT_AND_CONTINUE(buffer_state);

            if (pCounterBufferOffsets != nullptr && pCounterBufferOffsets[i] + 4 > buffer_state->GetSize()) {
                const LogObjectList objlist(commandBuffer, pCounterBuffers[i]);
                skip |= LogError("VUID-vkCmdEndTransformFeedbackEXT-pCounterBufferOffsets-02378", objlist,
                                 error_obj.location.dot(Field::pCounterBuffers, i),
                                 "is not large enough to hold 4 bytes at pCounterBufferOffsets[%" PRIu32 "](0x%" PRIx64 ").", i,
                                 pCounterBufferOffsets[i]);
            }

            if ((buffer_state->usage & VK_BUFFER_USAGE_2_TRANSFORM_FEEDBACK_COUNTER_BUFFER_BIT_EXT) == 0) {
                const LogObjectList objlist(commandBuffer, pCounterBuffers[i]);
                skip |= LogError("VUID-vkCmdEndTransformFeedbackEXT-pCounterBuffers-02380", objlist,
                                 error_obj.location.dot(Field::pCounterBuffers, i), "was created with %s.",
                                 string_VkBufferUsageFlags2(buffer_state->usage).c_str());
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdEndTransformFeedback2EXT(VkCommandBuffer commandBuffer, uint32_t firstCounterRange,
                                                            uint32_t counterRangeCount,
                                                            const VkBindTransformFeedbackBuffer2InfoEXT* pCounterInfos,
                                                            const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);

    skip |= ValidateCmdEndTransformFeedback(*cb_state, error_obj);

    for (uint32_t i = 0; i < counterRangeCount; ++i) {
        const Location loc = error_obj.location.dot(Field::pCounterInfos, i);
        skip |= ValidateDeviceAddressRange(pCounterInfos[i].addressRange.address, pCounterInfos[i].addressRange.size, false,
                                           loc.dot(Field::addressRange), LogObjectList(commandBuffer),
                                           VK_BUFFER_USAGE_2_TRANSFORM_FEEDBACK_COUNTER_BUFFER_BIT_EXT,
                                           "VUID-vkCmdEndTransformFeedback2EXT-pCounterInfos-13096");
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBindTileMemoryQCOM(VkCommandBuffer commandBuffer,
                                                      const VkTileMemoryBindInfoQCOM* tile_memory_bind_info,
                                                      const ErrorObject& error_obj) const {
    bool skip = false;
    if (tile_memory_bind_info) {
        skip |= ValidateTileMemoryBindInfo(*tile_memory_bind_info, error_obj.location);
    }
    return skip;
}

bool CoreChecks::PreCallValidateCmdBindVertexBuffers2(VkCommandBuffer commandBuffer, uint32_t firstBinding, uint32_t bindingCount,
                                                      const VkBuffer* pBuffers, const VkDeviceSize* pOffsets,
                                                      const VkDeviceSize* pSizes, const VkDeviceSize* pStrides,
                                                      const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);

    bool skip = false;
    skip |= ValidateCmd(*cb_state, error_obj.location);
    for (uint32_t i = 0; i < bindingCount; ++i) {
        auto buffer_state = Get<vvl::Buffer>(pBuffers[i]);
        if (!buffer_state) continue;  // if using nullDescriptors

        const LogObjectList objlist(commandBuffer, pBuffers[i]);
        const Location buffer_loc = error_obj.location.dot(Field::pBuffers, i);
        skip |= ValidateBufferUsageFlags(objlist, *buffer_state, VK_BUFFER_USAGE_2_VERTEX_BUFFER_BIT, true,
                                         "VUID-vkCmdBindVertexBuffers2-pBuffers-03359", buffer_loc);
        skip |=
            ValidateMemoryIsBoundToBuffer(commandBuffer, *buffer_state, buffer_loc, "VUID-vkCmdBindVertexBuffers2-pBuffers-03360");

        const VkDeviceSize offset = pOffsets[i];
        if (offset >= buffer_state->GetSize()) {
            skip |=
                LogError("VUID-vkCmdBindVertexBuffers2-pOffsets-03357", objlist, error_obj.location.dot(Field::pOffsets, i),
                         "(%" PRIu64 ") is beyond the end of the buffer of size (%" PRIu64 ").", offset, buffer_state->GetSize());
        }

        if (pSizes) {
            const VkDeviceSize size = pSizes[i];
            if (size == VK_WHOLE_SIZE) {
                if (!enabled_features.maintenance5) {
                    skip |= LogError("VUID-vkCmdBindVertexBuffers2-pSizes-03358", objlist, error_obj.location.dot(Field::pSizes, i),
                                     "is VK_WHOLE_SIZE, which is not valid in this context.\nHint: This can be allowed in some "
                                     "cases if maintenance5 feature is enabled.");
                }
            } else if (offset + size > buffer_state->GetSize()) {
                skip |= LogError("VUID-vkCmdBindVertexBuffers2-pSizes-03358", objlist, error_obj.location.dot(Field::pOffsets, i),
                                 "(%" PRIu64 ") + pSizes[%" PRIu32 "] (%" PRIu64
                                 ") is beyond the end of the buffer of size (%" PRIu64 ").",
                                 offset, i, size, buffer_state->GetSize());
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBindVertexBuffers2EXT(VkCommandBuffer commandBuffer, uint32_t firstBinding,
                                                         uint32_t bindingCount, const VkBuffer* pBuffers,
                                                         const VkDeviceSize* pOffsets, const VkDeviceSize* pSizes,
                                                         const VkDeviceSize* pStrides, const ErrorObject& error_obj) const {
    bool skip = false;
    if (!enabled_features.extendedDynamicState && !enabled_features.shaderObject) {
        skip |= LogError("VUID-vkCmdBindVertexBuffers2-None-08971", commandBuffer, error_obj.location,
                         "extendedDynamicState and shaderObject features were not enabled.");
    }
    skip |= PreCallValidateCmdBindVertexBuffers2(commandBuffer, firstBinding, bindingCount, pBuffers, pOffsets, pSizes, pStrides,
                                                 error_obj);
    return skip;
}

bool CoreChecks::PreCallValidateCmdBindVertexBuffers3KHR(VkCommandBuffer commandBuffer, uint32_t firstBinding,
                                                         uint32_t bindingCount, const VkBindVertexBuffer3InfoKHR* pBindingInfos,
                                                         const ErrorObject& error_obj) const {
    bool skip = false;

    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);

    for (uint32_t i = 0; i < bindingCount; ++i) {
        const Location binding_info_loc = error_obj.location.dot(Field::pBindingInfos, i);
        const VkBindVertexBuffer3InfoKHR& info = pBindingInfos[i];
        const VkStridedDeviceAddressRangeKHR& address_range = info.addressRange;

        // VK_EXT_vertex_address_binding_unrestricted is a special case allowing an OOB address
        skip |= ValidateDeviceAddressRange(
            address_range.address, address_range.size, true, binding_info_loc.dot(Field::addressRange),
            LogObjectList(commandBuffer), VK_BUFFER_USAGE_2_VERTEX_BUFFER_BIT, "VUID-VkBindVertexBuffer3InfoKHR-addressRange-13074",
            enabled_features.vertexAddressBindingUnrestricted);

        skip |= ValidateDeviceAddressCommands(commandBuffer, info.addressRange.address, info.addressRange.size, info.addressFlags,
                                              error_obj.location.dot(Field::addressRange));
    }
    return skip;
}

bool CoreChecks::PreCallValidateCmdBeginConditionalRenderingEXT(
    VkCommandBuffer commandBuffer, const VkConditionalRenderingBeginInfoEXT* pConditionalRenderingBegin,
    const ErrorObject& error_obj) const {
    bool skip = false;

    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);

    if (cb_state->conditional_rendering_active) {
        skip |= LogError("VUID-vkCmdBeginConditionalRenderingEXT-None-01980", commandBuffer, error_obj.location,
                         "Conditional rendering is already active.");
    }

    if (pConditionalRenderingBegin) {
        if (auto buffer_state = Get<vvl::Buffer>(pConditionalRenderingBegin->buffer)) {
            const Location conditional_loc = error_obj.location.dot(Field::pConditionalRenderingBegin);
            skip |= ValidateMemoryIsBoundToBuffer(commandBuffer, *buffer_state, conditional_loc.dot(Field::buffer),
                                                  "VUID-VkConditionalRenderingBeginInfoEXT-buffer-01981");

            if ((buffer_state->usage & VK_BUFFER_USAGE_2_CONDITIONAL_RENDERING_BIT_EXT) == 0) {
                const LogObjectList objlist(commandBuffer, buffer_state->Handle());
                skip |=
                    LogError("VUID-VkConditionalRenderingBeginInfoEXT-buffer-01982", objlist, conditional_loc.dot(Field::buffer),
                             "(%s) was created with %s (missing CONDITIONAL_RENDERING_BIT).",
                             FormatHandle(pConditionalRenderingBegin->buffer).c_str(),
                             string_VkBufferUsageFlags2(buffer_state->usage).c_str());
            }
            if (pConditionalRenderingBegin->offset + 4 > buffer_state->GetSize()) {
                const LogObjectList objlist(commandBuffer, buffer_state->Handle());
                skip |= LogError(
                    "VUID-VkConditionalRenderingBeginInfoEXT-offset-01983", objlist, conditional_loc.dot(Field::offset),
                    "(%" PRIu64 ") + 4 bytes is greater than the size of pConditionalRenderingBegin->buffer (%" PRIu64 ").",
                    pConditionalRenderingBegin->offset, buffer_state->GetSize());
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBeginConditionalRendering2EXT(
    VkCommandBuffer commandBuffer, const VkConditionalRenderingBeginInfo2EXT* pConditionalRenderingBegin,
    const ErrorObject& error_obj) const {
    bool skip = false;

    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);

    if (cb_state->conditional_rendering_active) {
        skip |= LogError("VUID-vkCmdBeginConditionalRendering2EXT-None-13063", commandBuffer, error_obj.location,
                         "Conditional rendering is already active.");
    }

    skip |= ValidateDeviceAddressCommands(commandBuffer, pConditionalRenderingBegin->addressRange.address,
                                          pConditionalRenderingBegin->addressRange.size, pConditionalRenderingBegin->addressFlags,
                                          error_obj.location.dot(Field::addressRange));

    skip |= ValidateDeviceAddressRange(
        pConditionalRenderingBegin->addressRange.address, pConditionalRenderingBegin->addressRange.size, false,
        error_obj.location.dot(Field::pConditionalRenderingBegin).dot(Field::addressRange), LogObjectList(commandBuffer),
        VK_BUFFER_USAGE_CONDITIONAL_RENDERING_BIT_EXT, "VUID-VkConditionalRenderingBeginInfo2EXT-addressRange-13064");

    return skip;
}

bool CoreChecks::PreCallValidateCmdEndConditionalRenderingEXT(VkCommandBuffer commandBuffer, const ErrorObject& error_obj) const {
    bool skip = false;

    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);

    if (!cb_state->conditional_rendering_active) {
        skip |= LogError("VUID-vkCmdEndConditionalRenderingEXT-None-01985", commandBuffer, error_obj.location,
                         "Conditional rendering is not active.");
    }
    const bool in_render_pass = cb_state->active_render_pass != nullptr;
    if (!cb_state->conditional_rendering_inside_render_pass && in_render_pass) {
        skip |= LogError("VUID-vkCmdEndConditionalRenderingEXT-None-01986", commandBuffer, error_obj.location,
                         "Conditional rendering was begun outside of a render "
                         "pass instance, but a render pass instance is currently active in the command buffer.");
    }
    if (cb_state->conditional_rendering_inside_render_pass && in_render_pass &&
        cb_state->conditional_rendering_subpass != cb_state->GetActiveSubpass()) {
        skip |= LogError("VUID-vkCmdEndConditionalRenderingEXT-None-01987", commandBuffer, error_obj.location,
                         "Conditional rendering was begun in subpass %" PRIu32 ", but the current subpass is %" PRIu32 ".",
                         cb_state->conditional_rendering_subpass, cb_state->GetActiveSubpass());
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBindShadingRateImageNV(VkCommandBuffer commandBuffer, VkImageView imageView,
                                                          VkImageLayout imageLayout, const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);

    if (!enabled_features.shadingRateImage) {
        skip |= LogError("VUID-vkCmdBindShadingRateImageNV-None-02058", commandBuffer, error_obj.location,
                         "The shadingRateImage feature is disabled.");
    }

    if (imageView == VK_NULL_HANDLE) {
        return skip;
    }
    auto view_state = Get<vvl::ImageView>(imageView);
    if (!view_state) {
        const LogObjectList objlist(commandBuffer, imageView);
        skip |= LogError("VUID-vkCmdBindShadingRateImageNV-imageView-02059", objlist, error_obj.location,
                         "If imageView is not VK_NULL_HANDLE, it must be a valid "
                         "VkImageView handle.");
        return skip;
    }
    const auto& ivci = view_state->create_info;
    if (ivci.viewType != VK_IMAGE_VIEW_TYPE_2D && ivci.viewType != VK_IMAGE_VIEW_TYPE_2D_ARRAY) {
        const LogObjectList objlist(commandBuffer, imageView);
        skip |= LogError("VUID-vkCmdBindShadingRateImageNV-imageView-02059", objlist, error_obj.location,
                         "If imageView is not VK_NULL_HANDLE, it must be a valid "
                         "VkImageView handle of type VK_IMAGE_VIEW_TYPE_2D or VK_IMAGE_VIEW_TYPE_2D_ARRAY.");
    }

    if (ivci.format != VK_FORMAT_R8_UINT) {
        const LogObjectList objlist(commandBuffer, imageView);
        skip |= LogError("VUID-vkCmdBindShadingRateImageNV-imageView-02060", objlist, error_obj.location,
                         "If imageView is not VK_NULL_HANDLE, it must have a format of "
                         "VK_FORMAT_R8_UINT but is %s.",
                         string_VkFormat(ivci.format));
    }

    if (!(view_state->inherited_usage & VK_IMAGE_USAGE_SHADING_RATE_IMAGE_BIT_NV)) {
        const LogObjectList objlist(commandBuffer, imageView);
        skip |= LogError("VUID-vkCmdBindShadingRateImageNV-imageView-02061", objlist, error_obj.location,
                         "If imageView is not VK_NULL_HANDLE, the image must have been "
                         "created with VK_IMAGE_USAGE_SHADING_RATE_IMAGE_BIT_NV set.\n%s",
                         view_state->DescribeImageUsage(*this).c_str());
    }

    // XXX TODO: While the VUID says "each subresource", only the base mip level is
    // actually used. Since we don't have an existing convenience function to iterate
    // over all mip levels, just don't bother with non-base levels.
    const VkImageSubresourceRange& range = view_state->normalized_subresource_range;
    VkImageSubresourceLayers subresource = {range.aspectMask, range.baseMipLevel, range.baseArrayLayer, range.layerCount};

    const auto* image_state = view_state->image_state.get();
    if (image_state) {
        if (imageLayout != VK_IMAGE_LAYOUT_SHADING_RATE_OPTIMAL_NV && imageLayout != VK_IMAGE_LAYOUT_GENERAL) {
            const LogObjectList objlist(cb_state->Handle(), image_state->Handle());
            skip |=
                LogError("VUID-vkCmdBindShadingRateImageNV-imageLayout-02063", objlist, error_obj.location.dot(Field::imageView),
                         "(%s) layout is %s.", FormatHandle(image_state->Handle()).c_str(), string_VkImageLayout(imageLayout));
        }
        skip |= ValidateSubresourceImageLayout(*cb_state, *image_state, subresource, 0, 0, imageLayout,
                                               error_obj.location.dot(Field::imageView),
                                               "VUID-vkCmdBindShadingRateImageNV-imageView-02062");
    }

    return skip;
}

bool CoreChecks::ValidateVkConvertCooperativeVectorMatrixInfoEXT(const LogObjectList& objlist,
                                                                 const VkConvertCooperativeVectorMatrixInfoEXT& info,
                                                                 const Location& info_loc) const {
    bool skip = false;

    auto const supported_matrix_type = [&](VkComponentTypeKHR component_type) {
        if (component_type == VK_COMPONENT_TYPE_FLOAT32_KHR) {
            return true;
        }
        for (size_t i = 0; i < device_state->cooperative_vector_properties.size(); ++i) {
            if (device_state->cooperative_vector_properties[i].matrixInterpretation == component_type) {
                return true;
            }
        }
        return false;
    };

    if (!supported_matrix_type(info.srcComponentType)) {
        skip |= LogError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-srcComponentType-10079", objlist,
                         info_loc.dot(Field::srcComponentType), "(%s) must be float32 or a supported matrixInterpretation",
                         string_VkComponentTypeKHR(info.srcComponentType));
    }
    if (!supported_matrix_type(info.dstComponentType)) {
        skip |= LogError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-dstComponentType-10080", objlist,
                         info_loc.dot(Field::dstComponentType), "(%s) must be float32 or a supported matrixInterpretation",
                         string_VkComponentTypeKHR(info.dstComponentType));
    }

    return skip;
}

bool CoreChecks::PreCallValidateConvertCooperativeVectorMatrixEXT(VkDevice device,
                                                                  const VkConvertCooperativeVectorMatrixInfoEXT* pInfo,
                                                                  const ErrorObject& error_obj) const {
    bool skip = false;

    const Location info_loc = error_obj.location.dot(Field::pInfo);

    skip |= ValidateVkConvertCooperativeVectorMatrixInfoEXT(device, *pInfo, info_loc);

    return skip;
}

bool CoreChecks::PreCallValidateCmdConvertCooperativeVectorMatrixEXT(VkCommandBuffer commandBuffer, uint32_t infoCount,
                                                                     const VkConvertCooperativeVectorMatrixInfoEXT* pInfos,
                                                                     const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);

    for (uint32_t i = 0; i < infoCount; ++i) {
        auto const& info = pInfos[i];
        const Location info_loc = error_obj.location.dot(Field::pInfos, i);

        const LogObjectList objlist(commandBuffer);
        skip |= ValidateDeviceAddress(info_loc.dot(Field::srcData).dot(Field::deviceAddress), objlist, info.srcData.deviceAddress);
        skip |= ValidateDeviceAddress(info_loc.dot(Field::dstData).dot(Field::deviceAddress), objlist, info.dstData.deviceAddress);

        skip |= ValidateVkConvertCooperativeVectorMatrixInfoEXT(commandBuffer, info, info_loc);
    }

    return skip;
}

bool CoreChecks::PreCallValidateConvertCooperativeVectorMatrixNV(VkDevice device,
                                                                 const VkConvertCooperativeVectorMatrixInfoNV* pInfo,
                                                                 const ErrorObject& error_obj) const {
    return PreCallValidateConvertCooperativeVectorMatrixEXT(device, pInfo, error_obj);
}

bool CoreChecks::PreCallValidateCmdConvertCooperativeVectorMatrixNV(VkCommandBuffer commandBuffer, uint32_t infoCount,
                                                                    const VkConvertCooperativeVectorMatrixInfoNV* pInfos,
                                                                    const ErrorObject& error_obj) const {
    return PreCallValidateCmdConvertCooperativeVectorMatrixEXT(commandBuffer, infoCount, pInfos, error_obj);
}

bool CoreChecks::PreCallValidateCmdBeginCustomResolveEXT(VkCommandBuffer commandBuffer,
                                                         const VkBeginCustomResolveInfoEXT* pBeginCustomResolveInfo,
                                                         const ErrorObject& error_obj) const {
    bool skip = false;
    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(cb_state, error_obj.location);

    const auto* rp_state = cb_state.active_render_pass.get();
    if (!rp_state) {
        return skip;  // called outside render pass
    } else if (!rp_state->use_dynamic_rendering) {
        const LogObjectList objlist(commandBuffer, rp_state->VkHandle());
        if (!rp_state->use_dynamic_rendering_inherited) {
            skip |= LogError("VUID-vkCmdBeginCustomResolveEXT-commandBuffer-11517", objlist, error_obj.location,
                             "is called inside vkCmdBeginRenderPass, but this command is only used for dynamic rendering "
                             "(vkCmdBeginRendering).");
        } else {
            assert(cb_state.IsSecondary());
            skip |= LogError("VUID-vkCmdBeginCustomResolveEXT-commandBuffer-11517", objlist, error_obj.location,
                             "is not allowed in secondary command buffers using an inherited (VkCommandBufferInheritanceInfo) "
                             "render pass, vkCmdBeginRendering needs to have been called prior to this command.");
        }
        return skip;
    }

    const auto& cb_sub_state = core::SubState(cb_state);
    if (cb_sub_state.custom_resolve.started) {
        skip |= LogError("VUID-vkCmdBeginCustomResolveEXT-None-11518", commandBuffer, error_obj.location,
                         "was already called for this render pass instance");
    }

    const VkRenderingFlags flags = rp_state->GetRenderingFlags();
    if (!(flags & VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT)) {
        skip |= LogError("VUID-vkCmdBeginCustomResolveEXT-None-11519", commandBuffer, error_obj.location,
                         "the render pass was missing VK_RENDERING_CUSTOM_RESOLVE_BIT_EXT in VkRenderingInfo::flags");
    }

    if (flags & VK_RENDERING_SUSPENDING_BIT) {
        skip |= LogError("VUID-vkCmdBeginCustomResolveEXT-None-11520", commandBuffer, error_obj.location,
                         "the render pass was has VK_RENDERING_SUSPENDING_BIT in VkRenderingInfo::flags");
    }

    return skip;
}