/*
 * Copyright (c) 2019-2026 Valve Corporation
 * Copyright (c) 2019-2026 LunarG, Inc.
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

#include <vulkan/utility/vk_format_utils.h>
#include "sync/sync_command_buffer.h"
#include "error_message/error_location.h"
#include "sync/sync_reporting.h"
#include "sync/sync_validation.h"
#include "state_tracker/descriptor_sets.h"
#include "state_tracker/image_state.h"
#include "state_tracker/buffer_state.h"
#include "state_tracker/event_state.h"
#include "state_tracker/ray_tracing_state.h"
#include "state_tracker/render_pass_state.h"
#include "state_tracker/shader_module.h"
#include "state_tracker/pipeline_state.h"
#include "utils/hash_util.h"
#include "utils/image_utils.h"
#include "utils/text_utils.h"
#include "utils/vk_api_utils.h"

#include <algorithm>
#include <array>

using vvl::BufferDescriptor;
using vvl::DescriptorClass;
using vvl::ImageDescriptor;
using vvl::TexelDescriptor;

namespace syncval {

struct ShaderStageAccesses {
    SyncAccessIndex sampled_read;
    SyncAccessIndex storage_read;
    SyncAccessIndex storage_write;
    SyncAccessIndex uniform_read;
    SyncAccessIndex acceleration_structure_read;
};

// TODO: generate me
static ShaderStageAccesses GetShaderStageAccesses(VkShaderStageFlagBits shader_stage) {
    static const vvl::unordered_map<VkShaderStageFlagBits, ShaderStageAccesses> map = {
        // clang-format off
        {VK_SHADER_STAGE_VERTEX_BIT, {
            SYNC_VERTEX_SHADER_SHADER_SAMPLED_READ,
            SYNC_VERTEX_SHADER_SHADER_STORAGE_READ,
            SYNC_VERTEX_SHADER_SHADER_STORAGE_WRITE,
            SYNC_VERTEX_SHADER_UNIFORM_READ,
            SYNC_VERTEX_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT, {
            SYNC_TESSELLATION_CONTROL_SHADER_SHADER_SAMPLED_READ,
            SYNC_TESSELLATION_CONTROL_SHADER_SHADER_STORAGE_READ,
            SYNC_TESSELLATION_CONTROL_SHADER_SHADER_STORAGE_WRITE,
            SYNC_TESSELLATION_CONTROL_SHADER_UNIFORM_READ,
            SYNC_TESSELLATION_CONTROL_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT, {
            SYNC_TESSELLATION_EVALUATION_SHADER_SHADER_SAMPLED_READ,
            SYNC_TESSELLATION_EVALUATION_SHADER_SHADER_STORAGE_READ,
            SYNC_TESSELLATION_EVALUATION_SHADER_SHADER_STORAGE_WRITE,
            SYNC_TESSELLATION_EVALUATION_SHADER_UNIFORM_READ,
            SYNC_TESSELLATION_EVALUATION_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_GEOMETRY_BIT, {
            SYNC_GEOMETRY_SHADER_SHADER_SAMPLED_READ,
            SYNC_GEOMETRY_SHADER_SHADER_STORAGE_READ,
            SYNC_GEOMETRY_SHADER_SHADER_STORAGE_WRITE,
            SYNC_GEOMETRY_SHADER_UNIFORM_READ,
            SYNC_GEOMETRY_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_FRAGMENT_BIT, {
            SYNC_FRAGMENT_SHADER_SHADER_SAMPLED_READ,
            SYNC_FRAGMENT_SHADER_SHADER_STORAGE_READ,
            SYNC_FRAGMENT_SHADER_SHADER_STORAGE_WRITE,
            SYNC_FRAGMENT_SHADER_UNIFORM_READ,
            SYNC_FRAGMENT_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_COMPUTE_BIT, {
            SYNC_COMPUTE_SHADER_SHADER_SAMPLED_READ,
            SYNC_COMPUTE_SHADER_SHADER_STORAGE_READ,
            SYNC_COMPUTE_SHADER_SHADER_STORAGE_WRITE,
            SYNC_COMPUTE_SHADER_UNIFORM_READ,
            SYNC_COMPUTE_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_RAYGEN_BIT_KHR, {
            SYNC_RAY_TRACING_SHADER_SHADER_SAMPLED_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_WRITE,
            SYNC_RAY_TRACING_SHADER_UNIFORM_READ,
            SYNC_RAY_TRACING_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_ANY_HIT_BIT_KHR, {
            SYNC_RAY_TRACING_SHADER_SHADER_SAMPLED_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_WRITE,
            SYNC_RAY_TRACING_SHADER_UNIFORM_READ,
            SYNC_RAY_TRACING_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR, {
            SYNC_RAY_TRACING_SHADER_SHADER_SAMPLED_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_WRITE,
            SYNC_RAY_TRACING_SHADER_UNIFORM_READ,
            SYNC_RAY_TRACING_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_MISS_BIT_KHR, {
            SYNC_RAY_TRACING_SHADER_SHADER_SAMPLED_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_WRITE,
            SYNC_RAY_TRACING_SHADER_UNIFORM_READ,
            SYNC_RAY_TRACING_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_INTERSECTION_BIT_KHR, {
            SYNC_RAY_TRACING_SHADER_SHADER_SAMPLED_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_WRITE,
            SYNC_RAY_TRACING_SHADER_UNIFORM_READ,
            SYNC_RAY_TRACING_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_CALLABLE_BIT_KHR, {
            SYNC_RAY_TRACING_SHADER_SHADER_SAMPLED_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_READ,
            SYNC_RAY_TRACING_SHADER_SHADER_STORAGE_WRITE,
            SYNC_RAY_TRACING_SHADER_UNIFORM_READ,
            SYNC_RAY_TRACING_SHADER_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_TASK_BIT_EXT, {
            SYNC_TASK_SHADER_EXT_SHADER_SAMPLED_READ,
            SYNC_TASK_SHADER_EXT_SHADER_STORAGE_READ,
            SYNC_TASK_SHADER_EXT_SHADER_STORAGE_WRITE,
            SYNC_TASK_SHADER_EXT_UNIFORM_READ,
            SYNC_TASK_SHADER_EXT_ACCELERATION_STRUCTURE_READ,
        }},
        {VK_SHADER_STAGE_MESH_BIT_EXT, {
            SYNC_MESH_SHADER_EXT_SHADER_SAMPLED_READ,
            SYNC_MESH_SHADER_EXT_SHADER_STORAGE_READ,
            SYNC_MESH_SHADER_EXT_SHADER_STORAGE_WRITE,
            SYNC_MESH_SHADER_EXT_UNIFORM_READ,
            SYNC_MESH_SHADER_EXT_ACCELERATION_STRUCTURE_READ,
        }},
        // clang-format on
    };
    auto it = map.find(shader_stage);
    assert(it != map.end());
    return it->second;
}

static uint32_t GetVertexAccessSize(const VertexBindingState& vertex_binding) {
    uint32_t element_size = 0;
    for (const auto& [_, vertex_attrib] : vertex_binding.locations) {
        element_size = std::max(element_size, vertex_attrib.desc.offset + GetVertexInputFormatSize(vertex_attrib.desc.format));
    }
    return element_size;
}

static AccessRange MakeRangeForVertexData(VkDeviceSize offset, uint32_t first_vertex, uint32_t vertex_count,
                                          const VertexBindingState& vertex_binding) {
    const uint32_t element_size = GetVertexAccessSize(vertex_binding);
    const VkDeviceSize range_start = offset + (first_vertex * vertex_binding.desc.stride);
    VkDeviceSize range_size = 0;
    if (vertex_count > 0) {
        // Take into account stride between elements but not after the last element.
        range_size = (vertex_count - 1) * vertex_binding.desc.stride + element_size;
    }
    return MakeRange(range_start, range_size);
}

static AccessRange MakeRangeForIndexData(VkDeviceSize offset, uint32_t first_index, uint32_t index_count, uint32_t index_size) {
    const VkDeviceSize range_start = offset + (first_index * index_size);
    const VkDeviceSize range_size = index_count * index_size;
    return MakeRange(range_start, range_size);
}

static AccessRange MakeRange(const vvl::BufferView& buf_view_state) {
    return MakeRange(*buf_view_state.buffer_state.get(), buf_view_state.create_info.offset, buf_view_state.create_info.range);
}

static SyncAccessIndex GetSyncStageAccessIndexsByDescriptorSet(VkDescriptorType descriptor_type,
                                                               const spirv::ResourceInterfaceVariable& variable,
                                                               VkShaderStageFlagBits stage_flag) {
    if (!variable.IsAccessed()) {
        return SYNC_ACCESS_INDEX_NONE;
    }
    if (descriptor_type == VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT) {
        assert(stage_flag == VK_SHADER_STAGE_FRAGMENT_BIT);
        return SYNC_FRAGMENT_SHADER_INPUT_ATTACHMENT_READ;
    }
    const auto stage_accesses = GetShaderStageAccesses(stage_flag);

    if (descriptor_type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER || descriptor_type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC) {
        return stage_accesses.uniform_read;
    }
    if (descriptor_type == VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR ||
        descriptor_type == VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_NV ||
        descriptor_type == VK_DESCRIPTOR_TYPE_PARTITIONED_ACCELERATION_STRUCTURE_NV) {
        return stage_accesses.acceleration_structure_read;
    }

    // If the desriptorSet is writable, we don't need to care SHADER_READ. SHADER_WRITE is enough.
    // Because if write hazard happens, read hazard might or might not happen.
    // But if write hazard doesn't happen, read hazard is impossible to happen.
    if (variable.IsWrittenTo()) {
        return stage_accesses.storage_write;
    } else if (descriptor_type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE ||
               descriptor_type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER ||
               descriptor_type == VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER) {
        return stage_accesses.sampled_read;
    } else {
        if (variable.IsImage() && !variable.IsImageReadFrom()) {
            // only image descriptor was accessed, not the image data
            return SYNC_ACCESS_INDEX_NONE;
        }
        return stage_accesses.storage_read;
    }
}

SyncEnvironment::SyncEnvironment(const SyncValidator& validator, VkQueueFlags queue_flags, QueueId queue_id,
                                 VulkanTypedHandle handle, SyncEventsContext& events_context,
                                 const ResourceUsageInfoProvider& usage_info_provider)
    : validator(validator),
      queue_flags(queue_flags),
      queue_id(queue_id),
      handle(handle),
      events_context(events_context),
      usage_info_provider(usage_info_provider) {}

ReportedHazard::ReportedHazard(ResourceUsageTag tag, ResourceUsageTag prior_tag, SyncAccessIndex access,
                               SyncAccessIndex prior_access, SyncHazard hazard, VulkanTypedHandle resource)
    : tag(tag), prior_tag(prior_tag) {
    const std::array values{static_cast<uint64_t>(access), static_cast<uint64_t>(prior_access), static_cast<uint64_t>(hazard),
                            static_cast<uint64_t>(resource.type), resource.handle};
    hash = hash_util::Hash64(values.data(), values.size() * sizeof(uint64_t));
}

bool ReportedHazard::operator==(const ReportedHazard& other) const {
    return tag == other.tag && prior_tag == other.prior_tag && hash == other.hash;
}

bool ErrorReporter::ReportHazard(const HazardResult& hazard, VulkanTypedHandle resource, const LogObjectList& objlist,
                                 const Location& error_loc, const std::string& error) const {
    const HazardResult::HazardState& state = hazard.State();
    const ReportedHazard report{CommandTag(), state.prior_tag, state.access_index, state.prior_access_index,
                                state.hazard, resource};
    if (IsAlreadyReported(report)) {
        return false;
    }
    Collect(report);
    return validator.SyncError(hazard.Hazard(), objlist, error_loc, error);
}

bool ErrorReporter::ReportEventError(const SyncEventState& event_state, const char* vuid, const LogObjectList& objlist,
                                     const Location& error_loc, const std::string& message) const {
    const ReportedHazard report{CommandTag(), event_state.last_command_tag, SYNC_ACCESS_INDEX_NONE, SYNC_ACCESS_INDEX_NONE,
                                NONE,         event_state.event->Handle()};
    if (IsAlreadyReported(report)) {
        return false;
    }
    Collect(report);
    return validator.LogError(vuid, objlist, error_loc, "%s", message.c_str());
}

ResourceUsageTag ErrorReporter::CommandTag() const {
    if (IsReplay()) {
        return replay_tag;
    }
    // During recording the validated command gets the next tag
    const ResourceUsageTag next_tag = recording.GetTagCount();
    return next_tag;
}

bool ErrorReporter::IsAlreadyReported(ReportedHazard report) const {
    if (!IsReplay()) {
        // It's record time, all errors are reported
        return false;
    }
    // An invalid prior tag means a conflict within the same command (e.g. transition
    // vs load op). It may have been reported during recording, so no early exit here
    if (report.prior_tag != kInvalidTag) {
        if (report.prior_tag < base_tag) {
            // Prior command is not from this command buffer replay.
            // Record time validation could not report it
            return false;
        }
        report.prior_tag -= base_tag;
    }
    return recording.HasReportedHazard(report);
}

void ErrorReporter::Collect(ReportedHazard report) const {
    if (!new_hazards) {
        return;
    }
    // base_tag is nonzero here only during vkCmdExecuteCommands validation.
    // Convert the secondary's local tag to a primary local tag.
    // The prior tag already uses primary local tags
    report.tag += base_tag;

    new_hazards->push_back(report);
}

void CommandBufferContext::RecordReportedHazards(const std::vector<ReportedHazard>& new_hazards) const {
    if (new_hazards.empty()) {
        return;
    }
    if (!sync_state_.syncval_settings.record_time_validation) {
        return;
    }
    if (!NeedsCommandStorage()) {
        // The reports are needed only if the recorded commands are replayed
        return;
    }
    std::lock_guard lock(recording_->reported_hazards_mutex);
    vvl::Append(recording_->reported_hazards, new_hazards);
}

void CommandBufferContext::FinalizeRecording() {
    recording_->label_commands = cb_state_->GetLabelCommands();

    std::lock_guard lock(recording_->reported_hazards_mutex);
    // Secondary imports can leave the reports out of tag order
    auto less = [](const ReportedHazard& a, const ReportedHazard& b) { return a.tag < b.tag; };
    std::sort(recording_->reported_hazards.begin(), recording_->reported_hazards.end(), less);
}

bool CommandBufferRecording::HasReportedHazard(const ReportedHazard& report) const {
    std::lock_guard lock(reported_hazards_mutex);
    const auto [first, last] = std::equal_range(reported_hazards.begin(), reported_hazards.end(), report,
                                                [](const auto& a, const auto& b) { return a.tag < b.tag; });
    const bool already_reported = std::find(first, last, report) != last;
    return already_reported;
}

ResourceUsageInfo CommandBufferRecording::GetResourceUsageInfo(ResourceUsageTagEx tag_ex,
                                                               const DebugNameProvider* debug_name_provider) const {
    const ResourceUsageRecord& record = access_log[tag_ex.tag];
    ResourceUsageInfo info;
    info.command = record.command;
    info.command_seq = record.seq_num;
    info.sub_command_type = record.sub_command_type;
    info.subpass = record.subpass;
    info.command_buffer_reset_count = record.reset_count;
    info.cb_handle = record.recording->cb_handle;

    // Associated resource
    if (tag_ex.handle_index != vvl::kNoIndex32) {
        const auto& handle_records = record.recording->handles;

        // Command buffer can be in inconsistent state due to core validation errors.
        // In this case the goal is not to crash, no guarantees that the reported
        // information (handle index) makes sense.
        const bool valid_handle_index = tag_ex.handle_index < handle_records.size();

        if (valid_handle_index) {
            info.resource_handle = handle_records[tag_ex.handle_index].TypedHandle();
            info.image_barrier = record.recording->GetImageBarrier(record, tag_ex.handle_index);
        }
    }

    // Debug region name. Empty name means that we are not inside any debug region
    if (record.label_command_index != vvl::kNoIndex32) {
        if (debug_name_provider) {
            info.debug_region_name = debug_name_provider->GetDebugRegionName(record);
        } else {
            info.debug_region_name = vvl::CommandBuffer::GetDebugRegionName(label_commands, record.label_command_index);
        }
    }
    return info;
}

void CommandBufferRecording::Reset() {
    commands.clear();
    command_data.Reset();

    access_log.clear();
    handles.clear();
    label_commands.clear();
    secondary_recordings.clear();

    std::lock_guard lock(reported_hazards_mutex);
    reported_hazards.clear();
}

CommandBufferContext::CommandBufferContext(const SyncValidator& sync_validator, VkQueueFlags queue_flags, VulkanTypedHandle handle)
    : sync_state_(sync_validator),
      command_number_(0),
      reset_count_(0),
      cb_access_context_(sync_validator),
      current_context_(&cb_access_context_),
      events_context_(),
      environment_(sync_validator, queue_flags, kQueueIdInvalid, handle, events_context_, *this),
      current_renderpass_context_(),
      recording_(std::make_shared<CommandBufferRecording>()) {
    recording_->cb_handle = handle;
}

CommandBufferContext::CommandBufferContext(SyncValidator& sync_validator, vvl::CommandBuffer* cb_state)
    : CommandBufferContext(sync_validator, cb_state->GetQueueFlags(), cb_state->Handle()) {
    cb_state_ = cb_state;
    sync_state_.stats.AddCommandBufferContext();
}

// NOTE: Make sure the proxy doesn't outlive from, as the proxy is pointing directly to access contexts owned by from.
CommandBufferContext::CommandBufferContext(const CommandBufferContext& from, AsProxyContext dummy)
    : CommandBufferContext(from.sync_state_, from.cb_state_->GetQueueFlags(), from.cb_state_->Handle()) {
    // Copy only the needed fields out of from for a temporary, proxy command buffer context
    cb_state_ = from.cb_state_;
    recording_->access_log = from.recording_->access_log;
    command_number_ = from.command_number_;
    reset_count_ = from.reset_count_;

    recording_->handles = from.recording_->handles;
    sync_state_.stats.AddHandleRecord((uint32_t)from.recording_->handles.size());

    const AccessContext& from_context = from.GetCurrentAccessContext();

    // Construct a fully resolved single access context out of from
    cb_access_context_.ResolveFromContextRecursePrev(from_context);
    // The proxy has flatten the current render pass context (if any), but the async contexts are needed for hazard detection
    cb_access_context_.ImportAsyncContexts(from_context);

    events_context_.DeepCopy(from.events_context_);

    // The proxy uses the flattened access context instead of owning a render-pass context.
    sync_state_.stats.AddCommandBufferContext();
}

CommandBufferContext::~CommandBufferContext() {
    sync_state_.stats.RemoveCommandBufferContext();
    sync_state_.stats.RemoveHandleRecord((uint32_t)recording_->handles.size());
}

void CommandBufferContext::Reset() {
    sync_state_.stats.RemoveHandleRecord((uint32_t)recording_->handles.size());
    if (recording_.use_count() == 1) {
        recording_->Reset();
    } else {
        recording_ = std::make_shared<CommandBufferRecording>();
        recording_->cb_handle = cb_state_->Handle();
    }
    command_number_ = 0;
    reset_count_++;
    current_command_tag_ = vvl::kNoIndex32;
    cb_access_context_.Reset();
    current_context_ = &cb_access_context_;
    current_renderpass_context_ = nullptr;
    current_render_pass_instance_id_ = 0;
    events_context_.Clear();
    rendering_attachments_.clear();
    rendering_instance_.reset();
    rendering_view_gens_.clear();
}

const RenderingInstance& CommandBufferContext::BeginRenderingInstance(const VkRenderingInfo& rendering_info) {
    rendering_attachments_ = CollectAttachments(environment_.validator, rendering_info);
    rendering_instance_ = RenderingInstance{rendering_info.flags, rendering_info.renderArea, rendering_info.viewMask,
                                            rendering_info.colorAttachmentCount, rendering_attachments_ /*init span*/};

    // Secondary command import applies draws even when record validation is disabled,
    // so this rendering instance also needs view gens in that mode.
    rendering_instance_->InitViewGens(rendering_view_gens_);
    return *rendering_instance_;
}

