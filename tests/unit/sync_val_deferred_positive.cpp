/* Copyright (c) 2026 The Khronos Group Inc.
 * Copyright (c) 2026 Valve Corporation
 * Copyright (c) 2026 LunarG, Inc.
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

#include "sync_val_tests.h"
#include "buffer_helper.h"
#include "gpu_av_helper.h"
#include "pipeline_helper.h"
#include "render_pass_helper.h"

class PositiveSyncValDeferred : public VkSyncValTest {};

TEST_F(PositiveSyncValDeferred, FenceWaitReplay) {
    TEST_DESCRIPTION("Preserve fence synchronization during deferred replay");
    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredFeature(vkt::Feature::synchronization2);
    AddRequiredFeature(vkt::Feature::timelineSemaphore);
    RETURN_IF_SKIP(InitDeferredSyncVal());

    if (!m_second_queue) {
        GTEST_SKIP() << "Two queues are needed";
    }
    vkt::Semaphore semaphore(*m_device, VK_SEMAPHORE_TYPE_TIMELINE);
    vkt::Fence fence(*m_device);
    vkt::Buffer buffer(*m_device, 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT);

    m_second_command_buffer.Begin();
    vk::CmdFillBuffer(m_second_command_buffer, buffer, 0, 4, 0);
    m_second_command_buffer.End();

    // Keep retire-time replay blocked when the host waits on the fence
    m_default_queue->Submit2(vkt::no_cmd, vkt::TimelineWait(semaphore, 1));

    m_second_queue->Submit2(m_second_command_buffer, fence);

    // Can't be replayed immediately, blocked by submit. Adds fence replay entry
    fence.Wait(kWaitTimeout);

    m_second_queue->Submit2(m_second_command_buffer);
    semaphore.Signal(1);
    m_device->Wait();
}

TEST_F(PositiveSyncValDeferred, DrawIndirectCountRerecordedBeforeRetirement) {
    TEST_DESCRIPTION("A later recording must not supply the draw count for an earlier submission");
    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredFeature(vkt::Feature::dynamicRendering);
    AddRequiredFeature(vkt::Feature::drawIndirectCount);
    AddRequiredFeature(vkt::Feature::timelineSemaphore);
    all_queue_count_ = true;
    RETURN_IF_SKIP(InitDeferredSyncVal(true));

    auto [first_queue, second_queue] = GetTwoQueuesFromSameFamily(m_device->QueuesWithGraphicsCapability());
    if (!first_queue) {
        GTEST_SKIP() << "Two graphics queues from the same family are needed";
    }
    if (m_device->Physical().limits_.maxDrawIndirectCount < 2) {
        GTEST_SKIP() << "Two indirect draws are needed";
    }

    CreatePipelineHelper pipe(*this);
    pipe.SetDynamicRendering({});
    pipe.CreateGraphicsPipeline();

    VkRenderingInfo rendering_info = vku::InitStructHelper();
    rendering_info.renderArea.extent = {1, 1};
    rendering_info.layerCount = 1;

    const uint32_t stride = sizeof(VkDrawIndirectCommand);
    const std::vector<VkDrawIndirectCommand> draws = {{3, 1, 0, 0}, {3, 1, 0, 0}};
    auto first_args = vkt::IndirectBuffer(*m_device, draws, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    auto second_args = vkt::IndirectBuffer(*m_device, draws);
    auto first_count = vkt::IndirectBuffer<uint32_t>(*m_device, {1});
    auto second_count = vkt::IndirectBuffer<uint32_t>(*m_device, {2});

    vkt::CommandPool pool(*m_device, first_queue->family_index, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT);
    vkt::CommandBuffer cb(*m_device, pool);

    auto draw = [&](VkBuffer args, VkBuffer count) {
        cb.BeginRendering(rendering_info);
        vk::CmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        vk::CmdDrawIndirectCount(cb, args, 0, count, 0, 2, stride);
        cb.EndRendering();
    };

    cb.Begin();
    draw(first_args, first_count);
    // The first draw only reads the first record, so this write is safe
    vk::CmdFillBuffer(cb, first_args, stride, sizeof(uint32_t), 3);
    cb.End();

    vkt::Semaphore timeline(*m_device, VK_SEMAPHORE_TYPE_TIMELINE);
    SubmitWithLastBatchWaitingOnHost(*first_queue, cb, timeline);
    timeline.Wait(1, kWaitTimeout);

    // The first batch has finished, but GPU-AV will read its results only after the last batch retires
    cb.Reset();
    cb.Begin();
    draw(second_args, second_count);
    cb.End();
    second_queue->SubmitAndWait(cb);

    timeline.Signal(2);
    first_queue->Wait();
}

TEST_F(PositiveSyncValDeferred, DrawIndirectCountClampedToMaxDrawCount) {
    TEST_DESCRIPTION("Draw with count 2 and maxDrawCount 1, then write to the second record");
    SetTargetApiVersion(VK_API_VERSION_1_3);
    AddRequiredFeature(vkt::Feature::dynamicRendering);
    AddRequiredFeature(vkt::Feature::drawIndirectCount);
    RETURN_IF_SKIP(InitDeferredSyncVal(true));
    if (m_device->Physical().limits_.maxDrawIndirectCount < 2) {
        GTEST_SKIP() << "A stored draw count of 2 exceeds the device limit";
    }

    CreatePipelineHelper pipe(*this);
    pipe.VertexShaderOnly();
    pipe.SetDynamicRendering({});
    pipe.CreateGraphicsPipeline();

    VkRenderingInfo rendering_info = vku::InitStructHelper();
    rendering_info.renderArea.extent = {1, 1};
    rendering_info.layerCount = 1;

    const uint32_t stride = sizeof(VkDrawIndirectCommand);
    const std::vector<VkDrawIndirectCommand> draws = {{3, 1, 0, 0}, {3, 1, 0, 0}};
    auto draw_buffer = vkt::IndirectBuffer<VkDrawIndirectCommand>(*m_device, draws, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    auto count_buffer = vkt::IndirectBuffer<uint32_t>(*m_device, {2});

    m_command_buffer.Begin();
    m_command_buffer.BeginRendering(rendering_info);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    vk::CmdDrawIndirectCount(m_command_buffer, draw_buffer, 0, count_buffer, 0, 1, stride);
    m_command_buffer.EndRendering();
    vk::CmdFillBuffer(m_command_buffer, draw_buffer, stride, stride, 0);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}

// TODO: SyncVal uses the draw count copied at the end of rendering.
// Here it uses 1 instead of 0 and reports WRITE_AFTER_READ on the fill
TEST_F(PositiveSyncValDeferred, DISABLED_CountRaisedLaterInRenderPass) {
    SetTargetApiVersion(VK_API_VERSION_1_2);
    AddRequiredFeature(vkt::Feature::drawIndirectCount);
    AddRequiredFeature(vkt::Feature::vertexPipelineStoresAndAtomics);
    RETURN_IF_SKIP(InitDeferredSyncVal(true));

    RenderPassSingleSubpass rp(*this);
    rp.AddSubpassSelfDependency(VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                                VK_ACCESS_INDIRECT_COMMAND_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT, 0);
    rp.CreateRenderPass();
    vkt::Framebuffer fb(*m_device, rp, 0, nullptr, 1, 1);

    // The initial counter value is 0
    vkt::Buffer count_buffer = vkt::IndirectBuffer<uint32_t>(*m_device, {0}, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

    vkt::Buffer draw_buffer =
        vkt::IndirectBuffer<VkDrawIndirectCommand>(*m_device, {{3, 1, 0, 0}}, VK_BUFFER_USAGE_TRANSFER_DST_BIT);

    const char* vs_source = R"glsl(
        #version 450
        layout(set = 0, binding = 0) buffer Count { uint count; };
        void main() {
            atomicExchange(count, 1u);
            gl_Position = vec4(0.0);
        }
    )glsl";
    VkShaderObj vs(*m_device, vs_source, VK_SHADER_STAGE_VERTEX_BIT);
    CreatePipelineHelper pipe(*this);
    pipe.shader_stages_ = {vs.GetStageCreateInfo()};
    pipe.cb_ci_.attachmentCount = 0;
    pipe.gp_ci_.renderPass = rp;
    pipe.dsl_bindings_ = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr}};
    pipe.CreateGraphicsPipeline();
    pipe.descriptor_set_->WriteDescriptorBufferInfo(0, count_buffer, 0, VK_WHOLE_SIZE, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    pipe.descriptor_set_->UpdateDescriptorSets();

    VkMemoryBarrier barrier = vku::InitStructHelper();
    barrier.srcAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    m_command_buffer.Begin();
    m_command_buffer.BeginRenderPass(rp, fb, 1, 1);
    vk::CmdBindPipeline(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    vk::CmdBindDescriptorSets(m_command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe.pipeline_layout_, 0, 1,
                              &pipe.descriptor_set_->set_, 0, nullptr);
    // This draw never reads draw_buffer because the count is 0
    vk::CmdDrawIndirectCount(m_command_buffer, draw_buffer, 0, count_buffer, 0, 1, sizeof(VkDrawIndirectCommand));

    vk::CmdPipelineBarrier(m_command_buffer, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 1,
                           &barrier, 0, nullptr, 0, nullptr);

    // This draw sets the counter value to 1
    vk::CmdDraw(m_command_buffer, 3, 1, 0, 0);
    m_command_buffer.EndRenderPass();

    // It is safe to write to draw_buffer because the indirect draw never read it
    vk::CmdFillBuffer(m_command_buffer, draw_buffer, 0, VK_WHOLE_SIZE, 0);
    m_command_buffer.End();
    m_default_queue->SubmitAndWait(m_command_buffer);
}
