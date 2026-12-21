/* Copyright (c) 2024-2026 LunarG, Inc.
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

#include "error_message/spirv_logging.h"
#include "gpuav/core/gpuav.h"
#include "gpuav/resources/gpuav_shader_resources.h"
#include "gpuav/resources/gpuav_state_trackers.h"
#include "gpuav/resources/gpuav_vulkan_objects.h"
#include "gpuav/shaders/gpuav_error_codes.h"
#include "gpuav/shaders/gpuav_error_header.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"
#include "gpuav/shaders/instrumentation/buffer_device_address.h"

namespace gpuav {

struct BufferDeviceAddressCbState {
    BufferDeviceAddressCbState(CommandBufferSubState& cb) {
        bda_ranges_snapshot_ptr = cb.gpu_resources_manager.GetBufferRange<vko::GpuPointer<shader::BufferDeviceAddressRanges>>(
            vko::BufferCacheType::DeviceLocal);
    }

    vko::BufferRange<vko::GpuPointer<shader::BufferDeviceAddressRanges>> bda_ranges_snapshot_ptr{};
};

void RegisterBufferDeviceAddressValidation(Validator& gpuav, CommandBufferSubState& cb) {
    if (!gpuav.gpuav_settings.shader_instrumentation.buffer_device_address) {
        return;
    }

    cb.on_instrumentation_error_logger_register_functions.emplace_back([](Validator& gpuav, CommandBufferSubState& cb,
                                                                          const LastBound&) {
        CommandBufferSubState::InstrumentationErrorLogger inst_error_logger =
            [](Validator& gpuav, const Location&, const shader::ErrorRecord* error_record,
               const InstrumentedShader* instrumented_shader, InstrumentationError& out_error) {
                using namespace shader;
                bool error_found = false;
                if (shader::GetErrorGroup(error_record) != kErrorGroup_InstBufferDeviceAddress) {
                    return error_found;
                }
                error_found = true;

                std::ostringstream ss;

                const uint32_t payload = error_record->payload[2];
                const bool is_write = ((payload >> kInst_BuffAddrAccess_PayloadShiftIsWrite) & 1) != 0;
                const bool is_atomic = ((payload >> kInst_BuffAddrAccess_PayloadShiftIsAtomic) & 1) != 0;
                const bool is_struct = ((payload >> kInst_BuffAddrAccess_PayloadShiftIsStruct) & 1) != 0;

                const uint64_t address = GetUint64(&error_record->payload[0]);
                const uint32_t error_sub_code = shader::GetSubError(error_record);
                switch (error_sub_code) {
                    case kErrorSubCode_BufferDeviceAddress_UnallocRef: {
                        const char* access_type = is_atomic ? "atomically access" : (is_write ? "write" : "read");
                        const uint32_t byte_size = payload & kInst_BuffAddrAccess_PayloadMaskAccessInfo;
                        ss << "Out of bounds: trying to " << access_type << " " << byte_size << " bytes at [0x" << std::hex
                           << address << ", 0x" << (address + byte_size) << ") but this range does not belong to any buffer.";
                        if (is_struct) {
                            // Added because glslang currently has no way to separate out the struct (Slang does as of 2025.6.2)
                            ss << " This " << (is_write ? "write" : "read") << " corresponds to a full OpTypeStruct load";
                            if (instrumented_shader) {
                                const uint32_t instruction_position_offset =
                                    error_record->header.stage_and_instruction_id & kInstructionId_Mask;
                                ::spirv::FindOpStructFromBDA(ss, instrumented_shader->original_spirv, instruction_position_offset);
                            }
                            ss << ". While not all members of the struct might be accessed, "
                                  "it is up "
                                  "to the source language or tooling to detect that and reflect it in the SPIR-V.";
                        }

                        const NearestBufferResult nearest = gpuav.GetNearestBuffersByAddress(address);
                        auto plural = [&](uint64_t counter) -> const char* { return counter > 1 ? "s" : ""; };
                        if (!nearest.above_buffers.empty()) {
                            ss << "\nNearest above committed device address range is " << vvl::string_range_hex(nearest.above_range)
                               << " and has buffer" << plural(nearest.above_buffers.size()) << ":";
                            for (const auto buffer : nearest.above_buffers) {
                                ss << "\n  " << buffer->Describe(gpuav);
                            }
                        }
                        if (!nearest.below_buffers.empty()) {
                            ss << "\nNearest below committed device address range is " << vvl::string_range_hex(nearest.below_range)
                               << " and has buffer" << plural(nearest.below_buffers.size()) << ":";
                            for (const auto buffer : nearest.below_buffers) {
                                ss << "\n  " << buffer->Describe(gpuav);
                            }
                        }
                        out_error.vuid = "VUID-RuntimeSpirv-PhysicalStorageBuffer64-11819";

                    } break;
                    case kErrorSubCode_BufferDeviceAddress_Alignment: {
                        const char* access_type = is_write ? "OpStore" : "OpLoad";
                        const uint32_t alignment = (payload & kInst_BuffAddrAccess_PayloadMaskAccessInfo);
                        ss << "Unaligned pointer access: The " << access_type << " at buffer device address 0x" << std::hex
                           << address << " is not aligned to the instruction Aligned operand of " << std::dec << alignment << '.';
                        if (auto buffers = gpuav.GetBuffersByAddress(address); !buffers.empty()) {
                            ss << "\nAddress belongs to the follwing buffer(s):\n";
                            for (const auto buffer : buffers) {
                                ss << "\n  " << buffer->Describe(gpuav);
                            }
                        }
                        // else it's an invalid address, handled by error logic above
                        out_error.vuid = "VUID-RuntimeSpirv-PhysicalStorageBuffer64-06315";

                    } break;
                    default:
                        error_found = false;
                        break;
                }
                out_error.message += ss.str();
                return error_found;
            };

        return inst_error_logger;
    });

    cb.on_instrumentation_common_desc_update_functions.emplace_back(
        [](CommandBufferSubState& cb, const LastBound&, const Location&, CommonDescriptorUpdate& out_update) {
            BufferDeviceAddressCbState& bda_cb_state = cb.shared_resources_cache.GetOrCreate<BufferDeviceAddressCbState>(cb);
            const vko::BufferRange<vko::GpuPointer<shader::BufferDeviceAddressRanges>>& buffer_range =
                bda_cb_state.bda_ranges_snapshot_ptr;
            out_update.buffer = buffer_range.buffer;
            out_update.offset = buffer_range.byte_offset;
            out_update.range = buffer_range.byte_size;
            out_update.address = buffer_range.device_address;
            out_update.binding = shader::kBindingInstBufferDeviceAddress;
        });

    cb.on_pre_cb_submission_functions.emplace_back([](Validator& gpuav, CommandBufferSubState& cb,
                                                      VkCommandBuffer per_submission_cb, gpuav::QueueSubmission& queue_submission,
                                                      gpuav::CommandBufferSubmitInfo& cb_submit_info) {
        BufferDeviceAddressCbState* bda_cb_state = cb.shared_resources_cache.TryGet<BufferDeviceAddressCbState>();
        // Can happen if command buffer did not record any action command
        if (!bda_cb_state) {
            return;
        }

        // Update buffer device address (BDA) table
        // One snapshot update per CB submission, to prevent concurrent submissions of the same CB to write and read
        // to the same snapshot.
        const size_t bda_ranges_count = gpuav.device_state->GetBufferAddressRangesCount();
        vko::BufferRange<shader::BufferDeviceAddressRanges> bda_table =
            queue_submission.resources_manager->GetArrayBufferRange<shader::BufferDeviceAddressRanges>(
                vko::BufferCacheType::HostCached, bda_ranges_count);

        bda_table.mapped_ptr->bda_range_count = (uint32_t)bda_ranges_count;
        gpuav.device_state->GetBufferAddressRanges((vvl::DeviceState::BufferAddressRange*)bda_table.mapped_ptr->bda_ranges());
        queue_submission.resources_manager->FlushAllocation(bda_table);

        // Fill a GPU buffer with a pointer to the BDA table
        vko::BufferRange<vko::GpuPointer<shader::BufferDeviceAddressRanges>> bda_table_ptr =
            queue_submission.resources_manager->GetBufferRange<vko::GpuPointer<shader::BufferDeviceAddressRanges>>(
                vko::BufferCacheType::HostCoherent);
        *bda_table_ptr.mapped_ptr = bda_table.DeviceAddress();

        vko::CmdSynchronizedCopyBufferRange(per_submission_cb, bda_cb_state->bda_ranges_snapshot_ptr, bda_table_ptr);
    });
}

}  // namespace gpuav
