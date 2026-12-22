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

#include "state_tracker/spirv_val.h"

#include <fstream>
#include <vector>
#include <vulkan/utility/vk_struct_helper.hpp>
#include "chassis/validation_object.h"
#include "utils/file_system_utils.h"
#include "utils/hash_util.h"
#include "utils/shader_utils.h"
#include "utils/spirv_tools_utils.h"

#if defined(__linux__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__GNU__)
#include <unistd.h>
#endif

namespace vvl {

void SpirvVal::Init(const BaseDevice& device, const Location& loc) {
    enabled =
        !device.disabled[core_checks] && !device.disabled[shader_validation] && !device.global_settings.debug_disable_spirv_val;
    environment = PickSpirvEnv(device.api_version, IsExtEnabled(device.extensions.vk_khr_spirv_1_4));
    AdjustValidatorOptions(device.extensions, device.enabled_features, device.phys_dev_ext_props, environment, options,
                           &option_hash, command);

    // Allocate shader validation cache
    if (enabled && !device.disabled[shader_validation_caching]) {
        auto tmp_path = GetTempFilePath();
        default_cache_path = tmp_path + "/shader_validation_cache";
#if defined(__linux__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__GNU__)
        default_cache_path += "-" + std::to_string(getuid());
#endif
        default_cache_path += ".bin";

        std::vector<char> validation_cache_data;
        std::ifstream read_file(default_cache_path.c_str(), std::ios::in | std::ios::binary);

        if (read_file) {
            std::copy(std::istreambuf_iterator<char>(read_file), {}, std::back_inserter(validation_cache_data));
            read_file.close();
        } else {
            device.LogInfo("WARNING-cache-file-error", device.device, loc,
                           "Cannot open shader validation cache at %s for reading (it may not exist yet)",
                           default_cache_path.c_str());
        }

        VkValidationCacheCreateInfoEXT create_ci = vku::InitStructHelper();
        create_ci.initialDataSize = validation_cache_data.size();
        create_ci.pInitialData = validation_cache_data.data();
        create_ci.flags = 0;
        default_cache = CastFromHandle<ValidationCache*>(ValidationCache::Create(&create_ci, option_hash));
    }
}

void SpirvVal::Destroy(const BaseDevice& device) {
    if (!default_cache) {
        return;
    }

    size_t validation_cache_size = 0;
    default_cache->Write(&validation_cache_size, nullptr);
    std::vector<char> validation_cache_data(validation_cache_size);
    default_cache->Write(&validation_cache_size, validation_cache_data.data());

    std::ofstream write_file(default_cache_path.c_str(), std::ios::out | std::ios::binary);
    if (write_file) {
        write_file.write(validation_cache_data.data(), validation_cache_size);
        write_file.close();
    } else {
        device.LogInfo("WARNING-cache-write-error", device.device, Location(Func::vkDestroyDevice),
                       "Cannot open shader validation cache at %s for writing", default_cache_path.c_str());
    }

    delete default_cache;
    default_cache = nullptr;
}

bool SpirvVal::Run(const uint32_t* pCode, size_t codeSize, const void* pNext, std::string& out_message) const {
    if (!enabled) {
        return true;
    }

    // If app isn't using a shader validation cache, use the default one
    ValidationCache* cache = default_cache;
    if (const auto* cache_ci = vku::FindStructInPNextChain<VkShaderModuleValidationCacheCreateInfoEXT>(pNext)) {
        if (cache_ci->validationCache) {
            cache = CastFromHandle<ValidationCache*>(cache_ci->validationCache);
        }
    }

    uint32_t hash = 0;
    if (cache) {
        hash = hash_util::Hash32(pCode, codeSize);
        if (cache->Contains(hash)) {
            return true;
        }
    }

    // Use SPIRV-Tools validator to try and catch any issues with the module itself. If specialization constants are present,
    // the default values will be used during validation.
    spv_context ctx = spvContextCreate(environment);
    spv_const_binary_t binary{pCode, codeSize / sizeof(uint32_t)};
    spv_diagnostic diag = nullptr;
    const spv_result_t spv_valid = spvValidateWithOptions(ctx, options, &binary, &diag);
    if (spv_valid != SPV_SUCCESS) {
        out_message = (diag && diag->error) ? diag->error : "(no error text)";
    } else if (cache) {
        // No point to cache anything that is not valid, or it will get suppressed on the next run
        cache->Insert(hash);
    }
    spvDiagnosticDestroy(diag);
    spvContextDestroy(ctx);

    return spv_valid == SPV_SUCCESS || spv_valid == SPV_WARNING;
}

}  // namespace vvl
