/*
 * Copyright (c) 2019-2026 Valve Corporation
 * Copyright (c) 2019-2026 LunarG, Inc.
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

#include "sync/sync_common.h"
#include "state_tracker/buffer_state.h"
#include "state_tracker/pipeline_state.h"

namespace syncval {

const AccessRange kFullRange(0, std::numeric_limits<VkDeviceSize>::max());

AccessRange MakeRange(VkDeviceSize start, VkDeviceSize size) { return AccessRange(start, start + size); }

AccessRange MakeRange(const vvl::Buffer& buffer, VkDeviceSize offset, VkDeviceSize size) {
    if (offset >= buffer.GetSize()) {
        return {};
    }
    VkDeviceSize end;
    if (size == VK_WHOLE_SIZE) {
        end = buffer.GetSize();
    } else {
        end = std::min(offset + size, buffer.GetSize());
    }
    return AccessRange(offset, end);
}

AttachmentOrdering GetPipelineAttachmentOrdering(const vvl::Pipeline& pipeline, VkImageAspectFlags aspect,
                                                 AttachmentOrdering default_ordering) {
    if (aspect & kColorAspects) {
        const auto* blend_state = pipeline.ColorBlendState();
        if (blend_state &&
            (blend_state->flags & VK_PIPELINE_COLOR_BLEND_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_BIT_EXT)) {
            return AttachmentOrdering::kRasterizationOrderColorAttachment;
        }
    } else if (const auto* ds_state = pipeline.DepthStencilState()) {
        // Valid callers always pass a single aspect: writes pass depth or stencil
        // explicitly, and input attachment image views can only select one aspect per spec.
        // If both bits are set, the input is invalid and we fall back to default_ordering
        if ((aspect == VK_IMAGE_ASPECT_DEPTH_BIT &&
             (ds_state->flags & VK_PIPELINE_DEPTH_STENCIL_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_DEPTH_ACCESS_BIT_EXT)) ||
            (aspect == VK_IMAGE_ASPECT_STENCIL_BIT &&
             (ds_state->flags & VK_PIPELINE_DEPTH_STENCIL_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_STENCIL_ACCESS_BIT_EXT))) {
            return AttachmentOrdering::kRasterizationOrderDepthStencilAttachment;
        }
    }
    return default_ordering;
}

}  // namespace syncval
