/*
 * Copyright (C) 2025-2026 Advanced Micro Devices, Inc. All rights reserved.
 * Copyright (c) 2025-2026 LunarG, Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 */

#include <spirv-tools/libspirv.h>
#include <vulkan/vulkan_core.h>
#include <cstdint>
#include "render_pass_helper.h"
#include "shader_helper.h"
#include "shader_object_helper.h"
#include "descriptor_heap_object.h"
#include "shader_templates.h"
#include "test_framework.h"
#include "utils/math_utils.h"
#include "layer_validation_tests.h"
#include "pipeline_helper.h"

class PositiveDescriptorHeapEXT : public DescriptorHeapTestEXT {};

void DescriptorHeapTestEXT::InitBasicDescriptorHeap() {
    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_DESCRIPTOR_HEAP_EXTENSION_NAME);
    AddRequiredExtensions(VK_KHR_MAINTENANCE_5_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::bufferDeviceAddress);
    AddRequiredFeature(vkt::Feature::descriptorHeap);
    AddRequiredFeature(vkt::Feature::maintenance5);
    RETURN_IF_SKIP(Init());
    heap_props.pNext = &tensor_heap_props;
    GetPhysicalDeviceProperties2(heap_props);
}

TEST_F(PositiveDescriptorHeapEXT, AccelerationStructureDeviceAddress) {
    AddRequiredExtensions(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
    AddRequiredExtensions(VK_KHR_DEVICE_ADDRESS_COMMANDS_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::accelerationStructure);
    AddRequiredFeature(vkt::Feature::deviceAddressCommands);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::Buffer buffer(*m_device, 4096, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, vkt::device_address);
    VkAccelerationStructureCreateInfo2KHR as_ci = vku::InitStructHelper();
    as_ci.addressRange = {buffer.Address() + 256, 1024};
    as_ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    VkAccelerationStructureKHR small_as;
    ASSERT_EQ(VK_SUCCESS, vk::CreateAccelerationStructure2KHR(device(), &as_ci, nullptr, &small_as));
    as_ci.addressRange.size = 2048;
    VkAccelerationStructureKHR large_as;
    ASSERT_EQ(VK_SUCCESS, vk::CreateAccelerationStructure2KHR(device(), &as_ci, nullptr, &large_as));

    VkDeviceAddressRangeEXT address_range = {as_ci.addressRange.address, as_ci.addressRange.size};
    VkResourceDescriptorInfoEXT desc_info = vku::InitStructHelper();
    desc_info.type = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    desc_info.data.pAddressRange = &address_range;
    std::vector<uint8_t> data(static_cast<size_t>(heap_props.bufferDescriptorSize));
    VkHostAddressRangeEXT descriptors = {data.data(), data.size()};

    vk::WriteResourceDescriptorsEXT(device(), 1, &desc_info, &descriptors);
    address_range.size = 512;
    vk::WriteResourceDescriptorsEXT(device(), 1, &desc_info, &descriptors);
    address_range.size = 0;
    vk::WriteResourceDescriptorsEXT(device(), 1, &desc_info, &descriptors);

    vk::DestroyAccelerationStructureKHR(device(), small_as, nullptr);
    address_range.size = as_ci.addressRange.size;
    vk::WriteResourceDescriptorsEXT(device(), 1, &desc_info, &descriptors);
    vk::DestroyAccelerationStructureKHR(device(), large_as, nullptr);
}

TEST_F(PositiveDescriptorHeapEXT, Basic) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    vkt::DescriptorHeapEXT desc_heap(*this);
    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;
    desc_heap.CreateResourceHeap(resource_stride * 2);

    vkt::Buffer buffer_a(*m_device, 512, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    vkt::Buffer buffer_b(*m_device, 256, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    VkDeviceAddressRangeEXT device_ranges[2];
    device_ranges[0].address = buffer_a.Address() + 256;
    device_ranges[0].size = 256;
    device_ranges[1] = buffer_b.AddressRange();
    desc_heap.WriteBufferDescriptor(device_ranges[0], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    desc_heap.WriteBufferDescriptor(device_ranges[1], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = 0;
    mappings[0].sourceData.constantOffset.heapArrayStride = 0;
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(resource_stride);
    mappings[1].sourceData.constantOffset.heapArrayStride = 0;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2;
    mapping_info.pMappings = mappings;

    char const* cs_source = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) buffer A { uint a; };
        layout(set = 0, binding = 1) buffer B { uint b; };
        void main() {
            a = 2;
            b = 4;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, NormalUsageWithFeature) {
    TEST_DESCRIPTION("Ensure just enabling descriptor heap doesn't have false positive with a normal workflow");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    const char* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) buffer foo {
            uvec4 a[8];
            vec4 result;
        } Foo[2];
        layout(set = 0, binding = 1) uniform sampler2D tex;

        void main() {
            Foo[0].result = texture(tex, vec2(0, 0));
            Foo[1].a[3].y = 44;
        }
    )glsl";

    OneOffDescriptorSet descriptor_set(m_device,
                                       {
                                           {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2, VK_SHADER_STAGE_ALL, nullptr},
                                           {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_ALL, nullptr},
                                       });
    const vkt::PipelineLayout pipeline_layout(*m_device, {&descriptor_set.layout_});

    vkt::Buffer buffer(*m_device, 256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    vkt::Image image(*m_device, 16, 16, VK_FORMAT_B8G8R8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT);
    image.SetLayout(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vkt::ImageView image_view = image.CreateView();
    vkt::Sampler sampler(*m_device, SafeSaneSamplerCreateInfo());

    descriptor_set.WriteDescriptorBufferInfo(0, buffer, 0, VK_WHOLE_SIZE, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0);
    descriptor_set.WriteDescriptorBufferInfo(0, buffer, 0, VK_WHOLE_SIZE, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1);
    descriptor_set.WriteDescriptorImageInfo(1, image_view, sampler);
    descriptor_set.UpdateDescriptorSets();

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, cs_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_2);
    pipe.cp_ci_.layout = pipeline_layout;
    pipe.CreateComputePipeline();

    m_command_buffer.Begin();
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdBindDescriptorSets(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_layout, 0, 1, &descriptor_set.set_, 0,
                              nullptr);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();

    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, ComputeBuffer) {
    TEST_DESCRIPTION("Basic descriptor heap test with compute pipeline and storage buffer");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    const uint32_t expected_value = 0x42424242;
    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;
    const VkDeviceSize data_buffer_size = 256;
    desc_heap.CreateResourceHeap(resource_stride * 2);

    vkt::Buffer out_buffer(*m_device, data_buffer_size, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    vkt::Buffer in_buffer(*m_device, data_buffer_size, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    VkDeviceAddress out_offset = desc_heap.WriteBufferDescriptor(out_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    VkDeviceAddress in_offset = desc_heap.WriteBufferDescriptor(in_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);

    uint32_t* in_buffer_ptr = (uint32_t*)in_buffer.Memory().Map();
    in_buffer_ptr[0] = expected_value;

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = (uint32_t)out_offset;
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = (uint32_t)in_offset;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2;
    mapping_info.pMappings = mappings;

    char const* cs_source = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) buffer Output { int result[]; };
        layout(set = 0, binding = 1) buffer Input0 { int data[]; };
        void main() {
            result[gl_LocalInvocationID.x] = data[gl_LocalInvocationID.x];
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, GraphicsPushData) {
    TEST_DESCRIPTION("Basic descriptor heap test with graphics pipeline and push data");
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    const uint32_t expected_value = 3;
    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(resource_stride);

    vkt::Buffer out_buffer(*m_device, 256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);
    desc_heap.WriteBufferDescriptor(out_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);

    VkDescriptorSetAndBindingMappingEXT mapping = MakeZeroSetAndBindingMappingEXT(0, 20);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1;
    mapping_info.pMappings = &mapping;

    char const* vert_source = R"glsl(
        #version 450
        layout(set = 0, binding = 20) buffer ssbo { uint data; };
        layout(push_constant) uniform PushConstant {
            uint data1;
        };
        void main() {
            if (gl_VertexIndex == 0) {
                data = data1;
            }
            gl_Position = vec4(vec3(0),1);
        }
    )glsl";

    char const* frag_source = R"glsl(
        #version 450
        layout(location = 0) out vec4 result;
        void main() {
            result = vec4(0.66);
        }
    )glsl";

    VkShaderObj vert_module = VkShaderObj(*m_device, vert_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj frag_module = VkShaderObj(*m_device, frag_source, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkPipelineShaderStageCreateInfo stages[2] = {vert_module.GetStageCreateInfo(&mapping_info),
                                                 frag_module.GetStageCreateInfo(&mapping_info)};

    vkt::HeapGraphicsPipelineEXT pipe(*this, stages, 2);

    m_command_buffer.Begin();
    m_command_buffer.PushDataEXT(0, sizeof(expected_value), &expected_value);
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);
    vk::CmdDraw(m_command_buffer, 3, 1, 0, 0);
    m_command_buffer.EndRenderPass();

    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        uint32_t* data = static_cast<uint32_t*>(out_buffer.Memory().Map());
        ASSERT_EQ(*data, expected_value);
    }
}

TEST_F(PositiveDescriptorHeapEXT, ResourceParameterDataNull) {
    TEST_DESCRIPTION("Validate vkWriteResourceDescriptorsEXT null pointer when nullDescriptor enabled");
    AddRequiredExtensions(VK_EXT_ROBUSTNESS_2_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::nullDescriptor);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    std::vector<VkDescriptorType> types{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                                        VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,
                                        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER};
    for (auto type : types) {
        const VkDeviceSize size = vk::GetPhysicalDeviceDescriptorSizeEXT(Gpu(), type);
        auto data = std::make_unique<uint8_t[]>(static_cast<size_t>(size));

        VkResourceDescriptorInfoEXT resource_desc_info = vku::InitStructHelper();
        resource_desc_info.type = type;
        VkHostAddressRangeEXT descriptors = {data.get(), static_cast<size_t>(size)};

        // We do not expect error messages due to nullDescriptor enables pTexelBuffer, pAddressRange, pImage to be null
        vk::WriteResourceDescriptorsEXT(device(), 1u, &resource_desc_info, &descriptors);
    }
}

TEST_F(PositiveDescriptorHeapEXT, ResetCommandBufferOverlappingResource) {
    TEST_DESCRIPTION("Validate reservedRangeOffset improperly bind to resource heap");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    if (heap_props.minResourceHeapReservedRange == 0) {
        GTEST_SKIP() << "Test requires minResourceHeapReservedRange != 0";
    }
    vkt::DescriptorHeapEXT desc_heap(*this);
    const VkDeviceSize resource_stride = std::max(heap_props.resourceHeapAlignment, heap_props.imageDescriptorAlignment);
    desc_heap.CreateResourceHeap(resource_stride * 4);

    vkt::CommandPool command_pool(*m_device, m_device->graphics_queue_node_index_, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT);
    vkt::CommandBuffer cmd_buffer1(*m_device, command_pool);
    vkt::CommandBuffer cmd_buffer2(*m_device, command_pool);

    VkBindHeapInfoEXT bind_info1 = vku::InitStructHelper();
    bind_info1.heapRange = desc_heap.resource_heap_.AddressRange();
    bind_info1.reservedRangeOffset = 0;
    bind_info1.reservedRangeSize = heap_props.minResourceHeapReservedRange;

    VkBindHeapInfoEXT bind_info2 = vku::InitStructHelper();
    bind_info2.heapRange.address = desc_heap.resource_heap_.Address();
    bind_info2.heapRange.size = desc_heap.resource_heap_.CreateInfo().size - resource_stride;
    bind_info2.reservedRangeOffset = heap_props.minResourceHeapReservedRange ? resource_stride : 0;
    bind_info2.reservedRangeSize = heap_props.minResourceHeapReservedRange;

    cmd_buffer1.Begin();
    vk::CmdBindResourceHeapEXT(cmd_buffer1, &bind_info1);
    cmd_buffer1.End();
    vk::ResetCommandBuffer(cmd_buffer1, 0u);
    cmd_buffer2.Begin();
    vk::CmdBindResourceHeapEXT(cmd_buffer2, &bind_info2);
    cmd_buffer2.End();
}

TEST_F(PositiveDescriptorHeapEXT, ResetCommandBufferTypeChange) {
    TEST_DESCRIPTION(
        "Validate that command buffer reset also resets descriptor heap binding as a sampler descriptor heap and buffer can be "
        "bound as a resource descriptor heap");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    if (heap_props.minResourceHeapReservedRange == 0) {
        GTEST_SKIP() << "Test requires minResourceHeapReservedRange != 0";
    }
    if (heap_props.minSamplerHeapReservedRange == 0) {
        GTEST_SKIP() << "Test requires minSamplerHeapReservedRange != 0";
    }

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(std::max(heap_props.samplerDescriptorSize, heap_props.bufferDescriptorSize));

    vkt::CommandPool command_pool(*m_device, m_device->graphics_queue_node_index_, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT);
    vkt::CommandBuffer cmd_buffer1(*m_device, command_pool);

    VkBindHeapInfoEXT bind_info_sampler = vku::InitStructHelper();
    bind_info_sampler.heapRange.address = desc_heap.resource_heap_.Address();
    bind_info_sampler.heapRange.size = heap_props.samplerDescriptorSize + heap_props.minSamplerHeapReservedRange;
    bind_info_sampler.reservedRangeOffset = 0;
    bind_info_sampler.reservedRangeSize = heap_props.minSamplerHeapReservedRange;

    VkBindHeapInfoEXT bind_info_resource = vku::InitStructHelper();
    bind_info_resource.heapRange.address = desc_heap.resource_heap_.Address();
    bind_info_resource.heapRange.size = heap_props.bufferDescriptorSize + heap_props.minResourceHeapReservedRange;
    bind_info_resource.reservedRangeOffset = 0;
    bind_info_resource.reservedRangeSize = heap_props.minResourceHeapReservedRange;

    cmd_buffer1.Begin();
    vk::CmdBindSamplerHeapEXT(cmd_buffer1, &bind_info_sampler);
    cmd_buffer1.End();
    vk::ResetCommandBuffer(cmd_buffer1, 0u);
    // Buffer is now can be bound as a resource buffer, due to it is not bound as a sampler buffer
    cmd_buffer1.Begin();
    vk::CmdBindResourceHeapEXT(cmd_buffer1, &bind_info_resource);
    cmd_buffer1.End();
}

TEST_F(PositiveDescriptorHeapEXT, PushData) {
    TEST_DESCRIPTION("Descriptor heap with VkPushDataInfoEXT, but vkCmdPushConstants() is called before and invalidated later");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(resource_stride);

    vkt::Buffer buffer(*m_device, 256, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    desc_heap.WriteBufferDescriptor(buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);

    VkDescriptorSetAndBindingMappingEXT mapping = MakeZeroSetAndBindingMappingEXT(0, 0);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    char const* cs_source = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) buffer A { uint a; };
        layout(push_constant) uniform PushConstant {
          uint b;
        };
        void main() {
            a = b;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    uint32_t src_data = 4321u;

    VkPushConstantRange push_const_range = {VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(uint32_t)};
    VkPipelineLayoutCreateInfo pipeline_layout_info = vku::InitStructHelper();
    pipeline_layout_info.pushConstantRangeCount = 1u;
    pipeline_layout_info.pPushConstantRanges = &push_const_range;
    vkt::PipelineLayout pipeline_layout(*m_device, pipeline_layout_info);

    m_command_buffer.Begin();
    vk::CmdPushConstants(m_command_buffer, pipeline_layout.handle(), VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(uint32_t), &src_data);
    desc_heap.BindResourceHeap(m_command_buffer);
    m_command_buffer.PushDataEXT(0, sizeof(uint32_t), &src_data);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        uint32_t* data = static_cast<uint32_t*>(buffer.Memory().Map());
        ASSERT_EQ(data[0], src_data);
    }
}

TEST_F(PositiveDescriptorHeapEXT, MixedDraws) {
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    vkt::Buffer buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);

    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(resource_stride);
    desc_heap.WriteBufferDescriptor(buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);

    VkDescriptorSetAndBindingMappingEXT mapping =
        MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping.sourceData.constantOffset.heapOffset = 0u;
    mapping.sourceData.constantOffset.heapArrayStride = 0u;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    OneOffDescriptorSet descriptor_set(m_device, {
                                                     {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
                                                 });

    descriptor_set.WriteDescriptorBufferInfo(0u, buffer, 0u, VK_WHOLE_SIZE, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    descriptor_set.UpdateDescriptorSets();

    const vkt::PipelineLayout pipeline_layout(*m_device, {&descriptor_set.layout_});

    char const* vert_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) buffer Data {
            uvec4 data;
        };
        void main() {
            data[gl_VertexIndex] = 1u;
            gl_Position = vec4(1.0f);
            gl_PointSize = 1.0f;
        }
    )glsl";

    VkShaderObj vert_module = VkShaderObj(*m_device, vert_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj frag_module = VkShaderObj(*m_device, kFragmentMinimalGlsl, VK_SHADER_STAGE_FRAGMENT_BIT);

    CreatePipelineHelper regular_pipe(*this);
    regular_pipe.shader_stages_[0] = vert_module.GetStageCreateInfo();
    regular_pipe.ia_ci_.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    regular_pipe.gp_ci_.layout = pipeline_layout;
    regular_pipe.CreateGraphicsPipeline();

    VkPipelineCreateFlags2CreateInfoKHR pipeline_create_flags_2_create_info = vku::InitStructHelper();
    pipeline_create_flags_2_create_info.flags = VK_PIPELINE_CREATE_2_DESCRIPTOR_HEAP_BIT_EXT;

    VkPipelineShaderStageCreateInfo stages[2];
    stages[0] = vert_module.GetStageCreateInfo(&mapping_info);
    stages[1] = frag_module.GetStageCreateInfo();

    CreatePipelineHelper descriptor_heap_pipe(*this, &pipeline_create_flags_2_create_info);
    descriptor_heap_pipe.ia_ci_.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    descriptor_heap_pipe.gp_ci_.layout = VK_NULL_HANDLE;
    descriptor_heap_pipe.gp_ci_.stageCount = 2u;
    descriptor_heap_pipe.gp_ci_.pStages = stages;
    descriptor_heap_pipe.CreateGraphicsPipeline(false);

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, regular_pipe);
    vk::CmdBindDescriptorSets(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout, 0u, 1u, &descriptor_set.set_, 0u,
                              nullptr);
    vk::CmdDraw(m_command_buffer, 1u, 1u, 0u, 0u);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptor_heap_pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdDraw(m_command_buffer, 1u, 1u, 1u, 0u);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, regular_pipe);
    vk::CmdBindDescriptorSets(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout, 0u, 1u, &descriptor_set.set_, 0u,
                              nullptr);
    vk::CmdDraw(m_command_buffer, 1u, 1u, 2u, 0u);

    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        uint32_t* data = static_cast<uint32_t*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(data[i], 1u);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, SamplerInheritance) {
    TEST_DESCRIPTION("Validate that inherited ranges match primary buffer");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateSamplerHeap(heap_props.samplerDescriptorSize * 2);

    vkt::CommandBuffer secondary(*m_device, m_command_pool, VK_COMMAND_BUFFER_LEVEL_SECONDARY);

    VkBindHeapInfoEXT bind_info = vku::InitStructHelper();
    bind_info.heapRange = desc_heap.sampler_heap_.AddressRange();
    bind_info.reservedRangeOffset = 0;
    bind_info.reservedRangeSize = heap_props.minSamplerHeapReservedRange;

    VkCommandBufferInheritanceDescriptorHeapInfoEXT inh_desc_heap_info = vku::InitStructHelper();
    inh_desc_heap_info.pSamplerHeapBindInfo = &bind_info;

    VkCommandBufferInheritanceInfo inh = vku::InitStructHelper(&inh_desc_heap_info);
    VkCommandBufferBeginInfo cbbi = vku::InitStructHelper();
    cbbi.pInheritanceInfo = &inh;

    secondary.Begin(&cbbi);
    secondary.End();

    m_command_buffer.Begin();
    vk::CmdBindSamplerHeapEXT(m_command_buffer, &bind_info);
    vk::CmdExecuteCommands(m_command_buffer, 1, &secondary.handle());
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, SecondaryCmdBufferMixHeap) {
    TEST_DESCRIPTION("https://gitlab.khronos.org/Tracker/vk-gl-cts/-/issues/6662#note_613576");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;
    desc_heap.CreateResourceHeap(resource_stride, true);
    desc_heap.CreateSamplerHeap(heap_props.samplerDescriptorSize, true);

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D tex;
        void main() {
            vec4 data = texture(tex, vec2(0.5f));
        }
    )glsl";
    VkDescriptorSetAndBindingMappingEXT mapping = MakeSetAndBindingMappingEXT(0, 0);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping.sourceData.constantOffset.heapOffset = (uint32_t)heap_props.minResourceHeapReservedRange;
    mapping.sourceData.constantOffset.samplerHeapOffset = (uint32_t)heap_props.minSamplerHeapReservedRange;
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    VkBindHeapInfoEXT sampler_bind_info = vku::InitStructHelper();
    sampler_bind_info.heapRange = desc_heap.sampler_heap_.AddressRange();
    sampler_bind_info.reservedRangeOffset = 0;
    sampler_bind_info.reservedRangeSize = heap_props.minSamplerHeapReservedRange;
    VkCommandBufferInheritanceDescriptorHeapInfoEXT inh_desc_heap_info = vku::InitStructHelper();
    inh_desc_heap_info.pSamplerHeapBindInfo = &sampler_bind_info;
    VkCommandBufferInheritanceInfo inh = vku::InitStructHelper(&inh_desc_heap_info);
    VkCommandBufferBeginInfo cbbi = vku::InitStructHelper();
    cbbi.pInheritanceInfo = &inh;

    vkt::CommandBuffer secondary(*m_device, m_command_pool, VK_COMMAND_BUFFER_LEVEL_SECONDARY);
    secondary.Begin(&cbbi);
    VkBindHeapInfoEXT resource_bind_info = vku::InitStructHelper();
    resource_bind_info.heapRange = desc_heap.resource_heap_.AddressRange();
    resource_bind_info.reservedRangeOffset = 0;
    resource_bind_info.reservedRangeSize = heap_props.minResourceHeapReservedRange;
    vk::CmdBindResourceHeapEXT(secondary, &resource_bind_info);
    vk::CmdBindPipeline(secondary, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(secondary, 1u, 1u, 1u);
    secondary.End();

    m_command_buffer.Begin();
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdExecuteCommands(m_command_buffer, 1, &secondary.handle());
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, ResourceInheritance) {
    TEST_DESCRIPTION("Validate that inherited ranges match primary buffer");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize * 2);

    VkBindHeapInfoEXT bind_info = vku::InitStructHelper();
    bind_info.heapRange = desc_heap.resource_heap_.AddressRange();
    bind_info.reservedRangeOffset = 0;
    bind_info.reservedRangeSize = heap_props.minResourceHeapReservedRange;

    vkt::CommandBuffer secondary(*m_device, m_command_pool, VK_COMMAND_BUFFER_LEVEL_SECONDARY);

    VkCommandBufferInheritanceDescriptorHeapInfoEXT inh_desc_heap_info = vku::InitStructHelper();
    inh_desc_heap_info.pResourceHeapBindInfo = &bind_info;

    VkCommandBufferInheritanceInfo inh = vku::InitStructHelper(&inh_desc_heap_info);
    VkCommandBufferBeginInfo cbbi = vku::InitStructHelper();
    cbbi.pInheritanceInfo = &inh;

    secondary.Begin(&cbbi);
    secondary.End();

    m_command_buffer.Begin();

    vk::CmdBindResourceHeapEXT(m_command_buffer, &bind_info);
    vk::CmdExecuteCommands(m_command_buffer, 1, &secondary.handle());

    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, Sampler) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    vkt::DescriptorHeapEXT desc_heap(*this);
    const VkDeviceSize resource_stride = std::max(heap_props.imageDescriptorSize, heap_props.bufferDescriptorSize);
    desc_heap.CreateResourceHeap(resource_stride * 2);

    const VkDeviceSize image_offset = 0;
    const VkDeviceSize buffer_offset = resource_stride;

    vkt::Buffer buffer(*m_device, sizeof(float) * 4u, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    vkt::Image image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    desc_heap.WriteBufferDescriptorAtOffset(buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, buffer_offset);
    desc_heap.WriteImageDescriptorAtOffset(image, image_offset);

    desc_heap.CreateSamplerHeap(heap_props.samplerDescriptorSize);
    desc_heap.WriteSamplerDescriptor();

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform texture2D tex;
        layout(set = 0, binding = 1) uniform sampler sampl;
        layout(set = 1, binding = 0) buffer ssbo {
            vec4 data;
        };
        void main() {
            data = texture(sampler2D(tex, sampl), vec2(0.5f));
        }
    )glsl";

    VkDescriptorSetAndBindingMappingEXT mappings[3];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_SAMPLED_IMAGE_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(image_offset);
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1, 1, VK_SPIRV_RESOURCE_TYPE_SAMPLER_BIT_EXT);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = 0;
    mappings[2] = MakeSetAndBindingMappingEXT(1, 0);
    mappings[2].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[2].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(buffer_offset);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 3u;
    mapping_info.pMappings = mappings;
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkClearColorValue color = {{0.2f, 0.4f, 0.6f, 0.8f}};
    VkImageSubresourceRange sub_range = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    vk::CmdClearColorImage(m_command_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1u, &sub_range);

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdDispatch(m_command_buffer, 1u, 1u, 1u);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        float* data = static_cast<float*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 4; ++i) {
            ASSERT_NEAR(data[i], color.float32[i], 0.0001f);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, CombinedImageSampler) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    const VkDeviceSize image_offset = 0u;
    const VkDeviceSize buffer_offset = Align(heap_props.imageDescriptorSize, heap_props.resourceHeapAlignment);
    desc_heap.CreateResourceHeap(buffer_offset + heap_props.bufferDescriptorSize);
    desc_heap.CreateSamplerHeap(heap_props.samplerDescriptorSize);

    vkt::Buffer buffer(*m_device, sizeof(float) * 4u, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    vkt::Image image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);

    desc_heap.WriteImageDescriptorAtOffset(image, image_offset);
    desc_heap.WriteBufferDescriptorAtOffset(buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, buffer_offset);
    desc_heap.WriteSamplerDescriptor();

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D tex;
        layout(set = 1, binding = 0) buffer ssbo {
            vec4 data;
        };
        void main() {
            data = texture(tex, vec2(0.5f));
        }
    )glsl";

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = 0;
    mappings[0].sourceData.constantOffset.samplerHeapOffset = 0;
    mappings[1] = MakeSetAndBindingMappingEXT(1, 0);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset = {};
    mappings[1].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(buffer_offset);

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;

    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkClearColorValue color = {{0.2f, 0.4f, 0.6f, 0.8f}};
    VkImageSubresourceRange sub_range = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    vk::CmdClearColorImage(m_command_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1u, &sub_range);

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdDispatch(m_command_buffer, 1u, 1u, 1u);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        float* data = static_cast<float*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 4; ++i) {
            ASSERT_NEAR(data[i], color.float32[i], 0.0001f);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, UseCombinedImageSamplerIndexPushIndex) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.imageDescriptorSize * 3);
    desc_heap.CreateSamplerHeap(heap_props.samplerDescriptorSize * 3);

    vkt::Buffer buffer(*m_device, sizeof(float) * 4u, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    vkt::Image image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    desc_heap.WriteImageDescriptorAtOffset(image, heap_props.imageDescriptorSize);
    desc_heap.WriteSamplerDescriptorAtOffset(nullptr, heap_props.samplerDescriptorSize * 2);

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D tex;
        layout(set = 1, binding = 0) buffer ssbo {
            vec4 data;
        };
        void main() {
            data = texture(tex, vec2(0.5f));
        }
    )glsl";

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_PUSH_INDEX_EXT;
    mappings[0].sourceData.pushIndex.heapOffset = 0;
    mappings[0].sourceData.pushIndex.pushOffset = 8;
    mappings[0].sourceData.pushIndex.heapIndexStride = (uint32_t)heap_props.imageDescriptorSize;
    mappings[0].sourceData.pushIndex.useCombinedImageSamplerIndex = true;
    mappings[0].sourceData.pushIndex.samplerPushOffset = 1;  // bogus, but ignored
    mappings[0].sourceData.pushIndex.samplerHeapIndexStride = (uint32_t)heap_props.samplerDescriptorSize;
    mappings[1] = MakeSetAndBindingMappingEXT(1, 0);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_ADDRESS_EXT;
    mappings[1].sourceData.pushAddressOffset = 0;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();

    VkDeviceAddress ssbo_address = buffer.Address();
    m_command_buffer.PushDataEXT(0, sizeof(VkDeviceAddress), &ssbo_address);

    uint32_t image_index = 1;
    uint32_t sampler_index = 2;
    uint32_t combined_index = (image_index & 0xfffff) | ((sampler_index & 0xfff) << 20);
    m_command_buffer.PushDataEXT(8, sizeof(uint32_t), &combined_index);

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearColorValue color = {{0.2f, 0.4f, 0.6f, 0.8f}};
    VkImageSubresourceRange sub_range = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    vk::CmdClearColorImage(m_command_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1u, &sub_range);
    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdDispatch(m_command_buffer, 1u, 1u, 1u);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        float* data = static_cast<float*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 4; ++i) {
            ASSERT_NEAR(data[i], color.float32[i], 0.0001f);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, UseCombinedImageSamplerIndexIndirectIndex) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.imageDescriptorSize * 3);
    desc_heap.CreateSamplerHeap(heap_props.samplerDescriptorSize * 3);

    vkt::Buffer buffer(*m_device, sizeof(float) * 4u, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    vkt::Image image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    desc_heap.WriteImageDescriptorAtOffset(image, heap_props.imageDescriptorSize);
    desc_heap.WriteSamplerDescriptorAtOffset(nullptr, heap_props.samplerDescriptorSize * 2);

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D tex;
        layout(set = 1, binding = 0) buffer ssbo {
            vec4 data;
        };
        void main() {
            data = texture(tex, vec2(0.5f));
        }
    )glsl";

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_EXT;
    mappings[0].sourceData.indirectIndex.heapOffset = 0;
    mappings[0].sourceData.indirectIndex.pushOffset = 8;
    mappings[0].sourceData.indirectIndex.addressOffset = 4;
    mappings[0].sourceData.indirectIndex.heapIndexStride = (uint32_t)heap_props.imageDescriptorSize;
    mappings[0].sourceData.indirectIndex.useCombinedImageSamplerIndex = true;
    mappings[0].sourceData.indirectIndex.samplerAddressOffset = 1;  // bogus, but ignored
    mappings[0].sourceData.indirectIndex.samplerPushOffset = 1;     // bogus, but ignored
    mappings[0].sourceData.indirectIndex.samplerHeapIndexStride = (uint32_t)heap_props.samplerDescriptorSize;
    mappings[1] = MakeSetAndBindingMappingEXT(1, 0);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_ADDRESS_EXT;
    mappings[1].sourceData.pushAddressOffset = 0;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();

    VkDeviceAddress ssbo_address = buffer.Address();
    m_command_buffer.PushDataEXT(0, sizeof(VkDeviceAddress), &ssbo_address);

    uint32_t image_index = 1;
    uint32_t sampler_index = 2;
    uint32_t combined_index = (image_index & 0xfffff) | ((sampler_index & 0xfff) << 20);
    vkt::Buffer indirect_buffer(*m_device, 64, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, vkt::device_address);
    uint32_t* indirect_data = (uint32_t*)indirect_buffer.Memory().Map();
    indirect_data[1] = combined_index;
    VkDeviceAddress indirect_address = indirect_buffer.Address();
    m_command_buffer.PushDataEXT(8, sizeof(VkDeviceAddress), &indirect_address);

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearColorValue color = {{0.2f, 0.4f, 0.6f, 0.8f}};
    VkImageSubresourceRange sub_range = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    vk::CmdClearColorImage(m_command_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1u, &sub_range);
    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdDispatch(m_command_buffer, 1u, 1u, 1u);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        float* data = static_cast<float*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 4; ++i) {
            ASSERT_NEAR(data[i], color.float32[i], 0.0001f);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, UseCombinedImageSamplerIndexIndirectIndexArray) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.imageDescriptorSize * 3);
    desc_heap.CreateSamplerHeap(heap_props.samplerDescriptorSize * 3);

    vkt::Buffer buffer(*m_device, sizeof(float) * 4u, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    vkt::Image image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);

    desc_heap.WriteImageDescriptorAtOffset(image, 0);
    desc_heap.WriteImageDescriptorAtOffset(image, heap_props.imageDescriptorSize);
    desc_heap.WriteSamplerDescriptorAtOffset(nullptr, heap_props.samplerDescriptorSize);
    desc_heap.WriteSamplerDescriptorAtOffset(nullptr, heap_props.samplerDescriptorSize * 2);

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D texArray[2];
        layout(set = 1, binding = 0) uniform sampler2D tex; // test non-array
        layout(set = 2, binding = 0) buffer ssbo {
            vec4 data;
            vec4 data2;
        };
        void main() {
            data = texture(texArray[0], vec2(0.5f)) + texture(texArray[1], vec2(0.5f));
            data2 = texture(tex, vec2(0.5f));
        }
    )glsl";

    VkDescriptorSetAndBindingMappingEXT mappings[3];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_ARRAY_EXT;
    mappings[0].sourceData.indirectIndexArray.heapOffset = 0;
    mappings[0].sourceData.indirectIndexArray.pushOffset = 8;
    mappings[0].sourceData.indirectIndexArray.addressOffset = 4;
    mappings[0].sourceData.indirectIndexArray.heapIndexStride = (uint32_t)heap_props.imageDescriptorSize;
    mappings[0].sourceData.indirectIndexArray.useCombinedImageSamplerIndex = true;
    mappings[0].sourceData.indirectIndexArray.samplerAddressOffset = 1;  // bogus, but ignored
    mappings[0].sourceData.indirectIndexArray.samplerPushOffset = 1;     // bogus, but ignored
    mappings[0].sourceData.indirectIndexArray.samplerHeapIndexStride = (uint32_t)heap_props.samplerDescriptorSize;
    mappings[1] = mappings[0];
    mappings[1].descriptorSet = 1;
    mappings[2] = MakeSetAndBindingMappingEXT(2, 0);
    mappings[2].source = VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_ADDRESS_EXT;
    mappings[2].sourceData.pushAddressOffset = 0;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 3u;
    mapping_info.pMappings = mappings;
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();

    VkDeviceAddress ssbo_address = buffer.Address();
    m_command_buffer.PushDataEXT(0, sizeof(VkDeviceAddress), &ssbo_address);

    uint32_t image0_index = 1;
    uint32_t image1_index = 0;
    uint32_t sampler0_index = 1;
    uint32_t sampler1_index = 2;
    uint32_t combined0_index = (image0_index & 0xfffff) | ((sampler0_index & 0xfff) << 20);
    uint32_t combined1_index = (image1_index & 0xfffff) | ((sampler1_index & 0xfff) << 20);
    vkt::Buffer indirect_buffer(*m_device, 64, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, vkt::device_address);
    uint32_t* indirect_data = (uint32_t*)indirect_buffer.Memory().Map();
    indirect_data[1] = combined0_index;
    indirect_data[2] = combined1_index;
    VkDeviceAddress indirect_address = indirect_buffer.Address();
    m_command_buffer.PushDataEXT(8, sizeof(VkDeviceAddress), &indirect_address);

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearColorValue color = {{0.2f, 0.4f, 0.6f, 0.8f}};
    VkImageSubresourceRange sub_range = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    vk::CmdClearColorImage(m_command_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1u, &sub_range);
    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdDispatch(m_command_buffer, 1u, 1u, 1u);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        float* data = static_cast<float*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 4; ++i) {
            ASSERT_NEAR(data[i], (color.float32[i] * 2), 0.0001f);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, EmbeddedSampler) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    vkt::DescriptorHeapEXT desc_heap(*this);
    const VkDeviceSize image_offset = 0u;
    const VkDeviceSize buffer_offset = Align(heap_props.imageDescriptorSize, heap_props.resourceHeapAlignment);
    desc_heap.CreateResourceHeap(buffer_offset + heap_props.bufferDescriptorSize);
    desc_heap.CreateSamplerHeap(heap_props.samplerDescriptorSize, false, true);

    vkt::Buffer buffer(*m_device, sizeof(float) * 4u, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    vkt::Image image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    desc_heap.WriteBufferDescriptorAtOffset(buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, buffer_offset);
    desc_heap.WriteImageDescriptorAtOffset(image, image_offset);

    VkSamplerCreateInfo sampler_info = SafeSaneSamplerCreateInfo();

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform texture2D tex;
        layout(set = 0, binding = 1) uniform sampler sampl;
        layout(set = 1, binding = 0) buffer ssbo {
            vec4 data;
        };
        void main() {
            data = texture(sampler2D(tex, sampl), vec2(0.5f));
        }
    )glsl";

    VkDescriptorSetAndBindingMappingEXT mappings[3];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_SAMPLED_IMAGE_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset = {};
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1, 1, VK_SPIRV_RESOURCE_TYPE_SAMPLER_BIT_EXT);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.pEmbeddedSampler = &sampler_info;
    // ignored
    mappings[1].sourceData.constantOffset.heapOffset = 999;
    mappings[1].sourceData.constantOffset.heapArrayStride = 999;
    mappings[1].sourceData.constantOffset.samplerHeapOffset = 999;
    mappings[1].sourceData.constantOffset.samplerHeapArrayStride = 999;
    mappings[2] = MakeSetAndBindingMappingEXT(1, 0);
    mappings[2].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[2].sourceData.constantOffset = {};
    mappings[2].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(buffer_offset);

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 3u;
    mapping_info.pMappings = mappings;

    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkClearColorValue color = {{0.2f, 0.4f, 0.6f, 0.8f}};
    VkImageSubresourceRange sub_range = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    vk::CmdClearColorImage(m_command_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1u, &sub_range);

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdDispatch(m_command_buffer, 1u, 1u, 1u);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        float* data = static_cast<float*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 4; ++i) {
            ASSERT_NEAR(data[i], color.float32[i], 0.0001f);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, EmbeddedSamplerNoBoundHeap) {
    TEST_DESCRIPTION("https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/11558");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    const VkDeviceSize buffer_offset = 0u;
    const VkDeviceSize image_offset = Align(heap_props.bufferDescriptorSize, heap_props.resourceHeapAlignment);
    desc_heap.CreateResourceHeap(image_offset + heap_props.imageDescriptorSize);

    vkt::Buffer ssbo_buffer(*m_device, 32, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);
    vkt::Image image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);

    desc_heap.WriteBufferDescriptorAtOffset(ssbo_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, buffer_offset);
    desc_heap.WriteImageDescriptorAtOffset(image, image_offset);

    VkDescriptorSetAndBindingMappingEXT mappings[3];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = (uint32_t)buffer_offset;

    VkSamplerCreateInfo embedded_sampler = SafeSaneSamplerCreateInfo();
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.pEmbeddedSampler = &embedded_sampler;

    mappings[2] = MakeSetAndBindingMappingEXT(0, 2);
    mappings[2].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[2].sourceData.constantOffset.heapOffset = (uint32_t)image_offset;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 3;
    mapping_info.pMappings = mappings;

    char const* cs_source = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) buffer Output { int result[]; };
        layout(set = 0, binding = 1) uniform sampler samp;
        layout(set = 0, binding = 2) uniform texture2D tex;
        void main() {
            ivec2 uv = ivec2(gl_GlobalInvocationID.xy);
            vec2 texCoord = vec2(gl_GlobalInvocationID.xy) / 1.0;
            vec4 color = texture(sampler2D(tex, samp), texCoord);
            result[gl_LocalInvocationIndex] = int(color.r);
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    // Don't need to call vkCmdBindSamplerHeapEXT if only using embedded
    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_errorMonitor->VerifyFound();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, WriteDescriptorsAdjacentRanges) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    const size_t sampler_size = static_cast<size_t>(heap_props.samplerDescriptorSize);
    const size_t buffer_desc_size = static_cast<size_t>(heap_props.bufferDescriptorSize);
    std::vector<uint8_t> data(std::max(sampler_size, buffer_desc_size) * 3);

    const VkSamplerCreateInfo sampler_cis[3] = {SafeSaneSamplerCreateInfo(), SafeSaneSamplerCreateInfo(),
                                                SafeSaneSamplerCreateInfo()};
    VkHostAddressRangeEXT sampler_descriptors[3] = {
        {data.data() + sampler_size * 2, sampler_size}, {data.data(), sampler_size}, {data.data() + sampler_size, sampler_size}};
    vk::WriteSamplerDescriptorsEXT(device(), 3u, sampler_cis, sampler_descriptors);

    vkt::Buffer buffer(*m_device, 256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);
    const VkDeviceAddressRangeEXT address_range = buffer.AddressRange();

    VkResourceDescriptorInfoEXT resource_infos[3];
    for (VkResourceDescriptorInfoEXT& resource_info : resource_infos) {
        resource_info = vku::InitStructHelper();
        resource_info.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        resource_info.data.pAddressRange = &address_range;
    }
    VkHostAddressRangeEXT resource_descriptors[3] = {{data.data() + buffer_desc_size, buffer_desc_size},
                                                     {data.data() + buffer_desc_size * 2, buffer_desc_size},
                                                     {data.data(), buffer_desc_size}};
    vk::WriteResourceDescriptorsEXT(device(), 3u, resource_infos, resource_descriptors);
}

