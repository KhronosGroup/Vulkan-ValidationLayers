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

#include "containers/custom_containers.h"
#include "error_message/error_location.h"
#include "gpuav/resources/gpuav_queue_state.h"
#include "state_tracker/event_state.h"
#include "state_tracker/fence_state.h"
#include "state_tracker/semaphore_state.h"
#include "state_tracker/state_object.h"
#include "vk_layer_config.h"

#include <condition_variable>
#include <deque>
#include <future>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace gpuav {
struct QueueSubmission;
}

namespace vvl {

class CommandBuffer;
class DeviceState;
class QueueSubState;
struct QueueSubmission;

struct CommandBufferSubmitInfo {
    std::shared_ptr<vvl::CommandBuffer> cb;

    // Snapshot of the queue's debug label stack at the start of this command buffer.
    // Errors can be reported after later submissions have changed the queue's labels
    std::vector<std::string> initial_label_stack;
};

// Additional syncval input for one execution of a submitted command buffer.
// GPU-AV fills it after the GPU finishes executing the command buffer
struct SyncValInputData {
    // Draw counts read from countBuffer at countBufferOffset.
    // The key is CommandBuffer::command_count
    vvl::unordered_map<uint64_t, uint32_t> draw_counts;
};

struct QueueSubmission {
    QueueSubmission(const Location& loc_) : loc(loc_), completed(), waiter(completed.get_future()) {}

    bool is_last_submission{false};
    std::vector<vvl::CommandBufferSubmitInfo> cb_infos;

    std::vector<SemaphoreInfo> wait_semaphores;
    std::vector<SemaphoreInfo> signal_semaphores;
    std::shared_ptr<Fence> fence;
    bool has_external_fence = false;

    // Swapchain is not null if this submission represents QueuePresent request
    std::shared_ptr<Swapchain> swapchain;

    // RetirePresentResources called EndUse before in-order retirement
    bool present_use_released = false;

    // Pending event waits for host reset validation
    EventWaitCommandMap event_wait_commands;

    // SyncVal data slots, one per cb_infos entry. A slot is null if GPU-AV collects nothing for
    // that command buffer. Empty if nothing is collected for the entire submission
    std::vector<std::shared_ptr<SyncValInputData>> gpuav_to_syncval_data;

    LocationCapture loc;
    uint64_t seq{0};
    uint32_t perf_submit_pass{0};
    std::promise<void> completed;
    std::shared_future<void> waiter;

    struct GpuAV {
        gpuav::QueueSubmission queue;
        std::vector<gpuav::CommandBufferSubmitInfo> cb_infos;
    } gpuav;

    void AddCommandBuffer(const std::shared_ptr<vvl::CommandBuffer>& cb_state,
                          const std::vector<std::string>& initial_label_stack) {
        cb_infos.push_back(CommandBufferSubmitInfo{cb_state, initial_label_stack});
    }

    void AddSignalSemaphore(std::shared_ptr<Semaphore> &&semaphore_state, uint64_t value) {
        signal_semaphores.emplace_back(std::move(semaphore_state), value);
    }

    void AddWaitSemaphore(std::shared_ptr<Semaphore> &&semaphore_state, uint64_t value) {
        wait_semaphores.emplace_back(std::move(semaphore_state), value);
    }

    void AddFence(std::shared_ptr<Fence> &&fence_state) { fence = std::move(fence_state); }

