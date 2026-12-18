/* Copyright (c) 2024-2026 The Khronos Group Inc.
 * Copyright (c) 2024-2026 LunarG, Inc.
 * Copyright (c) 2024-2026 Advanced Micro Devices, Inc. All rights reserved.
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
#include "sl_vuid_maps.h"
#include "error_message/error_location.h"
#include <map>

namespace vvl {

const std::string& GetPipelineBinaryInfoVUID(const Location& loc, PipelineBinaryInfoError error) {
    static const std::map<PipelineBinaryInfoError, std::array<Entry, 4>> errors{
        {PipelineBinaryInfoError::PNext_09616,
         {{
             {Key(Func::vkCreateGraphicsPipelines), "VUID-vkCreateGraphicsPipelines-pNext-09616"},
             {Key(Func::vkCreateRayTracingPipelinesKHR), "VUID-vkCreateRayTracingPipelinesKHR-pNext-09616"},
             {Key(Func::vkCreateExecutionGraphPipelinesAMDX), "VUID-vkCreateExecutionGraphPipelinesAMDX-pNext-09616"},
             {Key(Func::vkCreateComputePipelines), "VUID-vkCreateComputePipelines-pNext-09616"},
         }}},
        {PipelineBinaryInfoError::BinaryCount_09620,
         {{
             {Key(Func::vkCreateGraphicsPipelines), "VUID-vkCreateGraphicsPipelines-binaryCount-09620"},
             {Key(Func::vkCreateRayTracingPipelinesKHR), "VUID-vkCreateRayTracingPipelinesKHR-binaryCount-09620"},
             {Key(Func::vkCreateExecutionGraphPipelinesAMDX), "VUID-vkCreateExecutionGraphPipelinesAMDX-binaryCount-09620"},
             {Key(Func::vkCreateComputePipelines), "VUID-vkCreateComputePipelines-binaryCount-09620"},
         }}},
        {PipelineBinaryInfoError::BinaryCount_09621,
         {{
             {Key(Func::vkCreateGraphicsPipelines), "VUID-vkCreateGraphicsPipelines-binaryCount-09621"},
             {Key(Func::vkCreateRayTracingPipelinesKHR), "VUID-vkCreateRayTracingPipelinesKHR-binaryCount-09621"},
             {Key(Func::vkCreateExecutionGraphPipelinesAMDX), "VUID-vkCreateExecutionGraphPipelinesAMDX-binaryCount-09621"},
             {Key(Func::vkCreateComputePipelines), "VUID-vkCreateComputePipelines-binaryCount-09621"},
         }}},
        {PipelineBinaryInfoError::BinaryCount_09622,
         {{
             {Key(Func::vkCreateGraphicsPipelines), "VUID-vkCreateGraphicsPipelines-binaryCount-09622"},
             {Key(Func::vkCreateRayTracingPipelinesKHR), "VUID-vkCreateRayTracingPipelinesKHR-binaryCount-09622"},
             {Key(Func::vkCreateExecutionGraphPipelinesAMDX), "VUID-vkCreateExecutionGraphPipelinesAMDX-binaryCount-09622"},
             {Key(Func::vkCreateComputePipelines), "VUID-vkCreateComputePipelines-binaryCount-09622"},
         }}},
    };

    const auto& result = FindVUID(error, loc, errors);
    assert(!result.empty());
    if (result.empty()) {
        static const std::string unhandled("UNASSIGNED-Stateless-unhandled-pipelinebinaryinfo-error");
        return unhandled;
    }
    return result;
}

// clang-format off
const char *GetPipelineCreateFlagVUID(const Location &loc, PipelineCreateFlagError error) {
    switch (error) {
        case PipelineCreateFlagError::CacheControl_02878:
            return
                loc.function == Func::vkCreateGraphicsPipelines       ? "VUID-VkGraphicsPipelineCreateInfo-pipelineCreationCacheControl-02878" :
                loc.function == Func::vkCreateComputePipelines        ? "VUID-VkComputePipelineCreateInfo-pipelineCreationCacheControl-02878" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR  ? "VUID-VkRayTracingPipelineCreateInfoKHR-pipelineCreationCacheControl-02878" :
                loc.function == Func::vkCreateDataGraphPipelinesARM   ? "VUID-VkDataGraphPipelineCreateInfoARM-pipelineCreationCacheControl-09871" :
                kVUIDUndefined;
        case PipelineCreateFlagError::Shader64BitIndexing_11798:
            return
                loc.function == Func::vkCreateGraphicsPipelines       ? "VUID-VkGraphicsPipelineCreateInfo-flags-11798" :
                loc.function == Func::vkCreateComputePipelines        ? "VUID-VkComputePipelineCreateInfo-flags-11798" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR  ? "VUID-VkRayTracingPipelineCreateInfoKHR-flags-11798" :
                // TODO - Missing vkCreateDataGraphPipelinesARM
                kVUIDUndefined;
        case PipelineCreateFlagError::ProtectedAccess_07368:
            return
                loc.function == Func::vkCreateGraphicsPipelines       ? "VUID-VkGraphicsPipelineCreateInfo-pipelineProtectedAccess-07368" :
                loc.function == Func::vkCreateComputePipelines        ? "VUID-VkComputePipelineCreateInfo-pipelineProtectedAccess-07368" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR  ? "VUID-VkRayTracingPipelineCreateInfoKHR-pipelineProtectedAccess-07368" :
                loc.function == Func::vkCreateDataGraphPipelinesARM   ? "VUID-VkDataGraphPipelineCreateInfoARM-pipelineProtectedAccess-09772" :
                kVUIDUndefined;
        case PipelineCreateFlagError::ProtectedAccess_07369:
            return
                loc.function == Func::vkCreateGraphicsPipelines       ? "VUID-VkGraphicsPipelineCreateInfo-flags-07369" :
                loc.function == Func::vkCreateComputePipelines        ? "VUID-VkComputePipelineCreateInfo-flags-07369" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR  ? "VUID-VkRayTracingPipelineCreateInfoKHR-flags-07369" :
                loc.function == Func::vkCreateDataGraphPipelinesARM   ? "VUID-VkDataGraphPipelineCreateInfoARM-flags-09773" :
                kVUIDUndefined;
        case PipelineCreateFlagError::PNext_09617:
            return
                loc.function == Func::vkCreateGraphicsPipelines       ? "VUID-vkCreateGraphicsPipelines-pNext-09617" :
                loc.function == Func::vkCreateComputePipelines        ? "VUID-vkCreateComputePipelines-pNext-09617" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR  ? "VUID-vkCreateRayTracingPipelinesKHR-pNext-09617" :
                kVUIDUndefined;
        case PipelineCreateFlagError::Flags_11311:
            return
                loc.function == Func::vkCreateGraphicsPipelines       ? "VUID-VkGraphicsPipelineCreateInfo-flags-11311" :
                loc.function == Func::vkCreateComputePipelines        ? "VUID-VkComputePipelineCreateInfo-flags-11311" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR  ? "VUID-VkRayTracingPipelineCreateInfoKHR-flags-11311" :
                kVUIDUndefined;
        case PipelineCreateFlagError::Flags_11367:
            return
                // vkCreateGraphicsPipelines not used
                loc.function == Func::vkCreateComputePipelines        ? "VUID-VkComputePipelineCreateInfo-None-11367" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR  ? "VUID-VkRayTracingPipelineCreateInfoKHR-None-11369" :
                kVUIDUndefined;
    }
    return "UNASSIGNED-CoreChecks-unhandled-pipeline-create-flags";
}
// clang-format on

const char* GetAddressFlagVUID(const Location& loc, AddressFlagError error) {
    if (error == AddressFlagError::AliasesStorageBuffer_13100) {
        switch (loc.function) {
            case Func::vkCreateAccelerationStructure2KHR:
                return "VUID-VkAccelerationStructureCreateInfo2KHR-addressFlags-13100";
            case Func::vkCmdBindIndexBuffer3KHR:
                return "VUID-VkBindIndexBuffer3InfoKHR-addressFlags-13100";
            case Func::vkCmdBindVertexBuffers3KHR:
                return "VUID-VkBindVertexBuffer3InfoKHR-addressFlags-13100";
            case Func::vkCmdBindTransformFeedbackBuffers2EXT:
            case Func::vkCmdBeginTransformFeedback2EXT:
            case Func::vkCmdEndTransformFeedback2EXT:
            case Func::vkCmdDrawIndirectByteCount2EXT:
                return "VUID-VkBindTransformFeedbackBuffer2InfoEXT-addressFlags-13100";
            case Func::vkCmdBeginConditionalRendering2EXT:
                return "VUID-VkConditionalRenderingBeginInfo2EXT-addressFlags-13100";
            case Func::vkCmdCopyMemoryToImageKHR:
            case Func::vkCmdCopyImageToMemoryKHR:
                return "VUID-VkDeviceMemoryImageCopyKHR-addressFlags-13100";
            case Func::vkCmdDispatchIndirect2KHR:
                return "VUID-VkDispatchIndirect2InfoKHR-addressFlags-13100";
            case Func::vkCmdWriteMarkerToMemoryAMD:
                return "VUID-VkMemoryMarkerInfoAMD-dstFlags-13100";
            case Func::vkCmdCopyQueryPoolResultsToMemoryKHR:
                return "VUID-vkCmdCopyQueryPoolResultsToMemoryKHR-dstFlags-13100";
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-dstFlags-13100";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-dstFlags-13100";
            case Func::vkCmdDrawIndirect2KHR:
            case Func::vkCmdDrawIndexedIndirect2KHR:
            case Func::vkCmdDrawMeshTasksIndirect2EXT:
                return "VUID-VkDrawIndirect2InfoKHR-addressFlags-13100";
            case Func::vkCmdDrawIndirectCount2KHR:
            case Func::vkCmdDrawIndexedIndirectCount2KHR:
            case Func::vkCmdDrawMeshTasksIndirectCount2EXT:
                return (loc.field == Field::addressFlags) ? "VUID-VkDrawIndirectCount2InfoKHR-addressFlags-13100"
                                                          : "VUID-VkDrawIndirectCount2InfoKHR-countAddressFlags-13100";
            case Func::vkCmdPipelineBarrier2KHR:
            case Func::vkCmdPipelineBarrier2:
                return "VUID-VkMemoryRangeBarrierKHR-addressFlags-13100";
            case Func::vkCmdCopyMemoryKHR:
                return (loc.field == Field::srcFlags) ? "VUID-VkDeviceMemoryCopyKHR-srcFlags-13100"
                                                      : "VUID-VkDeviceMemoryCopyKHR-dstFlags-13100";
            default:
                break;
        }
    } else if (error == AddressFlagError::AliasesTransformFeedback_13101) {
        switch (loc.function) {
            case Func::vkCreateAccelerationStructure2KHR:
                return "VUID-VkAccelerationStructureCreateInfo2KHR-addressFlags-13101";
            case Func::vkCmdBindIndexBuffer3KHR:
                return "VUID-VkBindIndexBuffer3InfoKHR-addressFlags-13101";
            case Func::vkCmdBindVertexBuffers3KHR:
                return "VUID-VkBindVertexBuffer3InfoKHR-addressFlags-13101";
            case Func::vkCmdBindTransformFeedbackBuffers2EXT:
            case Func::vkCmdBeginTransformFeedback2EXT:
            case Func::vkCmdEndTransformFeedback2EXT:
            case Func::vkCmdDrawIndirectByteCount2EXT:
                return "VUID-VkBindTransformFeedbackBuffer2InfoEXT-addressFlags-13101";
            case Func::vkCmdBeginConditionalRendering2EXT:
                return "VUID-VkConditionalRenderingBeginInfo2EXT-addressFlags-13101";
            case Func::vkCmdCopyMemoryToImageKHR:
            case Func::vkCmdCopyImageToMemoryKHR:
                return "VUID-VkDeviceMemoryImageCopyKHR-addressFlags-13101";
            case Func::vkCmdDispatchIndirect2KHR:
                return "VUID-VkDispatchIndirect2InfoKHR-addressFlags-13101";
            case Func::vkCmdWriteMarkerToMemoryAMD:
                return "VUID-VkMemoryMarkerInfoAMD-dstFlags-13101";
            case Func::vkCmdCopyQueryPoolResultsToMemoryKHR:
                return "VUID-vkCmdCopyQueryPoolResultsToMemoryKHR-dstFlags-13101";
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-dstFlags-13101";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-dstFlags-13101";
            case Func::vkCmdDrawIndirect2KHR:
            case Func::vkCmdDrawIndexedIndirect2KHR:
            case Func::vkCmdDrawMeshTasksIndirect2EXT:
                return "VUID-VkDrawIndirect2InfoKHR-addressFlags-13101";
            case Func::vkCmdDrawIndirectCount2KHR:
            case Func::vkCmdDrawIndexedIndirectCount2KHR:
            case Func::vkCmdDrawMeshTasksIndirectCount2EXT:
                return (loc.field == Field::addressFlags) ? "VUID-VkDrawIndirectCount2InfoKHR-addressFlags-13101"
                                                          : "VUID-VkDrawIndirectCount2InfoKHR-countAddressFlags-13101";
            case Func::vkCmdPipelineBarrier2KHR:
            case Func::vkCmdPipelineBarrier2:
                return "VUID-VkMemoryRangeBarrierKHR-addressFlags-13101";
            case Func::vkCmdCopyMemoryKHR:
                return (loc.field == Field::srcFlags) ? "VUID-VkDeviceMemoryCopyKHR-srcFlags-13101"
                                                      : "VUID-VkDeviceMemoryCopyKHR-dstFlags-13101";
            default:
                break;
        }
    }
    assert(false);
    return "UNASSIGNED-Stateless-unhandled-addressFlags";
}

const char* GetShaderBindingTableVUID(const Location& table_loc, ShaderBindingTableError error) {
    const bool indirect = table_loc.function == Func::vkCmdTraceRaysIndirectKHR;
    switch (error) {
        case ShaderBindingTableError::StrideAlignment:
            switch (table_loc.field) {
                case Field::pMissShaderBindingTable:
                    return indirect ? "VUID-vkCmdTraceRaysIndirectKHR-stride-03686" : "VUID-vkCmdTraceRaysKHR-stride-03686";
                case Field::pHitShaderBindingTable:
                    return indirect ? "VUID-vkCmdTraceRaysIndirectKHR-stride-03690" : "VUID-vkCmdTraceRaysKHR-stride-03690";
                case Field::pCallableShaderBindingTable:
                    return indirect ? "VUID-vkCmdTraceRaysIndirectKHR-stride-03694" : "VUID-vkCmdTraceRaysKHR-stride-03694";
                default:
                    break;
            }
            break;
        case ShaderBindingTableError::StrideMax:
            switch (table_loc.field) {
                case Field::pMissShaderBindingTable:
                    return indirect ? "VUID-vkCmdTraceRaysIndirectKHR-stride-04029" : "VUID-vkCmdTraceRaysKHR-stride-04029";
                case Field::pHitShaderBindingTable:
                    return indirect ? "VUID-vkCmdTraceRaysIndirectKHR-stride-04035" : "VUID-vkCmdTraceRaysKHR-stride-04035";
                case Field::pCallableShaderBindingTable:
                    return indirect ? "VUID-vkCmdTraceRaysIndirectKHR-stride-04041" : "VUID-vkCmdTraceRaysKHR-stride-04041";
                default:
                    break;
            }
            break;
        case ShaderBindingTableError::AddressAlignment:
            switch (table_loc.field) {
                case Field::pMissShaderBindingTable:
                    return indirect ? "VUID-vkCmdTraceRaysIndirectKHR-pMissShaderBindingTable-03685"
                                    : "VUID-vkCmdTraceRaysKHR-pMissShaderBindingTable-03685";
                case Field::pHitShaderBindingTable:
                    return indirect ? "VUID-vkCmdTraceRaysIndirectKHR-pHitShaderBindingTable-03689"
                                    : "VUID-vkCmdTraceRaysKHR-pHitShaderBindingTable-03689";
                case Field::pCallableShaderBindingTable:
                    return indirect ? "VUID-vkCmdTraceRaysIndirectKHR-pCallableShaderBindingTable-03693"
                                    : "VUID-vkCmdTraceRaysKHR-pCallableShaderBindingTable-03693";
                default:
                    break;
            }
            break;
    }
    assert(false);
    return "UNASSIGNED-Stateless-unhandled-shader-binding-table";
}

const char* GetRect2DOffsetVUID(const Location& loc, Rect2DOffsetError error) {
    switch (loc.function) {
        case Func::vkCmdSetScissor:
            switch (error) {
                case Rect2DOffsetError::Negative:
                    return "VUID-vkCmdSetScissor-x-00595";
                case Rect2DOffsetError::OverflowX:
                    return "VUID-vkCmdSetScissor-offset-00596";
                case Rect2DOffsetError::OverflowY:
                    return "VUID-vkCmdSetScissor-offset-00597";
            }
            break;
        case Func::vkCmdSetScissorWithCount:
        case Func::vkCmdSetScissorWithCountEXT:
            switch (error) {
                case Rect2DOffsetError::Negative:
                    return "VUID-vkCmdSetScissorWithCount-x-03399";
                case Rect2DOffsetError::OverflowX:
                    return "VUID-vkCmdSetScissorWithCount-offset-03400";
                case Rect2DOffsetError::OverflowY:
                    return "VUID-vkCmdSetScissorWithCount-offset-03401";
            }
            break;
        case Func::vkCmdSetDiscardRectangleEXT:
            switch (error) {
                case Rect2DOffsetError::Negative:
                    return "VUID-vkCmdSetDiscardRectangleEXT-x-00587";
                case Rect2DOffsetError::OverflowX:
                    return "VUID-vkCmdSetDiscardRectangleEXT-offset-00588";
                case Rect2DOffsetError::OverflowY:
                    return "VUID-vkCmdSetDiscardRectangleEXT-offset-00589";
            }
            break;
        case Func::vkCmdSetExclusiveScissorNV:
            switch (error) {
                case Rect2DOffsetError::Negative:
                    return "VUID-vkCmdSetExclusiveScissorNV-x-02037";
                case Rect2DOffsetError::OverflowX:
                    return "VUID-vkCmdSetExclusiveScissorNV-offset-02038";
                case Rect2DOffsetError::OverflowY:
                    return "VUID-vkCmdSetExclusiveScissorNV-offset-02039";
            }
            break;
        case Func::vkCreateGraphicsPipelines:
            switch (error) {
                case Rect2DOffsetError::Negative:
                    return "VUID-VkPipelineViewportStateCreateInfo-x-02821";
                case Rect2DOffsetError::OverflowX:
                    return "VUID-VkPipelineViewportStateCreateInfo-offset-02822";
                case Rect2DOffsetError::OverflowY:
                    return "VUID-VkPipelineViewportStateCreateInfo-offset-02823";
            }
            break;
        default:
            break;
    }
    assert(false);
    return "UNASSIGNED-Stateless-unhandled-rect2d-offset";
}
}  // namespace vvl