void CommandBufferContext::EndRenderingInstance() {
    assert(rendering_instance_.has_value());
    const bool rendering_has_ended = (rendering_instance_->flags & VK_RENDERING_SUSPENDING_BIT) == 0;
    if (rendering_has_ended) {
        current_render_pass_instance_id_++;
    }
    rendering_attachments_.clear();
    rendering_instance_.reset();
    rendering_view_gens_.clear();
}

const VkRect2D* CommandBufferContext::GetCurrentRenderArea() const {
    if (rendering_instance_) {
        return &rendering_instance_->render_area;
    }
    if (current_renderpass_context_) {
        return &current_renderpass_context_->GetRenderArea();
    }
    return nullptr;
}

DescriptorAccesses CommandBufferContext::CollectDescriptorAccesses(VkPipelineBindPoint pipelineBindPoint) const {
    if (!sync_state_.syncval_settings.shader_accesses_heuristic) {
        return {};
    }
    const auto& last_bound_state = cb_state_->lastBound[ConvertToVvlBindPoint(pipelineBindPoint)];
    const vvl::Pipeline* pipeline = last_bound_state.pipeline_state;
    if (!pipeline) {
        return {};
    }
    const std::vector<LastBound::DescriptorSetSlot>& ds_slots = last_bound_state.ds_slots;

    DescriptorAccesses result;
    result.pipeline = pipeline;
    result.render_pass_instance_id = current_render_pass_instance_id_;
    result.subpass = current_renderpass_context_ ? current_renderpass_context_->GetCurrentSubpass() : vvl::kNoIndex32;
    if (const VkRect2D* render_area = GetCurrentRenderArea()) {
        result.render_area = *render_area;
    }

    for (const auto& stage_state : pipeline->stage_states) {
        if ((stage_state.GetStage() == VK_SHADER_STAGE_FRAGMENT_BIT && pipeline->RasterizationDisabled()) ||
            !stage_state.HasSpirv()) {
            continue;
        }
        for (const auto& variable : stage_state.entrypoint->resource_interface_variables) {
            if (variable.decorations.set >= ds_slots.size()) {
                continue;  // [core validation error]
            }
            const auto& ds_slot = ds_slots[variable.decorations.set];
            const auto* descriptor_set = ds_slot.ds_state.get();
            if (!descriptor_set) {
                continue;
            }
            const auto binding = descriptor_set->GetBinding(variable.decorations.binding);
            if (!binding) {
                continue;
            }
            // Validation based on static analysis of descriptors can produce false-positives.
            // This workaround disables validation for the descriptor array case.
            if (binding->count > 1) {
                continue;
            }
            const VkDescriptorType descriptor_type = binding->type;
            const VkShaderStageFlagBits stage_flag = stage_state.GetStage();
            const SyncAccessIndex sync_index = GetSyncStageAccessIndexsByDescriptorSet(descriptor_type, variable, stage_flag);
            if (sync_index == SYNC_ACCESS_INDEX_NONE) {
                continue;
            }
            auto make_descriptor_info = [&](const VulkanTypedHandle& resource_handle, uint32_t index) {
                ShaderAccessCommand::DescriptorInfo info;
                info.descriptor_set = descriptor_set;
                info.resource_handle = resource_handle;
                info.set = variable.decorations.set;
                info.descriptor_type = descriptor_type;
                info.binding = variable.decorations.binding;
                info.array_element = index;
                info.stage = stage_flag;
                return info;
            };
            for (uint32_t index = 0; index < binding->count; index++) {
                const auto* descriptor = binding->GetDescriptor(index);
                switch (descriptor->GetClass()) {
                    case DescriptorClass::ImageSampler:
                    case DescriptorClass::Image: {
                        // ImageSamplerDescriptor inherits from ImageDescriptor, so this cast works for both types
                        const auto* image_descriptor = static_cast<const ImageDescriptor*>(descriptor);
                        if (image_descriptor->Invalid()) {
                            continue;
                        }
                        const auto* image_view = image_descriptor->GetImageViewState();
                        if (image_view->is_depth_sliced) {
                            // NOTE: 2D ImageViews of VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT Images are not allowed in
                            // Descriptors, unless VK_EXT_image_2d_view_of_3d is supported, which it isn't at the moment.
                            // See: VUID 00343
                            continue;
                        }
                        ShaderAccessCommand::ImageViewAccess access;
                        access.info = make_descriptor_info(image_view->Handle(), index);
                        access.image_view = image_view;
                        access.image_layout = image_descriptor->GetImageLayout();
                        access.access_index = sync_index;
                        result.image_accesses.emplace_back(std::move(access));
                        break;
                    }
                    case DescriptorClass::TexelBuffer: {
                        const auto* texel_descriptor = static_cast<const TexelDescriptor*>(descriptor);
                        if (texel_descriptor->Invalid()) {
                            continue;
                        }
                        const auto* buffer_view = texel_descriptor->GetBufferViewState();
                        const auto* buffer = buffer_view->buffer_state.get();
                        ShaderAccessCommand::BufferAccess access;
                        access.info = make_descriptor_info(buffer_view->Handle(), index);
                        access.buffer = buffer;
                        access.range = MakeRange(*buffer_view);
                        access.access_index = sync_index;
                        result.buffer_accesses.emplace_back(std::move(access));
                        break;
                    }
                    case DescriptorClass::GeneralBuffer: {
                        const auto* buffer_descriptor = static_cast<const BufferDescriptor*>(descriptor);
                        if (buffer_descriptor->Invalid()) {
                            continue;
                        }
                        VkDeviceSize offset = buffer_descriptor->GetOffset();
                        if (vvl::IsDynamicDescriptor(descriptor_type)) {
                            const uint32_t dynamic_offset_index =
                                descriptor_set->GetDynamicOffsetIndexFromBinding(binding->binding);
                            if (dynamic_offset_index >= ds_slot.dynamic_offsets.size()) {
                                continue;  // [core validation error]
                            }
                            offset += ds_slot.dynamic_offsets[dynamic_offset_index];
                        }
                        const auto* buffer = buffer_descriptor->GetBufferState();
                        ShaderAccessCommand::BufferAccess access;
                        access.info = make_descriptor_info(buffer->Handle(), index);
                        access.buffer = buffer;
                        access.range = MakeRange(*buffer, offset, buffer_descriptor->GetRange());
                        access.access_index = sync_index;
                        result.buffer_accesses.emplace_back(std::move(access));
                        break;
                    }
                    case DescriptorClass::AccelerationStructure: {
                        const auto* accel_descriptor = static_cast<const vvl::AccelerationStructureDescriptor*>(descriptor);
                        if (accel_descriptor->Invalid()) {
                            continue;
                        }
                        const auto* acceleration_structure = accel_descriptor->GetAccelerationStructureStateKHR();
                        if (!acceleration_structure) {
                            continue;
                        }
                        const vvl::BufferAndOffset as_buffer = acceleration_structure->GetFirstValidBuffer(cb_state_->dev_data);
                        if (!as_buffer) {
                            continue;
                        }
                        ShaderAccessCommand::BufferAccess access;
                        access.info = make_descriptor_info(acceleration_structure->Handle(), index);
                        access.buffer = as_buffer.state;
                        access.range = MakeRange(*as_buffer.state, as_buffer.offset, acceleration_structure->GetSize());
                        access.access_index = sync_index;
                        result.buffer_accesses.emplace_back(std::move(access));
                        break;
                    }
                    default:
                        break;
                }
            }
        }
    }
    return result;
}

