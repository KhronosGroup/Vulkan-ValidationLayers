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

#include "gpuav/validation_cmd/gpuav_ray_tracing.h"

#include <vulkan/vulkan_core.h>
#include <vulkan/utility/vk_format_utils.h>
#include <sstream>
#include <string>
#include "gpuav/core/gpuav.h"
#include "gpuav/core/gpuav_validation_pipeline.h"
#include "gpuav/shaders/setup/acceleration_structure_gpu_state_update.h"
#include "gpuav/shaders/validation_cmd/copy_geometries_x_component.h"
#include "gpuav/validation_cmd/gpuav_validation_cmd_common.h"
#include "gpuav/resources/gpuav_vulkan_objects.h"
#include "gpuav/resources/gpuav_state_trackers.h"
#include "gpuav/resources/gpuav_shader_resources.h"
#include "gpuav/shaders/gpuav_error_header.h"
#include "gpuav/shaders/validation_cmd/mem.h"
#include "gpuav/shaders/validation_cmd/push_data.h"
#include "gpuav/shaders/validation_cmd/build_acceleration_structures.h"
#include "generated/gpuav_offline_spirv.h"
#include "error_message/error_strings.h"
#include "containers/limits.h"
#include "utils/assert_utils.h"
#include "utils/math_utils.h"
#include "utils/ray_tracing_utils.h"
#include "utils/vk_api_utils.h"

#include "profiling/profiling.h"

namespace gpuav {
namespace valcmd {

struct TraceRaysValidationShader {
    static size_t GetSpirvSize() { return validation_cmd_trace_rays_indirect_comp_size * sizeof(uint32_t); }
    static const uint32_t* GetSpirv() { return validation_cmd_trace_rays_indirect_comp; }

    shader::TraceRaysPushData push_constants{};

    static std::vector<VkDescriptorSetLayoutBinding> GetDescriptorSetLayoutBindings() { return {}; }

    std::vector<VkWriteDescriptorSet> GetDescriptorWrites() const { return {}; }
};

void TraceRaysIndirect(Validator& gpuav, const Location& loc, CommandBufferSubState& cb_state, const LastBound& last_bound,
                       VkDeviceAddress indirect_data_address) {
    if (!gpuav.gpuav_settings.validate_indirect_trace_rays_buffers) {
        return;
    }
    // TODO https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12657
    if (cb_state.base.GetDescriptorMode() == vvl::DescriptorModeBuffer) {
        return;
    }

    valpipe::RestorablePipelineState restorable_state(cb_state, VK_PIPELINE_BIND_POINT_COMPUTE);

    ValidationCommandsGpuavState& val_cmd_gpuav_state =
        gpuav.shared_resources_cache.GetOrCreate<ValidationCommandsGpuavState>(gpuav, loc);
    valpipe::ComputePipeline<TraceRaysValidationShader>& validation_pipeline =
        gpuav.shared_resources_cache.GetOrCreate<valpipe::ComputePipeline<TraceRaysValidationShader>>(
            gpuav, loc, val_cmd_gpuav_state.desc_set_mode.error_logging_desc_set_layout_);
    if (!validation_pipeline.Valid()) {
        gpuav.InternalError(cb_state.VkHandle(), loc, "Failed to create TraceRaysValidationShader.");
        return;
    }

    // Setup shader resources
    // ---
    {
        const uint64_t ray_query_dimension_max_width =
            static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupCount[0]) *
            static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupSize[0]);
        const uint64_t ray_query_dimension_max_height =
            static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupCount[1]) *
            static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupSize[1]);
        const uint64_t ray_query_dimension_max_depth =
            static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupCount[2]) *
            static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupSize[2]);

        TraceRaysValidationShader shader_resources;
        shader_resources.push_constants.indirect_data = indirect_data_address;
        shader_resources.push_constants.trace_rays_width_limit =
            static_cast<uint32_t>(std::min<uint64_t>(ray_query_dimension_max_width, vvl::kU32Max));
        shader_resources.push_constants.trace_rays_height_limit =
            static_cast<uint32_t>(std::min<uint64_t>(ray_query_dimension_max_height, vvl::kU32Max));
        shader_resources.push_constants.trace_rays_depth_limit =
            static_cast<uint32_t>(std::min<uint64_t>(ray_query_dimension_max_depth, vvl::kU32Max));
        shader_resources.push_constants.max_ray_dispatch_invocation_count =
            gpuav.phys_dev_ext_props.ray_tracing_props_khr.maxRayDispatchInvocationCount;

        ASSERT_AND_RETURN(validation_pipeline.BindShaderResources(
            gpuav, cb_state, shader_resources, valpipe::ErrorLogging{cb_state.compute_index, cb_state.GetErrorLoggerIndex()}));
    }

    // Setup validation pipeline
    // ---
    {
        if (!validation_pipeline.BindComputePipeline(gpuav, cb_state)) {
            return;
        }

        DispatchCmdDispatch(cb_state.VkHandle(), 1, 1, 1);
    }

    CommandBufferSubState::ErrorLoggerFunc error_logger = [&gpuav](const CommandBufferSubState::ErrorLoggerContext& context) {
        bool skip = false;
        using namespace shader;

        if (GetErrorGroup(context.error_record) != kErrorGroup_GpuPreTraceRays) {
            return skip;
        }

        const uint32_t error_sub_code = GetSubError(context.error_record);
        switch (error_sub_code) {
            case kErrorSubCode_PreTraceRays_LimitWidth: {
                const uint32_t width = context.error_record[kValCmd_ErrorPayloadDword_0];
                skip |= gpuav.LogGpuError(context.gpu_error, "VUID-VkTraceRaysIndirectCommandKHR-width-03638", context.objlist,
                                          context.loc_with_debug_region,
                                          "Indirect trace rays of VkTraceRaysIndirectCommandKHR::width of %" PRIu32
                                          " would exceed VkPhysicalDeviceLimits::maxComputeWorkGroupCount[0] * "
                                          "VkPhysicalDeviceLimits::maxComputeWorkGroupSize[0] limit of %" PRIu64 ".",
                                          width,
                                          static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupCount[0]) *
                                              static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupSize[0]));
                break;
            }
            case kErrorSubCode_PreTraceRays_LimitHeight: {
                const uint32_t height = context.error_record[kValCmd_ErrorPayloadDword_0];
                skip |= gpuav.LogGpuError(context.gpu_error, "VUID-VkTraceRaysIndirectCommandKHR-height-03639", context.objlist,
                                          context.loc_with_debug_region,
                                          "Indirect trace rays of VkTraceRaysIndirectCommandKHR::height of %" PRIu32
                                          " would exceed VkPhysicalDeviceLimits::maxComputeWorkGroupCount[1] * "
                                          "VkPhysicalDeviceLimits::maxComputeWorkGroupSize[1] limit of %" PRIu64 ".",
                                          height,
                                          static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupCount[1]) *
                                              static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupSize[1]));
                break;
            }
            case kErrorSubCode_PreTraceRays_LimitDepth: {
                const uint32_t depth = context.error_record[kValCmd_ErrorPayloadDword_0];
                skip |= gpuav.LogGpuError(context.gpu_error, "VUID-VkTraceRaysIndirectCommandKHR-depth-03640", context.objlist,
                                          context.loc_with_debug_region,
                                          "Indirect trace rays of VkTraceRaysIndirectCommandKHR::depth of %" PRIu32
                                          " would exceed VkPhysicalDeviceLimits::maxComputeWorkGroupCount[2] * "
                                          "VkPhysicalDeviceLimits::maxComputeWorkGroupSize[2] limit of %" PRIu64 ".",
                                          depth,
                                          static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupCount[2]) *
                                              static_cast<uint64_t>(gpuav.phys_dev_props.limits.maxComputeWorkGroupSize[2]));
                break;
            }
            case kErrorSubCode_PreTraceRays_LimitVolume: {
                const VkExtent3D trace_rays_extent = {context.error_record[kValCmd_ErrorPayloadDword_0],
                                                      context.error_record[kValCmd_ErrorPayloadDword_1],
                                                      context.error_record[kValCmd_ErrorPayloadDword_2]};
                const uint64_t rays_volume =
                    static_cast<uint64_t>(trace_rays_extent.width) * trace_rays_extent.height * trace_rays_extent.depth;
                skip |= gpuav.LogGpuError(
                    context.gpu_error, "VUID-VkTraceRaysIndirectCommandKHR-width-03641", context.objlist,
                    context.loc_with_debug_region,
                    "Indirect trace rays of volume %" PRIu64
                    " (%s) would exceed VkPhysicalDeviceRayTracingPipelinePropertiesKHR::maxRayDispatchInvocationCount "
                    "limit of %" PRIu32 ".",
                    rays_volume, string_VkExtent3D(trace_rays_extent).c_str(),
                    gpuav.phys_dev_ext_props.ray_tracing_props_khr.maxRayDispatchInvocationCount);
                break;
            }
            default:
                break;
        }

        return skip;
    };

    cb_state.AddCommandErrorLogger(loc, &last_bound, std::move(error_logger));
}

struct BuildAccelerationStructuresValidationShader {
    static size_t GetSpirvSize() { return validation_cmd_tlas_slang_size * sizeof(uint32_t); }
    static const uint32_t* GetSpirv() { return validation_cmd_tlas_slang; }

    shader::TLASValidationShaderPushData push_constants{};

    static std::vector<VkDescriptorSetLayoutBinding> GetDescriptorSetLayoutBindings() { return {}; }

    std::vector<VkWriteDescriptorSet> GetDescriptorWrites() const { return {}; }
};