TEST_F(PositiveDescriptorHeapEXT, MappingSourceHeapWithPushIndex) {
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    const uint32_t push_data_offset = 8u;
    const uint32_t push_offset = 4u;
    const uint32_t heap_offset = 3u;
    const VkDeviceSize offset = heap_props.bufferDescriptorSize * (push_offset + heap_offset);
    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(offset + resource_stride);

    vkt::Buffer buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    desc_heap.WriteBufferDescriptorAtOffset(buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, offset);

    VkDescriptorSetAndBindingMappingEXT mapping =
        MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_PUSH_INDEX_EXT;
    mapping.sourceData.pushIndex = {};
    mapping.sourceData.pushIndex.heapOffset = heap_offset * static_cast<uint32_t>(heap_props.bufferDescriptorSize);
    mapping.sourceData.pushIndex.pushOffset = push_data_offset;
    mapping.sourceData.pushIndex.heapIndexStride = static_cast<uint32_t>(heap_props.bufferDescriptorSize);

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    char const* vert_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) buffer Data {
            uvec4 data;
        };
        void main() {
            data[gl_VertexIndex] = 1u;
            gl_Position = vec4(1.0f);
            gl_PointSize = 1.0f;
        }
    )glsl";

    VkShaderObj vert_module = VkShaderObj(*m_device, vert_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj frag_module = VkShaderObj(*m_device, kFragmentMinimalGlsl, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkPipelineShaderStageCreateInfo stages[2];
    stages[0] = vert_module.GetStageCreateInfo(&mapping_info);
    stages[1] = frag_module.GetStageCreateInfo();

    vkt::HeapGraphicsPipelineEXT descriptor_heap_pipe(*this, stages, 2);

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptor_heap_pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    m_command_buffer.PushDataEXT(push_data_offset, sizeof(uint32_t), &push_offset);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);

    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        uint32_t* data = static_cast<uint32_t*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(data[i], 1u);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, MappingSourceHeapWithIndirectIndex) {
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    const VkDeviceSize offset = heap_props.bufferDescriptorSize * 7u;
    const uint32_t push_offset = 8u;
    const uint32_t address_offset = 16u;
    vkt::Buffer heap_index(*m_device, sizeof(uint32_t) + address_offset, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR,
                           vkt::device_address);
    uint32_t* heap_index_data = static_cast<uint32_t*>(heap_index.Memory().Map());
    heap_index_data[address_offset / sizeof(uint32_t)] = static_cast<uint32_t>(offset / heap_props.bufferDescriptorSize);

    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(offset + resource_stride);

    vkt::Buffer buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    desc_heap.WriteBufferDescriptorAtOffset(buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, offset);

    VkDescriptorSetAndBindingMappingEXT mapping =
        MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_EXT;
    mapping.sourceData.indirectIndex = {};
    mapping.sourceData.indirectIndex.heapOffset = 0u;
    mapping.sourceData.indirectIndex.pushOffset = push_offset;
    mapping.sourceData.indirectIndex.addressOffset = address_offset;
    mapping.sourceData.indirectIndex.heapIndexStride = static_cast<uint32_t>(heap_props.bufferDescriptorSize);
    mapping.sourceData.indirectIndex.heapArrayStride = static_cast<uint32_t>(heap_props.bufferDescriptorSize);

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    char const* vert_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) buffer Data {
            uvec4 data;
        };
        void main() {
            data[gl_VertexIndex] = 1u;
            gl_Position = vec4(1.0f);
            gl_PointSize = 1.0f;
        }
    )glsl";

    VkShaderObj vert_module = VkShaderObj(*m_device, vert_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj frag_module = VkShaderObj(*m_device, kFragmentMinimalGlsl, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkPipelineShaderStageCreateInfo stages[2];
    stages[0] = vert_module.GetStageCreateInfo(&mapping_info);
    stages[1] = frag_module.GetStageCreateInfo();

    vkt::HeapGraphicsPipelineEXT descriptor_heap_pipe(*this, stages, 2);

    VkDeviceAddress heap_index_address = heap_index.Address();

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptor_heap_pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    m_command_buffer.PushDataEXT(push_offset, sizeof(heap_index_address), &heap_index_address);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);

    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        uint32_t* data = static_cast<uint32_t*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(data[i], 1u);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, MappingSourceHeapWithIndirectIndexArray) {
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    const VkDeviceSize offset = heap_props.bufferDescriptorSize * 7u;
    const uint32_t push_offset = 8u;
    const uint32_t address_offset = 16u;
    vkt::Buffer heap_index(*m_device, sizeof(uint32_t) + address_offset, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR,
                           vkt::device_address);
    uint32_t* heap_index_data = static_cast<uint32_t*>(heap_index.Memory().Map());
    heap_index_data[address_offset / sizeof(uint32_t)] = static_cast<uint32_t>(offset / heap_props.bufferDescriptorSize);

    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(offset + resource_stride);

    vkt::Buffer buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    desc_heap.WriteBufferDescriptorAtOffset(buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, offset);

    VkDescriptorSetAndBindingMappingEXT mapping =
        MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_ARRAY_EXT;
    mapping.sourceData.indirectIndexArray = {};
    mapping.sourceData.indirectIndexArray.heapOffset = 0u;
    mapping.sourceData.indirectIndexArray.pushOffset = push_offset;
    mapping.sourceData.indirectIndexArray.addressOffset = address_offset;
    mapping.sourceData.indirectIndexArray.heapIndexStride = static_cast<uint32_t>(heap_props.bufferDescriptorSize);

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    char const* vert_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) buffer Data {
            uvec4 data;
        };
        void main() {
            data[gl_VertexIndex] = 1u;
            gl_Position = vec4(1.0f);
            gl_PointSize = 1.0f;
        }
    )glsl";

    VkShaderObj vert_module = VkShaderObj(*m_device, vert_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj frag_module = VkShaderObj(*m_device, kFragmentMinimalGlsl, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkPipelineShaderStageCreateInfo stages[2];
    stages[0] = vert_module.GetStageCreateInfo(&mapping_info);
    stages[1] = frag_module.GetStageCreateInfo();

    vkt::HeapGraphicsPipelineEXT descriptor_heap_pipe(*this, stages, 2);

    VkDeviceAddress heap_index_address = heap_index.Address();

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptor_heap_pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    m_command_buffer.PushDataEXT(push_offset, sizeof(heap_index_address), &heap_index_address);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);

    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        uint32_t* data = static_cast<uint32_t*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(data[i], 1u);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, MappingSourceHeapData) {
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    // Heap will look like
    // [ padding, read_data, padding, write_data descriptor]
    const uint32_t read_data_alignment = static_cast<uint32_t>(physDevProps_.limits.minUniformBufferOffsetAlignment);

    vkt::DescriptorHeapEXT desc_heap(*this);
    // large enought to hold everything
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize * 8);

    uint32_t* read_data = reinterpret_cast<uint32_t*>(desc_heap.resource_heap_data_ + read_data_alignment);
    for (uint32_t i = 0; i < 4; ++i) {
        read_data[i] = i + 1;
    }

    const VkDeviceSize write_data_offset = heap_props.bufferDescriptorSize * 4;
    vkt::Buffer write_buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);
    desc_heap.WriteBufferDescriptorAtOffset(write_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, write_data_offset);

    const uint32_t push_data_offset = 48u;
    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_RESOURCE_HEAP_DATA_EXT;
    mappings[0].sourceData.heapData.heapOffset = 0;
    mappings[0].sourceData.heapData.pushOffset = push_data_offset;
    mappings[1] = MakeSetAndBindingMappingEXT(1, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(write_data_offset);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;

    char const* vert_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform ReadData {
            // use vec4 as quick way to get scalar layout
            uvec4 read_data;
        };
        layout(set = 1, binding = 0) buffer WriteData {
            uvec4 write_data;
        };
        void main() {
            if (gl_VertexIndex == 0) {
                write_data[0] = read_data[0];
                write_data[1] = read_data[1];
                write_data[2] = read_data[2];
            }
            gl_Position = vec4(1.0f);
            gl_PointSize = 1.0f;
        }
    )glsl";

    VkShaderObj vert_module = VkShaderObj(*m_device, vert_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj frag_module = VkShaderObj(*m_device, kFragmentMinimalGlsl, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkPipelineShaderStageCreateInfo stages[2];
    stages[0] = vert_module.GetStageCreateInfo(&mapping_info);
    stages[1] = frag_module.GetStageCreateInfo();

    vkt::HeapGraphicsPipelineEXT descriptor_heap_pipe(*this, stages, 2);

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptor_heap_pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    m_command_buffer.PushDataEXT(push_data_offset, sizeof(read_data_alignment), &read_data_alignment);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);

    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        uint32_t* write_data = static_cast<uint32_t*>(write_buffer.Memory().Map());
        for (uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(write_data[i], read_data[i]);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, MappingSourcePushData) {
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    vkt::Buffer write_buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);

    const uint32_t read_offset = 48u;
    const VkDeviceSize write_offset = Align(read_offset + heap_props.bufferDescriptorSize * 7u, heap_props.bufferDescriptorSize);
    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(write_offset + resource_stride);
    desc_heap.WriteBufferDescriptorAtOffset(write_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, write_offset);

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_DATA_EXT;
    mappings[0].sourceData.pushDataOffset = static_cast<uint32_t>(read_offset);
    mappings[1] = MakeSetAndBindingMappingEXT(1, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(write_offset);
    mappings[1].sourceData.constantOffset.heapArrayStride = 0u;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;

    char const* vert_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform ReadData {
            uvec4 read_data;
        };
        layout(set = 1, binding = 0) buffer WriteData {
            uvec4 write_data;
        };
        void main() {
            if (gl_VertexIndex == 0) {
                write_data[0] = read_data[0];
                write_data[1] = read_data[1];
                write_data[2] = read_data[2];
            }
            gl_Position = vec4(1.0f);
            gl_PointSize = 1.0f;
        }
    )glsl";

    VkShaderObj vert_module = VkShaderObj(*m_device, vert_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj frag_module = VkShaderObj(*m_device, kFragmentMinimalGlsl, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkPipelineShaderStageCreateInfo stages[2];
    stages[0] = vert_module.GetStageCreateInfo(&mapping_info);
    stages[1] = frag_module.GetStageCreateInfo();

    vkt::HeapGraphicsPipelineEXT descriptor_heap_pipe(*this, stages, 2);

    uint32_t read_data[4];
    for (uint32_t i = 0; i < 4; ++i) {
        read_data[i] = i + 1;
    }

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptor_heap_pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    m_command_buffer.PushDataEXT(read_offset, sizeof(uint32_t) * 4, read_data);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);

    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        uint32_t* write_data = static_cast<uint32_t*>(write_buffer.Memory().Map());
        for (uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(write_data[i], read_data[i]);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, MappingSourcePushAddress) {
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    vkt::Buffer read_buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_2_UNIFORM_BUFFER_BIT_KHR, vkt::device_address);
    uint32_t* read_data = static_cast<uint32_t*>(read_buffer.Memory().Map());
    for (uint32_t i = 0; i < 4; ++i) {
        read_data[i] = i + 1;
    }
    vkt::Buffer write_buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);

    const uint32_t read_offset = 48u;
    const VkDeviceSize write_offset = Align(read_offset + heap_props.bufferDescriptorSize * 7u, heap_props.bufferDescriptorSize);
    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(write_offset + resource_stride);
    desc_heap.WriteBufferDescriptorAtOffset(write_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, write_offset);

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_ADDRESS_EXT;
    mappings[0].sourceData.pushAddressOffset = static_cast<uint32_t>(read_offset);
    mappings[1] = MakeSetAndBindingMappingEXT(1, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(write_offset);
    mappings[1].sourceData.constantOffset.heapArrayStride = 0u;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;

    char const* vert_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform ReadData {
            uvec4 read_data;
        };
        layout(set = 1, binding = 0) buffer WriteData {
            uvec4 write_data;
        };
        void main() {
            if (gl_VertexIndex == 0) {
                write_data[0] = read_data[0];
                write_data[1] = read_data[1];
                write_data[2] = read_data[2];
            }
            gl_Position = vec4(1.0f);
            gl_PointSize = 1.0f;
        }
    )glsl";

    VkShaderObj vert_module = VkShaderObj(*m_device, vert_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj frag_module = VkShaderObj(*m_device, kFragmentMinimalGlsl, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkPipelineShaderStageCreateInfo stages[2];
    stages[0] = vert_module.GetStageCreateInfo(&mapping_info);
    stages[1] = frag_module.GetStageCreateInfo();

    vkt::HeapGraphicsPipelineEXT descriptor_heap_pipe(*this, stages, 2);

    VkDeviceAddress read_address = read_buffer.Address();

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptor_heap_pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    m_command_buffer.PushDataEXT(read_offset, sizeof(read_address), &read_address);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);

    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        uint32_t* write_data = static_cast<uint32_t*>(write_buffer.Memory().Map());
        for (uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(write_data[i], read_data[i]);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, MappingSourceIndirectAddress) {
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    const uint32_t read_offset = 48u;
    const uint32_t indirect_offset = 288u;

    vkt::Buffer read_buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_2_UNIFORM_BUFFER_BIT_KHR, vkt::device_address);
    uint32_t* read_data = static_cast<uint32_t*>(read_buffer.Memory().Map());
    for (uint32_t i = 0; i < 4; ++i) {
        read_data[i] = i + 1;
    }
    vkt::Buffer write_buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    vkt::Buffer indirect_buffer(*m_device, 512, VK_BUFFER_USAGE_2_UNIFORM_BUFFER_BIT_KHR, vkt::device_address);
    uint8_t* indirect_data = static_cast<uint8_t*>(indirect_buffer.Memory().Map());
    VkDeviceAddress* indirect_data_address = reinterpret_cast<VkDeviceAddress*>(indirect_data + indirect_offset);
    *indirect_data_address = read_buffer.Address();

    const VkDeviceSize write_offset = Align(read_offset + heap_props.bufferDescriptorSize * 7u, heap_props.bufferDescriptorSize);
    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(write_offset + resource_stride);
    desc_heap.WriteBufferDescriptorAtOffset(write_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, write_offset);

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_INDIRECT_ADDRESS_EXT;
    mappings[0].sourceData.indirectAddress.pushOffset = static_cast<uint32_t>(read_offset);
    mappings[0].sourceData.indirectAddress.addressOffset = static_cast<uint32_t>(indirect_offset);
    mappings[1] = MakeSetAndBindingMappingEXT(1, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(write_offset);
    mappings[1].sourceData.constantOffset.heapArrayStride = 0u;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;

    char const* vert_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform ReadData {
            uvec4 read_data;
        };
        layout(set = 1, binding = 0) buffer WriteData {
            uvec4 write_data;
        };
        void main() {
            if (gl_VertexIndex == 0) {
                write_data[0] = read_data[0];
                write_data[1] = read_data[1];
                write_data[2] = read_data[2];
            }
            gl_Position = vec4(1.0f);
            gl_PointSize = 1.0f;
        }
    )glsl";

    VkShaderObj vert_module = VkShaderObj(*m_device, vert_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj frag_module = VkShaderObj(*m_device, kFragmentMinimalGlsl, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkPipelineShaderStageCreateInfo stages[2];
    stages[0] = vert_module.GetStageCreateInfo(&mapping_info);
    stages[1] = frag_module.GetStageCreateInfo();

    vkt::HeapGraphicsPipelineEXT descriptor_heap_pipe(*this, stages, 2);

    VkDeviceAddress indirect_address = indirect_buffer.Address();

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptor_heap_pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    m_command_buffer.PushDataEXT(read_offset, sizeof(indirect_address), &indirect_address);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);

    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        uint32_t* write_data = static_cast<uint32_t*>(write_buffer.Memory().Map());
        for (uint32_t i = 0; i < 3; ++i) {
            ASSERT_EQ(write_data[i], read_data[i]);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, NestedResourceInheritance) {
    TEST_DESCRIPTION("Validate that inherited ranges match primary buffer");
    AddRequiredExtensions(VK_EXT_NESTED_COMMAND_BUFFER_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::nestedCommandBuffer);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize * 2);

    vkt::CommandBuffer secondary1(*m_device, m_command_pool, VK_COMMAND_BUFFER_LEVEL_SECONDARY);
    vkt::CommandBuffer secondary2(*m_device, m_command_pool, VK_COMMAND_BUFFER_LEVEL_SECONDARY);

    VkBindHeapInfoEXT bind_info = vku::InitStructHelper();
    bind_info.heapRange = desc_heap.resource_heap_.AddressRange();
    bind_info.reservedRangeOffset = desc_heap.GetResourceHeapReservedRangeOffset();
    bind_info.reservedRangeSize = heap_props.minResourceHeapReservedRange;

    VkCommandBufferInheritanceDescriptorHeapInfoEXT inh_desc_heap_info = vku::InitStructHelper();
    inh_desc_heap_info.pResourceHeapBindInfo = &bind_info;

    VkCommandBufferInheritanceInfo inh = vku::InitStructHelper(&inh_desc_heap_info);
    VkCommandBufferBeginInfo cbbi = vku::InitStructHelper();
    cbbi.pInheritanceInfo = &inh;

    secondary1.Begin(&cbbi);
    secondary1.End();

    secondary2.Begin(&cbbi);
    vk::CmdExecuteCommands(secondary2, 1, &secondary1.handle());
    secondary2.End();

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdExecuteCommands(m_command_buffer, 1, &secondary2.handle());
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, ConstantMemoryAccess) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    VkDescriptorSetAndBindingMappingEXT mapping =
        MakeZeroSetAndBindingMappingEXT(0, 0, VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_ADDRESS_EXT);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    char const* cs_source1 = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) buffer Data {
            uint data[];
        };
        void main() {
	        data[0] = 4u;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source1, SPV_ENV_VULKAN_1_0, &mapping_info);

    char const* cs_source2 = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) buffer Data {
            uint data[];
        };
        void main() {
            atomicExchange(data[0], 4u);
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe2(*m_device, cs_source2, SPV_ENV_VULKAN_1_0, &mapping_info);
}

