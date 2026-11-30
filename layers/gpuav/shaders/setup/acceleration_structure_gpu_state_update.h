// Copyright (c) 2024-2026 The Khronos Group Inc.
// Copyright (c) 2024-2026 Valve Corporation
// Copyright (c) 2024-2026 LunarG, Inc.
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

#ifndef ACCELERATION_STRUCTURE_GPU_STATE_UPDATE_H
#define ACCELERATION_STRUCTURE_GPU_STATE_UPDATE_H

#include "gpuav/shaders/gpuav_shader_struct_definition.h"

SHADER_STRUCT_DECLARATIONS_BEG()

SHADER_STRUCT_POINTER_BEG(AccelerationStructureGpuState)
uint encoded;
SHADER_STRUCT_POINTER_END()

// Bits layout for AccelerationStructureGpuStateUpdateShaderPushData::encoded
// [0]   built or not (1 if built)
// [1]   build mode (VkBuildAccelerationStructureModeKHR)
// [2:3] AS type (VkAccelerationStructureTypeKHR)
const uint kAsGpuStateBuiltShift = 0;
const uint kAsGpuStateBuiltMask = 0x1;

const uint kBuildModeShift = 1;
const uint kBuildModeMask = 0x1;

const uint kAsTypeShift = 2;
const uint kAsTypeMask = 0x3 << kAsTypeShift;

struct AccelerationStructureGpuStateUpdateShaderPushData {
    GPU_POINTER(AccelerationStructureGpuState, dst_gpu_state_ptr);
    GPU_POINTER(AccelerationStructureGpuState, src_gpu_state_ptr);
    uint encoded;
};

SHADER_STRUCT_DECLARATIONS_END()

#endif
