/* Copyright (c) 2018-2026 The Khronos Group Inc.
 * Copyright (c) 2018-2026 Valve Corporation
 * Copyright (c) 2018-2026 LunarG, Inc.
 * Copyright (c) 2025 Arm Limited.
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

#pragma once

#include <mutex>
#include <vector>
#include <vulkan/utility/vk_safe_struct.hpp>

#include "containers/small_vector.h"
#include "external/inplace_function.h"
#include "gpuav/instrumentation/descriptor_checks_classic.h"
#include "gpuav/resources/gpuav_vulkan_objects.h"
#include "gpuav/shaders/gpuav_error_buffer.h"
#include "gpuav/shaders/instrumentation/bound_descriptor_sets.h"
#include "gpuav/shaders/instrumentation/descriptor_heap.h"
#include "gpuav/shaders/instrumentation/post_process_descriptor_index.h"
#include "gpuav/shaders/setup/acceleration_structure_gpu_state_update.h"
#include "gpuav/shaders/validation_cmd/build_acceleration_structures.h"
#include "gpuav/spirv/instrumentation_status.h"

// We pull in most the core state tracking files
// gpuav_state_trackers.h should NOT be included by any other header file

#include "gpuav/validation_cmd/gpuav_ray_tracing.h"
#include "state_tracker/buffer_state.h"
#include "state_tracker/cmd_buffer_state.h"
#include "state_tracker/descriptor_mode.h"
#include "state_tracker/image_state.h"
#include "state_tracker/pipeline_state.h"
#include "state_tracker/push_constant_data.h"
#include "state_tracker/queue_state.h"
#include "state_tracker/ray_tracing_state.h"
#include "state_tracker/sampler_state.h"
#include "state_tracker/shader_object_state.h"
#include "state_tracker/tensor_state.h"

struct LastBound;

namespace spirv {
struct Module;
}

namespace vko {
class GpuResourcesManager;
}

namespace gpuav {

class Validator;
class QueueSubState;
struct InstrumentedShader;
struct GpuError;

// Unify data needed Classic/Buffer/Heap descriptor mode for on_instrumention callbacks
struct CommonDescriptorUpdate {
    VkBuffer buffer{VK_NULL_HANDLE};  // classic
    VkDeviceSize offset{0};           // classic
    VkDeviceSize range{0};            // classic/buffer
    VkDeviceAddress address{0};       // heaps/buffer
    uint32_t binding{0};
    // Input, the mode the bound shaders were instrumented for
    vvl::DescriptorMode mode{vvl::DescriptorModeUnknown};
};

struct InstrumentationError {
    std::string vuid;
    std::string message;
};

class CommandBufferSubState : public vvl::CommandBufferSubState {
  public:
    struct LabelLogging {
        const std::vector<std::string> &initial_label_stack;
    };

    using InstrumentationErrorLogger =
        stdext::inplace_function<bool(Validator& gpuav, const Location& loc, const shader::ErrorRecord* error_record,
                                      const InstrumentedShader* instrumented_shader, InstrumentationError& out_error)>;
    using OnInstrumentationErrorLoggerRegister = stdext::inplace_function<InstrumentationErrorLogger(
        Validator &gpuav, CommandBufferSubState &cb, const LastBound &last_bound)>;
    using OnInstrumentationCommonDescUpdate = stdext::inplace_function<
        void(CommandBufferSubState& cb, const LastBound& last_bound, const Location& loc, CommonDescriptorUpdate& out_update), 48>;
    using OnCommandBufferSubmission =
        stdext::inplace_function<void(Validator &gpuav, CommandBufferSubState &cb, VkCommandBuffer per_submission_cb)>;
    using OnCommandBufferCompletion =
        stdext::inplace_function<bool(Validator& gpuav, CommandBufferSubState& cb, gpuav::QueueSubmission& queue_submission,
                                      gpuav::CommandBufferSubmitInfo& cb_submit_info, const vvl::CommandBufferSubmitInfo& cb_info,
                                      const Location& submission_loc),
                                 64>;
    using OnPreCommandBufferSubmission =
        stdext::inplace_function<void(Validator& gpuav, CommandBufferSubState& cb, VkCommandBuffer per_pre_submission_cb,
                                      gpuav::QueueSubmission& queue_submission, gpuav::CommandBufferSubmitInfo& cb_submit_info),
                                 48>;
    using OnPostCommandBufferSubmission =
        stdext::inplace_function<void(Validator& gpuav, CommandBufferSubState& cb, VkCommandBuffer per_post_submission_cb,
                                      gpuav::QueueSubmission& queue_submission, gpuav::CommandBufferSubmitInfo& cb_submit_info),
                                 32>;
    using OnPostCallRecordCmdBuildAccelerationStructures =
        stdext::inplace_function<void(Validator& gpuav, CommandBufferSubState& cb), 64>;
    std::vector<OnInstrumentationErrorLoggerRegister> on_instrumentation_error_logger_register_functions;
    std::vector<OnInstrumentationCommonDescUpdate> on_instrumentation_common_desc_update_functions;
    std::vector<OnPreCommandBufferSubmission> on_pre_cb_submission_functions;
    std::vector<OnPostCommandBufferSubmission> on_post_cb_submission_functions;
    std::vector<OnCommandBufferCompletion> on_cb_completion_functions;
    std::vector<OnPostCallRecordCmdBuildAccelerationStructures> on_post_call_record_cmd_build_as_functions;

    vko::SharedResourcesCache<false> shared_resources_cache;

    // Used to track which spot in the command buffer the error came from
    uint32_t draw_index = 0;
    uint32_t compute_index = 0;
    uint32_t trace_rays_index = 0;
    uint32_t GetActionCommandIndex(VkPipelineBindPoint bind_point) const;
    uint32_t GetTotalActionCommandCount() const;
    void IncrementActionCommandCount(VkPipelineBindPoint bind_point);

    std::vector<PushConstantData> push_constant_data_chunks;
    std::vector<uint8_t> push_data_value;

    CommandBufferSubState(Validator &gpuav, vvl::CommandBuffer &cb);
    ~CommandBufferSubState();

    [[nodiscard]] bool PreSubmit(QueueSubState& queue, uint64_t seq, const Location& loc, gpuav::QueueSubmission& queue_submission,
                                 gpuav::CommandBufferSubmitInfo& cb_submit_info, const vvl::CommandBufferSubmitInfo& cb_info);
    [[nodiscard]] bool PostSubmit(QueueSubState& queue, const Location& loc, gpuav::QueueSubmission& queue_submission,
                                  gpuav::CommandBufferSubmitInfo& cb_submit_info);
    void OnCompletion(VkQueue queue, gpuav::QueueSubmission& queue_submission, uint64_t submission_seq,
                      gpuav::CommandBufferSubmitInfo& cb_submit_info_gpuav, const vvl::CommandBufferSubmitInfo& cb_submit_info_vvl,
                      const Location& submission_loc);
    // Device loss path, requires this command buffer's lock
    void CompleteAllSubmissions();

    const VkDescriptorSetLayout &GetInstrumentationDescriptorSetLayout() const {
        assert(instrumentation_desc_set_layout_ != VK_NULL_HANDLE);
        return instrumentation_desc_set_layout_;
    }

    const vko::BufferRange<shader::ErrorBuffer>& GetErrorOutputBufferRange() const {
        assert(error_output_buffer_range_.buffer != VK_NULL_HANDLE);
        return error_output_buffer_range_;
    }

    VkDeviceSize GetCmdErrorsCountsBufferByteSize() const { return 8192 * sizeof(uint32_t); }

    const vko::Buffer& GetCmdErrorsCountsBuffer() const {
        assert(!cmd_errors_counts_buffer_.IsDestroyed());
        return cmd_errors_counts_buffer_;
    }

    void Destroy() final;
    void Reset(const Location &loc) final;

    void RecordActionCommand(LastBound &last_bound, const Location &loc) final;
    void UpdateLastBoundDescriptorSets(VkPipelineBindPoint bind_point, const Location &loc) final;

    void RecordPushConstants(VkPipelineLayout layout, VkShaderStageFlags stage_flags, uint32_t offset, uint32_t size,
                             const void *values) final;
    void ClearPushConstants() final;

    void RecordPushData(const VkPushDataInfoEXT& push_data_info) final;
    void ClearPushData() final;

    void RecordBindResourceHeap() final;
    void RecordBindSamplerHeap() final;

    void RecordEndRendering(const VkRenderingEndInfoEXT *pRenderingEndInfo) final;
    void RecordEndRenderPass(const VkSubpassEndInfo *subpass_end_info, const Location &loc) final;

    vko::GpuResourcesManager gpu_resources_manager;

    struct ErrorLoggerContext {
        const shader::ErrorRecord* error_record;
        const Location& loc_with_debug_region;
        const LogObjectList& objlist;
        const GpuError& gpu_error;
    };
    // Using stdext::inplace_function over std::function to allocate memory in place
    using ErrorLoggerFunc =
        stdext::inplace_function<bool(const ErrorLoggerContext& context),
                                 88 /*lambda storage size (bytes), large enough to store biggest error lambda*/>;
    struct CommandErrorLogger {
        vvl::LocationCapture loc;
        LogObjectList objlist;
        ErrorLoggerFunc func;
        uint32_t label_cmd_i;
    };
    void AddCommandErrorLogger(const Location& loc, const LastBound* last_bound, ErrorLoggerFunc func);
    uint32_t GetErrorLoggerIndex() { return (uint32_t)command_error_loggers_.size(); }
    const CommandErrorLogger &GetErrorLogger(uint32_t i) { return command_error_loggers_[i]; }

    vko::Buffer& GetInternalDescriptorBuffer();

    // Buffer storing GPU-AV errors
    vko::BufferRange<shader::ErrorBuffer> error_output_buffer_range_;
    // Buffer storing an error count per validated commands.
    // Used to limit the number of errors a single command can emit.
    vko::Buffer cmd_errors_counts_buffer_;

    // Unique ID for the command buffer to find among multiple submitted at once
    uint32_t cmd_buffer_id_ = 0;

    // Track which index we have bound our Descriptor Buffer in CmdBindDescriptorBuffersEXT
    uint32_t resource_descriptor_buffer_index_;

    // At draw time if there was a vkCmdPushData called since last draw
    bool push_data_updated = false;

    Validator& gpuav_;

    struct SubmissionInfo {
        VkQueue queue;
        uint64_t seq;
        vvl::LocationCapture loc;
        gpuav::QueueSubmission queue_submission;
        gpuav::CommandBufferSubmitInfo cb_submit_info;
        vvl::CommandBufferSubmitInfo cb_info;
    };
    // Only completed from here on device loss, QueueSubState::Retire drops the ones it completes
    std::vector<SubmissionInfo> pending_submissions_;

  private:
    void AllocateResources(const Location& loc);
    void ResetCBState(bool should_destroy);
    // Requires this command buffer's write lock
    void AddSubmissionCompletion(VkQueue queue, uint64_t seq, const Location& loc, const gpuav::QueueSubmission& queue_submission,
                                 const gpuav::CommandBufferSubmitInfo& cb_submit_info, const vvl::CommandBufferSubmitInfo& cb_info);

    VkDescriptorSetLayout instrumentation_desc_set_layout_ = VK_NULL_HANDLE;
    std::vector<CommandErrorLogger> command_error_loggers_;

    // For Descriptor Buffer we have our own internal buffer to store our descriptors
    // We lazily allocate it when first used
    // We do this instead of |gpu_resources_manager| as its tied to all validation checks
    vko::Buffer internal_descriptor_buffer_;
};