TEST_F(PositiveDescriptorHeapEXT, ConstantImageMemoryAccess) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    VkDescriptorSetAndBindingMappingEXT mappings[3];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_SAMPLED_IMAGE_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_ARRAY_EXT;
    mappings[0].sourceData.indirectIndexArray = {};
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1, 1, VK_SPIRV_RESOURCE_TYPE_SAMPLER_BIT_EXT);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset = {};
    mappings[1].sourceData.constantOffset.heapOffset = 1024;
    mappings[2] = MakeSetAndBindingMappingEXT(1, 0);
    mappings[2].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[2].sourceData.constantOffset = {};
    mappings[2].sourceData.constantOffset.heapOffset = 2048;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 3u;
    mapping_info.pMappings = mappings;

    char const* cs_source = R"glsl(
        #version 450
        #extension GL_EXT_nonuniform_qualifier : enable
        layout(set = 0, binding = 0) uniform texture2D tex[];
        layout(set = 0, binding = 1) uniform sampler sampl;
        layout(set = 1, binding = 0) buffer ssbo {
	        vec4 data;
        };
        void main() {
	        data = texture(sampler2D(tex[7], sampl), vec2(0.5f));
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);
}

TEST_F(PositiveDescriptorHeapEXT, CmdPushData) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    std::vector<uint8_t> payload(static_cast<size_t>(heap_props.maxPushDataSize));

    VkPushDataInfoEXT push_data_info = vku::InitStructHelper();
    push_data_info.data.address = payload.data();

    m_command_buffer.Begin();

    push_data_info.offset = 0u;
    push_data_info.data.size = static_cast<size_t>(heap_props.maxPushDataSize);
    vk::CmdPushDataEXT(m_command_buffer, &push_data_info);

    push_data_info.offset = (uint32_t)heap_props.maxPushDataSize / 2u;
    push_data_info.data.size = static_cast<size_t>(heap_props.maxPushDataSize / 2u);
    vk::CmdPushDataEXT(m_command_buffer, &push_data_info);

    push_data_info.offset = (uint32_t)heap_props.maxPushDataSize - sizeof(uint32_t);
    push_data_info.data.size = sizeof(uint32_t);
    vk::CmdPushDataEXT(m_command_buffer, &push_data_info);

    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, PushDataUnusedStatic) {
    TEST_DESCRIPTION("https://gitlab.khronos.org/Tracker/vk-gl-cts/-/issues/6753");
    AddRequiredExtensions(VK_EXT_SCALAR_BLOCK_LAYOUT_EXTENSION_NAME);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize);

    VkDescriptorSetAndBindingMappingEXT mapping = MakeZeroSetAndBindingMappingEXT(0, 0);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1;
    mapping_info.pMappings = &mapping;

    char const* cs_source = R"glsl(
        #version 450
        #extension GL_EXT_scalar_block_layout : enable

        layout(push_constant, scalar) uniform PC {
            uint a;
            uint b;
            uint c;
            uint d;
        };
        layout(set = 0, binding = 0) buffer A { uint data; };
        void main() {
            data = b + c;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    uint8_t data[8];
    m_command_buffer.PushDataEXT(4, 8, data);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    // TODO - Remove this false positive
    // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12747
    m_errorMonitor->SetAllowedFailureMsg("VUID-vkCmdDispatch-None-11376");
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, PushDataUnusedStaticIndex) {
    TEST_DESCRIPTION("https://gitlab.khronos.org/Tracker/vk-gl-cts/-/issues/6753");
    AddRequiredExtensions(VK_EXT_SCALAR_BLOCK_LAYOUT_EXTENSION_NAME);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize);

    VkDescriptorSetAndBindingMappingEXT mapping = MakeZeroSetAndBindingMappingEXT(0, 0);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1;
    mapping_info.pMappings = &mapping;

    char const* cs_source = R"glsl(
        #version 450
        #extension GL_EXT_scalar_block_layout : enable

        layout(push_constant, scalar) uniform PC {
            uint a[4];
            uint b[4];
            uint c[4];
            uint d[4];
        };
        layout(set = 0, binding = 0) buffer A { uint data; };
        void main() {
            uint x = b[0];
            data = c[x];
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    uint8_t data[32];
    m_command_buffer.PushDataEXT(16, 32, data);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    // TODO - Remove this false positive
    // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12747
    m_errorMonitor->SetAllowedFailureMsg("VUID-vkCmdDispatch-None-11376");
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, PushDataUnusedDynamic) {
    TEST_DESCRIPTION("https://gitlab.khronos.org/Tracker/vk-gl-cts/-/issues/6753");
    AddRequiredExtensions(VK_EXT_SCALAR_BLOCK_LAYOUT_EXTENSION_NAME);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize);

    VkDescriptorSetAndBindingMappingEXT mapping = MakeZeroSetAndBindingMappingEXT(0, 0);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1;
    mapping_info.pMappings = &mapping;

    char const* cs_source = R"glsl(
        #version 450
        #extension GL_EXT_scalar_block_layout : enable

        layout(push_constant, scalar) uniform PC {
            uint a;
            uint b[4];
        };
        layout(set = 0, binding = 0) buffer A { uint data; };
        void main() {
            data = b[a];
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    uint8_t data[8];
    m_command_buffer.PushDataEXT(0, 8, data);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    // TODO - Remove this false positive
    // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12747
    m_errorMonitor->SetAllowedFailureMsg("VUID-vkCmdDispatch-None-11376");
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, PushDataUnusedHole) {
    TEST_DESCRIPTION("https://gitlab.khronos.org/Tracker/vk-gl-cts/-/issues/6753");
    AddRequiredExtensions(VK_EXT_SCALAR_BLOCK_LAYOUT_EXTENSION_NAME);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize);

    VkDescriptorSetAndBindingMappingEXT mapping = MakeZeroSetAndBindingMappingEXT(0, 0);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1;
    mapping_info.pMappings = &mapping;

    char const* cs_source = R"glsl(
        #version 450
        #extension GL_EXT_scalar_block_layout : enable

        layout(push_constant, scalar) uniform PC {
            uint a;
            layout(offset = 32) uint b;
        };
        layout(set = 0, binding = 0) buffer A { uint data; };
        void main() {
            data = a + b;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    uint32_t data = 0;
    m_command_buffer.PushDataEXT(0, sizeof(data), &data);
    m_command_buffer.PushDataEXT(32, sizeof(data), &data);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    // TODO - Remove this false positive
    // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12747
    m_errorMonitor->SetAllowedFailureMsg("VUID-vkCmdDispatch-None-11376");
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, PushDataUnusedStructStaticIndex) {
    TEST_DESCRIPTION("https://gitlab.khronos.org/Tracker/vk-gl-cts/-/issues/6753");
    AddRequiredExtensions(VK_EXT_SCALAR_BLOCK_LAYOUT_EXTENSION_NAME);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize);

    VkDescriptorSetAndBindingMappingEXT mapping = MakeZeroSetAndBindingMappingEXT(0, 0);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1;
    mapping_info.pMappings = &mapping;

    char const* cs_source = R"glsl(
        #version 450
        #extension GL_EXT_scalar_block_layout : enable

        struct Foo {
            uint  a;
            uvec4 b;
            uint  c;
        };

        layout(push_constant, scalar) uniform PC {
            Foo a[4]; // array stride 24
        };
        layout(set = 0, binding = 0) buffer A { uint data; };
        void main() {
            data = a[0].a + a[1].a;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_2, &mapping_info);

    m_command_buffer.Begin();
    uint32_t data = 0;
    m_command_buffer.PushDataEXT(0, sizeof(data), &data);
    m_command_buffer.PushDataEXT(24, sizeof(data), &data);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    // TODO - Remove this false positive
    // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12747
    m_errorMonitor->SetAllowedFailureMsg("VUID-vkCmdDispatch-None-11376");
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, PushDataUnusedChainedAccessChains) {
    TEST_DESCRIPTION("https://gitlab.khronos.org/Tracker/vk-gl-cts/-/issues/6753");
    AddRequiredExtensions(VK_EXT_SCALAR_BLOCK_LAYOUT_EXTENSION_NAME);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize);

    VkDescriptorSetAndBindingMappingEXT mapping = MakeZeroSetAndBindingMappingEXT(0, 0);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1;
    mapping_info.pMappings = &mapping;

    char const* cs_source = R"glsl(
               OpCapability Shader
          %2 = OpExtInstImport "GLSL.std.450"
               OpMemoryModel Logical GLSL450
               OpEntryPoint GLCompute %main "main" %_ %__0
               OpExecutionMode %main LocalSize 1 1 1
               OpDecorate %A Block
               OpMemberDecorate %A 0 Offset 0
               OpDecorate %_ Binding 0
               OpDecorate %_ DescriptorSet 0
               OpDecorate %_arr_uint_uint_4 ArrayStride 4
               OpDecorate %PC Block
               OpMemberDecorate %PC 0 Offset 0
               OpMemberDecorate %PC 1 Offset 4
       %void = OpTypeVoid
          %4 = OpTypeFunction %void
       %uint = OpTypeInt 32 0
          %A = OpTypeStruct %uint
