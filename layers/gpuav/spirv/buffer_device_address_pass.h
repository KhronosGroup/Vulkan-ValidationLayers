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
#pragma once

#include <stdint.h>
#include "containers/limits.h"
#include "pass.h"
#include <vector>

namespace gpuav {
namespace spirv {
struct AccessPath;

// Create a pass to instrument physical buffer address checking
// This pass instruments all physical buffer address references to check that
// all referenced bytes fall in a valid buffer.
class BufferDeviceAddressPass : public Pass {
  public:
    BufferDeviceAddressPass(Module& module);
    const char* Name() const final { return "BufferDeviceAddressPass"; }
    bool Instrument() final;
    void PrintDebugInfo() const final;

  private:
    // This is metadata tied to a single instruction gathered during RequiresInstrumentation() to be used later
    struct InstructionMeta {
        const Instruction* target_instruction = nullptr;

        const AccessPath* access_path;

        uint32_t access_size = 0;
        bool type_is_struct = false;
    };

    bool RequiresInstrumentation(const Function& function, const Instruction& inst, InstructionMeta& meta);
    uint32_t CreateFunctionCall(BasicBlock& block, InstructionIt* inst_it, const InstructionMeta& meta);

    // Function IDs to link in
    uint32_t function_range_id_ = 0;
    uint32_t function_align_id_ = 0;

    uint32_t range_checks_count_ = 0;

    // Unsafe mode only, the state of the block being instrumented, found in FindMergedRanges()
    // Accesses through the same pointer can share one BDA range check (example https://godbolt.org/z/v6boos6Yr)
    void FindMergedRanges(const Function& function, const BasicBlock& block);
    uint32_t GetPointerKey(const Function& function, uint32_t pointer_id);
    void TrackFunctionVariable(const Function& function, const Instruction& inst);
    struct BlockMerge {
        // <Instruction position, size of its merged range check>
        // size is zero if the range check of another access covers it
        vvl::unordered_map<uint32_t, uint32_t> range_sizes;
        std::vector<const Instruction*> push_constant_loads;
        // <pointer (or an OpLoad of one), key of the value it holds>
        vvl::unordered_map<uint32_t, uint32_t> pointer_keys;
        // Instruction position of the accesses where the alignment check of another access covers it
        vvl::unordered_set<uint32_t> aligned_by_other;
    };
    BlockMerge block_merge_;
};

}  // namespace spirv
}  // namespace gpuav