/*
 * Copyright (c) 2020-2026 The Khronos Group Inc.
 * Copyright (c) 2020-2026 Valve Corporation
 * Copyright (c) 2020-2026 LunarG, Inc.
 * Copyright (c) 2020-2026 Google, Inc.
 * Copyright (c) 2023-2026 NVIDIA Corporation
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 */

#include "layer_validation_tests.h"
#include "pipeline_helper.h"
#include "descriptor_helper.h"

class PositiveGpuAVCooperativeVector : public GpuAVTest {};

TEST_F(PositiveGpuAVCooperativeVector, CooperativeVector) {
    TEST_DESCRIPTION("GPU AV positive test for CooperativeVector");
    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_NV_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredExtensions(VK_EXT_SHADER_REPLICATED_COMPOSITES_EXTENSION_NAME);
    AddRequiredExtensions(VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::cooperativeVectorTraining);
    AddRequiredFeature(vkt::Feature::storageBuffer8BitAccess);
    AddRequiredFeature(vkt::Feature::shaderInt8);
    AddRequiredFeature(vkt::Feature::shaderFloat16);
    AddRequiredFeature(vkt::Feature::shaderReplicatedComposites);
    AddRequiredFeature(vkt::Feature::bufferDeviceAddress);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    RETURN_IF_SKIP(InitGpuAvFramework());
    RETURN_IF_SKIP(InitState());

    vkt::Buffer buffer(*m_device, 4096, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vkt::device_address);

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_NV_cooperative_vector : enable
        #extension GL_KHR_shader_subgroup_basic : enable
        #extension GL_KHR_memory_scope_semantics : enable
        #extension GL_EXT_shader_explicit_arithmetic_types : enable

        layout(set = 0, binding = 0) buffer foo {
            uint8_t x[];
        } b;

        void main() {
            coopvecNV<float16_t, 8> v;
            coopVecLoadNV(v, b.x, 0);
            coopVecMatMulNV(v, v, gl_ComponentTypeFloat16NV, b.x, 0, gl_ComponentTypeFloat16NV, 8, 8, gl_CooperativeVectorMatrixLayoutInferencingOptimalNV, false, 0);
            coopVecMatMulAddNV(v, v, gl_ComponentTypeFloat16NV, b.x, 0, gl_ComponentTypeFloat16NV, b.x, 0, gl_ComponentTypeFloat16NV, 8, 8, gl_CooperativeVectorMatrixLayoutInferencingOptimalNV, false, 0);
            coopVecStoreNV(v, b.x, 16);
            coopVecReduceSumAccumulateNV(v, b.x, 0);
            coopVecOuterProductAccumulateNV(v, v, b.x, 0, 0, gl_CooperativeVectorMatrixLayoutTrainingOptimalNV, gl_ComponentTypeFloat16NV);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_ALL, nullptr}};
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_2);
    pipe.CreateComputePipeline();

    pipe.descriptor_set_.WriteDescriptorBufferInfo(0, buffer, 0, VK_WHOLE_SIZE, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    pipe.descriptor_set_.UpdateDescriptorSets();

    m_command_buffer.Begin();
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdBindDescriptorSets(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe.pipeline_layout_, 0, 1,
                              &pipe.descriptor_set_.set_, 0, nullptr);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();

    m_default_queue->SubmitAndWait(m_command_buffer);
}

TEST_F(PositiveGpuAVCooperativeVector, CooperativeVectorEXT) {
    TEST_DESCRIPTION("Instrument and dispatch an EXT cooperative vector matrix load, multiply, outer product, and accumulation.");
    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::cooperativeVectorTraining);
    AddRequiredFeature(vkt::Feature::shaderFloat16);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModelDeviceScope);
    RETURN_IF_SKIP(InitGpuAvFramework());
    RETURN_IF_SKIP(InitState());

    VkPhysicalDeviceCooperativeVectorPropertiesEXT properties = vku::InitStructHelper();
    GetPhysicalDeviceProperties2(properties);
    if (!properties.cooperativeVectorTrainingFloat32Accumulation) {
        GTEST_SKIP() << "cooperativeVectorTrainingFloat32Accumulation is not supported";
    }
    m_errorMonitor->ExpectSuccess(kErrorBit | kWarningBit);

    // The FP16 input matrix has four rows with a 16-byte stride.
    vkt::Buffer matrix_buffer(*m_device, 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, kHostVisibleMemProps);
    memset(matrix_buffer.Memory().Map(), 0, 64);
    matrix_buffer.Memory().Unmap();

    size_t accumulator_size = 0;
    VkConvertCooperativeVectorMatrixInfoEXT info = vku::InitStructHelper();
    info.pDstSize = &accumulator_size;
    info.srcComponentType = VK_COMPONENT_TYPE_FLOAT32_KHR;
    info.dstComponentType = VK_COMPONENT_TYPE_FLOAT32_KHR;
    info.numRows = 4;
    info.numColumns = 4;
    info.srcLayout = VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_ROW_MAJOR_EXT;
    info.srcStride = 4 * sizeof(float);
    info.dstLayout = VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_TRAINING_OPTIMAL_EXT;
    ASSERT_EQ(VK_SUCCESS, vk::ConvertCooperativeVectorMatrixEXT(*m_device, &info));
    ASSERT_GT(accumulator_size, 0u);

    // The FP32 training layout can be initialized as an array of zero elements.
    vkt::Buffer accumulator_buffer(*m_device, accumulator_size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, kHostVisibleMemProps);
    memset(accumulator_buffer.Memory().Map(), 0, accumulator_size);
    accumulator_buffer.Memory().Unmap();

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        #extension GL_EXT_shader_explicit_arithmetic_types_float16 : require

        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) readonly buffer Matrix { float data[]; } matrix_buffer;
        layout(set = 0, binding = 1) buffer Accumulator { float data[]; } accumulator_buffer;

        void main() {
            coopvecmatEXT<gl_ComponentTypeFloat16EXT, 4, 4, gl_MatrixUseA> matrix;
            coopVecMatrixLoadEXT(matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutRowMajorEXT, false);

            // Use the first row's padding to exercise an ordinary SSBO load under GPU-AV.
            f16vec4 input_values = f16vec4(float16_t(matrix_buffer.data[2u + gl_GlobalInvocationID.x]));
            f16vec4 result;
            coopVecMatMulEXT(result, matrix, input_values, gl_ComponentTypeFloat16EXT);

            coopvecmatEXT<gl_ComponentTypeFloat32EXT, 4, 4, gl_MatrixUseAccumulator> accumulator;
            coopVecOuterProductEXT(accumulator, result, input_values);
            coopVecMatrixAccumulateEXT(accumulator, accumulator_buffer.data, 0u, 0u,
                                       gl_CooperativeVectorMatrixLayoutTrainingOptimalEXT);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.dsl_bindings_ = {
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
    };
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3);
    pipe.CreateComputePipeline();

    pipe.descriptor_set_.WriteDescriptorBufferInfo(0, matrix_buffer, 0, VK_WHOLE_SIZE, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    pipe.descriptor_set_.WriteDescriptorBufferInfo(1, accumulator_buffer, 0, VK_WHOLE_SIZE, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    pipe.descriptor_set_.UpdateDescriptorSets();

    m_command_buffer.Begin();
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
    vk::CmdBindDescriptorSets(m_command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipe.pipeline_layout_, 0, 1,
                              &pipe.descriptor_set_.set_, 0, nullptr);
    vk::CmdDispatch(m_command_buffer, 1, 1, 1);
    m_command_buffer.End();

    m_default_queue->SubmitAndWait(m_command_buffer);
    m_errorMonitor->Finish();
}
