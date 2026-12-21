// Copyright (c) 2022-2026 The Khronos Group Inc.
// Copyright (c) 2022-2026 Valve Corporation
// Copyright (c) 2022-2026 LunarG, Inc.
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

#include "gpuav/shaders/validation_cmd/common.h"
#include "gpuav/shaders/validation_cmd/copy_geometry_x_components.h"

using namespace gpuav::shader;

[vk::push_constant]
ConstantBuffer<CopyGeometryXComponentsShaderPushData> pc;

// Vertex format assumed to be this
static const uint VK_FORMAT_R32G32B32_SFLOAT = 106;

// Reference:
// https://docs.vulkan.org/refpages/latest/refpages/source/VkAccelerationStructureBuildRangeInfoKHR.html#_description
float LoadX(uint64_t geometry_buffer, uint64_t stride, uint element_i) {
    float x = 0;
    float* array_f32 = (float*)(geometry_buffer + element_i * stride);
    x = array_f32[0];
    return x;
}

[shader("compute")]
[numthreads(COPY_GEOMETRY_X_COMPONENTS_SHADER_WG_SIZE_X, 1, 1)]
void main(uint3 thread_id: SV_DispatchThreadID) {
    const uint element_i = thread_id.x;

    if (element_i >= pc.count) {
        return;
    }

    const float x = LoadX(
        pc.build_time_geometry_buffer,
        pc.stride, element_i);

    pc.x_components_copy[element_i] = x;
}
