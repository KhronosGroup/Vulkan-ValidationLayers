/* Copyright (c) 2023-2026 The Khronos Group Inc.
 * Copyright (c) 2023-2026 Valve Corporation
 * Copyright (c) 2023-2026 LunarG, Inc.
 * Copyright (c) 2025 Arm Limited.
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

#include "gpuav/descriptor_validation/gpuav_descriptor_set.h"
#include <vulkan/vulkan_core.h>
#include <mutex>

#include "generated/gpuav_offline_spirv.h"
#include "gpuav/core/gpuav.h"
#include "gpuav/core/gpuav_validation_pipeline.h"
#include "gpuav/resources/gpuav_state_trackers.h"
#include "gpuav/resources/gpuav_shader_resources.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"
#include "gpuav/shaders/instrumentation/descriptor_encoding.h"
#include "gpuav/shaders/setup/descriptor_encoding_update.h"
#include "state_tracker/bind_point.h"
#include "state_tracker/descriptor_sets.h"
#include "state_tracker/render_pass_state.h"
#include "containers/limits.h"
#include "utils/image_utils.h"
#include "utils/assert_utils.h"

using vvl::DescriptorClass;

namespace gpuav {

DescriptorSetSubState::DescriptorSetSubState(const vvl::DescriptorSet& set, Validator& state_data)
    : vvl::DescriptorSetSubState(set), descriptor_encodings_(state_data) {
    BuildBindingLayouts();
}

DescriptorSetSubState::~DescriptorSetSubState() { descriptor_encodings_.Destroy(); }

void DescriptorSetSubState::BuildBindingLayouts() {
    const uint32_t binding_count = (base.GetBindingCount() > 0) ? base.GetLayout()->GetMaxBinding() + 1 : 0;

    binding_layouts_.resize(binding_count);
    uint32_t start = 0;
    for (const auto& binding : base) {
        if (binding->type == VK_DESCRIPTOR_TYPE_INLINE_UNIFORM_BLOCK) {
            binding_layouts_[binding->binding] = {start, 1};
            start++;
        } else {
            binding_layouts_[binding->binding] = {start, binding->count};
            start += binding->count;
        }
    }
    descriptor_count_ = start;
}

void DescriptorSetSubState::CreateDescriptorEncodingBuffer() {
    VkBufferCreateInfo buffer_info = vku::InitStruct<VkBufferCreateInfo>();
    buffer_info.size = shader::DescriptorEncodings::ByteSize(descriptor_count_);
    buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;

    // The descriptor state buffer can be very large (4mb+ in some games). Allocating it as HOST_CACHED
    // and manually flushing it at the end of the state updates is faster than using HOST_COHERENT.
    // HOST_CACHED is preferred rather than required so we fall back to HOST_COHERENT on implementations
    // that don't expose a HOST_CACHED memory type.
    VmaAllocationCreateInfo alloc_info{};
    alloc_info.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
    alloc_info.preferredFlags = VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    const VkResult result = descriptor_encodings_.Create(&buffer_info, &alloc_info);
    if (result != VK_SUCCESS) {
        return;
    }
}

template <typename StateObject>
DescriptorId GetId(const StateObject* obj, bool allow_null = true) {
    if (!obj) {
        return allow_null ? shader::kNullDescriptor : 0;
    }
    auto& sub_state = SubState(*obj);
    return sub_state.Id();
}

static shader::DescriptorEncoding GetDescriptorEncoding(const vvl::BufferDescriptor& desc) {
    return shader::DescriptorEncoding(DescriptorClass::GeneralBuffer, GetId(desc.GetBufferState()),
                                      static_cast<uint32_t>(desc.GetEffectiveRange()));
}

static shader::DescriptorEncoding GetDescriptorEncoding(const vvl::TexelDescriptor& desc) {
    auto* buffer_view_state = desc.GetBufferViewState();
    uint32_t res_size = vvl::kNoIndex32;
    if (buffer_view_state) {
        auto view_size = buffer_view_state->Size();
        res_size = static_cast<uint32_t>(view_size / GetTexelBufferFormatSize(buffer_view_state->create_info.format));
    }
    return shader::DescriptorEncoding(DescriptorClass::TexelBuffer, GetId(buffer_view_state), res_size);
}

static shader::DescriptorEncoding GetDescriptorEncoding(const vvl::ImageDescriptor& desc) {
    return shader::DescriptorEncoding(DescriptorClass::Image, GetId(desc.GetImageViewState()));
}

static shader::DescriptorEncoding GetDescriptorEncoding(const vvl::TensorDescriptor& desc) {
    return shader::DescriptorEncoding(DescriptorClass::Tensor, GetId(desc.GetTensorViewState()));
}

static shader::DescriptorEncoding GetDescriptorEncoding(const vvl::SamplerDescriptor& desc) {
    return shader::DescriptorEncoding(DescriptorClass::PlainSampler, GetId(desc.GetSamplerState()));
}

static shader::DescriptorEncoding GetDescriptorEncoding(const vvl::ImageSamplerDescriptor& desc) {
    // image can be null in some cases, but the sampler can't
    return shader::DescriptorEncoding(DescriptorClass::ImageSampler, GetId(desc.GetImageViewState()),
                                      GetId(desc.GetSamplerState(), false));
}

static shader::DescriptorEncoding GetDescriptorEncoding(const vvl::AccelerationStructureDescriptor& ac) {
    const uint32_t id = GetId(ac.GetAccelerationStructureStateKHR());
    shader::DescriptorEncoding encoding(DescriptorClass::AccelerationStructure, id);
    if (auto as_state = ac.GetAccelerationStructureStateKHR()) {
        const VkDeviceAddress gpu_state_address = SubState(*as_state).gpu_state.device_address;
        // Shader builds the pointer from uvec2(low, high)
        encoding.dwords_1_2 = {static_cast<uint32_t>(gpu_state_address), static_cast<uint32_t>(gpu_state_address >> 32)};
    }
    return encoding;
}

static shader::DescriptorEncoding GetDescriptorEncoding(const vvl::MutableDescriptor& desc) {
    auto desc_class = desc.ActiveClass();
    switch (desc_class) {
        case DescriptorClass::GeneralBuffer: {
            auto buffer_state = desc.GetSharedBufferState();
            return shader::DescriptorEncoding(desc_class, GetId(buffer_state.get()),
                                              buffer_state ? static_cast<uint32_t>(buffer_state->GetSize()) : vvl::kNoIndex32);
        }
        case DescriptorClass::TexelBuffer: {
            auto buffer_view_state = desc.GetSharedBufferViewState();
            uint32_t res_size = vvl::kNoIndex32;
            if (buffer_view_state) {
                auto view_size = buffer_view_state->Size();
                res_size = static_cast<uint32_t>(view_size / GetTexelBufferFormatSize(buffer_view_state->create_info.format));
            }
            return shader::DescriptorEncoding(desc_class, GetId(buffer_view_state.get()), res_size);
        }
        case DescriptorClass::PlainSampler: {
            return shader::DescriptorEncoding(desc_class, GetId(desc.GetSharedSamplerState().get()));
        }
        case DescriptorClass::ImageSampler: {
            // image can be null in some cases, but the sampler can't
            return shader::DescriptorEncoding(desc_class, GetId(desc.GetSharedImageViewState().get()),
                                              GetId(desc.GetSharedSamplerState().get(), false));
        }
        case DescriptorClass::Image: {
            return shader::DescriptorEncoding(DescriptorClass::Image, GetId(desc.GetSharedImageViewState().get()));
        }
        case DescriptorClass::Tensor: {
            return shader::DescriptorEncoding(desc_class, GetId(desc.GetSharedTensorView().get()));
        }
        case DescriptorClass::AccelerationStructure: {
            const uint32_t id = GetId(desc.GetAccelerationStructureStateKHR());
            return shader::DescriptorEncoding(DescriptorClass::AccelerationStructure, id);
        }
        case DescriptorClass::InlineUniform:
        case DescriptorClass::Mutable:
        case DescriptorClass::Invalid:
            assert(false);
            break;
    }
    // If unsupported descriptor, act as if it is null and skip
    return shader::DescriptorEncoding(desc_class, shader::kNullDescriptor, vvl::kNoIndex32);
}

template <typename Binding>
void GetBindingEncodings(const Binding& binding, shader::DescriptorEncoding* descriptor_encodings, uint32_t& index) {
    for (uint32_t di = 0; di < binding.count; di++) {
        if (!binding.updated[di]) {
            descriptor_encodings[index++] = shader::DescriptorEncoding{};
        } else {
            descriptor_encodings[index++] = GetDescriptorEncoding(binding.descriptors[di]);
        }
    }
}

// Inline Uniforms are currently treated as a single descriptor. Writes to any offsets cause the whole range to be valid.
template <>
void GetBindingEncodings(const vvl::InlineUniformBinding& binding, shader::DescriptorEncoding* descriptor_encodings,
                         uint32_t& index) {
    // While not technically a "null descriptor" we want to skip it as if it is one
    descriptor_encodings[index++] =
        shader::DescriptorEncoding(DescriptorClass::InlineUniform, shader::kNullDescriptor, vvl::kNoIndex32);
}

static void GetBindingEncodingsHelper(const vvl::DescriptorBinding* binding, shader::DescriptorEncoding* descriptor_encodings,
                                      uint32_t& index) {
    switch (binding->descriptor_class) {
        case DescriptorClass::InlineUniform:
            GetBindingEncodings(static_cast<const vvl::InlineUniformBinding&>(*binding), descriptor_encodings, index);
            break;
        case DescriptorClass::GeneralBuffer:
            GetBindingEncodings(static_cast<const vvl::BufferBinding&>(*binding), descriptor_encodings, index);
            break;
        case DescriptorClass::TexelBuffer:
            GetBindingEncodings(static_cast<const vvl::TexelBinding&>(*binding), descriptor_encodings, index);
            break;
        case DescriptorClass::Mutable:
            GetBindingEncodings(static_cast<const vvl::MutableBinding&>(*binding), descriptor_encodings, index);
            break;
        case DescriptorClass::PlainSampler:
            GetBindingEncodings(static_cast<const vvl::SamplerBinding&>(*binding), descriptor_encodings, index);
            break;
        case DescriptorClass::ImageSampler:
            GetBindingEncodings(static_cast<const vvl::ImageSamplerBinding&>(*binding), descriptor_encodings, index);
            break;
        case DescriptorClass::Image:
            GetBindingEncodings(static_cast<const vvl::ImageBinding&>(*binding), descriptor_encodings, index);
            break;
        case DescriptorClass::AccelerationStructure:
            GetBindingEncodings(static_cast<const vvl::AccelerationStructureBinding&>(*binding), descriptor_encodings, index);
            break;
        case DescriptorClass::Tensor:
            GetBindingEncodings(static_cast<const vvl::TensorBinding&>(*binding), descriptor_encodings, index);
            break;
        case DescriptorClass::Invalid:
            assert(false);
            break;
    }
}

static std::tuple<uint32_t, uint32_t, vko::BufferRange<shader::DescriptorEncodings>> GetWriteDescriptorSetEncodings(
    gpuav::CommandBufferSubState& cb_sub_state, const vvl::DescriptorSet& set, const VkWriteDescriptorSet& write_desc,
    const std::vector<spirv::BindingLayout>& binding_layouts) {
    const auto* binding = set.GetBinding(write_desc.dstBinding);
    if (!binding) {
        return {0, 0, vko::BufferRange<shader::DescriptorEncodings>{}};
    }

    vko::BufferRange<shader::DescriptorEncodings> desc_set_encodings =
        cb_sub_state.gpu_resources_manager.GetArrayBufferRange<shader::DescriptorEncodings>(vko::BufferCacheType::HostCoherent,
                                                                                            binding->count);

    uint32_t index = 0;
    GetBindingEncodingsHelper(binding, desc_set_encodings.mapped_ptr->encodings(), index);

    return {binding_layouts[write_desc.dstBinding].start, binding->count, desc_set_encodings};
}

struct DescriptorEncodingUpdateShader {
    static size_t GetSpirvSize() { return setup_descriptor_encoding_update_comp_size * sizeof(uint32_t); }
    static const uint32_t* GetSpirv() { return setup_descriptor_encoding_update_comp; }

    shader::DescriptorEncodingUpdateShaderPushData push_constants{};

    static std::vector<VkDescriptorSetLayoutBinding> GetDescriptorSetLayoutBindings() { return {}; }

    std::vector<VkWriteDescriptorSet> GetDescriptorWrites() const { return {}; }
};

// The GPU update is a dispatch, which can't be done inside a suspended or resumed render pass (no action commands are allowed
// between them), and ending the render pass would lose attachment contents that are not stored
// https://github.com/KhronosGroup/Vulkan-ValidationLayers/pull/13841#issuecomment-7436322021
static bool CanUpdateOnGpu(const vvl::CommandBuffer& cb) {
    if (!cb.active_render_pass || !cb.active_render_pass->use_dynamic_rendering) {
        return true;
    }
    const vku::safe_VkRenderingInfo& info = cb.active_render_pass->dynamic_rendering_begin_rendering_info;
    if (info.flags & (VK_RENDERING_SUSPENDING_BIT | VK_RENDERING_RESUMING_BIT)) {
        return false;
    }
    for (uint32_t i = 0; i < info.colorAttachmentCount; i++) {
        if (info.pColorAttachments[i].imageView && info.pColorAttachments[i].storeOp != VK_ATTACHMENT_STORE_OP_STORE) {
            return false;
        }
    }
    if (info.pDepthAttachment && info.pDepthAttachment->imageView &&
        info.pDepthAttachment->storeOp != VK_ATTACHMENT_STORE_OP_STORE) {
        return false;
    }
    if (info.pStencilAttachment && info.pStencilAttachment->imageView &&
        info.pStencilAttachment->storeOp != VK_ATTACHMENT_STORE_OP_STORE) {
        return false;
    }
    return true;
}

void DescriptorSetSubState::PerformPushDescriptorsUpdate(vvl::CommandBuffer& cb, uint32_t write_count,
                                                         const VkWriteDescriptorSet* write_descs) {
    gpuav::CommandBufferSubState& cb_sub_state = gpuav::SubState(cb);
    if (!cb_sub_state.gpuav_.gpuav_settings.shader_instrumentation.descriptor_checks) {
        return;
    }

    std::lock_guard guard(state_lock_);

    if (!CanUpdateOnGpu(cb)) {
        // Draws can't be given the state of each push, so stop validating this set rather than report false positives
        skip_validation_ = true;
        return;
    }

    valpipe::ComputePipeline<DescriptorEncodingUpdateShader>& descriptor_encoding_update_pipeline =
        cb_sub_state.gpuav_.shared_resources_cache.GetOrCreate<valpipe::ComputePipeline<DescriptorEncodingUpdateShader>>(
            cb_sub_state.gpuav_, Location(vvl::Func::Empty));

    if (!descriptor_encoding_update_pipeline.Valid()) {
        return;
    }

    valpipe::RestorablePipelineState restorable_state(cb_sub_state, VK_PIPELINE_BIND_POINT_COMPUTE, true);

    if (!descriptor_encoding_update_pipeline.BindComputePipeline(cb)) {
        return;
    }

    for (const VkWriteDescriptorSet& write_desc : vvl::make_span(write_descs, write_count)) {
        const auto [start_binding, binding_count, desc_set_encodings] =
            GetWriteDescriptorSetEncodings(cb_sub_state, base, write_desc, binding_layouts_);
        if (binding_count == 0) {
            continue;
        }

        DescriptorEncodingUpdateShader shader_resources;
        // Create buffer just in time
        if (descriptor_encodings_.IsDestroyed()) {
            CreateDescriptorEncodingBuffer();
        }
        assert(descriptor_encodings_.Address());
        shader_resources.push_constants.cb_desc_encodings_ptr =
            vko::GpuPointer<shader::DescriptorEncodings>{descriptor_encodings_.Address()};
        shader_resources.push_constants.staged_desc_encodings_ptr = desc_set_encodings.DeviceAddress();
        shader_resources.push_constants.start_binding = start_binding;

        ASSERT_AND_RETURN(
            descriptor_encoding_update_pipeline.BindShaderResources(cb_sub_state.gpuav_, cb_sub_state, shader_resources));

        {
            VkMemoryBarrier barrier_write_after_read = vku::InitStructHelper();
            barrier_write_after_read.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            barrier_write_after_read.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            DispatchCmdPipelineBarrier(cb.VkHandle(), VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
                                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &barrier_write_after_read, 0, nullptr, 0,
                                       nullptr);
        }

        DispatchCmdDispatch(cb.VkHandle(), binding_count, 1, 1);

        {
            VkMemoryBarrier barrier_read_after_write = vku::InitStructHelper();
            barrier_read_after_write.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            barrier_read_after_write.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            DispatchCmdPipelineBarrier(cb.VkHandle(), VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, 0, 1,
                                       &barrier_read_after_write, 0, nullptr, 0, nullptr);
        }
    }
}

vko::GpuPointer<shader::DescriptorEncodings> DescriptorSetSubState::GetDescriptorEncodingsAddress(Validator& gpuav) {
    std::lock_guard guard(state_lock_);
    const uint32_t current_version = current_version_.load();

    if (descriptor_count_ == 0) {
        // no descriptors
        return {0};
    }

    // Create buffer just in time
    if (descriptor_encodings_.IsDestroyed()) {
        CreateDescriptorEncodingBuffer();
    } else if (last_used_version_ == current_version) {
        // nothing has changed
        return {descriptor_encodings_.Address()};
    }

    shader::DescriptorEncoding* desc_set_encodings_ptr = descriptor_encodings_.Ptr<shader::DescriptorEncodings>()->encodings();

    if (skip_validation_) {
        // Same encoding used to skip inline uniform blocks
        const shader::DescriptorEncoding skip_encoding(DescriptorClass::InlineUniform, shader::kNullDescriptor, vvl::kNoIndex32);
        for (uint32_t i = 0; i < descriptor_count_; i++) {
            desc_set_encodings_ptr[i] = skip_encoding;
        }
    } else {
        uint32_t index = 0;
        for (const auto& binding : base) {
            GetBindingEncodingsHelper(binding.get(), desc_set_encodings_ptr, index);
        }
    }

    // Flush the descriptor encodings before unmapping so that they are visible to the GPU
    descriptor_encodings_.FlushAllocation();

    last_used_version_ = current_version;

    return {descriptor_encodings_.Address()};
}

void DescriptorSetSubState::NotifyUpdate() { current_version_++; }

}  // namespace gpuav