%_ptr_StorageBuffer_A = OpTypePointer StorageBuffer %A
          %_ = OpVariable %_ptr_StorageBuffer_A StorageBuffer
        %int = OpTypeInt 32 1
      %int_0 = OpConstant %int 0
     %uint_4 = OpConstant %uint 4
%_arr_uint_uint_4 = OpTypeArray %uint %uint_4
         %PC = OpTypeStruct %uint %_arr_uint_uint_4
%_ptr_PushConstant_PC = OpTypePointer PushConstant %PC
        %__0 = OpVariable %_ptr_PushConstant_PC PushConstant
      %int_1 = OpConstant %int 1
%_ptr_PushConstant_arr = OpTypePointer PushConstant %_arr_uint_uint_4
%_ptr_PushConstant_uint = OpTypePointer PushConstant %uint
%_ptr_StorageBuffer_uint = OpTypePointer StorageBuffer %uint
       %main = OpFunction %void None %4
          %6 = OpLabel
  %array_ptr = OpAccessChain %_ptr_PushConstant_arr %__0 %int_1
         %20 = OpAccessChain %_ptr_PushConstant_uint %array_ptr %int_0
         %21 = OpLoad %uint %20
         %22 = OpAccessChain %_ptr_PushConstant_uint %array_ptr %int_1
         %23 = OpLoad %uint %22
         %24 = OpIAdd %uint %21 %23
         %26 = OpAccessChain %_ptr_StorageBuffer_uint %_ %int_0
               OpStore %26 %24
               OpReturn
               OpFunctionEnd
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_2, &mapping_info, SPV_SOURCE_ASM);

    m_command_buffer.Begin();
    uint32_t data = 0;
    m_command_buffer.PushDataEXT(0, sizeof(data), &data);
    m_command_buffer.PushDataEXT(24, sizeof(data), &data);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    // TODO - Remove this false positive
    // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12747
    m_errorMonitor->SetAllowedFailureMsg("VUID-vkCmdDispatch-None-11376");
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, DescriptorBufferInvalidating) {
    TEST_DESCRIPTION("https://gitlab.khronos.org/vulkan/vulkan/-/merge_requests/7504#note_616506");
    AddRequiredExtensions(VK_EXT_DESCRIPTOR_BUFFER_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::descriptorBuffer);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    vkt::Buffer descriptor_buffer(*m_device, 256u, VK_BUFFER_USAGE_RESOURCE_DESCRIPTOR_BUFFER_BIT_EXT, vkt::device_address);
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize * 2);

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = 0;
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = (uint32_t)heap_props.bufferDescriptorSize;
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2;
    mapping_info.pMappings = mappings;

    char const* cs_source = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) buffer A { uint a; };
        layout(set = 0, binding = 1) buffer B { uint b; };
        void main() {
            a = 2;
            b = 4;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);

    VkDescriptorBufferBindingInfoEXT descriptor_buffer_binding_info = vku::InitStructHelper();
    descriptor_buffer_binding_info.address = descriptor_buffer.Address();
    descriptor_buffer_binding_info.usage = VK_BUFFER_USAGE_RESOURCE_DESCRIPTOR_BUFFER_BIT_EXT;
    vk::CmdBindDescriptorBuffersEXT(m_command_buffer, 1u, &descriptor_buffer_binding_info);

    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
}

