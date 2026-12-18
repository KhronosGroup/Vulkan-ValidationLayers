/*
 * Copyright (c) 2023-2026 The Khronos Group Inc.
 * Copyright (c) 2023-2026 Valve Corporation
 * Copyright (c) 2023-2026 LunarG, Inc.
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

class NegativeShaderCooperativeVector : public VkLayerTest {
  public:
    void SetupConvertCooperativeVectorMatrixTest(const char* extension = VK_NV_COOPERATIVE_VECTOR_EXTENSION_NAME);
    void SetupCmdConvertCooperativeVectorMatrixTest(const char* extension = VK_NV_COOPERATIVE_VECTOR_EXTENSION_NAME);
    void RunSPIRVTest(const char* expected_error, const char* shaderBody, uint32_t count = 1);

    VkConvertCooperativeVectorMatrixInfoNV info;
    size_t dstSize;
    uint8_t src[16 * 32 * 4], dst[16 * 32 * 4];
    vkt::Buffer src_buffer, dst_buffer;
};

void NegativeShaderCooperativeVector::SetupConvertCooperativeVectorMatrixTest(const char* extension) {
    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(extension);
    AddRequiredExtensions(VK_EXT_SHADER_REPLICATED_COMPOSITES_EXTENSION_NAME);
    AddRequiredExtensions(VK_EXT_SHADER_FLOAT8_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::storageBuffer8BitAccess);
    AddRequiredFeature(vkt::Feature::shaderInt8);
    AddRequiredFeature(vkt::Feature::shaderFloat16);
    AddRequiredFeature(vkt::Feature::shaderFloat64);
    AddRequiredFeature(vkt::Feature::shaderReplicatedComposites);
    AddRequiredFeature(vkt::Feature::bufferDeviceAddress);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::cooperativeVectorTraining);
    RETURN_IF_SKIP(Init());

    // initialize info to reasonable values
    info = vku::InitStructHelper();
    dstSize = 16 * 32 * 2;
    info.srcSize = 16 * 32 * 2;
    info.srcData.hostAddress = nullptr;
    info.pDstSize = &dstSize;
    info.dstData.hostAddress = nullptr;
    info.srcComponentType = VK_COMPONENT_TYPE_FLOAT16_KHR;
    info.dstComponentType = VK_COMPONENT_TYPE_FLOAT16_KHR;
    info.numRows = 16;
    info.numColumns = 32;
    info.srcLayout = VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_ROW_MAJOR_NV;
    info.srcStride = 64;
    info.dstLayout = VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_ROW_MAJOR_NV;
    info.dstStride = 64;

    info.srcData.hostAddress = src;
    info.dstData.hostAddress = dst;
}

void NegativeShaderCooperativeVector::SetupCmdConvertCooperativeVectorMatrixTest(const char* extension) {
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest(extension));

    src_buffer = vkt::Buffer(*m_device, 16 * 32 * 4, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, vkt::device_address);
    dst_buffer = vkt::Buffer(*m_device, 16 * 32 * 4, VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, vkt::device_address);
    info.srcData.deviceAddress = src_buffer.Address();
    info.dstData.deviceAddress = dst_buffer.Address();

    m_command_buffer.Begin();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertEXTSrcStrideTooSmall) {
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME));

    info.srcStride = 62;
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-srcLayout-10077");
    vk::ConvertCooperativeVectorMatrixEXT(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, DeviceConvertEXTInvalidAddress) {
    RETURN_IF_SKIP(SetupCmdConvertCooperativeVectorMatrixTest(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME));

    info.srcData.deviceAddress = 64;
    m_errorMonitor->SetDesiredError("VUID-VkDeviceAddress-size-11364");
    vk::CmdConvertCooperativeVectorMatrixEXT(m_command_buffer, 1, &info);
    m_errorMonitor->VerifyFound();
    m_command_buffer.End();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertDstAddressNull) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - dst address should also be null");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.srcData.hostAddress = nullptr;
    m_errorMonitor->SetDesiredError("VUID-vkConvertCooperativeVectorMatrixEXT-pInfo-10073");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertSrcTooSmall) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - src size is too small");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.srcSize--;
    m_errorMonitor->SetDesiredError("VUID-vkConvertCooperativeVectorMatrixEXT-pInfo-10074");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertDstTooSmall) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - dst size is too small");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    dstSize--;
    m_errorMonitor->SetDesiredError("VUID-vkConvertCooperativeVectorMatrixEXT-pInfo-10075");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertOverlap) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - detect overlapping ranges");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.dstData.hostAddress = &src[info.srcSize - 1];
    m_errorMonitor->SetDesiredError("VUID-vkConvertCooperativeVectorMatrixEXT-pInfo-10076");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertSrcStrideTooSmall) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - src stride too small");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.srcStride = 62;
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-srcLayout-10077");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertSrcStrideUnaligned) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - src stride unaligned");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.srcStride = 65;
    info.srcSize = 65 * 16;
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-srcLayout-10077");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertDstStrideTooSmall) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - dst stride too small");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.dstStride = 62;
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-dstLayout-10078");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertDstStrideUnaligned) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - dst stride unaligned");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.dstStride = 65;
    dstSize = 65 * 16;
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-dstLayout-10078");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertSrcComponentUnsupported) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - src component unsupported");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.srcComponentType = VK_COMPONENT_TYPE_SINT32_KHR;
    info.srcStride = 32 * 4;
    info.srcSize = 16 * 32 * 4;
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-srcComponentType-10081");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertUnsupportedConversion) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - unsupported conversion");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.srcComponentType = VK_COMPONENT_TYPE_FLOAT_E4M3_NV;
    info.dstComponentType = VK_COMPONENT_TYPE_FLOAT_E5M2_NV;
    info.srcLayout = VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_INFERENCING_OPTIMAL_NV;
    info.dstLayout = VK_COOPERATIVE_VECTOR_MATRIX_LAYOUT_INFERENCING_OPTIMAL_NV;
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-srcComponentType-10081");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertUnsupportedFP8Layout) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - unsupported fp8 layout");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.dstComponentType = VK_COMPONENT_TYPE_FLOAT_E4M3_NV;
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-dstComponentType-10082");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, HostConvertUnsupportedMatrixType) {
    TEST_DESCRIPTION("vkConvertCooperativeVectorMatrixNV - unsupported matrix type");
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    info.srcComponentType = VK_COMPONENT_TYPE_SINT32_KHR;
    info.srcStride = 32 * 4;
    info.srcSize = 16 * 32 * 4;
    info.dstComponentType = VK_COMPONENT_TYPE_SINT32_KHR;
    info.dstStride = 32 * 4;
    dstSize = 16 * 32 * 4;
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-srcComponentType-10079");
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-dstComponentType-10080");
    vk::ConvertCooperativeVectorMatrixNV(*m_device, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, DeviceConvertUnalignedSrcAddress) {
    TEST_DESCRIPTION("vkCmdConvertCooperativeVectorMatrixNV - unaligned src address");
    RETURN_IF_SKIP(SetupCmdConvertCooperativeVectorMatrixTest());

    info.srcData.deviceAddress++;
    m_errorMonitor->SetDesiredError("VUID-vkCmdConvertCooperativeVectorMatrixEXT-pInfo-10084");
    vk::CmdConvertCooperativeVectorMatrixNV(m_command_buffer, 1, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, DeviceConvertUnalignedDstAddress) {
    TEST_DESCRIPTION("vkCmdConvertCooperativeVectorMatrixNV - unaligned dst address");
    RETURN_IF_SKIP(SetupCmdConvertCooperativeVectorMatrixTest());

    info.dstData.deviceAddress++;
    m_errorMonitor->SetDesiredError("VUID-vkCmdConvertCooperativeVectorMatrixEXT-pInfo-10085");
    vk::CmdConvertCooperativeVectorMatrixNV(m_command_buffer, 1, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, DeviceConvertSrcTooSmall) {
    TEST_DESCRIPTION("vkCmdConvertCooperativeVectorMatrixNV - src too small");
    RETURN_IF_SKIP(SetupCmdConvertCooperativeVectorMatrixTest());

    info.srcSize--;
    m_errorMonitor->SetDesiredError("VUID-vkCmdConvertCooperativeVectorMatrixEXT-pInfo-10086");
    vk::CmdConvertCooperativeVectorMatrixNV(m_command_buffer, 1, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, DeviceConvertDstTooSmall) {
    TEST_DESCRIPTION("vkCmdConvertCooperativeVectorMatrixNV - dst too small");
    RETURN_IF_SKIP(SetupCmdConvertCooperativeVectorMatrixTest());

    dstSize--;
    m_errorMonitor->SetDesiredError("VUID-vkCmdConvertCooperativeVectorMatrixEXT-pInfo-10087");
    vk::CmdConvertCooperativeVectorMatrixNV(m_command_buffer, 1, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, DeviceConvertOverlap) {
    TEST_DESCRIPTION("vkCmdConvertCooperativeVectorMatrixNV - overlapping ranges");
    RETURN_IF_SKIP(SetupCmdConvertCooperativeVectorMatrixTest());

    VkConvertCooperativeVectorMatrixInfoNV infos[2] = {info, info};
    infos[1].srcData.deviceAddress += 64;
    infos[1].dstData.deviceAddress = infos[0].srcData.deviceAddress + infos[1].srcSize;
    m_errorMonitor->SetDesiredError("VUID-vkCmdConvertCooperativeVectorMatrixEXT-None-10088");
    vk::CmdConvertCooperativeVectorMatrixNV(m_command_buffer, 2, infos);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, DeviceConvertSrcAddressInvalid) {
    TEST_DESCRIPTION("vkCmdConvertCooperativeVectorMatrixNV - src not from a buffer");
    RETURN_IF_SKIP(SetupCmdConvertCooperativeVectorMatrixTest());

    info.srcData.deviceAddress = 64;
    m_errorMonitor->SetDesiredError("VUID-VkDeviceAddress-size-11364");
    vk::CmdConvertCooperativeVectorMatrixNV(m_command_buffer, 1, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, DeviceConvertDstAddressInvalid) {
    TEST_DESCRIPTION("vkCmdConvertCooperativeVectorMatrixNV - dst not from a buffer");
    RETURN_IF_SKIP(SetupCmdConvertCooperativeVectorMatrixTest());

    info.dstData.deviceAddress = 64;
    m_errorMonitor->SetDesiredError("VUID-VkDeviceAddress-size-11364");
    vk::CmdConvertCooperativeVectorMatrixNV(m_command_buffer, 1, &info);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, DeviceConvertUnsupportedMatrixType) {
    TEST_DESCRIPTION("vkCmdConvertCooperativeVectorMatrixNV - unsupported matrix type");
    RETURN_IF_SKIP(SetupCmdConvertCooperativeVectorMatrixTest());

    info.srcComponentType = VK_COMPONENT_TYPE_SINT32_KHR;
    info.srcStride = 32 * 4;
    info.srcSize = 16 * 32 * 4;
    info.dstComponentType = VK_COMPONENT_TYPE_SINT32_KHR;
    info.dstStride = 32 * 4;
    dstSize = 16 * 32 * 4;
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-srcComponentType-10079");
    m_errorMonitor->SetDesiredError("VUID-VkConvertCooperativeVectorMatrixInfoEXT-dstComponentType-10080");
    vk::CmdConvertCooperativeVectorMatrixNV(m_command_buffer, 1, &info);
    m_errorMonitor->VerifyFound();
}

void NegativeShaderCooperativeVector::RunSPIRVTest(const char* expected_error, const char* shaderBody, uint32_t count) {
    RETURN_IF_SKIP(SetupConvertCooperativeVectorMatrixTest());

    std::string shader_source = std::string(R"(
        #version 450
        #extension GL_NV_cooperative_vector : enable
        #extension GL_KHR_shader_subgroup_basic : enable
        #extension GL_KHR_memory_scope_semantics : enable
        #extension GL_EXT_shader_explicit_arithmetic_types : enable
        layout(set=0, binding=0) buffer Buf { uint8_t x[]; } b;
        shared uint8_t sh[128];
        void main() {
        )") + std::string(shaderBody) +
                                std::string(R"(
       }
    )");

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source.c_str(), VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    m_errorMonitor->SetDesiredError(expected_error, count);
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVTooManyComponents) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-maxCooperativeVectorComponents-10094",
                 R"(
                coopvecNV<float16_t, 9999> A = coopvecNV<float16_t, 9999>(0);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVUnsupportedComponentType) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpTypeCooperativeVector-10095",
                 R"(
                coopvecNV<float64_t, 16> A = coopvecNV<float64_t, 16>(0);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVMatMulAddParams) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpCooperativeVectorMatrixMulNV-10089",
                 R"(
            coopvecNV<float16_t, 16> A;
            coopvecNV<float16_t, 32> R;
            coopVecMatMulAddNV(R, A, gl_ComponentTypeFloat16NV, b.x, 0, gl_ComponentTypeFloat64NV, b.x, 0, gl_ComponentTypeFloat16NV, 32, 16, gl_CooperativeVectorMatrixLayoutInferencingOptimalNV, false, 0);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVMatMulParams) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpCooperativeVectorMatrixMulNV-10089",
                 R"(
            coopvecNV<float16_t, 16> A;
            coopvecNV<float16_t, 32> R;
            coopVecMatMulNV(R, A, gl_ComponentTypeFloat16NV, b.x, 0, gl_ComponentTypeFloat64NV, 32, 16, gl_CooperativeVectorMatrixLayoutInferencingOptimalNV, false, 0);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVMatMulParamsInt) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpCooperativeVectorMatrixMulNV-10089",
                 R"(
            coopvecNV<int8_t, 16> A;
            coopvecNV<uint32_t, 32> R;
            coopVecMatMulNV(R, A, gl_ComponentTypeSignedInt8NV, b.x, 0, gl_ComponentTypeSignedInt8NV, 32, 16, gl_CooperativeVectorMatrixLayoutInferencingOptimalNV, false, 0);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVFP8Layout) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpCooperativeVectorMatrixMulNV-10090",
                 R"(
            coopvecNV<float16_t, 16> A;
            coopvecNV<float16_t, 32> R;
            coopVecMatMulAddNV(R, A, gl_ComponentTypeFloatE4M3NV, b.x, 0, gl_ComponentTypeFloatE4M3NV, b.x, 0, gl_ComponentTypeFloat16NV, 32, 16, gl_CooperativeVectorMatrixLayoutRowMajorNV, false, 0);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVReduceSumType) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpCooperativeVectorReduceSumAccumulateNV-10092",
                 R"(
            coopvecNV<int32_t, 16> A;
            coopVecReduceSumAccumulateNV(A, b.x, 0);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVReduceSumStorageClass) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpCooperativeVectorReduceSumAccumulateNV-10092",
                 R"(
            coopvecNV<float16_t, 16> A;
            coopVecReduceSumAccumulateNV(A, sh, 0);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVOuterProductType) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpCooperativeVectorOuterProductAccumulateNV-10093",
                 R"(
            coopvecNV<float32_t, 16> A;
            coopvecNV<float32_t, 16> B;
            coopVecOuterProductAccumulateNV(A, B, b.x, 0, 0, gl_CooperativeVectorMatrixLayoutTrainingOptimalNV, gl_ComponentTypeFloat16NV);
        )",
                 2);
}

TEST_F(NegativeShaderCooperativeVector, SPIRVOuterProductInterpretation) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpCooperativeVectorOuterProductAccumulateNV-10093",
                 R"(
            coopvecNV<float16_t, 16> A;
            coopvecNV<float16_t, 16> B;
            coopVecOuterProductAccumulateNV(A, B, b.x, 0, 0, gl_CooperativeVectorMatrixLayoutTrainingOptimalNV, gl_ComponentTypeFloat64NV);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVOuterProductLayout) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpCooperativeVectorOuterProductAccumulateNV-10093",
                 R"(
                coopvecNV<float16_t, 16> A;
                coopVecOuterProductAccumulateNV(A, A, b.x, 0, 0, gl_CooperativeVectorMatrixLayoutInferencingOptimalNV, gl_ComponentTypeFloat16NV);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVOuterProductStorageClass) {
    TEST_DESCRIPTION("Validate Cooperative Vector SPIR-V environment rules.");

    RunSPIRVTest("VUID-RuntimeSpirv-OpCooperativeVectorOuterProductAccumulateNV-10093",
                 R"(
                coopvecNV<float16_t, 16> A;
                coopVecOuterProductAccumulateNV(A, A, sh, 0, 0, gl_CooperativeVectorMatrixLayoutTrainingOptimalNV, gl_ComponentTypeFloat16NV);
        )");
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTUnsupportedMatrixComponentType) {
    TEST_DESCRIPTION("Validate the component type of an EXT cooperative vector matrix used for multiplication.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    RETURN_IF_SKIP(Init());

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) readonly buffer MatrixBuffer { float data[]; } matrix_buffer;
        void main() {
            coopvecmatEXT<gl_ComponentTypeFloat64EXT, 4, 4, gl_MatrixUseA> matrix;
            coopVecMatrixLoadEXT(matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutInferencingOptimalEXT, false);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-OpTypeCooperativeVectorMatrixEXT-12577");
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTUnsupportedAccumulatorType) {
    TEST_DESCRIPTION("Validate FP16 cooperative vector accumulator types on devices without FP16 training accumulation.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::cooperativeVectorTraining);
    AddRequiredFeature(vkt::Feature::shaderFloat16);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    RETURN_IF_SKIP(Init());

    VkPhysicalDeviceCooperativeVectorPropertiesEXT properties = vku::InitStructHelper();
    GetPhysicalDeviceProperties2(properties);
    if (properties.cooperativeVectorTrainingFloat16Accumulation) {
        GTEST_SKIP() << "Cannot execute test because float16 cooperative vector accumulation is supported";
    }

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        #extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
        layout(local_size_x = 1) in;
        void main() {
            coopvecmatEXT<gl_ComponentTypeFloat16EXT, 4, 4, gl_MatrixUseAccumulator> accumulator;
            coopVecOuterProductEXT(accumulator, f16vec4(float16_t(1.0)), f16vec4(float16_t(2.0)));
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3);
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-OpTypeCooperativeVectorMatrixEXT-12578");
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTMatrixDimensions) {
    TEST_DESCRIPTION("Validate EXT cooperative vector matrix dimensions against maxCooperativeVectorComponents.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    RETURN_IF_SKIP(Init());

    VkPhysicalDeviceCooperativeVectorPropertiesEXT properties = vku::InitStructHelper();
    GetPhysicalDeviceProperties2(properties);
    constexpr uint32_t max_test_dimension = 1u << 20;
    if (properties.maxCooperativeVectorComponents >= max_test_dimension) {
        GTEST_SKIP() << "maxCooperativeVectorComponents is too large for this test";
    }

    const uint32_t invalid_dimension = properties.maxCooperativeVectorComponents + 1;
    const VkSpecializationMapEntry map_entry = {0, 0, sizeof(invalid_dimension)};
    const VkSpecializationInfo specialization_info = {1, &map_entry, sizeof(invalid_dimension), &invalid_dimension};
    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) readonly buffer MatrixBuffer { float data[]; } matrix_buffer;
        void main() {
            layout(constant_id = 0) const uint invalid_dimension = 1;
            coopvecmatEXT<gl_ComponentTypeFloat16EXT, invalid_dimension, 1, gl_MatrixUseA> tall_matrix;
            coopvecmatEXT<gl_ComponentTypeFloat16EXT, 1, invalid_dimension, gl_MatrixUseA> wide_matrix;
            coopVecMatrixLoadEXT(tall_matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutRowMajorEXT, false);
            coopVecMatrixLoadEXT(wide_matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutRowMajorEXT, false);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3, SPV_SOURCE_GLSL,
                           &specialization_info);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-maxCooperativeVectorComponents-12583", 2);
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTMatrixLoadTranspose) {
    TEST_DESCRIPTION("Validate transpose support for an EXT cooperative vector matrix load.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    RETURN_IF_SKIP(Init());

    uint32_t property_count = 0;
    vk::GetPhysicalDeviceCooperativeVectorPropertiesEXT(Gpu(), &property_count, nullptr);
    std::vector<VkCooperativeVectorPropertiesEXT> properties(property_count, vku::InitStruct<VkCooperativeVectorPropertiesEXT>());
    vk::GetPhysicalDeviceCooperativeVectorPropertiesEXT(Gpu(), &property_count, properties.data());
    for (const auto& property : properties) {
        if (property.matrixInterpretation == VK_COMPONENT_TYPE_SINT8_KHR && property.transpose) {
            GTEST_SKIP() << "Cannot execute test because transpose is supported for signed int8 matrices";
        }
    }

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) readonly buffer MatrixBuffer { float data[]; } matrix_buffer;
        void main() {
            coopvecmatEXT<gl_ComponentTypeSignedInt8EXT, 4, 4, gl_MatrixUseA> matrix;
            coopVecMatrixLoadEXT(matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutInferencingOptimalEXT, true);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-OpCooperativeVectorMatrixLoadEXT-12579");
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTMatrixLoadStride) {
    TEST_DESCRIPTION("Validate the byte distance represented by a non-optimal EXT cooperative vector matrix stride.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    RETURN_IF_SKIP(Init());

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) readonly buffer MatrixBuffer { float data[]; } matrix_buffer;
        void main() {
            coopvecmatEXT<gl_ComponentTypeFloat16EXT, 4, 4, gl_MatrixUseA> matrix;
            coopVecMatrixLoadEXT(matrix, matrix_buffer.data, 0u, 3u,
                                 gl_CooperativeVectorMatrixLayoutRowMajorEXT, false);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-OpCooperativeVectorMatrixLoadEXT-12584");
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTMatrixLoadUntypedPointerStride) {
    TEST_DESCRIPTION("Validate that an EXT cooperative vector matrix stride is measured in bytes for an untyped pointer.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredExtensions(VK_KHR_SHADER_UNTYPED_POINTERS_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::shaderUntypedPointers);
    RETURN_IF_SKIP(Init());

    const char* shader_source = R"spirv(
               OpCapability Shader
               OpCapability UntypedPointersKHR
               OpCapability VulkanMemoryModel
               OpCapability CooperativeVectorEXT
               OpExtension "SPV_KHR_untyped_pointers"
               OpExtension "SPV_KHR_vulkan_memory_model"
               OpExtension "SPV_EXT_cooperative_vector"
               OpMemoryModel Logical Vulkan
               OpEntryPoint GLCompute %main "main" %buffer
               OpExecutionMode %main LocalSize 1 1 1
               OpDecorate %array ArrayStride 4
               OpDecorate %block Block
               OpMemberDecorate %block 0 Offset 0
               OpDecorate %buffer DescriptorSet 0
               OpDecorate %buffer Binding 0
       %void = OpTypeVoid
         %fn = OpTypeFunction %void
       %bool = OpTypeBool
        %u32 = OpTypeInt 32 0
      %false = OpConstantFalse %bool
         %u0 = OpConstant %u32 0
         %u1 = OpConstant %u32 1
         %u4 = OpConstant %u32 4
     %matrix = OpTypeCooperativeVectorMatrixEXT %u0 %u4 %u4 %u0
      %array = OpTypeRuntimeArray %u32
      %block = OpTypeStruct %array
       %uptr = OpTypeUntypedPointerKHR StorageBuffer
     %buffer = OpUntypedVariableKHR %uptr StorageBuffer %block
       %main = OpFunction %void None %fn
      %entry = OpLabel
        %ptr = OpUntypedAccessChainKHR %uptr %block %buffer %u0 %u0
     %loaded = OpCooperativeVectorMatrixLoadEXT %matrix %ptr %u0 %false %u4
               OpReturn
               OpFunctionEnd
    )spirv";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3, SPV_SOURCE_ASM);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-OpCooperativeVectorMatrixLoadEXT-12584");
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTMatrixMulProperties) {
    TEST_DESCRIPTION("Validate an EXT cooperative vector matrix multiply against a single advertised property entry.");

    const uint32_t input_interpretation = VK_COMPONENT_TYPE_FLOAT32_KHR;
    const VkSpecializationMapEntry map_entry = {0, 0, sizeof(input_interpretation)};
    const VkSpecializationInfo specialization_info = {1, &map_entry, sizeof(input_interpretation), &input_interpretation};

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::shaderFloat16);
    RETURN_IF_SKIP(Init());

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        #extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) readonly buffer MatrixBuffer { float data[]; } matrix_buffer;
        void main() {
            layout(constant_id = 0) const int input_interpretation = gl_ComponentTypeFloat16EXT;
            coopvecmatEXT<gl_ComponentTypeFloat16EXT, 4, 4, gl_MatrixUseA> matrix;
            f16vec4 result;
            coopVecMatrixLoadEXT(matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutRowMajorEXT, false);
            coopVecMatMulEXT(result, matrix, f16vec4(float16_t(1.0)), input_interpretation);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3, SPV_SOURCE_GLSL,
                           &specialization_info);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-OpCooperativeVectorMatrixMulEXT-12576");
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTMatrixMulInputType) {
    TEST_DESCRIPTION("Validate the input component type of an EXT cooperative vector matrix multiply.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::shaderFloat16);
    RETURN_IF_SKIP(Init());

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        #extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) readonly buffer MatrixBuffer { float data[]; } matrix_buffer;
        void main() {
            coopvecmatEXT<gl_ComponentTypeFloat16EXT, 4, 4, gl_MatrixUseA> matrix;
            f16vec4 result;
            coopVecMatrixLoadEXT(matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutRowMajorEXT, false);
            coopVecMatMulEXT(result, matrix, vec4(1.0), gl_ComponentTypeFloat16EXT);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-OpCooperativeVectorMatrixMulEXT-12576");
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTMatrixMulResultType) {
    TEST_DESCRIPTION("Validate the result component type of an EXT cooperative vector matrix multiply.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::shaderFloat16);
    RETURN_IF_SKIP(Init());

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        #extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) readonly buffer MatrixBuffer { float data[]; } matrix_buffer;
        void main() {
            coopvecmatEXT<gl_ComponentTypeFloat16EXT, 4, 4, gl_MatrixUseA> matrix;
            vec4 result;
            coopVecMatrixLoadEXT(matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutRowMajorEXT, false);
            coopVecMatMulEXT(result, matrix, f16vec4(float16_t(1.0)), gl_ComponentTypeFloat16EXT);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-OpCooperativeVectorMatrixMulEXT-12576");
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTMatrixMulAddProperties) {
    TEST_DESCRIPTION("Validate an EXT cooperative vector matrix multiply-add against a single advertised property entry.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::shaderFloat16);
    RETURN_IF_SKIP(Init());

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        #extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) readonly buffer MatrixBuffer { float data[]; } matrix_buffer;
        layout(set = 0, binding = 1) readonly buffer BiasBuffer { float data[]; } bias_buffer;
        void main() {
            coopvecmatEXT<gl_ComponentTypeFloat16EXT, 4, 4, gl_MatrixUseA> matrix;
            f16vec4 result;
            coopVecMatrixLoadEXT(matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutRowMajorEXT, false);
            vec4 bias = vec4(bias_buffer.data[0], bias_buffer.data[1],
                             bias_buffer.data[2], bias_buffer.data[3]);
            coopVecMatMulAddEXT(result, matrix, f16vec4(float16_t(1.0)), gl_ComponentTypeFloat16EXT,
                                bias);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3);
    pipe.dsl_bindings_ = {
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
    };
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-OpCooperativeVectorMatrixMulEXT-12576");
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTMatrixMulSignedness) {
    TEST_DESCRIPTION("Validate EXT cooperative vector integer signedness against the advertised input, bias, and result types.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::shaderInt8);
    RETURN_IF_SKIP(Init());

    const char* shader_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        #extension GL_EXT_shader_explicit_arithmetic_types_int8 : require
        layout(local_size_x = 1) in;
        layout(set = 0, binding = 0) readonly buffer MatrixBuffer { float data[]; } matrix_buffer;
        void main() {
            coopvecmatEXT<gl_ComponentTypeSignedInt8EXT, 4, 4, gl_MatrixUseA> signed_matrix;
            ivec4 signed_result;
            uvec4 unsigned_result;
            coopVecMatrixLoadEXT(signed_matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutInferencingOptimalEXT, false);
            coopVecMatMulEXT(signed_result, signed_matrix, u8vec4(1), gl_ComponentTypeSignedInt8EXT);
            coopVecMatMulEXT(unsigned_result, signed_matrix, i8vec4(1), gl_ComponentTypeSignedInt8EXT);
            coopVecMatMulAddEXT(signed_result, signed_matrix, i8vec4(1), gl_ComponentTypeSignedInt8EXT,
                               uvec4(1));

            coopvecmatEXT<gl_ComponentTypeSignedInt8EXT, 4, 8, gl_MatrixUseA> packed_matrix;
            coopVecMatrixLoadEXT(packed_matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutInferencingOptimalEXT, false);
            coopVecMatMulEXT(unsigned_result, packed_matrix, uvec2(0x01010101u),
                             gl_ComponentTypeSignedInt8PackedEXT);
        }
    )glsl";

    CreateComputePipelineHelper pipe(*this);
    pipe.cs_ = VkShaderObj(*m_device, shader_source, VK_SHADER_STAGE_COMPUTE_BIT, SPV_ENV_VULKAN_1_3);
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-OpCooperativeVectorMatrixMulEXT-12576", 4);
    pipe.CreateComputePipeline();
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeShaderCooperativeVector, SPIRVEXTUnsupportedStage) {
    TEST_DESCRIPTION("Validate that EXT cooperative vector instructions are not used in unsupported shader stages.");

    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredExtensions(VK_EXT_COOPERATIVE_VECTOR_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::vulkanMemoryModel);
    AddRequiredFeature(vkt::Feature::cooperativeVector);
    AddRequiredFeature(vkt::Feature::shaderFloat16);
    RETURN_IF_SKIP(Init());

    VkPhysicalDeviceCooperativeVectorPropertiesEXT properties = vku::InitStructHelper();
    GetPhysicalDeviceProperties2(properties);
    if (properties.cooperativeVectorSupportedStages & VK_SHADER_STAGE_VERTEX_BIT) {
        GTEST_SKIP() << "Cannot execute test because the vertex stage supports cooperative vectors";
    }

    InitRenderTarget();

    const char* vertex_source = R"glsl(
        #version 450
        #extension GL_EXT_cooperative_vector : require
        #extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
        layout(set = 0, binding = 0) readonly buffer MatrixBuffer { float data[]; } matrix_buffer;
        void main() {
            coopvecmatEXT<gl_ComponentTypeFloat16EXT, 4, 4, gl_MatrixUseA> matrix;
            f16vec4 result;
            coopVecMatrixLoadEXT(matrix, matrix_buffer.data, 0u, 4u,
                                 gl_CooperativeVectorMatrixLayoutRowMajorEXT, false);
            coopVecMatMulEXT(result, matrix, f16vec4(float16_t(1.0)), gl_ComponentTypeFloat16EXT);
            gl_Position = vec4(result);
        }
    )glsl";

    VkShaderObj vertex_shader(*m_device, vertex_source, VK_SHADER_STAGE_VERTEX_BIT, SPV_ENV_VULKAN_1_3);
    CreatePipelineHelper pipe(*this);
    pipe.shader_stages_ = {vertex_shader.GetStageCreateInfo(), pipe.fs_->GetStageCreateInfo()};
    pipe.dsl_bindings_[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    m_errorMonitor->SetDesiredError("VUID-RuntimeSpirv-cooperativeVectorSupportedStages-12580");
    pipe.CreateGraphicsPipeline();
    m_errorMonitor->VerifyFound();
}