static inline CommandBufferSubState &SubState(vvl::CommandBuffer &cb) {
    return *static_cast<CommandBufferSubState *>(cb.SubState(LayerObjectTypeGpuAssisted));
}

// Track descriptor sets bound in a command buffer
class DescriptorSetBindings {
  public:
    struct BindingCommand {
        // A GPU stored LUT where each bound descriptor set is given a spot to store a post processing buffer address.
        // Those spots are updated at command buffer submission time.
        vko::BufferRange<shader::PostProcessSSBO> desc_set_binding_to_post_process_buffers_lut{};

        vko::BufferRange<shader::BoundDescriptorSetsSSBO> bound_desc_sets_ssbo{};

        // The index into this vector will start from vkCmdBindDescriptorSets::firstSet
        // The vector size is vkCmdBindDescriptorSets::descriptorSetCount
        std::vector<std::shared_ptr<vvl::DescriptorSet>> bound_descriptor_sets;
    };

    using OnDescriptorSetBindingFunc =
        stdext::inplace_function<void(Validator &gpuav, CommandBufferSubState &cb, BindingCommand &)>;
    std::vector<OnDescriptorSetBindingFunc> on_update_bound_descriptor_sets;
    std::vector<BindingCommand> descriptor_set_binding_commands;
};

// Track descriptor heaps bound in a command buffer
// VK_EXT_descriptor_heap
class DescriptorHeapBindings {
  public:
    // Each time vkCmdBindResourceHeap/vkCmdBindSamplerHeap is called, we store the current state of the command buffer in here
    struct BindingCommand {
        // Hold SSBO buffer to be viewed by the GPU
        vko::BufferRange<shader::BoundHeapInfo> bound_heap_info_resource{};
        vko::BufferRange<shader::BoundHeapInfo> bound_heap_info_sampler{};

