/* Copyright (c) 2024-2026 The Khronos Group Inc.
 * Copyright (c) 2024-2026 Valve Corporation
 * Copyright (c) 2024-2026 LunarG, Inc.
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

#include "state_tracker/event_state.h"
#include "containers/custom_containers.h"
#include <vulkan/vulkan_core.h>
#include <optional>

class CoreChecks;
struct Location;

namespace vvl {
class CommandBuffer;
class Queue;
class Semaphore;
struct BinarySignalSource;
enum class Func;
}  // namespace vvl

// Tracks semaphore state changes during the validation phase of QueueSubmit commands.
// Semaphore state object (vvl::Semaphore) is updated later in the record phase.
struct SemaphoreSubmitState {
    const CoreChecks &core;
    const VkQueue queue;
    const VkQueueFlags queue_flags;

    // Track binary semaphore payload
    vvl::unordered_map<VkSemaphore, bool> binary_signaling_state;

    // Track semaphores that were temporary external and become internal after wait operation.
    vvl::unordered_set<VkSemaphore> internal_semaphores;

    // Track timeline operations
    vvl::unordered_map<VkSemaphore, uint64_t> timeline_signals;
    vvl::unordered_map<VkSemaphore, uint64_t> timeline_waits;

    SemaphoreSubmitState(const CoreChecks &core_, VkQueue q_, VkQueueFlags queue_flags_)
        : core(core_), queue(q_), queue_flags(queue_flags_) {}

    bool CanWaitBinary(const vvl::Semaphore &semaphore_state) const;
    bool CanSignalBinary(const vvl::Semaphore &semaphore_state, vvl::BinarySignalSource &signal_source) const;

    std::optional<uint64_t> CheckTimelineMaxDiff(const vvl::Semaphore &semaphore_state, uint64_t value, const char *&payload_type);
    std::optional<uint64_t> CheckTimelineSignalTooSmall(const vvl::Semaphore &semaphore_state, uint64_t value,
                                                        const char *&payload_type);

    VkQueue AnotherQueueWaits(const vvl::Semaphore &semaphore_state) const;

    bool ValidateBinaryWait(const Location &semaphore_loc, const vvl::Semaphore &semaphore_state);
    bool ValidateTimelineWait(const Location &semaphore_loc, const vvl::Semaphore &semaphore_state, uint64_t value);
    bool ValidateWaitSemaphore(const Location &semaphore_loc, const vvl::Semaphore &semaphore_state, uint64_t value);


    bool ValidateBinarySignal(const Location &semaphore_loc, const vvl::Semaphore &semaphore_state);
    bool ValidateTimelineSignal(const Location &semaphore_loc, const vvl::Semaphore &semaphore_state, uint64_t value);
    bool ValidateSignalSemaphore(const Location &semaphore_loc, const vvl::Semaphore &semaphore_state, uint64_t value);
};

// WaitEventSubmitInfo/WaitEvent2SubmitInfo store event waits that need
// submit-time validation.
//
// Event waits can be validated directly during QueueSubmit instead of being
// deferred through SubmitTimeTracker. SubmitTimeTracker handles submit-time
// validation that can be affected by timeline semaphore wait-before-signal
// reordering. Events are used within a single queue, so this reordering is
// not applicable. A validation error is reported if an event's set and wait
// are executed on different queues
//
struct WaitEventSubmitInfo {
    std::vector<VkEvent> wait_events;
    VkPipelineStageFlags wait_src_stage_mask = VK_PIPELINE_STAGE_NONE;

    // Subset of waited events with known signaling state
    EventSignalStateMap signal_states;

    vvl::Func wait_command = vvl::Func::Empty;

    bool Validate(const CoreChecks& core, const vvl::Queue& queue_state, const vvl::CommandBuffer& cb_state,
                  EventSignalStateMap& local_signal_states, const Location& loc) const;
};

struct WaitEvent2SubmitInfo {
    VkEvent wait_event = VK_NULL_HANDLE;
    vku::safe_VkDependencyInfo wait_dependency_info;
    std::optional<EventSignalState> signal_state;
    vvl::Func wait_command = vvl::Func::Empty;

    bool Validate(const CoreChecks& core, const vvl::Queue& queue_state, const vvl::CommandBuffer& cb_state,
                  EventSignalStateMap& local_signal_states, const Location& loc) const;
};
