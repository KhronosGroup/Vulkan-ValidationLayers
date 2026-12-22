/* Copyright (c) 2015-2026 The Khronos Group Inc.
 * Copyright (c) 2015-2026 Valve Corporation
 * Copyright (c) 2015-2026 LunarG, Inc.
 * Copyright (C) 2015-2025 Google Inc.
 * Modifications Copyright (C) 2020-2022,2025-2026 Advanced Micro Devices, Inc. All rights reserved.
 * Modifications Copyright (C) 2022 RasterGrid Kft.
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

#include <vulkan/vk_enum_string_helper.h>
#include <vulkan/vulkan_core.h>
#include "core_validation.h"
#include "chassis/chassis_modification_state.h"
#include "state_tracker/pipeline_state.h"

static std::string string_ShaderIndex(uint32_t index) {
    return (index == VK_SHADER_UNUSED_KHR) ? "VK_SHADER_UNUSED_KHR" : std::to_string(index);
}

bool CoreChecks::GroupHasValidIndex(const vvl::Pipeline& pipeline, uint32_t group, uint32_t stage) const {
    if (group == VK_SHADER_UNUSED_KHR) {
        return true;
    }

    const auto num_stages = static_cast<uint32_t>(pipeline.shader_stages_ci.size());
    if (group < num_stages) {
        return (pipeline.shader_stages_ci[group].stage & stage) != 0;
    }
    group -= num_stages;

    // Search libraries
    if (pipeline.ray_tracing_library_ci) {
        for (uint32_t i = 0; i < pipeline.ray_tracing_library_ci->libraryCount; ++i) {
            auto library_pipeline = Get<vvl::Pipeline>(pipeline.ray_tracing_library_ci->pLibraries[i]);
            if (!library_pipeline) {
                continue;
            }
            const uint32_t stage_count = static_cast<uint32_t>(library_pipeline->shader_stages_ci.size());
            if (group < stage_count) {
                return (library_pipeline->shader_stages_ci[group].stage & stage) != 0;
            }
            group -= stage_count;
        }
    }

    // group index too large
    return false;
}

bool CoreChecks::ValidateRayTracingPipeline(const vvl::Pipeline& pipeline,
                                            const vku::safe_VkRayTracingPipelineCreateInfoCommon& create_info,
                                            const Location& create_info_loc) const {
    bool skip = false;
    const auto* groups = create_info.ptr()->pGroups;
    const VkPipelineCreateFlags2 create_flags = pipeline.create_flags;

    for (uint32_t i = 0; i < pipeline.stage_states.size(); i++) {
        skip |= ValidateShaderStage(pipeline.stage_states[i], &pipeline, create_info_loc.dot(Field::pStages, i));
    }

    if (const auto* pipeline_robustness_info = vku::FindStructInPNextChain<VkPipelineRobustnessCreateInfo>(create_info.pNext)) {
        skip |= ValidatePipelineRobustnessCreateInfo(*pipeline_robustness_info, create_info_loc);
    }

    if ((create_flags & VK_PIPELINE_CREATE_LIBRARY_BIT_KHR) == 0) {
        const uint32_t raygen_stages_count = CalcShaderStageCount(pipeline, VK_SHADER_STAGE_RAYGEN_BIT_KHR);
        if (raygen_stages_count == 0) {
            skip |= LogError("VUID-VkRayTracingPipelineCreateInfoKHR-stage-03425", device, create_info_loc.dot(Field::pStages),
                             "has no element with a stage of VK_SHADER_STAGE_RAYGEN_BIT_KHR.");
        }
    }
    if ((create_flags & VK_PIPELINE_CREATE_RAY_TRACING_SKIP_TRIANGLES_BIT_KHR) != 0 &&
        (create_flags & VK_PIPELINE_CREATE_RAY_TRACING_SKIP_AABBS_BIT_KHR) != 0) {
        skip |=
            LogError("VUID-VkRayTracingPipelineCreateInfoKHR-flags-06546", device, pipeline.GetCreateFlagsLoc(create_info_loc),
                     "is %s (contains both SKIP_TRIANGLES and SKIP_AABBS).", string_VkPipelineCreateFlags2(create_flags).c_str());
    }

    for (uint32_t group_index = 0; group_index < create_info.groupCount; group_index++) {
        const auto& group = groups[group_index];
        const Location& group_loc = create_info_loc.dot(Field::pGroups, group_index);

        if (group.type == VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR) {
            if (group.generalShader == VK_SHADER_UNUSED_KHR ||
                !GroupHasValidIndex(
                    pipeline, group.generalShader,
                    VK_SHADER_STAGE_RAYGEN_BIT_KHR | VK_SHADER_STAGE_MISS_BIT_KHR | VK_SHADER_STAGE_CALLABLE_BIT_KHR)) {
                skip |=
                    LogError("VUID-VkRayTracingShaderGroupCreateInfoKHR-type-03474", device, group_loc.dot(Field::generalShader),
                             "is %s, but type is VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR which requires it to be a "
                             "valid index to a VK_SHADER_STAGE_RAYGEN_BIT_KHR, VK_SHADER_STAGE_MISS_BIT_KHR, or "
                             "VK_SHADER_STAGE_CALLABLE_BIT_KHR shader.",
                             string_ShaderIndex(group.generalShader).c_str());
            }
            if (group.anyHitShader != VK_SHADER_UNUSED_KHR || group.closestHitShader != VK_SHADER_UNUSED_KHR ||
                group.intersectionShader != VK_SHADER_UNUSED_KHR) {
                skip |= LogError("VUID-VkRayTracingShaderGroupCreateInfoKHR-type-03475", device, group_loc,
                                 "has a type of VK_RAY_TRACING_SHADER_GROUP_TYPE_GENERAL_KHR, but anyHitShader is %s, "
                                 "closestHitShader is %s, and intersectionShader is %s (all three must be VK_SHADER_UNUSED_KHR).",
                                 string_ShaderIndex(group.anyHitShader).c_str(), string_ShaderIndex(group.closestHitShader).c_str(),
                                 string_ShaderIndex(group.intersectionShader).c_str());
            }
        } else if (group.type == VK_RAY_TRACING_SHADER_GROUP_TYPE_PROCEDURAL_HIT_GROUP_KHR) {
            if (group.intersectionShader == VK_SHADER_UNUSED_KHR ||
                !GroupHasValidIndex(pipeline, group.intersectionShader, VK_SHADER_STAGE_INTERSECTION_BIT_KHR)) {
                skip |= LogError("VUID-VkRayTracingShaderGroupCreateInfoKHR-type-03476", device,
                                 group_loc.dot(Field::intersectionShader),
                                 "is %s, but type is VK_RAY_TRACING_SHADER_GROUP_TYPE_PROCEDURAL_HIT_GROUP_KHR which requires "
                                 "it to be a valid index to a VK_SHADER_STAGE_INTERSECTION_BIT_KHR shader.",
                                 string_ShaderIndex(group.intersectionShader).c_str());
            }
        } else if (group.type == VK_RAY_TRACING_SHADER_GROUP_TYPE_TRIANGLES_HIT_GROUP_KHR) {
            if (group.intersectionShader != VK_SHADER_UNUSED_KHR) {
                skip |= LogError("VUID-VkRayTracingShaderGroupCreateInfoKHR-type-03477", device,
                                 group_loc.dot(Field::intersectionShader),
                                 "is %s, but type is VK_RAY_TRACING_SHADER_GROUP_TYPE_TRIANGLES_HIT_GROUP_KHR which requires "
                                 "it to be VK_SHADER_UNUSED_KHR.",
                                 string_ShaderIndex(group.intersectionShader).c_str());
            }
        }

        if (group.type == VK_RAY_TRACING_SHADER_GROUP_TYPE_PROCEDURAL_HIT_GROUP_KHR ||
            group.type == VK_RAY_TRACING_SHADER_GROUP_TYPE_TRIANGLES_HIT_GROUP_KHR) {
            if (!GroupHasValidIndex(pipeline, group.anyHitShader, VK_SHADER_STAGE_ANY_HIT_BIT_KHR)) {
                skip |= LogError("VUID-VkRayTracingShaderGroupCreateInfoKHR-anyHitShader-03479", device,
                                 group_loc.dot(Field::anyHitShader),
                                 "is %s, but type is %s which requires it to be either VK_SHADER_UNUSED_KHR or a valid index "
                                 "to a VK_SHADER_STAGE_ANY_HIT_BIT_KHR shader.",
                                 string_ShaderIndex(group.anyHitShader).c_str(), string_VkRayTracingShaderGroupTypeKHR(group.type));
            }
            if (!GroupHasValidIndex(pipeline, group.closestHitShader, VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR)) {
                skip |=
                    LogError("VUID-VkRayTracingShaderGroupCreateInfoKHR-closestHitShader-03478", device,
                             group_loc.dot(Field::closestHitShader),
                             "is %s, but type is %s which requires it to be either VK_SHADER_UNUSED_KHR or a valid index "
                             "to a VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR shader.",
                             string_ShaderIndex(group.closestHitShader).c_str(), string_VkRayTracingShaderGroupTypeKHR(group.type));
            }
        }
    }
    if (const auto* cluster_accel_info =
            vku::FindStructInPNextChain<VkRayTracingPipelineClusterAccelerationStructureCreateInfoNV>(create_info.pNext)) {
        const Location cluster_loc = create_info_loc.pNext(Struct::VkRayTracingPipelineClusterAccelerationStructureCreateInfoNV);

        if (cluster_accel_info->allowClusterAccelerationStructure == VK_TRUE) {
            if (!enabled_features.clusterAccelerationStructure) {
                skip |=
                    LogError("VUID-VkRayTracingPipelineClusterAccelerationStructureCreateInfoNV-clusterAccelerationStructure-10576",
                             device, cluster_loc.dot(Field::allowClusterAccelerationStructure),
                             "is VK_TRUE, the clusterAccelerationStructure feature was not enabled.");
            }
        }
    }

    auto pipeline_layout = pipeline.PipelineLayoutState();
    if (pipeline_layout && (pipeline_layout->create_flags & VK_PIPELINE_LAYOUT_CREATE_INDEPENDENT_SETS_BIT_EXT)) {
        skip |= LogError(
            "VUID-VkRayTracingPipelineCreateInfoKHR-layout-12402", pipeline_layout->Handle(), create_info_loc.dot(Field::layout),
            "was created with VK_PIPELINE_LAYOUT_CREATE_INDEPENDENT_SETS_BIT_EXT (which is only designed for graphics pipeline "
            "libraries).");
    }
    return skip;
}

bool CoreChecks::PreCallValidateCreateRayTracingPipelinesKHR(VkDevice device, VkDeferredOperationKHR deferredOperation,
                                                             VkPipelineCache pipelineCache, uint32_t count,
                                                             const VkRayTracingPipelineCreateInfoKHR* pCreateInfos,
                                                             const VkAllocationCallbacks* pAllocator, VkPipeline* pPipelines,
                                                             const ErrorObject& error_obj, PipelineStates& pipeline_states,
                                                             chassis::CreateRayTracingPipelinesKHR& chassis_state) const {
    bool skip = false;

    skip |= ValidateDeviceQueueSupport(error_obj.location);
    skip |= ValidateDeferredOperation(device, deferredOperation, error_obj.location.dot(Field::deferredOperation),
                                      "VUID-vkCreateRayTracingPipelinesKHR-deferredOperation-03678");

    for (uint32_t i = 0; i < count; i++) {
        const vvl::Pipeline* pipeline = pipeline_states[i].get();
        ASSERT_AND_CONTINUE(pipeline);

        const Location create_info_loc = error_obj.location.dot(Field::pCreateInfos, i);
        const auto& create_info = pipeline->RayTracingCreateInfo();
        if (pipeline->create_flags & VK_PIPELINE_CREATE_DERIVATIVE_BIT) {
            std::shared_ptr<const vvl::Pipeline> base_pipeline;
            const auto bpi = create_info.basePipelineIndex;
            const auto bph = create_info.basePipelineHandle;
            if (bpi != -1) {
                base_pipeline = pipeline_states[bpi];
            } else if (bph != VK_NULL_HANDLE) {
                base_pipeline = Get<vvl::Pipeline>(bph);
            }
            if (!base_pipeline || !(base_pipeline->create_flags & VK_PIPELINE_CREATE_ALLOW_DERIVATIVES_BIT)) {
                skip |= LogError(
                    "VUID-vkCreateRayTracingPipelinesKHR-flags-03416", device, create_info_loc,
                    "If the flags member of any element of pCreateInfos contains the "
                    "VK_PIPELINE_CREATE_DERIVATIVE_BIT flag, "
                    "the base pipeline must have been created with the VK_PIPELINE_CREATE_ALLOW_DERIVATIVES_BIT flag set.");
            }
        }

        skip |= ValidateRayTracingPipeline(*pipeline, create_info, create_info_loc);
        uint32_t stage_index = 0;
        for (const auto& stage_ci : pipeline->shader_stages_ci) {
            skip |= ValidatePipelineShaderStage(*pipeline, stage_ci, pCreateInfos[i].pNext,
                                                create_info_loc.dot(Field::pStages, stage_index++));
        }

        const std::vector<spirv::StatelessData>& stateless_data = chassis_state.stateless_data[i];
        for (uint32_t stage = 0; stage < stateless_data.size(); stage++) {
            if (stateless_data[stage].pipeline_pnext_module) {
                skip |= ValidateSpirvValMessage(
                    *stateless_data[stage].pipeline_pnext_module,
                    create_info_loc.dot(Field::pStages, stage).pNext(Struct::VkShaderModuleCreateInfo, Field::pCode));
                skip |= stateless_spirv_validator.Validate(
                    *stateless_data[stage].pipeline_pnext_module, stateless_data[stage],
                    create_info_loc.dot(Field::pStages, stage).pNext(Struct::VkShaderModuleCreateInfo, Field::pCode));
            }
        }

        if (!pipeline->descriptor_heap_embedded_sampler_hashes.empty()) {
            skip |= ValidateEmbeddedSamplersCount(pipeline->descriptor_heap_embedded_sampler_hashes, create_info_loc);
        }
        if (create_info.maxPipelineRayRecursionDepth > phys_dev_ext_props.ray_tracing_props_khr.maxRayRecursionDepth) {
            skip |=
                LogError("VUID-VkRayTracingPipelineCreateInfoKHR-maxPipelineRayRecursionDepth-03589", device,
                         create_info_loc.dot(Field::maxPipelineRayRecursionDepth),
                         "(%" PRIu32
                         ") must be less than or equal to "
                         "maxRayRecursionDepth (%" PRIu32 ").",
                         create_info.maxPipelineRayRecursionDepth, phys_dev_ext_props.ray_tracing_props_khr.maxRayRecursionDepth);
        }

        if (create_info.pLibraryInfo) {
            skip |=
                ValidateRayTracingPipelineLibrary(*pipeline, pCreateInfos[i], *create_info.pLibraryInfo->ptr(), create_info_loc);
        }
    }

    return skip;
}

bool CoreChecks::ValidateRayTracingPipelineLibrary(const vvl::Pipeline& pipeline,
                                                   const VkRayTracingPipelineCreateInfoKHR& pipeline_create_info,
                                                   const VkPipelineLibraryCreateInfoKHR& library_create_info,
                                                   const Location& create_info_loc) const {
    bool skip = false;

    constexpr std::array<std::pair<const char*, VkPipelineCreateFlags>, 7> vuid_map = {{
        {"VUID-VkRayTracingPipelineCreateInfoKHR-flags-04718", VK_PIPELINE_CREATE_RAY_TRACING_SKIP_AABBS_BIT_KHR},
        {"VUID-VkRayTracingPipelineCreateInfoKHR-flags-04719", VK_PIPELINE_CREATE_RAY_TRACING_SKIP_TRIANGLES_BIT_KHR},
        {"VUID-VkRayTracingPipelineCreateInfoKHR-flags-04720", VK_PIPELINE_CREATE_RAY_TRACING_NO_NULL_ANY_HIT_SHADERS_BIT_KHR},
        {"VUID-VkRayTracingPipelineCreateInfoKHR-flags-04721", VK_PIPELINE_CREATE_RAY_TRACING_NO_NULL_CLOSEST_HIT_SHADERS_BIT_KHR},
        {"VUID-VkRayTracingPipelineCreateInfoKHR-flags-04722", VK_PIPELINE_CREATE_RAY_TRACING_NO_NULL_INTERSECTION_SHADERS_BIT_KHR},
        {"VUID-VkRayTracingPipelineCreateInfoKHR-flags-04723", VK_PIPELINE_CREATE_RAY_TRACING_NO_NULL_MISS_SHADERS_BIT_KHR},
        {"VUID-VkRayTracingPipelineCreateInfoKHR-pLibraries-11598", VK_PIPELINE_CREATE_RAY_TRACING_OPACITY_MICROMAP_BIT_KHR},
    }};

    // Use "pipeline" to refer to the pipeline be created
    const VkPipelineCreateFlags2 pipeline_create_flags = pipeline.create_flags;
    const Location flags_loc = pipeline.GetCreateFlagsLoc(create_info_loc);
    const Location library_info_loc = create_info_loc.dot(Field::pLibraryInfo);

    for (uint32_t i = 0; i < library_create_info.libraryCount; i++) {
        const Location library_loc = library_info_loc.dot(Field::pLibraries, i);
        const auto lib = Get<vvl::Pipeline>(library_create_info.pLibraries[i]);
        if (!lib) {
            continue;
        }

        if (lib->pipeline_type != VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR) {
            skip |=
                LogError("VUID-VkPipelineLibraryCreateInfoKHR-pLibraries-03381", lib->Handle(), library_loc,
                         "is a %s pipeline, not a ray tracing pipeline library.", string_VkPipelineBindPoint(lib->pipeline_type));
            continue;
        } else if ((lib->create_flags & VK_PIPELINE_CREATE_LIBRARY_BIT_KHR) == 0) {
            skip |= LogError("VUID-VkPipelineLibraryCreateInfoKHR-pLibraries-03381", lib->Handle(), library_loc,
                             "was created with %s.", string_VkPipelineCreateFlags2(lib->create_flags).c_str());
        }
        if (lib->uses_shader_module_id && !(pipeline_create_flags & VK_PIPELINE_CREATE_2_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT)) {
            skip |= LogError("VUID-VkPipelineLibraryCreateInfoKHR-pLibraries-06855", lib->Handle(), library_loc,
                             "was created with a VkPipelineShaderStageModuleIdentifierCreateInfoEXT stage (identifierSize is not "
                             "zero), but %s is %s",
                             flags_loc.Fields().c_str(), string_VkPipelineCreateFlags2(pipeline_create_flags).c_str());
        }
        for (const auto& [vuid, flag] : vuid_map) {
            if (pipeline_create_flags & flag) {
                if ((lib->create_flags & flag) == 0) {
                    skip |= LogError(vuid, lib->Handle(), library_loc, "was created with %s, which is missing %s (%s is %s).",
                                     string_VkPipelineCreateFlags2(lib->create_flags).c_str(),
                                     string_VkPipelineCreateFlags2(flag).c_str(), flags_loc.Fields().c_str(),
                                     string_VkPipelineCreateFlags2(pipeline_create_flags).c_str());
                }
            }
        }

        if (pipeline_create_info.layout != VK_NULL_HANDLE) {
            auto pipeline_layout = pipeline.PipelineLayoutState();
            auto lib_pipeline_layout = lib->PipelineLayoutState();
            if (pipeline_layout && lib_pipeline_layout) {
                std::string err_msg;
                if (!VerifyPipelineLayoutCompatibility(*pipeline_layout, *lib_pipeline_layout, err_msg)) {
                    const LogObjectList objlist(lib->Handle(), lib_pipeline_layout->Handle(), pipeline_layout->Handle());
                    skip |= LogError("VUID-VkRayTracingPipelineCreateInfoKHR-pLibraryInfo-03592", objlist, library_loc,
                                     "has a pipeline layout (%s) incompatible with %s (%s).\n%s",
                                     FormatHandle(lib_pipeline_layout->VkHandle()).c_str(),
                                     create_info_loc.dot(Field::layout).Fields().c_str(),
                                     FormatHandle(pipeline_layout->VkHandle()).c_str(), err_msg.c_str());
                }
            }
        }

        if (pipeline.descriptor_heap_mode != lib->descriptor_heap_mode) {
            if (pipeline.descriptor_heap_mode) {
                skip |= LogError("VUID-VkRayTracingPipelineCreateInfoKHR-flags-11275", lib->Handle(), library_loc,
                                 "was created with %s, which is missing "
                                 "VK_PIPELINE_CREATE_2_DESCRIPTOR_HEAP_BIT_EXT included in %s (%s).",
                                 string_VkPipelineCreateFlags2(lib->create_flags).c_str(), flags_loc.Fields().c_str(),
                                 string_VkPipelineCreateFlags2(pipeline.create_flags).c_str());
            } else {
                skip |= LogError("VUID-VkRayTracingPipelineCreateInfoKHR-flags-11276", lib->Handle(), library_loc,
                                 "was created with %s, but VK_PIPELINE_CREATE_2_DESCRIPTOR_HEAP_BIT_EXT is not included in "
                                 "%s (%s).",
                                 string_VkPipelineCreateFlags2(lib->create_flags).c_str(), flags_loc.Fields().c_str(),
                                 string_VkPipelineCreateFlags2(pipeline.create_flags).c_str());
            }
        }

        if (pipeline.descriptor_buffer_mode != lib->descriptor_buffer_mode) {
            if (pipeline.descriptor_buffer_mode) {
                skip |= LogError("VUID-VkRayTracingPipelineCreateInfoKHR-flags-12361", lib->Handle(), library_loc,
                                 "was created with %s, which is missing "
                                 "VK_PIPELINE_CREATE_DESCRIPTOR_BUFFER_BIT_EXT included in %s (%s).",
                                 string_VkPipelineCreateFlags2(lib->create_flags).c_str(), flags_loc.Fields().c_str(),
                                 string_VkPipelineCreateFlags2(pipeline.create_flags).c_str());
            } else {
                skip |=
                    LogError("VUID-VkRayTracingPipelineCreateInfoKHR-flags-12362", lib->Handle(), library_loc,
                             "was created with %s, but VK_PIPELINE_CREATE_DESCRIPTOR_BUFFER_BIT_EXT is not included in %s (%s).",
                             string_VkPipelineCreateFlags2(lib->create_flags).c_str(), flags_loc.Fields().c_str(),
                             string_VkPipelineCreateFlags2(pipeline.create_flags).c_str());
            }
        }

        const auto& lib_create_info = lib->RayTracingCreateInfo();
        if (lib_create_info.maxPipelineRayRecursionDepth != pipeline_create_info.maxPipelineRayRecursionDepth) {
            skip |= LogError("VUID-VkRayTracingPipelineCreateInfoKHR-pLibraries-03591", lib->Handle(), library_loc,
                             "was created with maxPipelineRayRecursionDepth (%" PRIu32 ") which is not equal to %s (%" PRIu32 ").",
                             lib_create_info.maxPipelineRayRecursionDepth,
                             create_info_loc.dot(Field::maxPipelineRayRecursionDepth).Fields().c_str(),
                             pipeline_create_info.maxPipelineRayRecursionDepth);
        }
        if (lib_create_info.pLibraryInterface && pipeline_create_info.pLibraryInterface) {
            const auto& pipeline_interface = *pipeline_create_info.pLibraryInterface;
            const auto& lib_interface = *lib_create_info.pLibraryInterface;

            if (lib_interface.maxPipelineRayHitAttributeSize != pipeline_interface.maxPipelineRayHitAttributeSize ||
                lib_interface.maxPipelineRayPayloadSize != pipeline_interface.maxPipelineRayPayloadSize) {
                skip |= LogError("VUID-VkRayTracingPipelineCreateInfoKHR-pLibraryInfo-03593", lib->Handle(), library_loc,
                                 "was created with maxPipelineRayPayloadSize (%" PRIu32
                                 ") and "
                                 "maxPipelineRayHitAttributeSize (%" PRIu32 ") which is not equal to %s values of (%" PRIu32
                                 ") and (%" PRIu32 ").",
                                 lib_interface.maxPipelineRayPayloadSize, lib_interface.maxPipelineRayHitAttributeSize,
                                 create_info_loc.dot(Field::pLibraryInterface).Fields().c_str(),
                                 pipeline_interface.maxPipelineRayPayloadSize, pipeline_interface.maxPipelineRayHitAttributeSize);
            }
            if ((pipeline_create_flags & VK_PIPELINE_CREATE_RAY_TRACING_SHADER_GROUP_HANDLE_CAPTURE_REPLAY_BIT_KHR) &&
                !(lib->create_flags & VK_PIPELINE_CREATE_RAY_TRACING_SHADER_GROUP_HANDLE_CAPTURE_REPLAY_BIT_KHR)) {
                skip |= LogError("VUID-VkRayTracingPipelineCreateInfoKHR-flags-03594", lib->Handle(), library_loc,
                                 "was created with %s, which is missing "
                                 "VK_PIPELINE_CREATE_RAY_TRACING_SHADER_GROUP_HANDLE_CAPTURE_REPLAY_BIT_KHR included in %s (%s).",
                                 string_VkPipelineCreateFlags2(lib->create_flags).c_str(), flags_loc.Fields().c_str(),
                                 string_VkPipelineCreateFlags2(pipeline_create_flags).c_str());
            }
        }
    }

    return skip;
}
