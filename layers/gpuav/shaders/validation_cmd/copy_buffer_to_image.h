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

#ifndef GPU_SHADERS_VALIDATION_CMD_COPY_BUFFER_TO_IMAGE_H
#define GPU_SHADERS_VALIDATION_CMD_COPY_BUFFER_TO_IMAGE_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"
#include "gpuav/shaders/validation_cmd/push_data.h"

STRUCT_DECLARATION_BEG()

// GPU equivalent (subset) of VkBufferImageCopy
struct BufferImageCopy {
    uint src_buffer_byte_offset;
    uint layer_count;
    uint row_extent;
    uint slice_extent;
    uint layer_extent;
    uvec4 region_extent;
};

STRUCT_BUFFER_BINDING_BEG(CopySrcRegions, kValPipeDescSet, kPreCopyBufferToImageBinding_CopySrcRegions)
uint block_size;
uint copy_regions_count;
uint pad_[2];
STRUCT_RUNTIME_ARRAY(BufferImageCopy, copy_regions)
STRUCT_BUFFER_BINDING_END()

STRUCT_DECLARATION_END()

#endif