        // These are copies of the CPU StateTracking as it has all the information we want for the error message, but too much data
        // to bring the GPU
        vvl::CommandBuffer::DescriptorHeap heap_cb_state;
    };
    // Most common case we will have 1 call to vkCmdBindResourceHeap and vkCmdBindSamplerHeap only
    small_vector<BindingCommand, 2> bound_heap_snapshots;

    // Callback system to route the state tracking into the single file doing all the logic
    using OnDescriptorHeapBindingFunc =
        stdext::inplace_function<void(Validator& gpuav, CommandBufferSubState& cb, BindingCommand&, bool, bool)>;
    OnDescriptorHeapBindingFunc on_update_bound_descriptor_heap;

    // We capture the PushData each action command so the error message can reference it correctly
    struct PushDataSnapshot {
        std::vector<bool> dword_mask;
        std::vector<uint8_t> value;
    };
    std::vector<PushDataSnapshot> push_data_snapshots;
};

class QueueSubState : public vvl::QueueSubState {
  public:
    QueueSubState(Validator &gpuav, vvl::Queue &q);
    virtual ~QueueSubState();
    void Destroy() override;

    void PreSubmit(std::vector<vvl::QueueSubmission>& submissions) override;
    bool PostSubmit(vvl::QueueSubmission& submission) override;
    void Retire(vvl::QueueSubmission&) override;

