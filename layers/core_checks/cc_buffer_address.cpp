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

#include "core_checks/cc_buffer_address.h"
#include "containers/span.h"

BufferAddressValidation::BufferAddressValidation(std::initializer_list<VuidAndValidation> list) : vuid_and_validations(list) {}

bool BufferAddressValidation::HasValidBuffer(vvl::span<vvl::Buffer* const> buffer_list) const noexcept {
    bool any_buffer_found = false;
    for (const auto& buffer : buffer_list) {
        ASSERT_AND_CONTINUE(buffer);

        // Once a valid buffer is found, the only reason left to keep walking the list is update_callback
        if (any_buffer_found && !update_callback) {
            break;
        }
        if (update_callback) {
            update_callback(*buffer);
        }
        if (any_buffer_found) {
            continue;
        }

        bool is_buffer_valid = true;
        for (auto& check : vuid_and_validations) {
            if (check.is_invalid_func(*buffer)) {
                is_buffer_valid = false;
                break;
            }
        }

        any_buffer_found = is_buffer_valid;
    }
    return any_buffer_found;
}

bool BufferAddressValidation::LogInvalidBuffers(const vvl::DeviceProxy& validator, vvl::span<vvl::Buffer* const> buffer_list,
                                                const Location& device_address_loc, const LogObjectList& objlist,
                                                VkDeviceAddress device_address, VkDeviceSize range_size) const noexcept {
    small_vector<Error, 6> errors(vuid_and_validations.size());

    // Build error message beginning. Then, only per buffer error needs to be appended.
    std::string error_msg_beginning;

    // Some checks only care about the address, but for those that have a range, print it here so it is the same across all error
    // messages
    if (range_size != 0) {
        std::ostringstream ss;
        ss << "[0x" << std::hex << device_address << ", 0x" << (device_address + range_size) << ") (";
        if (range_size == VK_WHOLE_SIZE) {
            ss << "VK_WHOLE_SIZE";
        } else {
            ss << std::dec << range_size << " bytes";
        }
        ss << ") has no buffer(s) associated that are valid.\n";

        // VK_WHOLE_SIZE is "allowed" in VkDescriptorAddressInfoEXT to express a null descriptor
        // Everywhere else, it is invalid (https://gitlab.khronos.org/vulkan/vulkan/-/issues/4538)
        if (range_size == VK_WHOLE_SIZE) {
            ss << "(VK_WHOLE_SIZE can't be used alongside a VkDeviceAdress, there is no guarantee which VkBuffer is used so the "
                  "user needs to provide a size.)\n";
        }
        error_msg_beginning = ss.str();
    } else {
        std::ostringstream ss;
        ss << "(0x" << std::hex << device_address << ") has no buffer(s) associated that are valid.\n";
        error_msg_beginning = ss.str();
    }

    // For each buffer, and for each violated VUID, build an error message
    for (const auto& buffer : buffer_list) {
        ASSERT_AND_CONTINUE(buffer);

        for (auto [check_i, check] : vvl::enumerate(vuid_and_validations)) {
            [[maybe_unused]] const auto& [vuid, is_invalid_func, error_msg_header_func, error_msg_buffer] = check;

            if (!is_invalid_func(*buffer)) {
                continue;
            }

            // Add faulty buffer to current vuid LogObjectList
            errors[check_i].objlist.add(buffer->Handle());

            auto& error_msg = errors[check_i].error_msg;
            // Append faulty buffer error message
            if (error_msg.empty()) {
                error_msg += error_msg_beginning;
                error_msg += error_msg_header_func();
                error_msg += ":\n";
            }

            // Always print the buffer range/size
            error_msg += "  ";  // small indent help to visualize
            error_msg += buffer->Describe(validator);
            const std::string buffer_detail = DescribeBufferForError(error_msg_buffer, validator, *buffer);
            if (!buffer_detail.empty()) {
                error_msg += " ";
                error_msg += buffer_detail;
            }
            error_msg += "\n";
        }
    }

    // Output the error messages
    bool skip = false;
    for (auto [check_i, check] : vvl::enumerate(vuid_and_validations)) {
        auto& error = errors[check_i];
        if (!error.Empty()) {
            // Add user provided handles, typically the current command buffer or the device
            for (const auto& obj : objlist) {
                error.objlist.add(obj);
            }
            skip |= validator.LogError(check.vuid.data(), error.objlist, device_address_loc, "%s", error.error_msg.c_str());
        }
    }

    return skip;
}

bool BufferAddressValidation::ValidateDeviceAddress(const vvl::DeviceProxy& validator, const Location& device_address_loc,
                                                    const LogObjectList& objlist, VkDeviceAddress device_address,
                                                    VkDeviceSize range_size, std::string_view range_vuid,
                                                    bool allow_no_buffer) noexcept {
    bool skip = false;
    // There will be an implicit VU like "must be a valid VkDeviceAddress value" and if can't be zero, stateless validation
    // should have caught this already
    if (device_address == 0) {
        return skip;
    }

    vvl::span<vvl::Buffer* const> buffer_list = validator.GetBuffersByAddress(device_address);
    if (buffer_list.empty()) {
        if (allow_no_buffer) {
            return skip;  // VK_EXT_vertex_address_binding_unrestricted allows skipping this check
        }
        NearestBufferResult nearest = validator.GetNearestBuffersByAddress(device_address);
        std::ostringstream ss;
        ss << "(0x" << std::hex << device_address
           << ") is not a valid buffer address. No call to vkGetBufferDeviceAddress has this buffer in its range.";
        if (!nearest.above_buffers.empty()) {
            ss << "\nAbove at range " << string_range_hex(nearest.above_range) << " has buffers:";
            for (const auto buffer : nearest.above_buffers) {
                // use std::to_string() to print as simple way to print size as decimal, not hex, like everything else
                ss << "\n  " << buffer->Describe(validator);
            }
        }
        if (!nearest.below_buffers.empty()) {
            ss << "\nBelow at range " << string_range_hex(nearest.below_range) << " has buffers:";
            for (const auto buffer : nearest.below_buffers) {
                ss << "\n  " << buffer->Describe(validator);
            }
        }
        skip |= validator.LogError("VUID-VkDeviceAddress-size-11364", objlist, device_address_loc, "%s", ss.str().c_str());
        return skip;  // Without any buffer nothing left to validate
    }

    // Checks if memory is in a completely and contiguously to a single VkDeviceMemory object
    // Everyone needs to check for this in order to be a valid VkDeviceAddress
    vuid_and_validations.emplace_back(VuidAndValidation{
        "VUID-VkDeviceAddress-None-10894",
        [](const vvl::Buffer& buffer_state) { return !buffer_state.sparse && !buffer_state.IsMemoryBound(); },
        []() { return "The following buffers are not bound to memory or it has been freed"; }, ErrorMsgBuffer::MemoryBound});

    if (!range_vuid.empty() && range_size != 0) {
        const vvl::range<VkDeviceAddress> required_range(device_address, device_address + range_size);
        vuid_and_validations.emplace_back(
            VuidAndValidation{range_vuid,
                              [required_range](const vvl::Buffer& buffer_state) {
                                  // .valid() here ensures any overflow or bad values are ignored
                                  return !required_range.valid() || !buffer_state.DeviceAddressRange().includes(required_range);
                              },
                              []() { return "The following buffers are too small to hold the range"; }, ErrorMsgBuffer::Empty});
    }

    if (!HasValidBuffer(buffer_list)) {
        skip |= LogInvalidBuffers(validator, buffer_list, device_address_loc, objlist, device_address, range_size);
    }
    return skip;
}
