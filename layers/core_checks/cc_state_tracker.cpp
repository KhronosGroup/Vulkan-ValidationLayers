/* Copyright (c) 2015-2026 The Khronos Group Inc.
 * Copyright (c) 2015-2026 Valve Corporation
 * Copyright (c) 2015-2026 LunarG, Inc.
 * Copyright (C) 2015-2024 Google Inc.
 * Modifications Copyright (C) 2020 Advanced Micro Devices, Inc. All rights reserved.
 * Modifications Copyright (C) 2022 RasterGrid Kft.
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

#include "cc_state_tracker.h"
#include <vulkan/vulkan_core.h>
#include "core_validation.h"
#include "cc_sync_vuid_maps.h"
#include "containers/container_utils.h"
#include "error_message/error_strings.h"
#include "generated/error_location_helper.h"
#include "state_tracker/buffer_state.h"
#include "state_tracker/descriptor_sets.h"
#include "state_tracker/image_state.h"
#include "state_tracker/event_state.h"
#include "state_tracker/pipeline_state.h"
#include "state_tracker/query_state.h"
#include "state_tracker/queue_state.h"
#include "state_tracker/render_pass_state.h"
#include "state_tracker/shader_object_state.h"

// Location to add per-queue submit debug info if built with -D DEBUG_CAPTURE_KEYBOARD=ON
void CoreChecks::DebugCapture() {}

void CoreChecks::Created(vvl::CommandBuffer& cb) {
    cb.SetSubState(container_type, std::make_unique<core::CommandBufferSubState>(cb, *this));
}

void CoreChecks::Created(vvl::Queue& queue) {
    queue.SetSubState(container_type, std::make_unique<core::QueueSubState>(queue, submit_time_tracker));
}

namespace core {

CommandBufferSubState::CommandBufferSubState(vvl::CommandBuffer& cb, CoreChecks& validator)
    : vvl::CommandBufferSubState(cb), validator(validator) {
    ResetCBState();
}

void CommandBufferSubState::Begin(const VkCommandBufferBeginInfo& begin_info) {
    if (begin_info.pInheritanceInfo && base.IsSecondary()) {
        // If we are a secondary command-buffer and inheriting.  Update the items we should inherit.
        if (begin_info.flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT) {
            // Check for VkCommandBufferInheritanceViewportScissorInfoNV (VK_NV_inherited_viewport_scissor)
            auto p_inherited_viewport_scissor_info =
                vku::FindStructInPNextChain<VkCommandBufferInheritanceViewportScissorInfoNV>(begin_info.pInheritanceInfo->pNext);
            if (p_inherited_viewport_scissor_info != nullptr && p_inherited_viewport_scissor_info->viewportScissor2D) {
                auto p_viewport_depths = p_inherited_viewport_scissor_info->pViewportDepths;
                viewport.inherited_depths.assign(p_viewport_depths,
                                                 p_viewport_depths + p_inherited_viewport_scissor_info->viewportDepthCount);
            }
        }

        if (auto custom_resolve_ci =
                vku::FindStructInPNextChain<VkCustomResolveCreateInfoEXT>(begin_info.pInheritanceInfo->pNext)) {
            custom_resolve.inherited_struct = true;
            custom_resolve.inherited_resolve = custom_resolve_ci->customResolve;
        }
    }
}

void CommandBufferSubState::UpdateActionPipelineState(LastBound& last_bound, const vvl::Pipeline& pipeline_state) {
    // Update the consumed viewport/scissor count.
    {
        const auto* viewport_state = pipeline_state.ViewportState();
        // If rasterization disabled (no viewport/scissors used), or the actual number of viewports/scissors is dynamic (unknown at
        // this time), then these are set to 0 to disable this checking.
        const auto has_dynamic_viewport_count = pipeline_state.IsDynamic(CB_DYNAMIC_STATE_VIEWPORT_WITH_COUNT);
        const auto has_dynamic_scissor_count = pipeline_state.IsDynamic(CB_DYNAMIC_STATE_SCISSOR_WITH_COUNT);
        const uint32_t pipeline_viewport_count =
            (has_dynamic_viewport_count || !viewport_state) ? 0 : viewport_state->viewportCount;
        const uint32_t pipeline_scissor_count = (has_dynamic_scissor_count || !viewport_state) ? 0 : viewport_state->scissorCount;

        // For each draw command D recorded to this command buffer, let
        //  * g_D be the graphics pipeline used
        //  * v_G be the viewportCount of g_D (0 if g_D disables rasterization or enables VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT)
        //  * s_G be the scissorCount  of g_D (0 if g_D disables rasterization or enables VK_DYNAMIC_STATE_SCISSOR_WITH_COUNT)
        // Then this value is max(0, max(v_G for all D in cb), max(s_G for all D in cb))
        used_viewport_scissor_count = std::max({used_viewport_scissor_count, pipeline_viewport_count, pipeline_scissor_count});
        viewport.used_dynamic_count |= pipeline_state.IsDynamic(CB_DYNAMIC_STATE_VIEWPORT_WITH_COUNT);
        scissor.used_dynamic_count |= pipeline_state.IsDynamic(CB_DYNAMIC_STATE_SCISSOR_WITH_COUNT);
    }

    if (pipeline_state.IsDynamic(CB_DYNAMIC_STATE_RASTERIZATION_SAMPLES_EXT) &&
        base.IsDynamicStateSet(CB_DYNAMIC_STATE_RASTERIZATION_SAMPLES_EXT)) {
        base.SetActiveSubpassRasterizationSampleCount(base.dynamic_state_value.rasterization_samples);
    }

    if (last_bound.desc_set_pipeline_layout) {
        UpdateActiveSlotsState(last_bound, pipeline_state.active_slots);
    }
}

void CommandBufferSubState::UpdateActionShaderObjectState(LastBound& last_bound) {
    if (last_bound.desc_set_pipeline_layout) {
        for (uint32_t stage = 0; stage < kShaderObjectStageCount; ++stage) {
            const auto shader_object = last_bound.GetShaderObjectState(static_cast<ShaderObjectStage>(stage));
            if (shader_object) {
                UpdateActiveSlotsState(last_bound, shader_object->active_slots);
            }
        }
    }
}

void CommandBufferSubState::UpdateActiveSlotsState(LastBound& last_bound, const ActiveSlotMap& active_slots) {
    for (const auto& [set_index, binding_req_map] : active_slots) {
        if (set_index >= last_bound.ds_slots.size()) {
            continue;
        }
        auto& ds_slot = last_bound.ds_slots[set_index];
        // Pull the set node
        auto& descriptor_set = ds_slot.ds_state;
        if (!descriptor_set) {
            continue;
        }

        // For the "bindless" style resource usage with many descriptors, need to optimize command <-> descriptor binding

        // We can skip updating the state if "nothing" has changed since the last validation.
        // See CoreChecks::ValidateActionState for more details.
        const bool need_update =  // Update if descriptor set (or contents) has changed
            ds_slot.validated_set != descriptor_set.get() ||
            ds_slot.validated_set_change_count != descriptor_set->GetChangeCount() ||
            (!base.dev_data.disabled[image_layout_validation] &&
             ds_slot.validated_set_image_layout_change_count != base.image_layout_change_count);
        if (need_update) {
            if (!base.dev_data.disabled[command_buffer_state] && !descriptor_set->IsPushDescriptor()) {
                base.AddChild(descriptor_set);
            }

            // Bind this set and its active descriptor resources to the command buffer
            descriptor_set->UpdateImageLayoutDrawStates(&base.dev_data, base, binding_req_map);

            ds_slot.validated_set = descriptor_set.get();
            ds_slot.validated_set_change_count = descriptor_set->GetChangeCount();
            ds_slot.validated_set_image_layout_change_count = base.image_layout_change_count;
        }
    }
}

void CommandBufferSubState::UpdateCustomResolve(LastBound& last_bound) {
    // we only need to record the first time custom resolved is used to compare to future usages
    if (!custom_resolve.started && !custom_resolve.used) {
        return;
    }
    custom_resolve.used = true;

    const VkCustomResolveCreateInfoEXT* create_info = nullptr;
    if (last_bound.cb_state.IsSecondary()) {
        create_info = vku::FindStructInPNextChain<VkCustomResolveCreateInfoEXT>(last_bound.cb_state.inheritance_info.pNext);
    } else if (last_bound.pipeline_state && last_bound.pipeline_state->fragment_output_state) {
        // Will get normal and GPL Fragment Output pipelines
        create_info = vku::FindStructInPNextChain<VkCustomResolveCreateInfoEXT>(
            last_bound.pipeline_state->fragment_output_state->parent.GetCreateInfoPNext());
    }

    if (create_info) {
        custom_resolve.color_formats.reserve(create_info->colorAttachmentCount);
        for (uint32_t i = 0; i < create_info->colorAttachmentCount; i++) {
            custom_resolve.color_formats.emplace_back(create_info->pColorAttachmentFormats[i]);
        }
        custom_resolve.depth_format = create_info->depthAttachmentFormat;
        custom_resolve.stencil_format = create_info->stencilAttachmentFormat;
    }
}

// Common logic after any draw/dispatch/traceRays
void CommandBufferSubState::RecordActionCommand(LastBound& last_bound, const Location&) {
    if (last_bound.pipeline_state) {
        UpdateActionPipelineState(last_bound, *last_bound.pipeline_state);
    } else {
        UpdateActionShaderObjectState(last_bound);
    }
    UpdateCustomResolve(last_bound);
}

void CommandBufferSubState::RecordBindPipeline(VkPipelineBindPoint bind_point, vvl::Pipeline& pipeline) {
    if (bind_point == VK_PIPELINE_BIND_POINT_GRAPHICS) {
        // Trash dynamic viewport/scissor state if pipeline defines static state and enabled rasterization.
        // akeley98 NOTE: There's a bit of an ambiguity in the spec, whether binding such a pipeline overwrites
        // the entire viewport (scissor) array, or only the subsection defined by the viewport (scissor) count.
        // I am taking the latter interpretation based on the implementation details of NVIDIA's Vulkan driver.
        const auto* viewport_state = pipeline.ViewportState();
        if (!pipeline.IsDynamic(CB_DYNAMIC_STATE_VIEWPORT_WITH_COUNT)) {
            viewport.trashed_count = true;
            if (viewport_state && (!pipeline.IsDynamic(CB_DYNAMIC_STATE_VIEWPORT))) {
                viewport.trashed_mask |= (1u << viewport_state->viewportCount) - 1u;
                // should become = ~uint32_t(0) if the other interpretation is correct.
            }
        }
        if (!pipeline.IsDynamic(CB_DYNAMIC_STATE_SCISSOR_WITH_COUNT)) {
            scissor.trashed_count = true;
            if (viewport_state && (!pipeline.IsDynamic(CB_DYNAMIC_STATE_SCISSOR))) {
                scissor.trashed_mask |= (1u << viewport_state->scissorCount) - 1u;
                // should become = ~uint32_t(0) if the other interpretation is correct.
            }
        }
    }
}

void CommandBufferSubState::RecordSetViewport(uint32_t first_viewport, uint32_t viewport_count) {
    uint32_t bits = ((1u << viewport_count) - 1u) << first_viewport;
    viewport.mask |= bits;
    viewport.trashed_mask &= ~bits;
}

void CommandBufferSubState::RecordSetViewportWithCount(uint32_t viewport_count) {
    uint32_t bits = (1u << viewport_count) - 1u;
    viewport.count_mask |= bits;
    viewport.trashed_mask &= ~bits;
    viewport.trashed_count = false;
}

void CommandBufferSubState::RecordSetScissor(uint32_t first_scissor, uint32_t scissor_count) {
    uint32_t bits = ((1u << scissor_count) - 1u) << first_scissor;
    scissor.mask |= bits;
    scissor.trashed_mask &= ~bits;
}

void CommandBufferSubState::RecordSetScissorWithCount(uint32_t scissor_count) {
    uint32_t bits = (1u << scissor_count) - 1u;
    scissor.count_mask |= bits;
    scissor.trashed_mask &= ~bits;
    scissor.trashed_count = false;
}

void CommandBufferSubState::RecordBindIndexbuffer() { custom_primitive_restart_index = 0; }

void CommandBufferSubState::RecordSetPrimitiveRestartIndex(uint32_t primitive_restart_index) {
    custom_primitive_restart_index = primitive_restart_index;
}

void CommandBufferSubState::RecordNextSubpass(const VkSubpassBeginInfo&, const VkSubpassEndInfo*, const Location&) {
    ASSERT_AND_RETURN(base.active_render_pass);
    validator.TransitionSubpassLayouts(base, *base.active_render_pass, base.GetActiveSubpass());
}

void CommandBufferSubState::RecordBeginRendering(const VkRenderingInfo& rendering_info, const Location& loc) {
    custom_resolve.started = false;
    custom_resolve.used = false;

    if ((rendering_info.flags & VK_RENDERING_RESUMING_BIT) == 0) {
        fragment_density_offsets.clear();
    }
}

void CommandBufferSubState::RecordBeginRenderPass(const VkRenderPassBeginInfo& render_pass_begin, const VkSubpassBeginInfo&,
                                                  const Location&) {
    ASSERT_AND_RETURN(base.active_render_pass);
    // transition attachments to the correct layouts for beginning of renderPass and first subpass
    validator.TransitionBeginRenderPassLayouts(base, *base.active_render_pass);
}

void CommandBufferSubState::RecordEndRendering(const VkRenderingEndInfoEXT* pRenderingEndInfo) {
    // Only track the first call to vkCmdEndRendering2EXT for pFragmentDensityOffsets, because they must match due to VU 10730
    if (fragment_density_offsets.empty()) {
        std::vector<VkOffset2D> new_offsets = {{0, 0}};
        if (pRenderingEndInfo) {
            const auto* fdm_offset_end_info =
                vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapOffsetEndInfoEXT>(pRenderingEndInfo->pNext);
            if (fdm_offset_end_info) {
                new_offsets.resize(fdm_offset_end_info->fragmentDensityOffsetCount);
                for (uint32_t i = 0; i < fdm_offset_end_info->fragmentDensityOffsetCount; ++i) {
                    new_offsets[i] = fdm_offset_end_info->pFragmentDensityOffsets[i];
                }
            }
        }
        fragment_density_offsets = new_offsets;
    }
}

void CommandBufferSubState::RecordEndRenderPass(const VkSubpassEndInfo*, const Location&) {
    validator.TransitionFinalSubpassLayouts(base);
}

void CommandBufferSubState::RecordBeginCustomResolve() { custom_resolve.started = true; }

template <typename RegionType>
void CommandBufferSubState::RecordCopyBufferCommon(vvl::Buffer& src_buffer_state, vvl::Buffer& dst_buffer_state,
                                                   uint32_t region_count, const RegionType* regions, const Location& loc) {
    if (region_count == 0 || (!src_buffer_state.sparse && !dst_buffer_state.sparse)) {
        return;
    }

    using BufferRange = vvl::BindableMemoryTracker::BufferRange;

    std::vector<BufferRange> src_ranges(region_count);
    std::vector<BufferRange> dst_ranges(region_count);
    BufferRange src_ranges_bounds(regions[0].srcOffset, regions[0].srcOffset + regions[0].size);
    BufferRange dst_ranges_bounds(regions[0].dstOffset, regions[0].dstOffset + regions[0].size);

    for (uint32_t i = 0; i < region_count; ++i) {
        const RegionType& region = regions[i];
        src_ranges[i] = vvl::range<VkDeviceSize>{region.srcOffset, region.srcOffset + region.size};
        dst_ranges[i] = vvl::range<VkDeviceSize>{region.dstOffset, region.dstOffset + region.size};

        src_ranges_bounds.begin = std::min(src_ranges_bounds.begin, region.srcOffset);
        src_ranges_bounds.end = std::max(src_ranges_bounds.end, region.srcOffset + region.size);

        dst_ranges_bounds.begin = std::min(dst_ranges_bounds.begin, region.dstOffset);
        dst_ranges_bounds.end = std::max(dst_ranges_bounds.end, region.dstOffset + region.size);
    }

    const uint32_t label_command_i = base.GetLastLabelCommandIndex();

    auto queue_submit_validation = [this, &src_buffer_state, &dst_buffer_state, src_ranges = std::move(src_ranges),
                                    dst_ranges = std::move(dst_ranges), src_ranges_bounds, dst_ranges_bounds, loc, label_command_i](
                                       const class vvl::Queue& queue_state, const vvl::QueueSubmission& submission,
                                       uint32_t cb_index) -> bool {
        bool skip = false;

        auto src_vk_memory_to_ranges_map = src_buffer_state.GetBoundRanges(src_ranges_bounds, src_ranges);
        auto dst_vk_memory_to_ranges_map = dst_buffer_state.GetBoundRanges(dst_ranges_bounds, dst_ranges);

        for (const auto& [vk_memory, src_ranges] : src_vk_memory_to_ranges_map) {
            const auto find_mem_it = dst_vk_memory_to_ranges_map.find(vk_memory);
            if (find_mem_it == dst_vk_memory_to_ranges_map.end()) {
                continue;
            }
            // Some source and destination ranges are bound to the same VkDeviceMemory, look for overlaps.
            // Memory ranges are sorted, so looking for overlaps can be done in linear time

            auto& dst_ranges_vec = find_mem_it->second;
            auto src_ranges_it = src_ranges.cbegin();
            auto dst_ranges_it = dst_ranges_vec.cbegin();

            while (src_ranges_it != src_ranges.cend() && dst_ranges_it != dst_ranges_vec.cend()) {
                if (src_ranges_it->first.intersects(dst_ranges_it->first)) {
                    auto memory_range_overlap = src_ranges_it->first & dst_ranges_it->first;

                    const LogObjectList objlist(base.VkHandle(), src_buffer_state.Handle(), dst_buffer_state.Handle(),
                                                vk_memory);
                    const std::string dbg_region_name = vvl::CommandBuffer::GetDebugRegionName(
                        base.GetLabelCommands(), label_command_i, submission.cb_infos[cb_index].initial_label_stack);
                    const Location loc_with_dbg_region(loc, dbg_region_name, submission.loc.Get().frame_id);
                    const bool is_2 = loc.function == vvl::Func::vkCmdCopyBuffer2 || loc.function == vvl::Func::vkCmdCopyBuffer2KHR;
                    const char* vuid = is_2 ? "VUID-VkCopyBufferInfo2-pRegions-00117" : "VUID-vkCmdCopyBuffer-pRegions-00117";
                    skip |= validator.LogError(
                        vuid, objlist, loc_with_dbg_region,
                        "Copy source buffer range %s (from buffer %s) and destination buffer range %s (from buffer %s) are "
                        "bound to the same memory (%s), "
                        "and end up overlapping on memory range %s.",
                        vvl::string_range(src_ranges_it->second).c_str(), validator.FormatHandle(src_buffer_state.Handle()).c_str(),
                        vvl::string_range(dst_ranges_it->second).c_str(), validator.FormatHandle(dst_buffer_state.Handle()).c_str(),
                        validator.FormatHandle(vk_memory).c_str(), vvl::string_range(memory_range_overlap).c_str());
                }

                if (src_ranges_it->first < dst_ranges_it->first) {
                    ++src_ranges_it;
                } else {
                    ++dst_ranges_it;
                }
            }
        }
        return skip;
    };

    queue_submit_functions.emplace_back(queue_submit_validation);
}

void CommandBufferSubState::RecordCopyBuffer(vvl::Buffer& src_buffer_state, vvl::Buffer& dst_buffer_state, uint32_t region_count,
                                             const VkBufferCopy* regions, const Location& loc) {
    RecordCopyBufferCommon(src_buffer_state, dst_buffer_state, region_count, regions, loc);
}

void CommandBufferSubState::RecordCopyBuffer2(vvl::Buffer& src_buffer_state, vvl::Buffer& dst_buffer_state, uint32_t region_count,
                                              const VkBufferCopy2* regions, const Location& loc) {
    RecordCopyBufferCommon(src_buffer_state, dst_buffer_state, region_count, regions, loc);
}

void CommandBufferSubState::RecordCopyImage(vvl::Image& src_image_state, vvl::Image& dst_image_state,
                                            VkImageLayout src_image_layout, VkImageLayout dst_image_layout, uint32_t region_count,
                                            const VkImageCopy* regions, const Location& loc) {
    for (const VkImageCopy& region : vvl::make_span(regions, region_count)) {
        base.TrackImageFirstLayout(src_image_state, RangeFromLayers(region.srcSubresource), region.srcOffset.z, region.extent.depth,
                                   src_image_layout, vvl::Field::srcImageLayout);
        base.TrackImageFirstLayout(dst_image_state, RangeFromLayers(region.dstSubresource), region.dstOffset.z, region.extent.depth,
                                   dst_image_layout, vvl::Field::dstImageLayout);
    }
}

void CommandBufferSubState::RecordCopyImage2(vvl::Image& src_image_state, vvl::Image& dst_image_state,
                                             VkImageLayout src_image_layout, VkImageLayout dst_image_layout, uint32_t region_count,
                                             const VkImageCopy2* regions, const Location& loc) {
    for (const VkImageCopy2& region : vvl::make_span(regions, region_count)) {
        base.TrackImageFirstLayout(src_image_state, RangeFromLayers(region.srcSubresource), region.srcOffset.z, region.extent.depth,
                                   src_image_layout, vvl::Field::srcImageLayout);
        base.TrackImageFirstLayout(dst_image_state, RangeFromLayers(region.dstSubresource), region.dstOffset.z, region.extent.depth,
                                   dst_image_layout, vvl::Field::dstImageLayout);
    }
}

void CommandBufferSubState::RecordCopyBufferToImage(vvl::Buffer&, vvl::Image& dst_image_state, VkImageLayout dst_image_layout,
                                                    uint32_t region_count, const VkBufferImageCopy* regions, const Location& loc) {
    for (const VkBufferImageCopy& region : vvl::make_span(regions, region_count)) {
        base.TrackImageFirstLayout(dst_image_state, RangeFromLayers(region.imageSubresource), region.imageOffset.z,
                                   region.imageExtent.depth, dst_image_layout, vvl::Field::dstImageLayout);
    }
}

void CommandBufferSubState::RecordCopyBufferToImage2(vvl::Buffer&, vvl::Image& dst_image_state, VkImageLayout dst_image_layout,
                                                     uint32_t region_count, const VkBufferImageCopy2* regions,
                                                     const Location& loc) {
    for (const VkBufferImageCopy2& region : vvl::make_span(regions, region_count)) {
        base.TrackImageFirstLayout(dst_image_state, RangeFromLayers(region.imageSubresource), region.imageOffset.z,
                                   region.imageExtent.depth, dst_image_layout, vvl::Field::dstImageLayout);
    }
}

void CommandBufferSubState::RecordCopyImageToBuffer(vvl::Image& src_image_state, vvl::Buffer&, VkImageLayout src_image_layout,
                                                    uint32_t region_count, const VkBufferImageCopy* regions, const Location& loc) {
    for (const VkBufferImageCopy& region : vvl::make_span(regions, region_count)) {
        base.TrackImageFirstLayout(src_image_state, RangeFromLayers(region.imageSubresource), region.imageOffset.z,
                                   region.imageExtent.depth, src_image_layout, vvl::Field::srcImageLayout);
    }
}

void CommandBufferSubState::RecordCopyImageToBuffer2(vvl::Image& src_image_state, vvl::Buffer&, VkImageLayout src_image_layout,
                                                     uint32_t region_count, const VkBufferImageCopy2* regions,
                                                     const Location& loc) {
    for (const VkBufferImageCopy2& region : vvl::make_span(regions, region_count)) {
        base.TrackImageFirstLayout(src_image_state, RangeFromLayers(region.imageSubresource), region.imageOffset.z,
                                   region.imageExtent.depth, src_image_layout, vvl::Field::srcImageLayout);
    }
}

void CommandBufferSubState::RecordCopyImageToMemory(vvl::Image& src_image_state, uint32_t region_count,
                                                    const VkDeviceMemoryImageCopyKHR* regions, const Location& loc) {
    for (const VkDeviceMemoryImageCopyKHR& region : vvl::make_span(regions, region_count)) {
        base.TrackImageFirstLayout(src_image_state, RangeFromLayers(region.imageSubresource), region.imageOffset.z,
                                   region.imageExtent.depth, region.imageLayout, vvl::Field::imageLayout);
    }
}

void CommandBufferSubState::RecordCopyMemoryToImage(vvl::Image& dst_image_state, uint32_t region_count,
                                                    const VkDeviceMemoryImageCopyKHR* regions, const Location& loc) {
    for (const VkDeviceMemoryImageCopyKHR& region : vvl::make_span(regions, region_count)) {
        base.TrackImageFirstLayout(dst_image_state, RangeFromLayers(region.imageSubresource), region.imageOffset.z,
                                   region.imageExtent.depth, region.imageLayout, vvl::Field::imageLayout);
    }
}

void CommandBufferSubState::RecordBlitImage(vvl::Image& src_image_state, vvl::Image& dst_image_state,
                                            VkImageLayout src_image_layout, VkImageLayout dst_image_layout, uint32_t region_count,
                                            const VkImageBlit* regions, const Location& loc) {
    for (const VkImageBlit& region : vvl::make_span(regions, region_count)) {
        const int32_t src_depth_offset = (int32_t)std::min(region.srcOffsets[0].z, region.srcOffsets[1].z);
        const uint32_t src_depth_extent = (uint32_t)std::abs(region.srcOffsets[1].z - region.srcOffsets[0].z);
        base.TrackImageFirstLayout(src_image_state, RangeFromLayers(region.srcSubresource), src_depth_offset, src_depth_extent,
                                   src_image_layout, vvl::Field::srcImageLayout);

        const int32_t dst_depth_offset = (int32_t)std::min(region.dstOffsets[0].z, region.dstOffsets[1].z);
        const uint32_t dst_depth_extent = (uint32_t)std::abs(region.dstOffsets[1].z - region.dstOffsets[0].z);
        base.TrackImageFirstLayout(dst_image_state, RangeFromLayers(region.dstSubresource), dst_depth_offset, dst_depth_extent,
                                   dst_image_layout, vvl::Field::dstImageLayout);
    }
}

void CommandBufferSubState::RecordBlitImage2(vvl::Image& src_image_state, vvl::Image& dst_image_state,
                                             VkImageLayout src_image_layout, VkImageLayout dst_image_layout, uint32_t region_count,
                                             const VkImageBlit2* regions, const Location& loc) {
    for (const VkImageBlit2& region : vvl::make_span(regions, region_count)) {
        const int32_t src_depth_offset = (int32_t)std::min(region.srcOffsets[0].z, region.srcOffsets[1].z);
        const uint32_t src_depth_extent = (uint32_t)std::abs(region.srcOffsets[1].z - region.srcOffsets[0].z);
        base.TrackImageFirstLayout(src_image_state, RangeFromLayers(region.srcSubresource), src_depth_offset, src_depth_extent,
                                   src_image_layout, vvl::Field::srcImageLayout);

        const int32_t dst_depth_offset = (int32_t)std::min(region.dstOffsets[0].z, region.dstOffsets[1].z);
        const uint32_t dst_depth_extent = (uint32_t)std::abs(region.dstOffsets[1].z - region.dstOffsets[0].z);
        base.TrackImageFirstLayout(dst_image_state, RangeFromLayers(region.dstSubresource), dst_depth_offset, dst_depth_extent,
                                   dst_image_layout, vvl::Field::dstImageLayout);
    }
}

void CommandBufferSubState::RecordClearColorImage(vvl::Image& image_state, VkImageLayout image_layout, const VkClearColorValue*,
                                                  uint32_t range_count, const VkImageSubresourceRange* ranges,
                                                  const Location& loc) {
    for (uint32_t i = 0; i < range_count; ++i) {
        base.TrackImageFirstLayout(image_state, ranges[i], 0, 0, image_layout, vvl::Field::imageLayout);
    }
}

void CommandBufferSubState::RecordClearDepthStencilImage(vvl::Image& image_state, VkImageLayout image_layout,
                                                         const VkClearDepthStencilValue*, uint32_t range_count,
                                                         const VkImageSubresourceRange* ranges, const Location&) {
    for (uint32_t i = 0; i < range_count; ++i) {
        base.TrackImageFirstLayout(image_state, ranges[i], 0, 0, image_layout, vvl::Field::imageLayout);
    }
}

void CommandBufferSubState::RecordClearAttachments(uint32_t attachment_count, const VkClearAttachment* pAttachments,
                                                   uint32_t rect_count, const VkClearRect* pRects, const Location& loc) {
    const vvl::RenderPass* rp_state = base.active_render_pass.get();
    if (!rp_state || base.IsPrimary()) {
        return;
    }

    std::shared_ptr<std::vector<VkClearRect>> clear_rect_copy;
    if (rp_state->use_dynamic_rendering_inherited) {
        for (uint32_t attachment_index = 0; attachment_index < attachment_count; attachment_index++) {
            const auto clear_desc = &pAttachments[attachment_index];
            auto colorAttachmentCount = rp_state->inheritance_rendering_info.colorAttachmentCount;
            int image_index = -1;
            if ((clear_desc->aspectMask & VK_IMAGE_ASPECT_COLOR_BIT) && (clear_desc->colorAttachment < colorAttachmentCount)) {
                image_index = base.GetDynamicRenderingColorAttachmentIndex(clear_desc->colorAttachment);
            } else if (clear_desc->aspectMask & (VK_IMAGE_ASPECT_DEPTH_BIT)) {
                image_index = base.GetDynamicRenderingAttachmentIndex(AttachmentInfo::Type::Depth);
            } else if (clear_desc->aspectMask & (VK_IMAGE_ASPECT_STENCIL_BIT)) {
                image_index = base.GetDynamicRenderingAttachmentIndex(AttachmentInfo::Type::Stencil);
            }

            if (image_index != -1) {
                if (!clear_rect_copy) {
                    // We need a copy of the clear rectangles that will persist until the last lambda executes
                    // but we want to create it as lazily as possible
                    clear_rect_copy.reset(new std::vector<VkClearRect>(pRects, pRects + rect_count));
                }
                // if a secondary level command buffer inherits the framebuffer from the primary command buffer
                // (see VkCommandBufferInheritanceInfo), this validation must be deferred until queue submit time
                auto val_fn = [this, rect_count, clear_rect_copy, loc](const vvl::CommandBuffer& secondary,
                                                                       const vvl::CommandBuffer* prim_cb, const vvl::Framebuffer*) {
                    assert(rect_count == clear_rect_copy->size());
                    if (!prim_cb->IsPrimary()) {
                        return false;  // When nested in another secondary, the renderArea/layerCount are not known yet
                    }
                    return validator.ValidateClearAttachmentExtent(secondary, prim_cb->render_area,
                                                                   prim_cb->active_render_pass->GetDynamicRenderingLayerCount(),
                                                                   rect_count, clear_rect_copy->data(), loc);
                };
                cmd_execute_commands_functions.emplace_back(val_fn);
            }
        }
    } else if (!rp_state->use_dynamic_rendering) {
        const VkRenderPassCreateInfo2* renderpass_create_info = rp_state->create_info.ptr();
        const VkSubpassDescription2* subpass_desc = &renderpass_create_info->pSubpasses[base.GetActiveSubpass()];

        for (uint32_t attachment_index = 0; attachment_index < attachment_count; attachment_index++) {
            const auto clear_desc = &pAttachments[attachment_index];
            uint32_t fb_attachment = VK_ATTACHMENT_UNUSED;
            if ((clear_desc->aspectMask & VK_IMAGE_ASPECT_COLOR_BIT) &&
                (clear_desc->colorAttachment < subpass_desc->colorAttachmentCount)) {
                fb_attachment = subpass_desc->pColorAttachments[clear_desc->colorAttachment].attachment;
            } else if ((clear_desc->aspectMask & (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) &&
                       subpass_desc->pDepthStencilAttachment) {
                fb_attachment = subpass_desc->pDepthStencilAttachment->attachment;
            }
            if (fb_attachment != VK_ATTACHMENT_UNUSED) {
                if (!clear_rect_copy) {
                    // We need a copy of the clear rectangles that will persist until the last lambda executes
                    // but we want to create it as lazily as possible
                    clear_rect_copy.reset(new std::vector<VkClearRect>(pRects, pRects + rect_count));
                }
                // if a secondary level command buffer inherits the framebuffer from the primary command buffer
                // (see VkCommandBufferInheritanceInfo), this validation must be deferred until queue submit time
                auto val_fn = [this, rect_count, clear_rect_copy, loc](const vvl::CommandBuffer& secondary,
                                                                       const vvl::CommandBuffer* prim_cb,
                                                                       const vvl::Framebuffer* fb) {
                    assert(rect_count == clear_rect_copy->size());
                    bool skip = false;

                    if (fb && prim_cb->IsPrimary()) {
                        skip |= validator.ValidateClearAttachmentExtent(secondary, prim_cb->render_area, fb->create_info.layers,
                                                                        rect_count, clear_rect_copy->data(), loc);
                    }
                    return skip;
                };
                cmd_execute_commands_functions.emplace_back(val_fn);
            }
        }
    }
}

void CommandBufferSubState::RecordSetEvent(VkEvent event, VkPipelineStageFlags stage_mask) {
    if (EventSignalState* state = vvl::Find(event_signal_states, event)) {
        if (!state->signaled) {
            state->signaled = true;
            state->signal_src_stage_mask = stage_mask;
            state->last_signaling_command = vvl::Func::vkCmdSetEvent;
            // Keep was_reset unchanged
        }
    } else {
        EventSignalState new_state;
        new_state.signaled = true;
        new_state.signal_src_stage_mask = stage_mask;
        new_state.last_signaling_command = vvl::Func::vkCmdSetEvent;
        event_signal_states.insert(std::make_pair(event, std::move(new_state)));
    }
}

void CommandBufferSubState::RecordSetEvent2(VkEvent event, const VkDependencyInfo& dependency_info, const Location& loc) {
    if (EventSignalState* state = vvl::Find(event_signal_states, event)) {
        if (!state->signaled) {
            state->signaled = true;
            state->signal_dependency_info.emplace(&dependency_info);
            state->last_signaling_command = loc.function;
            // Keep was_reset unchanged
        }
    } else {
        EventSignalState new_state;
        new_state.signaled = true;
        new_state.signal_dependency_info.emplace(&dependency_info);
        new_state.last_signaling_command = loc.function;
        event_signal_states.insert(std::make_pair(event, std::move(new_state)));
    }
}

void CommandBufferSubState::RecordResetEvent(VkEvent event, VkPipelineStageFlags2, const Location& loc) {
    EventSignalState& signal_state = event_signal_states[event];
    signal_state = {};
    signal_state.was_reset = true;
    signal_state.last_signaling_command = loc.function;

    // Used for CmdWaitEvents -> (barriers) -> CmdResetEvent validation.
    // A reset ends the current tracking interval, and the next wait starts a new one
    event_wait_barriers.erase(event);
}

// Return the second synchronization scope in canonical form (meta stage expansion and logically later stages)
static VkPipelineStageFlags2 MakeEventBarriers(VkPipelineStageFlags2 dst_stage_mask, VkQueueFlags queue_flags) {
    VkPipelineStageFlags2 barriers = sync_utils::ExpandPipelineStages(dst_stage_mask, queue_flags);
    barriers = sync_utils::AddLaterPipelineStages(barriers);

    // Add ALL_COMMANDS if it was present in the original mask (expansion removes it)
    barriers |= (dst_stage_mask & VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);

    return barriers;
}

// Return event barrier added by src/dst dependency.
// Return NONE if it does not chain with current_event_barriers
static VkPipelineStageFlags2 GetNewEventBarriersFromDependency(VkPipelineStageFlags2 current_event_barriers,
                                                               VkPipelineStageFlags2 src_stage_mask,
                                                               VkPipelineStageFlags2 dst_stage_mask, VkQueueFlags queue_flags) {
    const bool all_commands_bit = (src_stage_mask & VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT) != 0;
    const VkPipelineStageFlags2 expanded_src_stage_mask = sync_utils::ExpandPipelineStages(src_stage_mask, queue_flags);
    if (all_commands_bit || (current_event_barriers & expanded_src_stage_mask) != 0) {
        return MakeEventBarriers(dst_stage_mask, queue_flags);
    }
    return VK_PIPELINE_STAGE_2_NONE;
}

void CommandBufferSubState::RecordWaitEvents(vvl::span<const VkEvent> events, VkPipelineStageFlags src_stage_mask,
                                             VkPipelineStageFlags dst_stage_mask, const Location& loc) {
    bool submit_validation = false;
    EventSignalStateMap signal_states;

    const VkPipelineStageFlags2 barriers = MakeEventBarriers(dst_stage_mask, base.GetQueueFlags());

    for (VkEvent event : events) {
        event_wait_barriers[event] = EventWaitBarrierState{barriers, loc.function};
        first_event_wait_commands.insert({event, {base.VkHandle(), loc.function}});

        EventSignalState* signal_state = vvl::Find(event_signal_states, event);
        if (signal_state) {
            signal_states.emplace(event, *signal_state);
        }
        const bool already_validated = signal_state && signal_state->HasKnownEffect();
        if (!already_validated) {
            submit_validation = true;
        }
    }
    if (submit_validation) {
        WaitEventSubmitInfo submit_info;
        submit_info.wait_events.assign(events.begin(), events.end());
        submit_info.wait_src_stage_mask = src_stage_mask;
        submit_info.signal_states = std::move(signal_states);
        submit_info.wait_command = loc.function;
        wait_event_submit_infos.emplace_back(std::move(submit_info));
    }
}

void CommandBufferSubState::RecordWaitEvent2(VkEvent event, const VkDependencyInfo& dependency_info, const Location& loc) {
    const VkPipelineStageFlags2 dst_stage_mask = sync_utils::GetExecScopes(dependency_info).dst;
    const VkPipelineStageFlags2 barriers = MakeEventBarriers(dst_stage_mask, base.GetQueueFlags());
    event_wait_barriers[event] = EventWaitBarrierState{barriers, loc.function};
    first_event_wait_commands.insert({event, {base.VkHandle(), loc.function}});

    EventSignalState* signal_state = vvl::Find(event_signal_states, event);
    const bool already_validated = signal_state && signal_state->HasKnownEffect();
    const bool submit_validation = !already_validated;

    if (submit_validation) {
        WaitEvent2SubmitInfo submit_info;
        submit_info.wait_event = event;
        submit_info.wait_dependency_info = &dependency_info;
        if (signal_state) {
            submit_info.signal_state = *signal_state;
        }
        submit_info.wait_command = loc.function;
        wait_event2_submit_infos.emplace_back(std::move(submit_info));
    }
}

void CommandBufferSubState::UpdateEventWaitBarriers(VkPipelineStageFlags src_stage_mask, VkPipelineStageFlags dst_stage_mask) {
    for (auto& [event, state] : event_wait_barriers) {
        state.barriers |= GetNewEventBarriersFromDependency(state.barriers, src_stage_mask, dst_stage_mask, base.GetQueueFlags());
    }
}

void CommandBufferSubState::UpdateEventWaitBarriers(const VkDependencyInfo& dep_info) {
    for (auto& [event, state] : event_wait_barriers) {
        VkPipelineStageFlags2 new_barriers = VK_PIPELINE_STAGE_2_NONE;
        if (dep_info.pMemoryBarriers) {
            for (uint32_t i = 0; i < dep_info.memoryBarrierCount; i++) {
                const auto& barrier = dep_info.pMemoryBarriers[i];
                new_barriers |= GetNewEventBarriersFromDependency(state.barriers, barrier.srcStageMask, barrier.dstStageMask,
                                                                  base.GetQueueFlags());
            }
        }
        if (dep_info.pBufferMemoryBarriers) {
            for (uint32_t i = 0; i < dep_info.bufferMemoryBarrierCount; i++) {
                const auto& barrier = dep_info.pBufferMemoryBarriers[i];
                new_barriers |= GetNewEventBarriersFromDependency(state.barriers, barrier.srcStageMask, barrier.dstStageMask,
                                                                  base.GetQueueFlags());
            }
        }
        if (dep_info.pImageMemoryBarriers) {
            for (uint32_t i = 0; i < dep_info.imageMemoryBarrierCount; i++) {
                const auto& barrier = dep_info.pImageMemoryBarriers[i];
                new_barriers |= GetNewEventBarriersFromDependency(state.barriers, barrier.srcStageMask, barrier.dstStageMask,
                                                                  base.GetQueueFlags());
            }
        }
        state.barriers |= new_barriers;
    }
}

void CommandBufferSubState::RecordBarriers(uint32_t buffer_barrier_count, const VkBufferMemoryBarrier* buffer_barriers,
                                           uint32_t image_barrier_count, const VkImageMemoryBarrier* image_barriers,
                                           VkPipelineStageFlags src_stage_mask, VkPipelineStageFlags dst_stage_mask,
                                           const Location& loc) {
    for (uint32_t i = 0; i < buffer_barrier_count; i++) {
        Location barrier_loc(loc.function, vvl::Struct::VkBufferMemoryBarrier, vvl::Field::pBufferMemoryBarriers, i);
        const BufferBarrier barrier(buffer_barriers[i], src_stage_mask, dst_stage_mask);
        validator.RecordBarrierValidationInfo(barrier_loc, base, barrier, qfo_transfer_buffer_barriers);
    }
    for (uint32_t i = 0; i < image_barrier_count; i++) {
        auto image_state = base.dev_data.Get<vvl::Image>(image_barriers[i].image);
        ASSERT_AND_CONTINUE(image_state);

        Location barrier_loc(loc.function, vvl::Struct::VkImageMemoryBarrier, vvl::Field::pImageMemoryBarriers, i);
        const ImageBarrier img_barrier(image_barriers[i], src_stage_mask, dst_stage_mask);
        validator.RecordBarrierValidationInfo(barrier_loc, base, img_barrier, *image_state, qfo_transfer_image_barriers);
        validator.RecordTransitionImageLayout(base, img_barrier, *image_state);
        validator.EnqueueValidateImageBarrierAttachment(barrier_loc, *this, img_barrier);
    }

    // Update event's execution dependency chain for pipeline barrier commands.
    // RecordBarriers is also used by WaitEvents so we need to check for specific commands.
    const bool is_pipeline_barrier = IsValueIn(
        loc.function, {vvl::Func::vkCmdPipelineBarrier, vvl::Func::vkCmdPipelineBarrier2, vvl::Func::vkCmdPipelineBarrier2KHR});
    if (is_pipeline_barrier) {
        UpdateEventWaitBarriers(src_stage_mask, dst_stage_mask);
    }
}

void CommandBufferSubState::RecordBarriers2(const VkDependencyInfo& dep_info, const Location& loc) {
    for (uint32_t i = 0; i < dep_info.bufferMemoryBarrierCount; i++) {
        Location barrier_loc(loc.function, vvl::Struct::VkBufferMemoryBarrier2, vvl::Field::pBufferMemoryBarriers, i);
        const BufferBarrier barrier(dep_info.pBufferMemoryBarriers[i]);
        validator.RecordBarrierValidationInfo(barrier_loc, base, barrier, qfo_transfer_buffer_barriers);
    }
    for (uint32_t i = 0; i < dep_info.imageMemoryBarrierCount; i++) {
        auto image_state = base.dev_data.Get<vvl::Image>(dep_info.pImageMemoryBarriers[i].image);
        ASSERT_AND_CONTINUE(image_state);

        Location barrier_loc(loc.function, vvl::Struct::VkImageMemoryBarrier2, vvl::Field::pImageMemoryBarriers, i);
        const ImageBarrier img_barrier(dep_info.pImageMemoryBarriers[i]);
        validator.RecordBarrierValidationInfo(barrier_loc, base, img_barrier, *image_state, qfo_transfer_image_barriers);
        validator.RecordTransitionImageLayout(base, img_barrier, *image_state);
        validator.EnqueueValidateImageBarrierAttachment(barrier_loc, *this, img_barrier);
    }
    if (const auto tensor_barrier_dep_info = vku::FindStructInPNextChain<VkTensorDependencyInfoARM>(dep_info.pNext)) {
        const Location tensor_dep_info_loc(loc.function, vvl::Struct::VkTensorDependencyInfoARM, vvl::Field::pNext);
        for (uint32_t i = 0; i < tensor_barrier_dep_info->tensorMemoryBarrierCount; ++i) {
            const TensorBarrier barrier(tensor_barrier_dep_info->pTensorMemoryBarriers[i]);
            base.tensor_barriers.emplace_back(barrier);
        }
    }

    // Update event's execution dependency chain for pipeline barrier commands.
    // RecordBarriers2 is also used by WaitEvents2 so we need to check for specific commands.
    const bool is_pipeline_barrier = IsValueIn(
        loc.function, {vvl::Func::vkCmdPipelineBarrier, vvl::Func::vkCmdPipelineBarrier2, vvl::Func::vkCmdPipelineBarrier2KHR});
    if (is_pipeline_barrier) {
        UpdateEventWaitBarriers(dep_info);
    }
}

static void SetQueryState(const QueryObject& object, QueryState value, QueryMap* local_query_to_state_map) {
    (*local_query_to_state_map)[object] = value;
}

static void SetQueryStateMulti(VkQueryPool queryPool, uint32_t firstQuery, uint32_t queryCount, uint32_t perf_query_pass,
                               QueryState value, QueryMap* local_query_to_state_map) {
    for (uint32_t i = 0; i < queryCount; i++) {
        QueryObject query_obj = {queryPool, firstQuery + i, 0, perf_query_pass};
        (*local_query_to_state_map)[query_obj] = value;
    }
}

void CommandBufferSubState::RecordBeginQuery(const QueryObject& query_obj, const Location& loc) {
    query_updates.emplace_back([this, query_obj, loc](vvl::CommandBuffer& cb_state_arg, QueryUpdateState& query_update) {
        bool skip = false;
        // Need to enqueue validation before we update
        if (query_update.Validate()) {
            skip |= validator.ValidatePerformanceQuery(cb_state_arg, query_obj, loc, query_update);
            skip |= validator.VerifyQueryIsReset(cb_state_arg, query_obj, loc, query_update.perf_query_pass,
                                                 query_update.local_query_to_state_map);
        }

        SetQueryState(QueryObject(query_obj, query_update.perf_query_pass), QUERYSTATE_RUNNING,
                      query_update.local_query_to_state_map);
        return skip;
    });
}

void CommandBufferSubState::RecordEndQuery(const QueryObject& query_obj, const Location& loc) {
    query_updates.emplace_back([this, query_obj, loc](vvl::CommandBuffer& cb_state_arg, QueryUpdateState& query_update) {
        bool skip = false;
        if (query_update.Validate()) {
            auto query_pool_state = base.dev_data.Get<vvl::QueryPool>(query_obj.pool);
            ASSERT_AND_RETURN_SKIP(query_pool_state);
            if (query_pool_state->has_perf_scope_command_buffer && cb_state_arg.command_count != query_obj.end_command_index) {
                const LogObjectList objlist(cb_state_arg.Handle(), query_pool_state->Handle());
                skip |= validator.LogError(
                    "VUID-vkCmdEndQuery-queryPool-03227", objlist, loc,
                    "Query pool %s was created with a counter of scope "
                    "VK_PERFORMANCE_COUNTER_SCOPE_COMMAND_BUFFER_KHR but the end of the query is not the last "
                    "command in the command buffer %s.",
                    validator.FormatHandle(query_obj.pool).c_str(), validator.FormatHandle(cb_state_arg).c_str());
            }
        }

        SetQueryState(QueryObject(query_obj, query_update.perf_query_pass), QUERYSTATE_ENDED,
                      query_update.local_query_to_state_map);
        return skip;
    });
}

void CommandBufferSubState::RecordWriteTimestamp(const QueryObject& query_obj, const Location& loc) {
    query_updates.emplace_back([this, query_obj, loc](vvl::CommandBuffer& cb_state_arg, QueryUpdateState& query_update) {
        bool skip = false;
        if (query_update.Validate()) {
            skip |= validator.VerifyQueryIsReset(cb_state_arg, query_obj, loc, query_update.perf_query_pass,
                                                 query_update.local_query_to_state_map);
        }
        SetQueryState(QueryObject(query_obj, query_update.perf_query_pass), QUERYSTATE_ENDED,
                      query_update.local_query_to_state_map);
        return skip;
    });
}

void CommandBufferSubState::RecordEndQueries(VkQueryPool queryPool, uint32_t firstQuery, uint32_t queryCount) {
    query_updates.emplace_back(
        [queryPool, firstQuery, queryCount](vvl::CommandBuffer& cb_state_arg, QueryUpdateState& query_update) {
            SetQueryStateMulti(queryPool, firstQuery, queryCount, query_update.perf_query_pass, QUERYSTATE_ENDED,
                               query_update.local_query_to_state_map);
            return false;
        });
}

static QueryState GetLocalQueryState(const QueryMap* local_query_to_state_map, VkQueryPool queryPool, uint32_t queryIndex,
                                     uint32_t perf_query_pass) {
    QueryObject query = QueryObject(queryPool, queryIndex, 0, perf_query_pass);

    auto iter = local_query_to_state_map->find(query);
    if (iter != local_query_to_state_map->end()) return iter->second;

    return QUERYSTATE_UNKNOWN;
}

void CommandBufferSubState::RecordResetQueryPool(VkQueryPool queryPool, uint32_t firstQuery, uint32_t queryCount,
                                                 bool is_perf_query, const Location& loc) {
    query_updates.emplace_back(
        [queryPool, firstQuery, queryCount, is_perf_query, loc](vvl::CommandBuffer& cb_state_arg, QueryUpdateState& query_update) {
            bool skip = false;
            if (is_perf_query && query_update.Validate()) {
                const auto& state_data = cb_state_arg.dev_data;
                for (uint32_t i = 0; i < queryCount; i++) {
                    QueryState state = GetLocalQueryState(query_update.local_query_to_state_map, queryPool, firstQuery + i,
                                                          query_update.perf_query_pass);
                    if (state == QUERYSTATE_ENDED) {
                        const LogObjectList objlist(cb_state_arg.Handle(), queryPool);
                        skip |= state_data.LogError("VUID-vkCmdResetQueryPool-firstQuery-02862", objlist, loc,
                                                    "Query index %" PRIu32 " was begun and reset in the same command buffer.",
                                                    firstQuery + i);
                        break;
                    }
                }
            }
            SetQueryStateMulti(queryPool, firstQuery, queryCount, query_update.perf_query_pass, QUERYSTATE_RESET,
                               query_update.local_query_to_state_map);
            return skip;
        });
}

void CommandBufferSubState::RecordCopyQueryPoolResults(vvl::QueryPool& pool_state, vvl::Buffer&, uint32_t first_query,
                                                       uint32_t query_count, VkDeviceSize, VkDeviceSize, VkQueryResultFlags flags,
                                                       const Location& loc) {
    query_updates.emplace_back(
        [this, &pool_state, first_query, query_count, flags, loc](vvl::CommandBuffer& cb_state_arg,
                                                                  QueryUpdateState& query_update) {
            if (!query_update.Validate()) {
                return false;
            }
            bool skip = false;
            for (uint32_t i = 0; i < query_count; i++) {
                QueryState state = GetLocalQueryState(query_update.local_query_to_state_map, pool_state.VkHandle(), first_query + i,
                                                      query_update.perf_query_pass);
                QueryResultType result_type = pool_state.GetQueryResultType(state, flags);
                if (result_type != QUERYRESULT_SOME_DATA && result_type != QUERYRESULT_UNKNOWN) {
                    const LogObjectList objlist(cb_state_arg.Handle(), pool_state.Handle());
                    skip |= validator.LogError("VUID-vkCmdCopyQueryPoolResults-None-08752", objlist, loc,
                                               "Requesting a copy from query to buffer on %s query %" PRIu32 ": %s",
                                               validator.FormatHandle(pool_state.Handle()).c_str(), first_query + i,
                                               string_QueryResultType(result_type));
                }
            }
            skip |= validator.ValidateQueryPoolWasReset(pool_state, first_query, query_count, loc,
                                                        query_update.local_query_to_state_map, query_update.perf_query_pass);
            return skip;
        });
}

void CommandBufferSubState::RecordCopyQueryPoolResultsToMemory(vvl::QueryPool& pool_state, uint32_t first_query,
                                                               uint32_t query_count, VkQueryResultFlags flags,
                                                               const Location& loc) {
    query_updates.emplace_back(
        [this, &pool_state, first_query, query_count, flags, loc](vvl::CommandBuffer& cb_state_arg,
                                                                  QueryUpdateState& query_update) {
            if (!query_update.Validate()) {
                return false;
            }
            bool skip = false;
            for (uint32_t i = 0; i < query_count; i++) {
                QueryState state = GetLocalQueryState(query_update.local_query_to_state_map, pool_state.VkHandle(), first_query + i,
                                                      query_update.perf_query_pass);
                QueryResultType result_type = pool_state.GetQueryResultType(state, flags);
                if (result_type != QUERYRESULT_SOME_DATA && result_type != QUERYRESULT_UNKNOWN) {
                    const LogObjectList objlist(cb_state_arg.Handle(), pool_state.Handle());
                    skip |= validator.LogError("VUID-vkCmdCopyQueryPoolResultsToMemoryKHR-None-13084", objlist, loc,
                                               "Requesting a copy from query to memory on %s query %" PRIu32 ": %s",
                                               validator.FormatHandle(pool_state.Handle()).c_str(), first_query + i,
                                               string_QueryResultType(result_type));
                }
            }
            skip |= validator.ValidateQueryPoolWasReset(pool_state, first_query, query_count, loc,
                                                        query_update.local_query_to_state_map, query_update.perf_query_pass);
            return skip;
        });
}

void CommandBufferSubState::RecordWriteAccelerationStructuresProperties(VkQueryPool queryPool, uint32_t firstQuery,
                                                                        uint32_t accelerationStructureCount, const Location& loc) {
    query_updates.emplace_back([this, accelerationStructureCount, firstQuery, queryPool, loc](vvl::CommandBuffer& cb_state_arg,
                                                                                              QueryUpdateState& query_update) {
        bool skip = false;
        if (query_update.Validate()) {
            for (uint32_t i = 0; i < accelerationStructureCount; i++) {
                QueryObject query_obj = {queryPool, firstQuery + i, 0, query_update.perf_query_pass};
                skip |= validator.VerifyQueryIsReset(cb_state_arg, query_obj, loc, query_update.perf_query_pass,
                                                     query_update.local_query_to_state_map);
            }
        }
        SetQueryStateMulti(queryPool, firstQuery, accelerationStructureCount, query_update.perf_query_pass, QUERYSTATE_ENDED,
                           query_update.local_query_to_state_map);
        return skip;
    });
}

void CommandBufferSubState::RecordVideoInlineQueries(const VkVideoInlineQueryInfoKHR& query_info) {
    query_updates.emplace_back([query_info](vvl::CommandBuffer& cb_state_arg, QueryUpdateState& query_update) {
        for (uint32_t i = 0; i < query_info.queryCount; i++) {
            SetQueryState(QueryObject(query_info.queryPool, query_info.firstQuery + i), QUERYSTATE_ENDED,
                          query_update.local_query_to_state_map);
        }
        return false;
    });
}

void CommandBufferSubState::RecordBeginVideoCoding(vvl::VideoSession& vs_state, const VkVideoBeginCodingInfoKHR& begin_info,
                                                   const Location& loc) {
    if (begin_info.referenceSlotCount > 0) {
        std::vector<vvl::VideoReferenceSlot> expected_slots{};
        expected_slots.reserve(begin_info.referenceSlotCount);

        for (uint32_t i = 0; i < begin_info.referenceSlotCount; ++i) {
            if (begin_info.pReferenceSlots[i].slotIndex >= 0) {
                expected_slots.emplace_back(*validator.device_state, *vs_state.profile, begin_info.pReferenceSlots[i], false);
            }
        }

        // Enqueue submission time validation of DPB slots
        base.video_session_updates[vs_state.VkHandle()].emplace_back(
            [this, expected_slots, loc](const vvl::VideoSession* vs_state, vvl::VideoSessionDeviceState& dev_state,
                                        bool do_validate) {
                if (!do_validate) return false;
                bool skip = false;
                for (const auto& slot : expected_slots) {
                    if (!dev_state.IsSlotActive(slot.index)) {
                        skip |= validator.LogError("VUID-vkCmdBeginVideoCodingKHR-slotIndex-07239", vs_state->Handle(), loc,
                                                   "DPB slot index %" PRIu32 " is not active in %s.", slot.index,
                                                   validator.FormatHandle(*vs_state).c_str());
                    } else if (slot.resource && !dev_state.IsSlotPicture(slot.index, slot.resource)) {
                        skip |= validator.LogError("VUID-vkCmdBeginVideoCodingKHR-pPictureResource-07265", vs_state->Handle(), loc,
                                                   "DPB slot index %" PRIu32
                                                   " of %s is not currently associated with the specified "
                                                   "video picture resource: %s, layer %" PRIu32 ", offset (%s), extent (%s).",
                                                   slot.index, validator.FormatHandle(*vs_state).c_str(),
                                                   validator.FormatHandle(slot.resource.image_state->Handle()).c_str(),
                                                   slot.resource.range.baseArrayLayer,
                                                   string_VkOffset2D(slot.resource.coded_offset).c_str(),
                                                   string_VkExtent2D(slot.resource.coded_extent).c_str());
                    }
                }
                return skip;
            });
    }

    if (vs_state.IsEncode()) {
        vku::safe_VkVideoBeginCodingInfoKHR safe_begin_info(&begin_info);

        // Enqueue submission time validation of rate control state
        base.video_session_updates[vs_state.VkHandle()].emplace_back(
            [this, safe_begin_info, loc](const vvl::VideoSession* vs_state, vvl::VideoSessionDeviceState& dev_state,
                                         bool do_validate) {
                if (!do_validate) return false;
                return dev_state.ValidateRateControlState(validator, vs_state, safe_begin_info, loc);
            });
    }
}

void CommandBufferSubState::EnqueueVerifyVideoSessionInitialized(vvl::VideoSession& vs_state, const Location& loc,
                                                                 const char* vuid) {
    base.video_session_updates[vs_state.VkHandle()].emplace_back(
        [this, loc, vuid](const vvl::VideoSession* vs_state, vvl::VideoSessionDeviceState& dev_state, bool do_validate) {
            bool skip = false;
            if (!dev_state.IsInitialized()) {
                skip |= validator.LogError(vuid, vs_state->Handle(), loc, "Bound video session %s is uninitialized.",
                                           validator.FormatHandle(*vs_state).c_str());
            }
            return skip;
        });
}

void CommandBufferSubState::EnqueueVerifyVideoInlineQueryUnavailable(const VkVideoInlineQueryInfoKHR& query_info,
                                                                     vvl::Func command) {
    if (validator.disabled[query_validation]) {
        return;
    }
    query_updates.emplace_back([this, query_info, command](vvl::CommandBuffer& cb_state_arg, QueryUpdateState& query_update) {
        if (!query_update.Validate()) {
            return false;
        }
        bool skip = false;
        for (uint32_t i = 0; i < query_info.queryCount; i++) {
            QueryObject query_obj = {query_info.queryPool, query_info.firstQuery + i, query_update.perf_query_pass};
            skip |= validator.VerifyQueryIsReset(cb_state_arg, query_obj, command, query_update.perf_query_pass,
                                                 query_update.local_query_to_state_map);
        }
        return skip;
    });
}

void CommandBufferSubState::RecordControlVideoCoding(vvl::VideoSession& vs_state, const VkVideoCodingControlInfoKHR& control_info,
                                                     const Location& loc) {
    if ((control_info.flags & VK_VIDEO_CODING_CONTROL_RESET_BIT_KHR) == 0) {
        EnqueueVerifyVideoSessionInitialized(vs_state, loc, "VUID-vkCmdControlVideoCodingKHR-flags-07017");
    }
}

void CommandBufferSubState::RecordDecodeVideo(vvl::VideoSession& vs_state, const VkVideoDecodeInfoKHR& decode_info,
                                              const Location& loc) {
    EnqueueVerifyVideoSessionInitialized(vs_state, loc, "VUID-vkCmdDecodeVideoKHR-None-07011");

    if (vs_state.GetCodecOp() == VK_VIDEO_CODEC_OPERATION_DECODE_H264_BIT_KHR) {
        std::vector<vvl::VideoReferenceSlot> reference_slots{};
        reference_slots.reserve(decode_info.referenceSlotCount);
        for (uint32_t i = 0; i < decode_info.referenceSlotCount; ++i) {
            reference_slots.emplace_back(*validator.device_state, *vs_state.profile, decode_info.pReferenceSlots[i]);
        }

        // Enqueue submission time validation of picture kind (frame, top field, bottom field) for H.264
        base.video_session_updates[vs_state.VkHandle()].emplace_back(
            [this, reference_slots, loc](const vvl::VideoSession* vs_state, vvl::VideoSessionDeviceState& dev_state,
                                         bool do_validate) {
                if (!do_validate) return false;
                bool skip = false;
                const auto log_picture_kind_error = [&](const vvl::VideoReferenceSlot& slot, const char* vuid,
                                                        const char* picture_kind) -> bool {
                    return validator.LogError(vuid, vs_state->Handle(), loc,
                                              "DPB slot index %" PRIu32
                                              " of %s does not currently contain a %s with the specified "
                                              "video picture resource: %s, layer %" PRIu32 ", offset (%s), extent (%s).",
                                              slot.index, validator.FormatHandle(*vs_state).c_str(), picture_kind,
                                              validator.FormatHandle(slot.resource.image_state->Handle()).c_str(),
                                              slot.resource.range.baseArrayLayer,
                                              string_VkOffset2D(slot.resource.coded_offset).c_str(),
                                              string_VkExtent2D(slot.resource.coded_extent).c_str());
                };
                for (const auto& slot : reference_slots) {
                    if (slot.picture_id.IsFrame() &&
                        !dev_state.IsSlotPicture(slot.index, vvl::VideoPictureID::Frame(), slot.resource)) {
                        skip |= log_picture_kind_error(slot, "VUID-vkCmdDecodeVideoKHR-pDecodeInfo-07266", "frame");
                    }
                    if (slot.picture_id.ContainsTopField() &&
                        !dev_state.IsSlotPicture(slot.index, vvl::VideoPictureID::TopField(), slot.resource)) {
                        skip |= log_picture_kind_error(slot, "VUID-vkCmdDecodeVideoKHR-pDecodeInfo-07267", "top field");
                    }
                    if (slot.picture_id.ContainsBottomField() &&
                        !dev_state.IsSlotPicture(slot.index, vvl::VideoPictureID::BottomField(), slot.resource)) {
                        skip |= log_picture_kind_error(slot, "VUID-vkCmdDecodeVideoKHR-pDecodeInfo-07268", "bottom field");
                    }
                }
                return skip;
            });
    }

    if (vs_state.create_info.flags & VK_VIDEO_SESSION_CREATE_INLINE_QUERIES_BIT_KHR) {
        const auto inline_query_info = vku::FindStructInPNextChain<VkVideoInlineQueryInfoKHR>(decode_info.pNext);
        if (inline_query_info != nullptr && inline_query_info->queryPool != VK_NULL_HANDLE) {
            EnqueueVerifyVideoInlineQueryUnavailable(*inline_query_info, loc.function);
        }
    }
}

void CommandBufferSubState::RecordEncodeVideo(vvl::VideoSession& vs_state, const VkVideoEncodeInfoKHR& encode_info,
                                              const Location& loc) {
    EnqueueVerifyVideoSessionInitialized(vs_state, loc, "VUID-vkCmdEncodeVideoKHR-None-07012");

    // For encode sessions also verify encode quality level match for the bound parameters object
    if (vs_state.IsEncode() && base.bound_video_session_parameters) {
        if (!base.video_encode_quality_level.has_value()) {
            // If we already know the current encode quality level already at command buffer recording
            // time, because it was set in this command buffer, then that was already checked outside
            // so we only have to do submit-time validation if that's not the case
            base.video_session_updates[vs_state.VkHandle()].emplace_back(
                [this, vsp_state = base.bound_video_session_parameters, loc](
                    const vvl::VideoSession* vs_state, vvl::VideoSessionDeviceState& dev_state, bool do_validate) {
                    if (!do_validate) return false;
                    bool skip = false;
                    if (vsp_state->GetEncodeQualityLevel() != dev_state.GetEncodeQualityLevel()) {
                        const LogObjectList objlist(vs_state->Handle(), vsp_state->Handle());
                        skip |= validator.LogError("VUID-vkCmdEncodeVideoKHR-None-08318", objlist, loc,
                                                   "The currently configured encode quality level (%" PRIu32
                                                   ") for %s "
                                                   "does not match the encode quality level (%" PRIu32 ") %s was created with.",
                                                   dev_state.GetEncodeQualityLevel(), validator.FormatHandle(*vs_state).c_str(),
                                                   vsp_state->GetEncodeQualityLevel(), validator.FormatHandle(*vsp_state).c_str());
                    }
                    return skip;
                });
        }
    }

    if (vs_state.create_info.flags & VK_VIDEO_SESSION_CREATE_INLINE_QUERIES_BIT_KHR) {
        const auto inline_query_info = vku::FindStructInPNextChain<VkVideoInlineQueryInfoKHR>(encode_info.pNext);
        if (inline_query_info != nullptr && inline_query_info->queryPool != VK_NULL_HANDLE) {
            EnqueueVerifyVideoInlineQueryUnavailable(*inline_query_info, loc.function);
        }
    }
}

QueryMap CommandBufferSubState::GetLocalQueryMap(uint32_t perf_submit_pass) const {
    QueryMap local_query_to_state_map;
    QueryUpdateState query_update(QueryUpdateState::Mode::StateOnly, &local_query_to_state_map, perf_submit_pass, vvl::Func::Empty);
    for (auto& function : query_updates) {
        function(base, query_update);
    }
    return local_query_to_state_map;
}

void CommandBufferSubState::RetireQueries(uint32_t perf_submit_pass, const QuerySubmissionSnapshot& submission_snapshot) {
    auto is_query_updated_after = [&submission_snapshot](const QueryObject& query_object) {
        for (const auto& [snapshot_perf_submit_pass, snapshot_cb] : submission_snapshot) {
            if (query_object.perf_pass != snapshot_perf_submit_pass) {
                continue;
            }
            if (snapshot_cb->UpdatesQuery(query_object)) {
                return true;
            }
        }
        return false;
    };
    const QueryMap local_query_map = GetLocalQueryMap(perf_submit_pass);
    for (const auto& [query_object, query_state] : local_query_map) {
        if (is_query_updated_after(query_object)) {
            // Anything a later pending submission touches will be settled when that submission retires
            continue;
        } else if (query_state != QUERYSTATE_ENDED && query_state != QUERYSTATE_RESET) {
            continue;
        }

        if (auto query_pool_state = base.dev_data.Get<vvl::QueryPool>(query_object.pool)) {
            const QueryState new_state = (query_state == QUERYSTATE_ENDED) ? QUERYSTATE_AVAILABLE : QUERYSTATE_RESET;
            query_pool_state->SetQueryState(query_object.slot, query_object.perf_pass, new_state);
        }
    }
}

void CommandBufferSubState::Reset(const Location& loc) { ResetCBState(); }

void CommandBufferSubState::Destroy() { ResetCBState(); }

void CommandBufferSubState::ResetCBState() {
    // QFO Tranfser
    qfo_transfer_image_barriers.Reset();
    qfo_transfer_buffer_barriers.Reset();

    // VK_EXT_nested_command_buffer
    nesting_level = 0;

    // VK_EXT_custom_resolve
    custom_resolve.started = false;
    custom_resolve.used = false;
    custom_resolve.inherited_struct = false;
    custom_resolve.inherited_resolve = false;
    custom_resolve.color_formats.clear();
    custom_resolve.depth_format = VK_FORMAT_UNDEFINED;
    custom_resolve.stencil_format = VK_FORMAT_UNDEFINED;

    custom_primitive_restart_index = 0;

    fragment_density_offsets.clear();

    event_signal_states.clear();
    event_wait_barriers.clear();
    first_event_wait_commands.clear();

    // Submit time validation
    queue_submit_functions.clear();
    wait_event_submit_infos.clear();
    wait_event2_submit_infos.clear();
    cmd_execute_commands_functions.clear();
    query_updates.clear();

    // Inherited Viewport/Scissor
    used_viewport_scissor_count = 0;
    viewport.mask = 0;
    viewport.count_mask = 0;
    viewport.trashed_mask = 0;
    viewport.trashed_count = false;
    viewport.used_dynamic_count = false;
    viewport.inherited_depths.clear();
    scissor.mask = 0;
    scissor.count_mask = 0;
    scissor.trashed_mask = 0;
    scissor.trashed_count = false;
    scissor.used_dynamic_count = false;
}

static std::optional<WaitEventSubmitInfo> BuildSubmitTimeWaitInfo(const WaitEventSubmitInfo& secondary_wait,
                                                                  const EventSignalStateMap& primary_states) {
    WaitEventSubmitInfo wait = secondary_wait;
    bool all_signal_states_known = true;

    for (VkEvent event : secondary_wait.wait_events) {
        const EventSignalState* primary_state = vvl::Find(primary_states, event);
        const EventSignalState* secondary_state = vvl::Find(secondary_wait.signal_states, event);
        const EventSignalState* known_state = ResolveSecondarySignal(primary_state, secondary_state);

        // If secondary signal is not decisive, replace it with primary signal
        if (primary_state && (!secondary_state || known_state != secondary_state)) {
            wait.signal_states[event] = *primary_state;
        }
        if (known_state == nullptr) {
            all_signal_states_known = false;
        }
    }
    if (all_signal_states_known) {
        // Record-time validation already had enough information, no need to schedule submit-time validation
        return {};
    }
    return wait;
}

static std::optional<WaitEvent2SubmitInfo> BuildSubmitTimeWait2Info(const WaitEvent2SubmitInfo& secondary_wait,
                                                                    const EventSignalStateMap& primary_states) {
    const EventSignalState* primary_state = vvl::Find(primary_states, secondary_wait.wait_event);
    const EventSignalState* secondary_state = secondary_wait.signal_state.has_value() ? &*secondary_wait.signal_state : nullptr;
    const EventSignalState* known_state = ResolveSecondarySignal(primary_state, secondary_state);

    if (known_state) {
        // Record-time validation had enough information, no need to do submit-time
        return {};
    }
    WaitEvent2SubmitInfo wait = secondary_wait;
    // Secondary signal is not decisive (known_state is null), replace it with primary signal
    if (primary_state) {
        wait.signal_state = *primary_state;
    }
    return wait;
}

void CommandBufferSubState::RecordExecuteCommand(vvl::CommandBuffer& secondary_command_buffer, uint32_t, const Location&) {
    auto& secondary_sub_state = SubState(secondary_command_buffer);
    if (secondary_command_buffer.IsSecondary()) {
        nesting_level = std::max(nesting_level, secondary_sub_state.nesting_level + 1);
    }

    for (const WaitEventSubmitInfo& secondary_wait : secondary_sub_state.wait_event_submit_infos) {
        if (auto wait = BuildSubmitTimeWaitInfo(secondary_wait, event_signal_states)) {
            wait_event_submit_infos.emplace_back(std::move(*wait));
        }
    }
    for (const WaitEvent2SubmitInfo& secondary_wait : secondary_sub_state.wait_event2_submit_infos) {
        if (auto wait = BuildSubmitTimeWait2Info(secondary_wait, event_signal_states)) {
            wait_event2_submit_infos.emplace_back(std::move(*wait));
        }
    }
    UpdateEventSignalStates(event_signal_states, secondary_sub_state.event_signal_states);

    // We don't currently merge secondary wait barrier state precisely.
    // Use a simplified model that clears the current wait barrier state
    // and keeps only the secondary's final state.
    // NOTE: to validate more primary/secondary interactions, this can be
    // extended to replay secondary wait/barrier/reset commands.
    event_wait_barriers.clear();
    for (const auto& [event, wait_barrier_state] : secondary_sub_state.event_wait_barriers) {
        event_wait_barriers[event] = wait_barrier_state;
    }

    for (const auto& [event, wait_command] : secondary_sub_state.first_event_wait_commands) {
        first_event_wait_commands.insert({event, wait_command});
    }

    for (auto& function : secondary_sub_state.queue_submit_functions) {
        queue_submit_functions.push_back(function);
    }

    // State is trashed after executing secondary command buffers.
    // Importantly, this function runs after CoreChecks::PreCallValidateCmdExecuteCommands.
    viewport.trashed_mask = vvl::kU32Max;
    viewport.trashed_count = true;
    scissor.trashed_mask = vvl::kU32Max;
    scissor.trashed_count = true;

    // Add a query update that runs all the query updates that happen in the sub command buffer.
    // This avoids locking ambiguity because primary command buffers are locked when these
    // callbacks run, but secondary command buffers are not.
    const VkCommandBuffer sub_command_buffer = secondary_command_buffer.VkHandle();
    query_updates.emplace_back([sub_command_buffer](vvl::CommandBuffer& cb_state_arg, QueryUpdateState& query_state) {
        bool skip = false;
        auto secondary_cb_state_arg = cb_state_arg.dev_data.GetWrite<vvl::CommandBuffer>(sub_command_buffer);
        auto& secondary_sub_state_arg = SubState(*secondary_cb_state_arg);
        for (auto& function : secondary_sub_state_arg.query_updates) {
            skip |= function(*secondary_cb_state_arg, query_state);
        }
        return skip;
    });
}

void CommandBufferSubState::Submit(vvl::Queue& queue_state, const vvl::QueueSubmission& queue_submission, uint32_t cb_index) {
    for (auto& func : queue_submit_functions) {
        func(queue_state, queue_submission, cb_index);
    }

    // Update global vvl:Event state with signaling state at the end of the command buffer
    for (const auto& [event, signal_state] : event_signal_states) {
        if (auto event_state = base.dev_data.Get<vvl::Event>(event)) {
            if (signal_state.signaled) {
                const bool can_signal = !event_state->signaled || signal_state.was_reset;
                if (can_signal) {
                    event_state->signaled = true;
                    event_state->signal_src_stage_mask = signal_state.signal_src_stage_mask;
                    event_state->signal_dependency_info = signal_state.signal_dependency_info;
                    event_state->signaling_queue = queue_state.VkHandle();
                    event_state->last_signaling_command = signal_state.last_signaling_command;
                }
            } else {
                event_state->signaled = false;
                event_state->signal_src_stage_mask = VK_PIPELINE_STAGE_NONE;
                event_state->signal_dependency_info.reset();
                event_state->signaling_queue = VK_NULL_HANDLE;
                event_state->last_signaling_command = signal_state.last_signaling_command;  // CmdReset
            }
        }
    }

    // Update vvl::QueryPool with a query state at the end of the command buffer.
    // Ultimately, it tracks the final query state for the entire submission.
    {
        const QueryMap local_query_to_state_map = GetLocalQueryMap(queue_submission.perf_submit_pass);
        for (const auto& [query_object, query_state] : local_query_to_state_map) {
            auto query_pool_state = base.dev_data.Get<vvl::QueryPool>(query_object.pool);
            if (!query_pool_state) continue;
            query_pool_state->SetQueryState(query_object.slot, query_object.perf_pass, query_state);
        }
    }
}

void QueueSubState::PreSubmit(std::vector<vvl::QueueSubmission>& submissions) {
    for (auto& submission : submissions) {
        submit_time_tracker->ProcessQueueSubmission(VkHandle(), submission);

        // Register pending event wait commands
        for (const auto& cb_info : submission.cb_infos) {
            CommandBufferSubState& cb_sub_state = SubState(*cb_info.cb);
            for (const auto& [event, wait_command] : cb_sub_state.first_event_wait_commands) {
                submission.event_wait_commands.insert({event, wait_command});
            }
        }
    }
}

void QueueSubState::Retire(vvl::QueueSubmission& submission) {
    // Create snapshot of submission related information for queries (locks queue)
    // before locking command buffers below. This is to avoid lock inversion with
    // Queue::PostSubmit which also locks queue and then command buffers.
    CommandBufferSubState::QuerySubmissionSnapshot submission_snapshot;
    {
        auto guard = base.Lock();
        bool first_batch = true;
        for (const vvl::QueueSubmission& queue_submission : base.Submissions()) {
            // The current submission is still on the deque, so skip it
            if (first_batch) {
                first_batch = false;
                continue;
            }
            for (const vvl::CommandBufferSubmitInfo& cb_info : queue_submission.cb_infos) {
                submission_snapshot.emplace_back(queue_submission.perf_submit_pass, cb_info.cb);
            }
        }
    }

    for (vvl::CommandBufferSubmitInfo& cb_info : submission.cb_infos) {
        CommandBufferSubState& cb_sub_state = SubState(*cb_info.cb);
        auto cb_guard = cb_sub_state.base.WriteLock();
        for (vvl::CommandBuffer* secondary_cmd_buffer : cb_info.cb->linked_command_buffers) {
            CommandBufferSubState& secondary_sub_state = SubState(*secondary_cmd_buffer);
            auto secondary_guard = secondary_sub_state.base.WriteLock();
            secondary_sub_state.RetireQueries(submission.perf_submit_pass, submission_snapshot);
        }
        cb_sub_state.RetireQueries(submission.perf_submit_pass, submission_snapshot);
    }
}

RenderingAttachment::RenderingAttachment(const CoreChecks& validator, const vvl::CommandBuffer* cb_state,
                                         const VkRenderingInfo& rendering_info, const VkRenderingAttachmentInfo& info,
                                         RenderingAttachment::Type type, const LogObjectList& objlist, const Location& loc)
    : cb_state(cb_state), rendering_info(rendering_info), info(info), type(type), objlist(objlist), loc(loc) {
    image_view_state = validator.Get<vvl::ImageView>(info.imageView);
    resolve_view_state = validator.Get<vvl::ImageView>(info.resolveImageView);
}

LogObjectList RenderingAttachment::GetObjectList() const {
    LogObjectList attachment_objlist(objlist);
    if (image_view_state) {
        attachment_objlist.add(image_view_state->Handle(), image_view_state->image_state->Handle());
    }
    if (resolve_view_state) {
        attachment_objlist.add(resolve_view_state->Handle(), resolve_view_state->image_state->Handle());
    }
    return attachment_objlist;
}

LogObjectList RenderingAttachment::GetObjectList(const core::RenderingAttachment& other_attachment) const {
    LogObjectList objlist = GetObjectList();
    if (other_attachment.image_view_state) {
        objlist.add(other_attachment.image_view_state->Handle(), other_attachment.image_view_state->image_state->Handle());
    }
    if (other_attachment.resolve_view_state) {
        objlist.add(other_attachment.resolve_view_state->Handle(), other_attachment.resolve_view_state->image_state->Handle());
    }
    return objlist;
}

}  // namespace core
