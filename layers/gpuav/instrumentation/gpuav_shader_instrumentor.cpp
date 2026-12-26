/* Copyright (c) 2020-2026 The Khronos Group Inc.
 * Copyright (c) 2020-2026 Valve Corporation
 * Copyright (c) 2020-2026 LunarG, Inc.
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

#include "gpuav/instrumentation/gpuav_shader_instrumentor.h"
#include <vulkan/vulkan_core.h>
#include <cstdint>

#include "containers/container_utils.h"
#include "error_message/error_location.h"
#include "generated/vk_extension_helper.h"
#include "generated/dispatch_functions.h"
#include "chassis/chassis_modification_state.h"
#include "gpuav/spirv/instrumentation_status.h"
#include "gpuav/spirv/interface.h"
#include "utils/shader_utils.h"
#include "utils/spirv_tools_utils.h"
#include "utils/math_utils.h"
#include "utils/text_utils.h"

#include "gpuav/shaders/gpuav_shaders_constants.h"
#include "gpuav/shaders/gpuav_error_codes.h"
#include "gpuav/shaders/gpuav_error_header.h"
#include "gpuav/spirv/log_error_pass.h"
#include "error_message/spirv_logging.h"
#include <spirv/unified1/NonSemanticShaderDebugInfo.h>
#include <spirv/unified1/spirv.hpp>

#include "state_tracker/pipeline_state.h"
#include "state_tracker/descriptor_sets.h"
#include "state_tracker/shader_object_state.h"
#include "state_tracker/descriptor_mode.h"
#include "gpuav/resources/gpuav_state_trackers.h"

#include "gpuav/spirv/module.h"
#include "gpuav/spirv/descriptor_indexing_oob_pass.h"
#include "gpuav/spirv/buffer_device_address_pass.h"
#include "gpuav/spirv/descriptor_indexing_oob_pass.h"
#include "gpuav/spirv/descriptor_class_general_buffer_pass.h"
#include "gpuav/spirv/descriptor_class_texel_buffer_pass.h"
#include "gpuav/spirv/descriptor_buffer_pass.h"
#include "gpuav/spirv/descriptor_heap_pass.h"
#include "gpuav/spirv/trace_ray_pass.h"
#include "gpuav/spirv/shared_memory_data_race_pass.h"
#include "gpuav/spirv/expect_assume_pass.h"
#include "gpuav/spirv/mesh_shading_pass.h"
#include "gpuav/spirv/debug_printf_pass.h"
#include "gpuav/spirv/post_process_descriptor_indexing_pass.h"
#include "gpuav/spirv/vertex_attribute_fetch_oob_pass.h"
#include "gpuav/spirv/sanitizer_pass.h"
#include "gpuav/spirv/payload_type_pass.h"

#include <cassert>
#include <string>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace gpuav {

ReadLockGuard GpuShaderInstrumentor::ReadLock() const {
    return ReadLockGuard(validation_object_mutex, std::defer_lock);
}

WriteLockGuard GpuShaderInstrumentor::WriteLock() {
    return WriteLockGuard(validation_object_mutex, std::defer_lock);
}

void GpuShaderInstrumentor::SetupClassicDescriptor(const Location& loc) {
    const VkDescriptorSetLayoutCreateInfo debug_desc_layout_info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0,
                                                                    static_cast<uint32_t>(instrumentation_bindings_.size()),
                                                                    instrumentation_bindings_.data()};

    VkResult result = DispatchCreateDescriptorSetLayout(device, &debug_desc_layout_info, nullptr,
                                                        &instrumentation_desc_layout_[vvl::DescriptorModeClassic]);
    if (result != VK_SUCCESS) {
        InternalError(device, loc, "vkCreateDescriptorSetLayout failed for internal descriptor set");
        Cleanup();
        return;
    }

    const VkDescriptorSetLayoutCreateInfo dummy_desc_layout_info = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0,
                                                                    0, nullptr};
    result = DispatchCreateDescriptorSetLayout(device, &dummy_desc_layout_info, nullptr,
                                               &dummy_desc_layout_[vvl::DescriptorModeClassic]);
    if (result != VK_SUCCESS) {
        InternalError(device, loc, "vkCreateDescriptorSetLayout failed for internal dummy descriptor set");
        Cleanup();
        return;
    }

    std::vector<VkDescriptorSetLayout> dummy_desc_set_layouts;
    for (uint32_t j = 0; j < instrumentation_desc_set_bind_index_; ++j) {
        dummy_desc_set_layouts.push_back(dummy_desc_layout_[vvl::DescriptorModeClassic]);
    }
    dummy_desc_set_layouts.push_back(instrumentation_desc_layout_[vvl::DescriptorModeClassic]);

    VkPipelineLayoutCreateInfo inst_plci = vku::InitStructHelper();
    inst_plci.setLayoutCount = (uint32_t)dummy_desc_set_layouts.size();
    inst_plci.pSetLayouts = dummy_desc_set_layouts.data();
    result =
        DispatchCreatePipelineLayout(device, &inst_plci, nullptr, &instrumentation_pipeline_layout_[vvl::DescriptorModeClassic]);
    if (result != VK_SUCCESS) {
        InternalError(device, loc, "vkCreatePipelineLayout failed for internal pipeline layout");
        Cleanup();
        return;
    }
}

void GpuShaderInstrumentor::SetupDescriptorBuffers(const Location& loc) {
    if (!IsExtEnabled(extensions.vk_ext_descriptor_buffer)) {
        return;
    }

    // We don't use dynamic offset in descriptor buffer, instead we just map the offset each call
    // This isn't ideal to set like this, will not be a problem when we get Root Node working
    instrumentation_bindings_[shader::kBindingInstActionIndex].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    instrumentation_bindings_[shader::kBindingInstCmdResourceIndex].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;

    const VkDescriptorSetLayoutCreateInfo descriptor_buffer_dsl_info = {
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT,
        static_cast<uint32_t>(instrumentation_bindings_.size()), instrumentation_bindings_.data()};

    VkResult result = DispatchCreateDescriptorSetLayout(device, &descriptor_buffer_dsl_info, nullptr,
                                                        &instrumentation_desc_layout_[vvl::DescriptorModeBuffer]);
    if (result != VK_SUCCESS) {
        InternalError(device, loc, "vkCreateDescriptorSetLayout failed for internal descriptor set for descriptor buffer");
        Cleanup();
        return;
    }

    const VkDescriptorSetLayoutCreateInfo descriptor_buffer_dummy_dsl_info = {
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT, 0,
        nullptr};
    result = DispatchCreateDescriptorSetLayout(device, &descriptor_buffer_dummy_dsl_info, nullptr,
                                               &dummy_desc_layout_[vvl::DescriptorModeBuffer]);
    if (result != VK_SUCCESS) {
        InternalError(device, loc, "vkCreateDescriptorSetLayout failed for internal dummy descriptor set for descriptor buffer");
        Cleanup();
        return;
    }

    std::vector<VkDescriptorSetLayout> debug_layouts;
    for (uint32_t j = 0; j < instrumentation_desc_set_bind_index_; ++j) {
        debug_layouts.push_back(dummy_desc_layout_[vvl::DescriptorModeBuffer]);
    }
    debug_layouts.push_back(instrumentation_desc_layout_[vvl::DescriptorModeBuffer]);

    const VkPipelineLayoutCreateInfo debug_pipeline_layout_db_info = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
                                                                      nullptr,
                                                                      0u,
                                                                      static_cast<uint32_t>(debug_layouts.size()),
                                                                      debug_layouts.data(),
                                                                      0u,
                                                                      nullptr};
    result = DispatchCreatePipelineLayout(device, &debug_pipeline_layout_db_info, nullptr,
                                          &instrumentation_pipeline_layout_[vvl::DescriptorModeBuffer]);
    if (result != VK_SUCCESS) {
        InternalError(device, loc, "vkCreatePipelineLayout failed for internal pipeline layout for descriptor buffer");
        Cleanup();
        return;
    }

    DispatchGetDescriptorSetLayoutSizeEXT(device, instrumentation_desc_layout_[vvl::DescriptorModeBuffer],
                                          &resource_descriptor_buffer_stride_);

    resource_descriptor_buffer_offsets_.resize(shader::kTotalInstrumentationBindings);
    for (uint32_t i = 0; i < shader::kTotalInstrumentationBindings; i++) {
        DispatchGetDescriptorSetLayoutBindingOffsetEXT(device, instrumentation_desc_layout_[vvl::DescriptorModeBuffer], i,
                                                       &resource_descriptor_buffer_offsets_[i]);
    }

    // Revert, because classic needs for fixing disturbed pipelines
    instrumentation_bindings_[shader::kBindingInstActionIndex].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC;
    instrumentation_bindings_[shader::kBindingInstCmdResourceIndex].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC;
}

void GpuShaderInstrumentor::SetupDescriptorHeap(const Location& loc) {
    if (!IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        return;
    }

    const VkPhysicalDeviceDescriptorHeapPropertiesEXT& descriptor_heap_props = phys_dev_ext_props.descriptor_heap_props;
    push_data_offset_ = static_cast<uint32_t>(descriptor_heap_props.maxPushDataSize) - 8u;
}

// In charge of getting things for shader instrumentation that both GPU-AV and DebugPrintF will need
void GpuShaderInstrumentor::FinishDeviceSetup(const VkDeviceCreateInfo* pCreateInfo, const Location& loc) {
    DeviceProxy::FinishDeviceSetup(pCreateInfo, loc);

    // Update feature and extension state based on changes made to the create info.
    GetEnabledDeviceFeatures(pCreateInfo, &modified_features, api_version);
    modified_extensions = DeviceExtensions(extensions, api_version, pCreateInfo);

    // Check hard requirements for GPU-AV against what we enabled.
    if (!modified_features.fragmentStoresAndAtomics) {
        InternalError(
            device, loc,
            "GPU Shader Instrumentation requires fragmentStoresAndAtomics to allow writing out data inside the fragment shader.");
        return;
    }
    if (!modified_features.vertexPipelineStoresAndAtomics) {
        InternalError(device, loc,
                      "GPU Shader Instrumentation requires vertexPipelineStoresAndAtomics to allow writing out data inside the "
                      "vertex shader.");
        return;
    }
    if (!modified_features.timelineSemaphore) {
        InternalError(device, loc,
                      "GPU Shader Instrumentation requires timelineSemaphore to manage when command buffers are submitted at queue "
                      "submit time.");
        return;
    }
    if (!modified_features.bufferDeviceAddress) {
        InternalError(device, loc, "GPU Shader Instrumentation requires bufferDeviceAddress to manage writing out of the shader.");
        return;
    }
    if (!modified_features.scalarBlockLayout) {
        InternalError(device, loc, "GPU Shader Instrumentation requires scalarBlockLayout to pack data in a shader.");
        return;
    }
    if (modified_features.vulkanMemoryModel && !modified_features.vulkanMemoryModelDeviceScope) {
        InternalError(device, loc,
                      "GPU Shader Instrumentation requires vulkanMemoryModelDeviceScope feature (if vulkanMemoryModel is enabled) "
                      "to let us call atomicAdd to the output buffer.");
        return;
    }

    // maxBoundDescriptorSets limit, but possibly adjusted
    const uint32_t adjusted_max_desc_sets_limit =
        std::min(kMaxAdjustedBoundDescriptorSet, phys_dev_props.limits.maxBoundDescriptorSets);
    // If gpu_validation_reserve_binding_slot: the max slot is where we reserved
    // else: always use the last possible set as least likely to be used
    instrumentation_desc_set_bind_index_ = adjusted_max_desc_sets_limit - 1;

    // We can't do anything if there is only one.
    // Device probably not a legit Vulkan device, since there should be at least 4. Protect ourselves.
    if (adjusted_max_desc_sets_limit == 1) {
        InternalError(device, loc, "Device can bind only a single descriptor set.");
        return;
    }

    SetupClassicDescriptor(loc);
    SetupDescriptorBuffers(loc);
    SetupDescriptorHeap(loc);

    // Settings we will want for every SPIR-V instrumentation pass
    instrumentation_device_settings_.output_buffer_descriptor_set = instrumentation_desc_set_bind_index_;
    instrumentation_device_settings_.safe_mode = gpuav_settings.safe_mode;
    instrumentation_device_settings_.shader_abort = false;  // set after GPU-AV knows the features are supported
    instrumentation_device_settings_.print_debug_info = gpuav_settings.debug_print_instrumentation_info;
    instrumentation_device_settings_.max_instrumentations_count = gpuav_settings.debug_max_instrumentations_count;
    instrumentation_device_settings_.disable_dontinline = gpuav_settings.debug_disable_dontinline;
    instrumentation_device_settings_.support_non_semantic_info = IsExtEnabled(extensions.vk_khr_shader_non_semantic_info);
    instrumentation_device_settings_.error_records_count = shader::kErrorRecordCounts;
    instrumentation_device_settings_.debug_printf_buffer_size = gpuav_settings.debug_printf_buffer_size;
    instrumentation_device_settings_.descriptor_hashing = global_settings.descriptor_hashing;
    instrumentation_device_settings_.descriptor_hashing_total_descriptors = global_settings.descriptor_hashing_total_descriptors;
    instrumentation_device_settings_.cached_descriptor_size = &device_state->cached_descriptor_size;
    instrumentation_device_settings_.phys_dev_props = &phys_dev_props;
    instrumentation_device_settings_.phys_dev_ext_props = &phys_dev_ext_props;
    instrumentation_device_settings_.enabled_features = &modified_features;
}

void GpuShaderInstrumentor::Cleanup() {
    for (uint32_t i = 0; i < vvl::DescriptorModeCount; i++) {
        if (instrumentation_desc_layout_[i]) {
            DispatchDestroyDescriptorSetLayout(device, instrumentation_desc_layout_[i], nullptr);
            instrumentation_desc_layout_[i] = VK_NULL_HANDLE;
        }
        if (dummy_desc_layout_[i]) {
            DispatchDestroyDescriptorSetLayout(device, dummy_desc_layout_[i], nullptr);
            dummy_desc_layout_[i] = VK_NULL_HANDLE;
        }
        if (instrumentation_pipeline_layout_[i]) {
            DispatchDestroyPipelineLayout(device, instrumentation_pipeline_layout_[i], nullptr);
            instrumentation_pipeline_layout_[i] = VK_NULL_HANDLE;
        }
    }
}

void GpuShaderInstrumentor::PreCallRecordDestroyDevice(VkDevice device, const VkAllocationCallbacks* pAllocator,
                                                       const RecordObject& record_obj) {
    Cleanup();
    DeviceProxy::PreCallRecordDestroyDevice(device, pAllocator, record_obj);
}

// Just gives a warning about a possible deadlock.
bool GpuShaderInstrumentor::ValidateCmdWaitEvents(VkCommandBuffer command_buffer, VkPipelineStageFlags2 src_stage_mask,
                                                  const Location& loc) const {
    if (src_stage_mask & VK_PIPELINE_STAGE_2_HOST_BIT) {
        std::ostringstream error_msg;
        error_msg << loc.Message()
                  << " recorded with VK_PIPELINE_STAGE_HOST_BIT set. GPU-Assisted validation waits on queue completion. This wait "
                     "could block the host's signaling of this event, resulting in deadlock.";
        InternalError(command_buffer, loc, error_msg.str().c_str());
    }
    return false;
}

bool GpuShaderInstrumentor::PreCallValidateCmdWaitEvents(
    VkCommandBuffer commandBuffer, uint32_t eventCount, const VkEvent* pEvents, VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask, uint32_t memoryBarrierCount, const VkMemoryBarrier* pMemoryBarriers,
    uint32_t bufferMemoryBarrierCount, const VkBufferMemoryBarrier* pBufferMemoryBarriers, uint32_t imageMemoryBarrierCount,
    const VkImageMemoryBarrier* pImageMemoryBarriers, const ErrorObject& error_obj) const {
    return ValidateCmdWaitEvents(commandBuffer, static_cast<VkPipelineStageFlags2>(srcStageMask), error_obj.location);
}

bool GpuShaderInstrumentor::PreCallValidateCmdWaitEvents2KHR(VkCommandBuffer commandBuffer, uint32_t eventCount,
                                                             const VkEvent* pEvents, const VkDependencyInfoKHR* pDependencyInfos,
                                                             const ErrorObject& error_obj) const {
    return PreCallValidateCmdWaitEvents2(commandBuffer, eventCount, pEvents, pDependencyInfos, error_obj);
}

bool GpuShaderInstrumentor::PreCallValidateCmdWaitEvents2(VkCommandBuffer commandBuffer, uint32_t eventCount,
                                                          const VkEvent* pEvents, const VkDependencyInfo* pDependencyInfos,
                                                          const ErrorObject& error_obj) const {
    VkPipelineStageFlags2 src_stage_mask = 0;

    for (uint32_t i = 0; i < eventCount; i++) {
        auto exec_scopes = sync_utils::GetExecScopes(pDependencyInfos[i]);
        src_stage_mask |= exec_scopes.src;
    }

    return ValidateCmdWaitEvents(commandBuffer, src_stage_mask, error_obj.location);
}

vvl::DescriptorMode GpuShaderInstrumentor::SelectDescriptorModeFromDSL(uint32_t set_layout_count,
                                                                       const VkDescriptorSetLayout* set_layouts) const {
    vvl::DescriptorMode mode = vvl::DescriptorModeClassic;
    if (IsExtEnabled(extensions.vk_ext_descriptor_buffer)) {
        if (set_layout_count > 0) {
            // It is valid to have null DSL (using GPL) so need to find the first valid
            for (uint32_t i = 0; i < set_layout_count; i++) {
                // VU 08008 forces all layouts to have this flag, so only need to check first flag
                if (set_layouts[i]) {
                    const auto& dsl_state = Get<vvl::DescriptorSetLayout>(set_layouts[i]);
                    if (dsl_state->GetCreateFlags() & VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT) {
                        mode = vvl::DescriptorModeBuffer;
                        break;
                    }
                }
            }
        } else if (enabled_features.descriptorBuffer && hint_descriptor_buffer_) {
            // At this point, we have actually zero way to know how this VkPipelineLayout/VkShaderEXT is going to be used because
            // the extension never added a flag for creation time here.... so assume that if the descriptorBuffer feature is
            // enabled and we have a "hint" it is used, that the app is using it.
            // This is such a rare case (really just for over simple tests) it likely is good enough of a solution for now.
            //
            // The alternative is having to  2 versions a modified handle and swap it out later (while crying).
            mode = vvl::DescriptorModeBuffer;
        }
    }
    return mode;
}

void GpuShaderInstrumentor::PreCallRecordCreatePipelineLayout(VkDevice device, const VkPipelineLayoutCreateInfo* pCreateInfo,
                                                              const VkAllocationCallbacks* pAllocator,
                                                              VkPipelineLayout* pPipelineLayout, const RecordObject& record_obj,
                                                              chassis::CreatePipelineLayout& chassis_state) {
    if (gpuav_settings.IsSpirvModified()) {
        if (chassis_state.modified_create_info.setLayoutCount > instrumentation_desc_set_bind_index_) {
            std::ostringstream strm;
            strm << "pCreateInfo::setLayoutCount (" << chassis_state.modified_create_info.setLayoutCount
                 << ") will conflict with validation's descriptor set at slot " << instrumentation_desc_set_bind_index_ << ". "
                 << "This Pipeline Layout has too many descriptor sets that will not allow GPU shader instrumentation to be setup "
                    "for pipelines created with it, therefore no validation error will be reported for them by GPU-AV at runtime.";
            InternalWarning(device, record_obj.location, strm.str().c_str());
        } else {
            vvl::DescriptorMode mode = SelectDescriptorModeFromDSL(pCreateInfo->setLayoutCount, pCreateInfo->pSetLayouts);

            // Modify the pipeline layout by:
            // 1. Copying the caller's descriptor set desc_layouts
            // 2. Fill in dummy descriptor layouts up to the max binding
            // 3. Fill in with the debug descriptor layout at the max binding slot
            chassis_state.new_layouts.reserve(instrumentation_desc_set_bind_index_ + 1);
            chassis_state.new_layouts.insert(chassis_state.new_layouts.end(), &pCreateInfo->pSetLayouts[0],
                                             &pCreateInfo->pSetLayouts[pCreateInfo->setLayoutCount]);
            for (uint32_t i = pCreateInfo->setLayoutCount; i < instrumentation_desc_set_bind_index_; ++i) {
                chassis_state.new_layouts.push_back(dummy_desc_layout_[mode]);
            }
            chassis_state.new_layouts.push_back(instrumentation_desc_layout_[mode]);
            chassis_state.modified_create_info.pSetLayouts = chassis_state.new_layouts.data();
            chassis_state.modified_create_info.setLayoutCount = instrumentation_desc_set_bind_index_ + 1;
        }
    }
}

void GpuShaderInstrumentor::PreCallRecordSetDebugUtilsObjectNameEXT(VkDevice device, const VkDebugUtilsObjectNameInfoEXT* pNameInfo,
                                                                    const RecordObject& record_obj) {
    // Warning: This function is not thread safe WRT pipeline state accesses.
    // It is assumed that in most cases, objects are named right after being created,
    // and concurrent accesses should not be a worry.

    if (!gpuav_settings.select_instrumented_shaders) {
        return;
    }

    if (!gpuav_settings.IsSpirvModified()) {
        return;
    }
    if (!pNameInfo->pObjectName) {
        return;
    }

    if (!gpuav_settings.MatchesAnyShaderSelectionRegex(pNameInfo->pObjectName)) {
        return;
    }

    if (disabled[handle_wrapping]) {
        InternalError(LogObjectList(), record_obj.location,
                      "For GPU-AV selective pipeline instrumentation post creation to work, handle wrapping needs to be enabled.");
        return;
    }

    if (pNameInfo->objectType == VK_OBJECT_TYPE_PIPELINE) {
        VkPipeline wrapped_pipeline = CastFromUint64<VkPipeline>(pNameInfo->objectHandle);
        auto pipeline_state = Get<vvl::Pipeline>(wrapped_pipeline);
        ASSERT_AND_RETURN(pipeline_state);
        PipelineSubState& pipeline_sub_state = SubState(*pipeline_state);

        if (pipeline_sub_state.status.host.is_instrumented) {
            return;
        }

        if (!NeedPipelineCreationShaderInstrumentation(*pipeline_state, record_obj.location)) {
            return;
        }

        auto layer_data = vvl::GetDispatchDevice(device);
        ASSERT_AND_RETURN(layer_data);

        // The pipeline was selected by name, not by individual shader name, so force all its shaders to be instrumented
        for (const auto& stage_state : pipeline_state->stage_states) {
            if (stage_state.module_state && stage_state.module_state->VkHandle() != VK_NULL_HANDLE) {
                selected_instrumented_shaders.insert(stage_state.module_state->VkHandle());
            }
        }

        // Can't instrument ray tracing pipeline post creation,
        // As corresponding shader binding tables may have already been created.
        if (!IsValueIn(pipeline_state->pipeline_type, {VK_PIPELINE_BIND_POINT_GRAPHICS, VK_PIPELINE_BIND_POINT_COMPUTE})) {
            InternalWarning(device, record_obj.location,
                            "Only graphics and compute pipelines can be instrumented after they are created, this pipeline will "
                            "not be instrumented. Set the name before creating the pipeline to have it selected.");
            return;
        }

        VkPipeline instrumented_pipeline = VK_NULL_HANDLE;
        if (pipeline_state->linking_shaders == 0) {
            std::vector<chassis::ShaderInstrumentationMetadata> shader_instrumentation_metadata;
            if (pipeline_state->pipeline_type == VK_PIPELINE_BIND_POINT_GRAPHICS) {
                vku::safe_VkGraphicsPipelineCreateInfo new_pipeline_ci(pipeline_state->GraphicsCreateInfo());
                new_pipeline_ci.flags &= ~VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT;
                const bool success = PreCallRecordPipelineCreationShaderInstrumentation(
                    nullptr, *pipeline_state, new_pipeline_ci, uint32_t(pipeline_state->stage_states.size()), record_obj.location,
                    shader_instrumentation_metadata);
                if (!success) {
                    InternalError(device, record_obj.location,
                                  "Failed to instrument graphics pipeline in SetDebugUtilsObjectNameEXT.");
                    return;
                }

                layer_data->UnwrapGraphicsPipelineCreateInfoHandles(new_pipeline_ci);
                const VkResult result = layer_data->device_dispatch_table.CreateGraphicsPipelines(
                    device, VK_NULL_HANDLE, 1, new_pipeline_ci.ptr(), nullptr, &instrumented_pipeline);
                if (result != VK_SUCCESS || instrumented_pipeline == VK_NULL_HANDLE) {
                    InternalError(device, record_obj.location,
                                  "Failed to create instrumented graphics pipeline in SetDebugUtilsObjectNameEXT.");
                    return;
                }
            } else if (pipeline_state->pipeline_type == VK_PIPELINE_BIND_POINT_COMPUTE) {
                vku::safe_VkComputePipelineCreateInfo new_pipeline_ci(pipeline_state->ComputeCreateInfo());
                new_pipeline_ci.flags &= ~VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT;
                const bool success = PreCallRecordPipelineCreationShaderInstrumentation(
                    nullptr, *pipeline_state, new_pipeline_ci, uint32_t(pipeline_state->stage_states.size()), record_obj.location,
                    shader_instrumentation_metadata);
                if (!success) {
                    InternalError(device, record_obj.location,
                                  "Failed to instrument compute pipeline in SetDebugUtilsObjectNameEXT.");
                    return;
                }

                layer_data->UnwrapComputePipelineCreateInfoHandles(new_pipeline_ci);
                const VkResult result = layer_data->device_dispatch_table.CreateComputePipelines(
                    device, VK_NULL_HANDLE, 1, new_pipeline_ci.ptr(), nullptr, &instrumented_pipeline);
                if (result != VK_SUCCESS || instrumented_pipeline == VK_NULL_HANDLE) {
                    InternalError(device, record_obj.location,
                                  "Failed to create instrumented compute pipeline in SetDebugUtilsObjectNameEXT.");
                    return;
                }
            }

            PostCallRecordPipelineCreationShaderInstrumentation(*pipeline_state, uint32_t(pipeline_state->stage_states.size()),
                                                                shader_instrumentation_metadata);
        } else {
            vku::safe_VkGraphicsPipelineCreateInfo new_pipeline_ci(pipeline_state->GraphicsCreateInfo());
            const bool success = PreCallRecordPipelineCreationShaderInstrumentationGPL(nullptr, *pipeline_state, new_pipeline_ci,
                                                                                       record_obj.location);
            if (!success) {
                InternalError(device, record_obj.location,
                              "Failed to instrument graphics pipeline library in SetDebugUtilsObjectNameEXT.");
                return;
            }

            layer_data->UnwrapGraphicsPipelineCreateInfoHandles(new_pipeline_ci);
            const VkResult result = layer_data->device_dispatch_table.CreateGraphicsPipelines(
                device, VK_NULL_HANDLE, 1, new_pipeline_ci.ptr(), nullptr, &instrumented_pipeline);
            if (result != VK_SUCCESS || instrumented_pipeline == VK_NULL_HANDLE) {
                InternalError(device, record_obj.location,
                              "Failed to create instrumented graphics pipeline in SetDebugUtilsObjectNameEXT.");
                return;
            }
        }

        const VkPipeline old_pipeline = layer_data->Replace(pipeline_state->VkHandle(), instrumented_pipeline);
        pipeline_sub_state.AddHandleToDestroy(old_pipeline);
    }

    if (pNameInfo->objectType == VK_OBJECT_TYPE_SHADER_EXT) {
        VkShaderEXT wrapped_shader = CastFromUint64<VkShaderEXT>(pNameInfo->objectHandle);
        auto shader_state = Get<vvl::ShaderObject>(wrapped_shader);
        ASSERT_AND_RETURN(shader_state);
        ShaderObjectSubState& shader_sub_state = SubState(*shader_state);
        if (shader_sub_state.instrumented_status.host.is_instrumented) {
            return;
        }

        if (!shader_sub_state.original_module) {
            return;
        }

        vku::safe_VkShaderCreateInfoEXT new_shader_ci(shader_sub_state.original_create_info);
        new_shader_ci.codeSize = shader_sub_state.original_module->words_.size() * sizeof(uint32_t);
        new_shader_ci.pCode = shader_sub_state.original_module->words_.data();
        chassis::ShaderObject chassis_state(1, new_shader_ci.ptr());

        VkShaderEXT instrumented_shader = VK_NULL_HANDLE;
        chassis_state.force_shader_instrumentation = true;
        PreCallRecordCreateShadersEXT(device, 1, new_shader_ci.ptr(), nullptr, &wrapped_shader, record_obj, chassis_state);

        new_shader_ci = chassis_state.modified_create_infos[0];

        auto layer_data = vvl::GetDispatchDevice(device);
        ASSERT_AND_RETURN(layer_data);

        layer_data->UnwrapShaderObjectCreateInfoHandles(new_shader_ci);
        const VkResult result =
            layer_data->device_dispatch_table.CreateShadersEXT(device, 1, new_shader_ci.ptr(), nullptr, &instrumented_shader);
        if (result != VK_SUCCESS || instrumented_shader == VK_NULL_HANDLE) {
            InternalError(device, record_obj.location, "Failed to create instrumented VkShaderEXT in SetDebugUtilsObjectNameEXT.");
            return;
        }

        const VkShaderEXT old_shader = layer_data->Replace(wrapped_shader, instrumented_shader);
        shader_sub_state.AddHandleToDestroy(old_shader);

        PostCallRecordCreateShadersEXT(device, 1, new_shader_ci.ptr(), nullptr, &wrapped_shader, record_obj, chassis_state);
    }
}

void GpuShaderInstrumentor::PostCallRecordCreateShaderModule(VkDevice device, const VkShaderModuleCreateInfo* pCreateInfo,
                                                             const VkAllocationCallbacks* pAllocator, VkShaderModule* pShaderModule,
                                                             const RecordObject& record_obj,
                                                             chassis::CreateShaderModule& chassis_state) {
    if (record_obj.result != VK_SUCCESS) {
        return;
    }

    // By default, we instrument everything, but if the setting is enabled, we only will instrument the shaders the app picks
    if (gpuav_settings.select_instrumented_shaders && IsSelectiveInstrumentationEnabled(pCreateInfo->pNext)) {
        // If this is being filled up, likely only a few shaders and the app scope is narrowed down, so no need to spend time
        // removing these later
        selected_instrumented_shaders.insert(*pShaderModule);
    };
}

// We on the spot create a VkShaderEXT without instrumentation to return to the user
// We assume people are not trying to use GPU-AV while calling vkGetShaderBinaryDataEXT
// But this is needed for things like CTS that are using this to mock a fake Binary Shader Object
void GpuShaderInstrumentor::PreCallRecordGetShaderBinaryDataEXT(VkDevice device, VkShaderEXT shader, size_t* pDataSize, void* pData,
                                                                const RecordObject& record_obj,
                                                                chassis::ShaderBinaryData& chassis_state) {
    const auto& shader_object_state = Get<vvl::ShaderObject>(shader);
    ASSERT_AND_RETURN(shader_object_state);
    auto& sub_state = SubState(*shader_object_state);

    VkShaderEXT original_handle = VK_NULL_HANDLE;

    auto it = instrumented_shaders_map_.find(sub_state.unique_shader_id);
    if (it == instrumented_shaders_map_.end() || it->second.original_spirv.empty()) {
        // This will occur if the shader was so simple we didn't even instrument anything
        return;
    }

    // The original pCode might be gone, so need to make a shallow copy and put original SPIR-V inside
    VkShaderCreateInfoEXT create_info_copy = *sub_state.original_create_info.ptr();
    // The pCode doesn't live in the safe struct, we need to grab it from our other map
    const gpuav::InstrumentedShader* instrumented_shader = &it->second;
    create_info_copy.pCode = instrumented_shader->original_spirv.data();
    create_info_copy.codeSize = instrumented_shader->original_spirv.size() * sizeof(uint32_t);

    // Only warn on the first call to query the size
    if (pData == nullptr) {
        InternalWarning(
            shader, record_obj.location,
            "GPU-AV instruments all shaders at vkCreateShadersEXT time, this means there are embedded descriptors bound "
            "that we can't detect if needed or not later.\nWe will be calling vkCreateShadersEXT again now to create the "
            "original shader to pass down to the driver.");
    }

    // vkGetShaderBinaryDataEXT will be called twice, only need to re-created once
    if (sub_state.original_handle == VK_NULL_HANDLE) {
        if (DispatchCreateShadersEXT(device, 1, &create_info_copy, nullptr, &original_handle) != VK_SUCCESS) {
            InternalError(shader, record_obj.location, "Failed to re-create the original shader.");
            return;
        }
        sub_state.original_handle = original_handle;  // will be destroyed later
    }

    chassis_state.modified_shader_handle = sub_state.original_handle;
}

static spirv::InstrumentationRobustness ResolveRobustness(bool device_robust_buffer_access, const void* pipeline_pnext,
                                                          const void* stage_pnext) {
    spirv::InstrumentationRobustness robustness;
    robustness.uniform_buffer = device_robust_buffer_access;
    robustness.storage_buffer = device_robust_buffer_access;
    robustness.vertex_input = device_robust_buffer_access;

    // Stage take precedence over the pipeline
    const auto* robustness_info = vku::FindStructInPNextChain<VkPipelineRobustnessCreateInfo>(stage_pnext);
    if (!robustness_info) {
        robustness_info = vku::FindStructInPNextChain<VkPipelineRobustnessCreateInfo>(pipeline_pnext);
    }
    if (robustness_info) {
        // VK_EXT_pipeline_robustness can enable or disable robustness for a pipeline regardless of the robustBufferAccess feature
        if (robustness_info->uniformBuffers != VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DEVICE_DEFAULT) {
            robustness.uniform_buffer = robustness_info->uniformBuffers != VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DISABLED;
        }
        if (robustness_info->storageBuffers != VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DEVICE_DEFAULT) {
            robustness.storage_buffer = robustness_info->storageBuffers != VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DISABLED;
        }
        if (robustness_info->vertexInputs != VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DEVICE_DEFAULT) {
            robustness.vertex_input = robustness_info->vertexInputs != VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DISABLED;
        }
    }
    return robustness;
}

bool GpuShaderInstrumentor::PreCallRecordShaderObjectInstrumentation(vku::safe_VkShaderCreateInfoEXT& modified_create_info,
                                                                     const Location& create_info_loc,
                                                                     chassis::ShaderObjectInstrumentationData& instrumentation_data,
                                                                     const vvl::DescriptorMode descriptor_mode) {
    const uint32_t unique_shader_id = unique_shader_module_id_++;

    std::vector<uint32_t>& instrumented_spirv = instrumentation_data.instrumented_spirv;
    spirv::InstrumentationInterface interface(create_info_loc);
    interface.unique_shader_id = unique_shader_id;
    interface.entry_point_name = modified_create_info.pName;
    interface.entry_point_stage = modified_create_info.stage;
    interface.specialization_info = modified_create_info.pSpecializationInfo->ptr();
    interface.mapping_info = vku::FindStructInPNextChain<VkShaderDescriptorSetAndBindingMappingInfoEXT>(modified_create_info.pNext);
    interface.has_task_shader = (modified_create_info.flags & VK_SHADER_CREATE_NO_TASK_SHADER_BIT_EXT) == 0;
    interface.robustness = ResolveRobustness(modified_features.robustBufferAccess, nullptr, nullptr);
    interface.descriptor_mode = descriptor_mode;

    BuildDescriptorSetLayoutInfo(modified_create_info, interface.instrumentation_dsl);

    InstrumentShader(
        vvl::make_span(static_cast<const uint32_t*>(modified_create_info.pCode), modified_create_info.codeSize / sizeof(uint32_t)),
        interface, instrumentation_data.status, instrumented_spirv);

    if (instrumentation_data.status.host.is_instrumented) {
        instrumentation_data.unique_shader_id = unique_shader_id;
        modified_create_info.pCode = instrumented_spirv.data();
        modified_create_info.codeSize = instrumented_spirv.size() * sizeof(uint32_t);
    }
    return instrumentation_data.status.host.is_instrumented;
}

void GpuShaderInstrumentor::PreCallRecordCreateShadersEXT(VkDevice device, uint32_t createInfoCount,
                                                          const VkShaderCreateInfoEXT* pCreateInfos,
                                                          const VkAllocationCallbacks* pAllocator, VkShaderEXT* pShaders,
                                                          const RecordObject& record_obj, chassis::ShaderObject& chassis_state) {
    if (!gpuav_settings.IsSpirvModified()) {
        return;
    }

    // Resize here so if using just CoreCheck we don't waste time allocating this
    chassis_state.instrumentations_data.resize(createInfoCount);
    chassis_state.modified_create_infos.resize(createInfoCount);

    for (uint32_t i = 0; i < createInfoCount; ++i) {
        // Need deep copy as there might be pNext items
        vku::safe_VkShaderCreateInfoEXT& new_create_info = chassis_state.modified_create_infos[i];
        new_create_info.initialize(&pCreateInfos[i]);

        if (new_create_info.codeType != VK_SHADER_CODE_TYPE_SPIRV_EXT) {
            if (!reported_code_type_binary_ && new_create_info.codeType == VK_SHADER_CODE_TYPE_BINARY_EXT) {
                reported_code_type_binary_ = true;
                InternalWarning(
                    device, record_obj.location,
                    "VK_SHADER_CODE_TYPE_BINARY_EXT is being used, but GPU-AV and DebugPrintf have no way of knowing what is "
                    "inside this binary shader and will skip this and ALL other shaders with VK_SHADER_CODE_TYPE_SPIRV_EXT\n"
                    "To support this would require a very complex level of versioning of our instrumented shaders and a simpler "
                    "solution is use the SPIR-V if you want to use debugging tools.");
            }
            continue;
        } else if (!chassis_state.force_shader_instrumentation && !chassis_state.module_states[i]) {
            continue;
        }

        const Location& create_info_loc = record_obj.location.dot(vvl::Field::pCreateInfos, i);
        auto& instrumentation_data = chassis_state.instrumentations_data[i];

        // See pipeline version for explanation
        if (new_create_info.flags & VK_SHADER_CREATE_INDIRECT_BINDABLE_BIT_EXT) {
            InternalError(device, create_info_loc,
                          "Unable to instrument shader using VkIndirectExecutionSetEXT validly, things might work, but likely will "
                          "not because of GPU-AV's usage of VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC (If you don't "
                          "need VK_SHADER_CREATE_INDIRECT_BINDABLE_BIT_EXT, turn it off).");
        }

        if (new_create_info.setLayoutCount > instrumentation_desc_set_bind_index_) {
            std::ostringstream strm;
            strm << "pCreateInfos[" << i << "]::setLayoutCount (" << new_create_info.setLayoutCount
                 << ") will conflict with validation's descriptor set at slot " << instrumentation_desc_set_bind_index_ << ". "
                 << "This Shader Object has too many descriptor sets that will not allow GPU shader instrumentation to be setup "
                    "for VkShaderEXT created with it, therefore no validation error will be reported for them by GPU-AV at "
                    "runtime.";
            InternalWarning(device, record_obj.location, strm.str().c_str());
        }
        // Because shader objects can be instrumented post creation at object labeling time,
        // a mechanism is needed to bypass selective shader instrumentation at this level.
        // In this case, the decision to instrument or not is done at RecordSetDebugUtilsObjectNameEXT time.
        else if (!chassis_state.force_shader_instrumentation && gpuav_settings.select_instrumented_shaders &&
                 !IsSelectiveInstrumentationEnabled(new_create_info.pNext)) {
            continue;
        } else {
            // Modify the pipeline layout by:
            // 1. Copying the caller's descriptor set desc_layouts
            // 2. Fill in dummy descriptor layouts up to the max binding
            // 3. Fill in with the debug descriptor layout at the max binding slot
            const VkShaderCreateInfoEXT& original_create_info = pCreateInfos[i];

            const vvl::DescriptorMode mode =
                (original_create_info.flags & VK_SHADER_CREATE_DESCRIPTOR_HEAP_BIT_EXT)
                    ? vvl::DescriptorMode::DescriptorModeHeap
                    : SelectDescriptorModeFromDSL(original_create_info.setLayoutCount, original_create_info.pSetLayouts);
            instrumentation_data.status.host.descriptor_mode = mode;
            if (mode == vvl::DescriptorMode::DescriptorModeHeap) {
                chassis_state.is_modified |=
                    PreCallRecordShaderObjectInstrumentation(new_create_info, create_info_loc, instrumentation_data, mode);
                if (chassis_state.is_modified) {
                    // Prevents adding extra (but still valid) mappings for no reason if they will never be used
                    AddDescriptorHeapMappings(reinterpret_cast<VkBaseOutStructure*>(&new_create_info));
                }
            } else {
                // We need to remove the old layouts we copied in safe_VkShaderCreateInfoEXT::initialize
                if (new_create_info.pSetLayouts) {
                    delete[] new_create_info.pSetLayouts;
                }

                new_create_info.setLayoutCount = instrumentation_desc_set_bind_index_ + 1;
                new_create_info.pSetLayouts = new VkDescriptorSetLayout[new_create_info.setLayoutCount];
                for (uint32_t k = 0; k < original_create_info.setLayoutCount; ++k) {
                    new_create_info.pSetLayouts[k] = original_create_info.pSetLayouts[k];
                }
                for (uint32_t k = original_create_info.setLayoutCount; k < instrumentation_desc_set_bind_index_; ++k) {
                    new_create_info.pSetLayouts[k] = dummy_desc_layout_[mode];
                }
                new_create_info.pSetLayouts[instrumentation_desc_set_bind_index_] = instrumentation_desc_layout_[mode];

                chassis_state.is_modified |=
                    PreCallRecordShaderObjectInstrumentation(new_create_info, create_info_loc, instrumentation_data, mode);
            }
        }
    }

    chassis_state.pCreateInfosEXT = reinterpret_cast<VkShaderCreateInfoEXT*>(chassis_state.modified_create_infos.data());
}

void GpuShaderInstrumentor::PostCallRecordCreateShadersEXT(VkDevice device, uint32_t createInfoCount,
                                                           const VkShaderCreateInfoEXT* pCreateInfos,
                                                           const VkAllocationCallbacks* pAllocator, VkShaderEXT* pShaders,
                                                           const RecordObject& record_obj, chassis::ShaderObject& chassis_state) {
    if (!gpuav_settings.IsSpirvModified()) {
        return;
    }

    if (!gpuav_settings.select_instrumented_shaders && !chassis_state.is_modified) {
        // This can occur if the driver failed to compile the instrumented shader or if a PreCall step failed
        return;
    }

    for (uint32_t i = 0; i < createInfoCount; ++i) {
        // If there are multiple shaders being created, and one is bad, will return a non VK_SUCCESS but we need to check if the
        // VkShaderEXT was null or not to actually know if it was created
        const VkShaderEXT shader_handle = pShaders[i];
        if (shader_handle == VK_NULL_HANDLE) {
            continue;
        }
        const auto& shader_object_state = Get<vvl::ShaderObject>(shader_handle);
        ASSERT_AND_CONTINUE(shader_object_state);
        auto& sub_state = SubState(*shader_object_state);

        auto& instrumentation_data = chassis_state.instrumentations_data[i];

        // If select_instrumented_shaders is enabled, GPU-AV might need
        // SPIR-V code at object labeling time to instrument.
        // Save state needed to do that.
        if (gpuav_settings.select_instrumented_shaders && !instrumentation_data.status.host.is_instrumented &&
            pCreateInfos[i].codeType == VK_SHADER_CODE_TYPE_SPIRV_EXT) {
            sub_state.original_create_info.initialize(&pCreateInfos[i]);
            sub_state.original_module = chassis_state.module_states[i];
        }

        if (!chassis_state.is_modified) {
            continue;
        }

        // if the shader for some reason was not instrumented, there is nothing to save
        // (like not using VK_SHADER_CODE_TYPE_SPIRV_EXT)
        if (!instrumentation_data.status.host.is_instrumented) {
            continue;
        }

        sub_state.original_create_info.initialize(&pCreateInfos[i]);
        sub_state.instrumented_status.Append(instrumentation_data.status);
        sub_state.unique_shader_id = instrumentation_data.unique_shader_id;
        // No pCode deep copy

        // We currently need to store a copy of the original, non-instrumented shader so if there is debug information.
        std::vector<uint32_t> code;
        if (shader_object_state->stage.spirv_state) {
            code = shader_object_state->stage.spirv_state->words_;
        }

        instrumented_shaders_map_.insert_or_assign(instrumentation_data.unique_shader_id, VK_NULL_HANDLE, VK_NULL_HANDLE,
                                                   shader_handle, 0u, std::move(code),
                                                   std::move(instrumentation_data.status.device));
    }
}

void GpuShaderInstrumentor::PreCallRecordDestroyShaderEXT(VkDevice device, VkShaderEXT shader,
                                                          const VkAllocationCallbacks* pAllocator, const RecordObject& record_obj) {
    if (auto shader_object_state = Get<vvl::ShaderObject>(shader)) {
        auto& sub_state = SubState(*shader_object_state);
        EraseInstrumentedShaders({sub_state.unique_shader_id});

        if (sub_state.original_handle != VK_NULL_HANDLE) {
            DispatchDestroyShaderEXT(device, sub_state.original_handle, nullptr);
        }
    }
}

void GpuShaderInstrumentor::PreCallRecordCreateGraphicsPipelines(VkDevice device, VkPipelineCache pipelineCache, uint32_t count,
                                                                 const VkGraphicsPipelineCreateInfo* pCreateInfos,
                                                                 const VkAllocationCallbacks* pAllocator, VkPipeline* pPipelines,
                                                                 const RecordObject& record_obj, PipelineStates& pipeline_states,
                                                                 chassis::CreateGraphicsPipelines& chassis_state) {
    if (!gpuav_settings.IsSpirvModified()) {
        return;
    }

    chassis_state.shader_instrumentations_metadata.resize(count);
    chassis_state.modified_create_infos.resize(count);

    for (uint32_t i = 0; i < count; ++i) {
        const auto& pipeline_state = pipeline_states[i];
        const Location create_info_loc = record_obj.location.dot(vvl::Field::pCreateInfos, i);

        // Need to make a deep copy so if SPIR-V is inlined, user doesn't see it after the call
        auto& new_pipeline_ci = chassis_state.modified_create_infos[i];
        new_pipeline_ci.initialize(&pipeline_state->GraphicsCreateInfo());

        if (!NeedPipelineCreationShaderInstrumentation(*pipeline_state, create_info_loc)) {
            continue;
        }

        auto& shader_instrumentation_metadata = chassis_state.shader_instrumentations_metadata[i];

        bool success = false;
        if (pipeline_state->linking_shaders != 0) {
            success = PreCallRecordPipelineCreationShaderInstrumentationGPL(pAllocator, *pipeline_state, new_pipeline_ci,
                                                                            create_info_loc);
        } else {
            success = PreCallRecordPipelineCreationShaderInstrumentation(pAllocator, *pipeline_state, new_pipeline_ci,
                                                                         uint32_t(pipeline_state->stage_states.size()),
                                                                         create_info_loc, shader_instrumentation_metadata);
        }
        if (!success) {
            return;
        }
    }

    chassis_state.is_modified = true;
    chassis_state.pCreateInfos = reinterpret_cast<VkGraphicsPipelineCreateInfo*>(chassis_state.modified_create_infos.data());
}

void GpuShaderInstrumentor::PreCallRecordCreateComputePipelines(VkDevice device, VkPipelineCache pipelineCache, uint32_t count,
                                                                const VkComputePipelineCreateInfo* pCreateInfos,
                                                                const VkAllocationCallbacks* pAllocator, VkPipeline* pPipelines,
                                                                const RecordObject& record_obj, PipelineStates& pipeline_states,
                                                                chassis::CreateComputePipelines& chassis_state) {
    if (!gpuav_settings.IsSpirvModified()) {
        return;
    }

    chassis_state.shader_instrumentations_metadata.resize(count);
    chassis_state.modified_create_infos.resize(count);

    for (uint32_t i = 0; i < count; ++i) {
        const auto& pipeline_state = pipeline_states[i];
        const Location create_info_loc = record_obj.location.dot(vvl::Field::pCreateInfos, i);

        // Need to make a deep copy so if SPIR-V is inlined, user doesn't see it after the call
        auto& new_pipeline_ci = chassis_state.modified_create_infos[i];
        new_pipeline_ci.initialize(&pipeline_state->ComputeCreateInfo());

        if (!NeedPipelineCreationShaderInstrumentation(*pipeline_state, create_info_loc)) {
            continue;
        }

        auto& shader_instrumentation_metadata = chassis_state.shader_instrumentations_metadata[i];

        bool success = PreCallRecordPipelineCreationShaderInstrumentation(pAllocator, *pipeline_state, new_pipeline_ci, 1,
                                                                          create_info_loc, shader_instrumentation_metadata);
        if (!success) {
            return;
        }
    }

    chassis_state.is_modified = true;
    chassis_state.pCreateInfos = reinterpret_cast<VkComputePipelineCreateInfo*>(chassis_state.modified_create_infos.data());
}

void GpuShaderInstrumentor::PreCallRecordCreateRayTracingPipelinesKHR(
    VkDevice device, VkDeferredOperationKHR deferredOperation, VkPipelineCache pipelineCache, uint32_t count,
    const VkRayTracingPipelineCreateInfoKHR* pCreateInfos, const VkAllocationCallbacks* pAllocator, VkPipeline* pPipelines,
    const RecordObject& record_obj, PipelineStates& pipeline_states, chassis::CreateRayTracingPipelinesKHR& chassis_state) {
    if (!gpuav_settings.IsSpirvModified()) {
        return;
    }

    chassis_state.shader_instrumentations_metadata.resize(count);
    chassis_state.modified_create_infos.resize(count);

    for (uint32_t i = 0; i < count; ++i) {
        const auto& pipeline_state = pipeline_states[i];
        const Location create_info_loc = record_obj.location.dot(vvl::Field::pCreateInfos, i);

        // Need to make a deep copy so if SPIR-V is inlined, user doesn't see it after the call
        auto& new_pipeline_ci = chassis_state.modified_create_infos[i];
        new_pipeline_ci.initialize(&pipeline_state->RayTracingCreateInfo());

        if (!NeedPipelineCreationShaderInstrumentation(*pipeline_state, create_info_loc)) {
            continue;
        }

        auto& shader_instrumentation_metadata = chassis_state.shader_instrumentations_metadata[i];

        // Ray tracing pipelines can be made of libraries, but contrary to GPL instrumentation is not postponed
        // to final link time, and done at ray tracing library creation time.
        // => No need to iterate over shader stages coming from libraries,
        // stop at VkRayTracingPipelineCreateInfoKHR::stageCount
        // Note: This code implicitly relies on the fact that in pipeline_state->stage_states,
        // stages coming from libraries are added last.
        bool success = PreCallRecordPipelineCreationShaderInstrumentation(pAllocator, *pipeline_state, new_pipeline_ci,
                                                                          new_pipeline_ci.stageCount, create_info_loc,
                                                                          shader_instrumentation_metadata);
        if (!success) {
            return;
        }
    }

    chassis_state.is_modified = true;
    chassis_state.pCreateInfos = reinterpret_cast<VkRayTracingPipelineCreateInfoKHR*>(chassis_state.modified_create_infos.data());
}

template <typename CreateInfos, typename SafeCreateInfos>
static void UtilCopyCreatePipelineFeedbackData(CreateInfos& create_info, SafeCreateInfos& safe_create_info) {
    auto src_feedback_struct = vku::FindStructInPNextChain<VkPipelineCreationFeedbackCreateInfo>(safe_create_info.pNext);
    if (!src_feedback_struct) {
        return;
    }
    auto dst_feedback_struct = const_cast<VkPipelineCreationFeedbackCreateInfo*>(
        vku::FindStructInPNextChain<VkPipelineCreationFeedbackCreateInfo>(create_info.pNext));
    *dst_feedback_struct->pPipelineCreationFeedback = *src_feedback_struct->pPipelineCreationFeedback;
    for (uint32_t j = 0; j < src_feedback_struct->pipelineStageCreationFeedbackCount; j++) {
        dst_feedback_struct->pPipelineStageCreationFeedbacks[j] = src_feedback_struct->pPipelineStageCreationFeedbacks[j];
    }
}

void GpuShaderInstrumentor::PostCallRecordCreateGraphicsPipelines(VkDevice device, VkPipelineCache pipelineCache, uint32_t count,
                                                                  const VkGraphicsPipelineCreateInfo* pCreateInfos,
                                                                  const VkAllocationCallbacks* pAllocator, VkPipeline* pPipelines,
                                                                  const RecordObject& record_obj, PipelineStates& pipeline_states,
                                                                  chassis::CreateGraphicsPipelines& chassis_state) {
    if (!gpuav_settings.IsSpirvModified()) {
        return;
    }
    // VK_PIPELINE_COMPILE_REQUIRED means that the current pipeline creation call was used to poke the driver cache,
    // no pipeline is created in this case
    if (record_obj.result == VK_PIPELINE_COMPILE_REQUIRED) {
        return;
    }
    // This can occur if the driver failed to compile the instrumented shader or if a PreCall step failed
    if (!chassis_state.is_modified) {
        return;
    }

    for (uint32_t i = 0; i < count; ++i) {
        const VkPipeline pipeline_handle = pPipelines[i];
        if (pipeline_handle == VK_NULL_HANDLE) {
            continue;  // vkspec.html#pipelines-multiple
        }

        UtilCopyCreatePipelineFeedbackData(pCreateInfos[i], chassis_state.modified_create_infos[i]);
        auto pipeline_state = Get<vvl::Pipeline>(pipeline_handle);
        ASSERT_AND_CONTINUE(pipeline_state);

        // Move all instrumentation until the final linking time
        if (pipeline_state->create_flags & VK_PIPELINE_CREATE_LIBRARY_BIT_KHR) {
            continue;
        }

        auto& shader_instrumentation_metadata = chassis_state.shader_instrumentations_metadata[i];
        if (pipeline_state->linking_shaders == 0) {
            PostCallRecordPipelineCreationShaderInstrumentation(*pipeline_state, uint32_t(pipeline_state->stage_states.size()),
                                                                shader_instrumentation_metadata);
        }
    }
}

void GpuShaderInstrumentor::PostCallRecordCreateComputePipelines(VkDevice device, VkPipelineCache pipelineCache, uint32_t count,
                                                                 const VkComputePipelineCreateInfo* pCreateInfos,
                                                                 const VkAllocationCallbacks* pAllocator, VkPipeline* pPipelines,
                                                                 const RecordObject& record_obj, PipelineStates& pipeline_states,
                                                                 chassis::CreateComputePipelines& chassis_state) {
    if (!gpuav_settings.IsSpirvModified()) {
        return;
    }
    // VK_PIPELINE_COMPILE_REQUIRED means that the current pipeline creation call was used to poke the driver cache,
    // no pipeline is created in this case
    if (record_obj.result == VK_PIPELINE_COMPILE_REQUIRED) {
        return;
    }
    // This can occur if the driver failed to compile the instrumented shader or if a PreCall step failed
    if (!chassis_state.is_modified) {
        return;
    }

    for (uint32_t i = 0; i < count; ++i) {
        const VkPipeline pipeline_handle = pPipelines[i];
        if (pipeline_handle == VK_NULL_HANDLE) {
            continue;  // vkspec.html#pipelines-multiple
        }

        UtilCopyCreatePipelineFeedbackData(pCreateInfos[i], chassis_state.modified_create_infos[i]);

        auto pipeline_state = Get<vvl::Pipeline>(pipeline_handle);
        ASSERT_AND_CONTINUE(pipeline_state);
        auto& shader_instrumentation_metadata = chassis_state.shader_instrumentations_metadata[i];
        PostCallRecordPipelineCreationShaderInstrumentation(*pipeline_state, 1, shader_instrumentation_metadata);
    }
}

void GpuShaderInstrumentor::PostCallRecordCreateRayTracingPipelinesKHR(
    VkDevice device, VkDeferredOperationKHR deferredOperation, VkPipelineCache pipelineCache, uint32_t count,
    const VkRayTracingPipelineCreateInfoKHR* pCreateInfos, const VkAllocationCallbacks* pAllocator, VkPipeline* pPipelines,
    const RecordObject& record_obj, PipelineStates& pipeline_states,
    std::shared_ptr<chassis::CreateRayTracingPipelinesKHR> chassis_state) {
    // This can occur if the driver failed to compile the instrumented shader or if a PreCall step failed
    if (!chassis_state->is_modified) {
        return;
    }

    if (!gpuav_settings.IsSpirvModified()) {
        return;
    }
    // VK_PIPELINE_COMPILE_REQUIRED means that the current pipeline creation call was used to poke the driver cache,
    // no pipeline is created in this case
    if (record_obj.result == VK_PIPELINE_COMPILE_REQUIRED) {
        return;
    }

    const bool is_operation_deferred = deferredOperation != VK_NULL_HANDLE && record_obj.result == VK_OPERATION_DEFERRED_KHR;

    if (is_operation_deferred) {
        for (uint32_t i = 0; i < count; ++i) {
            UtilCopyCreatePipelineFeedbackData(pCreateInfos[i], chassis_state->modified_create_infos[i]);
        }

        if (dispatch_device_->wrap_handles) {
            deferredOperation = dispatch_device_->Unwrap(deferredOperation);
        }

        auto found = dispatch_device_->deferred_operation_post_check.pop(deferredOperation);
        std::vector<std::function<void(std::pair<uint32_t, VkPipeline*>)>> deferred_op_post_checks;
        if (found->first) {
            deferred_op_post_checks = std::move(found->second);
        } else {
            // vvl::Device::PostCallRecordCreateRayTracingPipelinesKHR should have added a lambda in
            // deferred_operation_post_check for the current deferredOperation.
            // This lambda is responsible for initializing the pipeline state we maintain,
            // this state will be accessed in the following lambda.
            // Given how PostCallRecordCreateRayTracingPipelinesKHR is called in
            // GpuShaderInstrumentor::PostCallRecordCreateRayTracingPipelinesKHR
            // conditions holds as of writing. But it is something we need to be aware of.
            assert(false);
            return;
        }

        deferred_op_post_checks.emplace_back([this, held_chassis_state =
                                                        chassis_state](std::pair<uint32_t, VkPipeline*> pipelines) mutable {
            for (const auto [pipe_i, pipe] : vvl::enumerate(pipelines.second, pipelines.first)) {
                std::shared_ptr<vvl::Pipeline> pipeline_state = ((GpuShaderInstrumentor*)this)->Get<vvl::Pipeline>(pipe);
                ASSERT_AND_CONTINUE(pipeline_state);
                if (pipeline_state->ray_tracing_library_ci) {
                    PipelineSubState& pipeline_sub_state = SubState(*pipeline_state);
                    for (VkPipeline lib : vvl::make_span(pipeline_state->ray_tracing_library_ci->pLibraries,
                                                         pipeline_state->ray_tracing_library_ci->libraryCount)) {
                        auto lib_state = ((GpuShaderInstrumentor*)this)->Get<vvl::Pipeline>(lib);
                        ASSERT_AND_CONTINUE(lib_state);
                        PipelineSubState& lib_sub_state = SubState(*lib_state);
                        pipeline_sub_state.status.Append(lib_sub_state.status);
                    }
                }
                auto& shader_instrumentation_metadata = held_chassis_state->shader_instrumentations_metadata[pipe_i];
                // Ray tracing pipelines can be made of libraries, but contrary to GPL instrumentation is not postponed
                // to final link time, and done at ray tracing library creation time.
                // => No need to iterate over shader stages coming from libraries,
                // stop at VkRayTracingPipelineCreateInfoKHR::stageCount
                // Note: This code implicitly relies on the fact that in pipeline_state->stage_states,
                // stages coming from libraries are added last.
                PostCallRecordPipelineCreationShaderInstrumentation(
                    *pipeline_state, pipeline_state->RayTracingCreateInfo().stageCount, shader_instrumentation_metadata);
            }
        });
        dispatch_device_->deferred_operation_post_check.insert(deferredOperation, std::move(deferred_op_post_checks));
    } else {
        for (uint32_t i = 0; i < count; ++i) {
            const VkPipeline pipeline_handle = pPipelines[i];
            if (pipeline_handle == VK_NULL_HANDLE) {
                continue;  // vkspec.html#pipelines-multiple
            }

            UtilCopyCreatePipelineFeedbackData(pCreateInfos[i], chassis_state->modified_create_infos[i]);

            auto pipeline_state = Get<vvl::Pipeline>(pipeline_handle);
            PipelineSubState& pipeline_sub_state = SubState(*pipeline_state);
            if (pipeline_state->ray_tracing_library_ci) {
                for (VkPipeline lib : vvl::make_span(pipeline_state->ray_tracing_library_ci->pLibraries,
                                                     pipeline_state->ray_tracing_library_ci->libraryCount)) {
                    auto lib_state = Get<vvl::Pipeline>(lib);
                    ASSERT_AND_CONTINUE(lib_state);
                    PipelineSubState& lib_sub_state = SubState(*lib_state);
                    pipeline_sub_state.status.Append(lib_sub_state.status);
                }
            }

            auto& shader_instrumentation_metadata = chassis_state->shader_instrumentations_metadata[i];
            // Ray tracing pipelines can be made of libraries, but contrary to GPL instrumentation is not postponed
            // to final link time, and done at ray tracing library creation time.
            // => No need to iterate over shader stages coming from libraries,
            // stop at VkRayTracingPipelineCreateInfoKHR::stageCount
            // Note: This code implicitly relies on the fact that in pipeline_state->stage_states,
            // stages coming from libraries are added last.
            PostCallRecordPipelineCreationShaderInstrumentation(*pipeline_state, pipeline_state->RayTracingCreateInfo().stageCount,
                                                                shader_instrumentation_metadata);
        }
    }
}

// Remove all the shader trackers associated with this destroyed pipeline.
void GpuShaderInstrumentor::PreCallRecordDestroyPipeline(VkDevice device, VkPipeline pipeline,
                                                         const VkAllocationCallbacks* pAllocator, const RecordObject& record_obj) {
    if (auto pipeline_state = Get<vvl::Pipeline>(pipeline)) {
        const PipelineSubState& pipeline_sub_state = SubState(*pipeline_state);
        for (auto shader_module_handle : pipeline_sub_state.shader_modules) {
            DispatchDestroyShaderModule(device, shader_module_handle, pAllocator);
        }
        // "A pipeline library is considered in-use, as long as one of the linking pipelines is in-use"
        // and the app must keep it alive while the pipelines linked with it are used
        // (the instrumented library GPU-AV created for a GPL library is destroyed right below for the same reason)
        EraseInstrumentedShaders(pipeline_sub_state.instrumented_shader_ids);
        if (pipeline_sub_state.instrumented_pipeline_lib != VK_NULL_HANDLE) {
            DispatchDestroyPipeline(device, pipeline_sub_state.instrumented_pipeline_lib, pAllocator);
        }
    }
}

// Called when the pipeline or shader object that owns the shaders is destroyed
void GpuShaderInstrumentor::EraseInstrumentedShaders(const std::vector<uint32_t>& unique_shader_ids) {
    std::lock_guard<std::mutex> lock(held_shader_ids_mutex_);
    if (held_shader_ids_.empty()) {
        for (const uint32_t unique_shader_id : unique_shader_ids) {
            instrumented_shaders_map_.erase(unique_shader_id);
        }
    } else {
        for (auto& held : held_shader_ids_) {
            vvl::Append(held.second, unique_shader_ids);
        }
    }
}

template <typename CreateInfo>
VkShaderModule GetShaderModule(const CreateInfo& create_info, VkShaderStageFlagBits stage) {
    for (uint32_t i = 0; i < create_info.stageCount; ++i) {
        if (create_info.pStages[i].stage == stage) {
            return create_info.pStages[i].module;
        }
    }
    return {};
}

template <>
VkShaderModule GetShaderModule(const VkComputePipelineCreateInfo& create_info, VkShaderStageFlagBits) {
    return create_info.stage.module;
}

template <typename SafeType>
void SetShaderModule(SafeType& create_info, const vku::safe_VkPipelineShaderStageCreateInfo& stage_info,
                     VkShaderModule shader_module, uint32_t stage_ci_index) {
    create_info.pStages[stage_ci_index] = stage_info;
    create_info.pStages[stage_ci_index].module = shader_module;
}

template <>
void SetShaderModule(vku::safe_VkComputePipelineCreateInfo& create_info,
                     const vku::safe_VkPipelineShaderStageCreateInfo& stage_info, VkShaderModule shader_module,
                     uint32_t stage_ci_index) {
    assert(stage_ci_index == 0);
    create_info.stage = stage_info;
    create_info.stage.module = shader_module;
}

template <typename CreateInfo, typename StageInfo>
StageInfo& GetShaderStageCI(CreateInfo& ci, uint32_t stage_i) {
    assert(stage_i < ci.stageCount);
    return ci.pStages[stage_i];
}

template <>
vku::safe_VkPipelineShaderStageCreateInfo& GetShaderStageCI(vku::safe_VkComputePipelineCreateInfo& ci, uint32_t) {
    return ci.stage;
}

bool GpuShaderInstrumentor::IsSelectiveInstrumentationEnabled(const void* pNext) {
    if (auto features = vku::FindStructInPNextChain<VkValidationFeaturesEXT>(pNext)) {
        for (uint32_t i = 0; i < features->enabledValidationFeatureCount; i++) {
            if (features->pEnabledValidationFeatures[i] == VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT) {
                return true;
            }
        }
    }
    return false;
}

bool GpuShaderInstrumentor::NeedPipelineCreationShaderInstrumentation(vvl::Pipeline& pipeline_state, const Location& loc) {
    // Currently there is a VU (VUID-VkIndirectExecutionSetPipelineInfoEXT-initialPipeline-11019) that prevents
    // VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC in the pipeline layout, but we need it currently for GPU-AV.
    // As a temporary solution, we will just not support people using DGC with IES
    if (pipeline_state.create_flags & VK_PIPELINE_CREATE_2_INDIRECT_BINDABLE_BIT_EXT) {
        InternalError(device, loc,
                      "Unable to instrument shader using VkIndirectExecutionSetEXT validly, things might work, but likely will not "
                      "because of GPU-AV's usage of VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC (If you don't need "
                      "VK_PIPELINE_CREATE_2_INDIRECT_BINDABLE_BIT_EXT, turn it off).");
        // don't return false, some drivers seem to not care and app might get away with it
    }

    // will hit with using GPL without shaders in them (ex. fragment output)
    if (pipeline_state.stage_states.empty()) {
        return false;
    }

    // For graphics pipelines, move all instrumentation until the final linking time
    // This still needs to create a copy of the create_info (we *could* have a mix of GPL and non-GPL)
    // For ray tracing pipeline, because shader binding tables can be built from the libraries before
    // linking the exe pipeline, no choice but to always instrument libraries: SBT have to point to instrumented shaders
    if (pipeline_state.pipeline_type != VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR &&
        (pipeline_state.create_flags & VK_PIPELINE_CREATE_2_LIBRARY_BIT_KHR) && pipeline_state.linking_shaders == 0) {
        return false;
    }

    // If the app requests all available sets, the pipeline layout was not modified at pipeline layout creation and the
    // already instrumented shaders need to be replaced with uninstrumented shaders
    if (pipeline_state.active_slots.find(instrumentation_desc_set_bind_index_) != pipeline_state.active_slots.end()) {
        return false;
    }
    const auto pipeline_layout = pipeline_state.PipelineLayoutState();
    if (pipeline_layout && pipeline_layout->set_layouts.list.size() > instrumentation_desc_set_bind_index_) {
        return false;
    }

    return true;
}

void GpuShaderInstrumentor::BuildDescriptorSetLayoutInfo(const vvl::Pipeline& pipeline_state,
                                                         spirv::InstrumentationDescriptorSetLayouts& out_instrumentation_dsl) {
    const auto pipeline_layout = pipeline_state.PipelineLayoutState();
    if (!pipeline_layout) {
        return;
    }

    out_instrumentation_dsl.set_index_to_bindings_layout_lut.resize(pipeline_layout->set_layouts.list.size());
    for (uint32_t set_layout_index = 0; set_layout_index < pipeline_layout->set_layouts.list.size(); set_layout_index++) {
        if (const auto set_layout_state = pipeline_layout->set_layouts.list[set_layout_index]) {
            BuildDescriptorSetLayoutInfo(*set_layout_state, set_layout_index, out_instrumentation_dsl);
        }
    }
}

void GpuShaderInstrumentor::BuildDescriptorSetLayoutInfo(const vku::safe_VkShaderCreateInfoEXT& modified_create_info,
                                                         spirv::InstrumentationDescriptorSetLayouts& out_instrumentation_dsl) {
    out_instrumentation_dsl.set_index_to_bindings_layout_lut.resize(modified_create_info.setLayoutCount);
    for (const auto [set_layout_index, set_layout] :
         vvl::enumerate(modified_create_info.pSetLayouts, modified_create_info.setLayoutCount)) {
        if (auto set_layout_state = Get<vvl::DescriptorSetLayout>(set_layout)) {
            BuildDescriptorSetLayoutInfo(*set_layout_state, set_layout_index, out_instrumentation_dsl);
        }
    }
}

void GpuShaderInstrumentor::BuildDescriptorSetLayoutInfo(const vvl::DescriptorSetLayout& set_layout_state,
                                                         const uint32_t set_layout_index,
                                                         spirv::InstrumentationDescriptorSetLayouts& out_instrumentation_dsl) {
    if (set_layout_state.GetBindingCount() == 0) {
        return;
    }
    const uint32_t binding_count = set_layout_state.GetMaxBinding() + 1;

    auto& binding_layouts = out_instrumentation_dsl.set_index_to_bindings_layout_lut[set_layout_index];
    binding_layouts.resize(binding_count);

    uint32_t start = 0;
    auto dsl_bindings = set_layout_state.GetBindings();
    for (uint32_t binding_index = 0; binding_index < dsl_bindings.size(); binding_index++) {
        auto& dsl_binding = dsl_bindings[binding_index];
        const VkDescriptorBindingFlags flags = set_layout_state.GetDescriptorBindingFlagsFromBinding(dsl_binding.binding);

        const bool validate_on_gpu = set_layout_state.ValidateBindingOnGPU(flags, false);
        if (dsl_binding.descriptorType == VK_DESCRIPTOR_TYPE_INLINE_UNIFORM_BLOCK) {
            binding_layouts[dsl_binding.binding] = {start, 1, false, validate_on_gpu};
            start += 1;
        } else {
            const bool variable_count = (flags & VK_DESCRIPTOR_BINDING_VARIABLE_DESCRIPTOR_COUNT_BIT) != 0;
            binding_layouts[dsl_binding.binding] = {start, dsl_binding.descriptorCount, variable_count, validate_on_gpu};
            start += dsl_binding.descriptorCount;
        }

        if (vvl::IsBindless(flags)) {
            out_instrumentation_dsl.has_bindless_descriptors = true;
        }
    }
}

bool GpuShaderInstrumentor::IsPipelineSelectedForInstrumentation(const void* pipeline_ci_pnext, VkPipeline pipeline,
                                                                 const Location& loc) {
    if (!gpuav_settings.select_instrumented_shaders) {
        return true;
    }

    bool should_instrument_pipeline = false;
    {
        std::string pipeline_debug_name;
        if (auto debug = vku::FindStructInPNextChain<VkDebugUtilsObjectNameInfoEXT>(pipeline_ci_pnext)) {
            if (debug->pObjectName) {
                pipeline_debug_name = debug->pObjectName;
            }
        } else if (pipeline != VK_NULL_HANDLE) {
            std::unique_lock<std::mutex> lock(debug_report->debug_output_mutex);
            pipeline_debug_name = debug_report->GetUtilsObjectNameNoLock(HandleToUint64(pipeline));
        }
        if (!pipeline_debug_name.empty()) {
            should_instrument_pipeline = gpuav_settings.MatchesAnyShaderSelectionRegex(pipeline_debug_name);
        }

        // Then can pass this in on the Vk*PipelineCreateInfo
        if (IsSelectiveInstrumentationEnabled(pipeline_ci_pnext)) {
            should_instrument_pipeline = true;
        }
    }
    if (should_instrument_pipeline) {
        LogInfo("GPU-AV::Selective shader instrumentation", LogObjectList(), loc, "(%s) will be instrumented for validation.",
                FormatHandle(pipeline).c_str());
    }
    return should_instrument_pipeline;
}

bool GpuShaderInstrumentor::IsShaderSelectedForInstrumentation(const vku::safe_VkPipelineShaderStageCreateInfo& stage_ci,
                                                               VkShaderModule modified_shader, const Location& loc) {
    if (!gpuav_settings.select_instrumented_shaders) {
        return true;
    }

    bool should_instrument_shader = false;
    {
        // Might be in either VkPipelineShaderStageCreateInfo or the inlined VkShaderModuleCreateInfo
        if (IsSelectiveInstrumentationEnabled(stage_ci.pNext)) {
            should_instrument_shader = true;
        } else if (selected_instrumented_shaders.find(modified_shader) != selected_instrumented_shaders.end()) {
            should_instrument_shader = true;
        } else {
            std::string shader_debug_name;
            {
                std::unique_lock<std::mutex> lock(debug_report->debug_output_mutex);
                shader_debug_name = debug_report->GetUtilsObjectNameNoLock(HandleToUint64(modified_shader));
            }
            should_instrument_shader = gpuav_settings.MatchesAnyShaderSelectionRegex(shader_debug_name);
        }
        if (should_instrument_shader) {
            LogInfo("GPU-AV::Selective shader instrumentation", LogObjectList(), loc, "(%s) will be instrumented for validation.",
                    FormatHandle(modified_shader).c_str());
        }
    }
    return should_instrument_shader;
}

// Takes a VkBaseOutStructure as we might need to inject mappings if the user didn't provide any
void GpuShaderInstrumentor::AddDescriptorHeapMappings(VkBaseOutStructure* create_info) {
    const vku::safe_VkShaderDescriptorSetAndBindingMappingInfoEXT* mapping_info =
        reinterpret_cast<const vku::safe_VkShaderDescriptorSetAndBindingMappingInfoEXT*>(
            vku::FindStructInPNextChain<VkShaderDescriptorSetAndBindingMappingInfoEXT>(create_info->pNext));

    uint32_t mapping_count = shader::kTotalInstrumentationBindings;
    uint32_t app_mapping_count = 0;
    if (mapping_info) {
        app_mapping_count = mapping_info->mappingCount;
        mapping_count += app_mapping_count;
    }
    vku::safe_VkDescriptorSetAndBindingMappingEXT* new_mappings = new vku::safe_VkDescriptorSetAndBindingMappingEXT[mapping_count];

    if (mapping_info) {
        for (uint32_t i = 0; i < app_mapping_count; i++) {
            new_mappings[i] = mapping_info->pMappings[i];
        }
    }

    for (uint32_t i = 0; i < shader::kTotalInstrumentationBindings; i++) {
        vku::safe_VkDescriptorSetAndBindingMappingEXT& mapping = new_mappings[app_mapping_count + i];
        mapping = vku::safe_VkDescriptorSetAndBindingMappingEXT();
        mapping.descriptorSet = instrumentation_desc_set_bind_index_;
        mapping.firstBinding = i;
        mapping.bindingCount = 1;
        mapping.resourceMask = VK_SPIRV_RESOURCE_TYPE_ALL_EXT;
        mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_INDIRECT_ADDRESS_EXT;
        mapping.sourceData.indirectAddress.pushOffset = push_data_offset_;
        mapping.sourceData.indirectAddress.addressOffset = sizeof(VkDeviceAddress) * i;
    }

    if (mapping_info) {
        vku::safe_VkShaderDescriptorSetAndBindingMappingInfoEXT* modified_mapping_info =
            const_cast<vku::safe_VkShaderDescriptorSetAndBindingMappingInfoEXT*>(mapping_info);
        modified_mapping_info->mappingCount = mapping_count;
        delete[] modified_mapping_info->pMappings;
        modified_mapping_info->pMappings = new_mappings;
    } else {
        vku::safe_VkShaderDescriptorSetAndBindingMappingInfoEXT* new_mapping_info =
            new vku::safe_VkShaderDescriptorSetAndBindingMappingInfoEXT();
        new_mapping_info->mappingCount = mapping_count;
        new_mapping_info->pMappings = new_mappings;
        new_mapping_info->pNext = create_info->pNext;
        create_info->pNext = reinterpret_cast<VkBaseOutStructure*>(new_mapping_info);
    }
}

// Instrument all SPIR-V that is sent through pipeline. This can be done in various ways
// 1. VkCreateShaderModule and passed in VkShaderModule.
//    For this we create our own VkShaderModule with instrumented shader and manage it inside the pipeline state
// 2. GPL
//    We defer until linking time, otherwise we will instrument many libraries that might never be used.
//    (this also spreads the compile time cost evenly instead of a huge spike on startup)
// 3. Inlined via VkPipelineShaderStageCreateInfo pNext
//    We just instrument the shader and update the inlined SPIR-V
// 4. VK_EXT_shader_module_identifier
//    We will skip these as we don't know the incoming SPIR-V
// Note: Shader Objects are handled in their own path as they don't use pipelines
template <typename SafeCreateInfo>
bool GpuShaderInstrumentor::PreCallRecordPipelineCreationShaderInstrumentation(
    const VkAllocationCallbacks* pAllocator, vvl::Pipeline& pipeline_state, SafeCreateInfo& modified_pipeline_ci,
    uint32_t stages_count, const Location& loc,
    std::vector<chassis::ShaderInstrumentationMetadata>& shader_instrumentation_metadata) {
    // Init here instead of in chassis so we don't pay cost when GPU-AV is not used
    shader_instrumentation_metadata.resize(stages_count);

    spirv::InstrumentationInterface interface(loc);
    // Can set this once for all shaders in the pipeline
    BuildDescriptorSetLayoutInfo(pipeline_state, interface.instrumentation_dsl);

    bool is_pipeline_selected_for_instrumentation =
        IsPipelineSelectedForInstrumentation(modified_pipeline_ci.pNext, VK_NULL_HANDLE, loc);

    PipelineSubState& pipeline_sub_state = SubState(pipeline_state);

    const vvl::DescriptorMode descriptor_mode = pipeline_state.descriptor_heap_mode     ? vvl::DescriptorModeHeap
                                                : pipeline_state.descriptor_buffer_mode ? vvl::DescriptorModeBuffer
                                                                                        : vvl::DescriptorModeClassic;

    // With no sets, SelectDescriptorModeFromDSL had to guess the mode at vkCreatePipelineLayout time which could be wrong.
    // This is an edge case, as anything with no set is a very simple shader (almost always from test), so if it happens
    // just use the layout that is bound at draw time instead
    // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/13848
    const auto app_pipeline_layout = pipeline_state.PipelineLayoutState();
    if (app_pipeline_layout && app_pipeline_layout->set_layouts.list.empty() && descriptor_mode != vvl::DescriptorModeHeap) {
        const VkPipelineLayout instrumented_layout = pipeline_sub_state.GetPipelineLayoutUnion(loc, descriptor_mode);
        if (instrumented_layout != VK_NULL_HANDLE) {
            modified_pipeline_ci.layout = instrumented_layout;
        }
    }

    for (uint32_t stage_state_i = 0; stage_state_i < stages_count; ++stage_state_i) {
        const auto& stage_state = pipeline_state.stage_states[stage_state_i];
        auto modified_module_state = std::const_pointer_cast<vvl::ShaderModule>(stage_state.module_state);
        ASSERT_AND_CONTINUE(modified_module_state);
        if (!modified_module_state->spirv) {
            continue;  // Hit when using VK_KHR_pipeline_binary
        }
        std::unique_lock<std::mutex> module_lock(modified_module_state->module_mutex_);

        auto& instrumentation_metadata = shader_instrumentation_metadata[stage_state_i];

        // Check pNext for inlined SPIR-V
        // ---
        vku::safe_VkShaderModuleCreateInfo* modified_shader_module_ci = nullptr;
        {
            auto& stage_ci =
                GetShaderStageCI<SafeCreateInfo, vku::safe_VkPipelineShaderStageCreateInfo>(modified_pipeline_ci, stage_state_i);
            modified_shader_module_ci =
                const_cast<vku::safe_VkShaderModuleCreateInfo*>(reinterpret_cast<const vku::safe_VkShaderModuleCreateInfo*>(
                    vku::FindStructInPNextChain<VkShaderModuleCreateInfo>(stage_ci.pNext)));

            if (!(is_pipeline_selected_for_instrumentation ||
                  IsShaderSelectedForInstrumentation(stage_ci, modified_module_state->VkHandle(),
                                                     loc.dot(vvl::Field::pStages, stage_state_i).dot(vvl::Field::module)))) {
                continue;
            }
        }
        std::vector<uint32_t>& instrumented_spirv = instrumentation_metadata.instrumented_spirv;
        const uint32_t unique_shader_id = unique_shader_module_id_++;

        interface.unique_shader_id = unique_shader_id;
        interface.entry_point_name = stage_state.GetPName();
        interface.entry_point_stage = stage_state.GetStage();
        interface.specialization_info = stage_state.GetSpecializationInfo()->ptr();
        interface.mapping_info = vku::FindStructInPNextChain<VkShaderDescriptorSetAndBindingMappingInfoEXT>(stage_state.GetPNext());
        interface.has_task_shader = (pipeline_state.active_shaders & VK_SHADER_STAGE_TASK_BIT_EXT) != 0;
        interface.robustness =
            ResolveRobustness(modified_features.robustBufferAccess, pipeline_state.GetCreateInfoPNext(), stage_state.GetPNext());
        interface.pipeline_has_skip_aabbs_flag =
            (pipeline_state.create_flags & VK_PIPELINE_CREATE_RAY_TRACING_SKIP_AABBS_BIT_KHR) != 0;
        interface.pipeline_has_skip_triangles_flag =
            (pipeline_state.create_flags & VK_PIPELINE_CREATE_RAY_TRACING_SKIP_TRIANGLES_BIT_KHR) != 0;
        interface.max_shader_binding_table_record_index =
            phys_dev_ext_props.ray_tracing_invocation_reorder_props.maxShaderBindingTableRecordIndex;
        interface.descriptor_mode = descriptor_mode;

        InstrumentShader(modified_module_state->spirv->words_, interface, instrumentation_metadata.status, instrumented_spirv);

        if (instrumentation_metadata.status.host.is_instrumented) {
            pipeline_sub_state.status.Append(instrumentation_metadata.status);
            instrumentation_metadata.unique_shader_id = unique_shader_id;
            if (modified_module_state->VkHandle() != VK_NULL_HANDLE) {
                // If the user used vkCreateShaderModule, we create a new VkShaderModule to replace with the instrumented
                // shader
                VkShaderModuleCreateInfo instrumented_shader_module_ci = vku::InitStructHelper();
                instrumented_shader_module_ci.pCode = instrumented_spirv.data();
                instrumented_shader_module_ci.codeSize = instrumented_spirv.size() * sizeof(uint32_t);
                VkShaderModule instrumented_shader_module = VK_NULL_HANDLE;
                VkResult result =
                    DispatchCreateShaderModule(device, &instrumented_shader_module_ci, pAllocator, &instrumented_shader_module);
                if (result == VK_SUCCESS) {
                    SetShaderModule(modified_pipeline_ci, *stage_state.pipeline_create_info, instrumented_shader_module,
                                    stage_state_i);

                    pipeline_sub_state.shader_modules.emplace_back(instrumented_shader_module);
                } else {
                    InternalError(device, loc, "Unable to replace non-instrumented shader with instrumented one.");
                    return false;
                }
            } else if (modified_shader_module_ci) {
                // The user is inlining the Shader Module into the pipeline, so just need to update the spirv
                instrumentation_metadata.passed_in_shader_stage_ci = true;
                modified_shader_module_ci->SetCodeNoCopy(instrumented_spirv.data(), instrumented_spirv.size() * sizeof(uint32_t));
            } else {
                assert(false);
                return false;
            }
        }

        if (stage_state.heap.descriptor_heap_mode) {
            auto& stage_ci =
                GetShaderStageCI<SafeCreateInfo, vku::safe_VkPipelineShaderStageCreateInfo>(modified_pipeline_ci, stage_state_i);
            AddDescriptorHeapMappings(reinterpret_cast<VkBaseOutStructure*>(&stage_ci));
        }
    }
    return true;
}

// Now that we have created the pipeline (and have its handle) build up the shader map for each shader we instrumented
void GpuShaderInstrumentor::PostCallRecordPipelineCreationShaderInstrumentation(
    vvl::Pipeline& pipeline_state, uint32_t stages_count,
    std::vector<chassis::ShaderInstrumentationMetadata>& shader_instrumentation_metadata) {
    // if we return early from NeedPipelineCreationShaderInstrumentation, will need to skip at this point in PostCall
    if (shader_instrumentation_metadata.empty()) {
        return;
    }

    for (uint32_t stage_state_i = 0; stage_state_i < stages_count; ++stage_state_i) {
        auto& instrumentation_metadata = shader_instrumentation_metadata[stage_state_i];

        // if the shader for some reason was not instrumented, there is nothing to save
        if (!instrumentation_metadata.status.host.is_instrumented) {
            continue;
        }

        const auto& stage_state = pipeline_state.stage_states[stage_state_i];
        auto& module_state = stage_state.module_state;

        // We currently need to store a copy of the original, non-instrumented shader so if there is debug information,
        // we can reference it by the instruction number printed out in the shader. Since the application can destroy the
        // original VkShaderModule, there is a chance this will be gone, we need to copy it now.
        // TODO - in the instrumentation, instead of printing the instruction number only, if we print out debug info, we
        // can remove this copy
        std::vector<uint32_t> code;
        if (module_state && module_state->spirv) code = module_state->spirv->words_;

        VkShaderModule shader_module_handle = module_state->VkHandle();
        if (shader_module_handle == VK_NULL_HANDLE && instrumentation_metadata.passed_in_shader_stage_ci) {
            shader_module_handle = kPipelineStageInfoHandle;
        }

        instrumented_shaders_map_.insert_or_assign(instrumentation_metadata.unique_shader_id, pipeline_state.VkHandle(),
                                                   shader_module_handle, VK_NULL_HANDLE, stage_state_i, std::move(code),
                                                   std::move(instrumentation_metadata.status.device));
        SubState(pipeline_state).instrumented_shader_ids.push_back(instrumentation_metadata.unique_shader_id);
    }
}

// While have an almost duplicated function is not ideal, the core issue is we have a single, templated function designed for
// Graphics, Compute, and Ray Tracing. GPL is only for graphics, so we end up needing this "side code path" for graphics only and it
// doesn't fit in the "all pipeline" templated flow.
bool GpuShaderInstrumentor::PreCallRecordPipelineCreationShaderInstrumentationGPL(
    const VkAllocationCallbacks* pAllocator, vvl::Pipeline& linked_pipeline_state,
    vku::safe_VkGraphicsPipelineCreateInfo& modified_pipeline_ci, const Location& loc) {
    assert(!linked_pipeline_state.stage_states.empty());

    spirv::InstrumentationInterface interface(loc);
    // Can set this once for all shaders in the pipeline
    BuildDescriptorSetLayoutInfo(linked_pipeline_state, interface.instrumentation_dsl);

    auto modified_library_ci = const_cast<VkPipelineLibraryCreateInfoKHR*>(
        vku::FindStructInPNextChain<VkPipelineLibraryCreateInfoKHR>(modified_pipeline_ci.pNext));

    // This outer loop is the main difference between the GPL and non-GPL version and why its hard to merge them
    for (uint32_t modified_lib_i = 0; modified_lib_i < modified_library_ci->libraryCount; ++modified_lib_i) {
        const auto modified_lib = Get<vvl::Pipeline>(modified_library_ci->pLibraries[modified_lib_i]);
        if (!modified_lib) {
            continue;
        }
        if (modified_lib->stage_states.empty()) {
            continue;
        }

        PipelineSubState& modified_lib_sub_state = SubState(*modified_lib);
        PipelineSubState& linked_pipeline_sub_state = SubState(linked_pipeline_state);

        // without this, would get ASAN for things like
        //   modified_lib->instrumentation_data.shader_modules.emplace_back()
        std::unique_lock<std::mutex> lib_lock(modified_lib_sub_state.mutex_);

        // If a library is used to create multiple executable pipelines, we don't want to instrument it again.
        // Check that there is indeed an instrumented_pipeline_lib:
        // The library could be considered instrumented if itself it was made up of instrumented libraries,
        // but in this case instrumented_pipeline_lib would not have been set.
        // Note: Well in this case we could use modified_lib->VkHandle()?
        if (modified_lib_sub_state.status.host.is_instrumented &&
            (modified_lib_sub_state.instrumented_pipeline_lib != VK_NULL_HANDLE)) {
            assert(modified_lib_sub_state.instrumented_pipeline_lib != VK_NULL_HANDLE);
            const_cast<VkPipeline*>(modified_library_ci->pLibraries)[modified_lib_i] =
                modified_lib_sub_state.instrumented_pipeline_lib;
            linked_pipeline_sub_state.status.Append(modified_lib_sub_state.status);
            continue;
        }

        // Instrumented SPIR-V of the stages that inline their VkShaderModuleCreateInfo
        // |new_lib_ci| points at it instead of holding a copy.
        // moving a std::vector<uint32_t> (when this one reallocates) keeps its data pointer
        std::vector<std::vector<uint32_t>> inlined_instrumented_spirv;
        // The VkShaderModules created for |new_lib_ci|
        std::vector<VkShaderModule> new_lib_shader_modules;
        vku::safe_VkGraphicsPipelineCreateInfo new_lib_ci(modified_lib->GraphicsCreateInfo());
        // If the application supplied pipeline might be interested in failing to be created
        // if the driver does not find it in its cache, GPU-AV needs to succeed in the instrumented pipeline library
        // creation process no matter caching state.
        new_lib_ci.flags &= ~VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT;
        bool is_library_instrumented = false;
        // If pipeline library is selected for instrumentation, force instrumentation of all its shaders
        bool is_pipeline_selected_for_instrumentation = IsPipelineSelectedForInstrumentation(
            modified_pipeline_ci.pNext, modified_lib->VkHandle(), loc.dot(vvl::Field::pLibraries, modified_lib_i));
        // Case where pipeline is instrumented post creation. Otherwise, pipeline handle has yet to be created!
        // currently only useful when this function is called in PreCallRecordSetDebugUtilsObjectNameEXT
        if (linked_pipeline_state.VkHandle() != VK_NULL_HANDLE) {
            is_pipeline_selected_for_instrumentation |=
                IsPipelineSelectedForInstrumentation(modified_pipeline_ci.pNext, linked_pipeline_state.VkHandle(), loc);
        }

        for (uint32_t stage_state_i = 0; stage_state_i < static_cast<uint32_t>(modified_lib->stage_states.size());
             ++stage_state_i) {
            const ShaderStageState& modified_stage_state = modified_lib->stage_states[stage_state_i];
            auto modified_module_state = std::const_pointer_cast<vvl::ShaderModule>(modified_stage_state.module_state);
            ASSERT_AND_CONTINUE(modified_module_state);
            if (!modified_module_state->spirv) {
                continue;  // Hit when using VK_KHR_pipeline_binary
            }
            std::unique_lock<std::mutex> module_lock(modified_module_state->module_mutex_);

            // Check pNext for inlined SPIR-V
            // ---
            vku::safe_VkShaderModuleCreateInfo* modified_shader_module_ci = nullptr;
            {
                vku::safe_VkPipelineShaderStageCreateInfo* modified_stage_ci = nullptr;
                const VkShaderStageFlagBits stage = modified_stage_state.GetStage();
                for (uint32_t i = 0; i < new_lib_ci.stageCount; ++i) {
                    if (new_lib_ci.pStages[i].stage == stage) {
                        modified_stage_ci = &new_lib_ci.pStages[i];
                    }
                }

                // Getting here means that the currently explored stage state comes
                // from a sub library, one used to composed the currently explored library.
                // This sub library itself went through the linking process, thus has
                // already been instrumented.
                // => Just proceed to the next shader stage.
                if (!modified_stage_ci) {
                    continue;
                }

                modified_shader_module_ci =
                    const_cast<vku::safe_VkShaderModuleCreateInfo*>(reinterpret_cast<const vku::safe_VkShaderModuleCreateInfo*>(
                        vku::FindStructInPNextChain<VkShaderModuleCreateInfo>(modified_stage_ci->pNext)));

                // TODO - this is in need of testing, when only selecting various library as well as selecting everything
                if (!(is_pipeline_selected_for_instrumentation ||
                      IsShaderSelectedForInstrumentation(*modified_stage_ci, modified_module_state->VkHandle(),
                                                         loc.dot(vvl::Field::pStages, stage_state_i).dot(vvl::Field::module)))) {
                    continue;
                }
            }

            // Instrument shader
            // ---
            std::vector<uint32_t> instrumented_spirv;
            const uint32_t unique_shader_id = unique_shader_module_id_++;

            interface.unique_shader_id = unique_shader_id;
            interface.entry_point_name = modified_stage_state.GetPName();
            interface.entry_point_stage = modified_stage_state.GetStage();
            interface.specialization_info = modified_stage_state.GetSpecializationInfo()->ptr();
            interface.mapping_info =
                vku::FindStructInPNextChain<VkShaderDescriptorSetAndBindingMappingInfoEXT>(modified_stage_state.GetPNext());
            interface.has_task_shader = (linked_pipeline_state.active_shaders & VK_SHADER_STAGE_TASK_BIT_EXT) != 0;
            interface.robustness = ResolveRobustness(modified_features.robustBufferAccess,
                                                     linked_pipeline_state.GetCreateInfoPNext(), modified_stage_state.GetPNext());
            interface.pipeline_has_skip_aabbs_flag =
                (linked_pipeline_state.create_flags & VK_PIPELINE_CREATE_RAY_TRACING_SKIP_AABBS_BIT_KHR) != 0;
            interface.pipeline_has_skip_triangles_flag =
                (linked_pipeline_state.create_flags & VK_PIPELINE_CREATE_RAY_TRACING_SKIP_TRIANGLES_BIT_KHR) != 0;
            interface.max_shader_binding_table_record_index =
                phys_dev_ext_props.ray_tracing_invocation_reorder_props.maxShaderBindingTableRecordIndex;
            interface.descriptor_mode = linked_pipeline_state.descriptor_heap_mode     ? vvl::DescriptorModeHeap
                                        : linked_pipeline_state.descriptor_buffer_mode ? vvl::DescriptorModeBuffer
                                                                                       : vvl::DescriptorModeClassic;
            spirv::InstrumentationStatus stage_status;
            InstrumentShader(modified_module_state->spirv->words_, interface, stage_status, instrumented_spirv);

            const VkShaderModule instrumented_shader_module = [&]() -> VkShaderModule {
                if (modified_module_state->VkHandle() != VK_NULL_HANDLE) {
                    // If the user used vkCreateShaderModule, we create a new VkShaderModule to replace with the instrumented
                    // shader
                    VkShaderModule new_shader_module = VK_NULL_HANDLE;
                    VkShaderModuleCreateInfo create_info = vku::InitStructHelper();
                    if (stage_status.host.is_instrumented) {
                        create_info.pCode = instrumented_spirv.data();
                        create_info.codeSize = instrumented_spirv.size() * sizeof(uint32_t);
                    } else {
                        // We need to replace the shader regardless as the user may have destroyed the original VkShaderModule and
                        // we will crash trying to unwrap it. So just make a duplicate VkShaderModule. (This is rare we hit this,
                        // only when the user has a shader with nothing to instrument, which tends to be passthrough vertex shaders
                        // which are quick enough to re-create)
                        create_info.pCode = modified_module_state->spirv->words_.data();
                        create_info.codeSize = modified_module_state->spirv->words_.size() * sizeof(uint32_t);
                    }
                    VkResult result = DispatchCreateShaderModule(device, &create_info, pAllocator, &new_shader_module);
                    if (result == VK_SUCCESS) {
                        new_lib_ci.pStages[stage_state_i] = *modified_stage_state.pipeline_create_info;
                        new_lib_ci.pStages[stage_state_i].module = new_shader_module;

                        new_lib_shader_modules.emplace_back(new_shader_module);
                    } else {
                        InternalError(device, loc, "Unable to replace non-instrumented shader with instrumented one.");
                        return VK_NULL_HANDLE;
                    }
                    return stage_status.host.is_instrumented ? new_shader_module : VK_NULL_HANDLE;
                } else if (modified_shader_module_ci) {
                    // If inlining and not instrumented, leave it alone
                    if (stage_status.host.is_instrumented) {
                        // The user is inlining the Shader Module into the pipeline, so just need to update the spirv
                        const std::vector<uint32_t>& lib_spirv =
                            inlined_instrumented_spirv.emplace_back(std::move(instrumented_spirv));
                        modified_shader_module_ci->SetCodeNoCopy(lib_spirv.data(), lib_spirv.size() * sizeof(uint32_t));
                        return kPipelineStageInfoHandle;
                    }
                    return VK_NULL_HANDLE;
                } else {
                    assert(false);
                    return VK_NULL_HANDLE;
                }
            }();

            if (instrumented_shader_module != VK_NULL_HANDLE) {
                is_library_instrumented = true;

                // We only need to apply the mappings for the pipeline creation, not shader module creation
                // Also doing here prevents adding extra (but still valid) mappings for no reason if they will never be used
                if (modified_stage_state.heap.descriptor_heap_mode) {
                    const VkShaderStageFlagBits stage = modified_stage_state.GetStage();
                    for (uint32_t i = 0; i < new_lib_ci.stageCount; ++i) {
                        if (new_lib_ci.pStages[i].stage == stage) {
                            vku::safe_VkPipelineShaderStageCreateInfo* modified_stage_ci = &new_lib_ci.pStages[i];
                            AddDescriptorHeapMappings(reinterpret_cast<VkBaseOutStructure*>(modified_stage_ci));
                        }
                    }
                }

                modified_lib_sub_state.status.Append(stage_status);
                linked_pipeline_sub_state.status.Append(stage_status);

                std::vector<uint32_t> original_spirv_copy;
                if (modified_module_state && modified_module_state->spirv) {
                    original_spirv_copy = modified_module_state->spirv->words_;
                }
                instrumented_shaders_map_.insert_or_assign(unique_shader_id, modified_library_ci->pLibraries[modified_lib_i],
                                                           instrumented_shader_module, VK_NULL_HANDLE, stage_state_i,
                                                           std::move(original_spirv_copy), std::move(stage_status.device));
                // Owned by the library, every pipeline linked with it re-uses the instrumented library
                modified_lib_sub_state.instrumented_shader_ids.push_back(unique_shader_id);
            }
        }

        // Create instrumented pipeline library if we have instrumented one of its shaders
        if (is_library_instrumented) {
            vvl::Append(modified_lib_sub_state.shader_modules, new_lib_shader_modules);
            VkPipeline instrumented_pipeline_lib = VK_NULL_HANDLE;

            // The library could have destroyed its pipelineLayout, but will have a valid, compatible, version when linking
            if (new_lib_ci.layout != VK_NULL_HANDLE && !Get<vvl::PipelineLayout>(new_lib_ci.layout)) {
                new_lib_ci.layout = modified_pipeline_ci.layout;
            }

            const VkResult result = DispatchCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, new_lib_ci.ptr(), pAllocator,
                                                                    &instrumented_pipeline_lib);
            if (result != VK_SUCCESS || instrumented_pipeline_lib == VK_NULL_HANDLE) {
                // could just check result, but being extra cautious around GPL and checking handle as well
                //
                // We had this as an error before, but found things that would hit this because the original GPL was already
                // bad and GPU-AV is not the cause. In that case the app will properly recover so now this is only a warning
                InternalWarning(device, loc, "Failed to recreate instrumented pipeline library.");
                return false;
            }

            modified_lib_sub_state.instrumented_pipeline_lib = instrumented_pipeline_lib;

            const_cast<VkPipeline*>(modified_library_ci->pLibraries)[modified_lib_i] = instrumented_pipeline_lib;
        } else {
            // |new_lib_ci| is not used, so neither are the copies of the shaders that had nothing to instrument.
            // The library is instrumented again at the next link,
            // keeping them would add more for every pipeline linked with it.
            for (const VkShaderModule shader_module : new_lib_shader_modules) {
                DispatchDestroyShaderModule(device, shader_module, pAllocator);
            }
        }
    }
    return true;
}

static bool GpuValidateShader(const std::vector<uint32_t>& input, spv_target_env target_env, std::string& error) {
    // Use SPIRV-Tools validator to try and catch any issues with the module
    spv_context ctx = spvContextCreate(target_env);
    spv_const_binary_t binary{input.data(), input.size()};
    spv_diagnostic diag = nullptr;
    spv_validator_options options = spvValidatorOptionsCreate();
    // Everything is running scalar block layout now (only old 1.0 mobile GPU can't support this)
    spvValidatorOptionsSetScalarBlockLayout(options, true);
    spv_result_t result = spvValidateWithOptions(ctx, options, &binary, &diag);
    if (result != SPV_SUCCESS && diag) error = diag->error;
    spvDiagnosticDestroy(diag);
    spvValidatorOptionsDestroy(options);
    spvContextDestroy(ctx);
    return (result == SPV_SUCCESS);
}

// Useful to have the shader stage in the dump names to filter them
static const char* ShaderStageDumpName(VkShaderStageFlagBits stage) {
    switch (stage) {
        case VK_SHADER_STAGE_VERTEX_BIT:
            return "vert";
        case VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT:
            return "tesc";
        case VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT:
            return "tese";
        case VK_SHADER_STAGE_GEOMETRY_BIT:
            return "geom";
        case VK_SHADER_STAGE_FRAGMENT_BIT:
            return "frag";
        case VK_SHADER_STAGE_COMPUTE_BIT:
            return "comp";
        case VK_SHADER_STAGE_TASK_BIT_EXT:
            return "task";
        case VK_SHADER_STAGE_MESH_BIT_EXT:
            return "mesh";
        case VK_SHADER_STAGE_RAYGEN_BIT_KHR:
            return "rgen";
        case VK_SHADER_STAGE_ANY_HIT_BIT_KHR:
            return "rahit";
        case VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR:
            return "rchit";
        case VK_SHADER_STAGE_MISS_BIT_KHR:
            return "rmiss";
        case VK_SHADER_STAGE_INTERSECTION_BIT_KHR:
            return "rint";
        case VK_SHADER_STAGE_CALLABLE_BIT_KHR:
            return "rcall";
        default:
            return "unknown";
    }
}

void GpuShaderInstrumentor::InstrumentShader(const vvl::span<const uint32_t>& input_spirv,
                                             const spirv::InstrumentationInterface& interface,
                                             spirv::InstrumentationStatus& out_status,
                                             std::vector<uint32_t>& out_instrumented_spirv) {
    if (input_spirv[0] != spv::MagicNumber) {
        return;
    }

    if (interface.unique_shader_id >= shader::kMaxInstrumentedShaders) {
        InternalWarning(device, interface.loc, "kMaxInstrumentedShaders limit has been hit, no shaders can be instrumented.");
        return;
    } else if ((input_spirv.size() * sizeof(uint32_t)) > (1 << shader::kStageId_Shift)) {
        // If we are hitting this, will need to rethink limit (if someone hits this, please raise an issue!)
        InternalWarning(
            device, interface.loc,
            "The shader is larger than 128MB and there are only 27 bits to store the offset into the spirv where an error occurs.");
        return;
    }

    const bool may_dump_files =
        gpuav_settings.debug_dump_instrumented_shaders || gpuav_settings.debug_validate_instrumented_shaders;
    const std::string dump_file_prefix = may_dump_files ? "dump_" + std::to_string(interface.unique_shader_id) + "_" +
                                                              ShaderStageDumpName(interface.entry_point_stage) + "_" +
                                                              std::string(interface.entry_point_name)
                                                        : "";
    if (gpuav_settings.debug_dump_instrumented_shaders) {
        const auto non_instrumented_spirv_file = fs::absolute(dump_file_prefix + "_before.spv");
        DumpSpirvToFile(non_instrumented_spirv_file.string(), input_spirv.data(), input_spirv.size());
    }

    spirv::Module module(input_spirv, debug_report, instrumentation_device_settings_, interface, out_status);

    bool modified = false;

    // If descriptor indexing is enabled, enable length checks and updated descriptor checks
    if (gpuav_settings.shader_instrumentation.descriptor_checks) {
        if (interface.descriptor_mode == vvl::DescriptorModeClassic) {
            // Will wrap descriptor indexing with if/else to prevent crashing if OOB
            spirv::DescriptorIndexingOOBPass oob_pass(module);
            modified |= oob_pass.Run();

            // Depending on the DescriptorClass, will add dedicated check
            if (!interface.robustness.uniform_buffer || !interface.robustness.storage_buffer) {
                // This check is for catching OOB in a UBO/SSBO which is caught with robustBufferAccess
                spirv::DescriptorClassGeneralBufferPass general_buffer_pass(module);
                modified |= general_buffer_pass.Run();

                // Details being worked out in https://gitlab.khronos.org/vulkan/vulkan/-/issues/3977
                // But for what we are checking for, can rely on robustBufferAccess
                spirv::DescriptorClassTexelBufferPass texel_buffer_pass(module);
                modified |= texel_buffer_pass.Run();
            } else if (modified_features.cooperativeMatrix && !modified_features.cooperativeMatrixRobustBufferAccess) {
                // Cooperative Matrix OOB rules are unique and have their own robustness feature, so still need to run the pass
                spirv::DescriptorClassGeneralBufferPass general_buffer_pass(module);
                modified |= general_buffer_pass.Run();
            }
        } else if (interface.descriptor_mode == vvl::DescriptorModeBuffer) {
            spirv::DescriptorBufferPass pass(module);
            modified |= pass.Run();
        } else if (interface.descriptor_mode == vvl::DescriptorModeHeap) {
            spirv::DescriptorHeapPass pass(module);
            modified |= pass.Run();
        }
    }

    if (gpuav_settings.shader_instrumentation.buffer_device_address) {
        spirv::BufferDeviceAddressPass pass(module);
        modified |= pass.Run();
    }

    if (gpuav_settings.shader_instrumentation.trace_ray) {
        spirv::TraceRayPass pass(module);
        modified |= pass.Run();
    }

    // PayloadTypePass is intentionally not run together with TraceRayPass for now.
    // This avoids unstable behavior until pass interaction is resolved.
    if (gpuav_settings.shader_instrumentation.payload_type) {
        if (gpuav_settings.shader_instrumentation.trace_ray) {
            InternalWarning(device, interface.loc,
                "PayloadTypePass is disabled because TraceRayPass is enabled. "
                "Disable trace_ray instrumentation to run PayloadTypePass.");
        }
        else {
            spirv::PayloadTypePass payload_pass(module);
            modified |= payload_pass.Run();
        }
    }

    if (gpuav_settings.shader_instrumentation.shared_memory_data_race) {
        spirv::SharedMemoryDataRacePass pass(module);
        modified |= pass.Run();
    }

    if (gpuav_settings.shader_instrumentation.mesh_shading) {
        spirv::MeshShading pass(module);
        modified |= pass.Run();
    }

    // Post Process instrumentation passes assume the things inside are valid, but putting at the end, things above will wrap checks
    // in an if/else, this means they will be guarded as if they were inside the above passes
    if (gpuav_settings.shader_instrumentation.post_process_descriptor_indexing) {
        if (interface.descriptor_mode == vvl::DescriptorModeClassic) {
            spirv::PostProcessDescriptorIndexingPass pass(module);
            modified |= pass.Run();
        }
    }

    if (gpuav_settings.shader_instrumentation.vertex_attribute_fetch_oob) {
        if (!interface.robustness.vertex_input) {
            spirv::VertexAttributeFetchOobPass pass(module);
            modified |= pass.Run();
        }
    }

    // Currently only runs in Safe Mode (or Shader Abort) until have perf numbers how costly it is to enable
    if (gpuav_settings.shader_instrumentation.sanitizer && (gpuav_settings.safe_mode || gpuav_settings.shader_abort)) {
        spirv::SanitizerPass pass(module);
        modified |= pass.Run();
    }

    // Currently just sharing the sanitizer setting until decide it makes sense to have its own setting
    if (gpuav_settings.shader_instrumentation.sanitizer && module.has_assume_true_) {
        spirv::ExpectAssumePass pass(module);
        modified |= pass.Run();
    }

    // If we have passes that require inject LogError before the shader end we do it now.
    // We have a dedicated pass to ensure the LogError is only added once
    if (module.need_log_error_) {
        spirv::LogErrorPass log_error_pass(module);
        modified |= log_error_pass.Run();
    }

    // If there were GLSL written function injected, we will grab them and link them in here
    for (const auto& info : module.link_infos_) {
        module.LinkFunctions(info);
    }

    // DebugPrintf goes at the end for 2 reasons:
    // 1. We use buffer device address in it and we don't want to validate the inside of this pass
    // 2. We might want to debug the above passes and want to inject our own debug printf calls
    if (gpuav_settings.debug_printf_enabled) {
        // binding slot allows debug printf to be slotted in the same set as GPU-AV if needed
        spirv::DebugPrintfPass pass(module, internal_only_debug_printf_, shader::kBindingInstDebugPrintf);
        out_status.host.has_debug_printf = pass.Run();
        modified |= out_status.host.has_debug_printf;
    }

    // If nothing was instrumented, leave early to save time
    if (!modified) {
        return;
    }

    // some small cleanup to make sure SPIR-V is legal
    module.PostProcess();
    // translate internal representation of SPIR-V into legal SPIR-V binary
    module.ToBinary(out_instrumented_spirv);

    // (Maybe) validate the instrumented and linked shader
    bool is_instrumented_spirv_valid = true;
    if (gpuav_settings.debug_validate_instrumented_shaders) {
        std::string spirv_val_error;

        spv_target_env target_env = PickSpirvEnv(api_version, IsExtEnabled(extensions.vk_khr_spirv_1_4));
        is_instrumented_spirv_valid = GpuValidateShader(out_instrumented_spirv, target_env, spirv_val_error);
        if (!is_instrumented_spirv_valid) {
            if (!gpuav_settings.debug_dump_instrumented_shaders) {
                const auto non_instrumented_spirv_file = fs::absolute(dump_file_prefix + "_before.spv");
                DumpSpirvToFile(non_instrumented_spirv_file.string(), input_spirv.data(), input_spirv.size());
            }

            const auto instrumented_spirv_file = fs::absolute(dump_file_prefix + "_after_invalid.spv");
            DumpSpirvToFile(instrumented_spirv_file.string(), out_instrumented_spirv.data(), out_instrumented_spirv.size());

            std::ostringstream strm;
            const auto invalid_file_path = std::filesystem::absolute(instrumented_spirv_file);
            strm << "Instrumented shader (id " << interface.unique_shader_id << ") is invalid, spirv-val error:\n"
                 << spirv_val_error << "\nInvalid spirv dumped to " << invalid_file_path
                 << "\nProceeding with non instrumented shader.";
            InternalError(device, interface.loc, strm.str().c_str());
            return;
        }
    }
    if (is_instrumented_spirv_valid && gpuav_settings.debug_dump_instrumented_shaders) {
        const auto instrumented_spirv_file = fs::absolute(dump_file_prefix + "_after.spv");
        DumpSpirvToFile(instrumented_spirv_file.string(), out_instrumented_spirv.data(), out_instrumented_spirv.size());
    }

    out_status.host.is_instrumented = true;
}

void GpuShaderInstrumentor::InternalError(LogObjectList objlist, const Location& loc, const char* const specific_message) const {
    aborted_ = true;
    std::string error_message = specific_message;

    const char* layer_name = gpuav_settings.debug_printf_only ? "DebugPrintf" : "GPU-AV";
    const char* vuid = gpuav_settings.debug_printf_only ? "UNASSIGNED-DEBUG-PRINTF" : "UNASSIGNED-GPU-Assisted-Validation";

    LogError(vuid, objlist, loc, "Internal Error, %s is being disabled. Details:\n%s", layer_name, error_message.c_str());

    // Once we encounter an internal issue disconnect everything.
    // This prevents need to check "if (aborted)" (which is awful when we easily forget to check somewhere and the user gets spammed
    // with errors making it hard to see the first error with the real source of the problem).
    dispatch_device_->ReleaseValidationObject(LayerObjectTypeGpuAssisted);
}

bool GpuShaderInstrumentor::LogGpuError(const GpuError& gpu_error, std::string_view vuid_text, const LogObjectList& objlist,
                                        const Location& loc, const char* format, ...) const {
    std::string error_msg = gpu_error.error_msg_prefix ? gpu_error.error_msg_prefix : "";
    va_list argptr;
    va_start(argptr, format);
    error_msg += text::VFormat(format, argptr);
    va_end(argptr);
    return debug_report->LogMessage(kErrorBit, vuid_text, objlist, loc, error_msg);
}

// Dedicated warning VUID that likely can be ignored.
// We want to always warn the user when adjusting settings/limits/features/etc on them
void GpuShaderInstrumentor::AdjustmentWarning(LogObjectList objlist, const Location& loc,
                                              const char* const specific_message) const {
    LogWarning("WARNING-Setting-Limit-Adjusted", objlist, loc, "Warning that validation is adjusting settings:\n%s",
               specific_message);
}

void GpuShaderInstrumentor::InternalWarning(LogObjectList objlist, const Location& loc, const char* const specific_message) const {
    const char* vuid = gpuav_settings.debug_printf_only ? "WARNING-DEBUG-PRINTF" : "WARNING-GPU-Assisted-Validation";
    LogWarning(vuid, objlist, loc, "Internal Warning: %s", specific_message);
}

void GpuShaderInstrumentor::InternalInfo(LogObjectList objlist, const Location& loc, const char* const specific_message) const {
    const char* vuid = gpuav_settings.debug_printf_only ? "INFO-DEBUG-PRINTF" : "INFO-GPU-Assisted-Validation";
    LogInfo(vuid, objlist, loc, "Internal Info: %s", specific_message);
}

// The lock (debug_output_mutex) is held by the caller,
// because the latter has code paths that make multiple calls of this function,
// and all such calls have to access the same debug reporting state to ensure consistency of output information.
static std::string LookupDebugUtilsNameNoLock(const DebugReport* debug_report, const uint64_t object) {
    auto object_label = debug_report->GetUtilsObjectNameNoLock(object);
    if (object_label != "") {
        object_label = "(" + object_label + ")";
    }
    return object_label;
}

// Generate the stage-specific part of the message.
static void GenerateStageMessage(std::ostringstream& ss, const shader::GpuAvRecordHeader& error_record_header,
                                 const std::vector<uint32_t>& instructions) {
    const uint32_t stage_id = error_record_header.stage_and_instruction_id >> shader::kStageId_Shift;
    const uint32_t stage_info_0 = error_record_header.stage_info_0;
    const uint32_t stage_info_1 = error_record_header.stage_info_1;
    const uint32_t stage_info_2 = error_record_header.stage_info_2;

    switch (stage_id) {
        case shader::kExecutionModel_Vertex: {
            ss << "Stage = Vertex. Vertex Index = " << stage_info_0 << " Instance Index = " << stage_info_1 << ". ";
        } break;
        case shader::kExecutionModel_TessellationControl: {
            ss << "Stage = Tessellation Control.  Invocation ID = " << stage_info_0 << ", Primitive ID = " << stage_info_1;
        } break;
        case shader::kExecutionModel_TessellationEvaluation: {
            ss << "Stage = Tessellation Eval.  Primitive ID = " << stage_info_0 << ", TessCoord (u, v) = (" << stage_info_1 << ", "
               << stage_info_2 << "). ";
        } break;
        case shader::kExecutionModel_Geometry: {
            ss << "Stage = Geometry.  Primitive ID = " << stage_info_0 << " Invocation ID = " << stage_info_1 << ". ";
        } break;
        case shader::kExecutionModel_Fragment: {
            // Should use std::bit_cast but requires c++20
            // need memcpy or -Wstrict-aliasing will yell
            float x_coord;
            float y_coord;
            std::memcpy(&x_coord, &stage_info_0, sizeof(float));
            std::memcpy(&y_coord, &stage_info_1, sizeof(float));
            ss << "Stage = Fragment.  Fragment coord (x,y) = (" << x_coord << ", " << y_coord << "). ";
        } break;
        case shader::kExecutionModel_GLCompute: {
            ss << "Stage = Compute.  Global invocation ID (x, y, z) = (" << stage_info_0 << ", " << stage_info_1 << ", "
               << stage_info_2 << ")";
        } break;
        case shader::kExecutionModel_RayGenerationKHR: {
            ss << "Stage = Ray Generation.  Global Launch ID (x,y,z) = (" << stage_info_0 << ", " << stage_info_1 << ", "
               << stage_info_2 << "). ";
        } break;
        case shader::kExecutionModel_IntersectionKHR: {
            ss << "Stage = Intersection.  Global Launch ID (x,y,z) = (" << stage_info_0 << ", " << stage_info_1 << ", "
               << stage_info_2 << "). ";
        } break;
        case shader::kExecutionModel_AnyHitKHR: {
            ss << "Stage = Any Hit.  Global Launch ID (x,y,z) = (" << stage_info_0 << ", " << stage_info_1 << ", " << stage_info_2
               << "). ";
        } break;
        case shader::kExecutionModel_ClosestHitKHR: {
            ss << "Stage = Closest Hit.  Global Launch ID (x,y,z) = (" << stage_info_0 << ", " << stage_info_1 << ", "
               << stage_info_2 << "). ";
        } break;
        case shader::kExecutionModel_MissKHR: {
            ss << "Stage = Miss.  Global Launch ID (x,y,z) = (" << stage_info_0 << ", " << stage_info_1 << ", " << stage_info_2
               << "). ";
        } break;
        case shader::kExecutionModel_CallableKHR: {
            ss << "Stage = Callable.  Global Launch ID (x,y,z) = (" << stage_info_0 << ", " << stage_info_1 << ", " << stage_info_2
               << "). ";
        } break;
        case shader::kExecutionModel_TaskEXT: {
            ss << "Stage = TaskEXT. Global invocation ID (x, y, z) = (" << stage_info_0 << ", " << stage_info_1 << ", "
               << stage_info_2 << ")";
        } break;
        case shader::kExecutionModel_MeshEXT: {
            ss << "Stage = MeshEXT. Global invocation ID (x, y, z) = (" << stage_info_0 << ", " << stage_info_1 << ", "
               << stage_info_2 << ")";
        } break;
        case shader::kExecutionModel_TaskNV: {
            ss << "Stage = TaskNV. Global invocation ID (x, y, z) = (" << stage_info_0 << ", " << stage_info_1 << ", "
               << stage_info_2 << ")";
        } break;
        case shader::kExecutionModel_MeshNV: {
            ss << "Stage = MeshNV. Global invocation ID (x, y, z) = (" << stage_info_0 << ", " << stage_info_1 << ", "
               << stage_info_2 << ")";
        } break;
        default: {
            ss << "Internal Error (unexpected stage = " << stage_id << "). ";
            assert(false);
        } break;
    }
    ss << '\n';
}

// Where we build up the error message with all the useful debug information about where the error occurred
std::string GpuShaderInstrumentor::GenerateDebugInfoMessage(VkCommandBuffer commandBuffer,
                                                            const shader::GpuAvRecordHeader& error_record_header,
                                                            const InstrumentedShader* instrumented_shader,
                                                            VkPipelineBindPoint pipeline_bind_point,
                                                            uint32_t action_command_index) const {
    std::ostringstream ss;
    if (!instrumented_shader || instrumented_shader->original_spirv.empty()) {
        ss << "[Internal Error] - Can't get instructions from shader_map\n";
        return ss.str();
    }

    GenerateStageMessage(ss, error_record_header, instrumented_shader->original_spirv);

    ss << std::hex << std::showbase;
    if (instrumented_shader->shader_module == VK_NULL_HANDLE && instrumented_shader->shader_object == VK_NULL_HANDLE) {
        std::unique_lock<std::mutex> lock(debug_report->debug_output_mutex);
        ss << "[Internal Error] - Unable to locate shader/pipeline handles used in command buffer "
           << LookupDebugUtilsNameNoLock(debug_report, HandleToUint64(commandBuffer)) << "(" << HandleToUint64(commandBuffer)
           << ")\n";
        assert(false);
    } else {
        std::unique_lock<std::mutex> lock(debug_report->debug_output_mutex);
        ss << "Command buffer " << LookupDebugUtilsNameNoLock(debug_report, HandleToUint64(commandBuffer)) << "("
           << HandleToUint64(commandBuffer) << ")\n";
        ss << std::dec << std::noshowbase;
        ss << '\t';  // helps to show that the index is expressed with respect to the command buffer
        if (pipeline_bind_point == VK_PIPELINE_BIND_POINT_GRAPHICS) {
            ss << "Draw ";
        } else if (pipeline_bind_point == VK_PIPELINE_BIND_POINT_COMPUTE) {
            ss << "Compute Dispatch ";
        } else if (pipeline_bind_point == VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR) {
            ss << "Ray Trace ";
        } else {
            assert(false);
            ss << "Unknown Pipeline Operation ";
        }

        uint32_t invalid_index_command = dispatch_instance_->settings.gpuav_settings.invalid_index_command;
        if (action_command_index == invalid_index_command) {
            ss << "Index Unknown (After " << invalid_index_command
               << " commands, we stop tracking) \nThis can be adjusted setting env var VK_LAYER_GPUAV_MAX_INDICES_COUNT to a "
                  "higher value";
        } else {
            ss << "Index " << action_command_index << '\n';
        }
        ss << std::hex << std::noshowbase;

        const uint32_t unique_shader_id = error_record_header.shader_error_encoding & shader::kShaderIdMask;
        if (instrumented_shader->shader_module == VK_NULL_HANDLE) {
            ss << "Shader Object " << LookupDebugUtilsNameNoLock(debug_report, HandleToUint64(instrumented_shader->shader_object))
               << "(0x" << HandleToUint64(instrumented_shader->shader_object) << ") (internal ID " << std::dec << unique_shader_id
               << ")\n";
        } else {
            if (instrumented_shader->shader_module == kPipelineStageInfoHandle) {
                ss << "Shader Module was passed in via VkPipelineShaderStageCreateInfo::pNext (internal ID " << std::dec
                   << unique_shader_id << ")\n";
            } else {
                ss << "Shader Module "
                   << LookupDebugUtilsNameNoLock(debug_report, HandleToUint64(instrumented_shader->shader_module)) << "(0x"
                   << HandleToUint64(instrumented_shader->shader_module) << ") (internal ID " << std::dec << unique_shader_id
                   << ")\n";
            }
        }
    }
    ss << std::dec << std::noshowbase;

    const uint32_t instruction_position_offset = error_record_header.stage_and_instruction_id & shader::kInstructionId_Mask;
    ::spirv::FindShaderSource(ss, instrumented_shader->original_spirv, instruction_position_offset,
                              gpuav_settings.debug_printf_only);

    return ss.str();
}

}  // namespace gpuav
