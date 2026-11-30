// Copyright (c) 2026 The Khronos Group Inc.
// Copyright (c) 2026 Valve Corporation
// Copyright (c) 2026 LunarG, Inc.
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

#ifndef GPU_SHADERS_VALIDATION_CMD_COPY_MEMORY_INDIRECT_H
#define GPU_SHADERS_VALIDATION_CMD_COPY_MEMORY_INDIRECT_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"

#ifndef __cplusplus
#extension GL_ARB_gpu_shader_int64 : require
#endif

SHADER_STRUCT_DECLARATIONS_BEG()

struct CopyMemoryIndirectApiData {
    // VkStridedDeviceAddressRangeKHR
    uint64_t range_address;
    uint range_size;
    uint range_stride;

    // VkCopyMemoryIndirectInfoKHR::copyCount
    uint copy_count;

    // true: vkCmdCopyMemoryToImageIndirectKHR
    // false: vkCmdCopyMemoryIndirectKHR
    uint is_image_copy;
    uint safe_mode;
};

SHADER_STRUCT_DECLARATIONS_END()

#endif
