/* Copyright (C) 2026 Advanced Micro Devices, Inc. All rights reserved.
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
#include <vector>
#include "pass.h"

namespace gpuav {
namespace spirv {

// Skeleton pass for validating ray payload/callable payload type compatibility across stages.
class PayloadTypePass : public Pass {
  public:
    PayloadTypePass(Module& module);
    const char* Name() const final { return "PayloadTypePass"; }
    bool Instrument() final;
    void PrintDebugInfo() const final;

  private:
    struct PayloadVariableMeta {
        uint32_t variable_id = 0;
        uint32_t variable_ptr_type_id = 0;
        uint32_t payload_type_id = 0;
        uint32_t wrapped_struct_type_id = 0;
        uint32_t wrapped_ptr_type_id = 0;
        uint32_t expected_tag = 0;
        spv::StorageClass storage_class = spv::StorageClassMax;
    };

    static bool IsPayloadStorageClass(spv::StorageClass storage_class);
    static bool IsOutgoingStorageClass(spv::StorageClass storage_class);
    static bool IsIncomingStorageClass(spv::StorageClass storage_class);

    void CollectPayloadVariables(std::vector<PayloadVariableMeta>& out_payloads);
    uint32_t ComputePayloadTypeTag(const PayloadVariableMeta& payload) const;

    uint32_t EnsureErrorPayloadVariable();
    uint32_t GetIncomingMismatchSubCode(const PayloadVariableMeta& payload) const;

    bool RewriteVariableType(PayloadVariableMeta& payload);
    bool RewritePayloadAccesses(Function& function, const PayloadVariableMeta& payload);
    bool InsertOutgoingTagInit(Function& function, const PayloadVariableMeta& payload);
    bool InsertIncomingTagCheck(Function& function, const PayloadVariableMeta& payload);
};

}  // namespace spirv
}  // namespace gpuav