void CommandBufferContext::RecordShaderAccesses(ResourceUsageTag tag, DescriptorAccesses& descriptor_accesses) {
    descriptor_accesses.RegisterResources(*this, tag);
    const ShaderAccessCommand command = descriptor_accesses.MakeCommand();
    const auto& settings = sync_state_.syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(GetSyncEnvironment(), tag, GetCurrentAccessContext());
    }
    StoreCommand(tag, command);
}

VertexInputAccesses CommandBufferContext::CollectVertexAccesses(uint32_t first_vertex, uint32_t vertex_count) const {
    const vvl::Pipeline* pipeline = cb_state_->GetLastBoundGraphics().pipeline_state;
    if (!pipeline) {
        return {};
    }
    VertexInputAccesses result;
    result.pipeline = pipeline;
    result.access_index = SYNC_VERTEX_ATTRIBUTE_INPUT_VERTEX_ATTRIBUTE_READ;

    const auto& binding_buffers = cb_state_->current_vertex_buffer_binding_info;
    const auto& vertex_bindings = pipeline->IsDynamic(CB_DYNAMIC_STATE_VERTEX_INPUT_EXT)
                                      ? cb_state_->dynamic_state_value.vertex_bindings
                                      : pipeline->vertex_input_state->bindings;

    for (const auto& [_, binding_state] : vertex_bindings) {
        const auto& binding_desc = binding_state.desc;
        if (binding_desc.inputRate != VK_VERTEX_INPUT_RATE_VERTEX) {
            // TODO: add support to determine range of instance level attributes
            continue;
        }
        if (const vvl::VertexBufferBinding* vertex_buffer = vvl::Find(binding_buffers, binding_desc.binding)) {
            // TODO - Handle https://gitlab.khronos.org/vulkan/Vulkan-ValidationLayers/-/issues/45
            const auto buffer = sync_state_.Get<vvl::Buffer>(vertex_buffer->Buffer());
            if (!buffer) {
                continue;  // also skips if using nullDescriptor
            }
            const VkDeviceSize offset = vertex_buffer->BufferOffset();
            const AccessRange range = MakeRangeForVertexData(offset, first_vertex, vertex_count, binding_state);
            result.accesses.emplace_back(VertexInputCommand::Access{buffer.get(), range});
        }
    }
    return result;
}

