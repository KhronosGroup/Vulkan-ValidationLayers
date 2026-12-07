/* Copyright (c) 2018-2026 The Khronos Group Inc.
 * Copyright (c) 2018-2026 Valve Corporation
 * Copyright (c) 2018-2026 LunarG, Inc.
 * Copyright (c) 2026 Arm Limited.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

// This file helps maps the layout of resources that we find in the instrumented shaders

#pragma once

#include <cstdint>
#include "state_tracker/descriptor_sets.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"

namespace gpuav {

// These match the Structures found in the instrumentation GLSL logic
namespace shader {

// Every descriptor set has various BDA pointers to data from the CPU
// Shared among all Descriptor Indexing GPU-AV checks (so we only have to create a single buffer)
struct BoundDescriptorSetsSSBO {
    // Used to know if descriptors are initialized or not
    VkDeviceAddress descriptor_init_status;
    VkDeviceAddress descriptor_encodings[kDebugInputBindlessMaxDescSets];
    // From VkDescriptorSetVariableDescriptorCountAllocateInfo
    uint32_t variable_descriptor_counts[kDebugInputBindlessMaxDescSets];
};

// Outputs
struct PostProcessSSBO {
    VkDeviceAddress descriptor_index_post_process_buffers[kDebugInputBindlessMaxDescSets];
};

// Represented as a uvec2 in the shader
// TODO - Currently duplicated as needed by various parts
// see interface.h for details
struct BindingLayout {
    uint32_t start;
    uint32_t count;
};

// Represented as a uvec2 in the shader
// For each descriptor index we have a "slot" to mark what happened on the GPU.
struct PostProcessDescriptorIndexSlot {
    // see gpuav_shaders_constants.h for how we split this metadata up
    uint32_t meta_data;
    // OpVariable ID of descriptor accessed.
    // This is required to distinguish between 2 aliased descriptors
    uint32_t variable_id;
    // Used in order to print out information about which instruction caused the issue
    uint32_t instruction_position_offset;
};

struct DescriptorEncoding {
    DescriptorEncoding() = default;

    DescriptorEncoding(vvl::DescriptorClass dc, uint32_t id_, uint32_t data = 1) : id(ClassToShaderBits(dc) | id_), dword_0(data) {}
    uint32_t id{0};
    uint32_t dword_0{0};
    // As of writing only used for Acceleration Structure descriptors,
    // see corresponding GetDescriptorEncoding in gpuav_descriptor_set.cpp
    VkDeviceAddress dwords_1_2{0};

    static uint32_t ClassToShaderBits(vvl::DescriptorClass dc) {
        switch (dc) {
            case vvl::DescriptorClass::PlainSampler:
                return (kSamplerDesc << kDescBitShift);
            case vvl::DescriptorClass::ImageSampler:
                return (kImageSamplerDesc << kDescBitShift);
            case vvl::DescriptorClass::Image:
                return (kImageDesc << kDescBitShift);
            case vvl::DescriptorClass::TexelBuffer:
                return (kTexelDesc << kDescBitShift);
            case vvl::DescriptorClass::GeneralBuffer:
                return (kBufferDesc << kDescBitShift);
            case vvl::DescriptorClass::InlineUniform:
                return (kInlineUniformDesc << kDescBitShift);
            case vvl::DescriptorClass::AccelerationStructure:
                return (kAccelDesc << kDescBitShift);
            case vvl::DescriptorClass::Tensor:
                return (kTensorDesc << kDescBitShift);
            case vvl::DescriptorClass::Mutable:
            case vvl::DescriptorClass::Invalid:
                assert(false);
                break;
        }
        return 0;
    }
};

struct DescriptorBufferBindingEncoding {
    uint32_t binding;
    // vkGetDescriptorSetLayoutBindingOffsetEXT
    uint32_t offset;
};

struct DescriptorBufferSetEncoding {
    // bound buffer + offset
    uint64_t buffer_address;
    uint64_t bindings;  // ptr to DescriptorBufferBindingEncoding
    uint32_t binding_count;
    uint32_t skip;
};

// VK_EXT_descriptor_buffer
// 3 level of indirection... because descriptor buffers
struct DescriptorBufferSets {
    uint64_t sets;  // ptr to DescriptorBufferSetEncoding
};

struct BoundHeapInfo {
    // We should not need to deal with 4GB heaps (have an assert checking)
    uint32_t heap_size;
    // These are offset from the heap start where the being/end are
    uint32_t reserved_begin_offset;
    uint32_t reserved_end_offset;

    uint32_t padding;
    uint64_t heap_begin_addr;
};

// VK_EXT_descriptor_heap
struct DescriptorHeapEncoding {
    BoundHeapInfo* bound_resource_heap;
    BoundHeapInfo* bound_sampler_heap;
    // TODO - We are holding a copy of the push data here, we really should be able to get this from the shader, but will involve
    // some SPIR-V trickery
    void* push_data;
};

// To make things easy we make everything in GLSL a 32-bit stream to read later.
// This is to help ensure we reconstruct the 64-bit value saved in the shader
//
// The GLSL should look like:
//   uint64_t address;
//   uint out_buffer[];
//   out_buffer[0] = address;
//   out_buffer[1] = address >> 32;
[[maybe_unused]] static uint64_t GetUint64(const uint32_t* ptr) {
    const uint32_t low = ptr[0];
    const uint32_t high = ptr[1];
    // Need to shift into uint before casting to signed int to avoid undefined behavior
    // https://learn.microsoft.com/en-us/cpp/cpp/left-shift-and-right-shift-operators-input-and-output?view=msvc-170#footnotes
    const uint64_t value_unsigned = (static_cast<uint64_t>(high) << 32) | low;
    return value_unsigned;
}

}  // namespace shader

}  // namespace gpuav
