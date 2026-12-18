/* Copyright (c) 2024-2026 The Khronos Group Inc.
 * Copyright (c) 2024-2026 Valve Corporation
 * Copyright (c) 2024-2026 LunarG, Inc.
 * Copyright (c) 2025 Arm Limited.
 * Modifications Copyright (C) 2025-2026 Advanced Micro Devices, Inc. All rights reserved.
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
#include "cc_vuid_maps.h"
#include "containers/container_utils.h"
#include "drawdispatch/drawdispatch_vuids.h"
#include "error_message/error_location.h"
#include "error_message/logging.h"
#include "generated/error_location_helper.h"
#include <map>

namespace vvl {

const std::string& GetCopyBufferImageDeviceVUID(const Location& loc, CopyError error) {
    static const std::map<CopyError, std::array<Entry, 5>> errors{
        {CopyError::TexelBlockSize_07975,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-07975"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-07975"},
             {Key(Func::vkCmdCopyBufferToImage2), "VUID-VkCopyBufferToImageInfo2-dstImage-07975"},
             {Key(Func::vkCmdCopyImageToBuffer2), "VUID-VkCopyImageToBufferInfo2-srcImage-07975"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-13029"},
         }}},
        {CopyError::MultiPlaneCompatible_07976,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-07976"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-07976"},
             {Key(Func::vkCmdCopyBufferToImage2), "VUID-VkCopyBufferToImageInfo2-dstImage-07976"},
             {Key(Func::vkCmdCopyImageToBuffer2), "VUID-VkCopyImageToBufferInfo2-srcImage-07976"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-13030"},
         }}},
        {CopyError::TransferGranularity_07747,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-imageOffset-07738"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-imageOffset-07747"},
             {Key(Func::vkCmdCopyBufferToImage2), "VUID-vkCmdCopyBufferToImage2-imageOffset-07738"},
             {Key(Func::vkCmdCopyImageToBuffer2), "VUID-vkCmdCopyImageToBuffer2-imageOffset-07747"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), kVUIDUndefined},  // Not possible to hit with entrypoint
         }}},
        {CopyError::BufferOffset_07737,
         {{
             // was split up in 1.3.236 spec (internal MR 5371)
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-commandBuffer-07737"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-commandBuffer-07746"},
             {Key(Func::vkCmdCopyBufferToImage2), "VUID-vkCmdCopyBufferToImage2-commandBuffer-07737"},
             {Key(Func::vkCmdCopyImageToBuffer2), "VUID-vkCmdCopyImageToBuffer2-commandBuffer-07746"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), kVUIDUndefined},  // Not possible to hit with entrypoint
         }}},
        {CopyError::BufferOffset_07978,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-07978"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-07978"},
             {Key(Func::vkCmdCopyBufferToImage2), "VUID-VkCopyBufferToImageInfo2-dstImage-07978"},
             {Key(Func::vkCmdCopyImageToBuffer2), "VUID-VkCopyImageToBufferInfo2-srcImage-07978"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), kVUIDUndefined},  // Not possible to hit with entrypoint
         }}},
        {CopyError::MemoryOverlap_00173,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-pRegions-00173"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-pRegions-00184"},
             {Key(Func::vkCmdCopyBufferToImage2), "VUID-VkCopyBufferToImageInfo2-pRegions-00173"},
             {Key(Func::vkCmdCopyImageToBuffer2), "VUID-VkCopyImageToBufferInfo2-pRegions-00184"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), kVUIDUndefined},  // Not possible to hit with entrypoint
         }}},
        {CopyError::ImageExtentWidthZero_06659,
         {{
             {Key(Struct::VkBufferImageCopy), "VUID-VkBufferImageCopy-imageExtent-06659"},
             {Key(Struct::VkBufferImageCopy2), "VUID-VkBufferImageCopy2-imageExtent-06659"},
             {Key(Struct::VkMemoryToImageCopy), "VUID-VkMemoryToImageCopy-imageExtent-06659"},
             {Key(Struct::VkImageToMemoryCopy), "VUID-VkImageToMemoryCopy-imageExtent-06659"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), "VUID-VkDeviceMemoryImageCopyKHR-imageExtent-06659"},
         }}},
        {CopyError::ImageExtentHeightZero_06660,
         {{
             {Key(Struct::VkBufferImageCopy), "VUID-VkBufferImageCopy-imageExtent-06660"},
             {Key(Struct::VkBufferImageCopy2), "VUID-VkBufferImageCopy2-imageExtent-06660"},
             {Key(Struct::VkMemoryToImageCopy), "VUID-VkMemoryToImageCopy-imageExtent-06660"},
             {Key(Struct::VkImageToMemoryCopy), "VUID-VkImageToMemoryCopy-imageExtent-06660"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), "VUID-VkDeviceMemoryImageCopyKHR-imageExtent-06660"},
         }}},
        {CopyError::ImageExtentDepthZero_06661,
         {{
             {Key(Struct::VkBufferImageCopy), "VUID-VkBufferImageCopy-imageExtent-06661"},
             {Key(Struct::VkBufferImageCopy2), "VUID-VkBufferImageCopy2-imageExtent-06661"},
             {Key(Struct::VkMemoryToImageCopy), "VUID-VkMemoryToImageCopy-imageExtent-06661"},
             {Key(Struct::VkImageToMemoryCopy), "VUID-VkImageToMemoryCopy-imageExtent-06661"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), "VUID-VkDeviceMemoryImageCopyKHR-imageExtent-06661"},
         }}},
        {CopyError::ImageExtentRowLength_09101,
         {{
             {Key(Struct::VkBufferImageCopy), "VUID-VkBufferImageCopy-bufferRowLength-09101"},
             {Key(Struct::VkBufferImageCopy2), "VUID-VkBufferImageCopy2-bufferRowLength-09101"},
             {Key(Struct::VkMemoryToImageCopy), "VUID-VkMemoryToImageCopy-memoryRowLength-09101"},
             {Key(Struct::VkImageToMemoryCopy), "VUID-VkImageToMemoryCopy-memoryRowLength-09101"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), "VUID-VkDeviceMemoryImageCopyKHR-addressRowLength-09101"},
         }}},
        {CopyError::ImageExtentImageHeight_09102,
         {{
             {Key(Struct::VkBufferImageCopy), "VUID-VkBufferImageCopy-bufferImageHeight-09102"},
             {Key(Struct::VkBufferImageCopy2), "VUID-VkBufferImageCopy2-bufferImageHeight-09102"},
             {Key(Struct::VkMemoryToImageCopy), "VUID-VkMemoryToImageCopy-memoryImageHeight-09102"},
             {Key(Struct::VkImageToMemoryCopy), "VUID-VkImageToMemoryCopy-memoryImageHeight-09102"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), "VUID-VkDeviceMemoryImageCopyKHR-addressImageHeight-09102"},
         }}},
        {CopyError::AspectMaskSingleBit_09103,
         {{
             {Key(Struct::VkBufferImageCopy), "VUID-VkBufferImageCopy-aspectMask-09103"},
             {Key(Struct::VkBufferImageCopy2), "VUID-VkBufferImageCopy2-aspectMask-09103"},
             {Key(Struct::VkMemoryToImageCopy), "VUID-VkMemoryToImageCopy-aspectMask-09103"},
             {Key(Struct::VkImageToMemoryCopy), "VUID-VkImageToMemoryCopy-aspectMask-09103"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), "VUID-VkDeviceMemoryImageCopyKHR-aspectMask-09103"},
         }}},
        {CopyError::ExceedBufferBounds_00171,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-pRegions-00171"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-pRegions-00183"},
             {Key(Func::vkCmdCopyBufferToImage2), "VUID-VkCopyBufferToImageInfo2-pRegions-00171"},
             {Key(Func::vkCmdCopyImageToBuffer2), "VUID-VkCopyImageToBufferInfo2-pRegions-00183"},
             {Key(Struct::VkCopyDeviceMemoryImageInfoKHR), "VUID-VkDeviceMemoryImageCopyKHR-size-13037"},
         }}},
    };

    // It is error prone to have every call set the struct
    // Since there are a known mapping, easier to do here when we are about to print an error message
    Struct s = loc.structure;
    Func f = loc.function;
    if (IsValueIn(loc.function, {Func::vkCmdCopyImageToBuffer, Func::vkCmdCopyBufferToImage})) {
        s = Struct::VkBufferImageCopy;
    } else if (IsValueIn(loc.function, {Func::vkCmdCopyBufferToImage2, Func::vkCmdCopyBufferToImage2KHR,
                                        Func::vkCmdCopyImageToBuffer2, Func::vkCmdCopyImageToBuffer2KHR})) {
        s = Struct::VkBufferImageCopy2;
    } else if (loc.function == Func::vkCopyImageToMemory || loc.function == Func::vkCopyImageToMemoryEXT) {
        s = Struct::VkImageToMemoryCopy;
    } else if (loc.function == Func::vkCopyMemoryToImage || loc.function == Func::vkCopyMemoryToImageEXT) {
        s = Struct::VkMemoryToImageCopy;
    } else if (loc.function == Func::vkCmdCopyMemoryToImageKHR || loc.function == Func::vkCmdCopyImageToMemoryKHR) {
        s = Struct::VkCopyDeviceMemoryImageInfoKHR;
    }
    const Location updated_loc(f, s, loc.field, loc.index);

    const auto& result = FindVUID(error, updated_loc, errors);
    assert(!result.empty());
    if (result.empty()) {
        static const std::string unhandled("UNASSIGNED-CoreChecks-unhandled-copy-buffer");
        return unhandled;
    }
    return result;
}

const std::string& GetCopyBufferImageVUID(const Location& loc, CopyError error) {
    static const std::map<CopyError, std::array<Entry, 8>> errors{
        {CopyError::ImageOffset_07971,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-imageSubresource-07971"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-imageSubresource-07971"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-pRegions-06223"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-imageOffset-00197"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-imageSubresource-07971"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-imageSubresource-07971"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-pRegions-13032"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-pRegions-13032"},
         }}},
        {CopyError::ImageOffset_07972,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-imageSubresource-07972"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-imageSubresource-07972"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-pRegions-06224"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-imageOffset-00198"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-imageSubresource-07972"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-imageSubresource-07972"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-pRegions-13032"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-pRegions-13032"},
         }}},
        {CopyError::Image1D_07979,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-07979"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-07979"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-dstImage-07979"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-srcImage-07979"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-dstImage-07979"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-srcImage-07979"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07979"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07979"},
         }}},
        {CopyError::Image1D_07980,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-07980"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-07980"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-dstImage-07980"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-srcImage-07980"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-dstImage-07980"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-srcImage-07980"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07980"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07980"},
         }}},
        {CopyError::Image3D_07983,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-07983"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-07983"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-dstImage-07983"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-srcImage-07983"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-dstImage-07983"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-srcImage-07983"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07983"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07983"},
         }}},
        {CopyError::TexelBlockExtentWidth_07274,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-07274"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-07274"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-dstImage-07274"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-srcImage-07274"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-dstImage-07274"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-srcImage-07274"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07274"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07274"},
         }}},
        {CopyError::TexelBlockExtentHeight_07275,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-07275"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-07275"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-dstImage-07275"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-srcImage-07275"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-dstImage-07275"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-srcImage-07275"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07275"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07275"},
         }}},
        {CopyError::TexelBlockExtentDepth_07276,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-07276"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-07276"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-dstImage-07276"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-srcImage-07276"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-dstImage-07276"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-srcImage-07276"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07276"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07276"},
         }}},
        {CopyError::TexelBlockExtentWidth_00207,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-00207"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-00207"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-dstImage-00207"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-srcImage-00207"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-dstImage-00207"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-srcImage-00207"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-00207"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-00207"},
         }}},
        {CopyError::TexelBlockExtentHeight_00208,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-00208"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-00208"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-dstImage-00208"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-srcImage-00208"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-dstImage-00208"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-srcImage-00208"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-00208"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-00208"},
         }}},
        {CopyError::TexelBlockExtentDepth_00209,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-00209"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-00209"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-dstImage-00209"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-srcImage-00209"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-dstImage-00209"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-srcImage-00209"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-00209"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-00209"},
         }}},
        {CopyError::MultiPlaneAspectMask_07981,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-dstImage-07981"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-srcImage-07981"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-dstImage-07981"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-srcImage-07981"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-dstImage-07981"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-srcImage-07981"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07981"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-image-07981"},
         }}},
        {CopyError::ImageOffset_09104,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-imageOffset-09104"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-imageOffset-09104"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-imageOffset-09104"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-imageOffset-09104"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-imageOffset-09104"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-imageOffset-09104"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-imageOffset-09104"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-imageOffset-09104"},
         }}},
        {CopyError::AspectMask_09105,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-imageSubresource-09105"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-imageSubresource-09105"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-imageSubresource-09105"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-imageSubresource-09105"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-imageSubresource-09105"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-imageSubresource-09105"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-imageSubresource-09105"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-imageSubresource-09105"},
         }}},
        {CopyError::bufferRowLength_09106,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-bufferRowLength-09106"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-bufferRowLength-09106"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-bufferRowLength-09106"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-bufferRowLength-09106"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-memoryRowLength-09106"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-memoryRowLength-09106"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-addressRowLength-09106"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-addressRowLength-09106"},
         }}},
        {CopyError::bufferImageHeight_09107,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-bufferImageHeight-09107"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-bufferImageHeight-09107"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-bufferImageHeight-09107"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-bufferImageHeight-09107"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-memoryImageHeight-09107"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-memoryImageHeight-09107"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-addressImageHeight-09107"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-addressImageHeight-09107"},
         }}},
        {CopyError::bufferRowLength_09108,
         {{
             {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-bufferRowLength-09108"},
             {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-bufferRowLength-09108"},
             {Key(Struct::VkCopyBufferToImageInfo2), "VUID-VkCopyBufferToImageInfo2-bufferRowLength-09108"},
             {Key(Struct::VkCopyImageToBufferInfo2), "VUID-VkCopyImageToBufferInfo2-bufferRowLength-09108"},
             {Key(Struct::VkCopyMemoryToImageInfo), "VUID-VkCopyMemoryToImageInfo-memoryRowLength-09108"},
             {Key(Struct::VkCopyImageToMemoryInfo), "VUID-VkCopyImageToMemoryInfo-memoryRowLength-09108"},
             {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-addressRowLength-09108"},
             {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-addressRowLength-09108"},
         }}},
    };

    // It is error prone to have every call set the struct
    // Since there are a known mapping, easier to do here when we are about to print an error message
    Struct s = loc.structure;
    Func f = loc.function;
    if (IsValueIn(loc.function, {Func::vkCmdCopyImageToBuffer2, Func::vkCmdCopyImageToBuffer2KHR})) {
        s = Struct::VkCopyImageToBufferInfo2;
    } else if (IsValueIn(loc.function, {Func::vkCmdCopyBufferToImage2, Func::vkCmdCopyBufferToImage2KHR})) {
        s = Struct::VkCopyBufferToImageInfo2;
    } else if (loc.function == Func::vkCopyImageToMemory || loc.function == Func::vkCopyImageToMemoryEXT) {
        s = Struct::VkCopyImageToMemoryInfo;
    } else if (loc.function == Func::vkCopyMemoryToImage || loc.function == Func::vkCopyMemoryToImageEXT) {
        s = Struct::VkCopyMemoryToImageInfo;
    }
    const Location updated_loc(f, s, loc.field, loc.index);

    const auto& result = FindVUID(error, updated_loc, errors);
    assert(!result.empty());
    if (result.empty()) {
        static const std::string unhandled("UNASSIGNED-CoreChecks-unhandled-copy-buffer-image");
        return unhandled;
    }
    return result;
}

const std::string& GetCopyImageVUID(const Location& loc, CopyError error) {
    static const std::map<CopyError, std::array<Entry, 3>> errors{
        {CopyError::SrcImage1D_00146,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcImage-00146"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcImage-00146"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-07979"},
         }}},
        {CopyError::DstImage1D_00152,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-dstImage-00152"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-dstImage-00152"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstImage-07979"},
         }}},
        {CopyError::DstImage1D_10908,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcImage-10908"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcImage-10908"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstImage-07979"},
         }}},
        {CopyError::SrcImage1D_01785,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcImage-01785"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcImage-01785"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-07980"},
         }}},
        {CopyError::DstImage1D_01786,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-dstImage-01786"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-dstImage-01786"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstImage-07980"},
         }}},
        {CopyError::DstImage1D_10907,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcImage-10907"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcImage-10907"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstImage-07980"},
         }}},
        {CopyError::SrcOffset_01728,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcImage-01728"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcImage-01728"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-00207"},
         }}},
        {CopyError::SrcOffset_01729,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcImage-01729"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcImage-01729"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-00208"},
         }}},
        {CopyError::SrcOffset_01730,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcImage-01730"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcImage-01730"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-00209"},
         }}},
        {CopyError::SrcImageContiguous_07966,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcImage-07966"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcImage-07966"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-07966"},
         }}},
        {CopyError::DstImageContiguous_07966,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-dstImage-07966"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-dstImage-07966"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstImage-07966"},
         }}},
        {CopyError::SrcImageSubsampled_07969,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcImage-07969"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcImage-07969"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-07969"},
         }}},
        {CopyError::DstImageSubsampled_07969,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-dstImage-07969"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-dstImage-07969"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstImage-07969"},
         }}},
        {CopyError::SrcOffset_07278,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-pRegions-07278"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-pRegions-07278"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-07274"},
         }}},
        {CopyError::SrcOffset_07279,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-pRegions-07279"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-pRegions-07279"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-07275"},
         }}},
        {CopyError::SrcOffset_07280,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-pRegions-07280"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-pRegions-07280"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-07276"},
         }}},
        {CopyError::DstOffset_07281,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-pRegions-07281"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-pRegions-07281"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstImage-07274"},
         }}},
        {CopyError::DstOffset_07282,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-pRegions-07282"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-pRegions-07282"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstImage-07275"},
         }}},
        {CopyError::DstOffset_07283,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-pRegions-07283"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-pRegions-07283"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstImage-07276"},
         }}},
        {CopyError::SrcSubresource_00142,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-aspectMask-00142"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-aspectMask-00142"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcSubresource-09105"},
         }}},
        {CopyError::DstSubresource_00143,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-aspectMask-00143"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-aspectMask-00143"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstSubresource-09105"},
         }}},
        {CopyError::SrcOffset_00144,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcOffset-00144"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcOffset-00144"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcSubresource-07971"},
         }}},
        {CopyError::SrcOffset_00145,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcOffset-00145"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcOffset-00145"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcSubresource-07972"},
         }}},
        {CopyError::SrcOffset_00147,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcOffset-00147"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcOffset-00147"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcOffset-09104"},
         }}},
        {CopyError::DstOffset_00150,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-dstOffset-00150"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-dstOffset-00150"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstSubresource-07971"},
         }}},
        {CopyError::DstOffset_00151,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-dstOffset-00151"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-dstOffset-00151"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstSubresource-07972"},
         }}},
        {CopyError::DstOffset_00153,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-dstOffset-00153"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-dstOffset-00153"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstOffset-09104"},
         }}},
        {CopyError::SrcImage3D_04443,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-srcImage-04443"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-srcImage-04443"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-srcImage-07983"},
         }}},
        {CopyError::DstImage3D_04444,
         {{
             {Key(Func::vkCmdCopyImage), "VUID-vkCmdCopyImage-dstImage-04444"},
             {Key(Func::vkCmdCopyImage2), "VUID-VkCopyImageInfo2-dstImage-04444"},
             {Key(Func::vkCopyImageToImage), "VUID-VkCopyImageToImageInfo-dstImage-07983"},
         }}},
    };

    const auto& result = FindVUID(error, loc, errors);
    assert(!result.empty());
    if (result.empty()) {
        static const std::string unhandled("UNASSIGNED-CoreChecks-unhandled-copy-buffer");
        return unhandled;
    }
    return result;
}

const std::string& GetImageMipLevelVUID(const Location& loc) {
    static const std::array<Entry, 22> errors{{
        {Key(Func::vkCmdCopyImage, Field::srcSubresource), "VUID-vkCmdCopyImage-srcSubresource-07967"},
        {Key(Func::vkCmdCopyImage, Field::dstSubresource), "VUID-vkCmdCopyImage-dstSubresource-07967"},
        {Key(Func::vkCmdCopyImage2, Field::srcSubresource), "VUID-VkCopyImageInfo2-srcSubresource-07967"},
        {Key(Func::vkCmdCopyImage2, Field::dstSubresource), "VUID-VkCopyImageInfo2-dstSubresource-07967"},
        {Key(Func::vkCopyImageToImage, Field::srcSubresource), "VUID-VkCopyImageToImageInfo-srcSubresource-07967"},
        {Key(Func::vkCopyImageToImage, Field::dstSubresource), "VUID-VkCopyImageToImageInfo-dstSubresource-07967"},
        {Key(Func::vkCmdBlitImage, Field::srcSubresource), "VUID-vkCmdBlitImage-srcSubresource-01705"},
        {Key(Func::vkCmdBlitImage, Field::dstSubresource), "VUID-vkCmdBlitImage-dstSubresource-01706"},
        {Key(Func::vkCmdBlitImage2, Field::srcSubresource), "VUID-VkBlitImageInfo2-srcSubresource-01705"},
        {Key(Func::vkCmdBlitImage2, Field::dstSubresource), "VUID-VkBlitImageInfo2-dstSubresource-01706"},
        {Key(Func::vkCmdResolveImage, Field::srcSubresource), "VUID-vkCmdResolveImage-srcSubresource-01709"},
        {Key(Func::vkCmdResolveImage, Field::dstSubresource), "VUID-vkCmdResolveImage-dstSubresource-01710"},
        {Key(Func::vkCmdResolveImage2, Field::srcSubresource), "VUID-VkResolveImageInfo2-srcSubresource-01709"},
        {Key(Func::vkCmdResolveImage2, Field::dstSubresource), "VUID-VkResolveImageInfo2-dstSubresource-01710"},
        {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-imageSubresource-07967"},
        {Key(Func::vkCmdCopyImageToBuffer2), "VUID-VkCopyImageToBufferInfo2-imageSubresource-07967"},
        {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-imageSubresource-07967"},
        {Key(Func::vkCmdCopyBufferToImage2), "VUID-VkCopyBufferToImageInfo2-imageSubresource-07967"},
        {Key(Func::vkCopyImageToMemory), "VUID-VkCopyImageToMemoryInfo-imageSubresource-07967"},
        {Key(Func::vkCopyMemoryToImage), "VUID-VkCopyMemoryToImageInfo-imageSubresource-07967"},
        {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-imageSubresource-07967"},
        {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-imageSubresource-07967"},
    }};

    const auto& result = FindVUID(loc, errors);
    assert(!result.empty());
    if (result.empty()) {
        static const std::string unhandled("UNASSIGNED-CoreChecks-unhandled-mip-level");
        return unhandled;
    }
    return result;
}

const std::string& GetImageArrayLayerRangeVUID(const Location& loc) {
    static const std::array<Entry, 22> errors{{
        {Key(Func::vkCmdCopyImage, Field::srcSubresource), "VUID-vkCmdCopyImage-srcSubresource-07968"},
        {Key(Func::vkCmdCopyImage, Field::dstSubresource), "VUID-vkCmdCopyImage-dstSubresource-07968"},
        {Key(Func::vkCmdCopyImage2, Field::srcSubresource), "VUID-VkCopyImageInfo2-srcSubresource-07968"},
        {Key(Func::vkCmdCopyImage2, Field::dstSubresource), "VUID-VkCopyImageInfo2-dstSubresource-07968"},
        {Key(Func::vkCopyImageToImage, Field::srcSubresource), "VUID-VkCopyImageToImageInfo-srcSubresource-07968"},
        {Key(Func::vkCopyImageToImage, Field::dstSubresource), "VUID-VkCopyImageToImageInfo-dstSubresource-07968"},
        {Key(Func::vkCmdBlitImage, Field::srcSubresource), "VUID-vkCmdBlitImage-srcSubresource-01707"},
        {Key(Func::vkCmdBlitImage, Field::dstSubresource), "VUID-vkCmdBlitImage-dstSubresource-01708"},
        {Key(Func::vkCmdBlitImage2, Field::srcSubresource), "VUID-VkBlitImageInfo2-srcSubresource-01707"},
        {Key(Func::vkCmdBlitImage2, Field::dstSubresource), "VUID-VkBlitImageInfo2-dstSubresource-01708"},
        {Key(Func::vkCmdResolveImage, Field::srcSubresource), "VUID-vkCmdResolveImage-srcSubresource-01711"},
        {Key(Func::vkCmdResolveImage, Field::dstSubresource), "VUID-vkCmdResolveImage-dstSubresource-01712"},
        {Key(Func::vkCmdResolveImage2, Field::srcSubresource), "VUID-VkResolveImageInfo2-srcSubresource-01711"},
        {Key(Func::vkCmdResolveImage2, Field::dstSubresource), "VUID-VkResolveImageInfo2-dstSubresource-01712"},
        {Key(Func::vkCmdCopyImageToBuffer), "VUID-vkCmdCopyImageToBuffer-imageSubresource-07968"},
        {Key(Func::vkCmdCopyImageToBuffer2), "VUID-VkCopyImageToBufferInfo2-imageSubresource-07968"},
        {Key(Func::vkCmdCopyBufferToImage), "VUID-vkCmdCopyBufferToImage-imageSubresource-07968"},
        {Key(Func::vkCmdCopyBufferToImage2), "VUID-VkCopyBufferToImageInfo2-imageSubresource-07968"},
        {Key(Func::vkCopyImageToMemory), "VUID-VkCopyImageToMemoryInfo-imageSubresource-07968"},
        {Key(Func::vkCopyMemoryToImage), "VUID-VkCopyMemoryToImageInfo-imageSubresource-07968"},
        {Key(Func::vkCmdCopyMemoryToImageKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-imageSubresource-07968"},
        {Key(Func::vkCmdCopyImageToMemoryKHR), "VUID-VkCopyDeviceMemoryImageInfoKHR-imageSubresource-07968"},
    }};

    const auto& result = FindVUID(loc, errors);
    assert(!result.empty());
    if (result.empty()) {
        static const std::string unhandled("UNASSIGNED-CoreChecks-unhandled-array-layer-range");
        return unhandled;
    }
    return result;
}

const std::string& GetImageImageLayoutVUID(const Location& loc) {
    static const std::array<Entry, 5> errors{{
        {Key(Func::vkTransitionImageLayout), "VUID-VkHostImageLayoutTransitionInfo-oldLayout-09229"},
        {Key(Func::vkCopyImageToMemory, Field::srcImageLayout), "VUID-VkCopyImageToMemoryInfo-srcImageLayout-09064"},
        {Key(Func::vkCopyMemoryToImage, Field::dstImageLayout), "VUID-VkCopyMemoryToImageInfo-dstImageLayout-09059"},
        {Key(Func::vkCopyImageToImage, Field::srcImageLayout), "VUID-VkCopyImageToImageInfo-srcImageLayout-09070"},
        {Key(Func::vkCopyImageToImage, Field::dstImageLayout), "VUID-VkCopyImageToImageInfo-dstImageLayout-09071"},
    }};

    const auto& result = FindVUID(loc, errors);
    assert(!result.empty());
    if (result.empty()) {
        static const std::string unhandled("UNASSIGNED-CoreChecks-unhandled-image-layout");
        return unhandled;
    }
    return result;
}

// Uses the command and the field (ex. srcImageLayout) that specified the expected layout
// Returns an empty string for draw/dispatch/traceRays (descriptors), use CreateActionVuid() for those
// https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/10318
const std::string& GetSubmitTimeImageLayoutVUID(const Location& loc) {
    static const std::array<Entry, 22> errors{{
        {Key(Func::vkCmdCopyImage, Field::srcImageLayout), "VUID-vkCmdCopyImage-srcImageLayout-00128"},
        {Key(Func::vkCmdCopyImage, Field::dstImageLayout), "VUID-vkCmdCopyImage-dstImageLayout-00133"},
        {Key(Func::vkCmdCopyImage2, Field::srcImageLayout), "VUID-VkCopyImageInfo2-srcImageLayout-00128"},
        {Key(Func::vkCmdCopyImage2, Field::dstImageLayout), "VUID-VkCopyImageInfo2-dstImageLayout-00133"},
        {Key(Func::vkCmdBlitImage, Field::srcImageLayout), "VUID-vkCmdBlitImage-srcImageLayout-00221"},
        {Key(Func::vkCmdBlitImage, Field::dstImageLayout), "VUID-vkCmdBlitImage-dstImageLayout-00226"},
        {Key(Func::vkCmdBlitImage2, Field::srcImageLayout), "VUID-VkBlitImageInfo2-srcImageLayout-00221"},
        {Key(Func::vkCmdBlitImage2, Field::dstImageLayout), "VUID-VkBlitImageInfo2-dstImageLayout-00226"},
        {Key(Func::vkCmdCopyBufferToImage, Field::dstImageLayout), "VUID-vkCmdCopyBufferToImage-dstImageLayout-00180"},
        {Key(Func::vkCmdCopyBufferToImage2, Field::dstImageLayout), "VUID-VkCopyBufferToImageInfo2-dstImageLayout-00180"},
        {Key(Func::vkCmdCopyImageToBuffer, Field::srcImageLayout), "VUID-vkCmdCopyImageToBuffer-srcImageLayout-00189"},
        {Key(Func::vkCmdCopyImageToBuffer2, Field::srcImageLayout), "VUID-VkCopyImageToBufferInfo2-srcImageLayout-00189"},
        {Key(Func::vkCmdCopyImageToMemoryKHR, Field::imageLayout), "VUID-VkCopyDeviceMemoryImageInfoKHR-imageLayout-13028"},
        {Key(Func::vkCmdCopyMemoryToImageKHR, Field::imageLayout), "VUID-VkCopyDeviceMemoryImageInfoKHR-imageLayout-13028"},
        {Key(Func::vkCmdClearColorImage, Field::imageLayout), "VUID-vkCmdClearColorImage-imageLayout-00004"},
        {Key(Func::vkCmdClearDepthStencilImage, Field::imageLayout), "VUID-vkCmdClearDepthStencilImage-imageLayout-00011"},
        // The command alone is enough for these
        {Key(Func::vkCmdPipelineBarrier), "VUID-VkImageMemoryBarrier-oldLayout-01197"},
        {Key(Func::vkCmdWaitEvents), "VUID-VkImageMemoryBarrier-oldLayout-01197"},
        {Key(Func::vkCmdPipelineBarrier2), "VUID-VkImageMemoryBarrier2-oldLayout-01197"},
        {Key(Func::vkCmdWaitEvents2), "VUID-VkImageMemoryBarrier2-oldLayout-01197"},
        {Key(Func::vkCmdBeginRenderPass), "VUID-vkCmdBeginRenderPass-initialLayout-00900"},
        {Key(Func::vkCmdBeginRenderPass2), "VUID-vkCmdBeginRenderPass2-initialLayout-03100"},
    }};

    return FindVUID(loc, errors);
}

const char* GetSurfaceSupportVUID(const Location& loc) {
    if (loc.function == Func::vkGetDeviceGroupSurfacePresentModes2EXT) {
        return "VUID-vkGetDeviceGroupSurfacePresentModes2EXT-pSurfaceInfo-06213";
    } else if (loc.function == Func::vkGetPhysicalDeviceSurfacePresentModes2EXT) {
        return "VUID-vkGetPhysicalDeviceSurfacePresentModes2EXT-pSurfaceInfo-06522";
    } else if (loc.function == Func::vkGetDeviceGroupSurfacePresentModesKHR) {
        return "VUID-vkGetDeviceGroupSurfacePresentModesKHR-surface-06212";
    } else if (loc.function == Func::vkGetPhysicalDevicePresentRectanglesKHR) {
        return "VUID-vkGetPhysicalDevicePresentRectanglesKHR-surface-06211";
    } else if (loc.function == Func::vkGetPhysicalDeviceSurfaceCapabilities2EXT) {
        return "VUID-vkGetPhysicalDeviceSurfaceCapabilities2EXT-surface-06211";
    } else if (loc.function == Func::vkGetPhysicalDeviceSurfaceCapabilitiesKHR) {
        return "VUID-vkGetPhysicalDeviceSurfaceCapabilitiesKHR-surface-06211";
    } else if (loc.function == Func::vkGetPhysicalDeviceSurfaceCapabilities2KHR) {
        return "VUID-vkGetPhysicalDeviceSurfaceCapabilities2KHR-pSurfaceInfo-06522";
    } else if (loc.function == Func::vkGetPhysicalDeviceSurfaceFormats2KHR) {
        return "VUID-vkGetPhysicalDeviceSurfaceFormats2KHR-pSurfaceInfo-06522";
    } else if (loc.function == Func::vkGetPhysicalDeviceSurfaceFormatsKHR) {
        return "VUID-vkGetPhysicalDeviceSurfaceFormatsKHR-surface-06525";
    } else if (loc.function == Func::vkGetPhysicalDeviceSurfacePresentModesKHR) {
        return "VUID-vkGetPhysicalDeviceSurfacePresentModesKHR-surface-06525";
    }

    return kVUIDUndefined;
}

const char* GetRenderPassCompatibilityVUID(const Location& loc, const char* vuid) {
    // If a VUID is explicitly specified then use that
    // This is necessary as some entry points may have different VUID to signal depending on other
    // parameters (such as physical device properties) and are not just a direct function of the
    // entry point they are triggered from making the current Get*VUID-based approach insufficient
    // to deal with them (and in general these functions tightly couple the caller with the callee)
    if (vuid != nullptr) {
        return vuid;
    }

    if (loc.function == Func::vkCmdBeginRenderPass) {
        return "VUID-VkRenderPassBeginInfo-renderPass-00904";
    } else if (loc.function == Func::vkBeginCommandBuffer) {
        return "VUID-VkCommandBufferBeginInfo-flags-00055";
    } else if (loc.function == Func::vkCmdExecuteCommands) {
        return "VUID-vkCmdExecuteCommands-pBeginInfo-06020";
    } else if (loc.function == Func::vkCmdDraw) {
        return "VUID-vkCmdDraw-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndexed) {
        return "VUID-vkCmdDrawIndexed-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawMultiEXT) {
        return "VUID-vkCmdDrawMultiEXT-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawMultiIndexedEXT) {
        return "VUID-vkCmdDrawMultiIndexedEXT-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndirect) {
        return "VUID-vkCmdDrawIndirect-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndirectCount) {
        return "VUID-vkCmdDrawIndirectCount-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndexedIndirect) {
        return "VUID-vkCmdDrawIndexedIndirect-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndexedIndirectCount) {
        return "VUID-vkCmdDrawIndexedIndirectCount-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndirectByteCountEXT) {
        return "VUID-vkCmdDrawIndirectByteCountEXT-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawMeshTasksNV) {
        return "VUID-vkCmdDrawMeshTasksNV-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawMeshTasksIndirectNV) {
        return "VUID-vkCmdDrawMeshTasksIndirectNV-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawMeshTasksIndirectCountNV) {
        return "VUID-vkCmdDrawMeshTasksIndirectCountNV-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawMeshTasksEXT) {
        return "VUID-vkCmdDrawMeshTasksEXT-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawMeshTasksIndirectEXT) {
        return "VUID-vkCmdDrawMeshTasksIndirectEXT-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawMeshTasksIndirectCountEXT) {
        return "VUID-vkCmdDrawMeshTasksIndirectCountEXT-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawClusterHUAWEI) {
        return "VUID-vkCmdDrawClusterHUAWEI-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawClusterIndirectHUAWEI) {
        return "VUID-vkCmdDrawClusterIndirectHUAWEI-renderPass-02684";
    } else if (loc.function == Func::vkCmdExecuteGeneratedCommandsNV) {
        return "VUID-vkCmdExecuteGeneratedCommandsNV-renderPass-02684";
    } else if (loc.function == Func::vkCmdExecuteGeneratedCommandsEXT) {
        return "VUID-vkCmdExecuteGeneratedCommandsEXT-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndexedIndirect2KHR) {
        return "VUID-vkCmdDrawIndexedIndirect2KHR-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndexedIndirectCount2KHR) {
        return "VUID-vkCmdDrawIndexedIndirectCount2KHR-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndirect2KHR) {
        return "VUID-vkCmdDrawIndirect2KHR-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndirectByteCount2EXT) {
        return "VUID-vkCmdDrawIndirectByteCount2EXT-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawIndirectCount2KHR) {
        return "VUID-vkCmdDrawIndirectCount2KHR-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawMeshTasksIndirect2EXT) {
        return "VUID-vkCmdDrawMeshTasksIndirect2EXT-renderPass-02684";
    } else if (loc.function == Func::vkCmdDrawMeshTasksIndirectCount2EXT) {
        return "VUID-vkCmdDrawMeshTasksIndirectCount2EXT-renderPass-02684";
    }

    return kVUIDUndefined;
}

const char* GetDispatchIndirectProtectVUID(const Location& loc) {
    if (loc.function == Func::vkCmdDrawIndirect2KHR) {
        return "VUID-VkDrawIndirect2InfoKHR-protectedNoFault-13108";
    } else if (loc.function == Func::vkCmdDrawIndexedIndirect2KHR) {
        return "VUID-VkDrawIndirectCount2InfoKHR-protectedNoFault-13108";
    } else if (loc.function == Func::vkCmdDispatchIndirect2KHR) {
        return "VUID-VkDispatchIndirect2InfoKHR-protectedNoFault-13108";
    }

    return kVUIDUndefined;
}

const char* GetBufferDeviceAddressMultiDeviceVUID(const Location& loc) {
    switch (loc.function) {
        case Func::vkGetBufferDeviceAddress:
        case Func::vkGetBufferDeviceAddressKHR:
        case Func::vkGetBufferDeviceAddressEXT:
            return "VUID-vkGetBufferDeviceAddress-device-03325";
        case Func::vkGetBufferOpaqueCaptureAddress:
        case Func::vkGetBufferOpaqueCaptureAddressKHR:
            return "VUID-vkGetBufferOpaqueCaptureAddress-device-03327";
        case Func::vkGetDeviceMemoryOpaqueCaptureAddress:
        case Func::vkGetDeviceMemoryOpaqueCaptureAddressKHR:
            return "VUID-vkGetDeviceMemoryOpaqueCaptureAddress-device-03335";
        case Func::vkGetBufferOpaqueCaptureDescriptorDataEXT:
            return "VUID-vkGetBufferOpaqueCaptureDescriptorDataEXT-device-08074";
        case Func::vkGetImageOpaqueCaptureDescriptorDataEXT:
            return "VUID-vkGetImageOpaqueCaptureDescriptorDataEXT-device-08078";
        case Func::vkGetImageViewOpaqueCaptureDescriptorDataEXT:
            return "VUID-vkGetImageViewOpaqueCaptureDescriptorDataEXT-device-08082";
        case Func::vkGetSamplerOpaqueCaptureDescriptorDataEXT:
            return "VUID-vkGetSamplerOpaqueCaptureDescriptorDataEXT-device-08086";
        case Func::vkGetAccelerationStructureOpaqueCaptureDescriptorDataEXT:
            return "VUID-vkGetAccelerationStructureOpaqueCaptureDescriptorDataEXT-device-08090";
        case Func::vkCreateAccelerationStructureKHR:
            return "VUID-VkAccelerationStructureCreateInfoKHR-createFlags-11673";
        case Func::vkCreateAccelerationStructure2KHR:
            return "VUID-VkAccelerationStructureCreateInfo2KHR-createFlags-11673";
        case Func::vkGetAccelerationStructureBuildSizesKHR:
            return "VUID-vkGetAccelerationStructureBuildSizesKHR-device-03618";
        case Func::vkGetAccelerationStructureDeviceAddressKHR:
            return "VUID-vkGetAccelerationStructureDeviceAddressKHR-device-03504";
        case Func::vkCreateMicromapEXT:
            return "VUID-VkMicromapCreateInfoEXT-bufferDeviceAddressMultiDevice-11617";
        case Func::vkGetMicromapBuildSizesEXT:
            return "VUID-vkGetMicromapBuildSizesEXT-device-07440";
        case Func::vkGetTensorOpaqueCaptureDescriptorDataARM:
            return "VUID-vkGetTensorOpaqueCaptureDescriptorDataARM-device-09704";
        case Func::vkGetTensorViewOpaqueCaptureDescriptorDataARM:
            return "VUID-vkGetTensorViewOpaqueCaptureDescriptorDataARM-device-09708";
        default:
            break;
    }

    return kVUIDUndefined;
}

std::string GetProtectedVUID(const Location& loc) {
    static const std::array<Entry, 35> errors{{
        {Key(Func::vkCmdClearColorImage), "VUID-vkCmdClearColorImage-commandBuffer-01805"},
        {Key(Func::vkCmdClearDepthStencilImage), "VUID-vkCmdClearDepthStencilImage-commandBuffer-01807"},
        {Key(Func::vkCmdClearAttachments), "VUID-vkCmdClearAttachments-commandBuffer-02504"},
        {Key(Func::vkCmdFillBuffer), "VUID-vkCmdFillBuffer-commandBuffer-01811"},
        {Key(Func::vkCmdUpdateBuffer), "VUID-vkCmdUpdateBuffer-commandBuffer-01813"},
        {Key(Func::vkCmdCopyBuffer, Field::srcBuffer), "VUID-vkCmdCopyBuffer-commandBuffer-01822"},
        {Key(Func::vkCmdCopyBuffer, Field::dstBuffer), "VUID-vkCmdCopyBuffer-commandBuffer-01823"},
        {Key(Func::vkCmdCopyBuffer2, Field::srcBuffer), "VUID-vkCmdCopyBuffer2-commandBuffer-01822"},
        {Key(Func::vkCmdCopyBuffer2, Field::dstBuffer), "VUID-vkCmdCopyBuffer2-commandBuffer-01823"},
        {Key(Func::vkCmdCopyImage, Field::srcImage), "VUID-vkCmdCopyImage-commandBuffer-01825"},
        {Key(Func::vkCmdCopyImage, Field::dstImage), "VUID-vkCmdCopyImage-commandBuffer-01826"},
        {Key(Func::vkCmdCopyImage2, Field::srcImage), "VUID-vkCmdCopyImage2-commandBuffer-01825"},
        {Key(Func::vkCmdCopyImage2, Field::dstImage), "VUID-vkCmdCopyImage2-commandBuffer-01826"},
        {Key(Func::vkCmdCopyBufferToImage, Field::srcBuffer), "VUID-vkCmdCopyBufferToImage-commandBuffer-01828"},
        {Key(Func::vkCmdCopyBufferToImage, Field::dstImage), "VUID-vkCmdCopyBufferToImage-commandBuffer-01829"},
        {Key(Func::vkCmdCopyBufferToImage2, Field::srcBuffer), "VUID-vkCmdCopyBufferToImage2-commandBuffer-01828"},
        {Key(Func::vkCmdCopyBufferToImage2, Field::dstImage), "VUID-vkCmdCopyBufferToImage2-commandBuffer-01829"},
        {Key(Func::vkCmdCopyImageToBuffer, Field::srcImage), "VUID-vkCmdCopyImageToBuffer-commandBuffer-01831"},
        {Key(Func::vkCmdCopyImageToBuffer, Field::dstBuffer), "VUID-vkCmdCopyImageToBuffer-commandBuffer-01832"},
        {Key(Func::vkCmdCopyImageToBuffer2, Field::srcImage), "VUID-vkCmdCopyImageToBuffer2-commandBuffer-01831"},
        {Key(Func::vkCmdCopyImageToBuffer2, Field::dstBuffer), "VUID-vkCmdCopyImageToBuffer2-commandBuffer-01832"},
        {Key(Func::vkCmdBlitImage, Field::srcImage), "VUID-vkCmdBlitImage-commandBuffer-01834"},
        {Key(Func::vkCmdBlitImage, Field::dstImage), "VUID-vkCmdBlitImage-commandBuffer-01835"},
        {Key(Func::vkCmdBlitImage2, Field::srcImage), "VUID-vkCmdBlitImage2-commandBuffer-01834"},
        {Key(Func::vkCmdBlitImage2, Field::dstImage), "VUID-vkCmdBlitImage2-commandBuffer-01835"},
        {Key(Func::vkCmdResolveImage, Field::srcImage), "VUID-vkCmdResolveImage-commandBuffer-01837"},
        {Key(Func::vkCmdResolveImage, Field::dstImage), "VUID-vkCmdResolveImage-commandBuffer-01838"},
        {Key(Func::vkCmdResolveImage2, Field::srcImage), "VUID-vkCmdResolveImage2-commandBuffer-01837"},
        {Key(Func::vkCmdResolveImage2, Field::dstImage), "VUID-vkCmdResolveImage2-commandBuffer-01838"},
        {Key(Func::vkCmdBeginVideoCodingKHR), "VUID-vkCmdBeginVideoCodingKHR-commandBuffer-07235"},
        {Key(Func::vkCmdDecodeVideoKHR, Field::srcBuffer), "VUID-vkCmdDecodeVideoKHR-commandBuffer-07136"},
        {Key(Func::vkCmdDecodeVideoKHR, Field::imageViewBinding), "VUID-vkCmdDecodeVideoKHR-commandBuffer-07147"},
        {Key(Func::vkCmdEncodeVideoKHR, Field::dstBuffer), "VUID-vkCmdEncodeVideoKHR-commandBuffer-08202"},
        {Key(Func::vkCmdEncodeVideoKHR, Field::imageViewBinding), "VUID-vkCmdEncodeVideoKHR-commandBuffer-08211"},
        {Key(Func::vkCmdEncodeVideoKHR, Field::quantizationMap), "VUID-vkCmdEncodeVideoKHR-pNext-10313"},
    }};

    const auto& result = FindVUID(loc, errors);
    if (!result.empty()) {
        return result;
    }
    // Everything else is an action command (draw, dispatch, trace rays, etc)
    return CreateActionVuid(loc.function, ActionVUID::CB_UNPROTECTED_02707);
}

std::string GetUnprotectedVUID(const Location& loc) {
    static const std::array<Entry, 20> errors{{
        {Key(Func::vkCmdClearColorImage), "VUID-vkCmdClearColorImage-commandBuffer-01806"},
        {Key(Func::vkCmdClearDepthStencilImage), "VUID-vkCmdClearDepthStencilImage-commandBuffer-01808"},
        {Key(Func::vkCmdClearAttachments), "VUID-vkCmdClearAttachments-commandBuffer-02505"},
        {Key(Func::vkCmdFillBuffer), "VUID-vkCmdFillBuffer-commandBuffer-01812"},
        {Key(Func::vkCmdUpdateBuffer), "VUID-vkCmdUpdateBuffer-commandBuffer-01814"},
        {Key(Func::vkCmdCopyBuffer, Field::dstBuffer), "VUID-vkCmdCopyBuffer-commandBuffer-01824"},
        {Key(Func::vkCmdCopyBuffer2, Field::dstBuffer), "VUID-vkCmdCopyBuffer2-commandBuffer-01824"},
        {Key(Func::vkCmdCopyImage, Field::dstImage), "VUID-vkCmdCopyImage-commandBuffer-01827"},
        {Key(Func::vkCmdCopyImage2, Field::dstImage), "VUID-vkCmdCopyImage2-commandBuffer-01827"},
        {Key(Func::vkCmdCopyBufferToImage, Field::dstImage), "VUID-vkCmdCopyBufferToImage-commandBuffer-01830"},
        {Key(Func::vkCmdCopyBufferToImage2, Field::dstImage), "VUID-vkCmdCopyBufferToImage2-commandBuffer-01830"},
        {Key(Func::vkCmdCopyImageToBuffer, Field::dstBuffer), "VUID-vkCmdCopyImageToBuffer-commandBuffer-01833"},
        {Key(Func::vkCmdCopyImageToBuffer2, Field::dstBuffer), "VUID-vkCmdCopyImageToBuffer2-commandBuffer-01833"},
        {Key(Func::vkCmdBlitImage, Field::dstImage), "VUID-vkCmdBlitImage-commandBuffer-01836"},
        {Key(Func::vkCmdBlitImage2, Field::dstImage), "VUID-vkCmdBlitImage2-commandBuffer-01836"},
        {Key(Func::vkCmdResolveImage, Field::dstImage), "VUID-vkCmdResolveImage-commandBuffer-01839"},
        {Key(Func::vkCmdResolveImage2, Field::dstImage), "VUID-vkCmdResolveImage2-commandBuffer-01839"},
        {Key(Func::vkCmdBeginVideoCodingKHR), "VUID-vkCmdBeginVideoCodingKHR-commandBuffer-07236"},
        {Key(Func::vkCmdDecodeVideoKHR, Field::imageViewBinding), "VUID-vkCmdDecodeVideoKHR-commandBuffer-07148"},
        {Key(Func::vkCmdEncodeVideoKHR, Field::dstBuffer), "VUID-vkCmdEncodeVideoKHR-commandBuffer-08203"},
    }};

    const auto& result = FindVUID(loc, errors);
    if (!result.empty()) {
        return result;
    }
    // Everything else is an action command (draw, dispatch, trace rays, etc)
    return CreateActionVuid(loc.function, ActionVUID::CB_PROTECTED_02712);
}

const char* GetBuildASVUID(const Location& loc, BuildASError error) {
    // clang-format off
    switch (error) {
        case BuildASError::IsBuilt_03667:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03667" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03667" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03667" :
                kVUIDUndefined;
        case BuildASError::SameCount_03758:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03758" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03758" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03758" :
                kVUIDUndefined;
        case BuildASError::SameFlags_03759:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03759" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03759" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03759" :
                kVUIDUndefined;
        case BuildASError::SameType_03760:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03760" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03760" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03760" :
                kVUIDUndefined;
        case BuildASError::SameType_03761:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03761" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03761" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03761" :
                kVUIDUndefined;
        case BuildASError::SameFlags_03762:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03762" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03762" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03762" :
                kVUIDUndefined;
        case BuildASError::TriangleVertexFormat_03763:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03763" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03763" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03763" :
                kVUIDUndefined;
        case BuildASError::TriangleMaxVertex_03764:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03764" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03764" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03764" :
                kVUIDUndefined;
        case BuildASError::TriangleIndexType_03765:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03765" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03765" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03765" :
                kVUIDUndefined;
        case BuildASError::TriangleTransformData_03766:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03766" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03766" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03766" :
                kVUIDUndefined;
        case BuildASError::TriangleTransformData_03767:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03767" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03767" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03767" :
                kVUIDUndefined;
        case BuildASError::DstTop_03699:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03699" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03699" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03699" :
                kVUIDUndefined;
        case BuildASError::DstBottom_03700:
            return
                loc.function == Func::vkBuildAccelerationStructuresKHR  ? "VUID-vkBuildAccelerationStructuresKHR-pInfos-03700" :
                loc.function == Func::vkCmdBuildAccelerationStructuresKHR  ? "VUID-vkCmdBuildAccelerationStructuresKHR-pInfos-03700" :
                loc.function == Func::vkCmdBuildAccelerationStructuresIndirectKHR  ? "VUID-vkCmdBuildAccelerationStructuresIndirectKHR-pInfos-03700" :
                kVUIDUndefined;
    }
    return "UNASSIGNED-CoreChecks-unhandled-build-as";
    // clang-format on
}

const std::string& GetSubresourceRangeVUID(const Location& loc, SubresourceRangeError error) {
    static const std::map<SubresourceRangeError, std::array<Entry, 6>> errors{
        {SubresourceRangeError::BaseMip_01486,
         {{
             {Key(Struct::VkImageMemoryBarrier), "VUID-VkImageMemoryBarrier-subresourceRange-01486"},
             {Key(Struct::VkImageMemoryBarrier2), "VUID-VkImageMemoryBarrier2-subresourceRange-01486"},
             {Key(Func::vkTransitionImageLayout), "VUID-VkHostImageLayoutTransitionInfo-subresourceRange-01486"},
             {Key(Func::vkCmdClearColorImage), "VUID-vkCmdClearColorImage-baseMipLevel-01470"},
             {Key(Func::vkCmdClearDepthStencilImage), "VUID-vkCmdClearDepthStencilImage-baseMipLevel-01474"},
             {Key(Func::vkCreateImageView), "VUID-VkImageViewCreateInfo-subresourceRange-01478"},
         }}},
        {SubresourceRangeError::MipCount_01724,
         {{
             {Key(Struct::VkImageMemoryBarrier), "VUID-VkImageMemoryBarrier-subresourceRange-01724"},
             {Key(Struct::VkImageMemoryBarrier2), "VUID-VkImageMemoryBarrier2-subresourceRange-01724"},
             {Key(Func::vkTransitionImageLayout), "VUID-VkHostImageLayoutTransitionInfo-subresourceRange-01724"},
             {Key(Func::vkCmdClearColorImage), "VUID-vkCmdClearColorImage-pRanges-01692"},
             {Key(Func::vkCmdClearDepthStencilImage), "VUID-vkCmdClearDepthStencilImage-pRanges-01694"},
             {Key(Func::vkCreateImageView), "VUID-VkImageViewCreateInfo-subresourceRange-01718"},
         }}},
        {SubresourceRangeError::BaseLayer_01488,
         {{
             {Key(Struct::VkImageMemoryBarrier), "VUID-VkImageMemoryBarrier-subresourceRange-01488"},
             {Key(Struct::VkImageMemoryBarrier2), "VUID-VkImageMemoryBarrier2-subresourceRange-01488"},
             {Key(Func::vkTransitionImageLayout), "VUID-VkHostImageLayoutTransitionInfo-subresourceRange-01488"},
             {Key(Func::vkCmdClearColorImage), "VUID-vkCmdClearColorImage-baseArrayLayer-01472"},
             {Key(Func::vkCmdClearDepthStencilImage), "VUID-vkCmdClearDepthStencilImage-baseArrayLayer-01476"},
             {Key(Func::vkCreateImageView), "VUID-VkImageViewCreateInfo-image-06724"},
         }}},
        {SubresourceRangeError::LayerCount_01725,
         {{
             {Key(Struct::VkImageMemoryBarrier), "VUID-VkImageMemoryBarrier-subresourceRange-01725"},
             {Key(Struct::VkImageMemoryBarrier2), "VUID-VkImageMemoryBarrier2-subresourceRange-01725"},
             {Key(Func::vkTransitionImageLayout), "VUID-VkHostImageLayoutTransitionInfo-subresourceRange-01725"},
             {Key(Func::vkCmdClearColorImage), "VUID-vkCmdClearColorImage-pRanges-01693"},
             {Key(Func::vkCmdClearDepthStencilImage), "VUID-vkCmdClearDepthStencilImage-pRanges-01695"},
             {Key(Func::vkCreateImageView), "VUID-VkImageViewCreateInfo-subresourceRange-06725"},
         }}},
        {SubresourceRangeError::BaseLayer_02724_10798,
         {{
             {Key(Struct::VkImageMemoryBarrier), "VUID-VkImageMemoryBarrier-maintenance9-10798"},
             {Key(Struct::VkImageMemoryBarrier2), "VUID-VkImageMemoryBarrier2-maintenance9-10798"},
             {Key(Func::vkTransitionImageLayout), "VUID-VkHostImageLayoutTransitionInfo-maintenance9-10798"},
             {Key(Func::vkCmdClearColorImage), ""},         // Not possible to hit with entrypoint
             {Key(Func::vkCmdClearDepthStencilImage), ""},  // Not possible to hit with entrypoint
             {Key(Func::vkCreateImageView), "VUID-VkImageViewCreateInfo-image-02724"},
         }}},
        {SubresourceRangeError::LayerCount_02725_10800,
         {{
             {Key(Struct::VkImageMemoryBarrier), "VUID-VkImageMemoryBarrier-maintenance9-10800"},
             {Key(Struct::VkImageMemoryBarrier2), "VUID-VkImageMemoryBarrier2-maintenance9-10800"},
             {Key(Func::vkTransitionImageLayout), "VUID-VkHostImageLayoutTransitionInfo-maintenance9-10800"},
             {Key(Func::vkCmdClearColorImage), ""},         // Not possible to hit with entrypoint
             {Key(Func::vkCmdClearDepthStencilImage), ""},  // Not possible to hit with entrypoint
             {Key(Func::vkCreateImageView), "VUID-VkImageViewCreateInfo-subresourceRange-02725"},
         }}},
        {SubresourceRangeError::LevelCount_10799,
         {{
             {Key(Struct::VkImageMemoryBarrier), "VUID-VkImageMemoryBarrier-maintenance9-10799"},
             {Key(Struct::VkImageMemoryBarrier2), "VUID-VkImageMemoryBarrier2-maintenance9-10799"},
             {Key(Func::vkTransitionImageLayout), "VUID-VkHostImageLayoutTransitionInfo-maintenance9-10799"},
             {Key(Func::vkCmdClearColorImage), ""},         // Not possible to hit with entrypoint
             {Key(Func::vkCmdClearDepthStencilImage), ""},  // Not possible to hit with entrypoint
             {Key(Func::vkCreateImageView), ""},            // Not possible to hit with entrypoint
         }}},
    };

    const auto& result = FindVUID(error, loc, errors);
    assert(!result.empty());
    if (result.empty()) {
        static const std::string unhandled("UNASSIGNED-CoreChecks-unhandled-subresource-range");
        return unhandled;
    }
    return result;
}

const char* GetSpirvInterfaceVariableVUID(const Location& loc, SpirvInterfaceVariableError error) {
    // clang-format off
    switch (error) {
        case SpirvInterfaceVariableError::ShaderStage_07988:
            return
                loc.function == Func::vkCreateGraphicsPipelines  ? "VUID-VkGraphicsPipelineCreateInfo-layout-07988" :
                loc.function == Func::vkCreateComputePipelines   ? "VUID-VkComputePipelineCreateInfo-layout-07988" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR  ? "VUID-VkRayTracingPipelineCreateInfoKHR-layout-07988" :
                loc.function == Func::vkCreateShadersEXT ? "VUID-VkShaderCreateInfoEXT-codeType-10383" :
                kVUIDUndefined;
        case SpirvInterfaceVariableError::Mutable_07990:
            return
                loc.function == Func::vkCreateGraphicsPipelines ? "VUID-VkGraphicsPipelineCreateInfo-layout-07990" :
                loc.function == Func::vkCreateComputePipelines  ? "VUID-VkComputePipelineCreateInfo-layout-07990" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR ? "VUID-VkRayTracingPipelineCreateInfoKHR-layout-07990" :
                loc.function == Func::vkCreateDataGraphPipelinesARM  ? "VUID-VkDataGraphPipelineCreateInfoARM-layout-09769" :
                loc.function == Func::vkCreateShadersEXT ? "VUID-VkShaderCreateInfoEXT-codeType-10384" :
                kVUIDUndefined;
        case SpirvInterfaceVariableError::DescriptorCount_07991:
            return
                loc.function == Func::vkCreateGraphicsPipelines ? "VUID-VkGraphicsPipelineCreateInfo-layout-07991" :
                loc.function == Func::vkCreateComputePipelines  ? "VUID-VkComputePipelineCreateInfo-layout-07991" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR ? "VUID-VkRayTracingPipelineCreateInfoKHR-layout-07991" :
                loc.function == Func::vkCreateDataGraphPipelinesARM  ? "VUID-VkDataGraphPipelineCreateInfoARM-layout-09934" :
                loc.function == Func::vkCreateShadersEXT ? "VUID-VkShaderCreateInfoEXT-codeType-10385" :
                kVUIDUndefined;
        case SpirvInterfaceVariableError::Inline_10391:
            return
                loc.function == Func::vkCreateGraphicsPipelines ? "VUID-VkGraphicsPipelineCreateInfo-None-10391" :
                loc.function == Func::vkCreateComputePipelines  ? "VUID-VkComputePipelineCreateInfo-None-10391" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR ? "VUID-VkRayTracingPipelineCreateInfoKHR-None-10391" :
                loc.function == Func::vkCreateShadersEXT ? "VUID-VkShaderCreateInfoEXT-codeType-10386" :
                kVUIDUndefined;
        case SpirvInterfaceVariableError::DescriptorHeapMapping_11312:
            return
                loc.function == Func::vkCreateGraphicsPipelines ? "VUID-VkGraphicsPipelineCreateInfo-flags-11312" :
                loc.function == Func::vkCreateComputePipelines  ? "VUID-VkComputePipelineCreateInfo-flags-11312" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR ? "VUID-VkRayTracingPipelineCreateInfoKHR-flags-11312" :
                loc.function == Func::vkCreateShadersEXT ? "VUID-VkShaderCreateInfoEXT-flags-11292" :
                kVUIDUndefined;
        case SpirvInterfaceVariableError::PushConstantStage_07987:
            return
                loc.function == Func::vkCreateGraphicsPipelines ? "VUID-VkGraphicsPipelineCreateInfo-layout-07987" :
                loc.function == Func::vkCreateComputePipelines  ? "VUID-VkComputePipelineCreateInfo-layout-07987" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR ? "VUID-VkRayTracingPipelineCreateInfoKHR-layout-07987" :
                loc.function == Func::vkCreateShadersEXT ? "VUID-VkShaderCreateInfoEXT-codeType-10064" :
                kVUIDUndefined;
        case SpirvInterfaceVariableError::PushConstantRange_10069:
            return
                loc.function == Func::vkCreateGraphicsPipelines ? "VUID-VkGraphicsPipelineCreateInfo-layout-10069" :
                loc.function == Func::vkCreateComputePipelines  ? "VUID-VkComputePipelineCreateInfo-layout-10069" :
                loc.function == Func::vkCreateRayTracingPipelinesKHR ? "VUID-VkRayTracingPipelineCreateInfoKHR-layout-10069" :
                loc.function == Func::vkCreateShadersEXT ? "VUID-VkShaderCreateInfoEXT-codeType-10065" :
                kVUIDUndefined;
    }
    return "UNASSIGNED-CoreChecks-unhandled-pipeline-interface-variable";
    // clang-format on
}

const std::string GetDeviceAddressCommandVUID(const Location& loc, DeviceAddressCommandError error) {
    if (error == DeviceAddressCommandError::CompletelyBound_13097) {
        switch (loc.function) {
            case Func::vkCreateAccelerationStructure2KHR:
                return "VUID-VkAccelerationStructureCreateInfo2KHR-addressRange-13097";
            case Func::vkCmdBindIndexBuffer3KHR:
                return "VUID-VkBindIndexBuffer3InfoKHR-addressRange-13097";
            case Func::vkCmdBindVertexBuffers3KHR:
                return "VUID-VkBindVertexBuffer3InfoKHR-addressRange-13097";
            case Func::vkCmdBindTransformFeedbackBuffers2EXT:
            case Func::vkCmdBeginTransformFeedback2EXT:
            case Func::vkCmdEndTransformFeedback2EXT:
            case Func::vkCmdDrawIndirectByteCount2EXT:
                return "VUID-VkBindTransformFeedbackBuffer2InfoEXT-addressRange-13097";
            case Func::vkCmdBeginConditionalRendering2EXT:
                return "VUID-VkConditionalRenderingBeginInfo2EXT-addressRange-13097";
            case Func::vkCmdCopyMemoryToImageKHR:
            case Func::vkCmdCopyImageToMemoryKHR:
                return "VUID-VkDeviceMemoryImageCopyKHR-addressRange-13097";
            case Func::vkCmdDispatchIndirect2KHR:
                return "VUID-VkDispatchIndirect2InfoKHR-addressRange-13097";
            case Func::vkCmdWriteMarkerToMemoryAMD:
                return "VUID-VkMemoryMarkerInfoAMD-dstRange-13097";
            case Func::vkCmdCopyQueryPoolResultsToMemoryKHR:
                return "VUID-vkCmdCopyQueryPoolResultsToMemoryKHR-pDstRange-13097";
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-pDstRange-13097";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-pDstRange-13097";
            case Func::vkCmdDrawIndirect2KHR:
            case Func::vkCmdDrawIndexedIndirect2KHR:
            case Func::vkCmdDrawMeshTasksIndirect2EXT:
                return "VUID-VkDrawIndirect2InfoKHR-addressRange-13097";
            case Func::vkCmdDrawIndirectCount2KHR:
            case Func::vkCmdDrawIndexedIndirectCount2KHR:
            case Func::vkCmdDrawMeshTasksIndirectCount2EXT:
                return (loc.field == Field::addressRange) ? "VUID-VkDrawIndirectCount2InfoKHR-addressRange-13097"
                                                          : "VUID-VkDrawIndirectCount2InfoKHR-countAddressRange-13097";
            case Func::vkCmdPipelineBarrier2KHR:
            case Func::vkCmdPipelineBarrier2:
            case Func::vkCmdSetEvent2KHR:
            case Func::vkCmdSetEvent2:
            case Func::vkCmdWaitEvents2KHR:
            case Func::vkCmdWaitEvents2:
                return "VUID-VkMemoryRangeBarrierKHR-addressRange-13097";
            case Func::vkCmdCopyMemoryKHR:
                return (loc.field == Field::srcRange) ? "VUID-VkDeviceMemoryCopyKHR-srcRange-13097"
                                                      : "VUID-VkDeviceMemoryCopyKHR-dstRange-13097";
            default:
                break;
        }
    } else if (error == DeviceAddressCommandError::Protected_13098) {
        switch (loc.function) {
            case Func::vkCreateAccelerationStructure2KHR:
                return "VUID-VkAccelerationStructureCreateInfo2KHR-addressRange-13098";
            case Func::vkCmdBindIndexBuffer3KHR:
                return "VUID-VkBindIndexBuffer3InfoKHR-addressRange-13098";
            case Func::vkCmdBindVertexBuffers3KHR:
                return "VUID-VkBindVertexBuffer3InfoKHR-addressRange-13098";
            case Func::vkCmdBindTransformFeedbackBuffers2EXT:
            case Func::vkCmdBeginTransformFeedback2EXT:
            case Func::vkCmdEndTransformFeedback2EXT:
            case Func::vkCmdDrawIndirectByteCount2EXT:
                return "VUID-VkBindTransformFeedbackBuffer2InfoEXT-addressRange-13098";
            case Func::vkCmdBeginConditionalRendering2EXT:
                return "VUID-VkConditionalRenderingBeginInfo2EXT-addressRange-13098";
            case Func::vkCmdCopyMemoryToImageKHR:
            case Func::vkCmdCopyImageToMemoryKHR:
                return "VUID-VkDeviceMemoryImageCopyKHR-addressRange-13098";
            case Func::vkCmdDispatchIndirect2KHR:
                return "VUID-VkDispatchIndirect2InfoKHR-addressRange-13098";
            case Func::vkCmdWriteMarkerToMemoryAMD:
                return "VUID-VkMemoryMarkerInfoAMD-dstRange-13098";
            case Func::vkCmdCopyQueryPoolResultsToMemoryKHR:
                return "VUID-vkCmdCopyQueryPoolResultsToMemoryKHR-pDstRange-13098";
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-pDstRange-13098";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-pDstRange-13098";
            case Func::vkCmdDrawIndirect2KHR:
            case Func::vkCmdDrawIndexedIndirect2KHR:
            case Func::vkCmdDrawMeshTasksIndirect2EXT:
                return "VUID-VkDrawIndirect2InfoKHR-addressRange-13098";
            case Func::vkCmdDrawIndirectCount2KHR:
            case Func::vkCmdDrawIndexedIndirectCount2KHR:
            case Func::vkCmdDrawMeshTasksIndirectCount2EXT:
                return (loc.field == Field::addressRange) ? "VUID-VkDrawIndirectCount2InfoKHR-addressRange-13098"
                                                          : "VUID-VkDrawIndirectCount2InfoKHR-countAddressRange-13098";
            case Func::vkCmdPipelineBarrier2KHR:
            case Func::vkCmdPipelineBarrier2:
            case Func::vkCmdSetEvent2KHR:
            case Func::vkCmdSetEvent2:
            case Func::vkCmdWaitEvents2KHR:
            case Func::vkCmdWaitEvents2:
                return "VUID-VkMemoryRangeBarrierKHR-addressRange-13098";
            case Func::vkCmdCopyMemoryKHR:
                return (loc.field == Field::srcRange) ? "VUID-VkDeviceMemoryCopyKHR-srcRange-13098"
                                                      : "VUID-VkDeviceMemoryCopyKHR-dstRange-13098";
            default:
                break;
        }
    } else if (error == DeviceAddressCommandError::Protected_13099) {
        switch (loc.function) {
            case Func::vkCreateAccelerationStructure2KHR:
                return "VUID-VkAccelerationStructureCreateInfo2KHR-addressRange-13099";
            case Func::vkCmdBindIndexBuffer3KHR:
                return "VUID-VkBindIndexBuffer3InfoKHR-addressRange-13099";
            case Func::vkCmdBindVertexBuffers3KHR:
                return "VUID-VkBindVertexBuffer3InfoKHR-addressRange-13099";
            case Func::vkCmdBindTransformFeedbackBuffers2EXT:
            case Func::vkCmdBeginTransformFeedback2EXT:
            case Func::vkCmdEndTransformFeedback2EXT:
            case Func::vkCmdDrawIndirectByteCount2EXT:
                return "VUID-VkBindTransformFeedbackBuffer2InfoEXT-addressRange-13099";
            case Func::vkCmdBeginConditionalRendering2EXT:
                return "VUID-VkConditionalRenderingBeginInfo2EXT-addressRange-13099";
            case Func::vkCmdCopyMemoryToImageKHR:
            case Func::vkCmdCopyImageToMemoryKHR:
                return "VUID-VkDeviceMemoryImageCopyKHR-addressRange-13099";
            case Func::vkCmdDispatchIndirect2KHR:
                return "VUID-VkDispatchIndirect2InfoKHR-addressRange-13099";
            case Func::vkCmdWriteMarkerToMemoryAMD:
                return "VUID-VkMemoryMarkerInfoAMD-dstRange-13099";
            case Func::vkCmdCopyQueryPoolResultsToMemoryKHR:
                return "VUID-vkCmdCopyQueryPoolResultsToMemoryKHR-pDstRange-13099";
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-pDstRange-13099";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-pDstRange-13099";
            case Func::vkCmdDrawIndirect2KHR:
            case Func::vkCmdDrawIndexedIndirect2KHR:
            case Func::vkCmdDrawMeshTasksIndirect2EXT:
                return "VUID-VkDrawIndirect2InfoKHR-addressRange-13099";
            case Func::vkCmdDrawIndirectCount2KHR:
            case Func::vkCmdDrawIndexedIndirectCount2KHR:
            case Func::vkCmdDrawMeshTasksIndirectCount2EXT:
                return (loc.field == Field::addressRange) ? "VUID-VkDrawIndirectCount2InfoKHR-addressRange-13099"
                                                          : "VUID-VkDrawIndirectCount2InfoKHR-countAddressRange-13099";
            case Func::vkCmdPipelineBarrier2KHR:
            case Func::vkCmdPipelineBarrier2:
            case Func::vkCmdSetEvent2KHR:
            case Func::vkCmdSetEvent2:
            case Func::vkCmdWaitEvents2KHR:
            case Func::vkCmdWaitEvents2:
                return "VUID-VkMemoryRangeBarrierKHR-addressRange-13099";
            case Func::vkCmdCopyMemoryKHR:
                return (loc.field == Field::srcRange) ? "VUID-VkDeviceMemoryCopyKHR-srcRange-13099"
                                                      : "VUID-VkDeviceMemoryCopyKHR-dstRange-13099";
            default:
                break;
        }
    } else if (error == DeviceAddressCommandError::Storage_13122) {
        switch (loc.function) {
            case Func::vkCreateAccelerationStructure2KHR:
                return "VUID-VkAccelerationStructureCreateInfo2KHR-addressRange-13122";
            case Func::vkCmdBindIndexBuffer3KHR:
                return "VUID-VkBindIndexBuffer3InfoKHR-addressRange-13122";
            case Func::vkCmdBindVertexBuffers3KHR:
                return "VUID-VkBindVertexBuffer3InfoKHR-addressRange-13122";
            case Func::vkCmdBindTransformFeedbackBuffers2EXT:
            case Func::vkCmdBeginTransformFeedback2EXT:
            case Func::vkCmdEndTransformFeedback2EXT:
            case Func::vkCmdDrawIndirectByteCount2EXT:
                return "VUID-VkBindTransformFeedbackBuffer2InfoEXT-addressRange-13122";
            case Func::vkCmdBeginConditionalRendering2EXT:
                return "VUID-VkConditionalRenderingBeginInfo2EXT-addressRange-13122";
            case Func::vkCmdCopyMemoryToImageKHR:
            case Func::vkCmdCopyImageToMemoryKHR:
                return "VUID-VkDeviceMemoryImageCopyKHR-addressRange-13122";
            case Func::vkCmdDispatchIndirect2KHR:
                return "VUID-VkDispatchIndirect2InfoKHR-addressRange-13122";
            case Func::vkCmdWriteMarkerToMemoryAMD:
                return "VUID-VkMemoryMarkerInfoAMD-dstRange-13122";
            case Func::vkCmdCopyQueryPoolResultsToMemoryKHR:
                return "VUID-vkCmdCopyQueryPoolResultsToMemoryKHR-pDstRange-13122";
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-pDstRange-13122";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-pDstRange-13122";
            case Func::vkCmdDrawIndirect2KHR:
            case Func::vkCmdDrawIndexedIndirect2KHR:
            case Func::vkCmdDrawMeshTasksIndirect2EXT:
                return "VUID-VkDrawIndirect2InfoKHR-addressRange-13122";
            case Func::vkCmdDrawIndirectCount2KHR:
            case Func::vkCmdDrawIndexedIndirectCount2KHR:
            case Func::vkCmdDrawMeshTasksIndirectCount2EXT:
                return (loc.field == Field::addressRange) ? "VUID-VkDrawIndirectCount2InfoKHR-addressRange-13122"
                                                          : "VUID-VkDrawIndirectCount2InfoKHR-countAddressRange-13122";
            case Func::vkCmdPipelineBarrier2KHR:
            case Func::vkCmdPipelineBarrier2:
            case Func::vkCmdSetEvent2KHR:
            case Func::vkCmdSetEvent2:
            case Func::vkCmdWaitEvents2KHR:
            case Func::vkCmdWaitEvents2:
                return "VUID-VkMemoryRangeBarrierKHR-addressRange-13122";
            case Func::vkCmdCopyMemoryKHR:
                return (loc.field == Field::srcRange) ? "VUID-VkDeviceMemoryCopyKHR-srcRange-13122"
                                                      : "VUID-VkDeviceMemoryCopyKHR-dstRange-13122";
            default:
                break;
        }
    } else if (error == DeviceAddressCommandError::Storage_13123) {
        switch (loc.function) {
            case Func::vkCreateAccelerationStructure2KHR:
                return "VUID-VkAccelerationStructureCreateInfo2KHR-addressRange-13123";
            case Func::vkCmdBindIndexBuffer3KHR:
                return "VUID-VkBindIndexBuffer3InfoKHR-addressRange-13123";
            case Func::vkCmdBindVertexBuffers3KHR:
                return "VUID-VkBindVertexBuffer3InfoKHR-addressRange-13123";
            case Func::vkCmdBindTransformFeedbackBuffers2EXT:
            case Func::vkCmdBeginTransformFeedback2EXT:
            case Func::vkCmdEndTransformFeedback2EXT:
            case Func::vkCmdDrawIndirectByteCount2EXT:
                return "VUID-VkBindTransformFeedbackBuffer2InfoEXT-addressRange-13123";
            case Func::vkCmdBeginConditionalRendering2EXT:
                return "VUID-VkConditionalRenderingBeginInfo2EXT-addressRange-13123";
            case Func::vkCmdCopyMemoryToImageKHR:
            case Func::vkCmdCopyImageToMemoryKHR:
                return "VUID-VkDeviceMemoryImageCopyKHR-addressRange-13123";
            case Func::vkCmdDispatchIndirect2KHR:
                return "VUID-VkDispatchIndirect2InfoKHR-addressRange-13123";
            case Func::vkCmdWriteMarkerToMemoryAMD:
                return "VUID-VkMemoryMarkerInfoAMD-dstRange-13123";
            case Func::vkCmdCopyQueryPoolResultsToMemoryKHR:
                return "VUID-vkCmdCopyQueryPoolResultsToMemoryKHR-pDstRange-13123";
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-pDstRange-13123";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-pDstRange-13123";
            case Func::vkCmdDrawIndirect2KHR:
            case Func::vkCmdDrawIndexedIndirect2KHR:
            case Func::vkCmdDrawMeshTasksIndirect2EXT:
                return "VUID-VkDrawIndirect2InfoKHR-addressRange-13123";
            case Func::vkCmdDrawIndirectCount2KHR:
            case Func::vkCmdDrawIndexedIndirectCount2KHR:
            case Func::vkCmdDrawMeshTasksIndirectCount2EXT:
                return (loc.field == Field::addressRange) ? "VUID-VkDrawIndirectCount2InfoKHR-addressRange-13123"
                                                          : "VUID-VkDrawIndirectCount2InfoKHR-countAddressRange-13123";
            case Func::vkCmdPipelineBarrier2KHR:
            case Func::vkCmdPipelineBarrier2:
            case Func::vkCmdSetEvent2KHR:
            case Func::vkCmdSetEvent2:
            case Func::vkCmdWaitEvents2KHR:
            case Func::vkCmdWaitEvents2:
                return "VUID-VkMemoryRangeBarrierKHR-addressRange-13123";
            case Func::vkCmdCopyMemoryKHR:
                return (loc.field == Field::srcRange) ? "VUID-VkDeviceMemoryCopyKHR-srcRange-13123"
                                                      : "VUID-VkDeviceMemoryCopyKHR-dstRange-13123";
            default:
                break;
        }
    } else if (error == DeviceAddressCommandError::Xfb_13124) {
        switch (loc.function) {
            case Func::vkCreateAccelerationStructure2KHR:
                return "VUID-VkAccelerationStructureCreateInfo2KHR-addressRange-13124";
            case Func::vkCmdBindIndexBuffer3KHR:
                return "VUID-VkBindIndexBuffer3InfoKHR-addressRange-13124";
            case Func::vkCmdBindVertexBuffers3KHR:
                return "VUID-VkBindVertexBuffer3InfoKHR-addressRange-13124";
            case Func::vkCmdBindTransformFeedbackBuffers2EXT:
            case Func::vkCmdBeginTransformFeedback2EXT:
            case Func::vkCmdEndTransformFeedback2EXT:
            case Func::vkCmdDrawIndirectByteCount2EXT:
                return "VUID-VkBindTransformFeedbackBuffer2InfoEXT-addressRange-13124";
            case Func::vkCmdBeginConditionalRendering2EXT:
                return "VUID-VkConditionalRenderingBeginInfo2EXT-addressRange-13124";
            case Func::vkCmdCopyMemoryToImageKHR:
            case Func::vkCmdCopyImageToMemoryKHR:
                return "VUID-VkDeviceMemoryImageCopyKHR-addressRange-13124";
            case Func::vkCmdDispatchIndirect2KHR:
                return "VUID-VkDispatchIndirect2InfoKHR-addressRange-13124";
            case Func::vkCmdWriteMarkerToMemoryAMD:
                return "VUID-VkMemoryMarkerInfoAMD-dstRange-13124";
            case Func::vkCmdCopyQueryPoolResultsToMemoryKHR:
                return "VUID-vkCmdCopyQueryPoolResultsToMemoryKHR-pDstRange-13124";
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-pDstRange-13124";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-pDstRange-13124";
            case Func::vkCmdDrawIndirect2KHR:
            case Func::vkCmdDrawIndexedIndirect2KHR:
            case Func::vkCmdDrawMeshTasksIndirect2EXT:
                return "VUID-VkDrawIndirect2InfoKHR-addressRange-13124";
            case Func::vkCmdDrawIndirectCount2KHR:
            case Func::vkCmdDrawIndexedIndirectCount2KHR:
            case Func::vkCmdDrawMeshTasksIndirectCount2EXT:
                return (loc.field == Field::addressRange) ? "VUID-VkDrawIndirectCount2InfoKHR-addressRange-13124"
                                                          : "VUID-VkDrawIndirectCount2InfoKHR-countAddressRange-13124";
            case Func::vkCmdPipelineBarrier2KHR:
            case Func::vkCmdPipelineBarrier2:
            case Func::vkCmdSetEvent2KHR:
            case Func::vkCmdSetEvent2:
            case Func::vkCmdWaitEvents2KHR:
            case Func::vkCmdWaitEvents2:
                return "VUID-VkMemoryRangeBarrierKHR-addressRange-13124";
            case Func::vkCmdCopyMemoryKHR:
                return (loc.field == Field::srcRange) ? "VUID-VkDeviceMemoryCopyKHR-srcRange-13124"
                                                      : "VUID-VkDeviceMemoryCopyKHR-dstRange-13124";
            default:
                break;
        }
    } else if (error == DeviceAddressCommandError::Xfb_13125) {
        switch (loc.function) {
            case Func::vkCreateAccelerationStructure2KHR:
                return "VUID-VkAccelerationStructureCreateInfo2KHR-addressRange-13125";
            case Func::vkCmdBindIndexBuffer3KHR:
                return "VUID-VkBindIndexBuffer3InfoKHR-addressRange-13125";
            case Func::vkCmdBindVertexBuffers3KHR:
                return "VUID-VkBindVertexBuffer3InfoKHR-addressRange-13125";
            case Func::vkCmdBindTransformFeedbackBuffers2EXT:
            case Func::vkCmdBeginTransformFeedback2EXT:
            case Func::vkCmdEndTransformFeedback2EXT:
            case Func::vkCmdDrawIndirectByteCount2EXT:
                return "VUID-VkBindTransformFeedbackBuffer2InfoEXT-addressRange-13125";
            case Func::vkCmdBeginConditionalRendering2EXT:
                return "VUID-VkConditionalRenderingBeginInfo2EXT-addressRange-13125";
            case Func::vkCmdCopyMemoryToImageKHR:
            case Func::vkCmdCopyImageToMemoryKHR:
                return "VUID-VkDeviceMemoryImageCopyKHR-addressRange-13125";
            case Func::vkCmdDispatchIndirect2KHR:
                return "VUID-VkDispatchIndirect2InfoKHR-addressRange-13125";
            case Func::vkCmdWriteMarkerToMemoryAMD:
                return "VUID-VkMemoryMarkerInfoAMD-dstRange-13125";
            case Func::vkCmdCopyQueryPoolResultsToMemoryKHR:
                return "VUID-vkCmdCopyQueryPoolResultsToMemoryKHR-pDstRange-13125";
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-pDstRange-13125";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-pDstRange-13125";
            case Func::vkCmdDrawIndirect2KHR:
            case Func::vkCmdDrawIndexedIndirect2KHR:
            case Func::vkCmdDrawMeshTasksIndirect2EXT:
                return "VUID-VkDrawIndirect2InfoKHR-addressRange-13125";
            case Func::vkCmdDrawIndirectCount2KHR:
            case Func::vkCmdDrawIndexedIndirectCount2KHR:
            case Func::vkCmdDrawMeshTasksIndirectCount2EXT:
                return (loc.field == Field::addressRange) ? "VUID-VkDrawIndirectCount2InfoKHR-addressRange-13125"
                                                          : "VUID-VkDrawIndirectCount2InfoKHR-countAddressRange-13125";
            case Func::vkCmdPipelineBarrier2KHR:
            case Func::vkCmdPipelineBarrier2:
            case Func::vkCmdSetEvent2KHR:
            case Func::vkCmdSetEvent2:
            case Func::vkCmdWaitEvents2KHR:
            case Func::vkCmdWaitEvents2:
                return "VUID-VkMemoryRangeBarrierKHR-addressRange-13125";
            case Func::vkCmdCopyMemoryKHR:
                return (loc.field == Field::srcRange) ? "VUID-VkDeviceMemoryCopyKHR-srcRange-13125"
                                                      : "VUID-VkDeviceMemoryCopyKHR-dstRange-13125";
            default:
                break;
        }
    } else if (error == DeviceAddressCommandError::UnprotectedCommandBuffer) {
        switch (loc.function) {
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-commandBuffer-13003";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-commandBuffer-13010";
            case Func::vkCmdCopyMemoryKHR:
                return (loc.field == Field::srcFlags) ? "VUID-vkCmdCopyMemoryKHR-commandBuffer-13012"
                                                      : "VUID-vkCmdCopyMemoryKHR-commandBuffer-13013";
            default:
                break;
        }
    } else if (error == DeviceAddressCommandError::ProtectedCommandBuffer) {
        switch (loc.function) {
            case Func::vkCmdFillMemoryKHR:
                return "VUID-vkCmdFillMemoryKHR-commandBuffer-13004";
            case Func::vkCmdUpdateMemoryKHR:
                return "VUID-vkCmdUpdateMemoryKHR-commandBuffer-13011";
            case Func::vkCmdCopyMemoryKHR:
                return "VUID-vkCmdCopyMemoryKHR-commandBuffer-13014";
            default:
                break;
        }
    }
    assert(false);
    static const std::string unhandled("UNASSIGNED-unhandled-DeviceAddressCommand");
    return unhandled;
}

const char* GetDrawDispatchIndirectVUID(const Location& loc, DrawDispatchIndirectError error) {
    switch (loc.function) {
        case Func::vkCmdDrawIndirect:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawIndirect-commandBuffer-02711";
            } else if (error == DrawDispatchIndirectError::CONTIGUOUS_MEMORY_02708) {
                return "VUID-vkCmdDrawIndirect-buffer-02708";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDrawIndirect-buffer-02709";
            }
            break;
        case Func::vkCmdDrawIndexedIndirect:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawIndexedIndirect-commandBuffer-02711";
            } else if (error == DrawDispatchIndirectError::CONTIGUOUS_MEMORY_02708) {
                return "VUID-vkCmdDrawIndexedIndirect-buffer-02708";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDrawIndexedIndirect-buffer-02709";
            }
            break;
        case Func::vkCmdDispatchIndirect:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDispatchIndirect-commandBuffer-02711";
            } else if (error == DrawDispatchIndirectError::CONTIGUOUS_MEMORY_02708) {
                return "VUID-vkCmdDispatchIndirect-buffer-02708";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDispatchIndirect-buffer-02709";
            }
            break;
        case Func::vkCmdDrawIndirectCount:
        case Func::vkCmdDrawIndirectCountKHR:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawIndirectCount-commandBuffer-02711";
            } else if (error == DrawDispatchIndirectError::CONTIGUOUS_MEMORY_02708) {
                return "VUID-vkCmdDrawIndirectCount-buffer-02708";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDrawIndirectCount-buffer-02709";
            } else if (error == DrawDispatchIndirectError::COUNT_CONTIGUOUS_MEMORY_02714) {
                return "VUID-vkCmdDrawIndirectCount-countBuffer-02714";
            } else if (error == DrawDispatchIndirectError::COUNT_BUFFER_02715) {
                return "VUID-vkCmdDrawIndirectCount-countBuffer-02715";
            } else if (error == DrawDispatchIndirectError::COUNT_OFFSET_04129) {
                return "VUID-vkCmdDrawIndirectCount-countBufferOffset-04129";
            }
            break;
        case Func::vkCmdDrawIndexedIndirectCount:
        case Func::vkCmdDrawIndexedIndirectCountKHR:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawIndexedIndirectCount-commandBuffer-02711";
            } else if (error == DrawDispatchIndirectError::CONTIGUOUS_MEMORY_02708) {
                return "VUID-vkCmdDrawIndexedIndirectCount-buffer-02708";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDrawIndexedIndirectCount-buffer-02709";
            } else if (error == DrawDispatchIndirectError::COUNT_CONTIGUOUS_MEMORY_02714) {
                return "VUID-vkCmdDrawIndexedIndirectCount-countBuffer-02714";
            } else if (error == DrawDispatchIndirectError::COUNT_BUFFER_02715) {
                return "VUID-vkCmdDrawIndexedIndirectCount-countBuffer-02715";
            } else if (error == DrawDispatchIndirectError::COUNT_OFFSET_04129) {
                return "VUID-vkCmdDrawIndexedIndirectCount-countBufferOffset-04129";
            }
            break;
        case Func::vkCmdDrawMeshTasksIndirectCountNV:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountNV-commandBuffer-02711";
            } else if (error == DrawDispatchIndirectError::CONTIGUOUS_MEMORY_02708) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountNV-buffer-02708";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountNV-buffer-02709";
            } else if (error == DrawDispatchIndirectError::COUNT_CONTIGUOUS_MEMORY_02714) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountNV-countBuffer-02714";
            } else if (error == DrawDispatchIndirectError::COUNT_BUFFER_02715) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountNV-countBuffer-02715";
            } else if (error == DrawDispatchIndirectError::COUNT_OFFSET_04129) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountNV-countBufferOffset-04129";
            }
            break;
        case Func::vkCmdDrawMeshTasksIndirectNV:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawMeshTasksIndirectNV-commandBuffer-02711";
            } else if (error == DrawDispatchIndirectError::CONTIGUOUS_MEMORY_02708) {
                return "VUID-vkCmdDrawMeshTasksIndirectNV-buffer-02708";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDrawMeshTasksIndirectNV-buffer-02709";
            }
            break;
        case Func::vkCmdDrawMeshTasksIndirectEXT:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawMeshTasksIndirectEXT-commandBuffer-02711";
            } else if (error == DrawDispatchIndirectError::CONTIGUOUS_MEMORY_02708) {
                return "VUID-vkCmdDrawMeshTasksIndirectEXT-buffer-02708";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDrawMeshTasksIndirectEXT-buffer-02709";
            }
            break;
        case Func::vkCmdDrawMeshTasksIndirectCountEXT:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountEXT-commandBuffer-02711";
            } else if (error == DrawDispatchIndirectError::CONTIGUOUS_MEMORY_02708) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountEXT-buffer-02708";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountEXT-buffer-02709";
            } else if (error == DrawDispatchIndirectError::COUNT_CONTIGUOUS_MEMORY_02714) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountEXT-countBuffer-02714";
            } else if (error == DrawDispatchIndirectError::COUNT_BUFFER_02715) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountEXT-countBuffer-02715";
            } else if (error == DrawDispatchIndirectError::COUNT_OFFSET_04129) {
                return "VUID-vkCmdDrawMeshTasksIndirectCountEXT-countBufferOffset-04129";
            }
            break;
        case Func::vkCmdDrawIndirectByteCountEXT:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawIndirectByteCountEXT-commandBuffer-02646";
            } else if (error == DrawDispatchIndirectError::CONTIGUOUS_MEMORY_02708) {
                return "VUID-vkCmdDrawIndirectByteCountEXT-counterBuffer-04567";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDrawIndirectByteCountEXT-counterBuffer-02290";
            }
            break;
        case Func::vkCmdDrawIndirectByteCount2EXT:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawIndirectByteCount2EXT-commandBuffer-02646";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-vkCmdDrawIndirectByteCount2EXT-pInfo-13061";
            }
            break;
        case Func::vkCmdDrawIndirect2KHR:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawIndirect2KHR-commandBuffer-13057";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-VkDrawIndirect2InfoKHR-addressRange-13107";
            }
            break;
        case Func::vkCmdDrawIndexedIndirect2KHR:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawIndexedIndirect2KHR-commandBuffer-13059";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-VkDrawIndirect2InfoKHR-addressRange-13107";
            }
            break;
        case Func::vkCmdDrawIndirectCount2KHR:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawIndirectCount2KHR-commandBuffer-13058";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-VkDrawIndirectCount2InfoKHR-addressRange-13107";
            } else if (error == DrawDispatchIndirectError::COUNT_BUFFER_02715) {
                return "VUID-VkDrawIndirectCount2InfoKHR-countAddressRange-13114";
            }
            break;
        case Func::vkCmdDrawIndexedIndirectCount2KHR:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawIndexedIndirectCount2KHR-commandBuffer-13060";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-VkDrawIndirectCount2InfoKHR-addressRange-13107";
            } else if (error == DrawDispatchIndirectError::COUNT_BUFFER_02715) {
                return "VUID-VkDrawIndirectCount2InfoKHR-countAddressRange-13114";
            }
            break;
        case Func::vkCmdDispatchIndirect2KHR:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDispatchIndirect2KHR-commandBuffer-13049";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-VkDispatchIndirect2InfoKHR-addressRange-13107";
            }
            break;
        case Func::vkCmdDrawMeshTasksIndirect2EXT:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawMeshTasksIndirect2EXT-commandBuffer-13067";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-VkDrawIndirect2InfoKHR-addressRange-13107";
            }
            break;
        case Func::vkCmdDrawMeshTasksIndirectCount2EXT:
            if (error == DrawDispatchIndirectError::PROTECTED_CD_02711) {
                return "VUID-vkCmdDrawMeshTasksIndirectCount2EXT-commandBuffer-13068";
            } else if (error == DrawDispatchIndirectError::BUFFER_02709) {
                return "VUID-VkDrawIndirectCount2InfoKHR-addressRange-13107";
            }
            break;
        default:
            break;
    }

    return kVUIDUndefined;
}

}  // namespace vvl