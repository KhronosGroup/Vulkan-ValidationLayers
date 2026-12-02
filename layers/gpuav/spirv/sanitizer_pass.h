/* Copyright (c) 2025-2026 LunarG, Inc.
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

#include <stdint.h>
#include "gpuav/shaders/gpuav_error_codes.h"
#include "pass.h"

namespace gpuav {
namespace spirv {

struct Constant;
struct Function;

// Holds OpTypeResult for |x| and |y| operand
struct BoolResultXY {
    uint32_t x = 0;
    uint32_t y = 0;
};

// This pass catches things that are not a dedicated VU, things such as, but not limited to
// - dividing by zero (for an int)
// - overflows
// - undefined casting
// - reaching OpUnreachable
// - etc
class SanitizerPass : public Pass {
  public:
    SanitizerPass(Module& module);
    const char* Name() const final { return "SanitizerPass"; }
    bool Instrument() final;
    void PrintDebugInfo() const final;

  private:
    // This is metadata tied to a single instruction gathered during RequiresInstrumentation() to be used later
    struct InstructionMeta {
        const Type* result_type = nullptr;
        const Instruction* target_instruction = nullptr;

        uint32_t sub_code = shader::kErrorSubCode_Sanitizer_Empty;
        uint32_t glsl_opcode = 0;

        // There are cases where it is easier to just adjust the bad code than if/else wrap it
        bool skip_safe_mode = false;

        // Used to pass along constant values found
        uint32_t constant_value = 0;
        uint32_t element_size = 0;
        // OpCopyMemorySized storage class
        // |Target| in the low 16 bits
        // |Source| in the high 16 bits
        uint32_t storage_classes = 0;
    };

    bool RequiresInstrumentation(const Function& function, const Instruction& inst, InstructionMeta& meta);

    uint32_t DivideByZeroCheck(BasicBlock& block, InstructionIt* inst_it, const InstructionMeta& meta);
    uint32_t PowCheck(BasicBlock& block, InstructionIt* inst_it, const InstructionMeta& meta);
    uint32_t Atan2Check(BasicBlock& block, InstructionIt* inst_it, const InstructionMeta& meta);
    BoolResultXY FminmaxCheck(BasicBlock& block, InstructionIt* inst_it, const InstructionMeta& meta);
    uint32_t GetCoopMatPointerAddress(const Type* pointer_type, uint32_t pointer_id, BasicBlock& block, InstructionIt* inst_it);
    uint32_t GetCoopMatElementIndex(const Instruction* pointer_inst, BasicBlock& block, InstructionIt* inst_it);
    uint32_t CreateFunctionCall(BasicBlock& block, InstructionIt* inst_it, const InstructionMeta& meta);

    uint32_t GetLinkFunctionId(uint32_t sub_code);

    bool IsConstantZero(const Constant& constant) const;

    // Function IDs to link in
    uint32_t link_function_ids_[shader::kErrorSubCode_Sanitizer_Count];

    uint32_t glsl_std450_id_ = 0;  // GLSL.std.450
};

}  // namespace spirv
}  // namespace gpuav