class DummyBLAS {
  public:
    DummyBLAS(Validator& gpuav, CommandBufferSubState& cb_state)
        : device(gpuav.device), vertex_buffer(gpuav), transform_buffer(gpuav), scratch_buffer(gpuav), blas_buffer(gpuav) {
        {
            VkBufferCreateInfo vertex_buffer_ci = vku::InitStructHelper();
            vertex_buffer_ci.size = 3 * 3 * sizeof(float);
            vertex_buffer_ci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                     VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                     VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
            VmaAllocationCreateInfo alloc_ci = {};
            alloc_ci.usage = VMA_MEMORY_USAGE_AUTO;
            alloc_ci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT;
            const VkResult result = vertex_buffer.Create(&vertex_buffer_ci, &alloc_ci);
            if (result != VK_SUCCESS) {
                gpuav.InternalVmaError(LogObjectList(), result, "Failed to create dummy BLAS's vertex buffer.");
                return;
            }
            constexpr std::array vertices = {// Vertex 0
                                             10.0f, 10.0f, 0.0f,
                                             // Vertex 1
                                             -10.0f, 10.0f, 0.0f,
                                             // Vertex 2
                                             0.0f, -10.0f, 0.0f};
            auto vertex_buffer_ptr = static_cast<float*>(vertex_buffer.GetMappedPtr());
            std::copy(vertices.begin(), vertices.end(), vertex_buffer_ptr);
        }

        {
            VkBufferCreateInfo transform_buffer_ci = vku::InitStructHelper();
            transform_buffer_ci.size = sizeof(VkTransformMatrixKHR) + 16;
            transform_buffer_ci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                        VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
            VmaAllocationCreateInfo alloc_ci = {};
            alloc_ci.usage = VMA_MEMORY_USAGE_AUTO;
            alloc_ci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT;
            const VkResult result = transform_buffer.Create(&transform_buffer_ci, &alloc_ci);
            if (result != VK_SUCCESS) {
                gpuav.InternalVmaError(LogObjectList(), result, "Failed to create dummy BLAS's transform buffer.");
                return;
            }
            // clang-format off
            VkTransformMatrixKHR transform_matrix = {{
                { 1.0f, 0.0f, 0.0f, 0.0f },
                { 0.0f, 1.0f, 0.0f, 0.0f },
                { 0.0f, 0.0f, 1.0f, 0.0f },
            }};
            // clang-format on
            auto transform_buffer_ptr = static_cast<VkTransformMatrixKHR*>(transform_buffer.GetMappedPtr());
            std::memcpy(transform_buffer_ptr, &transform_matrix, sizeof(transform_matrix));
        }

        triangle = vku::InitStructHelper();
        triangle.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
        triangle.geometry.triangles = vku::InitStructHelper();
        triangle.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
        triangle.geometry.triangles.vertexData.deviceAddress = vertex_buffer.Address();
        triangle.geometry.triangles.vertexStride = 3 * sizeof(float);
        triangle.geometry.triangles.maxVertex = 2;
        triangle.geometry.triangles.indexType = VK_INDEX_TYPE_NONE_KHR;
        triangle.geometry.triangles.indexData.deviceAddress = 0;
        triangle.geometry.triangles.transformData.deviceAddress = Align<VkDeviceAddress>(transform_buffer.Address(), 16);

        as_build_geom_info = vku::InitStructHelper();
        as_build_geom_info.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        as_build_geom_info.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        as_build_geom_info.srcAccelerationStructure = VK_NULL_HANDLE;
        as_build_geom_info.dstAccelerationStructure = VK_NULL_HANDLE;
        as_build_geom_info.geometryCount = 1;
        as_build_geom_info.pGeometries = &triangle;
        as_build_geom_info.scratchData.deviceAddress = 0;
        const uint32_t max_prim_count = triangle.geometry.triangles.maxVertex;
        VkAccelerationStructureBuildSizesInfoKHR build_sizes_info = vku::InitStructHelper();
        DispatchGetAccelerationStructureBuildSizesKHR(gpuav.device, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
                                                      &as_build_geom_info, &max_prim_count, &build_sizes_info);

        {
            VkBufferCreateInfo scratch_buffer_ci = vku::InitStructHelper();
            scratch_buffer_ci.size = build_sizes_info.buildScratchSize +
                                     gpuav.phys_dev_ext_props.acc_structure_props.minAccelerationStructureScratchOffsetAlignment;
            scratch_buffer_ci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                      VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
            VmaAllocationCreateInfo alloc_ci = {};
            alloc_ci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            if (gpuav.IsAllDeviceLocalMappable()) {
                alloc_ci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT;
            }
            const VkResult result = scratch_buffer.Create(&scratch_buffer_ci, &alloc_ci);
            if (result != VK_SUCCESS) {
                gpuav.InternalVmaError(LogObjectList(), result, "Failed to create dummy BLAS's scratch buffer.");
                return;
            }
        }
        {
            VkBufferCreateInfo blas_buffer_ci = vku::InitStructHelper();
            blas_buffer_ci.size = build_sizes_info.accelerationStructureSize;
            blas_buffer_ci.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR |
                                   VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                                   VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            VmaAllocationCreateInfo alloc_ci = {};
            alloc_ci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            if (gpuav.IsAllDeviceLocalMappable()) {
                alloc_ci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT;
            }
            const VkResult result = blas_buffer.Create(&blas_buffer_ci, &alloc_ci);
            if (result != VK_SUCCESS) {
                gpuav.InternalVmaError(LogObjectList(), result, "Failed to create dummy BLAS buffer.");
                return;
            }
        }

        as_build_geom_info.scratchData.deviceAddress = Align<VkDeviceAddress>(
            scratch_buffer.Address(), gpuav.phys_dev_ext_props.acc_structure_props.minAccelerationStructureScratchOffsetAlignment);
        VkAccelerationStructureCreateInfoKHR as_ci = vku::InitStructHelper();
        as_ci.buffer = blas_buffer.VkHandle();
        as_ci.offset = 0;
        as_ci.size = blas_buffer.Size();
        as_ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        if (DispatchCreateAccelerationStructureKHR(gpuav.device, &as_ci, nullptr, &blas_handle) != VK_SUCCESS) {
            gpuav.InternalError(LogObjectList(), Location(vvl::Func::vkCreateAccelerationStructureKHR),
                                "Failed to create dummy BLAS.");
            return;
        }
        as_build_geom_info.dstAccelerationStructure = blas_handle;

        VkAccelerationStructureDeviceAddressInfoKHR addr_info = vku::InitStructHelper();
        addr_info.accelerationStructure = blas_handle;
        blas_address = DispatchGetAccelerationStructureDeviceAddressKHR(gpuav.device, &addr_info);

        cb_state.on_pre_cb_submission_functions.emplace_back(
            [this](Validator& gpuav, CommandBufferSubState& cb, VkCommandBuffer per_submission_cb, gpuav::QueueSubmission&,
                   gpuav::CommandBufferSubmitInfo&) {
                VkAccelerationStructureBuildRangeInfoKHR triangle_build_range{};
                triangle_build_range.primitiveCount = 1;
                triangle_build_range.primitiveOffset = 0;
                triangle_build_range.firstVertex = 0;
                triangle_build_range.transformOffset = 0;

                std::array build_range_infos = {&triangle_build_range};
                DispatchCmdBuildAccelerationStructuresKHR(per_submission_cb, 1, &as_build_geom_info, build_range_infos.data());

                VkMemoryBarrier barrier_blas_build = vku::InitStructHelper();
                barrier_blas_build.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
                barrier_blas_build.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
                DispatchCmdPipelineBarrier(per_submission_cb, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                                           VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, 0, 1, &barrier_blas_build, 0,
                                           nullptr, 0, nullptr);
            });
    }

    ~DummyBLAS() {
        if (blas_handle) {
            DispatchDestroyAccelerationStructureKHR(device, blas_handle, nullptr);
        }
        vertex_buffer.Destroy();
        transform_buffer.Destroy();
        scratch_buffer.Destroy();
        blas_buffer.Destroy();
    }

  public:
    VkDeviceAddress blas_address = 0;

  private:
    VkDevice device = VK_NULL_HANDLE;
    VkAccelerationStructureKHR blas_handle = VK_NULL_HANDLE;
    vko::Buffer vertex_buffer;
    vko::Buffer transform_buffer;
    vko::Buffer scratch_buffer;
    vko::Buffer blas_buffer;
    VkAccelerationStructureGeometryKHR triangle{};
    VkAccelerationStructureBuildGeometryInfoKHR as_build_geom_info{};
};