TEST_F(PositiveDescriptorHeapEXT, ResourceMask) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    uint32_t resource_offset = 0;
    uint32_t sampled_image_offset = Align(resource_offset, (uint32_t)heap_props.imageDescriptorSize);
    resource_offset += (uint32_t)heap_props.imageDescriptorSize;
    uint32_t read_only_image_offset = Align(resource_offset, (uint32_t)heap_props.imageDescriptorSize);
    resource_offset += (uint32_t)heap_props.imageDescriptorSize;
    uint32_t read_write_image_offset = Align(resource_offset, (uint32_t)heap_props.imageDescriptorSize);
    resource_offset += (uint32_t)heap_props.imageDescriptorSize;
    uint32_t combined_sampled_image_offset = Align(resource_offset, (uint32_t)heap_props.imageDescriptorSize);
    resource_offset += (uint32_t)heap_props.imageDescriptorSize;
    uint32_t uniform_buffer_offset = Align(resource_offset, (uint32_t)heap_props.bufferDescriptorSize);
    resource_offset += (uint32_t)heap_props.bufferDescriptorSize;
    uint32_t read_only_storage_buffer_offset = Align(resource_offset, (uint32_t)heap_props.bufferDescriptorSize);
    resource_offset += (uint32_t)heap_props.bufferDescriptorSize;
    uint32_t read_write_storage_buffer_offset = Align(resource_offset, (uint32_t)heap_props.bufferDescriptorSize);
    resource_offset += (uint32_t)heap_props.bufferDescriptorSize;

    const VkDeviceSize resource_heap_size_app = Align(resource_offset, (uint32_t)heap_props.resourceHeapAlignment);
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(resource_heap_size_app);

    const VkDeviceSize sampler_heap_size_app = heap_props.samplerDescriptorSize;
    desc_heap.CreateSamplerHeap(sampler_heap_size_app);

    vkt::Image sampled_image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM,
                             VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    vkt::Image read_only_image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM,
                               VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    vkt::Image read_write_image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM,
                                VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    vkt::Image combined_image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM,
                              VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    vkt::Buffer uniform_buffer(*m_device, 64u, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, vkt::device_address);
    vkt::Buffer read_only_storage_buffer(*m_device, 64u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);
    vkt::Buffer read_write_storage_buffer(*m_device, 64u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);

    desc_heap.WriteImageDescriptorAtOffset(sampled_image, sampled_image_offset, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                           VK_IMAGE_LAYOUT_GENERAL);
    desc_heap.WriteImageDescriptorAtOffset(read_only_image, read_only_image_offset, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                                           VK_IMAGE_LAYOUT_GENERAL);
    desc_heap.WriteImageDescriptorAtOffset(read_write_image, read_write_image_offset, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                                           VK_IMAGE_LAYOUT_GENERAL);
    desc_heap.WriteImageDescriptorAtOffset(combined_image, combined_sampled_image_offset, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                           VK_IMAGE_LAYOUT_GENERAL);

    desc_heap.WriteBufferDescriptorAtOffset(uniform_buffer, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, uniform_buffer_offset);
    desc_heap.WriteBufferDescriptorAtOffset(read_only_storage_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                            read_only_storage_buffer_offset);
    desc_heap.WriteBufferDescriptorAtOffset(read_write_storage_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                            read_write_storage_buffer_offset);

    desc_heap.WriteSamplerDescriptor();

    VkDescriptorSetAndBindingMappingEXT mappings[8];
    for (uint32_t i = 0; i < 8; ++i) {
        mappings[i] = MakeSetAndBindingMappingEXT(0, i, 1, VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT);
    }
    mappings[0].resourceMask = VK_SPIRV_RESOURCE_TYPE_SAMPLER_BIT_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = 0;
    mappings[1].resourceMask = VK_SPIRV_RESOURCE_TYPE_SAMPLED_IMAGE_BIT_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = sampled_image_offset;
    mappings[2].resourceMask = VK_SPIRV_RESOURCE_TYPE_READ_ONLY_IMAGE_BIT_EXT;
    mappings[2].sourceData.constantOffset.heapOffset = read_only_image_offset;
    mappings[3].resourceMask = VK_SPIRV_RESOURCE_TYPE_READ_WRITE_IMAGE_BIT_EXT;
    mappings[3].sourceData.constantOffset.heapOffset = read_write_image_offset;
    mappings[4].resourceMask = VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT;
    mappings[4].sourceData.constantOffset.heapOffset = combined_sampled_image_offset;
    mappings[4].sourceData.constantOffset.samplerHeapOffset = 0u;
    mappings[5].resourceMask = VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT;
    mappings[5].sourceData.constantOffset.heapOffset = uniform_buffer_offset;
    mappings[6].resourceMask = VK_SPIRV_RESOURCE_TYPE_READ_ONLY_STORAGE_BUFFER_BIT_EXT;
    mappings[6].sourceData.constantOffset.heapOffset = read_only_storage_buffer_offset;
    mappings[7].resourceMask = VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT;
    mappings[7].sourceData.constantOffset.heapOffset = read_write_storage_buffer_offset;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 8;
    mapping_info.pMappings = mappings;

    char const* cs_source = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) uniform sampler sampl;
        layout(set = 0, binding = 1) uniform texture2D sampledImage;
        layout(set = 0, binding = 2, rgba8) readonly uniform image2D readOnlyImage;
        layout(set = 0, binding = 3) writeonly uniform image2D readWriteImage;
        layout(set = 0, binding = 4) uniform sampler2D combinedSampledImage;
        layout(set = 0, binding = 5) uniform uniformBuffer { vec4 data; } unif;
        layout(set = 0, binding = 6) readonly buffer readOnlyStorageBuffer { vec4 data; } readOnlyBuf;
        layout(set = 0, binding = 7) buffer readWriteStorageBuffer { vec4 data; } readWriteBuf;
        void main() {
            readWriteBuf.data = unif.data + readOnlyBuf.data;
            vec4 color = vec4(0.0f);
            color += texture(sampler2D(sampledImage, sampl), vec2(0.5f));
            color += imageLoad(readOnlyImage, ivec2(0, 0));
            color += texture(combinedSampledImage, vec2(0.5f));
            imageStore(readWriteImage, ivec2(0, 0), color);
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, ResourceMaskSameBinding) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    uint32_t resource_offset = 0;
    uint32_t sampled_image_offset = Align(resource_offset, (uint32_t)heap_props.imageDescriptorSize);
    resource_offset += (uint32_t)heap_props.imageDescriptorSize;
    uint32_t read_only_image_offset = Align(resource_offset, (uint32_t)heap_props.imageDescriptorSize);
    resource_offset += (uint32_t)heap_props.imageDescriptorSize;
    uint32_t read_write_image_offset = Align(resource_offset, (uint32_t)heap_props.imageDescriptorSize);
    resource_offset += (uint32_t)heap_props.imageDescriptorSize;
    uint32_t combined_sampled_image_offset = Align(resource_offset, (uint32_t)heap_props.imageDescriptorSize);
    resource_offset += (uint32_t)heap_props.imageDescriptorSize;
    uint32_t uniform_buffer_offset = Align(resource_offset, (uint32_t)heap_props.bufferDescriptorSize);
    resource_offset += (uint32_t)heap_props.bufferDescriptorSize;
    uint32_t read_only_storage_buffer_offset = Align(resource_offset, (uint32_t)heap_props.bufferDescriptorSize);
    resource_offset += (uint32_t)heap_props.bufferDescriptorSize;
    uint32_t read_write_storage_buffer_offset = Align(resource_offset, (uint32_t)heap_props.bufferDescriptorSize);
    resource_offset += (uint32_t)heap_props.bufferDescriptorSize;

    const VkDeviceSize resource_heap_size_app = Align(resource_offset, (uint32_t)heap_props.resourceHeapAlignment);
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(resource_heap_size_app);

    const VkDeviceSize sampler_heap_size_app = heap_props.samplerDescriptorSize;
    desc_heap.CreateSamplerHeap(sampler_heap_size_app);

    vkt::Image sampled_image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM,
                             VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    vkt::Image read_only_image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM,
                               VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    vkt::Image read_write_image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM,
                                VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    vkt::Image combined_image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM,
                              VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    vkt::Buffer uniform_buffer(*m_device, 64u, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, vkt::device_address);
    vkt::Buffer read_only_storage_buffer(*m_device, 64u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);
    vkt::Buffer read_write_storage_buffer(*m_device, 64u, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);

    desc_heap.WriteImageDescriptorAtOffset(sampled_image, sampled_image_offset, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                           VK_IMAGE_LAYOUT_GENERAL);
    desc_heap.WriteImageDescriptorAtOffset(read_only_image, read_only_image_offset, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                                           VK_IMAGE_LAYOUT_GENERAL);
    desc_heap.WriteImageDescriptorAtOffset(read_write_image, read_write_image_offset, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                                           VK_IMAGE_LAYOUT_GENERAL);
    desc_heap.WriteImageDescriptorAtOffset(combined_image, combined_sampled_image_offset, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                           VK_IMAGE_LAYOUT_GENERAL);

    desc_heap.WriteBufferDescriptorAtOffset(uniform_buffer, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, uniform_buffer_offset);
    desc_heap.WriteBufferDescriptorAtOffset(read_only_storage_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                            read_only_storage_buffer_offset);
    desc_heap.WriteBufferDescriptorAtOffset(read_write_storage_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                            read_write_storage_buffer_offset);

    desc_heap.WriteSamplerDescriptor();

    VkDescriptorSetAndBindingMappingEXT mappings[8];
    for (uint32_t i = 0; i < 8; ++i) {
        mappings[i] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT);
    }
    mappings[0].resourceMask = VK_SPIRV_RESOURCE_TYPE_SAMPLER_BIT_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = 0;
    mappings[1].resourceMask = VK_SPIRV_RESOURCE_TYPE_SAMPLED_IMAGE_BIT_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = sampled_image_offset;
    mappings[2].resourceMask = VK_SPIRV_RESOURCE_TYPE_READ_ONLY_IMAGE_BIT_EXT;
    mappings[2].sourceData.constantOffset.heapOffset = read_only_image_offset;
    mappings[3].resourceMask = VK_SPIRV_RESOURCE_TYPE_READ_WRITE_IMAGE_BIT_EXT;
    mappings[3].sourceData.constantOffset.heapOffset = read_write_image_offset;
    mappings[4].resourceMask = VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT;
    mappings[4].sourceData.constantOffset.heapOffset = combined_sampled_image_offset;
    mappings[4].sourceData.constantOffset.samplerHeapOffset = 0u;
    mappings[5].resourceMask = VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT;
    mappings[5].sourceData.constantOffset.heapOffset = uniform_buffer_offset;
    mappings[6].resourceMask = VK_SPIRV_RESOURCE_TYPE_READ_ONLY_STORAGE_BUFFER_BIT_EXT;
    mappings[6].sourceData.constantOffset.heapOffset = read_only_storage_buffer_offset;
    mappings[7].resourceMask = VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT;
    mappings[7].sourceData.constantOffset.heapOffset = read_write_storage_buffer_offset;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 8;
    mapping_info.pMappings = mappings;

    const char* spirv = R"(
               OpCapability Shader
               OpCapability StorageImageWriteWithoutFormat
          %1 = OpExtInstImport "GLSL.std.450"
               OpMemoryModel Logical GLSL450
               OpEntryPoint GLCompute %main "main"
               OpExecutionMode %main LocalSize 1 1 1

               ; Debug Information
               OpSource GLSL 450
               OpName %main "main"                  ; id %4
               OpName %readWriteStorageBuffer "readWriteStorageBuffer"  ; id %8
               OpMemberName %readWriteStorageBuffer 0 "data"
               OpName %readWriteBuf "readWriteBuf"  ; id %10
               OpName %uniformBuffer "uniformBuffer"    ; id %13
               OpMemberName %uniformBuffer 0 "data"
               OpName %unif "unif"                  ; id %15
               OpName %readOnlyStorageBuffer "readOnlyStorageBuffer"    ; id %19
               OpMemberName %readOnlyStorageBuffer 0 "data"
               OpName %readOnlyBuf "readOnlyBuf"    ; id %21
               OpName %color "color"                ; id %27
               OpName %sampledImage "sampledImage"  ; id %32
               OpName %sampl "sampl"                ; id %36
               OpName %readOnlyImage "readOnlyImage"    ; id %48
               OpName %combinedSampledImage "combinedSampledImage"  ; id %56
               OpName %readWriteImage "readWriteImage"              ; id %63

               ; Annotations
               OpDecorate %readWriteStorageBuffer BufferBlock
               OpMemberDecorate %readWriteStorageBuffer 0 Offset 0
               OpDecorate %readWriteBuf Binding 0
               OpDecorate %readWriteBuf DescriptorSet 0
               OpDecorate %uniformBuffer Block
               OpMemberDecorate %uniformBuffer 0 Offset 0
               OpDecorate %unif Binding 0
               OpDecorate %unif DescriptorSet 0
               OpDecorate %readOnlyStorageBuffer BufferBlock
               OpMemberDecorate %readOnlyStorageBuffer 0 NonWritable
               OpMemberDecorate %readOnlyStorageBuffer 0 Offset 0
               OpDecorate %readOnlyBuf NonWritable
               OpDecorate %readOnlyBuf Binding 0
               OpDecorate %readOnlyBuf DescriptorSet 0
               OpDecorate %sampledImage Binding 0
               OpDecorate %sampledImage DescriptorSet 0
               OpDecorate %sampl Binding 0
               OpDecorate %sampl DescriptorSet 0
               OpDecorate %readOnlyImage Binding 0
               OpDecorate %readOnlyImage DescriptorSet 0
               OpDecorate %combinedSampledImage Binding 0
               OpDecorate %combinedSampledImage DescriptorSet 0
               OpDecorate %readWriteImage NonReadable
               OpDecorate %readWriteImage Binding 0
               OpDecorate %readWriteImage DescriptorSet 0
               OpDecorate %gl_WorkGroupSize BuiltIn WorkgroupSize

               ; Types, variables and constants
       %void = OpTypeVoid
          %3 = OpTypeFunction %void
      %float = OpTypeFloat 32
    %v4float = OpTypeVector %float 4
%readWriteStorageBuffer = OpTypeStruct %v4float     ; BufferBlock
%_ptr_Uniform_readWriteStorageBuffer = OpTypePointer Uniform %readWriteStorageBuffer
%readWriteBuf = OpVariable %_ptr_Uniform_readWriteStorageBuffer Uniform     ; Binding 0, DescriptorSet 0
        %int = OpTypeInt 32 1
      %int_0 = OpConstant %int 0
%uniformBuffer = OpTypeStruct %v4float              ; Block
%_ptr_Uniform_uniformBuffer = OpTypePointer Uniform %uniformBuffer
       %unif = OpVariable %_ptr_Uniform_uniformBuffer Uniform   ; Binding 0, DescriptorSet 0
%_ptr_Uniform_v4float = OpTypePointer Uniform %v4float
%readOnlyStorageBuffer = OpTypeStruct %v4float      ; BufferBlock
%_ptr_Uniform_readOnlyStorageBuffer = OpTypePointer Uniform %readOnlyStorageBuffer
%readOnlyBuf = OpVariable %_ptr_Uniform_readOnlyStorageBuffer Uniform   ; NonWritable, Binding 0, DescriptorSet 0
%_ptr_Function_v4float = OpTypePointer Function %v4float
    %float_0 = OpConstant %float 0
         %29 = OpConstantComposite %v4float %float_0 %float_0 %float_0 %float_0
         %30 = OpTypeImage %float 2D 0 0 0 1 Unknown
%_ptr_UniformConstant_30 = OpTypePointer UniformConstant %30
%sampledImage = OpVariable %_ptr_UniformConstant_30 UniformConstant     ; Binding 0, DescriptorSet 0
         %34 = OpTypeSampler
%_ptr_UniformConstant_34 = OpTypePointer UniformConstant %34
      %sampl = OpVariable %_ptr_UniformConstant_34 UniformConstant  ; Binding 0, DescriptorSet 0
         %38 = OpTypeSampledImage %30
    %v2float = OpTypeVector %float 2
  %float_0_5 = OpConstant %float 0.5
         %42 = OpConstantComposite %v2float %float_0_5 %float_0_5
         %46 = OpTypeImage %float 2D 0 0 0 2 Rgba8
%_ptr_UniformConstant_46 = OpTypePointer UniformConstant %46
%readOnlyImage = OpVariable %_ptr_UniformConstant_46 UniformConstant    ; Binding 0, DescriptorSet 0
      %v2int = OpTypeVector %int 2
         %51 = OpConstantComposite %v2int %int_0 %int_0
%_ptr_UniformConstant_38 = OpTypePointer UniformConstant %38
%combinedSampledImage = OpVariable %_ptr_UniformConstant_38 UniformConstant     ; Binding 0, DescriptorSet 0
         %61 = OpTypeImage %float 2D 0 0 0 2 Unknown
%_ptr_UniformConstant_61 = OpTypePointer UniformConstant %61
%readWriteImage = OpVariable %_ptr_UniformConstant_61 UniformConstant   ; NonReadable, Binding 0, DescriptorSet 0
       %uint = OpTypeInt 32 0
     %v3uint = OpTypeVector %uint 3
     %uint_1 = OpConstant %uint 1
