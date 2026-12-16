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
#pragma once

#include "sync/sync_image_encoding.h"
#include "containers/limits.h"
#include "containers/range.h"
#include "generated/sync_validation_types.h"
#include <vulkan/vulkan.h>

namespace vvl {
class Buffer;
class Pipeline;
}  // namespace vvl

namespace syncval {

using ImageRangeGen = ImageRangeGenerator;

using QueueId = uint32_t;
constexpr QueueId kQueueIdInvalid = QueueId(vvl::kNoIndex32);

// Tags are local to a command buffer recording and become global across queues at submission
using ResourceUsageTag = size_t;
using ResourceUsageRange = vvl::range<ResourceUsageTag>;

// Indicates the absence of a tag. During hazard reporting, an invalid prior tag
// means that both accesses belong to the same command
constexpr ResourceUsageTag kInvalidTag = std::numeric_limits<ResourceUsageTag>::max();

struct ResourceUsageTagEx {
    ResourceUsageTag tag = kInvalidTag;

    // Index into the handle array of the recording that performed the access
    uint32_t handle_index = vvl::kNoIndex32;
};

using ResourceAddress = VkDeviceSize;
using AccessRange = vvl::range<ResourceAddress>;
extern const AccessRange kFullRange;

AccessRange MakeRange(VkDeviceSize start, VkDeviceSize size);
AccessRange MakeRange(const vvl::Buffer& buffer, VkDeviceSize offset, VkDeviceSize size);
inline const SyncAccessInfo& GetAccessInfo(SyncAccessIndex access) { return GetSyncAccessInfos()[access]; }

inline bool LoadOpWrites(VkAttachmentLoadOp load_op) {
    return load_op == VK_ATTACHMENT_LOAD_OP_CLEAR || load_op == VK_ATTACHMENT_LOAD_OP_DONT_CARE;
}

// STORE_OP_NONE behaves like DONT_CARE when the load operation writes to the attachment.
// Writes from other attachment operations are not accounted for here
inline bool StoreOpWrites(VkAttachmentStoreOp store_op, VkAttachmentLoadOp load_op) {
    return store_op != VK_ATTACHMENT_STORE_OP_NONE || LoadOpWrites(load_op);
}

inline bool IsColorAttachmentWriteEnabled(uint32_t location, uint32_t color_attachment_count, uint32_t color_write_enabled_mask) {
    // NOTE: The 32-bit mask matches existing color attachment state tracking.
    // Another reason to keep this practical limit is that a larger mask would
    // increase the size of every stored draw command (DrawAttachmentCommand::Storage)
    return location < color_attachment_count && location < 32 && (color_write_enabled_mask & (1u << location)) != 0;
}

// Keep the enum values in sync with the order of entries in kOrderingRules
enum class AttachmentOrdering : uint8_t {
    kNone,
    kColorAttachment,
    kDepthStencilAttachment,
    kColorAndDepthStencil,
    kRasterizationOrderColorAttachment,
    kRasterizationOrderDepthStencilAttachment,
    kNumOrderings,
};

AttachmentOrdering GetPipelineAttachmentOrdering(const vvl::Pipeline& pipeline, VkImageAspectFlags aspect,
                                                 AttachmentOrdering default_ordering);

constexpr VkImageAspectFlags kColorAspects =
    VK_IMAGE_ASPECT_COLOR_BIT | VK_IMAGE_ASPECT_PLANE_0_BIT | VK_IMAGE_ASPECT_PLANE_1_BIT | VK_IMAGE_ASPECT_PLANE_2_BIT;
constexpr VkImageAspectFlags kDepthStencilAspects = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;

struct SyncFlag {
    enum : uint8_t {
        kPresent = 0x01,
        kMarker = 0x02,
        kExternalDependenciesMissFinalTransition = 0x04,
    };
};
using SyncFlags = uint8_t;

}  // namespace syncval
