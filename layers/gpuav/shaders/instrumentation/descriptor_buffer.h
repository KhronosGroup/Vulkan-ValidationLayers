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

#ifndef GPU_SHADERS_INSTRUMENTATION_DESCRIPTOR_BUFFER_H
#define GPU_SHADERS_INSTRUMENTATION_DESCRIPTOR_BUFFER_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"
#include "gpuav/shaders/instrumentation/descriptor_hash_table.h"

#ifndef __cplusplus
#extension GL_ARB_gpu_shader_int64 : require
#endif

SHADER_STRUCT_DECLARATIONS_BEG()

struct DescriptorBufferBindingEncoding {
    uint binding;
    // vkGetDescriptorSetLayoutBindingOffsetEXT
    uint offset;
};

SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(DescriptorBufferBindingEncodings)
SHADER_STRUCT_RUNTIME_ARRAY(DescriptorBufferBindingEncoding, data)
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END()

SHADER_STRUCT_POINTER_BEG(DescriptorBufferSetEncoding)
// vkCmdBindDescriptorBuffersEXT::pBindingInfo[i].address + pOffset
uint64_t buffer_address;
GPU_POINTER(DescriptorBufferBindingEncodings, bindings);
uint binding_count;
uint skip;  // skip if non-zero
SHADER_STRUCT_POINTER_END()

// VK_EXT_descriptor_buffer
// 3 level of indirection... because descriptor buffers
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(DescriptorBufferSets)
SHADER_STRUCT_RUNTIME_ARRAY(GPU_POINTER_TYPE(DescriptorBufferSetEncoding), sets)
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END()

// Content of the kBindingInstDescriptorBuffer storage buffer
struct DescriptorBufferEncoding {
    GPU_POINTER(DescriptorBufferSets, descriptors);
    GPU_POINTER(DescriptorHashTableSlots, hash_table);
};

SHADER_STRUCT_DECLARATIONS_END()

#endif
