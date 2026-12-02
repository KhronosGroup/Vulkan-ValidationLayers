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

#include <spirv/unified1/GLSL.std.450.h>
#include "generated/spirv_grammar_helper.h"
#include "gpuav/core/gpuav.h"
#include "gpuav/resources/gpuav_state_trackers.h"
#include "gpuav/shaders/gpuav_error_codes.h"
#include "gpuav/shaders/gpuav_error_header.h"

namespace gpuav {

static std::string GetSpirvSpecLink(const spv::Op opcode) {
    // Currently the Working Group decided to not provide "real" VUIDs as it would become duplicating the SPIR-V spec
    // So these are not "UNASSIGNED", but instead are "SPIRV" VUs because we can point to the instruction in the SPIR-V spec
    // (https://gitlab.khronos.org/vulkan/vulkan/-/merge_requests/7853)
    return "\nSee more at https://registry.khronos.org/SPIR-V/specs/unified1/SPIRV.html#" + std::string(spv::OpToString(opcode));
}

// matches MinStorageAccessBytes in sanitizer_pass.cpp (which is also ugly due the state of the spec)
static const char* BitAccessCapability(spv::StorageClass storage_class, bool is_8bit) {
    switch (storage_class) {
        case spv::StorageClassUniform:
            return is_8bit ? "UniformAndStorageBuffer8BitAccess" : "UniformAndStorageBuffer16BitAccess";
        case spv::StorageClassStorageBuffer:
            return is_8bit ? "StorageBuffer8BitAccess" : "StorageBuffer16BitAccess";
        case spv::StorageClassPushConstant:
            return is_8bit ? "StoragePushConstant8" : "StoragePushConstant16";
        case spv::StorageClassInput:
        case spv::StorageClassOutput:
            return is_8bit ? "Int8" : "StorageInputOutput16";
        case spv::StorageClassWorkgroup:
            return is_8bit ? "WorkgroupMemoryExplicitLayout8BitAccessKHR" : "WorkgroupMemoryExplicitLayout16BitAccessKHR";
        default:
            return is_8bit ? "Int8" : "Int16";
    }
}

static std::string BitAccessCapabilities(spv::StorageClass target_sc, spv::StorageClass source_sc, bool is_8bit) {
    std::string capabilities = BitAccessCapability(target_sc, is_8bit);
    const char* source_capability = BitAccessCapability(source_sc, is_8bit);
    if (capabilities != source_capability) {
        capabilities += std::string(" and ") + source_capability;
    }
    return capabilities;
}

void RegisterSanitizer(Validator& gpuav, CommandBufferSubState& cb) {
    if (!gpuav.gpuav_settings.shader_instrumentation.sanitizer) {
        return;
    }

    cb.on_instrumentation_error_logger_register_functions.emplace_back([](Validator& gpuav, CommandBufferSubState& cb,
                                                                          const LastBound& last_bound) {
        CommandBufferSubState::InstrumentationErrorLogger inst_error_logger =
            [](Validator& gpuav, const Location& loc, const uint32_t* error_record, const InstrumentedShader*,
               InstrumentationError& out_error) {
                using namespace shader;
                bool error_found = false;
                if (GetErrorGroup(error_record) != kErrorGroup_InstSanitizer) {
                    return error_found;
                }
                error_found = true;

                std::ostringstream strm;

                const uint32_t error_sub_code = GetSubError(error_record);
                switch (error_sub_code) {
                    case kErrorSubCode_Sanitizer_DivideZero: {
                        const spv::Op opcode = static_cast<spv::Op>(error_record[kInst_LogError_ParameterOffset_0]);
                        const uint32_t vector_size = error_record[kInst_LogError_ParameterOffset_1];
                        const bool is_float = opcode == spv::OpFMod || opcode == spv::OpFRem;
                        strm << (is_float ? "Float" : "Integer") << " divide by zero. Operand 2 of " << spv::OpToString(opcode)
                             << " is ";
                        if (vector_size == 0) {
                            strm << "zero.";
                        } else {
                            strm << "a " << vector_size << "-wide vector which contains a zero value.";
                        }
                        if (is_float) {
                            strm << " The result value is undefined.";
                        }
                        strm << GetSpirvSpecLink(opcode);
                        out_error.vuid = "SPIRV-Sanitizer-Divide-By-Zero";
                    } break;
                    case kErrorSubCode_Sanitizer_ImageGather: {
                        const uint32_t component_value = error_record[kInst_LogError_ParameterOffset_0];
                        const int32_t signed_value = (int32_t)component_value;
                        strm << "OpImageGather has a component value of ";
                        if (signed_value > 0) {
                            strm << component_value;
                        } else {
                            strm << signed_value;
                        }
                        strm << ", but it must be 0, 1, 2, or 3" << GetSpirvSpecLink(spv::OpImageGather);
                        out_error.vuid = "SPIRV-Sanitizer-Image-Gather";
                    } break;
                    case kErrorSubCode_Sanitizer_Pow: {
                        // Pow is only valid with a scalar/vector of 16/32-bit float
                        const uint32_t vector_size = error_record[kInst_LogError_ParameterOffset_0];
                        // Should use std::bit_cast but requires c++20
                        const float x_value = *(float*)(error_record + kInst_LogError_ParameterOffset_1);
                        const float y_value = *(float*)(error_record + kInst_LogError_ParameterOffset_2);
                        strm << "Pow (from GLSL.std.450) has an undefined result because x < 0, or x == 0 and y <= 0. ";
                        if (vector_size > 0) {
                            // Would need a new way to print more than 2 bytes out to get this to work
                            strm << "Using a vector of size " << vector_size
                                 << "; currently only scalar values can be printed in error messages.";
                        } else {
                            strm << "X == " << x_value << ", Y == " << y_value;
                        }
                        out_error.vuid = "SPIRV-Sanitizer-Pow";
                    } break;
                    case kErrorSubCode_Sanitizer_Atan2: {
                        // Atan is only valid with a scalar/vector of 16/32-bit float
                        strm << "Atan2 (from GLSL.std.450) has an undefined result because both the y and x operands are zero.";
                        out_error.vuid = "SPIRV-Sanitizer-Atan2";
                    } break;
                    case kErrorSubCode_Sanitizer_Fminmax: {
                        // simple encoding done in inst_sanitizer_fminman (sanitizer.comp)
                        const uint32_t invalid_encode = error_record[kInst_LogError_ParameterOffset_0];
                        const bool x_is_invalid = (invalid_encode & 0x1) != 0;
                        const bool y_is_invalid = (invalid_encode & 0x2) != 0;
                        const uint32_t vector_size = error_record[kInst_LogError_ParameterOffset_1];
                        const uint32_t glsl_opcode = error_record[kInst_LogError_ParameterOffset_2];
                        strm << (glsl_opcode == GLSLstd450FMin ? "FMin" : "FMax")
                             << " (from GLSL.std.450) has an undefined result because ";
                        if (x_is_invalid && y_is_invalid) {
                            strm << "both the x and y operands are NaN.";
                        } else if (x_is_invalid) {
                            strm << "the x operand is NaN.";
                        } else {
                            strm << "the y operand is NaN.";
                        }
                        if (vector_size > 0) {
                            strm << " Using a vector of size " << vector_size
                                 << "; currently only scalar values can be printed in error messages.";
                        }
                        out_error.vuid = "SPIRV-Sanitizer-Fminmax";
                    } break;
                    case kErrorSubCode_Sanitizer_CoopMatAlignment: {
                        const spv::Op opcode = static_cast<spv::Op>(error_record[kInst_LogError_ParameterOffset_0]);
                        const uint32_t required_alignment = error_record[kInst_LogError_ParameterOffset_1];
                        const uint32_t misaligned_flags = error_record[kInst_LogError_ParameterOffset_2];
                        const bool stride_misaligned = (misaligned_flags & 0x1) != 0;
                        const bool pointer_misaligned = (misaligned_flags & 0x2) != 0;
                        strm << spv::OpToString(opcode) << " has a ";
                        if (stride_misaligned && pointer_misaligned) {
                            strm << "Pointer and Stride operand that are";
                        } else if (pointer_misaligned) {
                            strm << "Pointer operand that is";
                        } else {
                            strm << "Stride operand that is";
                        }
                        strm << " not aligned to the required " << required_alignment
                             << " byte alignment (the lesser of 16 bytes and the natural alignment of a row or column of the "
                                "matrix).";
                        out_error.vuid = "VUID-RuntimeSpirv-OpCooperativeMatrixLoadKHR-08986";
                    } break;
                    case kErrorSubCode_Sanitizer_CopyMemorySizedSize: {
                        const uint32_t size = error_record[kInst_LogError_ParameterOffset_0];
                        const uint32_t required_multiple = error_record[kInst_LogError_ParameterOffset_1];
                        const uint32_t storage_classes = error_record[kInst_LogError_ParameterOffset_2];
                        const auto target_sc = static_cast<spv::StorageClass>(storage_classes & 0xFFFF);
                        const auto source_sc = static_cast<spv::StorageClass>(storage_classes >> 16);
                        strm << "OpCopyMemorySized has a Size operand of " << size << ", but it must be a multiple of "
                             << required_multiple;
                        if (target_sc == source_sc) {
                            strm << " (Target and Source are both " << spv::StorageClassToString(target_sc) << ")";
                        } else {
                            strm << " (Target is " << spv::StorageClassToString(target_sc) << ", Source is "
                                 << spv::StorageClassToString(source_sc) << ")";
                        }
                        // A multiple of 2 means 16-bit access is already allowed, so only 8-bit is missing
                        if (required_multiple == 4) {
                            strm << "\nHint: Size can be a multiple of 2 if the shader declares "
                                 << BitAccessCapabilities(target_sc, source_sc, false) << ", or any value with "
                                 << BitAccessCapabilities(target_sc, source_sc, true);
                        } else {
                            strm << "\nHint: Size can be any value if the shader declares "
                                 << BitAccessCapabilities(target_sc, source_sc, true);
                        }
                        out_error.vuid = "VUID-RuntimeSpirv-Size-11165";
                    } break;
                    default:
                        error_found = false;
                        break;
                }
                out_error.message += strm.str();
                return error_found;
            };

        return inst_error_logger;
    });
}

}  // namespace gpuav