%gl_WorkGroupSize = OpConstantComposite %v3uint %uint_1 %uint_1 %uint_1     ; BuiltIn WorkgroupSize

               ; Function main
       %main = OpFunction %void None %3
          %5 = OpLabel
      %color = OpVariable %_ptr_Function_v4float Function
         %17 = OpAccessChain %_ptr_Uniform_v4float %unif %int_0
         %18 = OpLoad %v4float %17
         %22 = OpAccessChain %_ptr_Uniform_v4float %readOnlyBuf %int_0
         %23 = OpLoad %v4float %22
         %24 = OpFAdd %v4float %18 %23
         %25 = OpAccessChain %_ptr_Uniform_v4float %readWriteBuf %int_0
               OpStore %25 %24
               OpStore %color %29
         %33 = OpLoad %30 %sampledImage
         %37 = OpLoad %34 %sampl
         %39 = OpSampledImage %38 %33 %37
         %43 = OpImageSampleExplicitLod %v4float %39 %42 Lod %float_0
         %44 = OpLoad %v4float %color
         %45 = OpFAdd %v4float %44 %43
               OpStore %color %45
         %49 = OpLoad %46 %readOnlyImage
         %52 = OpImageRead %v4float %49 %51
         %53 = OpLoad %v4float %color
         %54 = OpFAdd %v4float %53 %52
               OpStore %color %54
         %57 = OpLoad %38 %combinedSampledImage
         %58 = OpImageSampleExplicitLod %v4float %57 %42 Lod %float_0
         %59 = OpLoad %v4float %color
         %60 = OpFAdd %v4float %59 %58
               OpStore %color %60
         %64 = OpLoad %61 %readWriteImage
         %65 = OpLoad %v4float %color
               OpImageWrite %64 %51 %65
               OpReturn
               OpFunctionEnd
    )";
    vkt::HeapComputePipelineEXT pipe(*m_device, spirv, SPV_ENV_VULKAN_1_0, &mapping_info, SPV_SOURCE_ASM);

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, UboAndSsboBindings) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    char const* cs_source = R"glsl(
        #version 450
        #extension GL_EXT_descriptor_heap : require
        layout(set = 0, binding = 0) buffer ubo0 { vec4 data; } Ubo0;
        layout(set = 0, binding = 1) buffer ubo1 { vec4 data; } Ubo1;
        layout(set = 0, binding = 2) buffer ubo2 { vec4 data; } Ubo2;
        layout(set = 0, binding = 3) buffer ubo3 { vec4 data; } Ubo3;
        layout(set = 0, binding = 4) buffer ubo4 { vec4 data; } Ubo4;
        layout(set = 0, binding = 5) buffer ubo5 { vec4 data; } Ubo5;
        layout(set = 0, binding = 6) buffer ubo6 { vec4 data; } Ubo6;
        layout(set = 0, binding = 7) buffer ubo7 { vec4 data; } Ubo7;
        layout(set = 0, binding = 8) buffer ubo8 { vec4 data; } Ubo8;
        layout(set = 0, binding = 9) buffer ubo9 { vec4 data; } Ubo9;
        layout(set = 0, binding = 10) buffer ubo10 { vec4 data; } Ubo10;
        layout(set = 0, binding = 11) buffer ubo11 { vec4 data; } Ubo11;
        layout(set = 0, binding = 12) buffer ubo12 { vec4 data; } Ubo12;
        layout(set = 0, binding = 13) buffer ubo13 { vec4 data; } Ubo13;
        layout(set = 0, binding = 14) buffer ubo14 { vec4 data; } Ubo14;
        layout(set = 0, binding = 15) buffer ubo15 { vec4 data; } Ubo15;
        layout(set = 0, binding = 0) buffer ssbo0 { vec4 data; } Ssbo0;
        layout(set = 0, binding = 1) buffer ssbo1 { vec4 data; } Ssbo1;
        layout(set = 0, binding = 2) buffer ssbo2 { vec4 data; } Ssbo2;
        layout(set = 0, binding = 3) buffer ssbo3 { vec4 data; } Ssbo3;
        layout(set = 0, binding = 4) buffer ssbo4 { vec4 data; } Ssbo4;
        layout(set = 0, binding = 5) buffer ssbo5 { vec4 data; } Ssbo5;
        layout(set = 0, binding = 6) buffer ssbo6 { vec4 data; } Ssbo6;
        layout(set = 0, binding = 7) buffer ssbo7 { vec4 data; } Ssbo7;
        layout(set = 0, binding = 8) buffer ssbo8 { vec4 data; } Ssbo8;
        layout(set = 0, binding = 9) buffer ssbo9 { vec4 data; } Ssbo9;
        layout(set = 0, binding = 10) buffer ssbo10 { vec4 data; } Ssbo10;
        layout(set = 0, binding = 11) buffer ssbo11 { vec4 data; } Ssbo11;
        layout(set = 0, binding = 12) buffer ssbo12 { vec4 data; } Ssbo12;
        layout(set = 0, binding = 13) buffer ssbo13 { vec4 data; } Ssbo13;
        layout(set = 0, binding = 14) buffer ssbo14 { vec4 data; } Ssbo14;
        layout(set = 0, binding = 15) buffer ssbo15 { vec4 data; } Ssbo15;
        void main() {
            Ssbo0.data = Ubo0.data;
            Ssbo1.data = Ubo1.data;
            Ssbo2.data = Ubo2.data;
            Ssbo3.data = Ubo3.data;
            Ssbo4.data = Ubo4.data;
            Ssbo5.data = Ubo5.data;
            Ssbo6.data = Ubo6.data;
            Ssbo7.data = Ubo7.data;
            Ssbo8.data = Ubo8.data;
            Ssbo9.data = Ubo9.data;
            Ssbo10.data = Ubo10.data;
            Ssbo11.data = Ubo11.data;
            Ssbo12.data = Ubo12.data;
            Ssbo13.data = Ubo13.data;
            Ssbo14.data = Ubo14.data;
            Ssbo15.data = Ubo15.data;
        }
    )glsl";

    VkDescriptorSetAndBindingMappingEXT mappings[32];
    for (uint32_t i = 0; i < 16; ++i) {
        mappings[i] = MakeSetAndBindingMappingEXT(0, i, 1, VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT);
        if (i % 2 == 0) {
            mappings[i].source = VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_ADDRESS_EXT;
            mappings[i].sourceData.pushAddressOffset = i * 8u;
        } else {
            mappings[i].source = VK_DESCRIPTOR_MAPPING_SOURCE_INDIRECT_ADDRESS_EXT;
            mappings[i].sourceData.indirectAddress.pushOffset = 0;
            mappings[i].sourceData.indirectAddress.addressOffset = i * 8u;
        }

        mappings[16 + i] = MakeSetAndBindingMappingEXT(
            0, i, 1,
            VK_SPIRV_RESOURCE_TYPE_READ_ONLY_STORAGE_BUFFER_BIT_EXT | VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
        if (i % 3 == 0) {
            mappings[16 + i].source = VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_ADDRESS_EXT;
            mappings[16 + i].sourceData.pushAddressOffset = i * 8u;
        } else {
            mappings[16 + i].source = VK_DESCRIPTOR_MAPPING_SOURCE_INDIRECT_ADDRESS_EXT;
            mappings[16 + i].sourceData.indirectAddress.pushOffset = 0;
            mappings[16 + i].sourceData.indirectAddress.addressOffset = i * 8u;
        }
    }

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 32;
    mapping_info.pMappings = mappings;

    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_2, &mapping_info);
}

TEST_F(PositiveDescriptorHeapEXT, NonConstantMemoryAccess) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_PUSH_INDEX_EXT;
    mappings[0].sourceData.pushIndex.pushOffset = 0u;
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_PUSH_INDEX_EXT;
    mappings[1].sourceData.pushIndex.pushOffset = 8u;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;

    char const* cs_source1 = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) buffer Data {
            uint index;
            uint data[];
        };
        void main() {
	        data[index] = 4u;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe1(*m_device, cs_source1, SPV_ENV_VULKAN_1_0, &mapping_info);

    char const* cs_source2 = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) uniform Index {
            uint index;
        };
        layout(set = 0, binding = 0) buffer Data {
            uint data[];
        } ssbos[];
        void main() {
	        ssbos[37].data[index] = 4u;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe2(*m_device, cs_source2, SPV_ENV_VULKAN_1_0, &mapping_info);
}

TEST_F(PositiveDescriptorHeapEXT, PartitionedAccelerationStructure) {
    TEST_DESCRIPTION("Test WriteResourceDescriptorsEXT with PTLAS descriptor type");
    SetTargetApiVersion(VK_API_VERSION_1_2);
    AddRequiredExtensions(VK_NV_PARTITIONED_ACCELERATION_STRUCTURE_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::rayTracingPipeline);
    AddRequiredFeature(vkt::Feature::accelerationStructure);
    AddRequiredFeature(vkt::Feature::partitionedAccelerationStructure);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    const VkDeviceSize descriptor_size =
        vk::GetPhysicalDeviceDescriptorSizeEXT(gpu_, VK_DESCRIPTOR_TYPE_PARTITIONED_ACCELERATION_STRUCTURE_NV);
    std::vector<uint8_t> data(static_cast<size_t>(descriptor_size));

    // Create buffer with required usage flags for PTLAS
    vkt::Buffer ptlas_buffer(*m_device, 4096,
                             VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                             vkt::device_address);

    VkDeviceAddressRangeEXT device_address_range = {ptlas_buffer.Address(), descriptor_size};

    VkResourceDescriptorInfoEXT resource_info = vku::InitStructHelper();
    resource_info.type = VK_DESCRIPTOR_TYPE_PARTITIONED_ACCELERATION_STRUCTURE_NV;
    resource_info.data.pAddressRange = &device_address_range;

    VkHostAddressRangeEXT descriptor = {data.data(), static_cast<size_t>(descriptor_size)};
    vk::WriteResourceDescriptorsEXT(*m_device, 1u, &resource_info, &descriptor);
}