VertexInputAccesses CommandBufferContext::CollectIndexAccesses(uint32_t first_index, uint32_t index_count) const {
    const vvl::Pipeline* pipeline = cb_state_->GetLastBoundGraphics().pipeline_state;
    const auto& index_binding = cb_state_->index_buffer_binding;
    // TODO - Handle https://gitlab.khronos.org/vulkan/Vulkan-ValidationLayers/-/issues/45
    const auto index_buffer = sync_state_.Get<vvl::Buffer>(index_binding.Buffer());
    if (!index_buffer) {
        return {};
    }
    const uint32_t index_size = IndexTypeByteSize(index_binding.index_type);
    const VkDeviceSize offset = index_binding.BufferOffset();
    const AccessRange range = MakeRangeForIndexData(offset, first_index, index_count, index_size);

    VertexInputAccesses result;
    result.pipeline = pipeline;
    result.access_index = SYNC_INDEX_INPUT_INDEX_READ;
    result.accesses.emplace_back(VertexInputCommand::Access{index_buffer.get(), range});
    // TODO: Shader instrumentation support is needed to read index buffer content and determine
    // the range of accessed vertices. This is an expensive scan and likely has to be off by default.
    return result;
}

MultiDrawVertexInputAccesses CommandBufferContext::CollectMultiDrawVertexAccesses(uint32_t draw_count,
                                                                                  const VkMultiDrawInfoEXT* draw_info,
                                                                                  uint32_t stride) const {
    const vvl::Pipeline* pipeline = cb_state_->GetLastBoundGraphics().pipeline_state;
    if (!pipeline) {
        return {};
    }
    MultiDrawVertexInputAccesses result;
    result.pipeline = pipeline;
    result.access_index = SYNC_VERTEX_ATTRIBUTE_INPUT_VERTEX_ATTRIBUTE_READ;

    const auto& binding_buffers = cb_state_->current_vertex_buffer_binding_info;
    const auto& vertex_bindings = pipeline->IsDynamic(CB_DYNAMIC_STATE_VERTEX_INPUT_EXT)
                                      ? cb_state_->dynamic_state_value.vertex_bindings
                                      : pipeline->vertex_input_state->bindings;

    for (const auto& [_, binding_state] : vertex_bindings) {
        const auto& binding_desc = binding_state.desc;
        if (binding_desc.inputRate != VK_VERTEX_INPUT_RATE_VERTEX) {
            // TODO: add support to determine range of instance level attributes
            continue;
        }
        if (const vvl::VertexBufferBinding* vertex_buffer = vvl::Find(binding_buffers, binding_desc.binding)) {
            const auto buffer = sync_state_.Get<vvl::Buffer>(vertex_buffer->Buffer());
            if (!buffer) {
                continue;  // also skips if using nullDescriptor
            }
            const VkDeviceSize offset = vertex_buffer->BufferOffset();
            const uint32_t access_size = GetVertexAccessSize(binding_state);
            result.bindings.emplace_back(
                MultiDrawVertexInputCommand::Binding{buffer.get(), offset, binding_desc.stride, access_size});
        }
    }
    if (result.bindings.empty()) {
        return {};
    }
    result.draws.reserve(draw_count);
    const auto* bytes = reinterpret_cast<const uint8_t*>(draw_info);
    for (uint32_t i = 0; i < draw_count; i++) {
        const auto& draw = *reinterpret_cast<const VkMultiDrawInfoEXT*>(bytes + size_t(i) * stride);
        result.draws.push_back({draw.firstVertex, draw.vertexCount});
    }
    return result;
}

MultiDrawVertexInputAccesses CommandBufferContext::CollectMultiDrawIndexAccesses(uint32_t draw_count,
                                                                                 const VkMultiDrawIndexedInfoEXT* draw_info,
                                                                                 uint32_t stride) const {
    const vvl::Pipeline* pipeline = cb_state_->GetLastBoundGraphics().pipeline_state;
    const auto& index_binding = cb_state_->index_buffer_binding;
    const auto index_buffer = sync_state_.Get<vvl::Buffer>(index_binding.Buffer());
    if (!index_buffer) {
        return {};
    }
    const uint32_t index_size = IndexTypeByteSize(index_binding.index_type);
    const VkDeviceSize offset = index_binding.BufferOffset();

    MultiDrawVertexInputAccesses result;
    result.pipeline = pipeline;
    result.access_index = SYNC_INDEX_INPUT_INDEX_READ;
    result.bindings.emplace_back(MultiDrawVertexInputCommand::Binding{index_buffer.get(), offset, index_size, index_size});

    result.draws.reserve(draw_count);
    const auto* bytes = reinterpret_cast<const uint8_t*>(draw_info);
    for (uint32_t i = 0; i < draw_count; i++) {
        const auto& draw = *reinterpret_cast<const VkMultiDrawIndexedInfoEXT*>(bytes + size_t(i) * stride);
        result.draws.push_back({draw.firstIndex, draw.indexCount});
    }
    // TODO: Shader instrumentation support is needed to read index buffer content and determine
    // the range of accessed vertices. This is an expensive scan and likely has to be off by default.
    return result;
}

static bool IsStencilWriteable(const LastBound& last_bound_state) {
    if (!last_bound_state.IsStencilTestEnable()) {
        return false;
    }
    auto is_writable = [&last_bound_state](const VkStencilOpState& ops) -> bool {
        if (ops.writeMask == 0) {
            return false;
        }
        // If compareOp is ALWAYS then failOp never runs (no writes possible)
        const bool ignore_fail_op = (ops.compareOp == VK_COMPARE_OP_ALWAYS);

        // If compareOp is NEVER then passOp never runs (no writes possible)
        const bool ignore_pass_op = (ops.compareOp == VK_COMPARE_OP_NEVER);

        // If depth test is not enabled then depthFailOp never runs (no writes possible)
        const bool ignore_depth_fail_op = !last_bound_state.IsDepthTestEnable();

        const bool is_read = (ops.failOp == VK_STENCIL_OP_KEEP || ignore_fail_op) &&
                             (ops.passOp == VK_STENCIL_OP_KEEP || ignore_pass_op) &&
                             (ops.depthFailOp == VK_STENCIL_OP_KEEP || ignore_depth_fail_op);
        return !is_read;
    };
    const VkStencilOpState front_ops = last_bound_state.GetStencilOpStateFront();
    const VkStencilOpState back_ops = last_bound_state.GetStencilOpStateBack();
    return is_writable(front_ops) || is_writable(back_ops);
}

DrawAttachmentCommand CommandBufferContext::GetDrawAttachmentCommand() const {
    const auto& last_bound_state = cb_state_->GetLastBoundGraphics();
    const auto* pipeline = last_bound_state.pipeline_state;

    // Draws in a secondary command buffer can write to the primary's render-pass attachments.
    // We don't track those writes yet. Store a null pipeline so replay also skips
    // tracking them, even when the primary's render-pass context becomes available.
    if (!current_renderpass_context_ && !rendering_instance_) {
        pipeline = nullptr;
    }

    uint32_t color_write_enabled_mask = 0;
    if (pipeline) {
        for (const uint32_t location : pipeline->fs_writable_output_location_list) {
            if (location < 32 && last_bound_state.GetColorWriteMask(location) != 0 &&
                last_bound_state.IsColorWriteEnabled(location)) {
                color_write_enabled_mask |= 1u << location;
            }
        }
    }

    return {pipeline,
            current_renderpass_context_.get(),
            GetRenderingInstance(),
            current_render_pass_instance_id_,
            color_write_enabled_mask,
            pipeline && last_bound_state.IsDepthWriteEnable(),
            pipeline && IsStencilWriteable(last_bound_state)};
}

