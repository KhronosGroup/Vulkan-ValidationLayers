// Copyright (c) 2023-2026 The Khronos Group Inc.
// Copyright (c) 2023-2026 Valve Corporation
// Copyright (c) 2023-2026 LunarG, Inc.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "gpuav/shaders/gpuav_error_header.h"
#include "gpuav/shaders/gpuav_shaders_constants.h"

#ifndef __SLANG__
#extension GL_EXT_scalar_block_layout : require
#endif

#define GPUAV_ERROR_BUFFER_DESC_SET kDiagCommonDescriptorSet
#define GPUAV_ERROR_BUFFER_DESC_BINDING kBindingDiagErrorBuffer
#include "gpuav/shaders/gpuav_error_buffer.h"

#ifdef __SLANG__

[vk::binding(kBindingDiagActionIndex, kDiagCommonDescriptorSet)] StructuredBuffer<uint> action_index;

[vk::binding(kBindingDiagCmdResourceIndex, kDiagCommonDescriptorSet)] StructuredBuffer<uint> resource_index;

[vk::binding(kBindingDiagCmdErrorsCount, kDiagCommonDescriptorSet)] RWStructuredBuffer<uint> cmd_errors_count;

bool MaxCmdErrorsCountReached() {
    const uint cmd_id = resource_index[0];
    uint previous_errors_count = 0;
    InterlockedAdd(cmd_errors_count[cmd_id], 1, previous_errors_count);
    return previous_errors_count >= kMaxErrorsPerCmd;
}

void GpuavLogError5(uint error_group, uint error_sub_code, uint dword_0, uint dword_1, uint dword_2, uint dword_3, uint dword_4) {
    if (MaxCmdErrorsCountReached()) {
        return;
    }

    uint record_i = 0;
    InterlockedAdd(error_buffer_written_count, 1, record_i);

    const bool errors_buffer_filled = record_i >= error_records_count;
    if (errors_buffer_filled) {
        return;
    }

    error_records[record_i].header.shader_error_encoding =
        (error_group << kErrorGroup_Shift) | (error_sub_code << kErrorSubCode_Shift);
    error_records[record_i].action_id_error_logger_id = (action_index[0] << kActionId_Shift) | resource_index[0];

    error_records[record_i].payload[0] = dword_0;
    error_records[record_i].payload[1] = dword_1;
    error_records[record_i].payload[2] = dword_2;
    error_records[record_i].payload[3] = dword_3;
    error_records[record_i].payload[4] = dword_4;
}

#else

layout(set = kDiagCommonDescriptorSet, binding = kBindingDiagActionIndex, scalar) readonly buffer ActionIndexBuffer {
    uint action_index[];
};

layout(set = kDiagCommonDescriptorSet, binding = kBindingDiagCmdResourceIndex, scalar) readonly buffer ResourceIndexBuffer {
    uint resource_index[];
};

layout(set = kDiagCommonDescriptorSet, binding = kBindingDiagCmdErrorsCount, scalar) buffer CmdErrorsCountBuffer {
    uint cmd_errors_count[];
};

bool MaxCmdErrorsCountReached() {
    const uint cmd_id = resource_index[0];
    const uint cmd_errors_count = atomicAdd(cmd_errors_count[cmd_id], 1);
    return cmd_errors_count >= kMaxErrorsPerCmd;
}

void GpuavLogError5(uint error_group, uint error_sub_code, uint dword_0, uint dword_1, uint dword_2, uint dword_3, uint dword_4) {
    if (MaxCmdErrorsCountReached()) {
        return;
    }

    uint record_i = atomicAdd(error_buffer_written_count, 1);
    const bool errors_buffer_filled = record_i >= error_records_count;
    if (errors_buffer_filled) {
        return;
    }

    error_records[record_i].header.shader_error_encoding =
        (error_group << kErrorGroup_Shift) | (error_sub_code << kErrorSubCode_Shift);
    error_records[record_i].action_id_error_logger_id = (action_index[0] << kActionId_Shift) | resource_index[0];

    error_records[record_i].payload[0] = dword_0;
    error_records[record_i].payload[1] = dword_1;
    error_records[record_i].payload[2] = dword_2;
    error_records[record_i].payload[3] = dword_3;
    error_records[record_i].payload[4] = dword_4;
}

#endif

void GpuavLogError2(uint error_group, uint error_sub_code, uint dword_0, uint dword_1) {
    GpuavLogError5(error_group, error_sub_code, dword_0, dword_1, 0, 0, 0);
}

void GpuavLogError4(uint error_group, uint error_sub_code, uint dword_0, uint dword_1, uint dword_2, uint dword_3) {
    GpuavLogError5(error_group, error_sub_code, dword_0, dword_1, dword_2, dword_3, 0);
}