TEST_F(PositiveDescriptorHeapEXT, ComputeTensor) {
    TEST_DESCRIPTION("Create and execute a shader using a tensor via descriptor heap");
    SetTargetApiVersion(VK_API_VERSION_1_4);
    AddRequiredExtensions(VK_ARM_TENSORS_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::tensors);
    AddRequiredFeature(vkt::Feature::shaderTensorAccess);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    VkTensorDescriptionARM tensor_desc = vku::InitStructHelper();
    static std::vector<int64_t> dimensions{2};
    tensor_desc.tiling = VK_TENSOR_TILING_LINEAR_ARM;
    tensor_desc.format = VK_FORMAT_R32_SINT;
    tensor_desc.dimensionCount = size32(dimensions);
    tensor_desc.pDimensions = dimensions.data();
    tensor_desc.pStrides = nullptr;
    tensor_desc.usage = VK_TENSOR_USAGE_SHADER_BIT_ARM;

    VkTensorCreateInfoARM tensor_info = vku::InitStructHelper();
    tensor_info.pDescription = &tensor_desc;
    tensor_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    vkt::Tensor tensor;
    tensor.InitNoMem(*m_device, tensor_info);
    tensor.BindToMem();

    VkTensorViewCreateInfoARM tensor_view_ci = vku::InitStructHelper();
    tensor_view_ci.tensor = tensor;
    tensor_view_ci.format = tensor.Format();
    vkt::TensorView tensor_view;
    tensor_view.Init(*m_device, tensor_view_ci);

    const VkDeviceSize data_buffer_size = tensor.GetMemoryReqs().memoryRequirements.size;
    vkt::Buffer buffer(*m_device, data_buffer_size, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT, vkt::device_address);

    const VkDeviceSize resource_stride = std::max(heap_props.bufferDescriptorSize, tensor_heap_props.tensorDescriptorSize);
    const VkDeviceSize tensor_desc_offset = 0;
    const VkDeviceSize buffer_desc_offset = resource_stride;

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(resource_stride * 2);

    constexpr uint32_t n_resources = 2;
    VkHostAddressRangeEXT descriptor_ranges[n_resources];
    VkResourceDescriptorInfoEXT descriptor_infos[n_resources];
    VkDescriptorSetAndBindingMappingEXT mappings[n_resources];

    // tensor
    descriptor_ranges[0] = {desc_heap.resource_heap_data_ + tensor_desc_offset,
                            static_cast<size_t>(tensor_heap_props.tensorDescriptorSize)};
    descriptor_infos[0] = vku::InitStructHelper();
    descriptor_infos[0].type = VK_DESCRIPTOR_TYPE_TENSOR_ARM;
    descriptor_infos[0].data.pTensorARM = &tensor_view_ci;
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(tensor_desc_offset);
    mappings[0].sourceData.constantOffset.heapArrayStride = 0;

    // buffer
    descriptor_ranges[1] = {desc_heap.resource_heap_data_ + buffer_desc_offset,
                            static_cast<size_t>(heap_props.bufferDescriptorSize)};
    VkDeviceAddressRangeEXT buffer_address_range = buffer.AddressRange();
    descriptor_infos[1] = vku::InitStructHelper();
    descriptor_infos[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    descriptor_infos[1].data.pAddressRange = &buffer_address_range;
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(buffer_desc_offset);
    mappings[1].sourceData.constantOffset.heapArrayStride = 0;

    vk::WriteResourceDescriptorsEXT(*m_device, n_resources, descriptor_infos, descriptor_ranges);

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = n_resources;
    mapping_info.pMappings = mappings;

    vkt::HeapComputePipelineEXT pipe(*m_device, kMinimalTensorGlsl, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, MappingSourceWithoutHeap) {
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    const uint32_t read_offset = 48u;
    const uint32_t indirect_offset = 288u;

    vkt::Buffer read_buffer(*m_device, sizeof(uint32_t) * 4, VK_BUFFER_USAGE_2_UNIFORM_BUFFER_BIT_KHR, vkt::device_address);
    uint32_t* read_data = static_cast<uint32_t*>(read_buffer.Memory().Map());
    for (uint32_t i = 0; i < 4; ++i) {
        read_data[i] = i + 1;
    }
    vkt::Buffer indirect_buffer(*m_device, 512, VK_BUFFER_USAGE_2_UNIFORM_BUFFER_BIT_KHR, vkt::device_address);
    uint8_t* indirect_data = static_cast<uint8_t*>(indirect_buffer.Memory().Map());
    VkDeviceAddress* indirect_data_address = reinterpret_cast<VkDeviceAddress*>(indirect_data + indirect_offset);
    *indirect_data_address = read_buffer.Address();

    VkDescriptorSetAndBindingMappingEXT mapping =
        MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_UNIFORM_BUFFER_BIT_EXT);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_INDIRECT_ADDRESS_EXT;
    mapping.sourceData.indirectAddress.pushOffset = static_cast<uint32_t>(read_offset);
    mapping.sourceData.indirectAddress.addressOffset = static_cast<uint32_t>(indirect_offset);

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    char const* vert_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform ReadData {
            vec4 pos;
        };
        void main() {
            gl_Position = pos;
            gl_PointSize = 1.0f;
        }
    )glsl";

    VkShaderObj vert_module = VkShaderObj(*m_device, vert_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj frag_module = VkShaderObj(*m_device, kFragmentMinimalGlsl, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkPipelineShaderStageCreateInfo stages[2];
    stages[0] = vert_module.GetStageCreateInfo(&mapping_info);
    stages[1] = frag_module.GetStageCreateInfo();

    vkt::HeapGraphicsPipelineEXT descriptor_heap_pipe(*this, stages, 2);

    VkDeviceAddress indirect_address = indirect_buffer.Address();

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, descriptor_heap_pipe);
    m_command_buffer.PushDataEXT(read_offset, sizeof(indirect_address), &indirect_address);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);

    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, YcbcrImage) {
    AddRequiredFeature(vkt::Feature::samplerYcbcrConversion);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    VkFormat format = VK_FORMAT_G8_B8_R8_3PLANE_422_UNORM;
    if (!FormatFeaturesAreSupported(Gpu(), format, VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_COSITED_CHROMA_SAMPLES_BIT)) {
        GTEST_SKIP() << "Required formats/features not supported";
    }

    // Handle if driver has combinedImageSamplerDescriptorCount of 4 (the most it should ever possibily be)
    const size_t ycbcr_descriptor_size = heap_props.imageDescriptorSize * 4;
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(ycbcr_descriptor_size);

    auto image_ci =
        vkt::Image::ImageCreateInfo2D(256, 256, 1, 1, format, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    VkFormatFeatureFlags features = VK_FORMAT_FEATURE_TRANSFER_DST_BIT | VK_FORMAT_FEATURE_COSITED_CHROMA_SAMPLES_BIT;
    if (!IsImageFormatSupported(Gpu(), image_ci, features)) {
        GTEST_SKIP() << "Single-plane _422 image format not supported";
    }
    vkt::Image image(*m_device, image_ci);

    vkt::SamplerYcbcrConversion ycbcr_conversion(*m_device, format);

    VkSamplerYcbcrConversionInfo ycbcr_conversion_info = vku::InitStructHelper();
    ycbcr_conversion_info.conversion = ycbcr_conversion;

    VkHostAddressRangeEXT resource_host{desc_heap.resource_heap_data_, ycbcr_descriptor_size};

    VkImageViewCreateInfo view_info = image.BasicViewCreatInfo(VK_IMAGE_ASPECT_COLOR_BIT);
    view_info.pNext = &ycbcr_conversion_info;

    VkImageDescriptorInfoEXT image_info = vku::InitStructHelper();
    image_info.pView = &view_info;
    image_info.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkResourceDescriptorInfoEXT descriptor_info = vku::InitStructHelper();
    descriptor_info.type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    descriptor_info.data.pImage = &image_info;
    vk::WriteResourceDescriptorsEXT(*m_device, 1u, &descriptor_info, &resource_host);

    VkSamplerCreateInfo sampler_info = SafeSaneSamplerCreateInfo(&ycbcr_conversion_info);

    const char* vs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D tex;
        layout(location = 0) out vec4 uv;
        void main() {
            vec2 pos = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
            gl_Position = texture(tex, pos);
        }
    )glsl";

    const char* fs_source = R"glsl(
        #version 450
        layout(location = 0) out vec4 color;
        layout(set = 0, binding = 0) uniform sampler2D tex;
        void main() {
            color = texture(tex, vec2(0.0));
        }
    )glsl";
    VkShaderObj vs_module = VkShaderObj(*m_device, vs_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj fs_module = VkShaderObj(*m_device, fs_source, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkDescriptorSetAndBindingMappingEXT mapping;
    mapping = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping.sourceData.constantOffset = {};
    mapping.sourceData.constantOffset.pEmbeddedSampler = &sampler_info;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    VkPipelineShaderStageCreateInfo stages[2] = {vs_module.GetStageCreateInfo(&mapping_info),
                                                 fs_module.GetStageCreateInfo(&mapping_info)};

    vkt::HeapGraphicsPipelineEXT pipe(*this, stages, 2);

    m_command_buffer.Begin();

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);
    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, YcbcrImageDifferentMapping) {
    TEST_DESCRIPTION("https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12108");
    AddRequiredFeature(vkt::Feature::samplerYcbcrConversion);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    VkFormat format = VK_FORMAT_G8_B8_R8_3PLANE_422_UNORM;
    if (!FormatFeaturesAreSupported(Gpu(), format, VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_COSITED_CHROMA_SAMPLES_BIT)) {
        GTEST_SKIP() << "Required formats/features not supported";
    }
    vkt::SamplerYcbcrConversion ycbcr_conversion(*m_device, format);

    VkSamplerYcbcrConversionInfo ycbcr_conversion_info_v = vku::InitStructHelper();
    ycbcr_conversion_info_v.conversion = ycbcr_conversion;

    VkSamplerYcbcrConversionInfo ycbcr_conversion_info_f = vku::InitStructHelper();
    ycbcr_conversion_info_f.conversion = ycbcr_conversion;

    const char* vs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D tex;
        layout(location = 0) out vec4 uv;
        void main() {
            vec2 pos = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
            gl_Position = texture(tex, pos);
        }
    )glsl";

    const char* fs_source = R"glsl(
        #version 450
        layout(location = 0) out vec4 color;
        layout(set = 0, binding = 0) uniform sampler2D tex;
        void main() {
            color = texture(tex, vec2(0.0));
        }
    )glsl";
    VkShaderObj vs_module = VkShaderObj(*m_device, vs_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj fs_module = VkShaderObj(*m_device, fs_source, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkSamplerCreateInfo sampler_info_v = SafeSaneSamplerCreateInfo(&ycbcr_conversion_info_v);
    VkDescriptorSetAndBindingMappingEXT mapping_v;
    mapping_v = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mapping_v.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping_v.sourceData.constantOffset = {};
    mapping_v.sourceData.constantOffset.pEmbeddedSampler = &sampler_info_v;

    VkSamplerCreateInfo sampler_info_f = SafeSaneSamplerCreateInfo(&ycbcr_conversion_info_f);
    VkDescriptorSetAndBindingMappingEXT mapping_f;
    mapping_f = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mapping_f.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping_f.sourceData.constantOffset = {};
    mapping_f.sourceData.constantOffset.pEmbeddedSampler = &sampler_info_f;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info_v = vku::InitStructHelper();
    mapping_info_v.mappingCount = 1u;
    mapping_info_v.pMappings = &mapping_v;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info_f = vku::InitStructHelper();
    mapping_info_f.mappingCount = 1u;
    mapping_info_f.pMappings = &mapping_f;

    VkPipelineShaderStageCreateInfo stages[2] = {vs_module.GetStageCreateInfo(&mapping_info_v),
                                                 fs_module.GetStageCreateInfo(&mapping_info_f)};

    vkt::HeapGraphicsPipelineEXT pipe(*this, stages, 2);
}

TEST_F(PositiveDescriptorHeapEXT, YcbcrImageSharedMapping) {
    TEST_DESCRIPTION("https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12108");
    AddRequiredFeature(vkt::Feature::samplerYcbcrConversion);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    VkFormat format = VK_FORMAT_G8_B8_R8_3PLANE_422_UNORM;
    if (!FormatFeaturesAreSupported(Gpu(), format, VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_COSITED_CHROMA_SAMPLES_BIT)) {
        GTEST_SKIP() << "Required formats/features not supported";
    }
    vkt::SamplerYcbcrConversion ycbcr_conversion(*m_device, format);

    VkSamplerYcbcrConversionInfo ycbcr_conversion_info = vku::InitStructHelper();
    ycbcr_conversion_info.conversion = ycbcr_conversion;

    const char* vs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D tex;
        layout(location = 0) out vec4 uv;
        void main() {
            vec2 pos = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
            gl_Position = texture(tex, pos);
        }
    )glsl";

    const char* fs_source = R"glsl(
        #version 450
        layout(location = 0) out vec4 color;
        layout(set = 0, binding = 0) uniform sampler2D tex;
        void main() {
            color = texture(tex, vec2(0.0));
        }
    )glsl";
    VkShaderObj vs_module = VkShaderObj(*m_device, vs_source, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj fs_module = VkShaderObj(*m_device, fs_source, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkSamplerCreateInfo sampler_info = SafeSaneSamplerCreateInfo(&ycbcr_conversion_info);
    VkDescriptorSetAndBindingMappingEXT mapping =
        MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping.sourceData.constantOffset = {};
    mapping.sourceData.constantOffset.pEmbeddedSampler = &sampler_info;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    VkPipelineShaderStageCreateInfo stages[2] = {vs_module.GetStageCreateInfo(&mapping_info),
                                                 fs_module.GetStageCreateInfo(&mapping_info)};

    vkt::HeapGraphicsPipelineEXT pipe(*this, stages, 2);

    EXPECT_EQ(ycbcr_conversion.handle(), ycbcr_conversion_info.conversion);
    EXPECT_EQ(&sampler_info, mapping.sourceData.constantOffset.pEmbeddedSampler);
    vkt::Sampler sampler(*m_device, sampler_info);
}

TEST_F(PositiveDescriptorHeapEXT, YcbcrImageShaderObject) {
    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_SHADER_OBJECT_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::samplerYcbcrConversion);
    AddRequiredFeature(vkt::Feature::dynamicRendering);
    AddRequiredFeature(vkt::Feature::shaderObject);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    VkFormat format = VK_FORMAT_G8_B8_R8_3PLANE_422_UNORM;
    if (!FormatFeaturesAreSupported(Gpu(), format, VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_COSITED_CHROMA_SAMPLES_BIT)) {
        GTEST_SKIP() << "Required formats/features not supported";
    }

    // Handle if driver has combinedImageSamplerDescriptorCount of 4 (the most it should ever possibily be)
    const size_t ycbcr_descriptor_size = heap_props.imageDescriptorSize * 4;
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(ycbcr_descriptor_size);

    auto image_ci =
        vkt::Image::ImageCreateInfo2D(256, 256, 1, 1, format, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    VkFormatFeatureFlags features = VK_FORMAT_FEATURE_TRANSFER_DST_BIT | VK_FORMAT_FEATURE_COSITED_CHROMA_SAMPLES_BIT;
    if (!IsImageFormatSupported(Gpu(), image_ci, features)) {
        GTEST_SKIP() << "Single-plane _422 image format not supported";
    }
    vkt::Image image(*m_device, image_ci);

    vkt::SamplerYcbcrConversion ycbcr_conversion(*m_device, format);

    VkSamplerYcbcrConversionInfo ycbcr_conversion_info = vku::InitStructHelper();
    ycbcr_conversion_info.conversion = ycbcr_conversion;

    VkHostAddressRangeEXT resource_host{desc_heap.resource_heap_data_, ycbcr_descriptor_size};

    VkImageViewCreateInfo view_info = image.BasicViewCreatInfo(VK_IMAGE_ASPECT_COLOR_BIT);
    view_info.pNext = &ycbcr_conversion_info;

    VkImageDescriptorInfoEXT image_info = vku::InitStructHelper();
    image_info.pView = &view_info;
    image_info.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkResourceDescriptorInfoEXT descriptor_info = vku::InitStructHelper();
    descriptor_info.type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    descriptor_info.data.pImage = &image_info;
    vk::WriteResourceDescriptorsEXT(*m_device, 1u, &descriptor_info, &resource_host);

    VkSamplerCreateInfo sampler_info = SafeSaneSamplerCreateInfo(&ycbcr_conversion_info);

    const char* vs_source = R"glsl(
        #version 450
        layout(location = 0) out vec2 uv;
        void main() {
            vec2 pos = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
            uv = pos;
            gl_Position = vec4(pos * 2.0f - 1.0f, 0.0f, 1.0f);
        }
    )glsl";
    const char* fs_source = R"glsl(
        #version 450
        layout(location = 0) in vec2 uv;
        layout(location = 0) out vec4 color;
        layout(set = 0, binding = 0) uniform sampler2D tex1;
        layout(set = 0, binding = 1) uniform sampler2D tex2;
        void main() {
            color = mix(texture(tex1, uv), texture(tex2, uv), 0.5);
        }
    )glsl";

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset = {};
    mappings[0].sourceData.constantOffset.pEmbeddedSampler = &sampler_info;
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset = {};
    mappings[1].sourceData.constantOffset.pEmbeddedSampler = &sampler_info;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;

    const auto vspv = GLSLToSPV(VK_SHADER_STAGE_VERTEX_BIT, vs_source);
    VkShaderCreateInfoEXT vs_ci = ShaderCreateInfoHeapEXT(vspv, VK_SHADER_STAGE_VERTEX_BIT, &mapping_info);
    vkt::ShaderEXT vert_shader(*m_device, vs_ci);

    const auto fspv = GLSLToSPV(VK_SHADER_STAGE_FRAGMENT_BIT, fs_source);
    VkShaderCreateInfoEXT fs_ci = ShaderCreateInfoHeapEXT(fspv, VK_SHADER_STAGE_FRAGMENT_BIT, &mapping_info);
    vkt::ShaderEXT frag_shader(*m_device, fs_ci);

    TEST_DESCRIPTION("https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/12108");
    EXPECT_EQ(ycbcr_conversion.handle(), ycbcr_conversion_info.conversion);

    m_command_buffer.Begin();

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    m_command_buffer.BeginRenderingColor(GetDynamicRenderTarget(), GetRenderTargetArea());
    SetDefaultDynamicStatesAllEXT(m_command_buffer);
    m_command_buffer.BindShadersEXT(vert_shader, frag_shader);
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);
    m_command_buffer.EndRendering();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, ResetInheritanceDescriptorHeapInfo) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    const VkDeviceSize heap_size = heap_props.minSamplerHeapReservedRange + 2 * heap_props.samplerDescriptorSize;
    vkt::Buffer heap(*m_device, heap_size, VK_BUFFER_USAGE_DESCRIPTOR_HEAP_BIT_EXT, vkt::device_address);

    vkt::CommandBuffer secondary(*m_device, m_command_pool, VK_COMMAND_BUFFER_LEVEL_SECONDARY);

    VkCommandBufferInheritanceDescriptorHeapInfoEXT inh_desc_heap_info = vku::InitStructHelper();
    VkBindHeapInfoEXT secondary_bind_info = vku::InitStructHelper();
    secondary_bind_info.heapRange = {heap.Address(), heap_size / 2};
    secondary_bind_info.reservedRangeOffset = 0;
    secondary_bind_info.reservedRangeSize = heap_props.minSamplerHeapReservedRange;
    inh_desc_heap_info.pSamplerHeapBindInfo = &secondary_bind_info;

    VkCommandBufferInheritanceInfo inh = vku::InitStructHelper(&inh_desc_heap_info);
    VkCommandBufferBeginInfo cbbi = vku::InitStructHelper();
    cbbi.pInheritanceInfo = &inh;

    secondary.Begin(&cbbi);
    secondary.End();

    secondary.Begin();
    secondary.End();

    VkBindHeapInfoEXT bind_info = vku::InitStructHelper();
    bind_info.heapRange = heap.AddressRange();
    bind_info.reservedRangeOffset = 0;
    bind_info.reservedRangeSize = heap_props.minSamplerHeapReservedRange;

    m_command_buffer.Begin();
    vk::CmdBindSamplerHeapEXT(m_command_buffer, &bind_info);
    vk::CmdExecuteCommands(m_command_buffer, 1, &secondary.handle());
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, NullDescriptorBuffer) {
    AddRequiredFeature(vkt::Feature::nullDescriptor);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(resource_stride * 2);

    desc_heap.WriteNullDescriptorAtOffset(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0);
    desc_heap.WriteNullDescriptorAtOffset(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, resource_stride);

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = 0;
    mappings[0].sourceData.constantOffset.heapArrayStride = 0;
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = static_cast<uint32_t>(resource_stride);
    mappings[1].sourceData.constantOffset.heapArrayStride = 0;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2;
    mapping_info.pMappings = mappings;

    char const* cs_source = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) uniform A { uint a; };
        layout(set = 0, binding = 1) buffer B { uint b; };
        void main() {
            b = a;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, DescriptorIndexing) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    const VkDeviceSize ubo_offset = physDevProps_.limits.minUniformBufferOffsetAlignment;
    const VkDeviceSize resource_stride = heap_props.bufferDescriptorSize;
    // [SSBO, UBO(0), UBO(1), UBO(2), .... UBO(15)]
    // Where SSBO is the output
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(resource_stride * 17);

    vkt::Buffer ubo_buffer(*m_device, (ubo_offset * 16) + 16, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, vkt::device_address);
    vkt::Buffer ssbo_buffer(*m_device, 256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);
    uint8_t* ubo_data = (uint8_t*)ubo_buffer.Memory().Map();
    // Make UBO look like
    // [0, ....., 1 ......, 2, ...... 3]
    // where we set the index of the UBO to its single uint
    memset(ubo_data, 0, ubo_buffer.CreateInfo().size);
    for (uint32_t i = 0; i < 16; i++) {
        *(uint32_t*)(ubo_data + (ubo_offset * i)) = i;
    }
    // The final 32 bytes of the buffer will look like
    // [..., 0, resource_stride * 2, resource_stride * 4, resource_stride * 3]
    VkDeviceSize indirect_array_offset = ubo_offset * 16;
    uint32_t* indirect_array_data = (uint32_t*)(ubo_data + (indirect_array_offset));
    indirect_array_data[0] = 0;
    indirect_array_data[1] = (uint32_t)(resource_stride * 2);
    indirect_array_data[2] = (uint32_t)(resource_stride * 4);
    indirect_array_data[3] = (uint32_t)(resource_stride * 3);

    uint32_t push_data_uint[8] = {0, 1, 2, 4, 8, 16, 32, 64};
    VkDeviceAddress indirect_ubo = ubo_buffer.Address();

    desc_heap.WriteBufferDescriptorAtOffset(ssbo_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0);

    // One descriptor for each uint inside the UBO buffer
    for (uint32_t i = 0; i < 16; i++) {
        VkDeviceAddressRangeEXT device_range = {ubo_buffer.Address() + (ubo_offset * i), ubo_offset};
        desc_heap.WriteBufferDescriptorAtOffset(device_range, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, resource_stride * (i + 1));
    }

    const char* cs_source = R"glsl(
        #version 450
        layout (set = 0, binding = 0) buffer SSBO_0 {
            uint ssbo[16];
        };

        layout (set = 0, binding = 1) uniform UBO1 {
            uint data;
        } constant_offset[16];

        layout (set = 0, binding = 2) uniform UBO2 {
            uint data;
        } push_index[16];

        layout (set = 0, binding = 3) uniform UBO3 {
            uint data;
        } indirect_index[16];

        layout (set = 0, binding = 4) uniform UBO4 {
            uint data;
        } indirect_index_array[16];

        void main() {
            ssbo[0] = constant_offset[4].data;
            ssbo[1] = constant_offset[8].data;
            ssbo[2] = constant_offset[15].data;

            ssbo[3] = push_index[0].data;
            ssbo[4] = push_index[1].data;
            ssbo[5] = push_index[2].data;

            ssbo[6] = indirect_index[0].data;
            ssbo[7] = indirect_index[1].data;
            ssbo[8] = indirect_index[2].data;

            ssbo[9] = indirect_index_array[0].data;
            ssbo[10] = indirect_index_array[1].data;
            ssbo[11] = indirect_index_array[2].data;
            ssbo[12] = indirect_index_array[3].data;
        }
    )glsl";

    VkDescriptorSetAndBindingMappingEXT mappings[5];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0);  // SSBO
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = 0;
    mappings[0].sourceData.constantOffset.heapArrayStride = 0;
    // Start at UBO[0] and each index is one UBO
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = (uint32_t)resource_stride;
    mappings[1].sourceData.constantOffset.heapArrayStride = (uint32_t)resource_stride;
    // Start at UBO[4] and each index is 2 UBO
    mappings[2] = MakeSetAndBindingMappingEXT(0, 2);
    mappings[2].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_PUSH_INDEX_EXT;
    mappings[2].sourceData.pushIndex.heapOffset = (uint32_t)resource_stride;
    mappings[2].sourceData.pushIndex.heapArrayStride = (uint32_t)resource_stride * 2;
    mappings[2].sourceData.pushIndex.heapIndexStride = (uint32_t)resource_stride * 2;
    mappings[2].sourceData.pushIndex.pushOffset = 8;  // value = 2
    // Start at UBO[8] and each index is 3 UBO
    mappings[3] = MakeSetAndBindingMappingEXT(0, 3);
    mappings[3].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_EXT;
    mappings[3].sourceData.indirectIndex.heapOffset = (uint32_t)resource_stride;
    mappings[3].sourceData.indirectIndex.heapArrayStride = (uint32_t)resource_stride * 3;
    mappings[3].sourceData.indirectIndex.heapIndexStride = (uint32_t)resource_stride * 4;
    mappings[3].sourceData.indirectIndex.pushOffset = 32;
    mappings[3].sourceData.indirectIndex.addressOffset = (uint32_t)ubo_offset * 2;  // value 2
    // Start at UBO[2], and using the final 16 bytes of the UBO we index at
    // [+0, +2, +4, +3]
    mappings[4] = MakeSetAndBindingMappingEXT(0, 4);
    mappings[4].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_INDIRECT_INDEX_ARRAY_EXT;
    mappings[4].sourceData.indirectIndexArray.heapOffset = (uint32_t)resource_stride * 3;
    mappings[4].sourceData.indirectIndexArray.pushOffset = 32;
    mappings[4].sourceData.indirectIndexArray.addressOffset = (uint32_t)indirect_array_offset;
    mappings[4].sourceData.indirectIndexArray.heapIndexStride = 1;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 5u;
    mapping_info.pMappings = mappings;

    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    m_command_buffer.PushDataEXT(0, 32, push_data_uint);
    m_command_buffer.PushDataEXT(32, sizeof(VkDeviceAddress), &indirect_ubo);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();

    m_default_queue->SubmitAndWait(m_command_buffer);

    uint32_t* ssbo_data = (uint32_t*)ssbo_buffer.Memory().Map();
    if (!IsPlatformMockICD()) {
        ASSERT_TRUE(ssbo_data[0] == 0x4);
        ASSERT_TRUE(ssbo_data[1] == 0x8);
        ASSERT_TRUE(ssbo_data[2] == 0xf);

        ASSERT_TRUE(ssbo_data[3] == 0x4);
        ASSERT_TRUE(ssbo_data[4] == 0x6);
        ASSERT_TRUE(ssbo_data[5] == 0x8);

        ASSERT_TRUE(ssbo_data[6] == 0x8);
        ASSERT_TRUE(ssbo_data[7] == 0xb);
        ASSERT_TRUE(ssbo_data[8] == 0xe);

        ASSERT_TRUE(ssbo_data[9] == 0x2);
        ASSERT_TRUE(ssbo_data[10] == 0x4);
        ASSERT_TRUE(ssbo_data[11] == 0x6);
        ASSERT_TRUE(ssbo_data[12] == 0x5);
    }
}

TEST_F(PositiveDescriptorHeapEXT, ReservedRangeInFront) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    const VkDeviceSize image_offset = 0u;
    const VkDeviceSize buffer_offset = Align(heap_props.imageDescriptorSize, heap_props.resourceHeapAlignment);
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(buffer_offset + heap_props.bufferDescriptorSize, true);
    desc_heap.CreateSamplerHeap(heap_props.samplerDescriptorSize, true);

    const uint32_t resource_rr_offset = static_cast<uint32_t>(heap_props.minResourceHeapReservedRange);
    const uint32_t sampler_rr_offset = static_cast<uint32_t>(heap_props.minSamplerHeapReservedRange);

    vkt::Buffer buffer(*m_device, sizeof(float) * 4u, VK_BUFFER_USAGE_2_STORAGE_BUFFER_BIT_KHR, vkt::device_address);
    vkt::Image image(*m_device, 32u, 32u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);

    desc_heap.WriteImageDescriptorAtOffset(image, resource_rr_offset + image_offset);
    desc_heap.WriteBufferDescriptorAtOffset(buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, resource_rr_offset + buffer_offset);
    desc_heap.WriteSamplerDescriptor();

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D tex;
        layout(set = 1, binding = 0) buffer ssbo {
            vec4 data;
        };
        void main() {
            data = texture(tex, vec2(0.5f));
        }
    )glsl";

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset = {};
    mappings[0].sourceData.constantOffset.heapOffset = resource_rr_offset;
    mappings[0].sourceData.constantOffset.samplerHeapOffset = sampler_rr_offset;
    mappings[1] = MakeSetAndBindingMappingEXT(1, 0);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset = {};
    mappings[1].sourceData.constantOffset.heapOffset = resource_rr_offset + static_cast<uint32_t>(buffer_offset);

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;

    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkClearColorValue color = {{0.2f, 0.4f, 0.6f, 0.8f}};
    VkImageSubresourceRange sub_range = {VK_IMAGE_ASPECT_COLOR_BIT, 0u, 1u, 0u, 1u};
    vk::CmdClearColorImage(m_command_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1u, &sub_range);

    m_command_buffer.TransitionLayout(image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdDispatch(m_command_buffer, 1u, 1u, 1u);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);

    if (!IsPlatformMockICD()) {
        float* data = static_cast<float*>(buffer.Memory().Map());
        for (uint32_t i = 0; i < 4; ++i) {
            ASSERT_NEAR(data[i], color.float32[i], 0.0001f);
        }
    }
}

