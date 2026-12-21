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
#include <variant>
#include "gpuav/core/gpuav.h"
#include "gpuav/core/gpuav_validation_pipeline.h"
#include "gpuav/shaders/setup/acceleration_structure_gpu_state_update.h"
#include "gpuav/shaders/validation_cmd/copy_geometry_x_components.h"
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

        if (shader::GetErrorGroup(context.error_record) != kErrorGroup_GpuPreTraceRays) {
            return skip;
        }

        const uint32_t error_sub_code = shader::GetSubError(context.error_record);
        switch (error_sub_code) {
            case kErrorSubCode_PreTraceRays_LimitWidth: {
                const uint32_t width = context.error_record->payload[0];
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
                const uint32_t height = context.error_record->payload[0];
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
                const uint32_t depth = context.error_record->payload[0];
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
                const VkExtent3D trace_rays_extent = {context.error_record->payload[0], context.error_record->payload[1],
                                                      context.error_record->payload[2]};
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
            auto vertex_buffer_ptr = vertex_buffer.Ptr<float>();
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
            auto transform_buffer_ptr = transform_buffer.Ptr<VkTransformMatrixKHR>();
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

    vko::BufferRange<shader::TrackedAccelerationStructures> tracked_accel_structs_buffer =
        cb_state.gpu_resources_manager.GetBufferRange<shader::TrackedAccelerationStructures>(vko::BufferCacheType::DeviceLocal);

    cb_state.on_pre_cb_submission_functions.emplace_back(
        [tracked_accel_structs_buffer](Validator& gpuav, CommandBufferSubState& cb, VkCommandBuffer per_submission_cb,
                                       gpuav::QueueSubmission& queue_submission, gpuav::CommandBufferSubmitInfo& cb_submit_info) {
            VVL_ZoneScopedN("validate_as_builds_pre_submit");

            ReadLockGuard lock(gpuav.device_state->as_with_addresses.array_mutex);

            // valid AS addresses buffer
            vko::BufferRange<shader::AccelerationStructureAddressArray> as_addresses_buffer =
                queue_submission.resources_manager->GetArrayBufferRange<shader::AccelerationStructureAddressArray>(
                    vko::BufferCacheType::HostCoherent, gpuav.device_state->as_with_addresses.array.size());

            as_addresses_buffer.mapped_ptr->count = (uint32_t)gpuav.device_state->as_with_addresses.array.size();

            // valid AS CPU submit state buffer
            vko::BufferRange<vko::Array<shader::AccelerationStructureCpuState>> as_cpu_buffer =
                queue_submission.resources_manager->GetArrayBufferRange<vko::Array<shader::AccelerationStructureCpuState>>(
                    vko::BufferCacheType::HostCached, gpuav.device_state->as_with_addresses.array.size());

            // valid AS GPU state
            vko::BufferRange<vko::Array<vko::GpuPointer<shader::AccelerationStructureGpuState>>> as_gpu_state_buffer =
                queue_submission.resources_manager
                    ->GetArrayBufferRange<vko::Array<vko::GpuPointer<shader::AccelerationStructureGpuState>>>(
                        vko::BufferCacheType::HostCached, gpuav.device_state->as_with_addresses.array.size());

            // valid AS buffer address ranges buffer
            vko::BufferRange<vko::Array<shader::Range>> as_buffer_addr_ranges_buffer =
                queue_submission.resources_manager->GetArrayBufferRange<vko::Array<shader::Range>>(
                    vko::BufferCacheType::HostCoherent, gpuav.device_state->as_with_addresses.array.size());

            uint32_t written_count = 0;
            for (const vvl::AccelerationStructureKHR* as : gpuav.device_state->as_with_addresses.array) {
                as_addresses_buffer.mapped_ptr->array()[written_count] = as->GetAccelerationStructureAddress();

                uint32_t cpu_submit_state = 0;
                const auto as_buf = as->GetFirstValidBuffer(*gpuav.device_state);
                const bool is_buffer_alive = as_buf && !as_buf.state->Destroyed();
                const bool is_buffer_bound_to_memory = is_buffer_alive && as_buf.state->IsMemoryBound();
                cpu_submit_state |= SET_BUILD_AS_CPU_SUBMIT_STATE_BUFFER_STATUS(is_buffer_alive);
                cpu_submit_state |= SET_BUILD_AS_CPU_SUBMIT_STATE_AS_TYPE(as->GetType());
                cpu_submit_state |= SET_BUILD_AS_CPU_SUBMIT_STATE_BUFFER_MEMORY_STATUS(is_buffer_bound_to_memory);
                as_cpu_buffer.mapped_ptr[written_count].encoded = cpu_submit_state;

                const AccelerationStructureKHRSubState& as_gpuav_state = SubState(*as);
                as_gpu_state_buffer.mapped_ptr[written_count] = as_gpuav_state.gpu_state.DeviceAddress();

                const vvl::range<VkDeviceAddress> as_buffer_addr_range = as->GetVvlEffectiveDeviceAddressRange();
                as_buffer_addr_ranges_buffer.mapped_ptr[written_count].begin = as_buffer_addr_range.begin;
                as_buffer_addr_ranges_buffer.mapped_ptr[written_count].end = as_buffer_addr_range.end;

                ++written_count;
            }

            // Host cached memory is not guaranteed to be host coherent, flush so the GPU sees the writes above
            queue_submission.resources_manager->FlushAllocation(as_cpu_buffer);
            queue_submission.resources_manager->FlushAllocation(as_gpu_state_buffer);

            // Fill a GPU buffer with a pointer to the AS metadata
            vko::BufferRange<shader::TrackedAccelerationStructures> submit_time_tracked_accel_structs_buffer =
                queue_submission.resources_manager->GetBufferRange<shader::TrackedAccelerationStructures>(
                    vko::BufferCacheType::HostCoherent);

            submit_time_tracked_accel_structs_buffer.mapped_ptr->addresses_ptr = as_addresses_buffer.DeviceAddress();
            submit_time_tracked_accel_structs_buffer.mapped_ptr->buffer_ranges_ptr = as_buffer_addr_ranges_buffer.DeviceAddress();
            submit_time_tracked_accel_structs_buffer.mapped_ptr->cpu_state_ptr = as_cpu_buffer.DeviceAddress();
            submit_time_tracked_accel_structs_buffer.mapped_ptr->gpu_state_ptr = as_gpu_state_buffer.DeviceAddress();

            vko::CmdSynchronizedCopyBufferRange(per_submission_cb, tracked_accel_structs_buffer,
                                                submit_time_tracked_accel_structs_buffer);
        });

    // Setup Validation pipeline
    // ---
    {
        DummyBLAS& dummy_blas = gpuav.shared_resources_cache.GetOrCreate<DummyBLAS>(gpuav, cb_state);

        // Fill a buffer with BLAS built in this cmd
        vko::BufferRange<vko::Array<shader::Range>> blas_built_in_cmd_buffer;
        if (!blas_built_in_cmd_array.empty()) {
            blas_built_in_cmd_buffer = cb_state.gpu_resources_manager.GetArrayBufferRange<vko::Array<shader::Range>>(
                vko::BufferCacheType::HostCached, blas_built_in_cmd_array.size());
            for (const auto [i, blas_built_in_cmd] : vvl::enumerate(blas_built_in_cmd_array)) {
                const vvl::range<VkDeviceAddress> blas_built_in_cmd_buffer_addr_range =
                    blas_built_in_cmd.blas->GetVvlEffectiveDeviceAddressRange();
                blas_built_in_cmd_buffer.mapped_ptr[i].begin = blas_built_in_cmd_buffer_addr_range.begin;
                blas_built_in_cmd_buffer.mapped_ptr[i].end = blas_built_in_cmd_buffer_addr_range.end;
            }
            // Host cached memory is not guaranteed to be host coherent, flush so the GPU sees the writes above
            cb_state.gpu_resources_manager.FlushAllocation(blas_built_in_cmd_buffer);
        }

        BuildAccelerationStructuresValidationShader shader_resources;
        shader_resources.push_constants.tracked_accel_structs_ptr = tracked_accel_structs_buffer.DeviceAddress();
        shader_resources.push_constants.valid_dummy_blas_addr = dummy_blas.blas_address;
        shader_resources.push_constants.blas_built_in_cmd_array_ptr = blas_built_in_cmd_buffer.DeviceAddress();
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
                    vko::GpuPointer<shader::VkAccelerationStructureInstance>{tlas_builds[tlas_build_i].blas_array_start_addr};
                shader_resources.push_constants.blas_ptr_array_start_addr = {};
            } else {
                shader_resources.push_constants.blas_ptr_array_start_addr =
                    vko::GpuPointer<vko::GpuPointer<shader::VkAccelerationStructureInstance>>{
                        tlas_builds[tlas_build_i].blas_array_start_addr};
                shader_resources.push_constants.blas_array_start_addr = {};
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

        if (shader::GetErrorGroup(context.error_record) != kErrorGroup_GpuPreBuildAccelerationStructures) {
            return skip;
        }

        const uint64_t referenced_blas_addr = shader::GetUint64(&context.error_record->payload[0]);
        const uint32_t tlas_build_i = context.error_record->payload[2];
        const uint32_t as_instance_i = context.error_record->payload[3];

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
        const uint32_t error_sub_code = shader::GetSubError(context.error_record);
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
                const uint32_t other_blas_i = context.error_record->payload[4];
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
    static constexpr uint32_t kWorkGroupSizeX = shader::blas_validation_shader_wg_x;
    static constexpr bool kErrorLogging = true;

    shader::BLASValidationShaderPushData push_constants{};

    static std::vector<VkDescriptorSetLayoutBinding> GetDescriptorSetLayoutBindings() { return {}; }

    std::vector<VkWriteDescriptorSet> GetDescriptorWrites() const { return {}; }
};

struct MemcmpShader {
    static size_t GetSpirvSize() { return validation_cmd_memcmp_slang_size * sizeof(uint32_t); }
    static const uint32_t* GetSpirv() { return validation_cmd_memcmp_slang; }
    static constexpr uint32_t kWorkGroupSizeX = MEM_SHADER_WG_SIZE_X;
    static constexpr bool kErrorLogging = true;

    shader::MemcmpShaderPushData push_constants{};

    static std::vector<VkDescriptorSetLayoutBinding> GetDescriptorSetLayoutBindings() { return {}; }
    std::vector<VkWriteDescriptorSet> GetDescriptorWrites() const { return {}; }
};

struct MemcpyShader {
    static size_t GetSpirvSize() { return validation_cmd_memcpy_slang_size * sizeof(uint32_t); }
    static const uint32_t* GetSpirv() { return validation_cmd_memcpy_slang; }
    static constexpr uint32_t kWorkGroupSizeX = MEM_SHADER_WG_SIZE_X;
    static constexpr bool kErrorLogging = false;

    shader::MemcpyShaderPushData push_constants{};

    static std::vector<VkDescriptorSetLayoutBinding> GetDescriptorSetLayoutBindings() { return {}; }
    std::vector<VkWriteDescriptorSet> GetDescriptorWrites() const { return {}; }
};

struct CopyGeometryXComponentsShader {
    static size_t GetSpirvSize() { return validation_cmd_copy_geometry_x_components_slang_size * sizeof(uint32_t); }
    static const uint32_t* GetSpirv() { return validation_cmd_copy_geometry_x_components_slang; }
    static constexpr uint32_t kWorkGroupSizeX = COPY_GEOMETRY_X_COMPONENTS_SHADER_WG_SIZE_X;
    static constexpr bool kErrorLogging = false;

    shader::CopyGeometryXComponentsShaderPushData push_constants{};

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

static VkDeviceSize XComponentsReadByteSize(uint32_t count, VkDeviceSize stride) {
    if (count == 0) {
        return 0;
    }
    return VkDeviceSize(count - 1) * stride + sizeof(float);
}

template <typename MemShaderPushData>
static uint32_t SetMemShaderThreadsCount(MemShaderPushData& push_constants, VkDeviceSize byte_size) {
    assert(byte_size % sizeof(uint16_t) == 0);  // Indices cannot be uint8, so no bytes should be left
    push_constants.uvec4_count = uint32_t(byte_size / (4 * sizeof(uint32_t)));
    push_constants.u32_count = uint32_t(byte_size % (4 * sizeof(uint32_t)) / sizeof(uint32_t));
    push_constants.u16_count = uint32_t(byte_size % sizeof(uint32_t) / sizeof(uint16_t));
    return push_constants.uvec4_count + push_constants.u32_count + push_constants.u16_count;
}

struct BLASValidationPass {
    std::variant<MemcpyShader, CopyGeometryXComponentsShader, BLASValidationShader, MemcmpShader> shader_resources;
    uint32_t threads_count = 0;
};

template <typename Shader>
static valpipe::ComputePipeline<Shader>& GetBLASValidationPipeline(Validator& gpuav, const Location& loc,
                                                                   VkDescriptorSetLayout error_logging_desc_set_layout) {
    return gpuav.shared_resources_cache.GetOrCreate<valpipe::ComputePipeline<Shader>>(
        gpuav, loc, Shader::kErrorLogging ? error_logging_desc_set_layout : VK_NULL_HANDLE);
}

static bool DispatchBLASValidationPass(Validator& gpuav, const Location& loc, CommandBufferSubState& cb_state,
                                       VkDescriptorSetLayout error_logging_desc_set_layout,
                                       const valpipe::ErrorLogging& error_logging, const BLASValidationPass& pass) {
    return std::visit(
        [&](const auto& shader_resources) {
            using Shader = std::decay_t<decltype(shader_resources)>;

            valpipe::ComputePipeline<Shader>& pipeline =
                GetBLASValidationPipeline<Shader>(gpuav, loc, error_logging_desc_set_layout);
            const std::optional<valpipe::ErrorLogging> shader_error_logging =
                Shader::kErrorLogging ? std::optional<valpipe::ErrorLogging>(error_logging) : std::nullopt;

            if (!pipeline.Valid() || !pipeline.BindComputePipeline(gpuav, cb_state) ||
                !pipeline.BindShaderResources(gpuav, cb_state, shader_resources, shader_error_logging)) {
                return false;
            }

            DispatchCmdDispatch(cb_state.VkHandle(), GetDispatchWorkGroupCount(pass.threads_count, Shader::kWorkGroupSizeX), 1, 1);
            return true;
        },
        pass.shader_resources);
}

static shader::AccelerationStructureGeometryGPU GetAccelerationStructureGeometryGPU(
    const VkAccelerationStructureBuildGeometryInfoKHR& info, uint32_t geom_i,
    const VkAccelerationStructureBuildRangeInfoKHR& build_range_info, uint32_t error_info_i) {
    const VkAccelerationStructureGeometryKHR& geom = rt::GetGeometry(info, geom_i);

    shader::AccelerationStructureGeometryGPU as_geometry{};
    as_geometry.is_update_build = (uint32_t)(info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR);
    as_geometry.geometry_type = (uint32_t)geom.geometryType;
    as_geometry.primitive_offset = (uint32_t)build_range_info.primitiveOffset;
    as_geometry.primitive_count = (uint32_t)build_range_info.primitiveCount;
    as_geometry.first_vertex = (uint32_t)build_range_info.firstVertex;
    as_geometry.transform_offset = (uint32_t)build_range_info.transformOffset;
    as_geometry.geometry_i = geom_i;
    as_geometry.error_info_i = error_info_i;

    if (geom.geometryType == VK_GEOMETRY_TYPE_TRIANGLES_KHR) {
        const VkAccelerationStructureGeometryTrianglesDataKHR& triangles = geom.geometry.triangles;
        as_geometry.transform_buffer = triangles.transformData.deviceAddress;
        as_geometry.stride = triangles.vertexStride;
        as_geometry.index_buffer = triangles.indexData.deviceAddress;
        as_geometry.geometry_buffer = triangles.vertexData.deviceAddress;
        as_geometry.index_type = (uint32_t)triangles.indexType;
        as_geometry.vertex_format = (uint32_t)triangles.vertexFormat;
        as_geometry.max_vertex = (uint32_t)triangles.maxVertex;
    } else if (geom.geometryType == VK_GEOMETRY_TYPE_AABBS_KHR) {
        const VkAccelerationStructureGeometryAabbsDataKHR& aabbs = geom.geometry.aabbs;
        as_geometry.stride = aabbs.stride;
        as_geometry.geometry_buffer = aabbs.data.deviceAddress;
    } else if (geom.geometryType == VK_GEOMETRY_TYPE_INSTANCES_KHR) {
        const VkAccelerationStructureGeometryInstancesDataKHR& instances = geom.geometry.instances;
        as_geometry.is_array_of_pointers = (uint32_t)instances.arrayOfPointers;
        as_geometry.geometry_buffer = instances.data.deviceAddress;
    }

    return as_geometry;
}

static void AddGeometrySnapshotPasses(Validator& gpuav,
                                      const AccelerationStructureKHRSubState::GeometriesSnapshots& as_geometries_snapshots,
                                      shader::AccelerationStructureGeometryGPU& inout_as_geometry,
                                      std::vector<BLASValidationPass>& inout_passes) {
    const uint32_t geom_i = inout_as_geometry.geometry_i;

    const auto add_x_components_copy_pass = [&](VkDeviceAddress src_addr, uint32_t count, VkDeviceSize stride) {
        if (geom_i >= as_geometries_snapshots.x_components_copies.size() ||
            !IsReadRangeInBounds(gpuav, src_addr, XComponentsReadByteSize(count, stride))) {
            return;
        }
        const vko::BufferRange<vko::Array<float>>& x_components_copy = as_geometries_snapshots.x_components_copies[geom_i];
        assert(count * sizeof(float) <= x_components_copy.byte_size);
        inout_as_geometry.x_components_copy = x_components_copy.DeviceAddress();

        CopyGeometryXComponentsShader copy_shader{};
        copy_shader.push_constants.x_components_copy = x_components_copy.DeviceAddress();
        copy_shader.push_constants.build_time_geometry_buffer = src_addr;
        copy_shader.push_constants.count = count;
        copy_shader.push_constants.stride = uint32_t(stride);
        inout_passes.push_back({copy_shader, count});
    };

    const VkGeometryTypeKHR geometry_type = VkGeometryTypeKHR(inout_as_geometry.geometry_type);
    if (geometry_type == VK_GEOMETRY_TYPE_TRIANGLES_KHR) {
        const VkIndexType index_type = VkIndexType(inout_as_geometry.index_type);
        const bool indexed = index_type != VK_INDEX_TYPE_NONE_KHR;
        // Only VK_FORMAT_R32G32B32_SFLOAT geometries get a x components copy buffer, see AllocateBuildStateGpuBuffers.
        const bool float3_vertices = VkFormat(inout_as_geometry.vertex_format) == VK_FORMAT_R32G32B32_SFLOAT;
        const VkDeviceAddress index_buffer_addr = inout_as_geometry.index_buffer + inout_as_geometry.primitive_offset;
        const VkDeviceSize index_buffer_byte_size =
            VkDeviceSize(3) * inout_as_geometry.primitive_count * IndexTypeByteSize(index_type);

        // Snapshot index buffer, compared against by the memcmp pass of later updates
        if (indexed && geom_i < as_geometries_snapshots.index_buffer_copies.size() &&
            IsReadRangeInBounds(gpuav, index_buffer_addr, index_buffer_byte_size)) {
            const vko::BufferRange<vko::Array<uint8_t>>& index_buffer_copy = as_geometries_snapshots.index_buffer_copies[geom_i];
            assert(index_buffer_byte_size <= index_buffer_copy.byte_size);
            inout_as_geometry.index_buffer_copy = index_buffer_copy.DeviceAddress();

            MemcpyShader memcpy_shader{};
            memcpy_shader.push_constants.build_time_indices = index_buffer_addr;
            memcpy_shader.push_constants.index_buffer_copy = index_buffer_copy.DeviceAddress();
            const uint32_t threads_count = SetMemShaderThreadsCount(memcpy_shader.push_constants, index_buffer_byte_size);
            inout_passes.push_back({memcpy_shader, threads_count});
        }

        if (float3_vertices) {
            VkDeviceAddress vertex_data_addr =
                inout_as_geometry.geometry_buffer + inout_as_geometry.stride * inout_as_geometry.first_vertex;
            if (!indexed) {
                vertex_data_addr += inout_as_geometry.primitive_offset;
            }
            add_x_components_copy_pass(vertex_data_addr, inout_as_geometry.max_vertex + 1, inout_as_geometry.stride);
        }
    } else if (geometry_type == VK_GEOMETRY_TYPE_AABBS_KHR) {
        add_x_components_copy_pass(inout_as_geometry.geometry_buffer + inout_as_geometry.primitive_offset,
                                   inout_as_geometry.primitive_count, inout_as_geometry.stride);
    }
}

static void AddGeometryValidationPasses(
    const shader::AccelerationStructureGeometryGPU& as_geometry,
    vko::GpuPointer<shader::AccelerationStructureGeometryGPU> as_geometry_gpu_ptr,
    vko::GpuPointer<vko::GpuPointer<shader::AccelerationStructureGeometriesGPU>> last_build_as_geometries_gpu_ptr,
    std::vector<BLASValidationPass>& inout_passes) {
    const bool check_update = last_build_as_geometries_gpu_ptr.ptr != 0;

    BLASValidationShader blas_validation_shader{};
    blas_validation_shader.push_constants.as_geometry_ptr = as_geometry_gpu_ptr;
    blas_validation_shader.push_constants.last_build_as_geometries_gpu_ptr = last_build_as_geometries_gpu_ptr;
    const auto add_blas_validation_pass = [&](uint32_t validation_mode, uint32_t threads_count) {
        blas_validation_shader.push_constants.validation_mode = validation_mode;
        inout_passes.push_back({blas_validation_shader, threads_count});
    };

    const VkGeometryTypeKHR geometry_type = VkGeometryTypeKHR(as_geometry.geometry_type);
    if (geometry_type == VK_GEOMETRY_TYPE_TRIANGLES_KHR) {
        const VkIndexType index_type = VkIndexType(as_geometry.index_type);
        const bool indexed = index_type != VK_INDEX_TYPE_NONE_KHR;
        // Only VK_FORMAT_R32G32B32_SFLOAT geometries get a x components copy buffer, see AllocateBuildStateGpuBuffers.
        const bool float3_vertices = VkFormat(as_geometry.vertex_format) == VK_FORMAT_R32G32B32_SFLOAT;

        if (!as_geometry.is_update_build && indexed) {
            add_blas_validation_pass(shader::kBLASValidationMode_triangles_indices, 3 * as_geometry.primitive_count);
        }
        if (check_update && float3_vertices) {
            add_blas_validation_pass(shader::kBLASValidationMode_active_triangles, 3 * as_geometry.primitive_count);
        }
        if (as_geometry.transform_buffer != 0) {
            add_blas_validation_pass(shader::kBLASValidationMode_transform_matrix, 1);
        }

        // Index buffer must match the snapshot taken at build time.
        // Shader skips it when no build was snapshotted (e.g. deserialized AS).
        if (check_update && indexed) {
            const VkDeviceAddress index_buffer_addr = as_geometry.index_buffer + as_geometry.primitive_offset;
            const VkDeviceSize index_buffer_byte_size =
                VkDeviceSize(3) * as_geometry.primitive_count * IndexTypeByteSize(index_type);

            MemcmpShader memcmp_shader{};
            memcmp_shader.push_constants.update_time_indices = index_buffer_addr;
            memcmp_shader.push_constants.last_build_as_geometries_gpu_ptr = last_build_as_geometries_gpu_ptr;
            memcmp_shader.push_constants.geometry_i = as_geometry.geometry_i;
            memcmp_shader.push_constants.error_info_i = as_geometry.error_info_i;
            const uint32_t threads_count = SetMemShaderThreadsCount(memcmp_shader.push_constants, index_buffer_byte_size);
            inout_passes.push_back({memcmp_shader, threads_count});
        }
    } else if (geometry_type == VK_GEOMETRY_TYPE_AABBS_KHR) {
        add_blas_validation_pass(shader::kBLASValidationMode_aabbs, as_geometry.primitive_count);
    }
}

void BLAS(Validator& gpuav, const Location& loc, CommandBufferSubState& cb_state, const LastBound& last_bound, uint32_t info_count,
          const VkAccelerationStructureBuildGeometryInfoKHR* infos,
          const VkAccelerationStructureBuildRangeInfoKHR* const* pp_build_range_infos) {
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

    // Create pipelines before recording anything, to avoid having to deal with a failed
    // pipeline creation mid function call
    const VkDescriptorSetLayout error_logging_desc_set_layout = val_cmd_gpuav_state.desc_set_mode.error_logging_desc_set_layout_;
    if (!GetBLASValidationPipeline<BLASValidationShader>(gpuav, loc, error_logging_desc_set_layout).Valid()) {
        return;
    }
    if (gpuav.gpuav_settings.ray_tracing_buffers_consistency &&
        (!GetBLASValidationPipeline<MemcpyShader>(gpuav, loc, error_logging_desc_set_layout).Valid() ||
         !GetBLASValidationPipeline<CopyGeometryXComponentsShader>(gpuav, loc, error_logging_desc_set_layout).Valid() ||
         !GetBLASValidationPipeline<MemcmpShader>(gpuav, loc, error_logging_desc_set_layout).Valid())) {
        return;
    }

    const valpipe::ErrorLogging error_logging{cb_state.compute_index, cb_state.GetErrorLoggerIndex()};

    struct ErrorInfo {
        uint32_t info_i{};
        uint32_t geom_i{};
        VkAccelerationStructureBuildGeometryInfoKHR info;
        VkAccelerationStructureGeometryDataKHR geom_data;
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
            dst_as_gpuav_state.AllocateBuildStateGpuBuffers(info, pp_build_range_infos[info_i]);

        vko::BufferRange<shader::AccelerationStructureGeometriesGPU> as_geometries =
            cb_state.gpu_resources_manager.GetArrayBufferRange<shader::AccelerationStructureGeometriesGPU>(
                vko::BufferCacheType::HostCoherent, info.geometryCount);
        ASSERT_AND_CONTINUE(as_geometries.Valid());
        as_geometries.Clear();
        as_geometries.mapped_ptr->count = info.geometryCount;

        const AccelerationStructureKHRSubState::GeometriesSnapshots* as_geometries_snapshots = nullptr;
        vko::GpuPointer<vko::GpuPointer<shader::AccelerationStructureGeometriesGPU>> last_build_as_geometries_gpu_ptr{};

        if (gpuav.gpuav_settings.ray_tracing_buffers_consistency &&
            (info.flags & VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR)) {
            if (info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR) {
                as_geometries_snapshots = &dst_as_gpu_buffers.snapshots;
            } else if (info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR) {
                last_build_as_geometries_gpu_ptr = dst_as_gpuav_state.last_build_as_geometries_gpu_ptr.DeviceAddress();
            }
        }

        // Record GPU validation
        // ---
        std::vector<BLASValidationPass> passes;
        for (uint32_t geom_i = 0; geom_i < info.geometryCount; ++geom_i) {
            const VkAccelerationStructureGeometryKHR& geom = rt::GetGeometry(info, geom_i);
            const VkAccelerationStructureBuildRangeInfoKHR& build_range_info = pp_build_range_infos[info_i][geom_i];

            const uint32_t error_info_i = uint32_t(error_infos.size());
            error_infos.push_back({info_i, geom_i, info, geom.geometry, build_range_info});

            // Built on the CPU, written once: mapped memory is slow to read back
            shader::AccelerationStructureGeometryGPU as_geometry =
                GetAccelerationStructureGeometryGPU(info, geom_i, build_range_info, error_info_i);
            if (as_geometries_snapshots) {
                AddGeometrySnapshotPasses(gpuav, *as_geometries_snapshots, as_geometry, passes);
            }

            as_geometries.mapped_ptr->array()[geom_i] = as_geometry;
            const vko::GpuPointer<shader::AccelerationStructureGeometryGPU> as_geometry_gpu_ptr{
                as_geometries.device_address + shader::AccelerationStructureGeometriesGPU::ByteSize(geom_i)};

            AddGeometryValidationPasses(as_geometry, as_geometry_gpu_ptr, last_build_as_geometries_gpu_ptr, passes);
        }

        // Skip a failed pass rather than return: the barrier and error logger must still be recorded
        for (const BLASValidationPass& pass : passes) {
            ASSERT_AND_CONTINUE(
                DispatchBLASValidationPass(gpuav, loc, cb_state, error_logging_desc_set_layout, error_logging, pass));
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
            if (info.mode == VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR) {
                const vko::BufferRange<shader::AccelerationStructureGeometriesGPU>& as_geometries_copy =
                    dst_as_gpu_buffers.snapshots.as_geometries_copy;
                ASSERT_AND_CONTINUE(as_geometries_copy.Valid() && as_geometries_copy.byte_size >= as_geometries.byte_size);

                // Deferred so that the copy is recorded *after* the build command it snapshots.
                cb_state.on_post_call_record_cmd_build_as_functions.emplace_back(
                    [as_geometries_buffer = as_geometries.buffer, as_geometries_offset = as_geometries.byte_offset,
                     as_geometries_copy_buffer = as_geometries_copy.buffer,
                     as_geometries_copy_offset = as_geometries_copy.byte_offset, as_geometries_size = as_geometries.byte_size,

                     dst_as_last_build_as_geometries_gpu_ptr_buffer = dst_as_gpuav_state.last_build_as_geometries_gpu_ptr.buffer,
                     dst_as_last_build_as_geometries_gpu_ptr_offset =
                         dst_as_gpuav_state.last_build_as_geometries_gpu_ptr.byte_offset,
                     as_geometries_copy_address = as_geometries_copy.DeviceAddress()

                ](Validator&, CommandBufferSubState& cb) {
                        VkMemoryBarrier barrier = vku::InitStructHelper();
                        barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
                        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                        DispatchCmdPipelineBarrier(cb.VkHandle(), VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                                   VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);

                        VkBufferCopy region{};
                        region.srcOffset = as_geometries_offset;
                        region.dstOffset = as_geometries_copy_offset;
                        region.size = as_geometries_size;
                        DispatchCmdCopyBuffer(cb.VkHandle(), as_geometries_buffer, as_geometries_copy_buffer, 1, &region);

                        DispatchCmdUpdateBuffer(cb.VkHandle(), dst_as_last_build_as_geometries_gpu_ptr_buffer,
                                                dst_as_last_build_as_geometries_gpu_ptr_offset, sizeof(as_geometries_copy_address),
                                                &as_geometries_copy_address);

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

        if (shader::GetErrorGroup(context.error_record) != kErrorGroup_GpuPreBuildAccelerationStructures) {
            return skip;
        }

        const uint32_t error_info_i = context.error_record->payload[0];
        const uint32_t gid = context.error_record->payload[1];

        assert(error_info_i < error_infos.size());
        const ErrorInfo& error_info = error_infos[error_info_i];

        // Log error
        // ---
        const uint32_t error_sub_code = shader::GetSubError(context.error_record);
        switch (error_sub_code) {
            case kErrorSubCode_PreBuildAccelerationStructures_MaxFetchedIndex: {
                const uint32_t index = context.error_record->payload[2];
                const uint32_t index_type_byte_size = IndexTypeByteSize(error_info.geom_data.triangles.indexType);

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
                    error_info.geom_data.triangles.maxVertex, error_info.geom_data.triangles.indexData.deviceAddress,
                    error_info.build_range_info.primitiveOffset,
                    error_info.geom_data.triangles.indexData.deviceAddress + error_info.build_range_info.primitiveOffset,
                    string_VkIndexType(error_info.geom_data.triangles.indexType), gid,
                    error_info.geom_data.triangles.indexData.deviceAddress + error_info.build_range_info.primitiveOffset +
                        gid * index_type_byte_size,

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryTrianglesDataKHR(*gpuav.device_state, error_info.geom_data.triangles)
                        .c_str(),
                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureBuildRangeInfoKHR(error_info.build_range_info).c_str());
                break;
            }

            case kErrorSubCode_PreBuildAccelerationStructures_MinMaxAabb_X:
            case kErrorSubCode_PreBuildAccelerationStructures_MinMaxAabb_Y:
            case kErrorSubCode_PreBuildAccelerationStructures_MinMaxAabb_Z: {
                // Should use std::bit_cast but requires c++20
                float min = 0.0f;
                float max = 0.0f;
                memcpy(&min, &context.error_record->payload[2], sizeof(min));
                memcpy(&max, &context.error_record->payload[3], sizeof(max));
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

                    gid, vvl::String(min_field), min, vvl::String(max_field), max, error_info.geom_data.aabbs.data.deviceAddress,
                    error_info.build_range_info.primitiveOffset, gid, error_info.geom_data.aabbs.stride,
                    error_info.geom_data.aabbs.data.deviceAddress + error_info.build_range_info.primitiveOffset +
                        gid * error_info.geom_data.aabbs.stride,

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryAabbsDataKHR(*gpuav.device_state, error_info.geom_data.aabbs).c_str(),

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
                    string_VkAccelerationStructureGeometryTrianglesDataKHR(*gpuav.device_state, error_info.geom_data.triangles)
                        .c_str(),
                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureBuildRangeInfoKHR(error_info.build_range_info).c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_IndexBufferUpdated: {
                const uint32_t u32_diff_byte_offset = context.error_record->payload[1];
                const uint32_t update_time_index_dword = context.error_record->payload[2];
                const uint32_t build_time_index_dword = context.error_record->payload[3];

                // Get first differing byte in differing indices dwords
                uint32_t diff_byte_i = 0;
                for (; diff_byte_i < 4; ++diff_byte_i) {
                    const uint32_t update_time_byte = (update_time_index_dword >> (8u * diff_byte_i)) & 0xff;
                    const uint32_t build_time_byte = (build_time_index_dword >> (8u * diff_byte_i)) & 0xff;
                    if (update_time_byte != build_time_byte) {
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
                switch (error_info.geom_data.triangles.indexType) {
                    case VK_INDEX_TYPE_UINT16: {
                        index_buffer_pos = u32_diff_byte_offset / sizeof(uint16_t) + (diff_byte_i / sizeof(uint16_t));
                        index_address = error_info.geom_data.triangles.indexData.deviceAddress +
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
                        index_address = error_info.geom_data.triangles.indexData.deviceAddress +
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

                    string_VkIndexType(error_info.geom_data.triangles.indexType), index_buffer_pos, build_time_index,
                    update_time_index, index_address, error_info.geom_data.triangles.indexData.deviceAddress,
                    error_info.build_range_info.primitiveOffset,
                    error_info.geom_data.triangles.indexData.deviceAddress + error_info.build_range_info.primitiveOffset,

                    error_info.info_i, string_VkAccelerationStructureBuildGeometryInfoKHR(gpuav, error_info.info).c_str(),

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryTrianglesDataKHR(*gpuav.device_state, error_info.geom_data.triangles)
                        .c_str(),

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureBuildRangeInfoKHR(error_info.build_range_info).c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_VertexBufferActiveStatusUpdated: {
                const uint32_t index = context.error_record->payload[2];
                const uint32_t is_build_time_vertex_nan = context.error_record->payload[3];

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

                    error_type, string_VkFormat(error_info.geom_data.triangles.vertexFormat),
                    error_info.geom_data.triangles.vertexStride, index,
                    error_info.geom_data.triangles.vertexData.deviceAddress + index * error_info.geom_data.triangles.vertexStride,

                    error_info.info_i, string_VkAccelerationStructureBuildGeometryInfoKHR(gpuav, error_info.info).c_str(),

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryTrianglesDataKHR(*gpuav.device_state, error_info.geom_data.triangles)
                        .c_str(),

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureBuildRangeInfoKHR(error_info.build_range_info).c_str());
                break;
            }
            case kErrorSubCode_PreBuildAccelerationStructures_AabbBufferActiveStatusUpdated: {
                const uint32_t is_build_time_aabb_nan = context.error_record->payload[2];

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

                    error_type, gid, error_info.geom_data.aabbs.stride, error_info.geom_data.aabbs.data.deviceAddress,
                    error_info.build_range_info.primitiveOffset, gid, error_info.geom_data.aabbs.stride,
                    error_info.geom_data.aabbs.data.deviceAddress + error_info.build_range_info.primitiveOffset +
                        gid * error_info.geom_data.aabbs.stride,

                    error_info.info_i, error_info.geom_i,
                    string_VkAccelerationStructureGeometryAabbsDataKHR(*gpuav.device_state, error_info.geom_data.aabbs).c_str(),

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