    // Accessed from both the submitting thread (PreSubmit/PostSubmit) and the queue thread (Retire)
    vko::SharedResourcesCache<true> shared_resources_cache;

  protected:
    void PreSubmitCommandBuffers(std::vector<vvl::QueueSubmission>& submissions);
    bool PostSubmitCommandBuffers(vvl::QueueSubmission& submission);
    void SubmitBarrier(const Location& loc, uint64_t seq);

    Validator& gpuav_;
    VkCommandPool barrier_command_pool_{VK_NULL_HANDLE};
    VkCommandBuffer barrier_command_buffer_{VK_NULL_HANDLE};
    struct QueueSubmitInfo {
        std::vector<vvl::CommandBufferSubmitInfo> cb_submit_infos;
        vvl::QueueSubmission::GpuAV gpuav;
        std::vector<std::shared_ptr<vvl::SyncValInputData>> syncval_data;
        // To uniquely identify a command buffer submission on a queue,
        // so they can be removed from CommandBufferSubState::pending_submissions_
        uint64_t seq = vvl::kU64Max;
    };
    std::vector<QueueSubmitInfo> retiring_;
    VkSemaphore barrier_sem_{VK_NULL_HANDLE};
    const bool timeline_khr_;
};

class ImageSubState : public vvl::ImageSubState {
  public:
    ImageSubState(vvl::Image& obj, DescriptorIdPool& id_pool);
    void Destroy() override;
    void NotifyInvalidate(const vvl::StateObject::NodeList &invalid_nodes, bool unlink) override;

