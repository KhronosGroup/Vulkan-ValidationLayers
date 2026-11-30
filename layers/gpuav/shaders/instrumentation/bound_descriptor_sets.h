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

#ifndef GPU_SHADERS_INSTRUMENTATION_BOUND_DESCRIPTOR_SETS_H
#define GPU_SHADERS_INSTRUMENTATION_BOUND_DESCRIPTOR_SETS_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"
#include "gpuav/shaders/instrumentation/descriptor_encoding.h"

STRUCT_DECLARATION_BEG()

// Maps to DescriptorIdPool and used to detect if descriptor is still valid on CPU
STRUCT_POINTER_BEG(InitializedStatus)
STRUCT_RUNTIME_ARRAY(uint, data)
STRUCT_POINTER_END()

// Content of the kBindingInstDescriptorIndexingOOB storage buffer
// Every descriptor set has various BDA pointers to data from the CPU
// Shared among all Descriptor Indexing GPU-AV checks (so we only have to create a single buffer)
struct BoundDescriptorSetsSSBO {
    // Used to know if descriptors are initialized or not
    GPU_POINTER(InitializedStatus, descriptor_init_status);
    GPU_POINTER(DescriptorEncodings, descriptor_encodings[kDebugInputBindlessMaxDescSets]);
    // From VkDescriptorSetVariableDescriptorCountAllocateInfo
    uint variable_descriptor_counts[kDebugInputBindlessMaxDescSets];
};

STRUCT_DECLARATION_END()

#endif
