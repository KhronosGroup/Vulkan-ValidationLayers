// Copyright (c) 2021-2026 The Khronos Group Inc.
// Copyright (c) 2021-2026 Valve Corporation
// Copyright (c) 2021-2026 LunarG, Inc.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
// Values used between the Slang shaders and the GPU-AV logic

#pragma once

#include "gpuav/shaders/gpuav_shader_struct_definition.h"
#include "gpuav/shaders/setup/acceleration_structure_gpu_state_update.h"

#define BUILD_AS_CPU_SUBMIT_STATE_VALID_BUFFER 1u
#define GET_BUILD_AS_CPU_SUBMIT_STATE_BUFFER_STATUS(metadata) ((metadata & (0x1 << 0u)) >> 0u)
#define SET_BUILD_AS_CPU_SUBMIT_STATE_BUFFER_STATUS(is_buffer_destroyed) ((uint32_t(is_buffer_destroyed) & 0x1) << 0u)

#define BUILD_AS_CPU_SUBMIT_STATE_AS_TYPE_BLAS 1u
#define GET_BUILD_AS_CPU_SUBMIT_STATE_AS_TYPE(metadata) ((metadata & (0x3 << 1u)) >> 1u)
#define SET_BUILD_AS_CPU_SUBMIT_STATE_AS_TYPE(as_type) ((uint32_t(as_type) & 0x3) << 1u)

#define BUILD_AS_CPU_SUBMIT_STATE_VALID_BUFFER_MEMORY 1u
#define GET_BUILD_AS_CPU_SUBMIT_STATE_BUFFER_MEMORY_STATUS(metadata) ((metadata & (0x1 << 3u)) >> 3u)
#define SET_BUILD_AS_CPU_SUBMIT_STATE_BUFFER_MEMORY_STATUS(is_memory_destroyed) ((uint32_t(is_memory_destroyed) & 0x1) << 3u)

#ifdef __cplusplus
#include <cstdint>
#endif

namespace gpuav {
namespace shader {

struct VkTransformMatrix {
    float matrix[3][4];
};

struct VkAccelerationStructureInstance {
    VkTransformMatrix transform;
    uint32_t instanceCustomIndex_and_mask;
    uint32_t instanceShaderBindingTableRecordOffset_and_flags;
    uint64_t accelerationStructureReference;
};

// Represent a [begin, end) range, where end is one past the last element held in range
struct Range {
    uint64_t begin;
    uint64_t end;
};

struct AccelerationStructureCpuState {
    uint32_t encoded;
};

SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(AccelerationStructureAddressArray)
uint32_t count;
uint32_t pad_;
SHADER_STRUCT_RUNTIME_ARRAY(uint64_t, array)
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END()

// "Struct of arrays" memory pattern to improve locality
struct TrackedAccelerationStructures {
    GPU_POINTER(AccelerationStructureAddressArray, addresses_ptr);
    GPU_POINTER(Range, buffer_ranges_ptr);
    GPU_POINTER(AccelerationStructureCpuState, cpu_state_ptr);
    // Array of pointers, one per tracked AS
    GPU_POINTER(GPU_POINTER_TYPE(AccelerationStructureGpuState), gpu_state_ptr);
};

static const uint32_t kBuildASValidationMode_invalid_AS = 0;
static const uint32_t kBuildASValidationMode_memory_overlaps = 1;

static const uint32_t tlas_validation_shader_wg_x = 8;
static const uint32_t tlas_validation_shader_wg_y = 8;
struct TLASValidationShaderPushData {
    GPU_POINTER(TrackedAccelerationStructures, tracked_accel_structs_ptr);
    uint64_t valid_dummy_blas_addr;

    // BLAS arrays to validate
    // Either an array of VkAccelerationStructureInstance,
    // or pointers to such structs.
    GPU_POINTER(VkAccelerationStructureInstance, blas_array_start_addr);
    GPU_POINTER(GPU_POINTER_TYPE(VkAccelerationStructureInstance), blas_ptr_array_start_addr);
    uint32_t blas_array_size;
    uint32_t is_array_of_pointers;
    uint32_t tlas_build_i;  // Used to find back invalid build cmd pInfos if an error is found
    uint32_t validation_mode;

    GPU_POINTER(Range, blas_built_in_cmd_array_ptr);
    uint32_t blas_built_in_cmd_array_size;
};

static const uint32_t kBLASValidationMode_triangles_indices = 0;
static const uint32_t kBLASValidationMode_active_triangles = 1;
static const uint32_t kBLASValidationMode_aabbs = 2;
static const uint32_t kBLASValidationMode_transform_matrix = 3;

// GPU representation of a single VkAccelerationStructureGeometryKHR
struct AccelerationStructureGeometryGPU {
    uint64_t stride;
    uint64_t index_buffer;
    GPU_POINTER(uint8_t, index_buffer_copies);
    // WARNING: Read start at offset primitive_offset
    uint64_t geometry_buffer;
    GPU_POINTER(float, geometry_x_components_copies);
    // WARNING: Read start at offset transform_offset
    uint64_t transform;
    uint32_t is_update_build;
    uint32_t geometry_type;
    uint32_t index_type;
    uint32_t vertex_format;
    uint32_t max_vertex;
    uint32_t is_array_of_pointers;

    uint32_t primitive_offset;
    uint32_t primitive_count;
    uint32_t first_vertex;
    uint32_t transform_offset;

    uint32_t geometry_i;
    uint32_t error_info_i;  // put that somewhere else?
};

SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(AccelerationStructureGeometriesGPU)
uint32_t count;
uint32_t pad_;
SHADER_STRUCT_RUNTIME_ARRAY(AccelerationStructureGeometryGPU, array)
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END()

static const uint32_t blas_validation_shader_wg_x = 64;
struct BLASValidationShaderPushData {
    // Pointer to pointer: dst AS last build geometries address is written on the GPU timeline
    GPU_POINTER(GPU_POINTER_TYPE(AccelerationStructureGeometriesGPU), last_build_as_geometries_gpu_ptr);
    GPU_POINTER(AccelerationStructureGeometryGPU, as_geometry_gpu);
    uint32_t validation_mode;
};

}  // namespace shader
}  // namespace gpuav