    DescriptorId Id() const { return id_tracker ? id_tracker->id : 0; }
    std::optional<DescriptorIdTracker> id_tracker;
};
static inline ImageSubState &SubState(vvl::Image &obj) {
    return *static_cast<ImageSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}
static inline const ImageSubState &SubState(const vvl::Image &obj) {
    return *static_cast<const ImageSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}

class ImageViewSubState : public vvl::ImageViewSubState {
  public:
    ImageViewSubState(vvl::ImageView& obj, DescriptorIdPool& id_pool);
    void Destroy() override;
    void NotifyInvalidate(const vvl::StateObject::NodeList &invalid_nodes, bool unlink) override;

    DescriptorId Id() const { return id_tracker ? id_tracker->id : 0; }
    std::optional<DescriptorIdTracker> id_tracker;
};
static inline ImageViewSubState &SubState(vvl::ImageView &obj) {
    return *static_cast<ImageViewSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}
static inline const ImageViewSubState &SubState(const vvl::ImageView &obj) {
    return *static_cast<const ImageViewSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}

class BufferSubState : public vvl::BufferSubState {
  public:
    BufferSubState(vvl::Buffer& obj, DescriptorIdPool& id_pool);
    void Destroy() override;
    void NotifyInvalidate(const vvl::StateObject::NodeList &invalid_nodes, bool unlink) override;

    DescriptorId Id() const { return id_tracker ? id_tracker->id : 0; }
    std::optional<DescriptorIdTracker> id_tracker;
};
static inline BufferSubState &SubState(vvl::Buffer &obj) {
    return *static_cast<BufferSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}
static inline const BufferSubState &SubState(const vvl::Buffer &obj) {
    return *static_cast<const BufferSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}

class BufferViewSubState : public vvl::BufferViewSubState {
  public:
    BufferViewSubState(vvl::BufferView& obj, DescriptorIdPool& id_pool);
    void Destroy() override;
    void NotifyInvalidate(const vvl::StateObject::NodeList &invalid_nodes, bool unlink) override;

    DescriptorId Id() const { return id_tracker ? id_tracker->id : 0; }
    std::optional<DescriptorIdTracker> id_tracker;
};
static inline BufferViewSubState &SubState(vvl::BufferView &obj) {
    return *static_cast<BufferViewSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}
static inline const BufferViewSubState &SubState(const vvl::BufferView &obj) {
    return *static_cast<const BufferViewSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}

class SamplerSubState : public vvl::SamplerSubState {
  public:
    SamplerSubState(vvl::Sampler& obj, DescriptorIdPool& id_pool);
    void Destroy() override;
    void NotifyInvalidate(const vvl::StateObject::NodeList &invalid_nodes, bool unlink) override;

    DescriptorId Id() const { return id_tracker ? id_tracker->id : 0; }
    std::optional<DescriptorIdTracker> id_tracker;
};
static inline SamplerSubState &SubState(vvl::Sampler &obj) {
    return *static_cast<SamplerSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}
static inline const SamplerSubState &SubState(const vvl::Sampler &obj) {
    return *static_cast<const SamplerSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}

