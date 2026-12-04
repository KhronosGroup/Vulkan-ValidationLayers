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

#ifndef GPU_SHADERS_INSTRUMENTATION_VERTEX_ATTRIBUTE_FETCH_OOB_H
#define GPU_SHADERS_INSTRUMENTATION_VERTEX_ATTRIBUTE_FETCH_OOB_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"

SHADER_STRUCT_DECLARATIONS_BEG()

// Content of the kBindingInstVertexAttributeFetchLimits storage buffer
struct VertexAttributeFetchLimits {
    uint has_max_vbb_vertex_input_rate;
    uint vertex_attribute_fetch_limit_vertex_input_rate;

    uint has_max_vbb_instance_input_rate;
    uint vertex_attribute_fetch_limit_instance_input_rate;
};

SHADER_STRUCT_DECLARATIONS_END()

#endif