void TLAS(Validator& gpuav, const Location& loc, CommandBufferSubState& cb_state, const LastBound& last_bound, uint32_t info_count,
          const VkAccelerationStructureBuildGeometryInfoKHR* infos,
          const VkAccelerationStructureBuildRangeInfoKHR* const* build_ranges_infos) {
    VVL_ZoneScoped;
    if (!gpuav.gpuav_settings.validate_acceleration_structures_builds) {
        return;
    }
    // TODO https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12657
    if (cb_state.base.GetDescriptorMode() == vvl::DescriptorModeBuffer) {
        return;
    }

    struct TlasBuild {
        VkAccelerationStructureKHR dst_tlas = VK_NULL_HANDLE;
        VkDeviceAddress blas_array_start_addr = 0;
        uint32_t size = 0;
        uint32_t is_array_of_pointers = 0;
        uint32_t info_i = 0;
        uint32_t geom_i = 0;
    };

    struct BlasBuiltInCmd {
        std::shared_ptr<vvl::AccelerationStructureKHR> blas = {};
        size_t info_i = 0;
    };
    std::vector<TlasBuild> tlas_builds;
    std::vector<BlasBuiltInCmd> blas_built_in_cmd_array;
    for (const auto [info_i, info] : vvl::enumerate(infos, info_count)) {
        if (info.type == VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR) {
            for (uint32_t geom_i = 0; geom_i < info.geometryCount; ++geom_i) {
                const VkAccelerationStructureGeometryKHR& geom = rt::GetGeometry(info, geom_i);
                const uint32_t primitive_count = build_ranges_infos[info_i][geom_i].primitiveCount;
                if (primitive_count > 0 && geom.geometryType == VK_GEOMETRY_TYPE_INSTANCES_KHR) {
                    TlasBuild tlas_build;
                    tlas_build.dst_tlas = info.dstAccelerationStructure;
                    tlas_build.size = primitive_count;
                    tlas_build.blas_array_start_addr =
                        geom.geometry.instances.data.deviceAddress + build_ranges_infos[info_i][geom_i].primitiveOffset;
                    tlas_build.is_array_of_pointers = uint32_t(geom.geometry.instances.arrayOfPointers);
                    tlas_build.info_i = info_i;
                    tlas_build.geom_i = geom_i;
                    tlas_builds.emplace_back(tlas_build);
                }
            }
        } else if (info.type == VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR) {
            auto blas = gpuav.Get<vvl::AccelerationStructureKHR>(info.dstAccelerationStructure);
            if (blas) {
                BlasBuiltInCmd blas_build_in_cmd{};
                blas_build_in_cmd.blas = std::move(blas);
                blas_build_in_cmd.info_i = info_i;
                blas_built_in_cmd_array.emplace_back(blas_build_in_cmd);
            }
        }
    }

    // No TLAS built in command, so no validation to perform
    if (tlas_builds.empty()) {
        return;
    }

    valpipe::RestorablePipelineState restorable_state(cb_state, VK_PIPELINE_BIND_POINT_COMPUTE);

    ValidationCommandsGpuavState& val_cmd_gpuav_state =
        gpuav.shared_resources_cache.GetOrCreate<ValidationCommandsGpuavState>(gpuav, loc);
    valpipe::ComputePipeline<BuildAccelerationStructuresValidationShader>& validation_pipeline =
        gpuav.shared_resources_cache.GetOrCreate<valpipe::ComputePipeline<BuildAccelerationStructuresValidationShader>>(
            gpuav, loc, val_cmd_gpuav_state.desc_set_mode.error_logging_desc_set_layout_);
    if (!validation_pipeline.Valid()) {
        return;
    }

    vko::BufferRange as_arrays_ptr_buffer =
        cb_state.gpu_resources_manager.GetDeviceLocalBufferRange(sizeof(shader::AccelerationStructureArraysPtr));

    cb_state.on_pre_cb_submission_functions.emplace_back(
        [as_arrays_ptr_buffer](Validator& gpuav, CommandBufferSubState& cb, VkCommandBuffer per_submission_cb,
                               gpuav::QueueSubmission& queue_submission, gpuav::CommandBufferSubmitInfo& cb_submit_info) {
            VVL_ZoneScopedN("validate_as_builds_pre_submit");

            ReadLockGuard lock(gpuav.device_state->as_with_addresses.array_mutex);

            // valid AS addresses buffer
            vko::BufferRange as_addresses_buffer = queue_submission.resources_manager->GetHostCoherentBufferRange(
                2 * sizeof(uint32_t) + gpuav.device_state->as_with_addresses.array.size() * sizeof(uint64_t));
            auto accel_struct_addresses_buffer_u32_ptr = (uint32_t*)as_addresses_buffer.mapped_ptr;

            *accel_struct_addresses_buffer_u32_ptr = (uint32_t)gpuav.device_state->as_with_addresses.array.size();

            auto as_addresses_ptr = (uint64_t*)(accel_struct_addresses_buffer_u32_ptr + 2);

            // valid AS CPU submit state buffer
            vko::BufferRange as_cpu_submit_state_buffer = queue_submission.resources_manager->GetHostCachedBufferRange(
                gpuav.device_state->as_with_addresses.array.size() * sizeof(uint32_t));
            auto as_cpu_submit_state_ptr = (uint32_t*)as_cpu_submit_state_buffer.mapped_ptr;

            // valid AS GPU state
            vko::BufferRange as_gpu_state_buffer = queue_submission.resources_manager->GetHostCachedBufferRange(
                gpuav.device_state->as_with_addresses.array.size() * sizeof(shader::AsGpuStatePtr));
            auto as_gpu_state_ptr = (shader::AsGpuStatePtr*)as_gpu_state_buffer.mapped_ptr;

            // valid AS buffer address ranges buffer
            vko::BufferRange as_buffer_addr_ranges_buffer = queue_submission.resources_manager->GetHostCoherentBufferRange(
                gpuav.device_state->as_with_addresses.array.size() * (2 * sizeof(uint64_t)));
            auto as_buffer_addr_ranges_ptr = (uint64_t*)(as_buffer_addr_ranges_buffer.mapped_ptr);

            uint32_t written_count = 0;
            for (const vvl::AccelerationStructureKHR* as : gpuav.device_state->as_with_addresses.array) {
                as_addresses_ptr[written_count] = as->GetAccelerationStructureAddress();

                uint32_t cpu_submit_state = 0;
                const auto as_buf = as->GetFirstValidBuffer(*gpuav.device_state);
                const bool is_buffer_alive = as_buf && !as_buf.state->Destroyed();
                const bool is_buffer_bound_to_memory = is_buffer_alive && as_buf.state->IsMemoryBound();
                cpu_submit_state |= SET_BUILD_AS_CPU_SUBMIT_STATE_BUFFER_STATUS(is_buffer_alive);
                cpu_submit_state |= SET_BUILD_AS_CPU_SUBMIT_STATE_AS_TYPE(as->GetType());
                cpu_submit_state |= SET_BUILD_AS_CPU_SUBMIT_STATE_BUFFER_MEMORY_STATUS(is_buffer_bound_to_memory);
                as_cpu_submit_state_ptr[written_count] = cpu_submit_state;

                const AccelerationStructureKHRSubState& as_gpuav_state = SubState(*as);
                as_gpu_state_ptr[written_count] = (shader::AsGpuStatePtr)as_gpuav_state.gpu_state.device_address;

                const vvl::range<VkDeviceAddress> as_buffer_addr_range = as->GetVvlEffectiveDeviceAddressRange();
                as_buffer_addr_ranges_ptr[2 * written_count] = as_buffer_addr_range.begin;
                as_buffer_addr_ranges_ptr[2 * written_count + 1] = as_buffer_addr_range.end;

                ++written_count;
            }

            // Host cached memory is not guaranteed to be host coherent, flush so the GPU sees the writes above
            queue_submission.resources_manager->FlushAllocation(as_cpu_submit_state_buffer);
            queue_submission.resources_manager->FlushAllocation(as_gpu_state_buffer);

            // Fill a GPU buffer with a pointer to the AS metadata
            vko::BufferRange submit_time_ptr_to_accel_structs_state_buffer =
                queue_submission.resources_manager->GetHostCoherentBufferRange(sizeof(shader::AccelerationStructureArraysPtr));
            auto submit_time_ptr_to_accel_structs_state_buffer_ptr =
                (shader::AccelerationStructureArraysPtr*)submit_time_ptr_to_accel_structs_state_buffer.mapped_ptr;

            submit_time_ptr_to_accel_structs_state_buffer_ptr->addresses_ptr =
                (shader::AccelerationStructureAddressArray*)as_addresses_buffer.device_address;
            submit_time_ptr_to_accel_structs_state_buffer_ptr->cpu_submit_time_state_ptr =
                (uint32_t*)as_cpu_submit_state_buffer.device_address;
            submit_time_ptr_to_accel_structs_state_buffer_ptr->buffer_ranges_ptr =
                (shader::Range*)as_buffer_addr_ranges_buffer.device_address;
            submit_time_ptr_to_accel_structs_state_buffer_ptr->gpu_state_ptr =
                (shader::AsGpuStatePtr*)as_gpu_state_buffer.device_address;

            vko::CmdSynchronizedCopyBufferRange(per_submission_cb, as_arrays_ptr_buffer,
                                                submit_time_ptr_to_accel_structs_state_buffer);
        });

    // Setup Validation pipeline
    // ---
    {
        DummyBLAS& dummy_blas = gpuav.shared_resources_cache.GetOrCreate<DummyBLAS>(gpuav, cb_state);

        // Fill a buffer with BLAS built in this cmd
        vko::BufferRange blas_built_in_cmd_buffer;
        if (!blas_built_in_cmd_array.empty()) {
            blas_built_in_cmd_buffer =
                cb_state.gpu_resources_manager.GetHostCachedBufferRange(blas_built_in_cmd_array.size() * (2 * sizeof(uint64_t)));
            auto blas_built_in_cmd_buffer_ptr = (uint64_t*)(blas_built_in_cmd_buffer.mapped_ptr);
            for (const auto [i, blas_built_in_cmd] : vvl::enumerate(blas_built_in_cmd_array)) {
                const vvl::range<VkDeviceAddress> blas_built_in_cmd_buffer_addr_range =
                    blas_built_in_cmd.blas->GetVvlEffectiveDeviceAddressRange();
                blas_built_in_cmd_buffer_ptr[2 * i] = blas_built_in_cmd_buffer_addr_range.begin;
                blas_built_in_cmd_buffer_ptr[2 * i + 1] = blas_built_in_cmd_buffer_addr_range.end;
            }
            // Host cached memory is not guaranteed to be host coherent, flush so the GPU sees the writes above
            cb_state.gpu_resources_manager.FlushAllocation(blas_built_in_cmd_buffer);
        }

        BuildAccelerationStructuresValidationShader shader_resources;
        shader_resources.push_constants.ptr_to_ptr_to_accel_structs_arrays =
            (shader::AccelerationStructureArraysPtr*)as_arrays_ptr_buffer.device_address;
        shader_resources.push_constants.valid_dummy_blas_addr = dummy_blas.blas_address;
        shader_resources.push_constants.blas_built_in_cmd_array_ptr = (shader::Range*)blas_built_in_cmd_buffer.device_address;
        shader_resources.push_constants.blas_built_in_cmd_array_size = (uint32_t)blas_built_in_cmd_array.size();

        if (!validation_pipeline.BindComputePipeline(gpuav, cb_state)) {
            return;
        }

        // Validation dispatch, one for each TLAS build
        // ---
        for (size_t tlas_build_i = 0; tlas_build_i < tlas_builds.size(); ++tlas_build_i) {
            // Wait for previous AS builds
            {
                VkMemoryBarrier barrier_access_before_validation = vku::InitStructHelper();
                barrier_access_before_validation.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
                barrier_access_before_validation.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
                DispatchCmdPipelineBarrier(cb_state.VkHandle(), VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier_access_before_validation, 0,
                                           nullptr, 0, nullptr);
            }

            shader_resources.push_constants.validation_mode = shader::kBuildASValidationMode_invalid_AS;
            const uint32_t is_array_of_pointers = tlas_builds[tlas_build_i].is_array_of_pointers;
            if (is_array_of_pointers == 0) {
                shader_resources.push_constants.blas_array_start_addr =
                    (shader::VkAccelerationStructureInstance*)tlas_builds[tlas_build_i].blas_array_start_addr;
                shader_resources.push_constants.blas_ptr_array_start_addr = nullptr;
            } else {
                shader_resources.push_constants.blas_ptr_array_start_addr =
                    (shader::VkAccelerationStructureInstance**)tlas_builds[tlas_build_i].blas_array_start_addr;
                shader_resources.push_constants.blas_array_start_addr = nullptr;
            }

            shader_resources.push_constants.blas_array_size = tlas_builds[tlas_build_i].size;
            shader_resources.push_constants.is_array_of_pointers = is_array_of_pointers;
            shader_resources.push_constants.tlas_build_i = (uint32_t)tlas_build_i;

            ASSERT_AND_RETURN(validation_pipeline.BindShaderResources(
                gpuav, cb_state, shader_resources, valpipe::ErrorLogging{cb_state.compute_index, cb_state.GetErrorLoggerIndex()}));

            constexpr uint32_t wg_size_x = shader::tlas_validation_shader_wg_x;
            constexpr uint32_t wg_size_y = shader::tlas_validation_shader_wg_y;

            const uint32_t blas_instances_count = tlas_builds[tlas_build_i].size;
            const uint32_t wg_count_x = GetDispatchWorkGroupCount(blas_instances_count, wg_size_x);
            DispatchCmdDispatch(cb_state.VkHandle(), wg_count_x, 1, 1);

            // Sync validation shaders executions
            {
                VkMemoryBarrier barrier_access_after_write = vku::InitStructHelper();
                barrier_access_after_write.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
                barrier_access_after_write.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
                DispatchCmdPipelineBarrier(cb_state.VkHandle(), VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier_access_after_write, 0, nullptr, 0,
                                           nullptr);
            }

            shader_resources.push_constants.validation_mode = shader::kBuildASValidationMode_memory_overlaps;

            validation_pipeline.BindPushConstants(gpuav, cb_state, shader_resources);

            const uint32_t wg_count_y = GetDispatchWorkGroupCount((uint32_t)blas_built_in_cmd_array.size(), wg_size_y);
            DispatchCmdDispatch(cb_state.VkHandle(), wg_count_x, wg_count_y, 1);

            // Sync potential validation shader changes to instance buffers with AS build
            {
                VkMemoryBarrier barrier_read_after_write = vku::InitStructHelper();
                barrier_read_after_write.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
                barrier_read_after_write.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                DispatchCmdPipelineBarrier(cb_state.VkHandle(), VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                           VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, 0, 1, &barrier_read_after_write,
                                           0, nullptr, 0, nullptr);
            }
        }
    }

    CommandBufferSubState::ErrorLoggerFunc error_logger = [&gpuav, tlas_builds = std::move(tlas_builds),
                                                           blas_built_in_cmd_array = std::move(blas_built_in_cmd_array)](
                                                              const CommandBufferSubState::ErrorLoggerContext& context) {
        bool skip = false;
        using namespace shader;

        if (GetErrorGroup(context.error_record) != kErrorGroup_GpuPreBuildAccelerationStructures) {
            return skip;
        }

        const uint64_t referenced_blas_addr = shader::GetUint64(context.error_record + kValCmd_ErrorPayloadDword_0);
        const uint32_t tlas_build_i = context.error_record[kValCmd_ErrorPayloadDword_2];
        const uint32_t as_instance_i = context.error_record[kValCmd_ErrorPayloadDword_3];

        // Gather error info
        // ---
        const char* vvl_bug_msg =
            "this is most likely a validation layer bug. Please file an issue at "
            "https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues";
        const auto referenced_blas_it =
            std::find_if(gpuav.device_state->as_with_addresses.array.begin(), gpuav.device_state->as_with_addresses.array.end(),
                         [referenced_blas_addr](vvl::AccelerationStructureKHR* as) {
                             return as->GetAccelerationStructureAddress() == referenced_blas_addr;
                         });

        const TlasBuild& tlas_build = tlas_builds[tlas_build_i];
        std::ostringstream tlas_build_loc;
        tlas_build_loc << "pInfos[" << tlas_build.info_i << "].dstAccelerationStructure ("
                       << gpuav.FormatHandle(tlas_build.dst_tlas) << ")";
        std::ostringstream invalid_blas_loc;
        invalid_blas_loc << "pInfos[" << tlas_build.info_i << "].pGeometries[" << tlas_build.geom_i
                         << "].geometry.instances<VkAccelerationStructureInstance" << (tlas_build.is_array_of_pointers ? " *" : "")
                         << ">[" << as_instance_i << ']' << (tlas_build.is_array_of_pointers ? "->" : ".")
                         << "accelerationStructureReference (0x" << std::hex << referenced_blas_addr << ")";
        std::ostringstream invalid_blas_info;
        if (referenced_blas_it != gpuav.device_state->as_with_addresses.array.end()) {
            invalid_blas_info << " Referenced acceleration structure: " << gpuav.FormatHandle((*referenced_blas_it)->Handle());
            if (const auto as_buffer = (*referenced_blas_it)->GetFirstValidBuffer(*gpuav.device_state)) {
                invalid_blas_info << " (backed by " << gpuav.FormatHandle(as_buffer.state->Handle()) << ")";
            }
        } else {
            invalid_blas_info << " [ Could not map acceleration structure reference to its corresponding handle, " << vvl_bug_msg
                              << " ]";
        }

        // Log error
        // ---
        const uint32_t error_sub_code = GetSubError(context.error_record);
        switch (error_sub_code) {
            case kErrorSubCode_PreBuildAccelerationStructures_BlasAddrAlignment: {
                skip |=
                    gpuav.LogGpuError(context.gpu_error, "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03717", context.objlist,
                                      context.loc_with_debug_region, "%s is not aligned to 16 bytes. TLAS being built: %s.",
                                      invalid_blas_loc.str().c_str(), tlas_build_loc.str().c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_InvalidAS: {
                skip |= gpuav.LogGpuError(context.gpu_error, "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-12281",
                                          context.objlist, context.loc_with_debug_region,
                                          "%s is an invalid acceleration structure reference. TLAS being built: %s.",
                                          invalid_blas_loc.str().c_str(), tlas_build_loc.str().c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_DestroyedASBuffer: {
                skip |= gpuav.LogGpuError(context.gpu_error, "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-12281",
                                          context.objlist, context.loc_with_debug_region,
                                          "%s is an invalid acceleration structure reference - its underlying buffer was already "
                                          "destroyed when the build command started execution.%s. TLAS being built: %s.",
                                          invalid_blas_loc.str().c_str(), invalid_blas_info.str().c_str(),
                                          tlas_build_loc.str().c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_InvalidASType: {
                std::stringstream ss_as_type;
                if (referenced_blas_it != gpuav.device_state->as_with_addresses.array.end()) {
                    ss_as_type << ", but has type " << string_VkAccelerationStructureTypeKHR((*referenced_blas_it)->GetType());
                }
                const std::string ss_as_type_str = ss_as_type.str();
                skip |= gpuav.LogGpuError(context.gpu_error, "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-12281",
                                          context.objlist, context.loc_with_debug_region,
                                          "%s is not a bottom level acceleration structure%s.%s. TLAS being built: %s.",
                                          invalid_blas_loc.str().c_str(), ss_as_type_str.c_str(), invalid_blas_info.str().c_str(),
                                          tlas_build_loc.str().c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_DestroyedASMemory: {
                skip |= gpuav.LogGpuError(
                    context.gpu_error, "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03709", context.objlist,
                    context.loc_with_debug_region,
                    "%s is an invalid acceleration structure reference - its underlying buffer was not bound to "
                    "memory anymore when the build command started execution. Memory was probably destroyed.%s. "
                    "TLAS being built: %s.",
                    invalid_blas_loc.str().c_str(), invalid_blas_info.str().c_str(), tlas_build_loc.str().c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_BlasMemoryOverlap: {
                const uint32_t other_blas_i = context.error_record[kValCmd_ErrorPayloadDword_4];
                const BlasBuiltInCmd& other_blas = blas_built_in_cmd_array[other_blas_i];
                std::stringstream error_ss;
                if (referenced_blas_it != gpuav.device_state->as_with_addresses.array.end()) {
                    const vvl::range<VkDeviceAddress> referenced_blas_addr_range =
                        (*referenced_blas_it)->GetVvlEffectiveDeviceAddressRange();
                    const vvl::range<VkDeviceAddress> other_blas_addr_range = other_blas.blas->GetVvlEffectiveDeviceAddressRange();
                    const vvl::range<VkDeviceAddress> overlap = referenced_blas_addr_range & other_blas_addr_range;
                    assert(overlap.non_empty());
                    const VkAccelerationStructureKHR other_blas_handle = other_blas.blas->VkHandle();
                    const VkAccelerationStructureKHR referenced_blas_handle = (*referenced_blas_it)->VkHandle();
                    const auto other_blas_buffer = other_blas.blas->GetFirstValidBuffer(*gpuav.device_state);
                    const auto referenced_blas_buffer = (*referenced_blas_it)->GetFirstValidBuffer(*gpuav.device_state);
                    if (other_blas_handle != referenced_blas_handle) {
                        if (!other_blas_buffer || !referenced_blas_buffer) {
                            error_ss << "Could not retrieve buffer information, " << vvl_bug_msg;
                        } else {
                            error_ss << "pInfos[" << other_blas.info_i << "].dstAccelerationStructure ("
                                     << gpuav.FormatHandle(other_blas.blas->Handle()) << "), backed by "
                                     << gpuav.FormatHandle(other_blas_buffer.state->Handle())
                                     << ", overlaps on buffer address range " << vvl::string_range_hex(overlap) << " with "
                                     << gpuav.FormatHandle(referenced_blas_buffer.state->Handle()) << " of BLAS ("
                                     << gpuav.FormatHandle((*referenced_blas_it)->Handle()) << "), referenced by "
                                     << invalid_blas_loc.str();
                        }
                    } else {
                        error_ss << "pInfos[" << other_blas.info_i << "].dstAccelerationStructure ("
                                 << gpuav.FormatHandle(other_blas.blas->Handle())
                                 << ") is also referenced in a TLAS built in the same command, through " << invalid_blas_loc.str();
                    }
                } else {
                    error_ss << "Could not retrieve error information, " << vvl_bug_msg;
                }
                const std::string error_str = error_ss.str();
                skip |=
                    gpuav.LogGpuError(context.gpu_error, "VUID-vkCmdBuildAccelerationStructuresKHR-dstAccelerationStructure-03706",
                                      context.objlist, context.loc_with_debug_region, "%s.", error_str.c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_BlasNotBuilt: {
                skip |= gpuav.LogGpuError(
                    context.gpu_error, "UNASSIGNED-BLAS-not-built", context.objlist, context.loc_with_debug_region,
                    "%s was not built when the build command started execution.%s. TLAS being built: %s.",
                    invalid_blas_loc.str().c_str(), invalid_blas_info.str().c_str(), tlas_build_loc.str().c_str());
                break;
            }
            default:
                break;
        }

        return skip;
    };

    cb_state.AddCommandErrorLogger(loc, &last_bound, std::move(error_logger));
}

struct BLASValidationShader {
    static size_t GetSpirvSize() { return validation_cmd_blas_slang_size * sizeof(uint32_t); }
    static const uint32_t* GetSpirv() { return validation_cmd_blas_slang; }

    shader::BLASValidationShaderPushData push_constants{};

    static std::vector<VkDescriptorSetLayoutBinding> GetDescriptorSetLayoutBindings() { return {}; }

    std::vector<VkWriteDescriptorSet> GetDescriptorWrites() const { return {}; }
};

struct MemcmpShader {
    static size_t GetSpirvSize() { return validation_cmd_memcmp_slang_size * sizeof(uint32_t); }
    static const uint32_t* GetSpirv() { return validation_cmd_memcmp_slang; }

    shader::MemcmpShaderPushData push_constants{};

    static std::vector<VkDescriptorSetLayoutBinding> GetDescriptorSetLayoutBindings() { return {}; }
    std::vector<VkWriteDescriptorSet> GetDescriptorWrites() const { return {}; }
};

struct MemcpyShader {
    static size_t GetSpirvSize() { return validation_cmd_memcpy_slang_size * sizeof(uint32_t); }
    static const uint32_t* GetSpirv() { return validation_cmd_memcpy_slang; }

    shader::MemcpyShaderPushData push_constants{};

    static std::vector<VkDescriptorSetLayoutBinding> GetDescriptorSetLayoutBindings() { return {}; }
    std::vector<VkWriteDescriptorSet> GetDescriptorWrites() const { return {}; }
};

struct CopyGeometriesXComponentShader {
    static size_t GetSpirvSize() { return validation_cmd_copy_geometries_x_component_slang_size * sizeof(uint32_t); }
    static const uint32_t* GetSpirv() { return validation_cmd_copy_geometries_x_component_slang; }

    shader::CopyGeometriesXComponentShaderPushData push_constants{};

    static std::vector<VkDescriptorSetLayoutBinding> GetDescriptorSetLayoutBindings() { return {}; }
    std::vector<VkWriteDescriptorSet> GetDescriptorWrites() const { return {}; }
};

static bool IsReadRangeInBounds(Validator& gpuav, VkDeviceAddress address, VkDeviceSize byte_size) {
    if (byte_size == 0) {
        return false;
    }
    const VkDeviceAddressRangeKHR read_range{address, byte_size};
    return !gpuav.GetBuffersByAddressRange(read_range).empty();
}

static VkDeviceSize GeometriesXComponentReadByteSize(uint32_t count, VkDeviceSize stride) {
    if (count == 0) {
        return 0;
    }
    return VkDeviceSize(count - 1) * stride + sizeof(float);
}

static VkDeviceAddress GetAccelerationStructureGeometryGPU(
    Validator& gpuav, CommandBufferSubState& cb_state, vko::BufferRange& geometries_info_array,
    AccelerationStructureKHRSubState& dst_as_gpuav_state,
    const AccelerationStructureKHRSubState::BuildStateGpuBuffers& dst_as_gpu_buffers,
    const VkAccelerationStructureBuildGeometryInfoKHR& info, const VkAccelerationStructureGeometryKHR& geom_data, uint32_t geom_i,
    const VkAccelerationStructureBuildRangeInfoKHR& build_range_info, uint32_t error_info_i) {
    auto as_geometry_gpu = (shader::AccelerationStructureGeometryGPU*)((uint32_t*)geometries_info_array.mapped_ptr + 2) + geom_i;

    as_geometry_gpu->is_update_build = (uint32_t)(info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR);
    as_geometry_gpu->geometry_type = (uint32_t)geom_data.geometryType;
    as_geometry_gpu->primitive_offset = (uint32_t)build_range_info.primitiveOffset;
    as_geometry_gpu->primitive_count = (uint32_t)build_range_info.primitiveCount;
    as_geometry_gpu->first_vertex = (uint32_t)build_range_info.firstVertex;
    as_geometry_gpu->transform_offset = (uint32_t)build_range_info.transformOffset;

    if (geom_data.geometryType == VK_GEOMETRY_TYPE_TRIANGLES_KHR) {
        const VkAccelerationStructureGeometryTrianglesDataKHR& triangles = geom_data.geometry.triangles;

        if (gpuav.gpuav_settings.ray_tracing_buffers_consistency) {
            if ((info.flags & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR) &&
                info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR) {
                if (triangles.indexType != VK_INDEX_TYPE_NONE_KHR && (geom_i < dst_as_gpu_buffers.index_buffer_copies.size())) {
                    const VkDeviceAddress index_buffer_addr = triangles.indexData.deviceAddress + build_range_info.primitiveOffset;
                    const VkDeviceSize index_buffer_byte_size =
                        VkDeviceSize(3) * build_range_info.primitiveCount * IndexTypeByteSize(triangles.indexType);
                    if (IsReadRangeInBounds(gpuav, index_buffer_addr, index_buffer_byte_size)) {
                        assert(index_buffer_byte_size <= dst_as_gpu_buffers.index_buffer_copies[geom_i].byte_size);

                        as_geometry_gpu->index_buffer_copies = dst_as_gpu_buffers.index_buffer_copies[geom_i].device_address;

                        valpipe::ComputePipeline<MemcpyShader>& memcpy_pipeline =
                            gpuav.shared_resources_cache.GetOrCreate<valpipe::ComputePipeline<MemcpyShader>>(
                                gpuav, Location(vvl::Func::Empty), VK_NULL_HANDLE);
                        ASSERT_AND_RETURN_VALUE(memcpy_pipeline.Valid(), 0);

                        MemcpyShader memcpy_shader_resources;
                        memcpy_shader_resources.push_constants.update_time_indices = index_buffer_addr;
                        memcpy_shader_resources.push_constants.index_buffer_copy =
                            dst_as_gpu_buffers.index_buffer_copies[geom_i].device_address;

                        memcpy_shader_resources.push_constants.uvec4_count =
                            uint32_t(index_buffer_byte_size / (4 * sizeof(uint32_t)));
                        uint32_t index_buffer_bytes_leftover = uint32_t(
                            index_buffer_byte_size - (memcpy_shader_resources.push_constants.uvec4_count * 4 * sizeof(uint32_t)));
                        memcpy_shader_resources.push_constants.u32_count = index_buffer_bytes_leftover / sizeof(uint32_t);
                        index_buffer_bytes_leftover -= memcpy_shader_resources.push_constants.u32_count * sizeof(uint32_t);
                        memcpy_shader_resources.push_constants.u16_count = index_buffer_bytes_leftover / sizeof(uint16_t);
                        index_buffer_bytes_leftover -= memcpy_shader_resources.push_constants.u16_count * sizeof(uint16_t);

                        assert(index_buffer_bytes_leftover == 0);  // Indices cannot be uint8, so no bytes should be left

                        ASSERT_AND_RETURN_VALUE(memcpy_pipeline.BindComputePipeline(gpuav, cb_state), 0);
                        ASSERT_AND_RETURN_VALUE(memcpy_pipeline.BindShaderResources(gpuav, cb_state, memcpy_shader_resources), 0);

                        const uint32_t shader_threads_count = memcpy_shader_resources.push_constants.uvec4_count +
                                                              memcpy_shader_resources.push_constants.u32_count +
                                                              memcpy_shader_resources.push_constants.u16_count;
                        const uint32_t wg_count_x = GetDispatchWorkGroupCount(shader_threads_count, MEM_SHADER_WG_SIZE_X);
                        DispatchCmdDispatch(cb_state.VkHandle(), wg_count_x, 1, 1);
                    }
                }
                if (geom_i < dst_as_gpu_buffers.geometries_x_component_copies.size()) {
                    VkDeviceAddress vertex_data_addr =
                        triangles.vertexData.deviceAddress + triangles.vertexStride * build_range_info.firstVertex;
                    if (triangles.indexType == VK_INDEX_TYPE_NONE_KHR) {
                        vertex_data_addr += build_range_info.primitiveOffset;
                    }
                    const uint32_t vertex_count = triangles.maxVertex + 1;

                    // Only VK_FORMAT_R32G32B32_SFLOAT geometries get a x components copy buffer, see AllocateBuildStateGpuBuffer.
                    if (triangles.vertexFormat == VK_FORMAT_R32G32B32_SFLOAT &&
                        IsReadRangeInBounds(gpuav, vertex_data_addr,
                                            GeometriesXComponentReadByteSize(vertex_count, triangles.vertexStride))) {
                        const VkDeviceSize vertex_buffer_byte_size = vertex_count * sizeof(float);
                        (void)vertex_buffer_byte_size;
                        assert(vertex_buffer_byte_size <= dst_as_gpu_buffers.geometries_x_component_copies[geom_i].byte_size);

                        as_geometry_gpu->geometry_x_components_copies =
                            (float*)dst_as_gpu_buffers.geometries_x_component_copies[geom_i].device_address;

                        valpipe::ComputePipeline<CopyGeometriesXComponentShader>& copy_geometries_x_pipeline =
                            gpuav.shared_resources_cache.GetOrCreate<valpipe::ComputePipeline<CopyGeometriesXComponentShader>>(
                                gpuav, Location(vvl::Func::Empty), VK_NULL_HANDLE);
                        ASSERT_AND_RETURN_VALUE(copy_geometries_x_pipeline.Valid(), 0);

                        CopyGeometriesXComponentShader copy_geometries_x_resources;
                        copy_geometries_x_resources.push_constants.geometries_x_component_copy =
                            (float*)dst_as_gpu_buffers.geometries_x_component_copies[geom_i].device_address;
                        copy_geometries_x_resources.push_constants.build_cmd_vertex = vertex_data_addr;
                        copy_geometries_x_resources.push_constants.count = uint32_t(vertex_count);
                        copy_geometries_x_resources.push_constants.stride = uint32_t(triangles.vertexStride);

                        ASSERT_AND_RETURN_VALUE(copy_geometries_x_pipeline.BindComputePipeline(gpuav, cb_state), 0);
                        ASSERT_AND_RETURN_VALUE(
                            copy_geometries_x_pipeline.BindShaderResources(gpuav, cb_state, copy_geometries_x_resources), 0);

                        const uint32_t shader_threads_count = copy_geometries_x_resources.push_constants.count;
                        const uint32_t wg_count_x =
                            GetDispatchWorkGroupCount(shader_threads_count, COPY_GEOMETRIES_X_COMPONENT_SHADER_WG_SIZE_X);
                        DispatchCmdDispatch(cb_state.VkHandle(), wg_count_x, 1, 1);
                    }
                }
            }
        }

        as_geometry_gpu->transform = triangles.transformData.deviceAddress;
        as_geometry_gpu->stride = triangles.vertexStride;
        as_geometry_gpu->index_buffer = triangles.indexData.deviceAddress;
        as_geometry_gpu->geometry_buffer = triangles.vertexData.deviceAddress;
        as_geometry_gpu->index_type = (uint32_t)triangles.indexType;
        as_geometry_gpu->vertex_format = (uint32_t)triangles.vertexFormat;
        as_geometry_gpu->max_vertex = (uint32_t)triangles.maxVertex;
    } else if (geom_data.geometryType == VK_GEOMETRY_TYPE_AABBS_KHR) {
        const VkAccelerationStructureGeometryAabbsDataKHR& aabbs = geom_data.geometry.aabbs;

        if (gpuav.gpuav_settings.ray_tracing_buffers_consistency) {
            if ((info.flags & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR) &&
                info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR &&
                (geom_i < dst_as_gpu_buffers.geometries_x_component_copies.size())) {
                const VkAccelerationStructureGeometryAabbsDataKHR& aabb = geom_data.geometry.aabbs;

                const VkDeviceAddress aabb_data_addr = aabb.data.deviceAddress + build_range_info.primitiveOffset;

                if (IsReadRangeInBounds(gpuav, aabb_data_addr,
                                        GeometriesXComponentReadByteSize(build_range_info.primitiveCount, aabb.stride))) {
                    const VkDeviceSize aabb_buffer_byte_size = build_range_info.primitiveCount * sizeof(float);
                    (void)aabb_buffer_byte_size;
                    assert(aabb_buffer_byte_size <= dst_as_gpu_buffers.geometries_x_component_copies[geom_i].byte_size);

                    valpipe::ComputePipeline<CopyGeometriesXComponentShader>& copy_geometries_x_pipeline =
                        gpuav.shared_resources_cache.GetOrCreate<valpipe::ComputePipeline<CopyGeometriesXComponentShader>>(
                            gpuav, Location(vvl::Func::Empty), VK_NULL_HANDLE);
                    ASSERT_AND_RETURN_VALUE(copy_geometries_x_pipeline.Valid(), 0);

                    CopyGeometriesXComponentShader copy_geometries_x_resources;
                    copy_geometries_x_resources.push_constants.geometries_x_component_copy =
                        (float*)dst_as_gpu_buffers.geometries_x_component_copies[geom_i].device_address;
                    copy_geometries_x_resources.push_constants.build_cmd_vertex = aabb_data_addr;
                    copy_geometries_x_resources.push_constants.count = build_range_info.primitiveCount;
                    copy_geometries_x_resources.push_constants.stride = uint32_t(aabb.stride);

                    ASSERT_AND_RETURN_VALUE(copy_geometries_x_pipeline.BindComputePipeline(gpuav, cb_state), 0);
                    ASSERT_AND_RETURN_VALUE(
                        copy_geometries_x_pipeline.BindShaderResources(gpuav, cb_state, copy_geometries_x_resources), 0);

                    const uint32_t shader_threads_count = copy_geometries_x_resources.push_constants.count;
                    const uint32_t wg_count_x =
                        GetDispatchWorkGroupCount(shader_threads_count, COPY_GEOMETRIES_X_COMPONENT_SHADER_WG_SIZE_X);
                    DispatchCmdDispatch(cb_state.VkHandle(), wg_count_x, 1, 1);

                    as_geometry_gpu->geometry_x_components_copies =
                        (float*)dst_as_gpu_buffers.geometries_x_component_copies[geom_i].device_address;
                }
            }
        }

        as_geometry_gpu->stride = aabbs.stride;
        as_geometry_gpu->geometry_buffer = aabbs.data.deviceAddress;
    } else if (geom_data.geometryType == VK_GEOMETRY_TYPE_INSTANCES_KHR) {
        const VkAccelerationStructureGeometryInstancesDataKHR& instances = geom_data.geometry.instances;
        as_geometry_gpu->is_array_of_pointers = (uint32_t)instances.arrayOfPointers;
        as_geometry_gpu->geometry_buffer = instances.data.deviceAddress;
    }

    as_geometry_gpu->geometry_i = geom_i;
    as_geometry_gpu->error_info_i = error_info_i;

    const VkDeviceAddress as_geometry_gpu_address =
        geometries_info_array.device_address + 2 * sizeof(uint32_t) + geom_i * sizeof(shader::AccelerationStructureGeometryGPU);

    return as_geometry_gpu_address;
}

void BLAS(Validator& gpuav, const Location& loc, CommandBufferSubState& cb_state, const LastBound& last_bound, uint32_t info_count,
          const VkAccelerationStructureBuildGeometryInfoKHR* infos,
          const VkAccelerationStructureBuildRangeInfoKHR* const* pp_build_ranges_infos) {
    VVL_ZoneScoped;
    if (!gpuav.gpuav_settings.validate_acceleration_structures_builds) {
        return;
    }
    // TODO https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12657
    if (cb_state.base.GetDescriptorMode() == vvl::DescriptorModeBuffer) {
        return;
    }

    valpipe::RestorablePipelineState restorable_state(cb_state, VK_PIPELINE_BIND_POINT_COMPUTE);

    ValidationCommandsGpuavState& val_cmd_gpuav_state =
        gpuav.shared_resources_cache.GetOrCreate<ValidationCommandsGpuavState>(gpuav, loc);

    valpipe::ComputePipeline<BLASValidationShader>& blas_pipeline =
        gpuav.shared_resources_cache.GetOrCreate<valpipe::ComputePipeline<BLASValidationShader>>(
            gpuav, loc, val_cmd_gpuav_state.desc_set_mode.error_logging_desc_set_layout_);
    if (!blas_pipeline.Valid()) {
        return;
    }

    valpipe::ComputePipeline<MemcmpShader>* memcmp_pipeline = nullptr;
    if (gpuav.gpuav_settings.ray_tracing_buffers_consistency) {
        memcmp_pipeline = &gpuav.shared_resources_cache.GetOrCreate<valpipe::ComputePipeline<MemcmpShader>>(
            gpuav, loc, val_cmd_gpuav_state.desc_set_mode.error_logging_desc_set_layout_);
        if (!memcmp_pipeline->Valid()) {
            return;
        }
    }

    struct ErrorInfo {
        uint32_t info_i{};
        uint32_t geom_i{};
        VkAccelerationStructureBuildGeometryInfoKHR info;
        VkGeometryTypeKHR geom_type;
        VkAccelerationStructureGeometryDataKHR geom;
        VkAccelerationStructureBuildRangeInfoKHR build_range_info{};
    };

    std::vector<ErrorInfo> error_infos;

    for (uint32_t info_i = 0; info_i < info_count; ++info_i) {
        const VkAccelerationStructureBuildGeometryInfoKHR& info = infos[info_i];

        if (info.geometryCount == 0) {
            continue;
        } else if (info.type == VK_ACCELERATION_STRUCTURE_TYPE_OPACITY_MICROMAP_KHR) {
            continue;  // TODO - support?
        }

        auto dst_as_state = gpuav.Get<vvl::AccelerationStructureKHR>(info.dstAccelerationStructure);
        if (!dst_as_state) {
            gpuav.InternalError(info.dstAccelerationStructure, loc,
                                "gpuav::valcmd::BLAS(): Unrecognized destination acceleration structure.");
            return;
        }

        AccelerationStructureKHRSubState& dst_as_gpuav_state = SubState(*dst_as_state);
        AccelerationStructureKHRSubState::LockedBuildStateGpuBuffers dst_as_gpu_buffers =
            dst_as_gpuav_state.AllocateBuildStateGpuBuffer(info, pp_build_ranges_infos[info_i]);

        vko::BufferRange as_geometries_cb_gpu_buffer = cb_state.gpu_resources_manager.GetHostCoherentBufferRange(
            2 * sizeof(uint32_t) + info.geometryCount * sizeof(shader::AccelerationStructureGeometryGPU));
        ASSERT_AND_CONTINUE(as_geometries_cb_gpu_buffer.Valid());
        as_geometries_cb_gpu_buffer.Clear();
        ((uint32_t*)as_geometries_cb_gpu_buffer.mapped_ptr)[0] = info.geometryCount;

        for (uint32_t geom_i = 0; geom_i < info.geometryCount; ++geom_i) {
            const VkAccelerationStructureGeometryKHR& geom_data = rt::GetGeometry(info, geom_i);
            const VkAccelerationStructureBuildRangeInfoKHR& build_range_info = pp_build_ranges_infos[info_i][geom_i];

            // Record GPU validation
            // ---
            ErrorInfo& error_info = error_infos.emplace_back();
            error_info.info = info;
            error_info.info_i = info_i;
            error_info.geom_i = geom_i;
            error_info.geom_type = geom_data.geometryType;
            error_info.geom = geom_data.geometry;
            error_info.build_range_info = build_range_info;
            const uint32_t error_info_i = uint32_t(error_infos.size() - 1);

            const VkDeviceAddress as_geometry_gpu = GetAccelerationStructureGeometryGPU(
                gpuav, cb_state, as_geometries_cb_gpu_buffer, dst_as_gpuav_state, dst_as_gpu_buffers.buffers, info, geom_data,
                geom_i, build_range_info, error_info_i);
            if (as_geometry_gpu == 0) {
                continue;
            }

            ASSERT_AND_RETURN(blas_pipeline.BindComputePipeline(gpuav, cb_state));

            BLASValidationShader blas_shader_resources{};
            blas_shader_resources.push_constants.as_geometry_gpu = (shader::AccelerationStructureGeometryGPU*)as_geometry_gpu;
            blas_shader_resources.push_constants.last_build_as_geometries_gpu =
                (shader::AccelerationStructureGeometriesGPU**)dst_as_gpuav_state.last_build_cmd_ptr.device_address;

            if (geom_data.geometryType == VK_GEOMETRY_TYPE_TRIANGLES_KHR) {
                // Which per triangle check applies to this geometry, if any.
                // Kept free of recording so the policy can be read on its own.
                const auto get_triangles_validation_mode = [&]() -> std::optional<uint32_t> {
                    if (info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR) {
                        if (geom_data.geometry.triangles.indexType == VK_INDEX_TYPE_NONE_KHR) {
                            return std::nullopt;
                        }
                        return shader::kBLASValidationMode_triangles_indices;
                    }
                    if (info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR) {
                        if (!gpuav.gpuav_settings.ray_tracing_buffers_consistency ||
                            !(info.flags & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR) ||
                            geom_data.geometry.triangles.vertexFormat != VK_FORMAT_R32G32B32_SFLOAT) {
                            return std::nullopt;
                        }
                        return shader::kBLASValidationMode_active_triangles;
                    }
                    return std::nullopt;
                };

                if (const std::optional<uint32_t> triangles_validation_mode = get_triangles_validation_mode();
                    triangles_validation_mode.has_value()) {
                    blas_shader_resources.push_constants.validation_mode = *triangles_validation_mode;

                    ASSERT_AND_RETURN(blas_pipeline.BindShaderResources(
                        gpuav, cb_state, blas_shader_resources,
                        valpipe::ErrorLogging{cb_state.compute_index, cb_state.GetErrorLoggerIndex()}));

                    const uint32_t wg_count_x =
                        GetDispatchWorkGroupCount(3 * build_range_info.primitiveCount, shader::blas_validation_shader_wg_x);
                    DispatchCmdDispatch(cb_state.VkHandle(), wg_count_x, 1, 1);
                }

                if (geom_data.geometry.triangles.transformData.deviceAddress != 0) {
                    blas_shader_resources.push_constants.validation_mode = shader::kBLASValidationMode_transform_matrix;
                    ASSERT_AND_RETURN(blas_pipeline.BindShaderResources(
                        gpuav, cb_state, blas_shader_resources,
                        valpipe::ErrorLogging{cb_state.compute_index, cb_state.GetErrorLoggerIndex()}));

                    DispatchCmdDispatch(cb_state.VkHandle(), 1, 1, 1);
                }
            } else if (geom_data.geometryType == VK_GEOMETRY_TYPE_AABBS_KHR) {
                blas_shader_resources.push_constants.validation_mode = shader::kBLASValidationMode_aabbs;
                if (!gpuav.gpuav_settings.ray_tracing_buffers_consistency ||
                    info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR ||
                    !(info.flags & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR)) {
                    blas_shader_resources.push_constants.last_build_as_geometries_gpu = nullptr;
                }
                ASSERT_AND_RETURN(blas_pipeline.BindShaderResources(
                    gpuav, cb_state, blas_shader_resources,
                    valpipe::ErrorLogging{cb_state.compute_index, cb_state.GetErrorLoggerIndex()}));

                const uint32_t wg_count_x =
                    GetDispatchWorkGroupCount(build_range_info.primitiveCount, shader::blas_validation_shader_wg_x);
                DispatchCmdDispatch(cb_state.VkHandle(), wg_count_x, 1, 1);
            }

            if (gpuav.gpuav_settings.ray_tracing_buffers_consistency &&
                (info.flags & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR) &&
                info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR && dst_as_gpu_buffers.buffers.build_cmd_copy.Valid() &&
                geom_data.geometryType == VK_GEOMETRY_TYPE_TRIANGLES_KHR &&
                geom_data.geometry.triangles.indexType != VK_INDEX_TYPE_NONE_KHR) {
                MemcmpShader memcmp_shader_resources;
                memcmp_shader_resources.push_constants.update_time_indices =
                    geom_data.geometry.triangles.indexData.deviceAddress + build_range_info.primitiveOffset;
                memcmp_shader_resources.push_constants.last_build_as_geometries_gpu =
                    (shader::AccelerationStructureGeometriesGPU**)dst_as_gpuav_state.last_build_cmd_ptr.device_address;

                const VkDeviceSize index_buffer_byte_size =
                    VkDeviceSize(3) * build_range_info.primitiveCount * IndexTypeByteSize(geom_data.geometry.triangles.indexType);
                memcmp_shader_resources.push_constants.uvec4_count = uint32_t(index_buffer_byte_size / (4 * sizeof(uint32_t)));
                uint32_t index_buffer_bytes_leftover =
                    uint32_t(index_buffer_byte_size - (memcmp_shader_resources.push_constants.uvec4_count * 4 * sizeof(uint32_t)));
                memcmp_shader_resources.push_constants.u32_count = index_buffer_bytes_leftover / sizeof(uint32_t);
                index_buffer_bytes_leftover -= memcmp_shader_resources.push_constants.u32_count * sizeof(uint32_t);
                memcmp_shader_resources.push_constants.u16_count = index_buffer_bytes_leftover / sizeof(uint16_t);
                index_buffer_bytes_leftover -= memcmp_shader_resources.push_constants.u16_count * sizeof(uint16_t);
                (void)index_buffer_bytes_leftover;
                assert(index_buffer_bytes_leftover == 0);

                memcmp_shader_resources.push_constants.geometry_i = geom_i;
                memcmp_shader_resources.push_constants.error_info_i = error_info_i;

                ASSERT_AND_RETURN(memcmp_pipeline->BindComputePipeline(gpuav, cb_state));
                ASSERT_AND_RETURN(memcmp_pipeline->BindShaderResources(
                    gpuav, cb_state, memcmp_shader_resources,
                    valpipe::ErrorLogging{cb_state.compute_index, cb_state.GetErrorLoggerIndex()}));

                const uint32_t shader_threads_count = memcmp_shader_resources.push_constants.uvec4_count +
                                                      memcmp_shader_resources.push_constants.u32_count +
                                                      memcmp_shader_resources.push_constants.u16_count;
                const uint32_t wg_count_x = GetDispatchWorkGroupCount(shader_threads_count, MEM_SHADER_WG_SIZE_X);
                DispatchCmdDispatch(cb_state.VkHandle(), wg_count_x, 1, 1);
            }
        }

        VkMemoryBarrier mem_barrier = vku::InitStructHelper();
        mem_barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        mem_barrier.dstAccessMask = VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;

        DispatchCmdPipelineBarrier(cb_state.VkHandle(), VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                   VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0,
                                   1, &mem_barrier, 0, nullptr, 0, nullptr);

        // Record GPU AS state updates commands
        // ---

        if (gpuav.gpuav_settings.ray_tracing_buffers_consistency) {
            const VkDeviceSize as_geometries_buffer_size =
                2 * sizeof(uint32_t) + info.geometryCount * sizeof(shader::AccelerationStructureGeometryGPU);
            if (info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR) {
                const vko::BufferRange& as_geometries_dst_as_buffer_range = dst_as_gpu_buffers.buffers.build_cmd_copy;
                ASSERT_AND_CONTINUE(as_geometries_cb_gpu_buffer.byte_size >= as_geometries_buffer_size);
                ASSERT_AND_CONTINUE(as_geometries_dst_as_buffer_range.Valid() &&
                                    as_geometries_dst_as_buffer_range.byte_size >= as_geometries_buffer_size);

                // Deferred so that the copy is recorded *after* the build command it snapshots.
                cb_state.on_post_call_record_cmd_build_as_functions.emplace_back(
                    [as_geometries_cb_buffer = as_geometries_cb_gpu_buffer.buffer,
                     as_geometries_cb_buffer_offset = as_geometries_cb_gpu_buffer.byte_offset,
                     as_geometries_dst_as_buffer = as_geometries_dst_as_buffer_range.buffer,
                     as_geometries_dst_as_buffer_offset = as_geometries_dst_as_buffer_range.byte_offset, as_geometries_buffer_size,

                     dst_as_last_build_cmd_ptr_buffer = dst_as_gpuav_state.last_build_cmd_ptr.buffer,
                     dst_as_last_build_cmd_ptr_offset = dst_as_gpuav_state.last_build_cmd_ptr.byte_offset,
                     as_geometries_dst_as_buffer_address = as_geometries_dst_as_buffer_range.device_address

                ](Validator&, CommandBufferSubState& cb) {
                        VkMemoryBarrier barrier = vku::InitStructHelper();
                        barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
                        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                        DispatchCmdPipelineBarrier(cb.VkHandle(), VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                                   VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);

                        VkBufferCopy region{};
                        region.srcOffset = as_geometries_cb_buffer_offset;
                        region.dstOffset = as_geometries_dst_as_buffer_offset;
                        region.size = as_geometries_buffer_size;
                        DispatchCmdCopyBuffer(cb.VkHandle(), as_geometries_cb_buffer, as_geometries_dst_as_buffer, 1, &region);

                        DispatchCmdUpdateBuffer(cb.VkHandle(), dst_as_last_build_cmd_ptr_buffer, dst_as_last_build_cmd_ptr_offset,
                                                sizeof(VkDeviceAddress), &as_geometries_dst_as_buffer_address);

                        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                        DispatchCmdPipelineBarrier(cb.VkHandle(), VK_PIPELINE_STAGE_TRANSFER_BIT,
                                                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
                    });
            }
        }
    }

    CommandBufferSubState::ErrorLoggerFunc error_logger = [&gpuav, error_infos = std::move(error_infos)](
                                                              const CommandBufferSubState::ErrorLoggerContext& context) {
        bool skip = false;
        using namespace shader;

        if (GetErrorGroup(context.error_record) != kErrorGroup_GpuPreBuildAccelerationStructures) {
            return skip;
        }

        const uint32_t error_info_i = context.error_record[kValCmd_ErrorPayloadDword_0];
        const uint32_t gid = context.error_record[kValCmd_ErrorPayloadDword_1];

        assert(error_info_i < error_infos.size());
        const ErrorInfo& error_info = error_infos[error_info_i];

        // Log error
        // ---
        const uint32_t error_sub_code = GetSubError(context.error_record);
        switch (error_sub_code) {
            case kErrorSubCode_PreBuildAccelerationStructures_MaxFetchedIndex: {
                const uint32_t index = context.error_record[kValCmd_ErrorPayloadDword_2];
                const uint32_t index_type_byte_size = IndexTypeByteSize(error_info.geom.triangles.indexType);

                skip |= gpuav.LogGpuError(
                    context.gpu_error, "VUID-VkAccelerationStructureBuildRangeInfoKHR-maxVertex-10774", context.objlist,
                    context.loc_with_debug_region,
                    "Index out of bounds.\n"
                    "Index (%" PRIu32 ") + firstVertex (%" PRIu32 ") = %" PRIu32
                    " but VkAccelerationStructureGeometryTrianglesDataKHR::maxVertex is only %" PRIu32
                    ".\n"
                    "Index buffer starts at VkDeviceAddress indexData (0x%" PRIx64 ") + primitiveOffset (%" PRIu32 ") = 0x%" PRIx64
                    "\n"
                    "Given index type of %s, and that starting address, that's IndexBuffer[%" PRIu32
                    "] (VkDeviceAddress: 0x%" PRIx64
                    ")\n\n"

                    "Corresponding BLAS build command info:\n"
                    "VkAccelerationStructureBuildGeometryInfoKHR[%" PRIu32 "]::VkAccelerationStructureGeometryKHR[%" PRIu32
                    "]::VkAccelerationStructureGeometryTrianglesDataKHR was:\n%s\n"

                    "VkAccelerationStructureBuildRangeInfoKHR[%" PRIu32 "][%" PRIu32 "] was:\n%s\n",

                    index, error_info.build_range_info.firstVertex, index + error_info.build_range_info.firstVertex,
                    error_info.geom.triangles.maxVertex, error_info.geom.triangles.indexData.deviceAddress,
                    error_info.build_range_info.primitiveOffset,
                    error_info.geom.triangles.indexData.deviceAddress + error_info.build_range_info.primitiveOffset,
                    string_VkIndexType(error_info.geom.triangles.indexType), gid,
                    error_info.geom.triangles.indexData.deviceAddress + error_info.build_range_info.primitiveOffset +
                        gid * index_type_byte_size,

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryTrianglesDataKHR(*gpuav.device_state, error_info.geom.triangles).c_str(),
                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureBuildRangeInfoKHR(error_info.build_range_info).c_str());
                break;
            }

            case kErrorSubCode_PreBuildAccelerationStructures_MinMaxAabb_X:
            case kErrorSubCode_PreBuildAccelerationStructures_MinMaxAabb_Y:
            case kErrorSubCode_PreBuildAccelerationStructures_MinMaxAabb_Z: {
                // Should use std::bit_cast but requires c++20
                const float min = *(float*)(context.error_record + kValCmd_ErrorPayloadDword_2);
                const float max = *(float*)(context.error_record + kValCmd_ErrorPayloadDword_3);
                vvl::Field min_field{};
                vvl::Field max_field{};
                const char* vuid = "";
                switch (error_sub_code) {
                    case kErrorSubCode_PreBuildAccelerationStructures_MinMaxAabb_X:
                        min_field = vvl::Field::minX;
                        max_field = vvl::Field::maxX;
                        vuid = "VUID-VkAabbPositionsKHR-minX-03546";
                        break;
                    case kErrorSubCode_PreBuildAccelerationStructures_MinMaxAabb_Y:
                        min_field = vvl::Field::minY;
                        max_field = vvl::Field::maxY;
                        vuid = "VUID-VkAabbPositionsKHR-minY-03547";
                        break;
                    case kErrorSubCode_PreBuildAccelerationStructures_MinMaxAabb_Z:
                        min_field = vvl::Field::minZ;
                        max_field = vvl::Field::maxZ;
                        vuid = "VUID-VkAabbPositionsKHR-minZ-03548";
                        break;
                    default:
                        break;
                }
                skip |= gpuav.LogGpuError(
                    context.gpu_error, vuid, context.objlist, context.loc_with_debug_region,
                    "Ill formed AABB at primitive index %" PRIu32
                    ".\n"
                    "%s (%f) > %s (%f)\n"
                    "AABB was found at VkDeviceAddress aabbs.data (0x%" PRIx64 ") + primitiveOffset (%" PRIu32
                    ") + primitive index (%" PRIu32 ") * stride (%" PRIu64 ") = 0x%" PRIx64
                    "\n"

                    "Corresponding BLAS build command info:\n"
                    "VkAccelerationStructureBuildGeometryInfoKHR[%" PRIu32 "]::VkAccelerationStructureGeometryKHR[%" PRIu32
                    "]::VkAccelerationStructureGeometryAabbsDataKHR was:\n%s\n"

                    "VkAccelerationStructureBuildRangeInfoKHR[%" PRIu32 "][%" PRIu32 "] was:\n%s\n",

                    gid, vvl::String(min_field), min, vvl::String(max_field), max, error_info.geom.aabbs.data.deviceAddress,
                    error_info.build_range_info.primitiveOffset, gid, error_info.geom.aabbs.stride,
                    error_info.geom.aabbs.data.deviceAddress + error_info.build_range_info.primitiveOffset +
                        gid * error_info.geom.aabbs.stride,

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryAabbsDataKHR(*gpuav.device_state, error_info.geom.aabbs).c_str(),

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureBuildRangeInfoKHR(error_info.build_range_info).c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_Transform: {
                skip |= gpuav.LogGpuError(
                    context.gpu_error, "VUID-VkTransformMatrixKHR-matrix-03799", context.objlist, context.loc_with_debug_region,
                    "Transform matrix's first three columns do not define an invertible 3x3 matrix.\n"
                    "Corresponding BLAS build command info:\n"
                    "VkAccelerationStructureBuildGeometryInfoKHR[%" PRIu32 "]::VkAccelerationStructureGeometryKHR[%" PRIu32
                    "]::VkAccelerationStructureGeometryTrianglesDataKHR was:\n%s\n"

                    "VkAccelerationStructureBuildRangeInfoKHR[%" PRIu32 "][%" PRIu32 "] was:\n%s\n",

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryTrianglesDataKHR(*gpuav.device_state, error_info.geom.triangles).c_str(),
                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureBuildRangeInfoKHR(error_info.build_range_info).c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_IndexBufferUpdated: {
                const uint32_t u32_diff_byte_offset = context.error_record[kValCmd_ErrorPayloadDword_1];
                const uint32_t update_time_index_dword = context.error_record[kValCmd_ErrorPayloadDword_2];
                const uint32_t build_time_index_dword = context.error_record[kValCmd_ErrorPayloadDword_3];

                // Get first differing byte in differing indices dwords
                uint32_t diff_byte_i = 0;
                for (; diff_byte_i < 4; ++diff_byte_i) {
                    const uint32_t update_time_byte_i = (update_time_index_dword >> (8u * diff_byte_i)) & 0xff;
                    const uint32_t build_time_byte_i = (build_time_index_dword >> (8u * diff_byte_i)) & 0xff;
                    if (update_time_byte_i != build_time_byte_i) {
                        break;
                    }
                }

                // Now based on index type, get:
                // - Position in index buffer
                // - Corresponding VkDeviceAddress
                // - Build time index value
                // - Update time index value
                uint32_t index_buffer_pos = 0;
                VkDeviceAddress index_address = 0;
                uint32_t update_time_index = 0;
                uint32_t build_time_index = 0;
                switch (error_info.geom.triangles.indexType) {
                    case VK_INDEX_TYPE_UINT16: {
                        index_buffer_pos = u32_diff_byte_offset / sizeof(uint16_t) + (diff_byte_i / sizeof(uint16_t));
                        index_address = error_info.geom.triangles.indexData.deviceAddress +
                                        error_info.build_range_info.primitiveOffset + u32_diff_byte_offset +
                                        diff_byte_i / sizeof(uint16_t);
                        update_time_index =
                            (update_time_index_dword >> ((diff_byte_i / sizeof(uint16_t)) * 8 * sizeof(uint16_t))) & 0xffff;
                        build_time_index =
                            (build_time_index_dword >> ((diff_byte_i / sizeof(uint16_t)) * 8 * sizeof(uint16_t))) & 0xffff;
                        break;
                    }
                    case VK_INDEX_TYPE_UINT32: {
                        index_buffer_pos = u32_diff_byte_offset / sizeof(uint32_t);
                        index_address = error_info.geom.triangles.indexData.deviceAddress +
                                        error_info.build_range_info.primitiveOffset + u32_diff_byte_offset;
                        update_time_index = update_time_index_dword;
                        build_time_index = build_time_index_dword;
                        break;
                    }
                    default:
                        break;
                }

                skip |= gpuav.LogGpuError(
                    context.gpu_error, "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03768", context.objlist,
                    context.loc_with_debug_region,
                    "Index buffer value(s) updated between acceleration structure build and update.\n"
                    "Index type is %s. At offset %" PRIu32 " index supplied at acceleration structure build time was %" PRIu32
                    ", but at update time index at same offset is %" PRIu32 " (found at VkDeviceAddress: 0x%" PRIx64
                    ").\n"
                    "Updated index buffer starts at VkDeviceAddress indexData (0x%" PRIx64 ") + primitiveOffset (%" PRIu32
                    ") = 0x%" PRIx64
                    ".\n\n"

                    "Corresponding BLAS build command info:\n"
                    "VkAccelerationStructureBuildGeometryInfoKHR[%" PRIu32
                    "] was:\n%s\n"

                    "VkAccelerationStructureBuildGeometryInfoKHR[%" PRIu32 "]::VkAccelerationStructureGeometryKHR[%" PRIu32
                    "]::VkAccelerationStructureGeometryTrianglesDataKHR was:\n%s\n"

                    "VkAccelerationStructureBuildRangeInfoKHR[%" PRIu32 "][%" PRIu32 "] was:\n%s\n",

                    string_VkIndexType(error_info.geom.triangles.indexType), index_buffer_pos, build_time_index, update_time_index,
                    index_address, error_info.geom.triangles.indexData.deviceAddress, error_info.build_range_info.primitiveOffset,
                    error_info.geom.triangles.indexData.deviceAddress + error_info.build_range_info.primitiveOffset,

                    error_info.info_i, string_VkAccelerationStructureBuildGeometryInfoKHR(gpuav, error_info.info).c_str(),

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryTrianglesDataKHR(*gpuav.device_state, error_info.geom.triangles).c_str(),

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureBuildRangeInfoKHR(error_info.build_range_info).c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_VertexBufferActiveStatusUpdated: {
                const uint32_t index = context.error_record[kValCmd_ErrorPayloadDword_2];
                const uint32_t is_build_time_vertex_nan = context.error_record[kValCmd_ErrorPayloadDword_3];

                const char* vuid = is_build_time_vertex_nan ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03663"
                                                            : "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03664";
                const char* error_type = is_build_time_vertex_nan ? "inactive to active" : "active to inactive";
                skip |= gpuav.LogGpuError(
                    context.gpu_error, vuid, context.objlist, context.loc_with_debug_region,
                    "Primitive status changed from %s between acceleration structure build and update. In terms of vertices of "
                    "format %s strided by %" PRIu64 " bytes, primitive was found at index %" PRIu32
                    " in vertex buffer. "
                    "Corresponding vertex buffer address is 0x%" PRIx64
                    ".\n\n"

                    "Corresponding BLAS build command info:\n"
                    "VkAccelerationStructureBuildGeometryInfoKHR[%" PRIu32
                    "] was:\n%s\n"

                    "VkAccelerationStructureBuildGeometryInfoKHR[%" PRIu32 "]::VkAccelerationStructureGeometryKHR[%" PRIu32
                    "]::VkAccelerationStructureGeometryTrianglesDataKHR was:\n%s\n"

                    "VkAccelerationStructureBuildRangeInfoKHR[%" PRIu32 "][%" PRIu32 "] was:\n%s\n",

                    error_type, string_VkFormat(error_info.geom.triangles.vertexFormat), error_info.geom.triangles.vertexStride,
                    index, error_info.geom.triangles.vertexData.deviceAddress + index * error_info.geom.triangles.vertexStride,

                    error_info.info_i, string_VkAccelerationStructureBuildGeometryInfoKHR(gpuav, error_info.info).c_str(),

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryTrianglesDataKHR(*gpuav.device_state, error_info.geom.triangles).c_str(),

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureBuildRangeInfoKHR(error_info.build_range_info).c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_AabbBufferActiveStatusUpdated: {
                const uint32_t is_build_time_aabb_nan = context.error_record[kValCmd_ErrorPayloadDword_2];

                const char* vuid = is_build_time_aabb_nan ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03663"
                                                          : "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03664";
                const char* error_type = is_build_time_aabb_nan ? "inactive to active" : "active to inactive";
                skip |= gpuav.LogGpuError(
                    context.gpu_error, vuid, context.objlist, context.loc_with_debug_region,
                    "Primitive status changed from %s between acceleration structure build and update. AABB primitive at index "
                    "%" PRIu32 " strided by %" PRIu64 " bytes was found at VkDeviceAddress aabbs.data (0x%" PRIx64
                    ") + primitiveOffset (%" PRIu32 ") + primitive index (%" PRIu32 ") * stride (%" PRIu64 ") = 0x%" PRIx64
                    ".\n\n"

                    "Corresponding BLAS build command info:\n"
                    "VkAccelerationStructureBuildGeometryInfoKHR[%" PRIu32 "]::VkAccelerationStructureGeometryKHR[%" PRIu32
                    "]::VkAccelerationStructureGeometryAabbsDataKHR was:\n%s\n"

                    "VkAccelerationStructureBuildRangeInfoKHR[%" PRIu32 "][%" PRIu32 "] was:\n%s\n",

                    error_type, gid, error_info.geom.aabbs.stride, error_info.geom.aabbs.data.deviceAddress,
                    error_info.build_range_info.primitiveOffset, gid, error_info.geom.aabbs.stride,
                    error_info.geom.aabbs.data.deviceAddress + error_info.build_range_info.primitiveOffset +
                        gid * error_info.geom.aabbs.stride,

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryAabbsDataKHR(*gpuav.device_state, error_info.geom.aabbs).c_str(),

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureBuildRangeInfoKHR(error_info.build_range_info).c_str());
                break;
            }
            default:
                break;
        }

        return skip;
    };

    cb_state.AddCommandErrorLogger(loc, &last_bound, std::move(error_logger));
}

}  // namespace valcmd
}  // namespace gpuav