VkImageAspectFlags CommandBufferContext::GetAttachmentAspectsToClear(VkImageAspectFlags clear_aspect_mask,
                                                                     const vvl::ImageView& attachment_view) const {
    // Check if clear request is valid.
    const bool clear_color = (clear_aspect_mask & VK_IMAGE_ASPECT_COLOR_BIT) != 0;
    const bool clear_depth = (clear_aspect_mask & VK_IMAGE_ASPECT_DEPTH_BIT) != 0;
    const bool clear_stencil = (clear_aspect_mask & VK_IMAGE_ASPECT_STENCIL_BIT) != 0;
    if (!clear_color && !clear_depth && !clear_stencil) {
        return 0;  // nothing to clear
    }
    if (clear_color && (clear_depth || clear_stencil)) {
        return 0;  // according to spec it's not allowed
    }

    // Color aspects to clear
    if (clear_color) {
        // The image view aspect mask is used only for color attachment.
        // For depth/stencil attachment, it is ignored according to the spec.
        const VkImageAspectFlags view_aspect_mask = attachment_view.normalized_subresource_range.aspectMask;
        return view_aspect_mask & kColorAspects;
    }

    // Depth-stencil aspects to clear
    bool has_depth_attachment = false;
    bool has_stencil_attachment = false;
    if (rendering_instance_) {
        for (size_t i = rendering_instance_->color_attachment_count; i < rendering_instance_->attachments.size(); i++) {
            const RenderingAttachment& attachment = rendering_instance_->attachments[i];
            has_depth_attachment |= attachment.type == AttachmentType::kDepth;
            has_stencil_attachment |= attachment.type == AttachmentType::kStencil;
        }
    } else if (current_renderpass_context_) {
        const auto& rp_create_info = current_renderpass_context_->GetRenderPassState()->create_info;
        const auto& subpass = rp_create_info.pSubpasses[current_renderpass_context_->GetCurrentSubpass()];
        if (subpass.pDepthStencilAttachment) {
            const uint32_t attachment = subpass.pDepthStencilAttachment->attachment;
            if (attachment < rp_create_info.attachmentCount) {
                const VkFormat ds_format = rp_create_info.pAttachments[attachment].format;
                has_depth_attachment = vkuFormatHasDepth(ds_format);
                has_stencil_attachment = vkuFormatHasStencil(ds_format);
            }
        }
    }
    VkImageAspectFlags ds_aspects_to_clear = VK_IMAGE_ASPECT_NONE;
    if (clear_depth && has_depth_attachment) {
        ds_aspects_to_clear |= VK_IMAGE_ASPECT_DEPTH_BIT;
    }
    if (clear_stencil && has_stencil_attachment) {
        ds_aspects_to_clear |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }
    return ds_aspects_to_clear;
}

std::vector<ClearAttachmentsCommand::Attachment> CommandBufferContext::CollectClearAttachments(
    vvl::span<const VkClearAttachment> clear_attachments) const {
    std::vector<ClearAttachmentsCommand::Attachment> attachments;
    attachments.reserve(clear_attachments.size());
    for (const VkClearAttachment& clear_attachment : clear_attachments) {
        const vvl::ImageView* attachment_view = nullptr;
        if (current_renderpass_context_) {
            attachment_view = current_renderpass_context_->GetClearAttachmentView(clear_attachment);
        } else if (rendering_instance_) {
            attachment_view = rendering_instance_->GetClearAttachmentView(clear_attachment);
        }
        if (!attachment_view) {
            continue;
        }
        const VkImageAspectFlags effective_aspects = GetAttachmentAspectsToClear(clear_attachment.aspectMask, *attachment_view);
        if (!effective_aspects) {
            continue;
        }
        attachments.push_back({attachment_view, clear_attachment.aspectMask, effective_aspects, clear_attachment.colorAttachment});
    }
    return attachments;
}

QueueId CommandBufferContext::GetQueueId() const { return kQueueIdInvalid; }

ResourceUsageTag CommandBufferContext::RecordBeginRenderPass(
    vvl::Func command, const vvl::RenderPass& rp_state, const VkRect2D& render_area,
    const std::vector<std::shared_ptr<const vvl::ImageView>>& attachment_views) {
    const ResourceUsageTag barrier_tag = NextCommandTag(command, SubCommandType::kSubpassTransition, 0);
    AddCommandHandle(barrier_tag, rp_state.Handle());
    NextSubCommandTag(command, SubCommandType::kLoadOp, 0);
    current_renderpass_context_ =
        std::make_unique<RenderPassAccessContext>(rp_state, render_area, environment_.queue_flags, attachment_views,
                                                  cb_access_context_, current_render_pass_instance_id_, environment_.queue_id);
    current_context_ = &current_renderpass_context_->CurrentContext();
    return barrier_tag;
}

ResourceUsageTag CommandBufferContext::RecordNextSubpass(vvl::Func command) {
    if (!current_renderpass_context_->AdvanceSubpass()) {
        return kInvalidTag;
    }
    current_context_ = &current_renderpass_context_->CurrentContext();

    const uint32_t this_subpass = current_renderpass_context_->GetCurrentSubpass();
    const uint32_t previous_subpass = this_subpass - 1;

    auto resolve_tag = NextCommandTag(command, SubCommandType::kResolveOp, previous_subpass);
    AddCommandHandle(resolve_tag, current_renderpass_context_->GetRenderPassState()->Handle());
    NextSubCommandTag(command, SubCommandType::kStoreOp, previous_subpass);
    NextSubCommandTag(command, SubCommandType::kSubpassTransition, this_subpass);
    NextSubCommandTag(command, SubCommandType::kLoadOp, this_subpass);
    return resolve_tag;
}

ResourceUsageTag CommandBufferContext::RecordEndRenderPass(vvl::Func command) {
    const uint32_t current_subpass = current_renderpass_context_->GetCurrentSubpass();
    auto store_tag = NextCommandTag(command, SubCommandType::kStoreOp, current_subpass);
    AddCommandHandle(store_tag, current_renderpass_context_->GetRenderPassState()->Handle());
    NextSubCommandTag(command, SubCommandType::kSubpassTransition);
    current_context_ = &cb_access_context_;
    current_render_pass_instance_id_++;
    return store_tag;
}

void CommandBufferContext::RecordDestroyEvent(vvl::Event* event_state) { events_context_.Destroy(event_state); }

bool CommandBufferContext::NeedsCommandStorage() const {
    const auto& settings = sync_state_.syncval_settings;
    return settings.full_validation || (settings.record_time_validation && !cb_state_->IsPrimary());
}

void CommandBufferContext::StoreBarriersForReporting(vvl::span<const BarrierSet> barrier_sets) {
    vvl::Append(recording_->command_data.barrier_sets, barrier_sets);
}

const SyncImageBarrier* CommandBufferRecording::GetImageBarrier(const ResourceUsageRecord& record, uint32_t handle_index) const {
    if (!IsValueIn(record.command,
                   {vvl::Func::vkCmdPipelineBarrier, vvl::Func::vkCmdPipelineBarrier2, vvl::Func::vkCmdPipelineBarrier2KHR,
                    vvl::Func::vkCmdWaitEvents, vvl::Func::vkCmdWaitEvents2, vvl::Func::vkCmdWaitEvents2KHR})) {
        return nullptr;
    }
    if (handle_index >= handles.size()) {
        return nullptr;
    }
    const uint32_t barrier_set_index = handles[handle_index].index;
    if (barrier_set_index >= command_data.barrier_sets.size()) {
        return nullptr;
    }
    for (const SyncImageBarrier& barrier : command_data.barrier_sets[barrier_set_index].image_barriers) {
        if (barrier.handle_index == handle_index) {
            return &barrier;
        }
    }
    return nullptr;
}

