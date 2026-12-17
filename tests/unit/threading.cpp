/*
 * Copyright (c) 2015-2026 The Khronos Group Inc.
 * Copyright (c) 2015-2026 Valve Corporation
 * Copyright (c) 2015-2026 LunarG, Inc.
 * Copyright (c) 2015-2026 Google, Inc.
 * Modifications Copyright (C) 2020-2021 Advanced Micro Devices, Inc. All rights reserved.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 */

#include <thread>
#include "layer_validation_tests.h"
#include "descriptor_helper.h"
#include "pipeline_helper.h"
#include "thread_helper.h"

#if GTEST_IS_THREADSAFE
class NegativeThreading : public VkLayerTest {};

TEST_F(NegativeThreading, CommandBufferCollision) {
    m_errorMonitor->SetDesiredError("THREADING ERROR");
    m_errorMonitor->SetAllowedFailureMsg("THREADING ERROR");  // Ignore any extra threading errors found beyond the first one

    RETURN_IF_SKIP(Init());
    InitRenderTarget();

    // Test takes magnitude of time longer for profiles and slows down testing
    if (IsPlatformMockICD()) {
        GTEST_SKIP() << "Test not supported by MockICD";
    }

    // Calls AllocateCommandBuffers
    vkt::CommandBuffer commandBuffer(*m_device, m_command_pool);

    commandBuffer.Begin();

    vkt::Event event(*m_device);
    VkResult err;

    err = vk::ResetEvent(device(), event);
    ASSERT_EQ(VK_SUCCESS, err);

    ThreadTestData data;
    data.commandBuffer = commandBuffer;
    data.event = event;
    std::atomic<bool> bailout{false};
    data.bailout = &bailout;
    m_errorMonitor->SetBailout(data.bailout);

    // First do some correct operations using multiple threads.
    // Add many entries to command buffer from another thread.
    std::thread thread1(AddToCommandBuffer, &data);
    // Make non-conflicting calls from this thread at the same time.
    for (int i = 0; i < 1000 /* Initially 80000 to make machine miserable */; i++) {
        uint32_t count;
        vk::EnumeratePhysicalDevices(instance(), &count, NULL);
    }
    thread1.join();

    // Then do some incorrect operations using multiple threads.
    // Add many entries to command buffer from another thread.
    std::thread thread2(AddToCommandBuffer, &data);
    // Add many entries to command buffer from this thread at the same time.
    AddToCommandBuffer(&data);

    thread2.join();
    commandBuffer.End();

    m_errorMonitor->SetBailout(NULL);

    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeThreading, UpdateDescriptorCollision) {
    TEST_DESCRIPTION("Two threads updating the same descriptor set, expected to generate a threading error");

    m_errorMonitor->SetDesiredError("VUID-vkUpdateDescriptorSets-pDescriptorWrites-06993");
    m_errorMonitor->SetAllowedFailureMsg("THREADING ERROR");  // Ignore any extra threading errors found beyond the first one

    RETURN_IF_SKIP(Init());
    InitRenderTarget();

    OneOffDescriptorSet normal_descriptor_set(m_device,
                                              {
                                                  {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                                                  {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                                              },
                                              0);

    vkt::Buffer buffer(*m_device, 256, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);

    ThreadTestData data;
    data.device = device();
    data.descriptorSet = normal_descriptor_set.set_;
    data.binding = 0;
    data.buffer = buffer;
    std::atomic<bool> bailout{false};
    data.bailout = &bailout;
    m_errorMonitor->SetBailout(data.bailout);

    // Update descriptors from another thread.
    std::thread thread(UpdateDescriptor, &data);
    // Update descriptors from this thread at the same time.

    ThreadTestData data2;
    data2.device = device();
    data2.descriptorSet = normal_descriptor_set.set_;
    data2.binding = 1;
    data2.buffer = buffer;
    data2.bailout = &bailout;

    UpdateDescriptor(&data2);

    thread.join();

    m_errorMonitor->SetBailout(NULL);

    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeThreading, MergePipelineCachesCollision) {
    RETURN_IF_SKIP(Init());

    VkPipelineCacheCreateInfo cache_ci = vku::InitStructHelper();
    vkt::PipelineCache src_cache(*m_device, cache_ci);
    vkt::PipelineCache dst_cache(*m_device, cache_ci);

    m_errorMonitor->SetDesiredError("VUID-vkMergePipelineCaches-dstCache-10202");
    m_errorMonitor->SetAllowedFailureMsg("THREADING ERROR");  // Ignore any extra threading errors found beyond the first one

    std::atomic<bool> bailout{false};
    m_errorMonitor->SetBailout(&bailout);
    auto thread_func = [&]() {
        for (int i = 0; i < 80000 && !bailout; i++) {
            vk::MergePipelineCaches(device(), dst_cache, 1, &src_cache.handle());
        }
    };
    std::thread thread(thread_func);
    thread_func();
    thread.join();
    m_errorMonitor->SetBailout(nullptr);
    m_errorMonitor->VerifyFound();
}

TEST_F(NegativeThreading, ComputePipelineCacheCollision) {
    AddRequiredExtensions(VK_EXT_PIPELINE_CREATION_CACHE_CONTROL_EXTENSION_NAME);
    AddRequiredFeature(vkt::Feature::pipelineCreationCacheControl);
    RETURN_IF_SKIP(Init());

    VkPipelineCacheCreateInfo cache_ci = vku::InitStructHelper();
    cache_ci.flags = VK_PIPELINE_CACHE_CREATE_EXTERNALLY_SYNCHRONIZED_BIT;
    vkt::PipelineCache cache(*m_device, cache_ci);

    CreateComputePipelineHelper pipe(*this);
    pipe.LateBindPipelineInfo();
    auto create_pipeline = [&]() {
        VkPipeline pipeline = VK_NULL_HANDLE;
        vk::CreateComputePipelines(device(), cache, 1, &pipe.cp_ci_, nullptr, &pipeline);
        vk::DestroyPipeline(device(), pipeline, nullptr);
    };
    create_pipeline();  // Have the threads only hit the cache, as drivers are not going to lock when adding to it

    m_errorMonitor->SetDesiredError("VUID-vkCreateComputePipelines-pipelineCache-02873");
    m_errorMonitor->SetAllowedFailureMsg("THREADING ERROR");  // Ignore any extra threading errors found beyond the first one

    std::atomic<bool> bailout{false};
    m_errorMonitor->SetBailout(&bailout);
    auto thread_func = [&]() {
        for (int i = 0; i < 80000 && !bailout; i++) {
            create_pipeline();
        }
    };
    std::thread thread(thread_func);
    thread_func();
    thread.join();
    m_errorMonitor->SetBailout(nullptr);
    m_errorMonitor->VerifyFound();
}

#endif  // GTEST_IS_THREADSAFE
