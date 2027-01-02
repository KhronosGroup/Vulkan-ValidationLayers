/* Copyright (c) 2015-2026 The Khronos Group Inc.
 * Copyright (c) 2015-2026 Valve Corporation
 * Copyright (c) 2015-2026 LunarG, Inc.
 * Copyright (C) 2015-2024 Google Inc.
 * Modifications Copyright (C) 2020 Advanced Micro Devices, Inc. All rights reserved.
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
#pragma once
#include "state_tracker/state_object.h"
#include "state_tracker/submission_reference.h"
#include "error_message/error_location.h"
#include <future>
#include <optional>
#include <map>
#include <shared_mutex>

namespace vvl {

class DeviceState;
class Queue;
class Semaphore;
class Swapchain;

struct SemaphoreInfo {
    SemaphoreInfo(std::shared_ptr<Semaphore> &&sem, uint64_t pl) : semaphore(std::move(sem)), payload(pl) {}
    std::shared_ptr<Semaphore> semaphore;
    uint64_t payload{0};
};

struct AcquireInfo {
    Func command = Func::Empty;
    VkResult result = VK_SUCCESS;
};

struct BinarySignalSource {
    VkQueue queue = VK_NULL_HANDLE;
    AcquireInfo acquire{};
};

class Semaphore : public RefcountedStateObject {
  public:
    enum OpType { kNone, kWait, kSignal };
    enum Scope {
        kInternal,
        kExternalTemporary,
        kExternalPermanent,
    };

    struct TimePoint {
        std::optional<SubmissionReference> signal_submit;
        small_vector<SubmissionReference, 1, uint32_t> wait_submits;
        std::optional<AcquireInfo> acquire;
        std::promise<void> completed;
        std::shared_future<void> waiter;

        TimePoint() : completed(), waiter(completed.get_future()) {}
        bool HasSignaler() const { return signal_submit.has_value() || acquire.has_value(); }
        bool HasWaiters() const { return !wait_submits.empty(); }
        void Notify() const;
    };

    // Swapchain information associated with QueuePresent wait semaphore
    struct SwapchainWaitInfo {
        std::shared_ptr<vvl::Swapchain> swapchain;
        VkQueue queue = VK_NULL_HANDLE;
        uint32_t image_index = vvl::kNoIndex32;  // image being presented
        uint32_t acquire_counter_value = 0;      // value of vvl::Swapchain::acquire_request_count when the image was acquired
    };

    Semaphore(DeviceState &dev, VkSemaphore handle, const VkSemaphoreCreateInfo *pCreateInfo)
        : Semaphore(dev, handle, vku::FindStructInPNextChain<VkSemaphoreTypeCreateInfo>(pCreateInfo->pNext), pCreateInfo) {}

    std::shared_ptr<const Semaphore> shared_from_this() const { return SharedFromThisImpl(this); }
    std::shared_ptr<Semaphore> shared_from_this() { return SharedFromThisImpl(this); }

    const VulkanTypedHandle *InUse() const override;
    VkSemaphore VkHandle() const { return handle_.Cast<VkSemaphore>(); }
    enum Scope Scope() const;

    // Enqueue a semaphore operation. For binary semaphores, the payload value is generated and
    // returned, so that every semaphore operation has a unique value.
    void EnqueueSignal(const SubmissionReference &signal_submit, uint64_t &payload);
    void EnqueueWait(const SubmissionReference &wait_submit, uint64_t &payload);

    // Enqueue binary semaphore signal from swapchain image acquire command
    void EnqueueAcquire(const AcquireInfo &acquire);

    // Process wait by retiring timeline timepoints up to the specified payload.
    // If there is un-retired resolving signal then wait until another queue or a host retires timepoints instead.
    // queue_thread determines if this function is called by a queue thread or by the validation object.
    // (validation object has to use {Begin/End}BlockingOperation() when waiting for the timepoint)
    void RetireWait(Queue *current_queue, uint64_t payload, const Location &loc, bool queue_thread = false);

    // Process signal by retiring timeline timepoints up to the specified payload
    void RetireSignal(uint64_t payload);

    // Return the payload (current or pending) for which the given value exceeds the max diff threshold.
    // Return an empty result if the threshould is not exceeded.
    std::optional<uint64_t> CheckMaxDiffThreshold(uint64_t value, const char *&payload_type) const;

    // Return true if there is a pending timeline signal with a given value
    bool HasPendingTimelineSignal(uint64_t signal_value) const;

    std::optional<uint64_t> GetSmallestPendingTimelineSignal() const;

    std::optional<SubmissionReference> GetPendingBinarySignalSubmission() const;

    // Returns pending queue submission that waits on this binary semaphore.
    std::optional<SubmissionReference> GetPendingBinaryWaitSubmission() const;

    // If a pending binary signal depends on an unresolved timeline wait, this function
    // returns information about unresolved timeline wait; otherwise, it returns an empty result.
    // This is used to validate VUs (such as VUID-vkQueueSubmit-pWaitSemaphores-03238) that have this statement:
    // "and any semaphore signal operations on which it depends must have also been submitted for execution"
    std::optional<SemaphoreInfo> GetPendingBinarySignalTimelineDependency() const;

    // Return semaphore's current payload.
    // If a queue submission command is pending execution, then the returned value may immediately be out of date.
    uint64_t CurrentPayload() const;

    bool CanBinaryBeSignaled() const;
    bool CanBinaryBeWaited() const;

    BinarySignalSource GetLastBinarySignalSource() const;
    bool HasResolvingTimelineSignal(uint64_t wait_payload) const;

    // Called on AcquireNextImage semaphore
    void SetAcquiredImage(const std::shared_ptr<vvl::Swapchain> &swapchain, uint32_t image_index);

    void SetSwapchainWaitInfo(const SwapchainWaitInfo &info);
    void ClearSwapchainWaitInfo(VkQueue queue_filter = VK_NULL_HANDLE);
    std::optional<SwapchainWaitInfo> GetSwapchainWaitInfo() const;

    void Import(VkExternalSemaphoreHandleTypeFlagBits handle_type, VkSemaphoreImportFlags flags);
    void Export(VkExternalSemaphoreHandleTypeFlagBits handle_type);
#ifdef VK_USE_PLATFORM_METAL_EXT
    void ExportMetalSharedEvent();
#endif  // VK_USE_PLATFORM_METAL_EXT
    std::optional<VkExternalSemaphoreHandleTypeFlagBits> ImportedHandleType() const;

    const VkSemaphoreType type;
    const VkSemaphoreCreateFlags flags;
    const VkExternalSemaphoreHandleTypeFlags export_handle_types;
    const uint64_t initial_value;
#ifdef VK_USE_PLATFORM_METAL_EXT
    const bool metal_semaphore_export;
#endif  // VK_USE_PLATFORM_METAL_EXT

  private:
    Semaphore(DeviceState &dev, VkSemaphore handle, const VkSemaphoreTypeCreateInfo *type_create_info,
              const VkSemaphoreCreateInfo *pCreateInfo);

    ReadLockGuard ReadLock() const { return ReadLockGuard(lock_); }
    WriteLockGuard WriteLock() { return WriteLockGuard(lock_); }

    // Return true if timepoint has no dependencies and can be retired.
    // If there is unresolved wait then notify signaling queue (if there is registered signal) and return false
    bool CanRetireBinaryWait(TimePoint &timepoint) const;
    bool CanRetireTimelineWait(const vvl::Queue *current_queue, uint64_t payload) const;

    // Mark timepoints up to and including payload as completed (notify waiters) and remove them from timeline
    void RetireTimePoint(uint64_t payload, OpType completed_op, const Queue *completed_op_queue);

    // Waits for the waiter. Unblock parameter must be true if the caller is a validation object and false otherwise.
    // (validation object has to use {Begin/End}BlockingOperation() when waiting for the timepoint)
    void WaitTimePoint(std::shared_future<void> &&waiter, uint64_t payload, bool unblock_validation_object, const Location &loc);

  private:
    mutable std::shared_mutex lock_;
    DeviceState& device_;
    enum Scope scope_ { kInternal };

    // Stores handle type when scope is not kInternal
    std::optional<VkExternalSemaphoreHandleTypeFlagBits> imported_handle_type_;

    uint64_t current_payload_ = 0;

    // Next payload value for binary semaphore operations
    uint64_t next_binary_payload_;

    // Set of pending operations ordered by payload.
    // Timeline operations can be added in any order and multiple wait operations
    // can use the same payload value.
    std::map<uint64_t, TimePoint> timeline_;

    // The recently completed semaphore operation
    OpType completed_op_ = kNone;
    uint64_t completed_payload_ = 0;
    const Queue* completed_queue_ = nullptr;

    // Empty if there are no pending signals. Used only for timeline semaphores
    std::optional<uint64_t> smallest_pending_signal_value_;

    // Reference to the swapchain image if the semaphore was used by the acquire operation.
    // The semaphore wait operation uses this to mark the image as acquired and safe to use.
    std::shared_ptr<vvl::Swapchain> acquired_image_swapchain_;
    uint32_t acquired_image_index_ = vvl::kNoIndex32;

    // Not empty when semaphore was used in QueuePresent but has not been re-acquired yet
    // and the presentation fence (if provided) has not been waited on.
    std::optional<SwapchainWaitInfo> swapchain_wait_info_;
};

}  // namespace vvl