class AccelerationStructureKHRSubState : public vvl::AccelerationStructureKHRSubState {
  public:
    AccelerationStructureKHRSubState(Validator& validator, vvl::AccelerationStructureKHR& obj, DescriptorIdPool& id_pool);
    void Destroy() override;
    void NotifyInvalidate(const vvl::StateObject::NodeList &invalid_nodes, bool unlink) override;

    DescriptorId Id() const { return id_tracker ? id_tracker->id : 0; }
    std::optional<DescriptorIdTracker> id_tracker;

    struct GeometriesSnapshots {
        std::vector<vko::BufferRange<vko::Array<float>>> x_components_copies;
        std::vector<vko::BufferRange<vko::Array<uint8_t>>> index_buffer_copies;
        vko::BufferRange<shader::AccelerationStructureGeometriesGPU> as_geometries_copy;
    };

    struct LockedBuildStateGpuBuffers {
        std::unique_lock<std::mutex> lock;
        const GeometriesSnapshots& snapshots;
    };

    // Just in charge of allocating large enough GPU buffers and recycling the old ones.
    // Does not try to actually update them with relevant data.
    // For now GPU buffers may be allocated on both "Build" and "Update" builds, not just on "Build".
    // Done to account for deserialized builds.
    LockedBuildStateGpuBuffers AllocateBuildStateGpuBuffers(const VkAccelerationStructureBuildGeometryInfoKHR& build_info,
                                                            const VkAccelerationStructureBuildRangeInfoKHR* build_range_infos);

    vko::BufferRange<vko::GpuPointer<shader::AccelerationStructureGeometriesGPU>> last_build_as_geometries_gpu_ptr;
    vko::BufferRange<shader::AccelerationStructureGpuState> gpu_state;

  private:
    Validator& validator;
    std::mutex build_state_gpu_buffers_mutex;
    GeometriesSnapshots build_state_gpu_buffers;
    std::vector<vko::BufferRange<vko::Array<uint8_t>>> retired_index_buffer_copies;
    std::vector<vko::BufferRange<vko::Array<float>>> retired_x_components_copies;
    std::vector<vko::BufferRange<shader::AccelerationStructureGeometriesGPU>> retired_as_geometries_copies;
};
static inline AccelerationStructureKHRSubState &SubState(vvl::AccelerationStructureKHR &obj) {
    return *static_cast<AccelerationStructureKHRSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}
static inline const AccelerationStructureKHRSubState &SubState(const vvl::AccelerationStructureKHR &obj) {
    return *static_cast<const AccelerationStructureKHRSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}

class TensorSubState : public vvl::TensorSubState {
  public:
    TensorSubState(vvl::Tensor& obj, DescriptorIdPool& id_pool);
    void Destroy() override;
    void NotifyInvalidate(const vvl::StateObject::NodeList &invalid_nodes, bool unlink) override;

    DescriptorId Id() const { return id_tracker ? id_tracker->id : 0; }
    std::optional<DescriptorIdTracker> id_tracker;
};
static inline TensorSubState &SubState(vvl::Tensor &obj) {
    return *static_cast<TensorSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}
static inline const TensorSubState &SubState(const vvl::Tensor &obj) {
    return *static_cast<const TensorSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}

class TensorViewSubState : public vvl::TensorViewSubState {
  public:
    TensorViewSubState(vvl::TensorView& obj, DescriptorIdPool& id_pool);
    void Destroy() override;
    void NotifyInvalidate(const vvl::StateObject::NodeList &invalid_nodes, bool unlink) override;

    DescriptorId Id() const { return id_tracker ? id_tracker->id : 0; }
    std::optional<DescriptorIdTracker> id_tracker;
};
static inline TensorViewSubState &SubState(vvl::TensorView &obj) {
    return *static_cast<TensorViewSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}
