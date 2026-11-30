// Copyright (c) 2024-2026 The Khronos Group Inc.
// Copyright (c) 2024-2026 Valve Corporation
// Copyright (c) 2024-2026 LunarG, Inc.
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

#ifndef GPU_SHADERS_INSTRUMENTATION_BUFFER_DEVICE_ADDRESS_H
#define GPU_SHADERS_INSTRUMENTATION_BUFFER_DEVICE_ADDRESS_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"

#ifndef __cplusplus
#extension GL_ARB_gpu_shader_int64 : require
#endif

SHADER_STRUCT_DECLARATIONS_BEG()

// Represent a [begin, end) range, where end is one past the last element held in range
struct BufferDeviceAddressRange {
    uint64_t begin;
    uint64_t end;
};

// Ranges are supposed to:
// 1) be stored from low to high
// 2) not overlap
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(BufferDeviceAddressRanges)
uint bda_range_count;
uint padding_unused;
SHADER_STRUCT_RUNTIME_ARRAY(BufferDeviceAddressRange, bda_ranges)
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END()

SHADER_STRUCT_DECLARATIONS_END()

#endif
