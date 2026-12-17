/* Copyright (c) 2015-2026 The Khronos Group Inc.
 * Copyright (c) 2015-2026 Valve Corporation
 * Copyright (c) 2015-2026 LunarG, Inc.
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

#include "containers/small_vector.h"
#include "containers/span.h"
#include "core_checks/core_validation.h"
#include "state_tracker/buffer_state.h"
#include "error_message/logging.h"

#include <functional>
#include <initializer_list>
#include <sstream>
#include <string>
#include <string_view>

/* This class aims at helping with the validation of a family of VUIDs referring to the same buffer device address.
   For example, take those VUIDs for VkDescriptorBufferBindingInfoEXT:

   VUID-VkDescriptorBufferBindingInfoEXT-usage-08122
   If usage includes VK_BUFFER_USAGE_SAMPLER_DESCRIPTOR_BUFFER_BIT_EXT, address must be an address within a valid buffer that was
   created with VK_BUFFER_USAGE_SAMPLER_DESCRIPTOR_BUFFER_BIT_EXT

   For usage to be valid, since the mentioned address can refer to multiple buffers, one must find a buffer that satisfies *all*
   of them. One must *not* consider those VUIDs independantly, each time trying to find a buffer that satisfies the considered VUID
   but not necessarily the others in the family.

   The VVL heuristic wants that the vast majority of the time, functions calls and structures are valid, thus validation
   should be fast and avoid to do things related to error logging unless necessary. To comply with that, buffer address
   validation is done in two passes: one to look for a buffer satisfying all VUIDs of the considered family. If none
   is found, another pass is done, this time building a per VUID error message (not per buffer) regrouping all buffers
   violating it. Outputting for each buffer every VUID it violates would lead to unnecessary log clutter.
   This two pass process is tedious to do without an helper class, hence BufferAddressValidation was created.
   The idea is to ask for user to provide the only necessary data:
   a VUID, how it is validated, what to log when a buffer violates it, and a snippet of text appended to the error message header.
   Then, just a call to ValidateDeviceAddress is needed to do validation and, eventually, error logging.

   For an example of how to use BufferAddressValidation, see for instance how "VUID-VkDescriptorBufferBindingInfoEXT-usage-08122"
   and friends are validated.

   More details in https://gitlab.khronos.org/vulkan/vulkan/-/merge_requests/7517
 */

// This file usage is very limited, such that we should be able to claim |ErrorMsgBuffer| in global userspace
//
// We use to have every caller declare there own std::function callback, but then we realized they are the same
// So now instead of allocating a lambda, we just select an enum
enum class ErrorMsgBuffer : uint8_t {
    // Print nothing
    // For some VUs that there is nothing per vvl::Buffer worth printing
    Empty,
    // Prints "has usage %s"
    Usage,
    // Prints "has flag%s"
    Flag,
    // Used by the implicit "bound to memory" check ValidateDeviceAddress adds for every device address
    MemoryBound,
    // Prints the memoryTypeIndex of the bound memory
    MemoryType,
};

// Only called once an error is being built
static inline std::string DescribeBufferForError(ErrorMsgBuffer error_msg_buffer, const vvl::DeviceProxy& validator,
                                                 const vvl::Buffer& buffer_state) {
    switch (error_msg_buffer) {
        case ErrorMsgBuffer::Usage:
            return "has usage " + string_VkBufferUsageFlags2(buffer_state.usage);
        case ErrorMsgBuffer::Flag:
            return "has flag " + string_VkBufferCreateFlags(buffer_state.GetFlags());
        case ErrorMsgBuffer::MemoryBound: {
            const auto memory_state = buffer_state.MemoryState();
            if (memory_state && memory_state->Destroyed()) {
                return "buffer is bound to memory (" + validator.FormatHandle(memory_state->Handle()) + ") but it has been freed";
            }
            return std::string("buffer has not been bound to memory");
        }
        case ErrorMsgBuffer::MemoryType: {
            const auto memory_state = buffer_state.MemoryState();
            if (!memory_state) {
                return std::string();
            }
            return "is bound to memory (" + validator.FormatHandle(memory_state->Handle()) + ") with memoryTypeIndex " +
                   std::to_string(memory_state->allocate_info.memoryTypeIndex);
        }
        case ErrorMsgBuffer::Empty:
            break;
    }
    return std::string();
}

class BufferAddressValidation {
    using IsInvalidFunction = std::function<bool(const vvl::Buffer&)>;
    using ErrorMsgHeaderFunction = std::function<std::string()>;
    using UpdateCallback = std::function<void(const vvl::Buffer&)>;

  public:
    struct VuidAndValidation {
        std::string_view vuid{};
        // Return true if for a given buffer, it is invalid
        IsInvalidFunction is_invalid_func;
        // Text appended to error message header (for the VU as a whole)
        ErrorMsgHeaderFunction error_msg_header_func;
        // Which dedicated per buffer detail to print alongside the buffer description
        ErrorMsgBuffer error_msg_buffer = ErrorMsgBuffer::Empty;
    };

    BufferAddressValidation() = default;
    BufferAddressValidation(std::initializer_list<VuidAndValidation> list);

    // ValidateDeviceAddress has two internal slot it uses:
    //     "valid generic VkDeviceAddress" check (always added)
    //     "range fits inside the buffer" check (added when caller passes a range VUID)
    // The vast majority of created objects add 2 custom checks.
    // => 4 as the count of the small store
    small_vector<VuidAndValidation, 4> vuid_and_validations;

    // There are times the caller will want to update state for each buffer object found
    // Left unset (nullptr) by default since only 1 of like 30 callers need this and was wasting an allocation
    UpdateCallback update_callback = nullptr;

    // We use vvl::DeviceProxy instead of CoreChecks here as a current hack to allow GPU-AV to use this. We still need a better
    // system to share CoreChecks with GPU-AV
    //
    // |range_size| and |range_vuid| are passed when caller has a range and wants to do the "does it fit" check
    [[nodiscard]] bool ValidateDeviceAddress(const vvl::DeviceProxy& validator, const Location& device_address_loc,
                                             const LogObjectList& objlist, VkDeviceAddress device_address,
                                             VkDeviceSize range_size = 0, std::string_view range_vuid = {},
                                             bool allow_no_buffer = false) noexcept;

  private:
    // Look for a buffer that satisfies all VUIDs
    [[nodiscard]] bool HasValidBuffer(vvl::span<vvl::Buffer* const> buffer_list) const noexcept;
    // For every vuid, build an error mentioning every buffer from buffer_list that violates it, then log this error
    // using details provided by the other parameters.
    [[nodiscard]] bool LogInvalidBuffers(const vvl::DeviceProxy& validator, vvl::span<vvl::Buffer* const> buffer_list,
                                         const Location& device_address_loc, const LogObjectList& objlist,
                                         VkDeviceAddress device_address, VkDeviceSize range_size) const noexcept;

    struct Error {
        LogObjectList objlist;
        std::string error_msg;
        bool Empty() const { return error_msg.empty(); }
    };
};

[[maybe_unused]] static std::string PrintBufferRanges(const CoreChecks& validator, vvl::span<vvl::Buffer* const> buffers) {
    std::ostringstream ss;
    for (const auto& buffer : buffers) {
        ss << "  " << buffer->Describe(validator) << '\n';
    }
    return ss.str();
}
