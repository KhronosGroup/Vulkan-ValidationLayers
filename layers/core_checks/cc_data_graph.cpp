/* Copyright (c) 2025 The Khronos Group Inc.
 * Copyright (C) 2025 Arm Limited.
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
 *
 */

#include "core_validation.h"
#include "containers/container_utils.h"
#include "drawdispatch/drawdispatch_vuids.h"
#include "generated/dispatch_functions.h"
#include "state_tracker/cmd_buffer_state.h"
#include "state_tracker/descriptor_sets.h"
#include "state_tracker/shader_module.h"
#include "state_tracker/data_graph_pipeline_session_state.h"
#include "state_tracker/pipeline_layout_state.h"
#include "state_tracker/pipeline_state.h"
#include "utils/math_utils.h"
#include "error_message/error_strings.h"

bool CoreChecks::ValidateDataGraphCommandPoolCreateInfo(const VkCommandPoolCreateInfo& create_info,
                                                        const Location& create_info_loc) const {
    bool skip = false;
    const auto* properties = vvl::Find(physical_device_state->data_graph.queue_family_properties, create_info.queueFamilyIndex);

    if (!properties ||
        !(physical_device_state->queue_family_properties[create_info.queueFamilyIndex].queueFlags & VK_QUEUE_DATA_GRAPH_BIT_ARM)) {
        return skip;
    }

    bool has_foreign_model_engine = false;
    for (const auto& property : *properties) {
        if (property.engine.isForeign &&
            IsValueIn(property.engine.type, {VK_PHYSICAL_DEVICE_DATA_GRAPH_PROCESSING_ENGINE_TYPE_NEURAL_QCOM,
                                             VK_PHYSICAL_DEVICE_DATA_GRAPH_PROCESSING_ENGINE_TYPE_COMPUTE_QCOM})) {
            has_foreign_model_engine = true;
            break;
        }
    }

    if (!has_foreign_model_engine) {
        return skip;
    }

    const auto* engine_ci = vku::FindStructInPNextChain<VkDataGraphProcessingEngineCreateInfoARM>(create_info.pNext);
    if (!engine_ci) {
        skip |=
            LogError("VUID-VkCommandPoolCreateInfo-queueFamilyIndex-11830", device, create_info_loc.dot(Field::queueFamilyIndex),
                     "(%" PRIu32
                     ") enumerates a foreign QCOM processing engine, but pNext chain does not include "
                     "VkDataGraphProcessingEngineCreateInfoARM.\n%s",
                     create_info.queueFamilyIndex, PrintPNextChain(Struct::VkCommandPoolCreateInfo, create_info.pNext).c_str());
    } else {
        for (uint32_t i = 0; i < engine_ci->processingEngineCount; ++i) {
            if (!engine_ci->pProcessingEngines[i].isForeign) {
                skip |= LogError("VUID-VkCommandPoolCreateInfo-queueFamilyIndex-11830", device,
                                 create_info_loc.pNext(Struct::VkDataGraphProcessingEngineCreateInfoARM)
                                     .dot(Field::pProcessingEngines, i)
                                     .dot(Field::isForeign),
                                 "is VK_FALSE, but queueFamilyIndex (%" PRIu32 ") enumerates a foreign QCOM processing engine.",
                                 create_info.queueFamilyIndex);
                break;  // only report once
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidateDataGraphPipelineBuiltinModelCreateInfo(const VkDataGraphPipelineCreateInfoARM& create_info,
                                                                 const VkPhysicalDeviceDataGraphOperationSupportARM& operation,
                                                                 const Location& create_info_loc) const {
    bool skip = false;
    const auto* engine_ci = vku::FindStructInPNextChain<VkDataGraphProcessingEngineCreateInfoARM>(create_info.pNext);

    if (!engine_ci) {
        skip |= LogError("VUID-VkDataGraphPipelineBuiltinModelCreateInfoQCOM-pOperation-11842", device,
                         create_info_loc.pNext(Struct::VkDataGraphPipelineBuiltinModelCreateInfoQCOM, Field::pOperation),
                         "is %s, but no processing engine is selected because pNext chain does not include "
                         "VkDataGraphProcessingEngineCreateInfoARM.\n%s",
                         string_VkPhysicalDeviceDataGraphOperationSupportARM(operation).c_str(),
                         PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, create_info.pNext).c_str());
        return skip;
    }

    const VkPhysicalDeviceDataGraphProcessingEngineARM* paired_engine = nullptr;
    for (const auto& entry : physical_device_state->data_graph.queue_family_properties) {
        for (const auto& property : entry.second) {
            if (property.operation.operationType != operation.operationType || property.operation.version != operation.version ||
                strcmp(property.operation.name, operation.name) != 0) {
                continue;
            }
            for (const auto& engine : vvl::make_span(engine_ci->pProcessingEngines, engine_ci->processingEngineCount)) {
                if (engine.type == property.engine.type && engine.isForeign == property.engine.isForeign) {
                    return skip;
                }
            }
            paired_engine = &property.engine;
        }
    }

    std::ostringstream ss{};
    ss << "is " << string_VkPhysicalDeviceDataGraphOperationSupportARM(operation);
    if (paired_engine) {
        ss << ", which is supported with processing engine " << string_VkPhysicalDeviceDataGraphProcessingEngineARM(*paired_engine)
           << ", but VkDataGraphProcessingEngineCreateInfoARM::pProcessingEngines[0] is "
           << string_VkPhysicalDeviceDataGraphProcessingEngineARM(engine_ci->pProcessingEngines[0]) << " (processingEngineCount is "
           << engine_ci->processingEngineCount << ").";
    } else {
        ss << ", but no processing engine of the physical device supports it.";
    }

    skip |= LogError("VUID-VkDataGraphPipelineBuiltinModelCreateInfoQCOM-pOperation-11842", device,
                     create_info_loc.pNext(Struct::VkDataGraphPipelineBuiltinModelCreateInfoQCOM, Field::pOperation), "%s",
                     ss.str().c_str());

    return skip;
}

bool CoreChecks::ValidateDataGraphPipelineShaderModuleCreateInfo(VkDevice device,
                                                                 const VkDataGraphPipelineShaderModuleCreateInfoARM& dg_shader_ci,
                                                                 const Location& dg_shader_ci_loc) const {
    bool skip = false;

    if (auto module_state = Get<vvl::ShaderModule>(dg_shader_ci.module)) {
        if (!enabled_features.dataGraphSpecializationConstants) {
            if (dg_shader_ci.pSpecializationInfo) {
                skip |= LogError("VUID-VkDataGraphPipelineShaderModuleCreateInfoARM-dataGraphSpecializationConstants-09849", device,
                                 dg_shader_ci_loc.dot(Field::pSpecializationInfo),
                                 "(%p) is not null but dataGraphSpecializationConstants feature is not enabled",
                                 dg_shader_ci.pSpecializationInfo);
            }
        }
    }

    for (uint32_t j = 0; j < dg_shader_ci.constantCount; j++) {
        skip |= ValidateTensorSemiStructuredSparsityInfo(device, dg_shader_ci.pConstants[j],
                                                         dg_shader_ci_loc.dot(Field::pConstants, j));
    }

    return skip;
}

bool CoreChecks::ValidateDataGraphPipelineCreateInfo(VkDevice device, const VkDataGraphPipelineCreateInfoARM& create_info,
                                                     const Location& create_info_loc) const {
    bool skip = false;

    if (const auto* pipeline_feedback = vku::FindStructInPNextChain<VkPipelineCreationFeedbackCreateInfo>(create_info.pNext)) {
        if (pipeline_feedback->pipelineStageCreationFeedbackCount != 0) {
            skip |= LogError(
                "VUID-VkDataGraphPipelineCreateInfoARM-pNext-09804", device,
                create_info_loc.pNext(Struct::VkPipelineCreationFeedbackCreateInfo, Field::pipelineStageCreationFeedbackCount),
                "(%" PRIu32 ") must be zero", pipeline_feedback->pipelineStageCreationFeedbackCount);
        }
    }

    auto pipeline_layout = Get<vvl::PipelineLayout>(create_info.layout);
    ASSERT_AND_RETURN_SKIP(pipeline_layout);
    const Location layout_loc = create_info_loc.dot(Field::layout);

    if (!pipeline_layout->push_constant_ranges_layout->empty()) {
        skip |= LogError("VUID-VkDataGraphPipelineCreateInfoARM-layout-09767", create_info.layout,
                         layout_loc.dot(Field::pushConstantRangeCount), "(%zu) must be zero",
                         pipeline_layout->push_constant_ranges_layout->size());
    }
    for (uint32_t j = 0; j < pipeline_layout->set_layouts.list.size(); j++) {
        auto dsl = pipeline_layout->set_layouts.list[j];
        if ((dsl->GetCreateFlags() & VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT) != 0) {
            if (!enabled_features.dataGraphUpdateAfterBind) {
                skip |= LogError("VUID-VkDataGraphPipelineCreateInfoARM-dataGraphUpdateAfterBind-09768",
                                 LogObjectList(create_info.layout, dsl->VkHandle()), layout_loc.dot(Field::pSetLayouts, j),
                                 "was created with flags (%s) but the dataGraphUpdateAfterBind feature was not enabled",
                                 string_VkDescriptorSetLayoutCreateFlags(dsl->GetCreateFlags()).c_str());
            }
        }
        auto bindings = dsl->GetBindings();
        for (uint32_t k = 0; k < bindings.size(); k++) {
            auto binding = bindings[k];
            auto mutable_bindings = dsl->GetMutableTypes(binding.binding);
            if (!mutable_bindings.empty()) {
                skip |= LogError("VUID-VkDataGraphPipelineCreateInfoARM-pSetLayouts-09770",
                                 LogObjectList(create_info.layout, dsl->VkHandle()), layout_loc.dot(Field::pSetLayouts, j),
                                 "includes binding(s) of type VK_DESCRIPTOR_TYPE_MUTABLE_EXT");
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidateTensorSemiStructuredSparsityInfo(VkDevice device, const VkDataGraphPipelineConstantARM& constant,
                                                          const Location& constant_loc) const {
    bool skip = false;

    const auto* sparsity =
        vku::FindStructInPNextChain<VkDataGraphPipelineConstantTensorSemiStructuredSparsityInfoARM>(constant.pNext);

    if (!sparsity) {
        return skip;
    }

    const auto* tensor_desc = vku::FindStructInPNextChain<VkTensorDescriptionARM>(constant.pNext);

    if (!tensor_desc) {
        skip |= LogError("VUID-VkDataGraphPipelineConstantARM-pNext-09775", device,
                         constant_loc.pNext(Struct::VkDataGraphPipelineConstantTensorSemiStructuredSparsityInfoARM),
                         "exists but the pNext chain doesn't include a VkTensorDescriptionARM.\n%s",
                         PrintPNextChain(Struct::VkDataGraphPipelineConstantARM, constant.pNext).c_str());
        return skip;
    }

    vvl::unordered_set<uint32_t> sparsity_dimensions;
    while (sparsity) {
        if (sparsity->dimension >= tensor_desc->dimensionCount) {
            skip |= LogError(
                "VUID-VkDataGraphPipelineConstantARM-pNext-09776", device,
                constant_loc.pNext(Struct::VkDataGraphPipelineConstantTensorSemiStructuredSparsityInfoARM, Field::dimension),
                "(%" PRIu32 ") must be less than the tensor rank (dimensionCount = %" PRIu32 ")", sparsity->dimension,
                tensor_desc->dimensionCount);
        } else if (!IsIntegerMultipleOf(tensor_desc->pDimensions[sparsity->dimension], sparsity->groupSize)) {
            skip |= LogError("VUID-VkDataGraphPipelineConstantARM-pNext-09777", device,
                             constant_loc.pNext(Struct::VkDataGraphPipelineConstantTensorSemiStructuredSparsityInfoARM,
                                                Field::pDimensions, sparsity->dimension),
                             "(%" PRIi64 ") must be a multiple of groupSize (%" PRIu32 ")",
                             tensor_desc->pDimensions[sparsity->dimension], sparsity->groupSize);
        }
        auto insert_ok = sparsity_dimensions.insert(sparsity->dimension).second;
        if (!insert_ok) {
            skip |= LogError(
                "VUID-VkDataGraphPipelineConstantARM-pNext-09870", device,
                constant_loc.pNext(Struct::VkDataGraphPipelineConstantTensorSemiStructuredSparsityInfoARM, Field::dimension),
                "(%" PRIu32 ") already has a defined sparsity", sparsity->dimension);
        }
        // We can have multiple Sparsity structures in the pNext chain.
        sparsity = vku::FindStructInPNextChain<VkDataGraphPipelineConstantTensorSemiStructuredSparsityInfoARM>(sparsity->pNext);
    }
    return skip;
}

bool CoreChecks::ValidateOpticalFlowFormats(const VkDataGraphPipelineOpticalFlowCreateInfoARM& optical_flow_ci,
                                            const Location& optical_flow_ci_loc) const {
    bool skip = false;

    auto list_formats = [](const vvl::unordered_set<VkFormat>& set) {
        std::ostringstream ss;
        for (const auto f : set) {
            if (ss.tellp() > 0) {
                ss << ", ";
            }
            ss << string_VkFormat(f);
        }
        return ss.str();
    };

    auto all_values = [](const vvl::PhysicalDevice::DataGraph::QueueAndEngineMap<vvl::unordered_set<VkFormat>>& map) {
        vvl::unordered_set<VkFormat> formats;
        for (const auto& entry : map) {
            formats.insert(entry.second.begin(), entry.second.end());
        }
        return formats;
    };

    const vvl::PhysicalDevice::DataGraph::OpticalFlowFormats& of_formats = physical_device_state->data_graph.optical_flow_formats;
    vvl::unordered_set<VkFormat> formats = all_values(of_formats.input);
    if (std::find(formats.begin(), formats.end(), optical_flow_ci.imageFormat) == formats.end()) {
        skip |= LogError("VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-imageFormat-09968", device,
                         optical_flow_ci_loc.dot(Field::imageFormat), "(%s) is not supported for input images.\nSupported formats: %s.",
                         string_VkFormat(optical_flow_ci.imageFormat), list_formats(formats).c_str());
    }

    formats = all_values(of_formats.output);
    if (std::find(formats.begin(), formats.end(), optical_flow_ci.flowVectorFormat) == formats.end()) {
        skip |= LogError("VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-flowVectorFormat-09969", device,
                         optical_flow_ci_loc.dot(Field::flowVectorFormat), "(%s) is not supported for output images.\nSupported formats: %s.",
                         string_VkFormat(optical_flow_ci.flowVectorFormat), list_formats(formats).c_str());
    }

    if (optical_flow_ci.flags & VK_DATA_GRAPH_OPTICAL_FLOW_CREATE_ENABLE_COST_BIT_ARM) {
        formats = all_values(of_formats.cost);
        if (std::find(formats.begin(), formats.end(), optical_flow_ci.costFormat) == formats.end()) {
            skip |= LogError("VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-costFormat-09970", device,
                             optical_flow_ci_loc.dot(Field::costFormat), "(%s) is not supported for cost images.\nSupported formats: %s.",
                             string_VkFormat(optical_flow_ci.costFormat), list_formats(formats).c_str());
        }
    }

    return skip;
}

bool CoreChecks::ValidateOpticalFlowFlags(const VkDataGraphPipelineOpticalFlowCreateInfoARM& optical_flow_ci,
                                          const Location& optical_flow_ci_loc) const {
    bool skip = false;

    bool any_queue_supports_hint = false;
    bool any_queue_supports_cost = false;
    for (const auto& entry : physical_device_state->data_graph.optical_flow_properties) {
        any_queue_supports_hint |= static_cast<bool>(entry.second.hintSupported);
        any_queue_supports_cost |= static_cast<bool>(entry.second.costSupported);
    }
    if (optical_flow_ci.flags & VK_DATA_GRAPH_OPTICAL_FLOW_CREATE_ENABLE_HINT_BIT_ARM && !any_queue_supports_hint) {
        skip |= LogError(
            "VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-flags-09974", physical_device, optical_flow_ci_loc.dot(Field::flags),
            "(%s) includes VK_DATA_GRAPH_OPTICAL_FLOW_CREATE_ENABLE_HINT_BIT_ARM which is not supported by the physical device.",
            string_VkDataGraphOpticalFlowCreateFlagsARM(optical_flow_ci.flags).c_str());
    }
    if (optical_flow_ci.flags & VK_DATA_GRAPH_OPTICAL_FLOW_CREATE_ENABLE_COST_BIT_ARM && !any_queue_supports_cost) {
        skip |= LogError(
            "VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-flags-09975", physical_device, optical_flow_ci_loc.dot(Field::flags),
            "(%s) includes VK_DATA_GRAPH_OPTICAL_FLOW_CREATE_ENABLE_COST_BIT_ARM which is not supported by the physical device.",
            string_VkDataGraphOpticalFlowCreateFlagsARM(optical_flow_ci.flags).c_str());
    }

    return skip;
}

bool CoreChecks::ValidateOpticalFlowConnections(const VkDataGraphPipelineSingleNodeCreateInfoARM& single_node_ci,
                                                const Location& single_node_ci_loc,
                                                VkDataGraphOpticalFlowGridSizeFlagsARM hint_grid_size) const {
    auto print_connections = [](const auto& list) {
        std::ostringstream ss;
        for (uint32_t i = 0; i < list.size(); i++) {
            const auto& [index, connection] = list[i];
            ss << "\n- pConnections[" << index << "]: set = " << connection.set << ", binding = " << connection.binding;
        }
        return ss.str();
    };

    bool skip = false;

    if (single_node_ci.nodeType == VK_DATA_GRAPH_PIPELINE_NODE_TYPE_OPTICAL_FLOW_ARM) {
        std::vector<std::pair<uint32_t, const VkDataGraphPipelineSingleNodeConnectionARM&>> input_connection_idx;
        std::vector<std::pair<uint32_t, const VkDataGraphPipelineSingleNodeConnectionARM&>> reference_connection_idx;
        std::vector<std::pair<uint32_t, const VkDataGraphPipelineSingleNodeConnectionARM&>> output_connection_idx;
        std::vector<std::pair<uint32_t, const VkDataGraphPipelineSingleNodeConnectionARM&>> hint_connection_idx;
        for (uint32_t i = 0; i < single_node_ci.connectionCount; i++) {
            const VkDataGraphPipelineSingleNodeConnectionARM& connection = single_node_ci.pConnections[i];
            switch (connection.connection) {
                case VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_INPUT_ARM:
                    input_connection_idx.push_back({i, connection});
                    break;
                case VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_REFERENCE_ARM:
                    reference_connection_idx.push_back({i, connection});
                    break;
                case VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_FLOW_VECTOR_ARM:
                    output_connection_idx.push_back({i, connection});
                    break;
                case VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_HINT_ARM:
                    hint_connection_idx.push_back({i, connection});
                    break;
                default:
                    break;
            }
        }
        if (input_connection_idx.size() != 1) {
            skip |= LogError("VUID-VkDataGraphPipelineSingleNodeCreateInfoARM-nodeType-09978", device,
                single_node_ci_loc.dot(Field::pConnections), "includes %" PRIu32 " input connections "
                "(type VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_INPUT_ARM)%s",
                static_cast<uint32_t>(input_connection_idx.size()), print_connections(input_connection_idx).c_str());
        }
        if (reference_connection_idx.size() != 1) {
            skip |= LogError("VUID-VkDataGraphPipelineSingleNodeCreateInfoARM-nodeType-09978", device,
                single_node_ci_loc.dot(Field::pConnections), "includes %" PRIu32 " reference connections "
                "(type VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_REFERENCE_ARM)%s",
                static_cast<uint32_t>(reference_connection_idx.size()), print_connections(reference_connection_idx).c_str());
        }
        if (output_connection_idx.size() != 1) {
            skip |= LogError("VUID-VkDataGraphPipelineSingleNodeCreateInfoARM-nodeType-09978", device,
                single_node_ci_loc.dot(Field::pConnections), "includes %" PRIu32 " output connections "
                "(type VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_FLOW_VECTOR_ARM)%s",
                static_cast<uint32_t>(output_connection_idx.size()), print_connections(output_connection_idx).c_str());
        }
        if (hint_grid_size > 0 && hint_connection_idx.size() != 1) {
            skip |= LogError("VUID-VkDataGraphPipelineSingleNodeCreateInfoARM-nodeType-09979", device,
                single_node_ci_loc.dot(Field::pConnections), "includes %" PRIu32 " hint connections "
                "(type VK_DATA_GRAPH_PIPELINE_NODE_CONNECTION_TYPE_OPTICAL_FLOW_HINT_ARM)%s",
                static_cast<uint32_t>(hint_connection_idx.size()), print_connections(hint_connection_idx).c_str());
        }
    }

    return skip;
}

bool CoreChecks::ValidateOpticalFlowGridSizes(const VkDataGraphPipelineOpticalFlowCreateInfoARM& optical_flow_ci,
                                              const Location& optical_flow_ci_loc) const {
    bool skip = false;

    const VkDataGraphOpticalFlowGridSizeFlagsARM hint_grid_size = optical_flow_ci.hintGridSize;
    const VkDataGraphOpticalFlowGridSizeFlagsARM output_grid_size = optical_flow_ci.outputGridSize;
    if (hint_grid_size != 0 && hint_grid_size != output_grid_size) {
        skip |= LogError("VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-hintGridSize-09973", device,
                         optical_flow_ci_loc.dot(Field::hintGridSize), "(%s) is not the same as outputGridSize (%s).",
                         string_VkDataGraphOpticalFlowGridSizeFlagsARM(hint_grid_size).c_str(),
                         string_VkDataGraphOpticalFlowGridSizeFlagsARM(output_grid_size).c_str());
    }

    VkDataGraphOpticalFlowGridSizeFlagsARM supported_output_grid_sizes = VK_DATA_GRAPH_OPTICAL_FLOW_GRID_SIZE_UNKNOWN_ARM;
    VkDataGraphOpticalFlowGridSizeFlagsARM supported_hint_grid_sizes = VK_DATA_GRAPH_OPTICAL_FLOW_GRID_SIZE_UNKNOWN_ARM;
    // At this point we don't know which specific queue/engine is used, so we check if any of them support the selected sizes.
    for (const auto& entry : physical_device_state->data_graph.optical_flow_properties) {
        supported_output_grid_sizes |= entry.second.supportedOutputGridSizes;
        supported_hint_grid_sizes |= entry.second.supportedHintGridSizes;
    }

    auto matching_output_grid_sizes = output_grid_size & supported_output_grid_sizes;
    if (matching_output_grid_sizes == 0) {
        skip |= LogError("VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-outputGridSize-09971", device,
                         optical_flow_ci_loc.dot(Field::outputGridSize), "(%s) not included in supported bits (%s).",
                         string_VkDataGraphOpticalFlowGridSizeFlagsARM(output_grid_size).c_str(),
                         string_VkDataGraphOpticalFlowGridSizeFlagsARM(supported_output_grid_sizes).c_str());
    } else if (!IsSingleBitSet(matching_output_grid_sizes)) {
        skip |= LogError("VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-outputGridSize-09971", device,
                         optical_flow_ci_loc.dot(Field::outputGridSize), "(%s) has multiple bits selected.",
                         string_VkDataGraphOpticalFlowGridSizeFlagsARM(output_grid_size).c_str());
    }

    const bool hint_enabled = (optical_flow_ci.flags & VK_DATA_GRAPH_OPTICAL_FLOW_CREATE_ENABLE_HINT_BIT_ARM) != 0;
    if (!hint_enabled) {
        if (hint_grid_size != 0) {
            skip |= LogError("VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-hintGridSize-09972", device,
                             optical_flow_ci_loc.dot(Field::hintGridSize),
                             "(%s) is not zero while VK_DATA_GRAPH_OPTICAL_FLOW_CREATE_ENABLE_HINT_BIT_ARM is not set.",
                             string_VkDataGraphOpticalFlowGridSizeFlagsARM(hint_grid_size).c_str());
        }
    } else {
        auto matching_hint_grid_sizes = hint_grid_size & supported_hint_grid_sizes;
        if (matching_hint_grid_sizes == 0) {
            skip |= LogError("VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-hintGridSize-09972", device,
                             optical_flow_ci_loc.dot(Field::hintGridSize), "(%s) not included in supported bits (%s).",
                             string_VkDataGraphOpticalFlowGridSizeFlagsARM(hint_grid_size).c_str(),
                             string_VkDataGraphOpticalFlowGridSizeFlagsARM(supported_hint_grid_sizes).c_str());
        } else if (!IsSingleBitSet(matching_hint_grid_sizes)) {
            skip |= LogError("VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-hintGridSize-09972", device,
                             optical_flow_ci_loc.dot(Field::hintGridSize), "(%s) has multiple bits selected.",
                             string_VkDataGraphOpticalFlowGridSizeFlagsARM(hint_grid_size).c_str());
        }
    }

    return skip;
}

bool CoreChecks::ValidateOpticalFlowImageSizes(const VkDataGraphPipelineOpticalFlowCreateInfoARM& optical_flow_ci,
                                               const Location& optical_flow_ci_loc) const {
    bool skip = false;

    uint32_t width = optical_flow_ci.width;
    uint32_t height = optical_flow_ci.height;

    uint32_t min_width = vvl::kU32Max;
    uint32_t max_width = 0;
    uint32_t min_height = vvl::kU32Max;
    uint32_t max_height = 0;

    // At this point we don't know which specific queue/engine is used, so we check the widest available range.
    for (const auto& entry : physical_device_state->data_graph.optical_flow_properties) {
        min_width = std::min(min_width, entry.second.minWidth);
        max_width = std::max(max_width, entry.second.maxWidth);
        min_height = std::min(min_height, entry.second.minHeight);
        max_height = std::max(max_height, entry.second.maxHeight);
    }

    if (width < min_width || width > max_width) {
        skip |= LogError(
            "VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-width-09966", device, optical_flow_ci_loc.dot(Field::width),
            "(%" PRIu32 ") is outside the [minWidth, maxWidth] (%" PRIu32 ", %" PRIu32 ") range", width, min_width, max_width);
    }

    if (height < min_height || height > max_height) {
        skip |= LogError(
            "VUID-VkDataGraphPipelineOpticalFlowCreateInfoARM-height-09967", device, optical_flow_ci_loc.dot(Field::height),
            "(%" PRIu32 ") is outside the [minHeight, maxHeight] (%" PRIu32 ", %" PRIu32 ") range", height, min_height, max_height);
    }

    return skip;
}

bool core::Instance::PreCallValidateGetPhysicalDeviceQueueFamilyDataGraphEngineOperationPropertiesARM(
    VkPhysicalDevice physicalDevice, uint32_t queueFamilyIndex,
    const VkQueueFamilyDataGraphPropertiesARM* pQueueFamilyDataGraphProperties, VkBaseOutStructure* pProperties,
    const ErrorObject& error_obj) const {
    bool skip = false;
    auto pd_state = Get<vvl::PhysicalDevice>(physicalDevice);
    ASSERT_AND_RETURN_SKIP(pd_state);

    auto describe_properties = [](const auto& all_properties, uint32_t queue_family_index) {
        std::string out;
        const auto it = all_properties.find(queue_family_index);
        if (it == all_properties.end() || it->second.empty()) {
            out = "EMPTY";
        } else {
            for (const auto& property : it->second) {
                if (!out.empty()) {
                    out += "\n";
                }
                out += string_VkQueueFamilyDataGraphPropertiesARM(property);
            }
        }
        return out;
    };

    const auto property_it = pd_state->data_graph.queue_family_properties.find(queueFamilyIndex);
    bool found = false;
    if (property_it != pd_state->data_graph.queue_family_properties.end() && !property_it->second.empty()) {
        for (auto& prop : property_it->second) {
            if (CompareVkQueueFamilyDataGraphPropertiesARM(prop, *pQueueFamilyDataGraphProperties)) {
                found = true;
                break;
            }
        }
    }
    if (!found) {
        skip |= LogError(
            "VUID-vkGetPhysicalDeviceQueueFamilyDataGraphEngineOperationPropertiesARM-pQueueFamilyDataGraphProperties-09957",
            physicalDevice, error_obj.location.dot(Field::pQueueFamilyDataGraphProperties),
            "(%s) is not a property of the given physical device for queueFamilyIndex %" PRIu32 ".\nSupported properties:\n%s",
            string_VkQueueFamilyDataGraphPropertiesARM(*pQueueFamilyDataGraphProperties).c_str(), queueFamilyIndex,
            describe_properties(pd_state->data_graph.queue_family_properties, queueFamilyIndex).c_str());
    }

    if (pProperties->sType != VK_STRUCTURE_TYPE_QUEUE_FAMILY_DATA_GRAPH_TOSA_PROPERTIES_ARM &&
        pProperties->sType != VK_STRUCTURE_TYPE_QUEUE_FAMILY_DATA_GRAPH_OPTICAL_FLOW_PROPERTIES_ARM) {
        skip |= LogError(
            "VUID-vkGetPhysicalDeviceQueueFamilyDataGraphEngineOperationPropertiesARM-pProperties-09958", physicalDevice,
            error_obj.location.dot(Field::pProperties).dot(Field::sType),
            "(%s) is not one of the allowed structure types:\n  VK_STRUCTURE_TYPE_QUEUE_FAMILY_DATA_GRAPH_TOSA_PROPERTIES_ARM\n  "
            "VK_STRUCTURE_TYPE_QUEUE_FAMILY_DATA_GRAPH_OPTICAL_FLOW_PROPERTIES_ARM",
            string_VkStructureType(pProperties->sType));
    }

    return skip;
}

bool CoreChecks::PreCallValidateCreateDataGraphPipelinesARM(VkDevice device, VkDeferredOperationKHR deferredOperation,
                                                            VkPipelineCache pipelineCache, uint32_t createInfoCount,
                                                            const VkDataGraphPipelineCreateInfoARM* pCreateInfos,
                                                            const VkAllocationCallbacks* pAllocator, VkPipeline* pPipelines,
                                                            const ErrorObject& error_obj, PipelineStates& pipeline_states,
                                                            chassis::CreateDataGraphPipelinesARM& chassis_state) const {
    bool skip = ValidateDeviceQueueSupport(error_obj.location);

    for (uint32_t i = 0; i < createInfoCount; i++) {
        const VkDataGraphPipelineCreateInfoARM& create_info = pCreateInfos[i];
        const vvl::Pipeline* pipeline = pipeline_states[i].get();
        ASSERT_AND_RETURN_SKIP(pipeline);
        const Location create_info_loc = error_obj.location.dot(Field::pCreateInfos, i);

        // a datagraph can be defined through one of these structures:
        const auto* dg_shader_ci = vku::FindStructInPNextChain<VkDataGraphPipelineShaderModuleCreateInfoARM>(create_info.pNext);
        const auto* dg_pipeline_identifier_ci =
            vku::FindStructInPNextChain<VkDataGraphPipelineIdentifierCreateInfoARM>(create_info.pNext);
        const auto* qcom_model_ci = vku::FindStructInPNextChain<VkDataGraphPipelineBuiltinModelCreateInfoQCOM>(create_info.pNext);
        const auto* single_node_ci = vku::FindStructInPNextChain<VkDataGraphPipelineSingleNodeCreateInfoARM>(create_info.pNext);

        // 1 and ONLY 1 of them MUST be present
        uint32_t defined_structs =
            (qcom_model_ci ? 1 : 0) + (dg_pipeline_identifier_ci ? 1 : 0) + (dg_shader_ci ? 1 : 0) + (single_node_ci ? 1 : 0);
        if (defined_structs != 1) {
            skip |= LogError("VUID-VkDataGraphPipelineCreateInfoARM-pNext-09977", device, create_info_loc,
                             "%" PRIu32 " of the possible required structures are included in the pNext chain%s.\n%s",
                             defined_structs, (defined_structs > 1) ? " (only 1 is allowed)" : "",
                             PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, create_info.pNext).c_str());
            return skip;
        }

        if (dg_pipeline_identifier_ci || qcom_model_ci) {
            if (!(create_info.flags & VK_PIPELINE_CREATE_2_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT)) {
                skip |=
                    LogError("VUID-VkDataGraphPipelineCreateInfoARM-None-11840", device, create_info_loc.dot(Field::flags),
                             "(%s) does not include VK_PIPELINE_CREATE_2_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT, but the pNext "
                             "chain includes one "
                             "of VkDataGraphPipelineIdentifierCreateInfoARM or VkDataGraphPipelineBuiltinModelCreateInfoQCOM.\n%s",
                             string_VkPipelineCreateFlags2(create_info.flags).c_str(),
                             PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, create_info.pNext).c_str());
            }
            if (create_info.resourceInfoCount) {
                skip |= LogError("VUID-VkDataGraphPipelineCreateInfoARM-None-12363", device,
                                 create_info_loc.dot(Field::resourceInfoCount),
                                 "(%" PRIu32
                                 ") is not zero, but the pNext chain includes one of VkDataGraphPipelineIdentifierCreateInfoARM or "
                                 "VkDataGraphPipelineBuiltinModelCreateInfoQCOM.\n%s",
                                 create_info.resourceInfoCount,
                                 PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, create_info.pNext).c_str());
            }
        } else if (create_info.resourceInfoCount == 0) {
            skip |=
                LogError("VUID-VkDataGraphPipelineCreateInfoARM-None-12365", device, create_info_loc.dot(Field::resourceInfoCount),
                         "is 0, but the pNext chain doesn't include VkDataGraphPipelineIdentifierCreateInfoARM or "
                         "VkDataGraphPipelineBuiltinModelCreateInfoQCOM.\n%s",
                         PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, create_info.pNext).c_str());
        }

        if (create_info.resourceInfoCount == 0 && create_info.pResourceInfos) {
            skip |=
                LogError("VUID-VkDataGraphPipelineCreateInfoARM-resourceInfoCount-12364", device,
                         create_info_loc.dot(Field::resourceInfoCount), "(%" PRIu32 ") is 0, but pResourceInfos (%p) is not NULL.",
                         create_info.resourceInfoCount, create_info.pResourceInfos);
        }

        if (dg_shader_ci) {
            // checks for datagraph defined via a shader module.

            const Location dg_shader_ci_loc = create_info_loc.pNext(Struct::VkDataGraphPipelineShaderModuleCreateInfoARM);
            if (!enabled_features.dataGraphShaderModule) {
                skip |= LogError("VUID-VkDataGraphPipelineCreateInfoARM-dataGraphShaderModule-09886", device, dg_shader_ci_loc,
                                 "is in the pNext chain, but the dataGraphShaderModule feature is not enabled.\n%s",
                                 PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, create_info.pNext).c_str());
            }

            // 2 possible ways to pass the shader, 1 and ONLY 1 MUST be present:
            // - VkShaderModuleCreateInfo (shader_module_ci), or
            // - VkDataGraphPipelineShaderModuleCreateInfoARM::module (dg_shader_ci->module)
            if (const auto* shader_module_ci = vku::FindStructInPNextChain<VkShaderModuleCreateInfo>(create_info.pNext)) {
                if (dg_shader_ci->module) {
                    skip |= LogError("VUID-VkDataGraphPipelineShaderModuleCreateInfoARM-pNext-09873", dg_shader_ci->module,
                                     dg_shader_ci_loc.dot(Field::module),
                                     "(%s) is not NULL but the pNext chain includes a VkShaderModuleCreateInfo.\n%s",
                                     FormatHandle(dg_shader_ci->module).c_str(),
                                     PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, create_info.pNext).c_str());
                }
                skip |= ValidateShaderModuleCreateInfo(*shader_module_ci, create_info_loc.pNext(Struct::VkShaderModuleCreateInfo));
            } else if (!Get<vvl::ShaderModule>(dg_shader_ci->module)) {
                // there is no shader module: both dg_shader_ci->module and shader_module_ci are NULL
                skip |= LogError(
                    "VUID-VkDataGraphPipelineShaderModuleCreateInfoARM-pNext-09874", device, dg_shader_ci_loc.dot(Field::module),
                    "(%s) is not a valid VkShaderModule and the pNext chain doesn't include a VkShaderModuleCreateInfo.\n%s",
                    FormatHandle(dg_shader_ci->module).c_str(),
                    PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, create_info.pNext).c_str());
            }

            // remaining checks for shader module: create info and spirv
            skip |= ValidateDataGraphPipelineShaderModuleCreateInfo(device, *dg_shader_ci, dg_shader_ci_loc);
            skip |= ValidateDataGraphPipelineShaderModuleSpirv(device, create_info, create_info_loc, *dg_shader_ci, *pipeline);
        } else if (dg_pipeline_identifier_ci) {
            // TODO: add here validation for datagraph defined as cache object
        } else if (qcom_model_ci) {
            skip |= ValidateDataGraphPipelineBuiltinModelCreateInfo(create_info, *qcom_model_ci->pOperation, create_info_loc);
        } else if (single_node_ci) {
            const auto* optical_flow_ci =
                vku::FindStructInPNextChain<VkDataGraphPipelineOpticalFlowCreateInfoARM>(create_info.pNext);

            if (optical_flow_ci) {
                const Location optical_flow_ci_loc = create_info_loc.pNext(Struct::VkDataGraphPipelineOpticalFlowCreateInfoARM);
                skip |= ValidateOpticalFlowFormats(*optical_flow_ci, optical_flow_ci_loc);
                skip |= ValidateOpticalFlowFlags(*optical_flow_ci, optical_flow_ci_loc);
                skip |= ValidateOpticalFlowGridSizes(*optical_flow_ci, optical_flow_ci_loc);
                skip |= ValidateOpticalFlowImageSizes(*optical_flow_ci, optical_flow_ci_loc);

                const Location single_node_ci_loc = create_info_loc.pNext(Struct::VkDataGraphPipelineSingleNodeCreateInfoARM);
                skip |= ValidateOpticalFlowConnections(*single_node_ci, single_node_ci_loc, optical_flow_ci->hintGridSize);
            } else if (VK_DATA_GRAPH_PIPELINE_NODE_TYPE_OPTICAL_FLOW_ARM == single_node_ci->nodeType) {
                skip |= LogError("VUID-VkDataGraphPipelineSingleNodeCreateInfoARM-nodeType-09963", device, create_info_loc,
                                 "Datagraph create info includes a node for optical flow, but there is no optical flow create info "
                                 "in the pNext chain.\n%s",
                                 PrintPNextChain(Struct::VkDataGraphPipelineSingleNodeCreateInfoARM, create_info.pNext).c_str());
            }
        }
        // common checks
        skip |= ValidateDataGraphPipelineCreateInfo(device, create_info, create_info_loc);

        if ((create_info.flags & VK_PIPELINE_CREATE_2_PROTECTED_ACCESS_ONLY_BIT_EXT) &&
            vku::FindStructInPNextChain<VkDataGraphPipelineNeuralStatisticsCreateInfoARM>(create_info.pNext)) {
                skip |= LogError("VUID-VkDataGraphPipelineCreateInfoARM-flags-09848", device, create_info_loc.dot(Field::flags),
                                 "(%s) contains VK_PIPELINE_CREATE_2_PROTECTED_ACCESS_ONLY_BIT_EXT, and a "
                                 "VkDataGraphPipelineNeuralStatisticsCreateInfoARM structure is "
                                 "present in the pNext chain.\n%s",
                                 string_VkPipelineCreateFlags2(create_info.flags).c_str(),
                                 PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, create_info.pNext).c_str());
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateGetDataGraphPipelinePropertiesARM(VkDevice device, const VkDataGraphPipelineInfoARM* pPipelineInfo,
                                                                  uint32_t propertiesCount,
                                                                  VkDataGraphPipelinePropertyQueryResultARM* pProperties,
                                                                  const ErrorObject& error_obj) const {
    bool skip = false;
    const auto pipeline_ptr = Get<vvl::Pipeline>(pPipelineInfo->dataGraphPipeline);
    ASSERT_AND_RETURN_SKIP(pipeline_ptr);

    if (VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_CREATE_INFO_ARM != pipeline_ptr->GetCreateInfoSType()) {
        skip |= LogError("VUID-VkDataGraphPipelineInfoARM-dataGraphPipeline-09803", pPipelineInfo->dataGraphPipeline,
                         error_obj.location.dot(Field::pPipelineInfo).dot(Field::dataGraphPipeline),
                         "was not created with vkCreateDataGraphPipelinesARM. The create info structure type was %s",
                         string_VkStructureType(pipeline_ptr->GetCreateInfoSType()));
    }
    for (uint32_t i = 0; i < propertiesCount; i++) {
        const VkDataGraphPipelinePropertyQueryResultARM& prop1 = pProperties[i];
        for (uint32_t j = i + 1; j < propertiesCount; j++) {
            const VkDataGraphPipelinePropertyQueryResultARM& prop2 = pProperties[j];
            if (prop1.property == prop2.property) {
                skip |= LogError("VUID-vkGetDataGraphPipelinePropertiesARM-pProperties-09889", device,
                                 error_obj.location.dot(Field::pProperties, i).dot(Field::property),
                                 "and pProperties[%" PRIu32 "].property are the same (%s).", j,
                                 string_VkDataGraphPipelinePropertyARM(prop1.property));
            }
        }

        if (prop1.property == VK_DATA_GRAPH_PIPELINE_PROPERTY_NEURAL_ACCELERATOR_STATISTICS_INFO_ARM) {
            auto ne_stats_info = vku::FindStructInPNextChain<VkDataGraphPipelineNeuralStatisticsCreateInfoARM>(
                pipeline_ptr->DataGraphCreateInfo().pNext);
            if (!ne_stats_info) {
                skip |= LogError(
                    "VUID-vkGetDataGraphPipelinePropertiesARM-pProperties-09856", pPipelineInfo->dataGraphPipeline,
                    error_obj.location.dot(Field::pPipelineInfo).dot(Field::dataGraphPipeline),
                    "was not created with VkDataGraphPipelineNeuralStatisticsCreateInfoARM in the pNext chain of the pipeline "
                    "create info.\n%s",
                    PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, pipeline_ptr->DataGraphCreateInfo().pNext).c_str());
            } else if (ne_stats_info->allowNeuralStatistics == VK_FALSE) {
                skip |= LogError(
                    "VUID-vkGetDataGraphPipelinePropertiesARM-pProperties-09856", pPipelineInfo->dataGraphPipeline,
                    error_obj.location.dot(Field::pPipelineInfo).dot(Field::dataGraphPipeline),
                    "was created with VkDataGraphPipelineNeuralStatisticsCreateInfoARM::allowNeuralStatistics set to VK_FALSE.");
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCreateDataGraphPipelineSessionARM(VkDevice device,
                                                                  const VkDataGraphPipelineSessionCreateInfoARM* pCreateInfo,
                                                                  const VkAllocationCallbacks* pAllocator,
                                                                  VkDataGraphPipelineSessionARM* pSession,
                                                                  const ErrorObject& error_obj) const {
    bool skip = false;
    const auto pipeline_ptr = Get<vvl::Pipeline>(pCreateInfo->dataGraphPipeline);
    ASSERT_AND_RETURN_SKIP(pipeline_ptr);

    if (VK_STRUCTURE_TYPE_DATA_GRAPH_PIPELINE_CREATE_INFO_ARM != pipeline_ptr->GetCreateInfoSType()) {
        skip |= LogError("VUID-VkDataGraphPipelineSessionCreateInfoARM-dataGraphPipeline-09781", pCreateInfo->dataGraphPipeline,
                         error_obj.location.dot(Field::pCreateInfo).dot(Field::dataGraphPipeline),
                         "was not created with vkCreateDataGraphPipelinesARM. The create info structure type was %s",
                         string_VkStructureType(pipeline_ptr->GetCreateInfoSType()));
        return skip;  // no point continuing if the pipeline isn't valid
    }

    auto ne_stats_create_info =
        vku::FindStructInPNextChain<VkDataGraphPipelineNeuralStatisticsCreateInfoARM>(pipeline_ptr->DataGraphCreateInfo().pNext);

    if (vku::FindStructInPNextChain<VkDataGraphPipelineSessionNeuralStatisticsCreateInfoARM>(pCreateInfo->pNext)) {
        if (!ne_stats_create_info) {
            skip |= LogError(
                "VUID-VkDataGraphPipelineSessionCreateInfoARM-pNext-09852", pCreateInfo->dataGraphPipeline,
                error_obj.location.dot(Field::pCreateInfo).dot(Field::dataGraphPipeline),
                "was not created with VkDataGraphPipelineNeuralStatisticsCreateInfoARM in the pNext chain of the pipeline create "
                "info.\n%s",
                PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, pipeline_ptr->DataGraphCreateInfo().pNext).c_str());
        } else if (ne_stats_create_info->allowNeuralStatistics == VK_FALSE) {
            skip |= LogError(
                "VUID-VkDataGraphPipelineSessionCreateInfoARM-pNext-09852", pCreateInfo->dataGraphPipeline,
                error_obj.location.dot(Field::pCreateInfo).dot(Field::dataGraphPipeline),
                "was created with VkDataGraphPipelineNeuralStatisticsCreateInfoARM::allowNeuralStatistics set to VK_FALSE.");
        }
    }

    if (pCreateInfo->flags & VK_DATA_GRAPH_PIPELINE_SESSION_CREATE_PROTECTED_BIT_ARM) {
        if (!enabled_features.protectedMemory) {
            skip |= LogError("VUID-VkDataGraphPipelineSessionCreateInfoARM-protectedMemory-09782", device,
                             error_obj.location.dot(Field::pCreateInfo).dot(Field::flags),
                             "(%s) contains VK_DATA_GRAPH_PIPELINE_SESSION_CREATE_PROTECTED_BIT_ARM but the protectedMemory "
                             "feature is not enabled",
                             string_VkDataGraphPipelineSessionCreateFlagsARM(pCreateInfo->flags).c_str());
        }

        if (ne_stats_create_info) {
            skip |= LogError(
                "VUID-VkDataGraphPipelineSessionCreateInfoARM-flags-09853", device, error_obj.location.dot(Field::flags),
                "(%s) contains VK_DATA_GRAPH_PIPELINE_SESSION_CREATE_PROTECTED_BIT_ARM, and a "
                "VkDataGraphPipelineNeuralStatisticsCreateInfoARM structure is "
                "present in the pNext chain of the pipeline create info.\n%s",
                string_VkDataGraphPipelineSessionCreateFlagsARM(pCreateInfo->flags).c_str(),
                PrintPNextChain(Struct::VkDataGraphPipelineCreateInfoARM, pipeline_ptr->DataGraphCreateInfo().pNext).c_str());
        }
    }

    return skip;
}

void CoreChecks::PostCallRecordGetDataGraphPipelineSessionBindPointRequirementsARM(
    VkDevice device, const VkDataGraphPipelineSessionBindPointRequirementsInfoARM* pInfo, uint32_t* pBindPointRequirementCount,
    VkDataGraphPipelineSessionBindPointRequirementARM* pBindPointRequirements, const RecordObject& record_obj) {
    if (record_obj.result != VK_SUCCESS) {
        return;
    }
    if (auto session_ptr = Get<vvl::DataGraphPipelineSession>(pInfo->session)) {
        if (pBindPointRequirements) {
            session_ptr->InitMemoryRequirements(device, pBindPointRequirements, *pBindPointRequirementCount);
        }
    }
}

bool CoreChecks::PreCallValidateGetDataGraphPipelineSessionMemoryRequirementsARM(
    VkDevice device, const VkDataGraphPipelineSessionMemoryRequirementsInfoARM* pInfo, VkMemoryRequirements2* pMemoryRequirements,
    const ErrorObject& error_obj) const {
    bool skip = false;
    auto session_ptr = Get<vvl::DataGraphPipelineSession>(pInfo->session);
    ASSERT_AND_RETURN_SKIP(session_ptr);
    auto& session = *session_ptr;
    const Location pinfo_loc = error_obj.location.dot(Field::pInfo);
    if (auto bpr = session.FindBindPointRequirement(pInfo->bindPoint)) {
        if (VK_DATA_GRAPH_PIPELINE_SESSION_BIND_POINT_TYPE_MEMORY_ARM != bpr->bindPointType) {
            skip |= LogError("VUID-vkGetDataGraphPipelineSessionMemoryRequirementsARM-bindPoint-09784", pInfo->session,
                             pinfo_loc.dot(Field::bindPoint),
                             "%s has type %s, expected VK_DATA_GRAPH_PIPELINE_SESSION_BIND_POINT_TYPE_MEMORY_ARM",
                             string_VkDataGraphPipelineSessionBindPointARM(pInfo->bindPoint),
                             string_VkDataGraphPipelineSessionBindPointTypeARM(bpr->bindPointType));
        }

        if (pInfo->objectIndex >= bpr->numObjects) {
            skip |= LogError(
                "VUID-VkDataGraphPipelineSessionMemoryRequirementsInfoARM-objectIndex-09855", pInfo->session,
                pinfo_loc.dot(Field::objectIndex),
                "(%" PRIu32
                ") must be less than the number of objects returned by vkGetDataGraphPipelineSessionBindPointRequirementsARM via "
                "VkDataGraphPipelineSessionBindPointRequirementARM::numObjects (%" PRIu32
                ") with VkDataGraphPipelineSessionMemoryRequirementsInfoARM::bindPoint equal to (%s)",
                pInfo->objectIndex, bpr->numObjects, string_VkDataGraphPipelineSessionBindPointARM(pInfo->bindPoint));
        }
    } else {
        skip |= LogError("VUID-vkGetDataGraphPipelineSessionMemoryRequirementsARM-bindPoint-09784", pInfo->session,
                         pinfo_loc.dot(Field::bindPoint), "(%s) not found in session memory requirements",
                         string_VkDataGraphPipelineSessionBindPointARM(pInfo->bindPoint));
    }

    return skip;
}
bool CoreChecks::PreCallValidateDestroyDataGraphPipelineSessionARM(VkDevice device, VkDataGraphPipelineSessionARM session,
                                                                   const VkAllocationCallbacks* pAllocator,
                                                                   const ErrorObject& error_obj) const {
    bool skip = false;
    if (auto session_state = Get<vvl::DataGraphPipelineSession>(session)) {
        skip |= ValidateObjectNotInUse(session_state.get(), error_obj.location,
                                       "VUID-vkDestroyDataGraphPipelineSessionARM-session-09793");
    }
    return skip;
}

bool CoreChecks::ValidateResourceInfoImageLayouts(const LastBound& last_bound_state, const LogObjectList& obj_list,
                                                  const ErrorObject& error_obj) const {
    bool skip = false;

    const vku::safe_VkDataGraphPipelineCreateInfoARM data_graph_ci = last_bound_state.pipeline_state->DataGraphCreateInfo();

    const vku::safe_VkDataGraphPipelineResourceInfoARM* data_graph_resource_infos = data_graph_ci.pResourceInfos;

    for (uint32_t res_idx = 0; res_idx < data_graph_ci.resourceInfoCount; ++res_idx) {
        const vku::safe_VkDataGraphPipelineResourceInfoARM& data_graph_ri = data_graph_resource_infos[res_idx];

        // No descriptor set, caught by earlier VU
        if (data_graph_ri.descriptorSet >= last_bound_state.ds_slots.size()) {
            continue;
        }

        const LastBound::DescriptorSetSlot& ds_slot = last_bound_state.ds_slots.at(data_graph_ri.descriptorSet);

        if (!ds_slot.ds_state) {
            continue;
        }

        const uint32_t binding_descriptor_count = ds_slot.ds_state->GetBinding(data_graph_ri.binding)->count;

        for (uint32_t desc_idx = 0; desc_idx < binding_descriptor_count; ++desc_idx) {
            const vvl::Descriptor* descriptor = ds_slot.ds_state->GetDescriptorFromBinding(data_graph_ri.binding, desc_idx);

            if (vvl::DescriptorClass::Image != descriptor->GetClass() &&
                vvl::DescriptorClass::ImageSampler != descriptor->GetClass()) {
                continue;
            }

            const auto* ri_image_layout =
                vku::FindStructInPNextChain<VkDataGraphPipelineResourceInfoImageLayoutARM>(data_graph_ri.pNext);

            if (!enabled_features.unifiedImageLayouts && !ri_image_layout) {
                const std::string field =
                    error_obj.location.dot(Struct::VkDataGraphPipelineCreateInfoARM, Field::pResourceInfos, res_idx).Fields();

                skip |= LogError("VUID-VkDataGraphPipelineResourceInfoARM-descriptorSet-09962",
                                 LogObjectList(obj_list, ds_slot.ds_state->VkHandle()), error_obj.location,
                                 "VkDataGraphPipelineCreateInfoARM::%s does not contain a "
                                 "VkDataGraphPipelineResourceInfoImageLayoutARM structure in its pNext chain but the "
                                 "unifiedImageLayouts feature is not enabled.\n%s.",
                                 field.c_str(),
                                 PrintPNextChain(Struct::VkDataGraphPipelineResourceInfoARM, data_graph_ri.pNext).c_str());
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidateOpticalFlowImageLayouts(const LastBound& last_bound_state,
                                                 const VkDataGraphPipelineSingleNodeCreateInfoARM* single_node_ci,
                                                 const LogObjectList& obj_list, const ErrorObject& error_obj) const {
    bool skip = false;

    const vku::safe_VkDataGraphPipelineCreateInfoARM data_graph_ci = last_bound_state.pipeline_state->DataGraphCreateInfo();

    const vku::safe_VkDataGraphPipelineResourceInfoARM* data_graph_resource_infos = data_graph_ci.pResourceInfos;

    for (uint32_t con = 0; con < single_node_ci->connectionCount; ++con) {
        const VkDataGraphPipelineSingleNodeConnectionARM& connection = single_node_ci->pConnections[con];

        // No descriptor set, caught by earlier VU
        if (connection.set >= last_bound_state.ds_slots.size()) {
            continue;
        }

        const LastBound::DescriptorSetSlot& ds_slot = last_bound_state.ds_slots.at(connection.set);

        if (!ds_slot.ds_state) {
            continue;
        }

        const uint32_t binding_descriptor_count = ds_slot.ds_state->GetBinding(connection.binding)->count;

        for (uint32_t desc_idx = 0; desc_idx < binding_descriptor_count; ++desc_idx) {
            const vvl::Descriptor* descriptor = ds_slot.ds_state->GetDescriptorFromBinding(connection.binding, desc_idx);

            if (vvl::DescriptorClass::Image != descriptor->GetClass() &&
                vvl::DescriptorClass::ImageSampler != descriptor->GetClass()) {
                continue;
            }

            const auto* image_descriptor = static_cast<const vvl::ImageDescriptor*>(descriptor);

            for (uint32_t res_idx = 0; res_idx < data_graph_ci.resourceInfoCount; ++res_idx) {
                const vku::safe_VkDataGraphPipelineResourceInfoARM& data_graph_ri = data_graph_resource_infos[res_idx];

                if (connection.set != data_graph_ri.descriptorSet || connection.binding != data_graph_ri.binding) {
                    continue;
                }

                const auto* ri_image_layout =
                    vku::FindStructInPNextChain<VkDataGraphPipelineResourceInfoImageLayoutARM>(data_graph_ri.pNext);

                if (ri_image_layout && (image_descriptor->GetImageLayout() != ri_image_layout->layout)) {
                    const bool invalid_layout =
                        !enabled_features.unifiedImageLayouts || (image_descriptor->GetImageLayout() != VK_IMAGE_LAYOUT_GENERAL &&
                                                                  ri_image_layout->layout != VK_IMAGE_LAYOUT_GENERAL);
                    if (!invalid_layout) {
                        continue;
                    }

                    std::ostringstream ss;
                    if (enabled_features.unifiedImageLayouts) {
                        ss << "The unifiedImageLayouts feature is enabled but ";
                    } else {
                        ss << "The unifiedImageLayouts feature is not enabled and ";
                    }

                    ss << "VkDataGraphPipelineSingleNodeCreateInfoARM::"
                       << error_obj.location.dot(Struct::VkDataGraphPipelineCreateInfoARM, Field::pConnections, con).Fields()
                       << " (set " << connection.set << ", binding " << connection.binding << ") references "
                       << FormatHandle(image_descriptor->GetImageView()) << " with "
                       << string_VkImageLayout(image_descriptor->GetImageLayout()) << " and does not match "
                       << "VkDataGraphPipelineCreateInfoARM::"
                       << error_obj.location.dot(Struct::VkDataGraphPipelineCreateInfoARM, Field::pResourceInfos, res_idx)
                              .pNext(Struct::VkDataGraphPipelineResourceInfoImageLayoutARM)
                              .Fields()
                       << " that has layout " << string_VkImageLayout(ri_image_layout->layout);

                    if (enabled_features.unifiedImageLayouts) {
                        ss << ", nor is VK_IMAGE_LAYOUT_GENERAL.";
                    }
                    skip |= LogError("VUID-vkCmdDispatchDataGraphARM-nodeType-09981",
                                     LogObjectList(obj_list, ds_slot.ds_state->VkHandle(), image_descriptor->GetImageView()),
                                     error_obj.location, "%s", ss.str().c_str());
                }
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdDispatchDataGraphARM(VkCommandBuffer commandBuffer, VkDataGraphPipelineSessionARM session,
                                                        const VkDataGraphPipelineDispatchInfoARM* pInfo,
                                                        const ErrorObject& error_obj) const {
    bool skip = false;
    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    const auto& last_bound_state = cb_state.GetLastBoundDataGraph();
    skip |= ValidateActionState(last_bound_state, error_obj.location);

    const auto session_state_ptr = Get<vvl::DataGraphPipelineSession>(session);
    ASSERT_AND_RETURN_SKIP(session_state_ptr);
    const auto& session_state = *session_state_ptr;
    const auto& bound_memory_map = session_state.BoundMemoryMap();
    const LogObjectList& objlist = LogObjectList(commandBuffer, session);
    for (const auto& bpr : session_state.BindPointReqs()) {
        /* bpr: requirement; bound_memory_map: actually bound */
        size_t n_bound =
            bound_memory_map.find(bpr.bindPoint) == bound_memory_map.end() ? 0 : bound_memory_map.at(bpr.bindPoint).size();
        if (bpr.numObjects != n_bound) {
            skip |= LogError("VUID-vkCmdDispatchDataGraphARM-session-09796", objlist, error_obj.location,
                             "%zu objects bound at bind point %s, required numObjects %" PRIu32 "; session %s.", n_bound,
                             string_VkDataGraphPipelineSessionBindPointARM(bpr.bindPoint), bpr.numObjects,
                             FormatHandle(session_state).c_str());
        }
        if (n_bound > 0) {
            for (const auto& binding : bound_memory_map.at(bpr.bindPoint)) {
                skip |= VerifyBoundMemoryIsValid(binding.memory_state.get(), objlist, session_state.Handle(), error_obj.location,
                                                 "VUID-vkCmdDispatchDataGraphARM-session-09796");
            }
        }
    }

    // if the pipeline is NULL, skip is already false; otherwise, more checks
    if (!last_bound_state.pipeline_state) {
        return skip;
    }

    const VkPipeline cb_pipeline = last_bound_state.pipeline_state->VkHandle();
    if (session_state.create_info.dataGraphPipeline != cb_pipeline) {
        skip |= LogError(
            "VUID-vkCmdDispatchDataGraphARM-dataGraphPipeline-09951",
            LogObjectList(objlist, cb_pipeline, session_state.create_info.dataGraphPipeline), error_obj.location,
            "The pipeline bound to the command buffer (%s) is different from the pipeline bound to the session (%s); session %s.",
            FormatHandle(cb_pipeline).c_str(), FormatHandle(session_state.create_info.dataGraphPipeline).c_str(),
            FormatHandle(session_state).c_str());
    }

    skip |=
        ValidateDataGraphOperations(*last_bound_state.pipeline_state, cb_state.command_pool.queueFamilyIndex, error_obj.location);

    skip |= ValidateResourceInfoImageLayouts(last_bound_state, objlist, error_obj);

    const vku::safe_VkDataGraphPipelineCreateInfoARM data_graph_ci = last_bound_state.pipeline_state->DataGraphCreateInfo();

    const auto* single_node_ci = vku::FindStructInPNextChain<VkDataGraphPipelineSingleNodeCreateInfoARM>(data_graph_ci.pNext);

    const auto* optical_flow_di =
        pInfo ? vku::FindStructInPNextChain<VkDataGraphPipelineOpticalFlowDispatchInfoARM>(pInfo->pNext) : nullptr;

    if (single_node_ci && (VK_DATA_GRAPH_PIPELINE_NODE_TYPE_OPTICAL_FLOW_ARM == single_node_ci->nodeType)) {
        skip |= ValidateOpticalFlowImageLayouts(last_bound_state, single_node_ci, objlist, error_obj);
    } else if (optical_flow_di) {
        skip |= LogError(
            "VUID-vkCmdDispatchDataGraphARM-nodeType-09980", LogObjectList(objlist, cb_pipeline), error_obj.location,
            "Call to dispatch the pipeline with optical flow info, but it was not created with optical flow node info.");
    }

    if (optical_flow_di) {
        if (const auto* optical_flow_ci =
                vku::FindStructInPNextChain<VkDataGraphPipelineOpticalFlowCreateInfoARM>(data_graph_ci.pNext)) {
            if (optical_flow_di->meanFlowL1NormHint != 0 &&
                optical_flow_di->meanFlowL1NormHint > std::max(optical_flow_ci->width, optical_flow_ci->height)) {
                skip |= LogError("VUID-VkDataGraphPipelineOpticalFlowDispatchInfoARM-meanFlowL1NormHint-09976", objlist,
                                 error_obj.location.dot(Field::pInfo)
                                     .pNext(Struct::VkDataGraphPipelineOpticalFlowDispatchInfoARM, Field::meanFlowL1NormHint),
                                 "(%" PRIu32 ") is greater than the maximum of the width (%" PRIu32 ") or height (%" PRIu32
                                 ") of the input image.",
                                 optical_flow_di->meanFlowL1NormHint, optical_flow_ci->width, optical_flow_ci->height);
            }
        }

        constexpr VkDataGraphOpticalFlowExecuteFlagsARM mask =
            VK_DATA_GRAPH_OPTICAL_FLOW_EXECUTE_INPUT_UNCHANGED_BIT_ARM |
            VK_DATA_GRAPH_OPTICAL_FLOW_EXECUTE_REFERENCE_UNCHANGED_BIT_ARM |
            VK_DATA_GRAPH_OPTICAL_FLOW_EXECUTE_INPUT_IS_PREVIOUS_REFERENCE_BIT_ARM |
            VK_DATA_GRAPH_OPTICAL_FLOW_EXECUTE_REFERENCE_IS_PREVIOUS_INPUT_BIT_ARM;

        if ((optical_flow_di->flags & mask) &&
            !(session_state.create_info.flags & VK_DATA_GRAPH_PIPELINE_SESSION_CREATE_OPTICAL_FLOW_CACHE_BIT_ARM)) {
            skip |= LogError(
                "VUID-vkCmdDispatchDataGraphARM-pInfo-09964", objlist,
                error_obj.location.dot(Field::pInfo).pNext(Struct::VkDataGraphPipelineOpticalFlowDispatchInfoARM, Field::flags),
                "contains disallowed bits (%s).",
                string_VkDataGraphOpticalFlowExecuteFlagsARM(optical_flow_di->flags & mask).c_str());
        }
    }

    return skip;
}
