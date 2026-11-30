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

#ifndef GPU_SHADERS_INSTRUMENTATION_POST_PROCESS_DESCRIPTOR_INDEX_H
#define GPU_SHADERS_INSTRUMENTATION_POST_PROCESS_DESCRIPTOR_INDEX_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"

SHADER_STRUCT_DECLARATIONS_BEG()

// For each descriptor index we have a "slot" to mark what happend on the GPU.
struct PostProcessDescriptorIndexSlot {
    uvec3 data;

#ifdef __cplusplus
    uint32_t MetaData() const { return data[0]; }
    uint32_t VariableId() const { return data[1]; }
    uint32_t InstructionPositionOffset() const { return data[2]; }
#endif
};

// size of descriptor count (including all array elements)
// Used to mark which indexes were accessed
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(DescriptorIndexPostProcess)
SHADER_STRUCT_RUNTIME_ARRAY(PostProcessDescriptorIndexSlot, slots)
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END()

// Content of the kBindingInstPostProcess storage buffer
struct PostProcessSSBO {
    // There is a chance 2 sets are aliased to the same pointer
    // ex - descriptor_index_post_process_buffers[0] == descriptor_index_post_process_buffers[1]
    // But that is ok as we use the variable_id to extract the set on the CPU
    GPU_POINTER(DescriptorIndexPostProcess, descriptor_index_post_process_buffers[kDebugInputBindlessMaxDescSets]);
};

SHADER_STRUCT_DECLARATIONS_END()

#endif