    void BeginUse();
    void EndUse();
};

// This timeout is for all queue threads to update their state after we know
// (via being in a PostRecord call) that a fence, semaphore or wait for idle has completed.
//
// NOTE 2025-07-07: we did not have bugs related to timeouts for quite some time.
// At the same time low timeout value (10 seconds) was the source of confusion during
// debugging when the program was waiting on breakpoint longer than timeout value.
//
// Set infinite value for debug builds. For release builds stay on the safe side and use
// a larger but still waitable value. In the future, after more testing, we might want use
// infinite timeout in all cases (or it's possible that non-threaded solution will happen first,
// as part of imporving submit time validation).
//
// Timeout can be overwritten with VK_QUEUE_THREAD_DEFAULT_TIMEOUT environment variable.
static inline std::chrono::time_point<std::chrono::steady_clock> GetCondWaitTimeout() {
    const std::string envvar_timeout_str = GetEnvironment("VK_QUEUE_THREAD_DEFAULT_TIMEOUT");
    const uint64_t envvar_timeout_value = !envvar_timeout_str.empty() ? std::atoi(envvar_timeout_str.c_str()) : 0;

    uint64_t timeout_seconds = 0;
    if (envvar_timeout_value) {
        timeout_seconds = envvar_timeout_value;
    } else {
#ifndef NDEBUG
        // infinite value for debug builds
        timeout_seconds = vvl::kU32Max;
#else
        // large timeout for release builds but still waitable in case of issue
        timeout_seconds = 120;
#endif
    }
    return std::chrono::steady_clock::now() + std::chrono::seconds(timeout_seconds);
}

class Queue : public StateObject, public SubStateManager<QueueSubState> {
  public:
    Queue(DeviceState& device_state, VkQueue handle, uint32_t family_index, uint32_t queue_index, VkDeviceQueueCreateFlags flags,
          const VkQueueFamilyProperties& queue_family_properties)
        : StateObject(handle, kVulkanObjectTypeQueue),
          queue_family_index(family_index),
          queue_index(queue_index),
          create_flags(flags),
          device_state_(device_state),
          queue_family_properties_(queue_family_properties) {}

    ~Queue() { Destroy(); }
    void Destroy() override;

    VkQueue VkHandle() const { return handle_.Cast<VkQueue>(); }
    VkQueueFlags GetQueueFlags() const { return queue_family_properties_.queueFlags; }

    // Called from the various PreCallRecordQueueSubmit() methods.
    // Returns seq number associated with the last QueueSubmission batch
    uint64_t PreSubmit(std::vector<QueueSubmission>&& submissions);

    // Called from the various PostCallRecordQueueSubmit() methods
    void PostSubmit();

    // Tell the queue thread that submissions up to and including the submission with
    // sequence number until_seq have finished. kU64Max means to finish all submissions.
    void Notify(uint64_t until_seq = kU64Max);

    // Wait for the queue thread to finish processing submissions with sequence numbers
    // up to and including until_seq. kU64Max means to finish all submissions.
    void Wait(const Location &loc, uint64_t until_seq = kU64Max);

    // Helper that combines Notify and Wait
    void NotifyAndWait(const Location &loc, uint64_t until_seq = kU64Max);

    // Retire present semaphore waits on the calling thread.
    // Ask the queue thread to retire presentation resources (but not the
    // entire present batches) through until_seq and wait for completion.
    // Presentation batches themselves are retired in order
    void NotifyAndWaitForPresent(const Location& loc, uint64_t until_seq);

    // Find a timeline wait that does not have a resolving signal submitted yet.
    // Check submissions up to and including until_seq.
    std::optional<SemaphoreInfo> FindTimelineWaitWithoutResolvingSignal(uint64_t until_seq) const;

    // Return a pair of a pending command buffer and the event wait command.
    // The returned command is vvl::Func::Empty if there is no pending event wait
    std::pair<VkCommandBuffer, vvl::Func> GetPendingEventWaitCommand(VkEvent event) const;

    // VVL needs helps to retire submsissions on present-only queue that does not use explicit host synchronization
    void UpdatePresentOnlyQueueProgress(const DeviceState &device_state);

    // Queue family index. As queueFamilyIndex parameter in vkGetDeviceQueue.
    const uint32_t queue_family_index;

    // Index of the queue within a queue family. As queueIndex parameter in vkGetDeviceQueue.
    const uint32_t queue_index;

    const VkDeviceQueueCreateFlags create_flags;