void CommandBufferContext::RecordExecutedCommandBuffer(const CommandBufferContext& recorded_cb_context) {
    const ResourceUsageTag base_tag = recording_->GetTagCount();

    // The errors reported while recording the secondary command buffer
    if (NeedsCommandStorage()) {
        std::vector<ReportedHazard> reports;
        {
            std::lock_guard lock(recorded_cb_context.recording_->reported_hazards_mutex);
            reports = recorded_cb_context.recording_->reported_hazards;
        }
        if (!reports.empty()) {
            std::lock_guard lock(recording_->reported_hazards_mutex);
            for (ReportedHazard report : reports) {
                report.tag += base_tag;
                if (report.prior_tag != kInvalidTag) {
                    report.prior_tag += base_tag;
                }
                recording_->reported_hazards.push_back(report);
            }
        }
    }

    ImportRecordedAccessLog(recorded_cb_context);

    auto import_common = [this](const auto& storage, const CommandData& recorded_command_data, ResourceUsageTag tag) {
        const auto command = storage.MakeCommand(recorded_command_data);
        if (sync_state_.syncval_settings.record_time_validation) {
            command.Apply(environment_, tag, *current_context_);
        }
        StoreCommand(tag, command);
    };
    auto import_draw = [this](const auto& storage, const CommandData& recorded_command_data, ResourceUsageTag tag) {
        auto command = storage.MakeCommand(recorded_command_data, current_renderpass_context_.get(), GetRenderingInstance());
        const uint32_t subpass = current_renderpass_context_ ? current_renderpass_context_->GetCurrentSubpass() : vvl::kNoIndex32;
        command.shader_accesses.render_pass_instance_id = current_render_pass_instance_id_;
        command.shader_accesses.subpass = subpass;
        if (const VkRect2D* render_area = GetCurrentRenderArea()) {
            command.shader_accesses.render_area = *render_area;
        }
        command.attachment_accesses.render_pass_instance_id = current_render_pass_instance_id_;
        if (sync_state_.syncval_settings.record_time_validation) {
            command.Apply(environment_, tag, *current_context_);
        }
        StoreCommand(tag, command);
    };

    const CommandBufferRecording& recording = recorded_cb_context.GetRecording();
    const CommandData& command_data = recording.command_data;
    for (const CommandEntry& entry : recording.commands) {
        const ResourceUsageTag tag = base_tag + entry.tag;
        const uint32_t index = entry.command_ref.index;

        switch (entry.command_ref.type) {
            case CommandType::kBufferCopy: {
                import_common(command_data.buffer_copy_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kBufferAccess: {
                import_common(command_data.buffer_access_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kImageCopy: {
                import_common(command_data.image_copy_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kBufferImageCopy: {
                import_common(command_data.buffer_image_copy_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kImageBlit: {
                import_common(command_data.image_blit_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kImageResolve: {
                import_common(command_data.image_resolve_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kImageClear: {
                import_common(command_data.image_clear_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kPipelineBarrier: {
                import_common(command_data.barrier_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kSetEvent: {
                import_common(command_data.set_event_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kResetEvent: {
                import_common(command_data.reset_event_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kWaitEvents: {
                import_common(command_data.wait_events_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kBeginRendering: {
                auto command = command_data.begin_rendering_commands[index].MakeCommand(command_data);
                command.render_pass_instance_id = current_render_pass_instance_id_;
                command.rendering_instance.InitViewGens(rendering_view_gens_);
                rendering_instance_ = command.rendering_instance;
                if (sync_state_.syncval_settings.record_time_validation) {
                    command.Apply(environment_, tag, *current_context_);
                }
                StoreCommand(tag, command);
                continue;
            }
            case CommandType::kEndRendering: {
                if (!rendering_instance_) {
                    continue;
                }
                const EndRenderingCommand command{*rendering_instance_, current_render_pass_instance_id_};
                if (sync_state_.syncval_settings.record_time_validation) {
                    command.Apply(environment_, tag, *current_context_);
                }
                StoreCommand(tag, command);
                EndRenderingInstance();
                continue;
            }
            case CommandType::kBeginRenderPass:
            case CommandType::kNextSubpass:
            case CommandType::kEndRenderPass: {
                // [core validation check]: these commands are invalid in secondary command buffers
                continue;
            }
            case CommandType::kShaderAccess: {
                import_common(command_data.shader_access_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kDispatchIndirect: {
                import_common(command_data.dispatch_indirect_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kTraceRays: {
                import_common(command_data.trace_rays_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kDraw: {
                import_draw(command_data.draw_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kDrawMulti: {
                import_draw(command_data.draw_multi_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kDrawIndirect: {
                import_draw(command_data.draw_indirect_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kDrawIndirectCount: {
                import_draw(command_data.draw_indirect_count_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kDrawMeshTasks: {
                import_draw(command_data.draw_mesh_tasks_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kBuildAccelerationStructures: {
                import_common(command_data.build_acceleration_structures_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kAccelerationStructureCopy: {
                import_common(command_data.acceleration_structure_copy_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kVideoDecode: {
                import_common(command_data.video_decode_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kVideoEncode: {
                import_common(command_data.video_encode_commands[index], command_data, tag);
                continue;
            }
            case CommandType::kClearAttachments: {
                auto command = command_data.clear_attachments_commands[index].MakeCommand(command_data);
                command.render_pass_instance_id = current_render_pass_instance_id_;
                if (sync_state_.syncval_settings.record_time_validation) {
                    command.Apply(environment_, tag, *current_context_);
                }
                StoreCommand(tag, command);
                continue;
            }
            case CommandType::kQueryCopy: {
                import_common(command_data.query_copy_commands[index], command_data, tag);
                continue;
            }
        }
        assert(false);
    }
}

void CommandBufferContext::ImportRecordedAccessLog(const CommandBufferContext& recorded_context) {
    recording_->secondary_recordings.emplace_back(recorded_context.recording_);

    const size_t first_imported_record_index = recording_->access_log.size();
    vvl::Append(recording_->access_log, recorded_context.recording_->access_log);

    const size_t recorded_label_command_count = recorded_context.cb_state_->GetLabelCommands().size();
    const bool use_proxy = !proxy_label_commands_.empty();
    const auto& label_commands = use_proxy ? proxy_label_commands_ : cb_state_->GetLabelCommands();

    // The secondary's labels have already been appended:
    // a) to proxy_label_commands_ during validation: SyncValidator::PreCallValidateCmdExecuteCommands
    // b) to the primary label commands during recording: CommandBuffer::RecordExecuteCommands
    assert(label_commands.size() >= recorded_label_command_count);
    const uint32_t label_command_offset = static_cast<uint32_t>(label_commands.size() - recorded_label_command_count);

    // Adjust label command indices for imported log records
    if (!label_commands.empty()) {
        for (size_t i = 0; i < recorded_context.recording_->access_log.size(); i++) {
            ResourceUsageRecord& imported_record = recording_->access_log[first_imported_record_index + i];

            if (imported_record.label_command_index == vvl::kNoIndex32) {
                // repeat the last label command from the primary
                imported_record.label_command_index = (label_command_offset == 0) ? vvl::kNoIndex32 : label_command_offset - 1;
            } else {
                imported_record.label_command_index += label_command_offset;
            }
        }
    }
}

ResourceUsageTag CommandBufferContext::NextCommandTag(vvl::Func command, SubCommandType subcommand, uint32_t subpass) {
    command_number_++;
    current_command_tag_ = recording_->access_log.size();

    ResourceUsageRecord& record =
        recording_->access_log.emplace_back(recording_.get(), command, subcommand, command_number_, reset_count_, subpass);

    if (!cb_state_->GetLabelCommands().empty()) {
        record.label_command_index = static_cast<uint32_t>(cb_state_->GetLabelCommands().size() - 1);
    }
    CheckCommandTagDebugCheckpoint();
    return current_command_tag_;
}

ResourceUsageTag CommandBufferContext::NextSubCommandTag(vvl::Func command, SubCommandType subcommand, uint32_t subpass) {
    const ResourceUsageTag tag = recording_->access_log.size();
    ResourceUsageRecord& record =
        recording_->access_log.emplace_back(recording_.get(), command, subcommand, command_number_, reset_count_, subpass);

    // By default copy handle range from the main command, but can be overwritten with AddSubcommandHandle.
    const auto& main_command_record = recording_->access_log[current_command_tag_];
    record.first_handle_index = main_command_record.first_handle_index;
    record.handle_count = main_command_record.handle_count;

    if (!cb_state_->GetLabelCommands().empty()) {
        record.label_command_index = static_cast<uint32_t>(cb_state_->GetLabelCommands().size() - 1);
    }
    return tag;
}

uint32_t CommandBufferContext::AddHandle(const VulkanTypedHandle& typed_handle, uint32_t index) {
    const uint32_t handle_index = static_cast<uint32_t>(recording_->handles.size());
    recording_->handles.emplace_back(HandleRecord(typed_handle, index));
    sync_state_.stats.AddHandleRecord();
    return handle_index;
}

ResourceUsageTagEx CommandBufferContext::AddCommandHandle(ResourceUsageTag tag, const VulkanTypedHandle& typed_handle) {
    return AddCommandHandleIndexed(tag, typed_handle, vvl::kNoIndex32);
}

ResourceUsageTagEx CommandBufferContext::AddCommandHandleIndexed(ResourceUsageTag tag, const VulkanTypedHandle& typed_handle,
                                                                 uint32_t index) {
    assert(tag < recording_->access_log.size());
    const uint32_t handle_index = AddHandle(typed_handle, index);
    // TODO: the following range check is not needed. Test and remove.
    if (tag < recording_->access_log.size()) {
        auto& record = recording_->access_log[tag];
        if (record.first_handle_index == vvl::kNoIndex32) {
            record.first_handle_index = handle_index;
            record.handle_count = 1;
        } else {
            // assert that command handles occupy continuous range
            assert(handle_index - record.first_handle_index == record.handle_count);
            record.handle_count++;
        }
    }
    return {tag, handle_index};
}

void CommandBufferContext::AddSubcommandHandle(ResourceUsageTag tag, const VulkanTypedHandle& typed_handle) {
    assert(tag < recording_->access_log.size());
    const uint32_t handle_index = AddHandle(typed_handle, vvl::kNoIndex32);
    // TODO: the following range check is not needed. Test and remove.
    if (tag < recording_->access_log.size()) {
        auto& record = recording_->access_log[tag];
        const auto& main_command_record = recording_->access_log[current_command_tag_];
        if (record.first_handle_index == main_command_record.first_handle_index) {
            // override default behavior that subcommand references the same handles as the main command
            record.first_handle_index = handle_index;
            record.handle_count = 1;
        } else {
            // assert that command handles occupy continuous range
            assert(handle_index - record.first_handle_index == record.handle_count);
            record.handle_count++;
        }
    }
}

ResourceUsageInfo CommandBufferContext::GetResourceUsageInfo(ResourceUsageTagEx tag_ex) const {
    return recording_->GetResourceUsageInfo(tag_ex, this);
}

std::string CommandBufferContext::GetDebugRegionName(const ResourceUsageRecord& record) const {
    const bool use_proxy = !proxy_label_commands_.empty();
    const auto& label_commands = use_proxy ? proxy_label_commands_ : cb_state_->GetLabelCommands();
    return vvl::CommandBuffer::GetDebugRegionName(label_commands, record.label_command_index);
}

AttachmentAccess CommandBufferContext::GetAttachmentAccess(SyncOrdering ordering, AttachmentAccessType type) const {
    AttachmentAccess attachment_access;
    attachment_access.type = type;
    attachment_access.ordering = ordering;
    attachment_access.render_pass_instance_id = current_render_pass_instance_id_;
    attachment_access.subpass = current_renderpass_context_ ? current_renderpass_context_->GetCurrentSubpass() : vvl::kNoIndex32;
    return attachment_access;
}

uint32_t CommandBufferContext::GetViewMask() const {
    if (rendering_instance_) {
        return rendering_instance_->view_mask;
    } else if (current_renderpass_context_) {
        const auto& render_pass_ci = current_renderpass_context_->GetRenderPassState()->create_info;
        const uint32_t subpass = current_renderpass_context_->GetCurrentSubpass();
        return render_pass_ci.pSubpasses[subpass].viewMask;
    } else {
        assert(false && "GetViewMask musk be called only during render pass instance");
        return 0;
    }
}

// NOTE: debug location reporting feature works only for reproducible application sessions
// (it uses command number/reset count from the error message from the previous session).
// It's considered experimental and can be replaced with a better way to report syncval debug locations.
//
// Logs informational message when vulkan command stream reaches a specific location.
// The message can be intercepted by the reporting routines. For example, the message handler can trigger a breakpoint.
// The location can be specified through environment variables.
// VK_SYNCVAL_DEBUG_COMMAND_NUMBER: the command number
// VK_SYNCVAL_DEBUG_RESET_COUNT: (optional, default value is 1) command buffer reset count
// VK_SYNCVAL_DEBUG_CMDBUF_PATTERN: (optional, empty string by default) pattern to match command buffer debug name
void CommandBufferContext::CheckCommandTagDebugCheckpoint() {
    auto get_cmdbuf_name = [](const DebugReport& debug_report, uint64_t cmdbuf_handle) {
        std::unique_lock<std::mutex> lock(debug_report.debug_output_mutex);
        std::string object_name = debug_report.GetUtilsObjectNameNoLock(cmdbuf_handle);
        if (object_name.empty()) {
            object_name = debug_report.GetMarkerObjectNameNoLock(cmdbuf_handle);
        }
        text::ToLower(object_name);
        return object_name;
    };
    if (sync_state_.debug_command_number == command_number_ && sync_state_.debug_reset_count == reset_count_) {
        const auto cmdbuf_name = get_cmdbuf_name(*sync_state_.debug_report, cb_state_->Handle().handle);
        const auto& pattern = sync_state_.debug_cmdbuf_pattern;
        const bool cmdbuf_match = pattern.empty() || (cmdbuf_name.find(pattern) != std::string::npos);
        if (cmdbuf_match) {
            sync_state_.LogInfo("SYNCVAL_DEBUG_COMMAND", LogObjectList(), Location(recording_->access_log.back().command),
                                "Command stream has reached command #%" PRIu32 " in command buffer %s with reset count #%" PRIu32,
                                sync_state_.debug_command_number, sync_state_.FormatHandle(cb_state_->Handle()).c_str(),
                                sync_state_.debug_reset_count);
        }
    }
}

void UpdateAccessMapStats(const AccessMap& access_map, AccessContextStats& stats);

void CommandBufferContext::UpdateStats(AccessStats& access_stats) const {
#if VVL_ENABLE_SYNCVAL_STATS != 0
    UpdateAccessMapStats(cb_access_context_.GetAccessMap(), access_stats.cb_access_stats);

    if (current_renderpass_context_) {
        for (const AccessContext& subpass_access_context : current_renderpass_context_->GetSubpassContexts()) {
            UpdateAccessMapStats(subpass_access_context.GetAccessMap(), access_stats.subpass_access_stats);
        }
    }
#endif
}

CommandBufferSubState::CommandBufferSubState(SyncValidator& dev, vvl::CommandBuffer& cb)
    : vvl::CommandBufferSubState(cb), cb_context(dev, &cb) {}

void CommandBufferSubState::End() {
    cb_context.FinalizeRecording();

    // For threads that are dedicated to recording command buffers but do not submit themselves,
    // the end of recording is a logical point to update memory stats
    cb_context.GetSyncState().stats.UpdateMemoryStats();
}

void CommandBufferSubState::Reset(const Location& loc) { cb_context.Reset(); }

void CommandBufferSubState::NotifyInvalidate(const vvl::StateObject::NodeList& invalid_nodes, bool unlink) {
    for (auto& obj : invalid_nodes) {
        switch (obj->Type()) {
            case kVulkanObjectTypeEvent:
                cb_context.RecordDestroyEvent(static_cast<vvl::Event*>(obj.get()));
                break;
            default:
                break;
        }
    }
}

void CommandBufferSubState::RecordCopyBuffer(vvl::Buffer& src_buffer_state, vvl::Buffer& dst_buffer_state, uint32_t region_count,
                                             const VkBufferCopy* p_regions, const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_buffer_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_buffer_state.Handle());

    small_vector<BufferCopyRegion, 1> regions;
    regions.reserve(region_count);
    for (const VkBufferCopy& region : vvl::make_span(p_regions, region_count)) {
        regions.emplace_back(BufferCopyRegion{region.srcOffset, region.dstOffset, region.size});
    }
    const BufferCopyCommand command{src_buffer_state, dst_buffer_state, regions, src_tag_ex.handle_index, dst_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        AccessContext& access_context = cb_context.GetCbAccessContext();
        command.Apply(cb_context.GetSyncEnvironment(), tag, access_context);
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordCopyBuffer2(vvl::Buffer& src_buffer_state, vvl::Buffer& dst_buffer_state, uint32_t region_count,
                                              const VkBufferCopy2* p_regions, const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_buffer_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_buffer_state.Handle());

    small_vector<BufferCopyRegion, 1> regions;
    regions.reserve(region_count);
    for (const VkBufferCopy2& region : vvl::make_span(p_regions, region_count)) {
        regions.emplace_back(BufferCopyRegion{region.srcOffset, region.dstOffset, region.size});
    }
    const BufferCopyCommand command{src_buffer_state, dst_buffer_state, regions, src_tag_ex.handle_index, dst_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        AccessContext& access_context = cb_context.GetCbAccessContext();
        command.Apply(cb_context.GetSyncEnvironment(), tag, access_context);
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordCopyImage(vvl::Image& src_image_state, vvl::Image& dst_image_state,
                                            VkImageLayout src_image_layout, VkImageLayout dst_image_layout, uint32_t region_count,
                                            const VkImageCopy* p_regions, const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_image_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_image_state.Handle());

    const auto regions = vvl::make_span(p_regions, region_count);
    const ImageCopyCommand command{src_image_state, dst_image_state, regions, src_tag_ex.handle_index, dst_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        AccessContext& access_context = cb_context.GetCbAccessContext();
        command.Apply(cb_context.GetSyncEnvironment(), tag, access_context);
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordCopyImage2(vvl::Image& src_image_state, vvl::Image& dst_image_state,
                                             VkImageLayout src_image_layout, VkImageLayout dst_image_layout, uint32_t region_count,
                                             const VkImageCopy2* p_regions, const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_image_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_image_state.Handle());

    small_vector<VkImageCopy, 1> regions;
    regions.reserve(region_count);
    for (const VkImageCopy2& region : vvl::make_span(p_regions, region_count)) {
        regions.emplace_back(
            VkImageCopy{region.srcSubresource, region.srcOffset, region.dstSubresource, region.dstOffset, region.extent});
    }
    const ImageCopyCommand command{src_image_state, dst_image_state, regions, src_tag_ex.handle_index, dst_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        AccessContext& access_context = cb_context.GetCbAccessContext();
        command.Apply(cb_context.GetSyncEnvironment(), tag, access_context);
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordCopyBufferToImage(vvl::Buffer& src_buffer_state, vvl::Image& dst_image_state, VkImageLayout,
                                                    uint32_t region_count, const VkBufferImageCopy* p_regions,
                                                    const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_buffer_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_image_state.Handle());

    const auto regions = vvl::make_span(p_regions, region_count);
    const BufferImageCopyCommand command{
        src_buffer_state,        dst_image_state,        regions, BufferImageCopyCommand::Direction::kBufferToImage,
        src_tag_ex.handle_index, dst_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordCopyBufferToImage2(vvl::Buffer& src_buffer_state, vvl::Image& dst_image_state, VkImageLayout,
                                                     uint32_t region_count, const VkBufferImageCopy2* p_regions,
                                                     const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_buffer_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_image_state.Handle());

    const auto regions = BufferImageCopyCommand::MakeRegions(vvl::make_span(p_regions, region_count));
    const BufferImageCopyCommand command{
        src_buffer_state,        dst_image_state,        regions, BufferImageCopyCommand::Direction::kBufferToImage,
        src_tag_ex.handle_index, dst_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordCopyImageToBuffer(vvl::Image& src_image_state, vvl::Buffer& dst_buffer_state, VkImageLayout,
                                                    uint32_t region_count, const VkBufferImageCopy* p_regions,
                                                    const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_image_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_buffer_state.Handle());

    const auto regions = vvl::make_span(p_regions, region_count);
    const BufferImageCopyCommand command{
        dst_buffer_state,        src_image_state,        regions, BufferImageCopyCommand::Direction::kImageToBuffer,
        dst_tag_ex.handle_index, src_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordCopyImageToBuffer2(vvl::Image& src_image_state, vvl::Buffer& dst_buffer_state, VkImageLayout,
                                                     uint32_t region_count, const VkBufferImageCopy2* p_regions,
                                                     const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_image_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_buffer_state.Handle());

    const auto regions = BufferImageCopyCommand::MakeRegions(vvl::make_span(p_regions, region_count));
    const BufferImageCopyCommand command{
        dst_buffer_state,        src_image_state,        regions, BufferImageCopyCommand::Direction::kImageToBuffer,
        dst_tag_ex.handle_index, src_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordBlitImage(vvl::Image& src_image_state, vvl::Image& dst_image_state,
                                            VkImageLayout src_image_layout, VkImageLayout dst_image_layout, uint32_t region_count,
                                            const VkImageBlit* regions, const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_image_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_image_state.Handle());

    const auto command_regions = vvl::make_span(regions, region_count);
    const ImageBlitCommand command{src_image_state, dst_image_state, command_regions, src_tag_ex.handle_index,
                                   dst_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordBlitImage2(vvl::Image& src_image_state, vvl::Image& dst_image_state,
                                             VkImageLayout src_image_layout, VkImageLayout dst_image_layout, uint32_t region_count,
                                             const VkImageBlit2* regions, const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_image_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_image_state.Handle());

    const auto command_regions = ImageBlitCommand::MakeRegions({regions, region_count});
    const ImageBlitCommand command{src_image_state, dst_image_state, command_regions, src_tag_ex.handle_index,
                                   dst_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordResolveImage(vvl::Image& src_image_state, vvl::Image& dst_image_state, uint32_t region_count,
                                               const VkImageResolve* regions, const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_image_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_image_state.Handle());

    const auto command_regions = vvl::make_span(regions, region_count);
    const ImageResolveCommand command{src_image_state, dst_image_state, command_regions, src_tag_ex.handle_index,
                                      dst_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordResolveImage2(vvl::Image& src_image_state, vvl::Image& dst_image_state, uint32_t region_count,
                                                const VkImageResolve2* regions, const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto src_tag_ex = cb_context.AddCommandHandle(tag, src_image_state.Handle());
    const auto dst_tag_ex = cb_context.AddCommandHandle(tag, dst_image_state.Handle());

    const auto command_regions = ImageResolveCommand::MakeRegions({regions, region_count});
    const ImageResolveCommand command{src_image_state, dst_image_state, command_regions, src_tag_ex.handle_index,
                                      dst_tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

static void RecordImageClear(CommandBufferContext& cb_context, vvl::Image& image, vvl::span<const VkImageSubresourceRange> ranges,
                             const Location& loc) {
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto tag_ex = cb_context.AddCommandHandle(tag, image.Handle());
    const ImageClearCommand command{image, ranges, tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordClearColorImage(vvl::Image& image_state, VkImageLayout, const VkClearColorValue*,
                                                  uint32_t range_count, const VkImageSubresourceRange* ranges,
                                                  const Location& loc) {
    RecordImageClear(cb_context, image_state, {ranges, range_count}, loc);
}

void CommandBufferSubState::RecordClearDepthStencilImage(vvl::Image& image_state, VkImageLayout, const VkClearDepthStencilValue*,
                                                         uint32_t range_count, const VkImageSubresourceRange* ranges,
                                                         const Location& loc) {
    RecordImageClear(cb_context, image_state, {ranges, range_count}, loc);
}

void CommandBufferSubState::RecordClearAttachments(uint32_t attachment_count, const VkClearAttachment* pAttachments,
                                                   uint32_t rect_count, const VkClearRect* pRects, const Location& loc) {
    const auto attachments = cb_context.CollectClearAttachments({pAttachments, attachment_count});
    if (attachments.empty()) {
        return;
    }
    const ResourceUsageTag tag = cb_context.NextCommandTag(loc.function);
    const auto* render_pass_context = cb_context.GetCurrentRenderPassContext();
    const uint32_t current_subpass = render_pass_context ? render_pass_context->GetCurrentSubpass() : vvl::kNoIndex32;

    const ClearAttachmentsCommand command{
        attachments, {pRects, rect_count}, cb_context.GetViewMask(), cb_context.GetCurrentRenderPassInstanceId(), current_subpass};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCurrentAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

static void RecordBufferAccess(CommandBufferContext& cb_context, vvl::Buffer& buffer_state, AccessRange range,
                               const Location& loc) {
    const ResourceUsageTag tag = cb_context.NextCommandTag(loc.function);
    const ResourceUsageTagEx tag_ex = cb_context.AddCommandHandle(tag, buffer_state.Handle());
    const BufferAccessCommand command{buffer_state, range, SYNC_CLEAR_TRANSFER_WRITE, tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        AccessContext& access_context = cb_context.GetCbAccessContext();
        command.Apply(cb_context.GetSyncEnvironment(), tag, access_context);
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordFillBuffer(vvl::Buffer& buffer_state, VkDeviceSize offset, VkDeviceSize size,
                                             const Location& loc) {
    const AccessRange range = MakeRange(buffer_state, offset, size);
    RecordBufferAccess(cb_context, buffer_state, range, loc);
}

void CommandBufferSubState::RecordUpdateBuffer(vvl::Buffer& buffer_state, VkDeviceSize offset, VkDeviceSize size,
                                               const Location& loc) {
    const AccessRange range = MakeRange(offset, size);  // VK_WHOLE_SIZE not allowed
    RecordBufferAccess(cb_context, buffer_state, range, loc);
}

void CommandBufferSubState::RecordDecodeVideo(vvl::VideoSession& vs_state, const VkVideoDecodeInfoKHR& info, const Location& loc) {
    const auto& validator = cb_context.GetSyncState();
    const auto buffer = validator.Get<vvl::Buffer>(info.srcBuffer);
    if (!buffer) {
        return;
    }
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto tag_ex = cb_context.AddCommandHandle(tag, buffer->Handle());
    const auto references =
        validator.CollectVideoReferencePictureAccesses(vs_state, {info.pReferenceSlots, info.referenceSlotCount});
    const auto command = validator.MakeVideoDecodeCommand(vs_state, *buffer, info, references, tag_ex.handle_index);
    if (validator.syncval_settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordEncodeVideo(vvl::VideoSession& vs_state, const VkVideoEncodeInfoKHR& info, const Location& loc) {
    const auto& validator = cb_context.GetSyncState();
    const auto buffer = validator.Get<vvl::Buffer>(info.dstBuffer);
    if (!buffer) {
        return;
    }
    const auto tag = cb_context.NextCommandTag(loc.function);
    const auto tag_ex = cb_context.AddCommandHandle(tag, buffer->Handle());
    const auto references =
        validator.CollectVideoReferencePictureAccesses(vs_state, {info.pReferenceSlots, info.referenceSlotCount});
    const auto command = validator.MakeVideoEncodeCommand(vs_state, *buffer, info, references, tag_ex.handle_index);
    if (validator.syncval_settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordCopyQueryPoolResults(vvl::QueryPool& pool_state, vvl::Buffer& dst_buffer_state,
                                                       uint32_t first_query, uint32_t query_count, VkDeviceSize dst_offset,
                                                       VkDeviceSize stride, VkQueryResultFlags flags, const Location& loc) {
    if (query_count == 0) {
        return;
    }
    const auto tag = cb_context.NextCommandTag(loc.function);

    const uint32_t query_size = (flags & VK_QUERY_RESULT_64_BIT) ? 8 : 4;
    const VkDeviceSize range_size = (query_count - 1) * stride + query_size;
    const AccessRange range = MakeRange(dst_offset, range_size);
    const ResourceUsageTagEx tag_ex = cb_context.AddCommandHandle(tag, dst_buffer_state.Handle());
    const QueryCopyCommand command{dst_buffer_state, range, pool_state.VkHandle(), tag_ex.handle_index};

    const auto& settings = cb_context.GetSyncState().syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordBeginRenderPass(const VkRenderPassBeginInfo& render_pass_begin,
                                                  const VkSubpassBeginInfo& subpass_begin_info, const Location& loc) {
    if (!base.IsPrimary()) {
        return;  // [core validation check]: only primary command buffer can begin render pass
    }
    const SyncValidator& validator = cb_context.GetSyncState();
    auto rp_state = validator.Get<vvl::RenderPass>(render_pass_begin.renderPass);
    if (!rp_state) {
        return;
    }
    std::vector<std::shared_ptr<const vvl::ImageView>> attachments;
    auto fb_state = validator.Get<vvl::Framebuffer>(render_pass_begin.framebuffer);
    if (fb_state) {
        attachments = validator.device_state->GetAttachmentViews(render_pass_begin, *fb_state);
    }
    const uint32_t render_pass_instance_id = cb_context.GetCurrentRenderPassInstanceId();
    const BeginRenderPassCommand command{*rp_state, attachments, render_pass_begin.renderArea, render_pass_instance_id};

    const ResourceUsageTag tag =
        cb_context.RecordBeginRenderPass(loc.function, *rp_state, render_pass_begin.renderArea, attachments);
    RenderPassAccessContext& rp_context = *cb_context.GetCurrentRenderPassContext();

    const auto& settings = validator.syncval_settings;
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, rp_context);
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordNextSubpass(const VkSubpassBeginInfo& subpass_begin_info,
                                              const VkSubpassEndInfo* subpass_end_info, const Location& loc) {
    if (!base.IsPrimary()) {
        return;  // [core validation check]: only primary command buffer can start next subpass
    }
    if (!cb_context.GetCurrentRenderPassContext()) {
        return;  // [core validation check]: begin render pass was not called
    }
    RenderPassAccessContext& rp_context = *cb_context.GetCurrentRenderPassContext();
    const SyncValidator& validator = cb_context.GetSyncState();
    const auto& settings = validator.syncval_settings;

    const ResourceUsageTag tag = cb_context.RecordNextSubpass(loc.function);
    if (tag == kInvalidTag) {
        return;
    }

    const NextSubpassCommand command{};
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, rp_context);
    }
    cb_context.StoreCommand(tag, command);
}

void CommandBufferSubState::RecordEndRenderPass(const VkSubpassEndInfo* subpass_end_info, const Location& loc) {
    if (!base.IsPrimary()) {
        return;  // [core validation check]: only primary command buffer can end render pass
    }
    if (!cb_context.GetCurrentRenderPassContext()) {
        return;  // [core validation check]: begin render pass was not called
    }
    RenderPassAccessContext& rp_context = *cb_context.GetCurrentRenderPassContext();
    const SyncValidator& validator = cb_context.GetSyncState();
    const auto& settings = validator.syncval_settings;

    const ResourceUsageTag tag = cb_context.RecordEndRenderPass(loc.function);

    const EndRenderPassCommand command{};
    if (settings.record_time_validation) {
        command.Apply(cb_context.GetSyncEnvironment(), tag, rp_context, cb_context.GetCbAccessContext());
    }
    cb_context.StoreCommand(tag, command);
    cb_context.EndRenderPassContext();
}

void CommandBufferSubState::RecordExecuteCommand(vvl::CommandBuffer& secondary_command_buffer, uint32_t cmd_index,
                                                 const Location& loc) {
    if (cmd_index == 0) {
        ResourceUsageTag cb_tag = cb_context.NextCommandTag(loc.function);
        cb_context.AddCommandHandle(cb_tag, secondary_command_buffer.Handle());
    } else {
        ResourceUsageTag cb_tag = cb_context.NextSubCommandTag(loc.function, SubCommandType::kNone);
        cb_context.AddSubcommandHandle(cb_tag, secondary_command_buffer.Handle());
    }
    cb_context.RecordExecutedCommandBuffer(GetCommandBufferContext(secondary_command_buffer));
}

}  // namespace syncval
