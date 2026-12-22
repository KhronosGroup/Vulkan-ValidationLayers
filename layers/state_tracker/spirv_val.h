/* Copyright (c) 2026 The Khronos Group Inc.
 * Copyright (c) 2026 Valve Corporation
 * Copyright (c) 2026 LunarG, Inc.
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

#include <spirv-tools/libspirv.hpp>
#include <cstdint>
#include <string>

class ValidationCache;
struct Location;

namespace vvl {
class BaseDevice;

// Everything needed to run spirv-val (the SPIRV-Tools validator) on the SPIR-V the app gives us
struct SpirvVal {
    // false if shader validation is turned off
    bool enabled = false;

    // The options are set from extensions/features only, so only need to create once.
    // This also is needed for shader caching (You can have the same SPIR-V, but different Vulkan features making it legal/illegal
    // the second time).
    spv_target_env environment = SPV_ENV_UNIVERSAL_1_0;
    spvtools::ValidatorOptions options;
    uint32_t option_hash = 0;
    // Printed with errors so the spirv-val command line can reproduce them
    std::string command;

    // Used if the app doesn't give us a VkValidationCacheEXT, saved to disk between runs
    ValidationCache* default_cache = nullptr;
    std::string default_cache_path;

    void Init(const BaseDevice& device, const Location& loc);
    void Destroy(const BaseDevice& device);

    // Returns false if spirv-val found an error (a warning still returns true). |out_message| is empty if spirv-val passed.
    // |pNext| is only searched for a VkShaderModuleValidationCacheCreateInfoEXT
    bool Run(const uint32_t* pCode, size_t codeSize, const void* pNext, std::string& out_message) const;
};

}  // namespace vvl