    // Command buffer debug label state (vkCmdBegin/EndDebugUtilsLabelEXT) tracked across submits on this queue.
    struct LabelState {
        std::vector<std::string> stack;

        // Used in error messages to help locate an unbalanced vkCmdEndDebugUtilsLabelEXT.
        std::string last_closed;

        // Stop tracking and reporting after the first mismatch.
        // Once unbalanced, the stack cannot be reasoned about
        bool unbalanced = false;

        // Returns true on the first unmatched end label
        bool Update(const CommandBuffer& cb);
    };
    LabelState GetLabelState() const {
        std::lock_guard guard(label_mutex_);
        return label_state_;
    }
    void SetLabelState(LabelState&& state) {
        std::lock_guard guard(label_mutex_);
        label_state_ = std::move(state);
    }

    // If at any point this queue was used for specific queue operations
    bool is_used_for_presentation = false;     // QueuePresent
    bool is_used_for_regular_submits = false;  // QueueSubmit and QueueBindSparse

    using LockGuard = std::unique_lock<std::mutex>;
    LockGuard Lock() const { return LockGuard(lock_); }

    const std::deque<QueueSubmission> &Submissions() { return submissions_; }

  private:
    DeviceState& device_state_;
    const VkQueueFamilyProperties queue_family_properties_;

    struct RetirePresentResourcesRequest {
        uint64_t until_seq;
        std::promise<void> completed;
    };

    struct RetirementWork {
        QueueSubmission* submission = nullptr;
        std::optional<RetirePresentResourcesRequest> present_request;
    };

    std::optional<RetirementWork> NextWork();

    // Called when the queue thread decides a submissions has finished executing.
    // Removes the front submission and invalidates its reference
    void Retire(QueueSubmission& submission);

    // Called by the queue thread. Retires present resources up to and including until_seq,
    // leaving submissions queued for in-order retirement
    void RetirePresentResources(uint64_t until_seq);

    void ThreadFunc();

    // state related to submitting to the queue, all data members must
    // be accessed with lock_ held
    std::unique_ptr<std::thread> thread_;
    std::deque<QueueSubmission> submissions_;
    std::deque<RetirePresentResourcesRequest> present_requests_;
    std::atomic<uint64_t> seq_{0};
    uint64_t request_seq_{0};
    uint64_t first_seq_to_post_process_{0};
    bool exit_thread_{false};
    // Keep the last removed submission waitable while its fence is retired outside lock_
    uint64_t last_removed_seq_{0};
    std::shared_future<void> last_removed_waiter_;
    mutable std::mutex lock_;
    // condition to wake up the queue's thread
    std::condition_variable cond_;

    // This is an early-exit hint for FindTimelineWaitWithoutResolvingSignal.
    // Concurrent updates are safe: the counter can temporarily be larger than the
    // actual wait count, but not smaller, which is required for correctness.
    // FindTimelineWaitWithoutResolvingSignal cannot miss unresolved timeline waits,
    // but it can iterate a bit longer.
    std::atomic_uint32_t timeline_wait_count_ = 0;

    // Leaf lock, kept separate from lock_ to avoid lock-order inversions with validation-object locks
    mutable std::mutex label_mutex_;
    LabelState label_state_;
};

class QueueSubState {
  public:
    explicit QueueSubState(Queue &q) : base(q) {}
    QueueSubState(const QueueSubState &) = delete;
    QueueSubState &operator=(const QueueSubState &) = delete;

    virtual ~QueueSubState() {}
    virtual void Destroy() {}

    virtual void PreSubmit(std::vector<QueueSubmission>& submissions) {}

    // Return false in case of failure to stop processing the remaining batches from the same submit
    virtual bool PostSubmit(QueueSubmission& submission) { return true; }

    virtual void Retire(QueueSubmission& submission) {}

    VulkanTypedHandle Handle() const { return base.Handle(); }
    VkQueue VkHandle() const { return base.VkHandle(); }

    Queue &base;
};
}  // namespace vvl
