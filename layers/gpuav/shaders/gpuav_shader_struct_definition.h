// Copyright (c) 2021-2026 The Khronos Group Inc.
// Copyright (c) 2021-2026 Valve Corporation
// Copyright (c) 2021-2026 LunarG, Inc.
// Copyright (c) 2025 Arm Limited.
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
// Values used between the GLSL shaders and the GPU-AV logic

// NOTE: This header is included by the instrumentation shaders and glslang doesn't support #pragma once
#ifndef GPU_SHADER_STRUCT_DEFINITION_H
#define GPU_SHADER_STRUCT_DEFINITION_H

#ifdef __cplusplus

#include <array>
#include <cstddef>
#include <cstdint>

#include <vulkan/vulkan_core.h>

// C++ beginning

namespace gpuav {
namespace vko {
template <typename T>
struct DeviceAddress {
    VkDeviceAddress ptr;
};
}  // namespace vko
}  // namespace gpuav

#define GPU_POINTER_TYPE(type) ::gpuav::vko::DeviceAddress<type>
#define GPU_POINTER(type, name) GPU_POINTER_TYPE(type) name

// When modifying/adding to the listed types,
// take great care about differences in alignments
// between C++ types and shader types!
#define SHADER_STRUCT_DECLARATIONS_BEG()   \
    namespace gpuav {                      \
    namespace shader {                     \
    using uint = uint32_t;                 \
    using uvec2 = std::array<uint32_t, 2>; \
    using uvec3 = std::array<uint32_t, 3>; \
    using ivec4 = std::array<int32_t, 4>;  \
    using uvec4 = std::array<uint32_t, 4>;

#define SHADER_STRUCT_DECLARATIONS_END() \
    }                                    \
    }

#define SHADER_STRUCT_POINTER_BEG(struct_name) struct struct_name {
#define SHADER_STRUCT_POINTER_END() \
    }                               \
    ;

#define SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(struct_name) \
    struct struct_name {                                          \
        static size_t GetStructSize() { return offsetof(struct_name, runtime_array_); }

#define SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END() \
    }                                                  \
    ;
#define SHADER_STRUCT_RUNTIME_ARRAY(type, name)                       \
    type runtime_array_;                                              \
    static size_t RuntimeArrayTypeByteSize() { return sizeof(type); } \
    type* name() { return &this->runtime_array_; }

#define SHADER_STRUCT_BUFFER_BINDING_WITH_RUNTIME_ARRAY_BEG(struct_name, desc_set, desc_binding) \
    SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(struct_name)
#define SHADER_STRUCT_BUFFER_BINDING_WITH_RUNTIME_ARRAY_END() SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END()

// C++ end

#elif defined(__SLANG__)

// Slang beginning

#define GPU_POINTER_TYPE(type) type*
#define GPU_POINTER(type, name) GPU_POINTER_TYPE(type) name

#define SHADER_STRUCT_DECLARATIONS_BEG()
#define SHADER_STRUCT_DECLARATIONS_END()

#define SHADER_STRUCT_POINTER_BEG(struct_name) struct struct_name {
#define SHADER_STRUCT_POINTER_END() \
    }                               \
    ;

#define SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(struct_name) struct struct_name {
#define SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END() \
    }                                                  \
    ;
#define SHADER_STRUCT_RUNTIME_ARRAY(type, name) type name[];

#define SHADER_STRUCT_BUFFER_BINDING_WITH_RUNTIME_ARRAY_BEG(struct_name, desc_set, desc_binding) \
    layout(set = desc_set, binding = desc_binding) buffer struct_name {
#define SHADER_STRUCT_BUFFER_BINDING_WITH_RUNTIME_ARRAY_END() \
    }                                                         \
    ;

// Sland end

#else

// GLSL beginning

// buffer_reference types already are pointers
#define GPU_POINTER_TYPE(type) type
#define GPU_POINTER(type, name) GPU_POINTER_TYPE(type) name

#define SHADER_STRUCT_DECLARATIONS_BEG()
#define SHADER_STRUCT_DECLARATIONS_END()

#define SHADER_STRUCT_POINTER_BEG(struct_name) layout(buffer_reference, buffer_reference_align = 8, scalar) buffer struct_name {
#define SHADER_STRUCT_POINTER_END() \
    }                               \
    ;

#define SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(struct_name) \
    layout(buffer_reference, buffer_reference_align = 8, scalar) buffer struct_name {
#define SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END() \
    }                                                  \
    ;
#define SHADER_STRUCT_RUNTIME_ARRAY(type, name) type name[];

// Storage buffer bound to a descriptor
#define SHADER_STRUCT_BUFFER_BINDING_WITH_RUNTIME_ARRAY_BEG(struct_name, desc_set, desc_binding) \
    layout(set = desc_set, binding = desc_binding, scalar) buffer struct_name {
#define SHADER_STRUCT_BUFFER_BINDING_WITH_RUNTIME_ARRAY_END() \
    }                                                         \
    ;

// GLSL end

#endif

#endif
