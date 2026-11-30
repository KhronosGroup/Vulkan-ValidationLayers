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

#ifndef GPU_SHADERS_INSTRUMENTATION_DESCRIPTOR_HASH_TABLE_H
#define GPU_SHADERS_INSTRUMENTATION_DESCRIPTOR_HASH_TABLE_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"

#ifndef __cplusplus
#extension GL_ARB_gpu_shader_int64 : require
#endif

SHADER_STRUCT_DECLARATIONS_BEG()

// GPU version of vvl::DescriptorHashTable::Slot (see descriptor_hashing.h)
// No unions on the GPU, only Entry::types is read
struct DescriptorHashTableSlot {
    uint64_t key;
    // Entry
    uint types;
    uint padding;
    uint64_t unused_entry_0;
    uint64_t unused_entry_1;
};

#ifdef __cplusplus
// Slots are memcpy'd as is to the GPU, vvl::DescriptorHashTable::Slot is also asserted to be 32 bytes
static_assert(sizeof(DescriptorHashTableSlot) == 32);
#endif

SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(DescriptorHashTableSlots)
SHADER_STRUCT_RUNTIME_ARRAY(DescriptorHashTableSlot, slots)
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END()

SHADER_STRUCT_DECLARATIONS_END()

#endif
