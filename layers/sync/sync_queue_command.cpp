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

#include "sync/sync_queue_command.h"
#include "sync/sync_image.h"
#include "sync/sync_validation.h"

namespace syncval {

bool WaitForFenceCommand::Execute(SyncValidator& validator) const {
    validator.WaitForFence(fence);
    return false;
}

bool WaitForSemaphoreCommand::Execute(SyncValidator& validator) const {
    validator.WaitForSemaphore(semaphore, value, imported);
    return false;
}

bool SignalSemaphoreCommand::Execute(SyncValidator& validator) const {
    bool skip = false;

    SignalsUpdate signals_update(validator);
    std::vector<SignalInfo>& signals = signals_update.timeline_signals[semaphore];

    // Reject invalid signal
    if (!signals.empty() && value <= signals.back().timeline_value) {
        return skip;  // [core validation check]: strictly increasing signal values
    }

    signals.emplace_back(SignalInfo(value));
    skip |= validator.PropagateTimelineSignals(signals_update);

    if (validator.ShouldUpdateQueueState(skip)) {
        validator.ApplySignalsUpdate(signals_update, nullptr);
    }
    return skip;
}

bool HostResetEventCommand::Execute(SyncValidator& validator) const {
    const auto all_batches = validator.GetAllQueueBatchContexts();
    for (const auto& batch : all_batches) {
        SyncEventsContext& events_context = batch->GetEventsContext();
        if (SyncEventState* sync_event = events_context.GetFromShared(event)) {
            sync_event->last_command = vvl::Func::vkResetEvent;
            sync_event->unsynchronized_set = vvl::Func::Empty;
            sync_event->ResetFirstScope();
            sync_event->barriers = 0;
        }
    }
    return false;
}

bool QueueWaitIdleCommand::Execute(SyncValidator& validator) const {
    const QueueId waited_queue = validator.GetQueueId(queue);
    if (waited_queue == kQueueIdInvalid) {
        return false;
    }
    const QueueState& queue_state = validator.GetQueueState(waited_queue);
    validator.ApplyTaggedWait(waited_queue, ResourceUsageRecord::kMaxIndex, queue_state.GetLastSynchronizedPresent(), {});

    // For each timeline, remove all signals signaled on the waited queue, except the last one.
    // The last signal is needed to represent the current timeline state
    validator.EnsureTimelineSignalsLimit(1, waited_queue);

    // Eliminate host waitable objects from the current queue
    vvl::EraseIf(validator.waitable_fences_, [waited_queue](const auto& sf) { return sf.second.queue_id == waited_queue; });
    for (auto& [semaphore, host_sync_state] : validator.host_waitable_semaphores_) {
        vvl::EraseIf(host_sync_state.sync_points,
                     [waited_queue](const auto& sync_point) { return sync_point.queue_id == waited_queue; });
    }
    return false;
}

bool DeviceWaitIdleCommand::Execute(SyncValidator& validator) const {
    const auto batches = validator.GetAllQueueBatchContexts();

    // Collect information about last synchronized present over all queues
    LastSynchronizedPresent global_last_synchronized_present;
    for (const auto& batch : batches) {
        global_last_synchronized_present.Merge(batch->last_synchronized_present);
    }

    // Device wait will preserve unsynchronized present operations
    for (const auto& batch : batches) {
        batch->ApplyDeviceWait(global_last_synchronized_present);
    }

    // For each timeline keep only the last signal per queue.
    // The last signal is needed to represent the current timeline state
    validator.EnsureTimelineSignalsLimit(1);

    // Cleanup fence waits associated with queues. Acquire fence waits are preserved
    auto is_queue_fence = [](const auto& waitable) { return waitable.second.queue_id != kQueueIdInvalid; };
    vvl::EraseIf(validator.waitable_fences_, is_queue_fence);
    for (auto& [semaphore, host_sync_state] : validator.host_waitable_semaphores_) {
        host_sync_state.sync_points.clear();
    }
    return false;
}

bool ResourceDestroyedCommand::Execute(SyncValidator& validator) const {
    for (const auto& batch : validator.GetAllQueueBatchContexts()) {
        for (const AccessRange& range : ranges) {
            batch->OnResourceDestroyed(range);
        }
        batch->Trim();
    }
    return false;
}

bool SemaphoreCreatedCommand::Execute(SyncValidator& validator) const {
    assert(!vvl::Contains(validator.timeline_signals_, semaphore));
    validator.host_waitable_semaphores_[semaphore].synchronized_value = initial_value;
    return false;
}

bool SemaphoreDestroyedCommand::Execute(SyncValidator& validator) const {
    if (auto it = validator.timeline_signals_.find(semaphore); it != validator.timeline_signals_.end()) {
        validator.stats.RemoveTimelineSignals((uint32_t)it->second.size());
        validator.timeline_signals_.erase(it);
    }
    validator.host_waitable_semaphores_.erase(semaphore);
    return false;
}

bool SwapchainDestroyedCommand::Execute(SyncValidator& validator) const {
    for (const auto& batch : validator.GetAllQueueBatchContexts()) {
        batch->last_synchronized_present.OnDestroySwapchain(swapchain->VkHandle());
    }
    vvl::EraseIf(validator.swapchains_, [this](const auto& state) { return state == swapchain; });
    return false;
}

QueuePresentCommand::QueuePresentCommand(SyncValidator& validator, QueueId queue_id, const VkPresentInfoKHR& present_info)
    : queue_id(queue_id) {
    assert(queue_id != kQueueIdInvalid);

    wait_semaphores.reserve(present_info.waitSemaphoreCount);
    for (VkSemaphore semaphore : vvl::make_span(present_info.pWaitSemaphores, present_info.waitSemaphoreCount)) {
        wait_semaphores.emplace_back(semaphore);
    }
    images.reserve(present_info.swapchainCount);
    for (uint32_t i = 0; i < present_info.swapchainCount; ++i) {
        auto swapchain = validator.Get<vvl::Swapchain>(present_info.pSwapchains[i]);
        if (!swapchain) {
            continue;
        }
        const uint32_t image_index = present_info.pImageIndices[i];
        auto image = swapchain->GetSwapChainImageShared(image_index);
        if (!image) {
            continue;
        }
        images.emplace_back(ImageInfo{std::move(swapchain), std::move(image), i, image_index});
    }
}

bool QueuePresentCommand::Execute(SyncValidator& validator) const {
    bool skip = false;
    QueueState& queue_state = validator.GetQueueState(queue_id);
    const uint64_t submit_id = queue_state.ReserveSubmitId();

    BatchContextPtr batch(std::make_shared<QueueBatchContext>(validator, queue_state));

    PresentedImages presented_images(images.size());
    for (uint32_t i = 0; i < images.size(); i++) {
        const ImageInfo& image_info = images[i];
        PresentedImage& presented = presented_images[i];

        // A tag per presented image. Acquire waits identify presents by the tag.
        // This local tag will be offset by the global tag
        presented.tag = i;

        presented.swapchain_index = image_info.swapchain_index;
        presented.image_index = image_info.image_index;
        presented.image = image_info.image;
        presented.batch = batch;
        presented.swapchain = image_info.swapchain->VkHandle();
        presented.range_gen = SubState(*image_info.image).MakeImageRangeGen(image_info.image->full_range, false);
    }

    SignalsUpdate signals_update(validator);
    auto resolved_batches = batch->ResolvePresentWaits(vvl::make_span(wait_semaphores), presented_images, signals_update);

    batch->ResolveLastBatch(queue_state.LastBatch(), resolved_batches);

    // Keep async batches alive while validation uses their contexts
    // through raw pointers (AsyncReference::context_)
    const auto async_batches = batch->RegisterAsyncContexts(resolved_batches);

    // Convert present tags to global range
    const ResourceUsageTag global_range_start = batch->SetupBatchTags(uint32_t(presented_images.size()));
    for (PresentedImage& presented : presented_images) {
        presented.tag += global_range_start;
    }

    skip |= batch->DoQueuePresentValidate(presented_images);
    batch->DoPresentOperations(presented_images);
    batch->LogPresentOperations(presented_images, submit_id);

    if (validator.ShouldUpdateQueueState(skip)) {
        validator.stats.UpdateAccessStats(validator);
        validator.stats.UpdateMemoryStats();
        queue_state.SetLastBatch(std::move(batch));
        validator.ApplySignalsUpdate(signals_update, queue_state.LastBatch());
        for (uint32_t i = 0; i < images.size(); ++i) {
            SubState(*images[i].swapchain).RecordPresentedImage(std::move(presented_images[i]));
        }
    }
    return skip;
}

bool AcquireNextImageCommand::Execute(SyncValidator& validator) const {
    // Consume the present record after earlier present commands have executed
    const PresentedImage presented = SubState(*swapchain).MovePresentedImage(image_index, image);

    // We create a queue-less QBC for the semaphore and fence to wait on.
    // NOTE: this is a heavyweight way to deal with the fact that all operation
    // logs live in the QueueBatchContext. Acquire doesn't happen on a queue,
    // but we need a place to put the acquire operation access record
    auto batch = std::make_shared<QueueBatchContext>(validator);
    batch->SetupAccessContext(presented);
    const ResourceUsageTag acquire_tag = batch->SetupBatchTags(1);
    batch->DoAcquireOperation(presented);
    batch->LogAcquireOperation(presented, command);

    if (semaphore != VK_NULL_HANDLE) {
        // Keep the existing signal if the semaphore is signaled twice.
        // NOTE: core validation reports the duplicate
        validator.binary_signals_.emplace(semaphore, SignalInfo(batch, presented, acquire_tag));
    }
    if (fence != VK_NULL_HANDLE) {
        FenceHostSyncPoint sync_point;
        sync_point.tag = acquire_tag;
        sync_point.acquired = AcquiredImage(presented, acquire_tag);
        validator.waitable_fences_[fence] = std::move(sync_point);
    }
    return false;
}

static void AddSemaphore(const SyncValidator& validator, small_vector<SemaphoreSubmitInfo, 1>& semaphores, VkSemaphore semaphore,
                         uint64_t value, VkPipelineStageFlags2 stage_mask) {
    if (const auto semaphore_state = validator.Get<vvl::Semaphore>(semaphore)) {
        semaphores.emplace_back(SemaphoreSubmitInfo{semaphore, value, stage_mask, semaphore_state->initial_value,
                                                    semaphore_state->type,
                                                    semaphore_state->Scope() != vvl::Semaphore::Scope::kInternal});
    }
}

QueueSubmitCommand::QueueSubmitCommand(const SyncValidator& validator, QueueId queue_id, vvl::span<const VkSubmitInfo2> submits,
                                       VkFence fence, vvl::Func submit_func)
    : ready(!validator.defer_full_validation_),
      queue_id(queue_id),
      fence(fence),
      submit_func(submit_func),
      initial_label_stack(validator.GetQueueState(queue_id).GetQueue()->GetLabelState().stack) {
    batches.reserve(submits.size());
    for (const VkSubmitInfo2& submit : submits) {
        SubmitBatch& batch = batches.emplace_back();

        batch.waits.reserve(submit.waitSemaphoreInfoCount);
        for (const auto& wait : vvl::make_span(submit.pWaitSemaphoreInfos, submit.waitSemaphoreInfoCount)) {
            AddSemaphore(validator, batch.waits, wait.semaphore, wait.value, wait.stageMask);
        }

        batch.recordings.reserve(submit.commandBufferInfoCount);
        for (const auto& cb_info : vvl::make_span(submit.pCommandBufferInfos, submit.commandBufferInfoCount)) {
            const auto cb = validator.GetRead<vvl::CommandBuffer>(cb_info.commandBuffer);
            // Append even a null lookup result so later command buffers are reported at their original indices
            batch.recordings.emplace_back(cb ? SubState(*cb).cb_context.GetRecordingShared() : nullptr);
        }

        batch.signals.reserve(submit.signalSemaphoreInfoCount);
        for (const auto& signal : vvl::make_span(submit.pSignalSemaphoreInfos, submit.signalSemaphoreInfoCount)) {
            AddSemaphore(validator, batch.signals, signal.semaphore, signal.value, signal.stageMask);
        }
    }
}

// TODO: SyncVal uses vkQueueSubmit scopes for sparse bind semaphore and fence operations.
// This can hide a hazard when an application relies on a sparse bind signal to synchronize
// earlier command buffer accesses on the same queue without an explicit dependency
QueueSubmitCommand::QueueSubmitCommand(const SyncValidator& validator, QueueId queue_id, vvl::span<const VkBindSparseInfo> binds,
                                       VkFence fence, vvl::Func submit_func)
    : ready(!validator.defer_full_validation_), queue_id(queue_id), fence(fence), submit_func(submit_func) {
    batches.reserve(binds.size());
    for (const VkBindSparseInfo& bind : binds) {
        SubmitBatch& batch = batches.emplace_back();
        const auto* timeline = vku::FindStructInPNextChain<VkTimelineSemaphoreSubmitInfo>(bind.pNext);

        batch.waits.reserve(bind.waitSemaphoreCount);
        for (uint32_t i = 0; i < bind.waitSemaphoreCount; ++i) {
            const uint64_t value = (timeline && i < timeline->waitSemaphoreValueCount) ? timeline->pWaitSemaphoreValues[i] : 0;
            AddSemaphore(validator, batch.waits, bind.pWaitSemaphores[i], value, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
        }

        batch.signals.reserve(bind.signalSemaphoreCount);
        for (uint32_t i = 0; i < bind.signalSemaphoreCount; ++i) {
            const uint64_t value = (timeline && i < timeline->signalSemaphoreValueCount) ? timeline->pSignalSemaphoreValues[i] : 0;
            AddSemaphore(validator, batch.signals, bind.pSignalSemaphores[i], value, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT);
        }
    }
}

bool QueueSubmitCommand::Execute(SyncValidator& validator) const {
    bool skip = false;

    QueueState& queue_state = validator.GetQueueState(queue_id);
    SignalsUpdate signals_update(validator);

    const uint64_t submit_id = queue_state.ReserveSubmitId();
    const Location submit_loc(submit_func);

    // Update label stack as we progress through batches and command buffers
    auto current_label_stack = initial_label_stack;

    BatchContextPtr last_batch = queue_state.LastBatch();
    bool has_unresolved_batches = !queue_state.UnresolvedBatches().empty();

    BatchContextPtr new_last_batch;
    std::vector<UnresolvedBatch> new_unresolved_batches;
    bool new_timeline_signals = false;

    for (uint32_t batch_idx = 0; batch_idx < batches.size(); batch_idx++) {
        const SubmitBatch& submit = batches[batch_idx];

        // If replay is forced before the submit is ready, pass an empty span
        // because GPU-AV may still be writing the data
        const auto gpuav_data = ready ? vvl::make_span(submit.gpuav_data) : vvl::span<const GpuAVDataPtr>{};

        auto batch = std::make_shared<QueueBatchContext>(validator, queue_state);

        std::vector<SemaphoreSubmitInfo> unresolved_waits;
        auto resolved_batches = batch->ResolveSubmitWaits(submit.waits, unresolved_waits, signals_update);

        // Add unresolved batch
        if (has_unresolved_batches || !unresolved_waits.empty()) {
            UnresolvedBatch& unresolved_batch = new_unresolved_batches.emplace_back();
            unresolved_batch.batch = std::move(batch);
            unresolved_batch.submit_func = submit_func;
            unresolved_batch.submit_index = submit_id;
            unresolved_batch.batch_index = batch_idx;
            unresolved_batch.recordings.assign(submit.recordings.begin(), submit.recordings.end());
            unresolved_batch.gpuav_data.assign(gpuav_data.begin(), gpuav_data.end());
            unresolved_batch.unresolved_waits = std::move(unresolved_waits);
            unresolved_batch.resolved_dependencies = std::move(resolved_batches);
            unresolved_batch.signals.assign(submit.signals.begin(), submit.signals.end());
            unresolved_batch.label_stack = current_label_stack;

            has_unresolved_batches = true;
            validator.stats.AddUnresolvedBatch();
            continue;
        }
        new_last_batch = batch;

        batch->ResolveLastBatch(std::move(last_batch), resolved_batches);

        // Keep async batches alive while validation uses their contexts
        // through raw pointers (AsyncReference::context_)
        // TODO: All syncval tests pass when the return value is ignored. Write a regression test that fails/crashes in this case
        const auto async_batches = batch->RegisterAsyncContexts(resolved_batches);

        skip |= batch->ValidateSubmit(submit.recordings, gpuav_data, submit_id, batch_idx, current_label_stack, submit_loc);

        new_timeline_signals |= signals_update.RegisterSignals(batch, submit.signals);

        // Unless the previous batch was referenced by a signal it will self destruct
        // in the record phase when the last batch is updated.
        last_batch = batch;
    }

    if (validator.ShouldUpdateQueueState(skip)) {
        if (new_last_batch) {
            queue_state.SetLastBatch(std::move(new_last_batch));
        }
        if (!new_unresolved_batches.empty()) {
            vvl::Append(queue_state.UnresolvedBatches(), new_unresolved_batches);
        }
    }

    // Check if timeline signals resolve existing wait-before-signal dependencies
    if (new_timeline_signals) {
        skip |= validator.PropagateTimelineSignals(signals_update);
    }

    if (validator.ShouldUpdateQueueState(skip)) {
        validator.stats.UpdateMemoryStats();
        validator.ApplySignalsUpdate(signals_update, queue_state.LastBatch());
        if (fence != VK_NULL_HANDLE) {
            auto& unresolved_batches = queue_state.UnresolvedBatches();
            if (!unresolved_batches.empty()) {
                // The last batch has no tags until its waits are resolved, so PropagateTimelineSignals()
                // records the fence sync point after that batch is validated
                unresolved_batches.back().fences.emplace_back(fence);
            } else if (const BatchContextPtr queue_last_batch = queue_state.LastBatch()) {
                FenceHostSyncPoint sync_point;
                sync_point.queue_id = queue_id;
                sync_point.tag = queue_last_batch->GetTagRange().end;
                sync_point.queue_sync_tags = queue_last_batch->GetQueueSyncTags();
                validator.waitable_fences_[fence] = std::move(sync_point);
            } else {
                // A fence-only submit on an unused queue has no sync point to record
                validator.waitable_fences_.erase(fence);
            }
        }
    }
    return skip;
}

bool ExecuteQueueCommand(const QueueCommand& command, SyncValidator& validator) {
    return std::visit([&validator](const auto& operation) { return operation.Execute(validator); }, command);
}

}  // namespace syncval