TEST_F(PositiveDescriptorHeapEXT, ComputeShaderRecordMapping) {
    TEST_DESCRIPTION("You are allowed to have bogus SHADER_RECORD if it doesn't match anything in the shader");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    VkDescriptorSetAndBindingMappingEXT mappings[4];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_STORAGE_BUFFER_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_SHADER_RECORD_ADDRESS_EXT;
    mappings[2] = MakeSetAndBindingMappingEXT(1, 0);
    mappings[2].source = VK_DESCRIPTOR_MAPPING_SOURCE_SHADER_RECORD_ADDRESS_EXT;
    mappings[3] = MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_ACCELERATION_STRUCTURE_BIT_EXT);
    mappings[3].source = VK_DESCRIPTOR_MAPPING_SOURCE_SHADER_RECORD_ADDRESS_EXT;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 4;
    mapping_info.pMappings = mappings;

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) buffer A { uint a; };
        void main() {
            a = 2;
        }
    )glsl";
    VkShaderObj cs_module = VkShaderObj(*m_device, cs_source, VK_SHADER_STAGE_COMPUTE_BIT);

    VkPipelineCreateFlags2CreateInfoKHR pipeline_create_flags_2_create_info = vku::InitStructHelper();
    pipeline_create_flags_2_create_info.flags = VK_PIPELINE_CREATE_2_DESCRIPTOR_HEAP_BIT_EXT;

    CreateComputePipelineHelper pipe(*this, &pipeline_create_flags_2_create_info);
    pipe.cp_ci_.layout = VK_NULL_HANDLE;
    pipe.cp_ci_.stage = cs_module.GetStageCreateInfo(&mapping_info);
    pipe.CreateComputePipeline(false);
}

TEST_F(PositiveDescriptorHeapEXT, MaxBindingCount) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.bufferDescriptorSize * 2);

    vkt::Buffer ssbo_buffer(*m_device, 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);

    desc_heap.WriteBufferDescriptorAtOffset(ssbo_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0);
    desc_heap.WriteBufferDescriptorAtOffset(ssbo_buffer, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, heap_props.bufferDescriptorSize);

    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 0);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.heapOffset = 0;
    mappings[1] = MakeSetAndBindingMappingEXT(1, 252, UINT32_MAX);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[1].sourceData.constantOffset.heapOffset = (uint32_t)heap_props.bufferDescriptorSize;
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2;
    mapping_info.pMappings = mappings;

    char const* cs_source = R"glsl(
        #version 450
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) buffer A { uint a; };
        layout(set = 1, binding = 256) buffer B { uint b; };
        void main() {
            b = a;
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, EmbeddedSamplerAlignment) {
    TEST_DESCRIPTION("Ignore invalid sampler mappings when using embedded samplers");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    VkSamplerCreateInfo embedded_sampler = vku::InitStructHelper();
    VkDescriptorSetAndBindingMappingEXT mapping = MakeSetAndBindingMappingEXT(0, 1);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping.sourceData.constantOffset.samplerHeapOffset = 1;
    mapping.sourceData.constantOffset.samplerHeapArrayStride = 1;
    mapping.sourceData.constantOffset.pEmbeddedSampler = &embedded_sampler;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1;
    mapping_info.pMappings = &mapping;

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 1) uniform sampler2D tex;
        void main() {
            vec4 color = textureLod(tex, vec2(gl_GlobalInvocationID.xy), 0);
        }
    )glsl";
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);
}

TEST_F(PositiveDescriptorHeapEXT, ImageViewUsage) {
    AddRequiredExtensions(VK_KHR_EXTENDED_FLAGS_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::extendedFlags);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.imageDescriptorSize);

    vkt::Image image(*m_device, 32, 32, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT);

    VkImageViewUsage2CreateInfoKHR image_view_usage_ci = vku::InitStructHelper();
    image_view_usage_ci.usage = VK_IMAGE_USAGE_2_SAMPLED_BIT_KHR;

    VkImageViewCreateInfo view_ci = image.BasicViewCreatInfo();
    view_ci.pNext = &image_view_usage_ci;

    VkImageDescriptorInfoEXT image_info = vku::InitStructHelper();
    image_info.pView = &view_ci;
    image_info.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkResourceDescriptorInfoEXT descriptor_info = vku::InitStructHelper();
    descriptor_info.type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    descriptor_info.data.pImage = &image_info;

    VkHostAddressRangeEXT resource_host{desc_heap.resource_heap_data_, static_cast<size_t>(heap_props.imageDescriptorSize)};
    vk::WriteResourceDescriptorsEXT(*m_device, 1u, &descriptor_info, &resource_host);

    const char* fs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D tex;
        layout(location = 0) out vec4 color;
        void main() {
            color = texture(tex, vec2(0.0));
        }
    )glsl";

    VkSamplerCreateInfo sampler_info = SafeSaneSamplerCreateInfo();

    VkDescriptorSetAndBindingMappingEXT mapping =
        MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping.sourceData.constantOffset = {};
    mapping.sourceData.constantOffset.pEmbeddedSampler = &sampler_info;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    VkShaderObj vs_module = VkShaderObj(*m_device, kVertexMinimalGlsl, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj fs_module = VkShaderObj(*m_device, fs_source, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkPipelineShaderStageCreateInfo stages[2] = {vs_module.GetStageCreateInfo(), fs_module.GetStageCreateInfo(&mapping_info)};

    vkt::HeapGraphicsPipelineEXT pipe(*this, stages, 2);

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(m_renderPassBeginInfo);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);
    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, SecondSamplerHeap) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    if (heap_props.minSamplerHeapReservedRange == 0) {
        GTEST_SKIP() << "Test requires minSamplerHeapReservedRange != 0";
    }

    vkt::DescriptorHeapEXT heap1(*this);
    heap1.CreateSamplerHeap(heap_props.samplerDescriptorSize);
    vkt::DescriptorHeapEXT heap2(*this);
    heap2.CreateSamplerHeap(heap_props.samplerDescriptorSize);

    vkt::CommandBuffer cb1(*m_device, m_command_pool);
    vkt::CommandBuffer cb2(*m_device, m_command_pool);

    cb1.Begin();
    heap1.BindSamplerHeap(cb1);
    heap2.BindSamplerHeap(cb1);
    cb1.End();

    m_default_queue->SubmitAndWait(cb1);
    cb1.Destroy();

    cb2.Begin();
    heap1.BindSamplerHeap(cb2);
    heap2.BindSamplerHeap(cb2);
    cb2.End();
    m_default_queue->SubmitAndWait(cb2);
}

TEST_F(PositiveDescriptorHeapEXT, ArrayLengthBufferOfSameType) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    const char* cs_source = R"(
               OpCapability Shader
               OpMemoryModel Logical GLSL450
               OpEntryPoint GLCompute %main "main"
               OpExecutionMode %main LocalSize 1 1 1
               OpDecorate %rta ArrayStride 4
               OpMemberDecorate %SSBO 0 Offset 0
               OpDecorate %SSBO BufferBlock
               OpDecorate %a DescriptorSet 0
               OpDecorate %a Binding 0
               OpDecorate %b DescriptorSet 0
               OpDecorate %b Binding 1
       %void = OpTypeVoid
       %func = OpTypeFunction %void
       %uint = OpTypeInt 32 0
        %int = OpTypeInt 32 1
      %int_0 = OpConstant %int 0
        %rta = OpTypeRuntimeArray %uint
       %SSBO = OpTypeStruct %rta
   %ptr_ssbo = OpTypePointer Uniform %SSBO
   %ptr_uint = OpTypePointer Uniform %uint
          %a = OpVariable %ptr_ssbo Uniform
          %b = OpVariable %ptr_ssbo Uniform
       %main = OpFunction %void None %func
      %label = OpLabel
        %len = OpArrayLength %uint %b 0
         %pa = OpAccessChain %ptr_uint %a %int_0 %int_0
               OpStore %pa %len
               OpReturn
               OpFunctionEnd
    )";
    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeZeroSetAndBindingMappingEXT(0, 0, VK_DESCRIPTOR_MAPPING_SOURCE_PUSH_ADDRESS_EXT);
    mappings[1] = MakeZeroSetAndBindingMappingEXT(0, 1, VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT);
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info, SPV_SOURCE_ASM);
}

TEST_F(PositiveDescriptorHeapEXT, InputAttachment) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    InitRenderTarget();

    RenderPassSingleSubpass rp(*this);
    rp.AddAttachmentDescription(VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_LAYOUT_UNDEFINED);
    rp.AddInputAttachment(0, VK_IMAGE_LAYOUT_GENERAL);
    rp.CreateRenderPass();

    vkt::Image image(*m_device, 32, 32, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT);
    vkt::ImageView image_view = image.CreateView();
    vkt::Framebuffer fp(*m_device, rp, 1, &image_view.handle());

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.imageDescriptorSize);
    desc_heap.WriteImageDescriptor(image, VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, VK_IMAGE_LAYOUT_GENERAL);

    // yes READ_WRITE_IMAGE (https://gitlab.khronos.org/vulkan/vulkan/-/work_items/4948)
    VkDescriptorSetAndBindingMappingEXT mapping =
        MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_WRITE_IMAGE_BIT_EXT);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping.sourceData.constantOffset.heapOffset = 0u;
    mapping.sourceData.constantOffset.heapArrayStride = 0u;
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1;
    mapping_info.pMappings = &mapping;

    char const* fs_source = R"glsl(
        #version 450
        layout(location = 0) out vec4 color;
        layout(set = 0, binding = 0, input_attachment_index = 0) uniform subpassInput inputColor;
        void main() {
            color = subpassLoad(inputColor);
        }
    )glsl";

    VkShaderObj vs(*m_device, kVertexMinimalGlsl, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj fs(*m_device, fs_source, VK_SHADER_STAGE_FRAGMENT_BIT);
    VkPipelineShaderStageCreateInfo stages[2] = {vs.GetStageCreateInfo(), fs.GetStageCreateInfo(&mapping_info)};

    vkt::HeapGraphicsPipelineEXT pipe(*this, stages, 2, nullptr, rp);

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    m_command_buffer.BeginRenderPass(rp, fp, 32, 32);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);
    m_command_buffer.EndRenderPass();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, InputAttachmentLocalRead) {
    TEST_DESCRIPTION("Test both dynamic rendering and injecting a NonWritable");
    AddRequiredExtensions(VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::dynamicRendering);
    AddRequiredFeature(vkt::Feature::dynamicRenderingLocalRead);
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    const VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    vkt::Image image(*m_device, 32, 32, format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT);
    image.SetLayout(VK_IMAGE_LAYOUT_GENERAL);
    vkt::ImageView image_view = image.CreateView();

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.imageDescriptorSize);
    desc_heap.WriteImageDescriptor(image, VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, VK_IMAGE_LAYOUT_GENERAL);

    // Only possible with the NonWritable
    VkDescriptorSetAndBindingMappingEXT mapping =
        MakeSetAndBindingMappingEXT(0, 0, 1, VK_SPIRV_RESOURCE_TYPE_READ_ONLY_IMAGE_BIT_EXT);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping.sourceData.constantOffset.heapOffset = 0u;
    mapping.sourceData.constantOffset.heapArrayStride = 0u;
    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1;
    mapping_info.pMappings = &mapping;

    char const* fs_source = R"asm(
                OpCapability Shader
               OpCapability InputAttachment
               OpMemoryModel Logical GLSL450
               OpEntryPoint Fragment %main "main" %color
               OpExecutionMode %main OriginUpperLeft
               OpDecorate %color Location 0
               OpDecorate %inputColor Binding 0
               OpDecorate %inputColor DescriptorSet 0
               OpDecorate %inputColor InputAttachmentIndex 0
               ;; added which glslang, dxc, slang don't generate
               OpDecorate %inputColor NonWritable
       %void = OpTypeVoid
          %4 = OpTypeFunction %void
      %float = OpTypeFloat 32
    %v4float = OpTypeVector %float 4
%_ptr_Output_v4float = OpTypePointer Output %v4float
      %color = OpVariable %_ptr_Output_v4float Output
         %11 = OpTypeImage %float SubpassData 0 0 0 2 Unknown
%_ptr_UniformConstant_11 = OpTypePointer UniformConstant %11
 %inputColor = OpVariable %_ptr_UniformConstant_11 UniformConstant
        %int = OpTypeInt 32 1
      %int_0 = OpConstant %int 0
      %v2int = OpTypeVector %int 2
         %18 = OpConstantComposite %v2int %int_0 %int_0
       %main = OpFunction %void None %4
          %6 = OpLabel
         %14 = OpLoad %11 %inputColor
         %19 = OpImageRead %v4float %14 %18
               OpStore %color %19
               OpReturn
               OpFunctionEnd
    )asm";

    VkShaderObj vs(*m_device, kVertexMinimalGlsl, VK_SHADER_STAGE_VERTEX_BIT);
    VkShaderObj fs(*m_device, fs_source, VK_SHADER_STAGE_FRAGMENT_BIT, SPV_ENV_VULKAN_1_0, SPV_SOURCE_ASM);
    VkPipelineShaderStageCreateInfo stages[2] = {vs.GetStageCreateInfo(), fs.GetStageCreateInfo(&mapping_info)};

    uint32_t input_index = 0u;
    VkRenderingInputAttachmentIndexInfo inputs_info = vku::InitStructHelper();
    inputs_info.colorAttachmentCount = 1u;
    inputs_info.pColorAttachmentInputIndices = &input_index;

    VkPipelineRenderingCreateInfo pipeline_rendering_info = vku::InitStructHelper(&inputs_info);
    pipeline_rendering_info.colorAttachmentCount = 1u;
    pipeline_rendering_info.pColorAttachmentFormats = &format;

    vkt::HeapGraphicsPipelineEXT pipe(*this, stages, 2, &pipeline_rendering_info);

    VkRenderingAttachmentInfo color_attachment = vku::InitStructHelper();
    color_attachment.imageView = image_view;
    color_attachment.imageLayout = VK_IMAGE_LAYOUT_GENERAL;

    VkRenderingInfo rendering_info = vku::InitStructHelper();
    rendering_info.renderArea = {{0, 0}, {32, 32}};
    rendering_info.layerCount = 1u;
    rendering_info.colorAttachmentCount = 1u;
    rendering_info.pColorAttachments = &color_attachment;

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    m_command_buffer.BeginRendering(rendering_info);
    vk::CmdSetRenderingInputAttachmentIndicesKHR(m_command_buffer, &inputs_info);
    vk::CmdDraw(m_command_buffer, 3u, 1u, 0u, 0u);
    m_command_buffer.EndRendering();
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveDescriptorHeapEXT, EmbeddedSamplerOtherResourceType) {
    RETURN_IF_SKIP(InitBasicDescriptorHeap());
    if (heap_props.minSamplerHeapReservedRangeWithEmbedded <= heap_props.minSamplerHeapReservedRange) {
        GTEST_SKIP() << "minSamplerHeapReservedRangeWithEmbedded is not greater than minSamplerHeapReservedRange";
    }

    vkt::DescriptorHeapEXT desc_heap(*this);
    desc_heap.CreateResourceHeap(heap_props.imageDescriptorSize);
    desc_heap.CreateSamplerHeap(heap_props.samplerDescriptorSize);

    const char* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 1) uniform sampler2D tex;
        void main() {
            vec4 color = textureLod(tex, vec2(0.0f), 0.0f);
        }
    )glsl";

    VkSamplerCreateInfo embedded_sampler = vku::InitStructHelper();
    VkDescriptorSetAndBindingMappingEXT mappings[2];
    mappings[0] = MakeSetAndBindingMappingEXT(0, 1, 1, VK_SPIRV_RESOURCE_TYPE_SAMPLER_BIT_EXT);
    mappings[0].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mappings[0].sourceData.constantOffset.pEmbeddedSampler = &embedded_sampler;
    mappings[1] = MakeSetAndBindingMappingEXT(0, 1, 1, VK_SPIRV_RESOURCE_TYPE_COMBINED_SAMPLED_IMAGE_BIT_EXT);
    mappings[1].source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 2u;
    mapping_info.pMappings = mappings;
    vkt::HeapComputePipelineEXT pipe(*m_device, cs_source, SPV_ENV_VULKAN_1_0, &mapping_info);

    m_command_buffer.Begin();
    desc_heap.BindResourceHeap(m_command_buffer);
    desc_heap.BindSamplerHeap(m_command_buffer);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdDispatch(m_command_buffer, 1u, 1u, 1u);
    m_command_buffer.End();
}

TEST_F(PositiveDescriptorHeapEXT, MaxEmbeddedSamplersShared) {
    TEST_DESCRIPTION("Embedded samplers with the same create info count once towards maxDescriptorHeapEmbeddedSamplers");
    RETURN_IF_SKIP(InitBasicDescriptorHeap());

    if (!IsPlatformMockICD()) {
        GTEST_SKIP() << "Test only for MockICD.";
    }

    const uint32_t max_samplers = heap_props.maxDescriptorHeapEmbeddedSamplers;
    VkSamplerCreateInfo sampler_info = vku::InitStructHelper();

    VkDescriptorSetAndBindingMappingEXT mapping = MakeSetAndBindingMappingEXT(0, 0);
    mapping.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT;
    mapping.sourceData.constantOffset.pEmbeddedSampler = &sampler_info;

    VkShaderDescriptorSetAndBindingMappingInfoEXT mapping_info = vku::InitStructHelper();
    mapping_info.mappingCount = 1u;
    mapping_info.pMappings = &mapping;

    char const* cs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) uniform sampler2D tex;
        void main() {
            vec4 color = textureLod(tex, vec2(0.0f), 0.0f);
        }
    )glsl";
    VkShaderObj cs_module(*m_device, cs_source, VK_SHADER_STAGE_COMPUTE_BIT);

    VkPipelineCreateFlags2CreateInfo pipeline_create_flags_2_create_info = vku::InitStructHelper();
    pipeline_create_flags_2_create_info.flags = VK_PIPELINE_CREATE_2_DESCRIPTOR_HEAP_BIT_EXT;

    VkComputePipelineCreateInfo pipe_ci = vku::InitStructHelper(&pipeline_create_flags_2_create_info);
    pipe_ci.layout = VK_NULL_HANDLE;
    pipe_ci.stage = cs_module.GetStageCreateInfo(&mapping_info);

    std::vector<vkt::Pipeline> pipes(max_samplers + 1);
    for (uint32_t i = 0; i < max_samplers + 1; ++i) {
        pipes[i].Init(*m_device, pipe_ci);
    }
}