static inline const TensorViewSubState &SubState(const vvl::TensorView &obj) {
    return *static_cast<const TensorViewSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}

class ShaderObjectSubState : public vvl::ShaderObjectSubState {
  public:
    explicit ShaderObjectSubState(Validator& gpuav, vvl::ShaderObject& obj);
    void Destroy() override;

    // Specifically for shaders instrumented post original creation:
    // The old shader could be in use at time of instrumentation,
    // so defer old pipeline destroy to Destroy() call.
    void AddHandleToDestroy(VkShaderEXT shader);

    spirv::InstrumentationStatus instrumented_status;
    uint32_t unique_shader_id = 0;

    // Pipeline layout composed from this shader object set layouts and push constant ranges, plus the instrumentation set
    // Created and cached on first call, one per descriptor mode
    VkPipelineLayout GetPipelineLayoutUnion(const LastBound& last_bound, const Location& loc, vvl::DescriptorMode mode) const;

    // We need to keep in case the user calls vkGetShaderBinaryDataEXT
    vku::safe_VkShaderCreateInfoEXT original_create_info;
    VkShaderEXT original_handle = VK_NULL_HANDLE;

    VkShaderEXT stale_handle = VK_NULL_HANDLE;
    std::shared_ptr<::spirv::Module> original_module;

  private:
    Validator& gpuav_;
    mutable VkPipelineLayout instrumentation_pipeline_layouts_[vvl::DescriptorModeCount] = {};
    // Multiple threads can record multiple commands using the same shader,
    // so instrumentation pipeline layouts access and shader destruction have to be thread safe
    mutable std::mutex mutex_{};
};

static inline ShaderObjectSubState &SubState(vvl::ShaderObject &obj) {
    return *static_cast<ShaderObjectSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}
static inline const ShaderObjectSubState &SubState(const vvl::ShaderObject &obj) {
    return *static_cast<const ShaderObjectSubState *>(obj.SubState(LayerObjectTypeGpuAssisted));
}

class PipelineSubState : public vvl::PipelineSubState {
  public:
    explicit PipelineSubState(Validator &gpuav, vvl::Pipeline &pipeline);

    void Destroy() override;
    // Specifically for pipeline instrumented post original creation:
    // The old pipeline could be in use at time of instrumentation,
    // so defer old pipeline destroy to Destroy() call.
    void AddHandleToDestroy(VkPipeline pipeline);
    VkPipelineLayout GetPipelineLayoutUnion(const Location& loc, vvl::DescriptorMode mode) const;

    // We create a VkShaderModule that is instrumented and it needs to be destroyed before leaving the pipeline call
    std::vector<VkShaderModule> shader_modules;

    gpuav::spirv::InstrumentationStatus status;
    // When we instrument GPL at link time, we need to hold the libraries created by GPU-AV so they can be re-used
    VkPipeline instrumented_pipeline_lib = VK_NULL_HANDLE;
    // Ids in GpuShaderInstrumentor::instrumented_shaders_map_ to remove when the pipeline is destroyed
    std::vector<uint32_t> instrumented_shader_ids;

    // Multiple threads can record multiple commands using the same pipeline,
    // so layout recreation and deferred pipeline destruction have to be thread safe
    mutable std::mutex mutex_{};

  private:
    mutable VkPipelineLayout recreated_layout_ = VK_NULL_HANDLE;
    mutable std::vector<VkSampler> recreated_immutable_samplers_;
    Validator &gpuav_;
    VkPipeline uninstrumented_pipeline = VK_NULL_HANDLE;
};

static inline PipelineSubState &SubState(vvl::Pipeline &pipeline) {
    return *static_cast<PipelineSubState *>(pipeline.SubState(LayerObjectTypeGpuAssisted));
}
static inline const PipelineSubState &SubState(const vvl::Pipeline &pipeline) {
    return *static_cast<const PipelineSubState *>(pipeline.SubState(LayerObjectTypeGpuAssisted));
}

}  // namespace gpuav
