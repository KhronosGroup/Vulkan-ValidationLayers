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

#ifndef GPU_SHADERS_INSTRUMENTATION_DESCRIPTOR_HEAP_H
#define GPU_SHADERS_INSTRUMENTATION_DESCRIPTOR_HEAP_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"
#include "gpuav/shaders/instrumentation/descriptor_hash_table.h"

#ifndef __cplusplus
#extension GL_ARB_gpu_shader_int64 : require
#endif

SHADER_STRUCT_DECLARATIONS_BEG()

SHADER_STRUCT_POINTER_BEG(BoundHeapInfo)
// We should not need to deal with 4GB heaps (have an assert checking)
uint heap_size;
// These are offset from the heap start where the begin/end are
uint reserved_begin_offset;
uint reserved_end_offset;
uint padding;
uint64_t heap_begin_addr;
SHADER_STRUCT_POINTER_END()

// VK_EXT_descriptor_heap
SHADER_STRUCT_BUFFER_BINDING_WITH_RUNTIME_ARRAY_BEG(DescriptorHeapEncoding, kInstDefaultDescriptorSet, kBindingInstDescriptorHeap)
GPU_POINTER(BoundHeapInfo, bound_resource_heap);
GPU_POINTER(BoundHeapInfo, bound_sampler_heap);
GPU_POINTER(DescriptorHashTableSlots, hash_table);
// TODO - We are holding a copy of the push data here, we really should be able to get this from the shader, but will involve
// some SPIR-V trickery
SHADER_STRUCT_RUNTIME_ARRAY(uint, push_data)
SHADER_STRUCT_BUFFER_BINDING_WITH_RUNTIME_ARRAY_END()

SHADER_STRUCT_DECLARATIONS_END()

#endif
