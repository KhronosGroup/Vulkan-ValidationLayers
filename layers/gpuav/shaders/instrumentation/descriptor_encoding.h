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

#ifndef DESCRIPTOR_ENCODINGS_H
#define DESCRIPTOR_ENCODINGS_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"

#ifdef __cplusplus
#include "gpuav/shaders/gpuav_shaders_constants.h"
// vvl::DescriptorClass
#include "state_tracker/descriptor_sets.h"
#endif

SHADER_STRUCT_DECLARATIONS_BEG()

struct DescriptorEncoding {
    uint id;
    uint dword_0;
    // As of writing only used for Acceleration Structure descriptors,
    // see corresponding GetDescriptorEncoding in gpuav_descriptor_set.cpp
    uvec2 dwords_1_2;

#ifdef __cplusplus
    DescriptorEncoding() = default;
    DescriptorEncoding(vvl::DescriptorClass dc, uint32_t id_, uint32_t data = 1)
        : id(ClassToShaderBits(dc) | id_), dword_0(data), dwords_1_2{} {}

    static uint32_t ClassToShaderBits(vvl::DescriptorClass dc) {
        switch (dc) {
            case vvl::DescriptorClass::PlainSampler:
                return (shader::kSamplerDesc << kDescBitShift);
            case vvl::DescriptorClass::ImageSampler:
                return (shader::kImageSamplerDesc << kDescBitShift);
            case vvl::DescriptorClass::Image:
                return (shader::kImageDesc << kDescBitShift);
            case vvl::DescriptorClass::TexelBuffer:
                return (shader::kTexelDesc << kDescBitShift);
            case vvl::DescriptorClass::GeneralBuffer:
                return (shader::kBufferDesc << kDescBitShift);
            case vvl::DescriptorClass::InlineUniform:
                return (shader::kInlineUniformDesc << kDescBitShift);
            case vvl::DescriptorClass::AccelerationStructure:
                return (shader::kAccelDesc << kDescBitShift);
            case vvl::DescriptorClass::Tensor:
                return (shader::kTensorDesc << kDescBitShift);
            case vvl::DescriptorClass::Mutable:
            case vvl::DescriptorClass::Invalid:
                assert(false);
                break;
        }
        return 0;
    }
#endif
};

#ifdef __cplusplus
// Must match the GLSL scalar layout
static_assert(offsetof(DescriptorEncoding, dwords_1_2) == 8);
static_assert(sizeof(DescriptorEncoding) == 16);
#endif

SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_BEG(DescriptorEncodings)
SHADER_STRUCT_RUNTIME_ARRAY(DescriptorEncoding, encodings)
SHADER_STRUCT_POINTER_WITH_RUNTIME_ARRAY_END()

SHADER_STRUCT_DECLARATIONS_END()

#endif
