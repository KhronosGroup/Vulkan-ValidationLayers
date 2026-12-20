/* Copyright (c) 2015-2026 The Khronos Group Inc.
 * Copyright (c) 2015-2026 Valve Corporation
 * Copyright (c) 2015-2026 LunarG, Inc.
 * Copyright (C) 2015-2026 Google Inc.
 * Copyright (C) 2026 Qualcomm Technologies, Inc.
 * Modifications Copyright (C) 2020-2022 Advanced Micro Devices, Inc. All rights reserved.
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

#include <algorithm>
#include <assert.h>
#include <sstream>
#include <string>
#include <vector>

#include <vulkan/vk_enum_string_helper.h>
#include <vulkan/utility/vk_format_utils.h>
#include <vulkan/vulkan_core.h>
#include "containers/container_utils.h"
#include "containers/custom_containers.h"
#include "core_checks/cc_state_tracker.h"
#include "core_checks/cc_vuid_maps.h"
#include "core_validation.h"
#include "drawdispatch/drawdispatch_vuids.h"
#include "error_message/error_location.h"
#include "error_message/logging.h"
#include "generated/error_location_helper.h"
#include "generated/extended_flags_helper_generator.h"
#include "utils/convert_utils.h"
#include "error_message/error_strings.h"
#include "state_tracker/buffer_state.h"
#include "state_tracker/image_state.h"
#include "state_tracker/render_pass_state.h"
#include "state_tracker/cmd_buffer_state.h"
#include "utils/math_utils.h"
#include "utils/image_utils.h"
#include "utils/action_command_utils.h"
#include "utils/vk_api_utils.h"

namespace vvl {
template <typename T>
T GetQuotientCeil(T numerator, T denominator) {
    denominator = std::max(denominator, T{1});
    return static_cast<T>(std::ceil(static_cast<double>(numerator) / static_cast<double>(denominator)));
}
}  // namespace vvl

bool CoreChecks::ValidateAttachmentCompatibility(const VulkanTypedHandle& rp1_object, const vvl::RenderPass& rp1_state,
                                                 const VulkanTypedHandle& rp2_object, const vvl::RenderPass& rp2_state,
                                                 uint32_t primary_attachment, uint32_t secondary_attachment,
                                                 const Location& caller_loc, const Location& attachment_loc,
                                                 const char* vuid) const {
    bool skip = false;
    const auto& primary_pass_ci = rp1_state.create_info;
    const auto& secondary_pass_ci = rp2_state.create_info;
    if (primary_pass_ci.attachmentCount <= primary_attachment) {
        primary_attachment = VK_ATTACHMENT_UNUSED;
    }
    if (secondary_pass_ci.attachmentCount <= secondary_attachment) {
        secondary_attachment = VK_ATTACHMENT_UNUSED;
    }
    if (primary_attachment == VK_ATTACHMENT_UNUSED && secondary_attachment == VK_ATTACHMENT_UNUSED) {
        return skip;
    }
    if (primary_attachment == VK_ATTACHMENT_UNUSED) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(caller_loc, vuid), objlist, caller_loc,
                         "%s is incompatible between %s (from %s) and %s (from %s), "
                         "the first is VK_ATTACHMENT_UNUSED while the second is %s.",
                         attachment_loc.Fields().c_str(), FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(),
                         FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str(),
                         string_Attachment(secondary_attachment).c_str());
        return skip;
    }
    if (secondary_attachment == VK_ATTACHMENT_UNUSED) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(caller_loc, vuid), objlist, caller_loc,
                         "%s is incompatible between %s (from %s) and %s (from %s), "
                         "the first is %s while the second is VK_ATTACHMENT_UNUSED.",
                         attachment_loc.Fields().c_str(), FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(),
                         FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str(),
                         string_Attachment(primary_attachment).c_str());
        return skip;
    }
    if (primary_pass_ci.pAttachments[primary_attachment].format != secondary_pass_ci.pAttachments[secondary_attachment].format) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(caller_loc, vuid), objlist, caller_loc,
                         "%s is incompatible between %s (from %s) and %s (from %s), "
                         "pAttachments[%" PRIu32 "].format (%s) != pAttachments[%" PRIu32 "].format (%s).",
                         attachment_loc.Fields().c_str(), FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(),
                         FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str(), primary_attachment,
                         string_VkFormat(primary_pass_ci.pAttachments[primary_attachment].format), secondary_attachment,
                         string_VkFormat(secondary_pass_ci.pAttachments[secondary_attachment].format));
    }
    if (primary_pass_ci.pAttachments[primary_attachment].samples != secondary_pass_ci.pAttachments[secondary_attachment].samples) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |=
            LogError(vvl::GetRenderPassCompatibilityVUID(caller_loc, vuid), objlist, caller_loc,
                     "%s is incompatible between %s (from %s) and %s (from %s), "
                     "pAttachments[%" PRIu32 "].samples (%s) != pAttachments[%" PRIu32 "].samples (%s).",
                     attachment_loc.Fields().c_str(), FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(),
                     FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str(), primary_attachment,
                     string_VkSampleCountFlagBits(primary_pass_ci.pAttachments[primary_attachment].samples), secondary_attachment,
                     string_VkSampleCountFlagBits(secondary_pass_ci.pAttachments[secondary_attachment].samples));
    }

    constexpr VkAttachmentDescriptionFlags ignored_flags = VK_ATTACHMENT_DESCRIPTION_RESOLVE_SKIP_TRANSFER_FUNCTION_BIT_KHR |
                                                           VK_ATTACHMENT_DESCRIPTION_RESOLVE_ENABLE_TRANSFER_FUNCTION_BIT_KHR;
    if ((primary_pass_ci.pAttachments[primary_attachment].flags & ~ignored_flags) !=
        (secondary_pass_ci.pAttachments[secondary_attachment].flags & ~ignored_flags)) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(caller_loc, vuid), objlist, caller_loc,
                         "%s is incompatible between %s (from %s) and %s (from %s), "
                         "pAttachments[%" PRIu32 "].flags (%s) != pAttachments[%" PRIu32 "].flags (%s).",
                         attachment_loc.Fields().c_str(), FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(),
                         FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str(), primary_attachment,
                         string_VkAttachmentDescriptionFlags(primary_pass_ci.pAttachments[primary_attachment].flags).c_str(),
                         secondary_attachment,
                         string_VkAttachmentDescriptionFlags(secondary_pass_ci.pAttachments[secondary_attachment].flags).c_str());
    }

    return skip;
}

static std::vector<uint32_t> GetAliasedColorSlots(const vku::safe_VkSubpassDescription2& subpass_desc, uint32_t attachment) {
    std::vector<uint32_t> slots;
    slots.reserve(subpass_desc.colorAttachmentCount);

    for (uint32_t i = 0; i < subpass_desc.colorAttachmentCount; ++i) {
        if (subpass_desc.pColorAttachments[i].attachment == attachment) {
            slots.push_back(i);
        }
    }
    return slots;
};

static std::string DescribeAliasedColorSlots(const std::vector<uint32_t>& slots) {
    if (slots.empty()) {
        return std::string("is not used as a color attachment");
    }
    std::ostringstream ss;
    ss << "is also used as ";
    for (size_t i = 0; i < slots.size(); ++i) {
        ss << (i > 0 ? ", " : "") << "pColorAttachments[" << slots[i] << "]";
    }
    return ss.str();
};

bool CoreChecks::ValidateSubpassCompatibility(const VulkanTypedHandle& rp1_object, const vvl::RenderPass& rp1_state,
                                              const VulkanTypedHandle& rp2_object, const vvl::RenderPass& rp2_state,
                                              const int subpass, const Location& loc, const char* vuid) const {
    bool skip = false;
    const auto& primary_desc = rp1_state.create_info.pSubpasses[subpass];
    const auto& secondary_desc = rp2_state.create_info.pSubpasses[subpass];
    const Location subpass_loc(Func::Empty, Field::pSubpasses, subpass);

    uint32_t max_input_attachment_count = std::max(primary_desc.inputAttachmentCount, secondary_desc.inputAttachmentCount);
    for (uint32_t i = 0; i < max_input_attachment_count; ++i) {
        uint32_t primary_input_attach = VK_ATTACHMENT_UNUSED, secondary_input_attach = VK_ATTACHMENT_UNUSED;
        if (i < primary_desc.inputAttachmentCount) {
            primary_input_attach = primary_desc.pInputAttachments[i].attachment;
        }
        if (i < secondary_desc.inputAttachmentCount) {
            secondary_input_attach = secondary_desc.pInputAttachments[i].attachment;
        }
        skip |= ValidateAttachmentCompatibility(rp1_object, rp1_state, rp2_object, rp2_state, primary_input_attach,
                                                secondary_input_attach, loc,
                                                subpass_loc.dot(Field::pInputAttachments, i).dot(Field::attachment), vuid);
    }
    uint32_t max_color_attachment_count = std::max(primary_desc.colorAttachmentCount, secondary_desc.colorAttachmentCount);
    for (uint32_t i = 0; i < max_color_attachment_count; ++i) {
        uint32_t primary_color_attach = VK_ATTACHMENT_UNUSED, secondary_color_attach = VK_ATTACHMENT_UNUSED;
        if (i < primary_desc.colorAttachmentCount) {
            primary_color_attach = primary_desc.pColorAttachments[i].attachment;
        }
        if (i < secondary_desc.colorAttachmentCount) {
            secondary_color_attach = secondary_desc.pColorAttachments[i].attachment;
        }
        skip |= ValidateAttachmentCompatibility(rp1_object, rp1_state, rp2_object, rp2_state, primary_color_attach,
                                                secondary_color_attach, loc,
                                                subpass_loc.dot(Field::pColorAttachments, i).dot(Field::attachment), vuid);
        if (rp1_state.create_info.subpassCount > 1) {
            uint32_t primary_resolve_attach = VK_ATTACHMENT_UNUSED, secondary_resolve_attach = VK_ATTACHMENT_UNUSED;
            if (i < primary_desc.colorAttachmentCount && primary_desc.pResolveAttachments) {
                primary_resolve_attach = primary_desc.pResolveAttachments[i].attachment;
            }
            if (i < secondary_desc.colorAttachmentCount && secondary_desc.pResolveAttachments) {
                secondary_resolve_attach = secondary_desc.pResolveAttachments[i].attachment;
            }
            skip |= ValidateAttachmentCompatibility(rp1_object, rp1_state, rp2_object, rp2_state, primary_resolve_attach,
                                                    secondary_resolve_attach, loc,
                                                    subpass_loc.dot(Field::pResolveAttachments, i).dot(Field::attachment), vuid);
        }
    }

    // Input attachment indexes must match up
    // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/13095
    const uint32_t min_input_attachment_count = std::min(primary_desc.inputAttachmentCount, secondary_desc.inputAttachmentCount);
    for (uint32_t i = 0; i < min_input_attachment_count; ++i) {
        const uint32_t primary_input_attach = primary_desc.pInputAttachments[i].attachment;
        const uint32_t secondary_input_attach = secondary_desc.pInputAttachments[i].attachment;
        if (primary_input_attach == VK_ATTACHMENT_UNUSED || secondary_input_attach == VK_ATTACHMENT_UNUSED) {
            continue;
        }
        const std::vector<uint32_t> primary_slots = GetAliasedColorSlots(primary_desc, primary_input_attach);
        const std::vector<uint32_t> secondary_slots = GetAliasedColorSlots(secondary_desc, secondary_input_attach);
        if (primary_slots != secondary_slots) {
            const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
            skip |= LogError(
                vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                "%s is incompatible between %s (from %s) and %s (from %s), the input attachment does not map to the same "
                "color attachment in both render passes.\n"
                "%s: attachment %" PRIu32
                " %s.\n"
                "%s: attachment %" PRIu32
                " %s.\n"
                "Hint: The attachments themselves are compatible (same format and samples), but the VkAttachmentReference cannot "
                "be re-ordered as a driver is not expected to detect it.",
                subpass_loc.dot(Field::pInputAttachments, i).Fields().c_str(), FormatHandle(rp1_state).c_str(),
                FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str(),
                FormatHandle(rp1_state).c_str(), primary_input_attach, DescribeAliasedColorSlots(primary_slots).c_str(),
                FormatHandle(rp2_state).c_str(), secondary_input_attach, DescribeAliasedColorSlots(secondary_slots).c_str());
        }
    }

    uint32_t primary_depthstencil_attach = VK_ATTACHMENT_UNUSED, secondary_depthstencil_attach = VK_ATTACHMENT_UNUSED;
    if (primary_desc.pDepthStencilAttachment) {
        primary_depthstencil_attach = primary_desc.pDepthStencilAttachment[0].attachment;
    }
    if (secondary_desc.pDepthStencilAttachment) {
        secondary_depthstencil_attach = secondary_desc.pDepthStencilAttachment[0].attachment;
    }
    skip |= ValidateAttachmentCompatibility(rp1_object, rp1_state, rp2_object, rp2_state, primary_depthstencil_attach,
                                            secondary_depthstencil_attach, loc,
                                            subpass_loc.dot(Field::pDepthStencilAttachment).dot(Field::attachment), vuid);

    if (primary_desc.flags != secondary_desc.flags) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "%s is incompatible between %s (from %s) and %s (from %s), "
                         "%s != %s",
                         subpass_loc.dot(Field::flags).Fields().c_str(), FormatHandle(rp1_state).c_str(),
                         FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str(),
                         string_VkSubpassDescriptionFlags(primary_desc.flags).c_str(),
                         string_VkSubpassDescriptionFlags(secondary_desc.flags).c_str());
    }

    // Both renderpasses must agree on Multiview usage
    if (primary_desc.viewMask && secondary_desc.viewMask) {
        if (primary_desc.viewMask != secondary_desc.viewMask) {
            const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
            skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                             "%s is incompatible between %s (from %s) and %s (from %s), "
                             "0x%" PRIx32 " != 0x%" PRIx32 "",
                             subpass_loc.dot(Field::viewMask).Fields().c_str(), FormatHandle(rp1_state).c_str(),
                             FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str(),
                             primary_desc.viewMask, secondary_desc.viewMask);
        }
    } else if (primary_desc.viewMask) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "%s is incompatible between %s (from %s) and %s (from %s), "
                         "the first uses Multiview (has non-zero viewMasks) while the second one does not.",
                         subpass_loc.dot(Field::viewMask).Fields().c_str(), FormatHandle(rp1_state).c_str(),
                         FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str());
    } else if (secondary_desc.viewMask) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "%s is incompatible between %s (from %s) and %s (from %s), "
                         "the second uses Multiview (has non-zero viewMasks) while the first one does not.",
                         subpass_loc.dot(Field::viewMask).Fields().c_str(), FormatHandle(rp1_state).c_str(),
                         FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str());
    }

    // Find Fragment Shading Rate attachment entries in render passes if they
    // exist.
    const auto fsr1 = vku::FindStructInPNextChain<VkFragmentShadingRateAttachmentInfoKHR>(primary_desc.pNext);
    const auto fsr2 = vku::FindStructInPNextChain<VkFragmentShadingRateAttachmentInfoKHR>(secondary_desc.pNext);

    if (fsr1 && fsr2) {
        if ((fsr1->shadingRateAttachmentTexelSize.width != fsr2->shadingRateAttachmentTexelSize.width) ||
            (fsr1->shadingRateAttachmentTexelSize.height != fsr2->shadingRateAttachmentTexelSize.height)) {
            const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
            skip |=
                LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "%s is incompatible between %s (from %s) and %s (from %s), "
                         "(%s) != (%s).",
                         subpass_loc.pNext(Struct::VkFragmentShadingRateAttachmentInfoKHR, Field::shadingRateAttachmentTexelSize)
                             .Fields()
                             .c_str(),
                         FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                         FormatHandle(rp2_object).c_str(), string_VkExtent2D(fsr1->shadingRateAttachmentTexelSize).c_str(),
                         string_VkExtent2D(fsr2->shadingRateAttachmentTexelSize).c_str());
        }
    } else if (fsr1) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "%s is incompatible between %s (from %s) and %s (from %s), "
                         "the first uses a VkFragmentShadingRateAttachmentInfoKHR pNext while the second one does not.",
                         subpass_loc.Fields().c_str(), FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(),
                         FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str());
    } else if (fsr2) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "%s is incompatible between %s (from %s) and %s (from %s), "
                         "the second uses a VkFragmentShadingRateAttachmentInfoKHR pNext while the first one does not.",
                         subpass_loc.Fields().c_str(), FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(),
                         FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str());
    }

    return skip;
}

bool CoreChecks::ValidateDependencyCompatibility(const VulkanTypedHandle& rp1_object, const vvl::RenderPass& rp1_state,
                                                 const VulkanTypedHandle& rp2_object, const vvl::RenderPass& rp2_state,
                                                 const uint32_t dependency, const Location& loc, const char* vuid) const {
    bool skip = false;

    const auto& primary_dep = rp1_state.create_info.pDependencies[dependency];
    const auto& secondary_dep = rp2_state.create_info.pDependencies[dependency];

    VkPipelineStageFlags2 primary_src_stage_mask = primary_dep.srcStageMask;
    VkPipelineStageFlags2 primary_dst_stage_mask = primary_dep.dstStageMask;
    VkAccessFlags2 primary_src_access_mask = primary_dep.srcAccessMask;
    VkAccessFlags2 primary_dst_access_mask = primary_dep.dstAccessMask;
    VkPipelineStageFlags2 secondary_src_stage_mask = secondary_dep.srcStageMask;
    VkPipelineStageFlags2 secondary_dst_stage_mask = secondary_dep.dstStageMask;
    VkAccessFlags2 secondary_src_access_mask = secondary_dep.srcAccessMask;
    VkAccessFlags2 secondary_dst_access_mask = secondary_dep.dstAccessMask;

    if (const auto primary_barrier = vku::FindStructInPNextChain<VkMemoryBarrier2>(primary_dep.pNext); primary_barrier) {
        primary_src_stage_mask = primary_barrier->srcStageMask;
        primary_dst_stage_mask = primary_barrier->dstStageMask;
        primary_src_access_mask = primary_barrier->srcAccessMask;
        primary_dst_access_mask = primary_barrier->dstAccessMask;
    }
    if (const auto secondary_barrier = vku::FindStructInPNextChain<VkMemoryBarrier2>(secondary_dep.pNext); secondary_barrier) {
        secondary_src_stage_mask = secondary_barrier->srcStageMask;
        secondary_dst_stage_mask = secondary_barrier->dstStageMask;
        secondary_src_access_mask = secondary_barrier->srcAccessMask;
        secondary_dst_access_mask = secondary_barrier->dstAccessMask;
    }

    if (primary_dep.srcSubpass != secondary_dep.srcSubpass) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |=
            LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                     "pDependencies[%" PRIu32
                     "].srcSubpass is incompatible between %s (from %s) and %s (from %s), "
                     "%" PRIu32 " != %" PRIu32 ".",
                     dependency, FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                     FormatHandle(rp2_object).c_str(), primary_dep.srcSubpass, secondary_dep.srcSubpass);
    }
    if (primary_dep.dstSubpass != secondary_dep.dstSubpass) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |=
            LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                     "pDependencies[%" PRIu32
                     "].dstSubpass is incompatible between %s (from %s) and %s (from %s), "
                     "%" PRIu32 " != %" PRIu32 ".",
                     dependency, FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                     FormatHandle(rp2_object).c_str(), primary_dep.dstSubpass, secondary_dep.dstSubpass);
    }
    if (primary_src_stage_mask != secondary_src_stage_mask) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |=
            LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                     "pDependencies[%" PRIu32
                     "].srcStageMask is incompatible between %s (from %s) and %s (from %s), "
                     "%s != %s.",
                     dependency, FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                     FormatHandle(rp2_object).c_str(), string_VkPipelineStageFlags2(primary_src_stage_mask).c_str(),
                     string_VkPipelineStageFlags2(secondary_src_stage_mask).c_str());
    }
    if (primary_dst_stage_mask != secondary_dst_stage_mask) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |=
            LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                     "pDependencies[%" PRIu32
                     "].dstStageMask is incompatible between %s (from %s) and %s (from %s), "
                     "%s != %s.",
                     dependency, FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                     FormatHandle(rp2_object).c_str(), string_VkPipelineStageFlags2(primary_dst_stage_mask).c_str(),
                     string_VkPipelineStageFlags2(secondary_dst_stage_mask).c_str());
    }
    if (primary_src_access_mask != secondary_src_access_mask) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |=
            LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                     "pDependencies[%" PRIu32
                     "].srcAccessMask is incompatible between %s (from %s) and %s (from %s), "
                     "%s != %s.",
                     dependency, FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                     FormatHandle(rp2_object).c_str(), string_VkAccessFlags2(primary_src_access_mask).c_str(),
                     string_VkAccessFlags2(secondary_src_access_mask).c_str());
    }
    if (primary_dst_access_mask != secondary_dst_access_mask) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |=
            LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                     "pDependencies[%" PRIu32
                     "].dstAccessMask is incompatible between %s (from %s) and %s (from %s), "
                     "%s != %s.",
                     dependency, FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                     FormatHandle(rp2_object).c_str(), string_VkAccessFlags2(primary_dst_access_mask).c_str(),
                     string_VkAccessFlags2(secondary_dst_access_mask).c_str());
    }
    if (primary_dep.dependencyFlags != secondary_dep.dependencyFlags) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |=
            LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                     "pDependencies[%" PRIu32
                     "].dependencyFlags is incompatible between %s (from %s) and %s (from %s), "
                     "%s != %s.",
                     dependency, FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                     FormatHandle(rp2_object).c_str(), string_VkDependencyFlags(primary_dep.dependencyFlags).c_str(),
                     string_VkDependencyFlags(secondary_dep.dependencyFlags).c_str());
    }
    if (primary_dep.viewOffset != secondary_dep.viewOffset) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |=
            LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                     "pDependencies[%" PRIu32
                     "].viewOffset is incompatible between %s (from %s) and %s (from %s), "
                     "%" PRId32 " != %" PRId32 ".",
                     dependency, FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                     FormatHandle(rp2_object).c_str(), primary_dep.viewOffset, secondary_dep.viewOffset);
    }

    return skip;
}

// Verify that given renderPass CreateInfo for primary and secondary command buffers are compatible.
//  This function deals directly with the CreateInfo, there are overloaded versions below that can take the renderPass handle and
//  will then feed into this function
bool CoreChecks::ValidateRenderPassCompatibility(const VulkanTypedHandle& rp1_object, const vvl::RenderPass& rp1_state,
                                                 const VulkanTypedHandle& rp2_object, const vvl::RenderPass& rp2_state,
                                                 const Location& loc, const char* vuid) const {
    bool skip = false;

    // createInfo flags must be identical for the renderpasses to be compatible.
    if (rp1_state.create_info.flags != rp2_state.create_info.flags) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "VkRenderPassCreateFlags is incompatible between %s (from %s) and %s (from %s)\n"
                         "%s != %s\n"
                         "Hint: RenderPass Compatibility is to allow you to use a different VkRenderPass in your VkPipeline and "
                         "VkFramebuffer, but some things need to be the same.",
                         FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                         FormatHandle(rp2_object).c_str(), string_VkRenderPassCreateFlags(rp1_state.create_info.flags).c_str(),
                         string_VkRenderPassCreateFlags(rp2_state.create_info.flags).c_str());
    }

    if (rp1_state.create_info.subpassCount != rp2_state.create_info.subpassCount) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "subpassCount is incompatible between %s (from %s) and %s (from %s)\n"
                         "%" PRIu32 " != %" PRIu32
                         "\n"
                         "Hint: RenderPass Compatibility is to allow you to use a different VkRenderPass in your VkPipeline and "
                         "VkFramebuffer, but some things need to be the same.",
                         FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                         FormatHandle(rp2_object).c_str(), rp1_state.create_info.subpassCount, rp2_state.create_info.subpassCount);
    } else {
        for (uint32_t i = 0; i < rp1_state.create_info.subpassCount; ++i) {
            skip |= ValidateSubpassCompatibility(rp1_object, rp1_state, rp2_object, rp2_state, i, loc, vuid);
        }
    }

    if (rp1_state.create_info.dependencyCount != rp2_state.create_info.dependencyCount) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "dependencyCount is incompatible between %s (from %s) and %s (from %s)\n"
                         "%" PRIu32 " != %" PRIu32
                         "\n"
                         "Hint: RenderPass Compatibility is to allow you to use a different VkRenderPass in your VkPipeline and "
                         "VkFramebuffer, but some things need to be the same.",
                         FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                         FormatHandle(rp2_object).c_str(), rp1_state.create_info.dependencyCount,
                         rp2_state.create_info.dependencyCount);
    } else {
        for (uint32_t i = 0; i < rp1_state.create_info.dependencyCount; ++i) {
            skip |= ValidateDependencyCompatibility(rp1_object, rp1_state, rp2_object, rp2_state, i, loc, vuid);
        }
    }
    if (rp1_state.create_info.correlatedViewMaskCount != rp2_state.create_info.correlatedViewMaskCount) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "correlatedViewMaskCount is incompatible between %s (from %s) and %s (from %s)\n"
                         "%" PRIu32 " != %" PRIu32
                         "\n"
                         "Hint: RenderPass Compatibility is to allow you to use a different VkRenderPass in your VkPipeline and "
                         "VkFramebuffer, but some things need to be the same.",
                         FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                         FormatHandle(rp2_object).c_str(), rp1_state.create_info.correlatedViewMaskCount,
                         rp2_state.create_info.correlatedViewMaskCount);
    } else {
        for (uint32_t i = 0; i < rp1_state.create_info.correlatedViewMaskCount; ++i) {
            if (rp1_state.create_info.pCorrelatedViewMasks[i] != rp2_state.create_info.pCorrelatedViewMasks[i]) {
                const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
                skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                                 "pCorrelatedViewMasks[%" PRIu32
                                 "] is incompatible between %s (from %s) and %s (from %s)\n"
                                 "0x%" PRIx32 " != 0x%" PRIx32
                                 "\n"
                                 "Hint: RenderPass Compatibility is to allow you to use a different VkRenderPass in your "
                                 "VkPipeline and VkFramebuffer, but some things need to be the same.",
                                 i, FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(),
                                 FormatHandle(rp2_state).c_str(), FormatHandle(rp2_object).c_str(),
                                 rp1_state.create_info.pCorrelatedViewMasks[i], rp2_state.create_info.pCorrelatedViewMasks[i]);
            }
        }
    }

    // Find an entry of the Fragment Density Map type in the pNext chain, if it exists
    const auto fdm1 = vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapCreateInfoEXT>(rp1_state.create_info.pNext);
    const auto fdm2 = vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapCreateInfoEXT>(rp2_state.create_info.pNext);

    // Both renderpasses must agree on usage of a Fragment Density Map type
    if (fdm1 && fdm2) {
        uint32_t primary_input_attach = fdm1->fragmentDensityMapAttachment.attachment;
        uint32_t secondary_input_attach = fdm2->fragmentDensityMapAttachment.attachment;
        Location fdm_loc(Func::Empty, Struct::VkRenderPassFragmentDensityMapCreateInfoEXT);
        skip |= ValidateAttachmentCompatibility(rp1_object, rp1_state, rp2_object, rp2_state, primary_input_attach,
                                                secondary_input_attach, loc, fdm_loc.dot(Field::attachment), vuid);
    } else if (fdm1) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "RenderPassCreateInfo pNext is incompatible between %s (from %s) and %s (from %s), "
                         "the first uses a VkRenderPassFragmentDensityMapCreateInfoEXT pNext while the second one does not",
                         FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                         FormatHandle(rp2_object).c_str());
    } else if (fdm2) {
        const LogObjectList objlist(rp1_object, rp1_state.Handle(), rp2_object, rp2_state.Handle());
        skip |= LogError(vvl::GetRenderPassCompatibilityVUID(loc, vuid), objlist, loc,
                         "RenderPassCreateInfo pNext is incompatible between %s (from %s) and %s (from %s), "
                         "the second uses a VkRenderPassFragmentDensityMapCreateInfoEXT pNext while the first one does not",
                         FormatHandle(rp1_state).c_str(), FormatHandle(rp1_object).c_str(), FormatHandle(rp2_state).c_str(),
                         FormatHandle(rp2_object).c_str());
    }

    return skip;
}

bool CoreChecks::PreCallValidateDestroyRenderPass(VkDevice device, VkRenderPass renderPass, const VkAllocationCallbacks* pAllocator,
                                                  const ErrorObject& error_obj) const {
    bool skip = false;
    if (auto rp_state = Get<vvl::RenderPass>(renderPass)) {
        skip |= ValidateObjectNotInUse(rp_state.get(), error_obj.location, "VUID-vkDestroyRenderPass-renderPass-00873");
    }
    return skip;
}

// If this is a stencil format, make sure the stencil[Load|Store]Op flag is checked, while if it is a depth/color attachment the
// [load|store]Op flag must be checked
// TODO: The memory valid flag in vvl::DeviceMemory should probably be split to track the validity of stencil memory separately.
template <typename T>
static bool FormatSpecificLoadAndStoreOpSettings(VkFormat format, T color_depth_op, T stencil_op, T op) {
    if (color_depth_op != op && stencil_op != op) {
        return false;
    }
    const bool check_color_depth_load_op = !vkuFormatIsStencilOnly(format);
    const bool check_stencil_load_op = vkuFormatIsDepthAndStencil(format) || !check_color_depth_load_op;

    return ((check_color_depth_load_op && (color_depth_op == op)) || (check_stencil_load_op && (stencil_op == op)));
}

bool CoreChecks::ValidateCmdBeginRenderPass(VkCommandBuffer commandBuffer, const VkRenderPassBeginInfo* pRenderPassBegin,
                                            VkSubpassContents contents, const ErrorObject& error_obj) const {
    bool skip = false;
    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    const auto rp_state = Get<vvl::RenderPass>(pRenderPassBegin->renderPass);
    const auto fb_state = Get<vvl::Framebuffer>(pRenderPassBegin->framebuffer);
    ASSERT_AND_RETURN_SKIP(rp_state && fb_state);
    const Location rp_begin_loc = error_obj.location.dot(Field::pRenderPassBegin);

    skip |= ValidateCmd(cb_state, error_obj.location);

    uint32_t clear_op_size = 0;  // Make sure pClearValues is at least as large as last LOAD_OP_CLEAR

    // Handle extension struct from EXT_sample_locations
    if (const auto* sample_locations_begin_info =
            vku::FindStructInPNextChain<VkRenderPassSampleLocationsBeginInfoEXT>(pRenderPassBegin->pNext)) {
        for (uint32_t i = 0; i < sample_locations_begin_info->attachmentInitialSampleLocationsCount; ++i) {
            const Location sampler_loc =
                rp_begin_loc.pNext(Struct::VkRenderPassSampleLocationsBeginInfoEXT, Field::pAttachmentInitialSampleLocations, i);
            const VkAttachmentSampleLocationsEXT& sample_location =
                sample_locations_begin_info->pAttachmentInitialSampleLocations[i];
            skip |= ValidateSampleLocationsInfo(sample_location.sampleLocationsInfo, sampler_loc.dot(Field::sampleLocationsInfo));
            if (sample_location.attachmentIndex >= rp_state->create_info.attachmentCount) {
                const LogObjectList objlist(commandBuffer, pRenderPassBegin->renderPass);
                skip |= LogError(
                    "VUID-VkAttachmentSampleLocationsEXT-attachmentIndex-01531", objlist, sampler_loc.dot(Field::attachmentIndex),
                    "(%" PRIu32 ") is not less than the attachment count of %" PRIu32 " for the render pass being begun.",
                    sample_location.attachmentIndex, rp_state->create_info.attachmentCount);
            }
        }

        for (uint32_t i = 0; i < sample_locations_begin_info->postSubpassSampleLocationsCount; ++i) {
            const Location sampler_loc =
                rp_begin_loc.pNext(Struct::VkRenderPassSampleLocationsBeginInfoEXT, Field::pPostSubpassSampleLocations, i);
            const VkSubpassSampleLocationsEXT& sample_location = sample_locations_begin_info->pPostSubpassSampleLocations[i];
            skip |= ValidateSampleLocationsInfo(sample_location.sampleLocationsInfo, sampler_loc.dot(Field::sampleLocationsInfo));
            if (sample_location.subpassIndex >= rp_state->create_info.subpassCount) {
                const LogObjectList objlist(commandBuffer, pRenderPassBegin->renderPass);
                skip |=
                    LogError("VUID-VkSubpassSampleLocationsEXT-subpassIndex-01532", objlist, sampler_loc.dot(Field::subpassIndex),
                             "(%" PRIu32 ") is not less than the subpass count of %" PRIu32 " for the render pass being begun.",
                             sample_location.subpassIndex, rp_state->create_info.subpassCount);
            }
        }
    }

    for (uint32_t i = 0; i < rp_state->create_info.attachmentCount; ++i) {
        auto attachment = &rp_state->create_info.pAttachments[i];
        if (FormatSpecificLoadAndStoreOpSettings(attachment->format, attachment->loadOp, attachment->stencilLoadOp,
                                                 VK_ATTACHMENT_LOAD_OP_CLEAR)) {
            clear_op_size = static_cast<uint32_t>(i) + 1;

            if (vkuFormatHasDepth(attachment->format) && pRenderPassBegin->pClearValues && i < pRenderPassBegin->clearValueCount) {
                skip |= ValidateClearDepthStencilValue(commandBuffer, pRenderPassBegin->pClearValues[i].depthStencil,
                                                       rp_begin_loc.dot(Field::pClearValues, i).dot(Field::depthStencil));
            }
        }
    }

    if (clear_op_size > pRenderPassBegin->clearValueCount) {
        const LogObjectList objlist(commandBuffer, pRenderPassBegin->renderPass);
        skip |= LogError("VUID-VkRenderPassBeginInfo-clearValueCount-00902", objlist, rp_begin_loc.dot(Field::clearValueCount),
                         "is %" PRIu32 " but there must be at least %" PRIu32
                         " entries in pClearValues array to account for the highest index attachment in %s that uses "
                         "VK_ATTACHMENT_LOAD_OP_CLEAR is %" PRIu32
                         ". Note that the pClearValues array is indexed by "
                         "attachment number so even if some pClearValues entries between 0 and %" PRIu32
                         " correspond to attachments "
                         "that aren't cleared they will be ignored.",
                         pRenderPassBegin->clearValueCount, clear_op_size, FormatHandle(rp_state->Handle()).c_str(),
                         clear_op_size - 1, clear_op_size - 1);
    }
    skip |= VerifyFramebufferAndRenderPassImageViews(*pRenderPassBegin, rp_begin_loc);
    skip |= VerifyRenderAreaBounds(*pRenderPassBegin, rp_begin_loc);

    skip |= ValidateFramebufferAndRenderPassLayouts(cb_state, *pRenderPassBegin, *rp_state, *fb_state, rp_begin_loc);
    if (fb_state->rp_state->VkHandle() != rp_state->VkHandle()) {
        skip |= ValidateRenderPassCompatibility(rp_state->Handle(), *rp_state, fb_state->Handle(), *fb_state->rp_state,
                                                error_obj.location);
    }

    auto device_group_begin_info = vku::FindStructInPNextChain<VkDeviceGroupRenderPassBeginInfo>(pRenderPassBegin->pNext);
    const bool non_zero_device_render_area = device_group_begin_info && device_group_begin_info->deviceRenderAreaCount != 0;
    if (device_group_begin_info) {
        const LogObjectList objlist(commandBuffer, pRenderPassBegin->renderPass);
        const Location device_mask_loc = rp_begin_loc.pNext(Struct::VkDeviceGroupRenderPassBeginInfo, Field::deviceMask);
        skip |= ValidateDeviceMaskToPhysicalDeviceCount(device_group_begin_info->deviceMask, objlist, device_mask_loc,
                                                        "VUID-VkDeviceGroupRenderPassBeginInfo-deviceMask-00905");
        skip |= ValidateDeviceMaskToZero(device_group_begin_info->deviceMask, objlist, device_mask_loc,
                                         "VUID-VkDeviceGroupRenderPassBeginInfo-deviceMask-00906");
        skip |= ValidateDeviceMaskToCommandBuffer(cb_state, device_group_begin_info->deviceMask, objlist, device_mask_loc,
                                                  "VUID-VkDeviceGroupRenderPassBeginInfo-deviceMask-00907");

        if (device_group_begin_info->deviceRenderAreaCount != 0 &&
            device_group_begin_info->deviceRenderAreaCount != device_state->physical_device_count) {
            skip |= LogError("VUID-VkDeviceGroupRenderPassBeginInfo-deviceRenderAreaCount-00908", objlist,
                             rp_begin_loc.pNext(Struct::VkDeviceGroupRenderPassBeginInfo, Field::deviceRenderAreaCount),
                             "is %" PRIu32 " but the physical device count is %" PRIu32 ".",
                             device_group_begin_info->deviceRenderAreaCount, device_state->physical_device_count);
        }
    }

    if (!non_zero_device_render_area) {
        if (pRenderPassBegin->renderArea.extent.width == 0) {
            skip |= LogError("VUID-VkRenderPassBeginInfo-None-08996", commandBuffer,
                             rp_begin_loc.dot(Field::renderArea).dot(Field::extent).dot(Field::width), "is zero.");
        } else if (pRenderPassBegin->renderArea.extent.height == 0) {
            skip |= LogError("VUID-VkRenderPassBeginInfo-None-08997", commandBuffer,
                             rp_begin_loc.dot(Field::renderArea).dot(Field::extent).dot(Field::height), "is zero.");
        }
    }

    if (contents == VK_SUBPASS_CONTENTS_INLINE_AND_SECONDARY_COMMAND_BUFFERS_KHR && !enabled_features.nestedCommandBuffer &&
        !enabled_features.maintenance7) {
        const char* vuid = error_obj.location.function == Func::vkCmdBeginRenderPass ? "VUID-vkCmdBeginRenderPass-contents-09640"
                                                                                     : "VUID-VkSubpassBeginInfo-contents-09382";
        skip |= LogError(vuid, commandBuffer, error_obj.location.dot(Field::contents),
                         "is VK_SUBPASS_CONTENTS_INLINE_AND_SECONDARY_COMMAND_BUFFERS_KHR, but neither the nestedCommandBuffer "
                         "nor the maintenance7 feature was enabled.");
    }

    if (const auto counters_begin_info =
            vku::FindStructInPNextChain<VkRenderPassPerformanceCountersByRegionBeginInfoARM>(pRenderPassBegin->pNext)) {
        const LogObjectList objlist(cb_state.Handle(), rp_state->Handle());
        uint32_t layer_or_view_count = 0;
        if (rp_state->has_multiview_enabled) {
            for (uint32_t i = 0; i < rp_state->create_info.subpassCount; ++i) {
                uint32_t highest_view_bits = MostSignificantBit(rp_state->create_info.pSubpasses[i].viewMask) + 1;
                if (highest_view_bits > layer_or_view_count) {
                    layer_or_view_count = highest_view_bits;
                }
            }
        } else {
            layer_or_view_count = fb_state->create_info.layers;
        }

        skip |= ValidateRenderPassPerformanceCountersByRegionBeginInfo(*counters_begin_info, objlist,
                                                                       rp_state->create_info.subpassCount, layer_or_view_count,
                                                                       pRenderPassBegin->renderArea, rp_begin_loc);
    }

    if ((cb_state.begin_info_flags & VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT) != 0) {
        if (const auto* rp_tile_shading_ci =
                vku::FindStructInPNextChain<VkRenderPassTileShadingCreateInfoQCOM>(rp_state->create_info.pNext)) {
            if ((rp_tile_shading_ci->flags & VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM) != 0) {
                const LogObjectList objlist(commandBuffer, pRenderPassBegin->renderPass);
                skip |= LogError("VUID-vkCmdBeginRenderPass2-flags-10652", objlist,
                                 rp_begin_loc.dot(Field::renderPass),
                                 "has been created with VkTileShadingRenderPassFlagsQCOM (%s), but commandBuffer "
                                 "is being recorded with VkCommandBufferUsageFlags (%s).",
                                 string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci->flags).c_str(),
                                 string_VkCommandBufferUsageFlags(cb_state.begin_info_flags).c_str());
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBeginRenderPass(VkCommandBuffer commandBuffer, const VkRenderPassBeginInfo* pRenderPassBegin,
                                                   VkSubpassContents contents, const ErrorObject& error_obj) const {
    return ValidateCmdBeginRenderPass(commandBuffer, pRenderPassBegin, contents, error_obj);
}

bool CoreChecks::PreCallValidateCmdBeginRenderPass2KHR(VkCommandBuffer commandBuffer, const VkRenderPassBeginInfo* pRenderPassBegin,
                                                       const VkSubpassBeginInfo* pSubpassBeginInfo,
                                                       const ErrorObject& error_obj) const {
    return PreCallValidateCmdBeginRenderPass2(commandBuffer, pRenderPassBegin, pSubpassBeginInfo, error_obj);
}

bool CoreChecks::PreCallValidateCmdBeginRenderPass2(VkCommandBuffer commandBuffer, const VkRenderPassBeginInfo* pRenderPassBegin,
                                                    const VkSubpassBeginInfo* pSubpassBeginInfo,
                                                    const ErrorObject& error_obj) const {
    return ValidateCmdBeginRenderPass(commandBuffer, pRenderPassBegin, pSubpassBeginInfo->contents, error_obj);
}

bool CoreChecks::ValidateRenderPassPerformanceCountersByRegionBeginInfo(
    const VkRenderPassPerformanceCountersByRegionBeginInfoARM& counters_begin_info, const LogObjectList& objlist,
    uint32_t subpass_count, uint32_t layer_or_view_count, VkRect2D render_area, const Location& begin_loc) const {
    bool skip = false;

    if (counters_begin_info.counterAddressCount != subpass_count * layer_or_view_count) {
        skip |= LogError("VUID-VkRenderPassPerformanceCountersByRegionBeginInfoARM-counterAddressCount-11815", objlist,
                         begin_loc.pNext(Struct::VkRenderPassPerformanceCountersByRegionBeginInfoARM, Field::counterAddressCount),
                         "(%" PRIu32 ") differs from the number of subpasses (%" PRIu32
                         ") times the number of layers in the render pass instance (%" PRIu32 ").",
                         counters_begin_info.counterAddressCount, subpass_count, layer_or_view_count);
    }

    VkExtent2D ra_extent = render_area.extent;
    VkExtent2D pc_region_size = phys_dev_ext_props.renderpass_counter_by_region_props.performanceCounterRegionSize;
    uint32_t row_stride_alignment = phys_dev_ext_props.renderpass_counter_by_region_props.rowStrideAlignment;
    uint32_t region_alignment = phys_dev_ext_props.renderpass_counter_by_region_props.regionAlignment;
    uint32_t counter_index_count = counters_begin_info.counterIndexCount;

    uint32_t counter_buffer_size =
        AlignToMultiple(vvl::GetQuotientCeil(ra_extent.width, pc_region_size.width) *
                            AlignToMultiple(counter_index_count * static_cast<uint32_t>(sizeof(uint32_t)), region_alignment),
                        row_stride_alignment) *
        vvl::GetQuotientCeil(ra_extent.height, pc_region_size.height);

    for (uint32_t i = 0; i < counters_begin_info.counterAddressCount; ++i) {
        const auto buffer_states = GetBuffersByAddress(counters_begin_info.pCounterAddresses[i]);

        for (auto& buffer_state : buffer_states) {
            skip |= ValidateMemoryIsBoundToBuffer(
                objlist, *buffer_state,
                begin_loc.pNext(Struct::VkRenderPassPerformanceCountersByRegionBeginInfoARM, Field::pCounterAddresses),
                "VUID-VkRenderPassPerformanceCountersByRegionBeginInfoARM-pCounterAddresses-11816");
        }

        auto first_buffer = *buffer_states.begin();
        auto buffer_range = first_buffer->DeviceAddressRange();
        auto address = counters_begin_info.pCounterAddresses[i];
        const vvl::range<VkDeviceSize> counter_address_range(address, address + counter_buffer_size);
        if (!buffer_range.includes(counter_address_range)) {
            LogObjectList buffer_objlist(objlist);
            buffer_objlist.add(first_buffer->Handle());
            skip |=
                LogError("VUID-VkRenderPassPerformanceCountersByRegionBeginInfoARM-pCounterAddresses-11817", buffer_objlist,
                         begin_loc.pNext(Struct::VkRenderPassPerformanceCountersByRegionBeginInfoARM, Field::pCounterAddresses, i),
                         "%s does not fully fit into the address range of the buffer %s.",
                         string_range_hex(counter_address_range).c_str(), FormatHandle(*first_buffer).c_str());
        }
    }

    if (counters_begin_info.counterIndexCount >
        phys_dev_ext_props.renderpass_counter_by_region_props.maxPerRegionPerformanceCounters) {
        skip |= LogError(
            "VUID-VkRenderPassPerformanceCountersByRegionBeginInfoARM-counterIndexCount-11818", objlist,
            begin_loc.pNext(Struct::VkRenderPassPerformanceCountersByRegionBeginInfoARM, Field::counterIndexCount),
            "(%" PRIu32
            ") is greater than VkPhysicalDevicePerformanceCountersByRegionPropertiesARM::maxPerRegionPerformanceCounters (%" PRIu32
            ").",
            counters_begin_info.counterIndexCount,
            phys_dev_ext_props.renderpass_counter_by_region_props.maxPerRegionPerformanceCounters);
    }

    return skip;
}

bool CoreChecks::ValidateCmdEndRenderPass(const vvl::CommandBuffer& cb_state, const ErrorObject& error_obj) const {
    bool skip = false;
    const bool use_rp2 = error_obj.location.function != Func::vkCmdEndRenderPass;
    const char* vuid;

    skip |= ValidateCmd(cb_state, error_obj.location);

    const auto* rp_state_ptr = cb_state.active_render_pass.get();
    if (!rp_state_ptr) return skip;

    const auto& rp_state = *rp_state_ptr;
    if (!rp_state.UsesDynamicRendering() && (cb_state.GetActiveSubpass() != rp_state.create_info.subpassCount - 1)) {
        vuid = use_rp2 ? "VUID-vkCmdEndRenderPass2-None-03103" : "VUID-vkCmdEndRenderPass-None-00910";
        const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
        skip |= LogError(vuid, objlist, error_obj.location, "Called before reaching final subpass.");
    }

    if (rp_state.UsesDynamicRendering()) {
        const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
        vuid = use_rp2 ? "VUID-vkCmdEndRenderPass2-None-06171" : "VUID-vkCmdEndRenderPass-None-06170";
        skip |= LogError(vuid, objlist, error_obj.location,
                         "Called when the render pass instance was begun with vkCmdBeginRendering().");
    }

    if (cb_state.transform_feedback_active) {
        vuid = use_rp2 ? "VUID-vkCmdEndRenderPass2-None-02352" : "VUID-vkCmdEndRenderPass-None-02351";
        const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
        skip |= LogError(vuid, objlist, error_obj.location, "transform feedback is active.");
    }

    for (const auto& query : cb_state.render_pass_queries) {
        vuid = use_rp2 ? "VUID-vkCmdEndRenderPass2-None-07005" : "VUID-vkCmdEndRenderPass-None-07004";
        const LogObjectList objlist(cb_state.Handle(), rp_state.Handle(), query.pool);
        skip |= LogError(vuid, objlist, error_obj.location,
                         "query %" PRIu32 " from %s was begun in subpass %" PRIu32 " but never ended.", query.slot,
                         FormatHandle(query.pool).c_str(), query.subpass);
    }

    if (cb_state.per_tile_execution_model_enabled) {
        const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
        skip |= LogError("VUID-vkCmdEndRenderPass-None-10653", objlist, error_obj.location,
                         "per-tile execution model is still enabled in this command buffer. (Did you forget to call "
                         "vkCmdEndPerTileExecutionQCOM)");
    }

    return skip;
}

bool CoreChecks::ValidateFragmentDensityMapOffsetEnd(const vvl::CommandBuffer& cb_state, const vvl::RenderPass& rp_state,
                                                     const VkRenderPassFragmentDensityMapOffsetEndInfoEXT& fdm_offset_end_info,
                                                     const Location& end_info_loc) const {
    bool skip = false;

    if ((!enabled_features.fragmentDensityMapOffset) || (!enabled_features.fragmentDensityMap)) {
        const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
        skip |=
            LogError("VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-fragmentDensityMapOffsets-06503", objlist,
                     end_info_loc.dot(Field::fragmentDensityOffsetCount),
                     "is %" PRIu32 " but must be 0 when fragmentDensityMapOffset or fragmentDensityMap features are not enabled.",
                     fdm_offset_end_info.fragmentDensityOffsetCount);
    }

    for (uint32_t i = 0; i < fdm_offset_end_info.fragmentDensityOffsetCount; i++) {
        const VkOffset2D& layer_offset = fdm_offset_end_info.pFragmentDensityOffsets[i];
        if (layer_offset.x != 0 || layer_offset.y != 0) {
            const uint32_t width = phys_dev_ext_props.fragment_density_map_offset_props.fragmentDensityOffsetGranularity.width;
            if (!IsIntegerMultipleOf(layer_offset.x, width)) {
                const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
                skip |=
                    LogError("VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-x-06512", objlist,
                             end_info_loc.dot(Field::pFragmentDensityOffsets, i).dot(Field::x),
                             "(%" PRId32 ") is not an integer multiple of fragmentDensityOffsetGranularity.width (%" PRIu32 ").",
                             layer_offset.x, width);
            }

            const uint32_t height = phys_dev_ext_props.fragment_density_map_offset_props.fragmentDensityOffsetGranularity.height;
            if (!IsIntegerMultipleOf(layer_offset.y, height)) {
                const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
                skip |=
                    LogError("VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-y-06513", objlist,
                             end_info_loc.dot(Field::pFragmentDensityOffsets, i).dot(Field::y),
                             "(%" PRId32 ") is not an integer multiple of fragmentDensityOffsetGranularity.height (%" PRIu32 ").",
                             layer_offset.y, height);
            }
        }
    }

    if (cb_state.GetViewMask() == 0) {
        const bool dynamic_rendering = rp_state.UsesDynamicRendering();
        const bool per_layer_fdm =
            dynamic_rendering ? (rp_state.GetRenderingFlags() & VK_RENDERING_PER_LAYER_FRAGMENT_DENSITY_BIT_VALVE) != 0
                              : (rp_state.create_info.flags & VK_RENDER_PASS_CREATE_PER_LAYER_FRAGMENT_DENSITY_BIT_VALVE) != 0;
        if (!per_layer_fdm) {
            if (fdm_offset_end_info.fragmentDensityOffsetCount != 1) {
                const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
                skip |= LogError("VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-fragmentDensityOffsetCount-06511", objlist,
                                 end_info_loc.dot(Field::fragmentDensityOffsetCount),
                                 "(%" PRIu32 ") should only be 1 when the multiview feature is not enabled.",
                                 fdm_offset_end_info.fragmentDensityOffsetCount);
            }
        } else {
            const uint32_t layer_count = dynamic_rendering ? rp_state.dynamic_rendering_begin_rendering_info.layerCount
                                                           : cb_state.active_framebuffer->create_info.layers;
            if (fdm_offset_end_info.fragmentDensityOffsetCount != layer_count) {
                const LogObjectList objlist(cb_state.Handle(), rp_state.Handle());
                skip |= LogError(
                    "VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-fragmentDensityOffsetCount-12542", objlist,
                    end_info_loc.dot(Field::fragmentDensityOffsetCount), "(%" PRIu32 ") is not equal to %s (%" PRIu32 ") but %s.",
                    fdm_offset_end_info.fragmentDensityOffsetCount,
                    dynamic_rendering ? "VkRenderingInfo::layerCount" : "VkFramebufferCreateInfo::layers", layer_count,
                    dynamic_rendering
                        ? "VkRenderingInfo::flags contains VK_RENDERING_PER_LAYER_FRAGMENT_DENSITY_BIT_VALVE"
                        : "the render pass was created with VK_RENDER_PASS_CREATE_PER_LAYER_FRAGMENT_DENSITY_BIT_VALVE");
            }
        }
    }

    for (uint32_t i = 0; i < cb_state.active_attachments.size(); ++i) {
        const AttachmentInfo& attachment_info = cb_state.active_attachments[i];
        const vvl::ImageView* attachment = attachment_info.image_view;
        if (!attachment) continue;  // VK_ATTACHMENT_UNUSED
        ASSERT_AND_CONTINUE(attachment->image_state);

        const bool has_offset_flag =
            (attachment->image_state->create_flags & VK_IMAGE_CREATE_FRAGMENT_DENSITY_MAP_OFFSET_BIT_EXT) != 0;
        if (has_offset_flag) continue;

        if (attachment_info.IsDepthOrStencil()) {
            const LogObjectList objlist(cb_state.Handle(), attachment->Handle(), attachment->image_state->Handle());
            skip |= LogError("VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-pDepthStencilAttachment-06505", objlist,
                             end_info_loc.dot(Field::fragmentDensityOffsetCount),
                             "is %" PRIu32
                             " but %s references %s which was not created with VK_IMAGE_CREATE_FRAGMENT_DENSITY_MAP_OFFSET_BIT_EXT",
                             fdm_offset_end_info.fragmentDensityOffsetCount, attachment_info.Describe(cb_state, i).c_str(),
                             FormatHandle(*attachment->image_state).c_str());
        }

        if (attachment_info.IsInput()) {
            const LogObjectList objlist(cb_state.Handle(), attachment->Handle(), attachment->image_state->Handle());
            skip |= LogError("VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-pInputAttachments-06506", objlist,
                             end_info_loc.dot(Field::fragmentDensityOffsetCount),
                             "is %" PRIu32
                             " but %s references %s which was not created with VK_IMAGE_CREATE_FRAGMENT_DENSITY_MAP_OFFSET_BIT_EXT",
                             fdm_offset_end_info.fragmentDensityOffsetCount, attachment_info.Describe(cb_state, i).c_str(),
                             FormatHandle(*attachment->image_state).c_str());
        }

        if (attachment_info.IsColor()) {
            const LogObjectList objlist(cb_state.Handle(), attachment->Handle(), attachment->image_state->Handle());
            skip |= LogError("VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-pColorAttachments-06507", objlist,
                             end_info_loc.dot(Field::fragmentDensityOffsetCount),
                             "is %" PRIu32
                             " but %s references %s which was not created with VK_IMAGE_CREATE_FRAGMENT_DENSITY_MAP_OFFSET_BIT_EXT",
                             fdm_offset_end_info.fragmentDensityOffsetCount, attachment_info.Describe(cb_state, i).c_str(),
                             FormatHandle(*attachment->image_state).c_str());
        }

        if (attachment_info.IsResolve()) {
            const LogObjectList objlist(cb_state.Handle(), attachment->Handle(), attachment->image_state->Handle());
            skip |= LogError("VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-pResolveAttachments-06508", objlist,
                             end_info_loc.dot(Field::fragmentDensityOffsetCount),
                             "is %" PRIu32
                             " but %s references %s which was not created with VK_IMAGE_CREATE_FRAGMENT_DENSITY_MAP_OFFSET_BIT_EXT",
                             fdm_offset_end_info.fragmentDensityOffsetCount, attachment_info.Describe(cb_state, i).c_str(),
                             FormatHandle(*attachment->image_state).c_str());
        }

        if (attachment_info.IsFragmentDensityMap()) {
            const LogObjectList objlist(cb_state.Handle(), attachment->Handle(), attachment->image_state->Handle());
            skip |= LogError("VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-fragmentDensityMapAttachment-06504", objlist,
                             end_info_loc.dot(Field::fragmentDensityOffsetCount),
                             "is %" PRIu32
                             " but %s references %s which was not created with VK_IMAGE_CREATE_FRAGMENT_DENSITY_MAP_OFFSET_BIT_EXT",
                             fdm_offset_end_info.fragmentDensityOffsetCount, attachment_info.Describe(cb_state, i).c_str(),
                             FormatHandle(*attachment->image_state).c_str());
        }
    }

    // Need to check for Preserve attachments as they are not part of the AttachmentInfo (as it is a rare case with no equivalent in
    // dynamic rendering) (Same thing currently with multiView mask)
    if (!rp_state.UsesDynamicRendering()) {
        for (uint32_t i = 0; i < cb_state.active_attachments.size(); ++i) {
            const AttachmentInfo& attachment_info = cb_state.active_attachments[i];
            const vvl::ImageView* attachment = attachment_info.image_view;
            if (!attachment) {
                continue;  // VK_ATTACHMENT_UNUSED
            }
            const bool has_offset_flag =
                (attachment->image_state->create_flags & VK_IMAGE_CREATE_FRAGMENT_DENSITY_MAP_OFFSET_BIT_EXT) != 0;

            // fdm attachment
            const auto* fdm_attachment =
                vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapCreateInfoEXT>(rp_state.create_info.pNext);
            if (fdm_attachment && fdm_attachment->fragmentDensityMapAttachment.attachment != VK_ATTACHMENT_UNUSED &&
                fdm_attachment->fragmentDensityMapAttachment.attachment == i) {
                const uint32_t view_mask = cb_state.GetViewMask();
                if (view_mask != 0 &&
                    attachment->normalized_subresource_range.layerCount != fdm_offset_end_info.fragmentDensityOffsetCount) {
                    const LogObjectList objlist(cb_state.Handle(), rp_state.Handle(), attachment->Handle());
                    skip |= LogError(
                        "VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-fragmentDensityOffsetCount-06510", objlist,
                        end_info_loc.dot(Field::fragmentDensityOffsetCount),
                        "(%" PRIu32 ") does not match the fragmentDensityMapAttachment (pAttachments[%" PRIu32
                        "] %s) subresourceRange.layerCount (%s) (subpass %" PRIu32 " viewMask is 0x%" PRIx32 ")",
                        fdm_offset_end_info.fragmentDensityOffsetCount, i, FormatHandle(*attachment).c_str(),
                        string_LayerCount(attachment->image_state->GetArrayLayers(), attachment->create_info.subresourceRange).c_str(),
                        cb_state.GetActiveSubpass(), view_mask);
                }
            }

            // Preserve attachments
            const vku::safe_VkSubpassDescription2& subpass = rp_state.create_info.pSubpasses[cb_state.GetActiveSubpass()];
            for (uint32_t k = 0; k < subpass.preserveAttachmentCount; k++) {
                const uint32_t preserve_index = subpass.pPreserveAttachments[k];
                if (preserve_index != VK_ATTACHMENT_UNUSED && preserve_index == i && !has_offset_flag) {
                    const LogObjectList objlist(cb_state.Handle(), rp_state.Handle(), attachment->Handle(),
                                                attachment->image_state->Handle());
                    skip |= LogError(
                        "VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-pPreserveAttachments-06509", objlist,
                        end_info_loc.dot(Field::fragmentDensityOffsetCount),
                        "is %" PRIu32 " but pPreserveAttachments[%" PRIu32 "] (pAttachments[%" PRIu32
                        "] %s) references %s which was not created with VK_IMAGE_CREATE_FRAGMENT_DENSITY_MAP_OFFSET_BIT_EXT",
                        fdm_offset_end_info.fragmentDensityOffsetCount, k, i, FormatHandle(*attachment).c_str(),
                        FormatHandle(*attachment->image_state).c_str());
                }
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdEndRenderPass(VkCommandBuffer commandBuffer, const ErrorObject& error_obj) const {
    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    return ValidateCmdEndRenderPass(cb_state, error_obj);
}

bool CoreChecks::PreCallValidateCmdEndRenderPass2KHR(VkCommandBuffer commandBuffer, const VkSubpassEndInfo* pSubpassEndInfo,
                                                     const ErrorObject& error_obj) const {
    return PreCallValidateCmdEndRenderPass2(commandBuffer, pSubpassEndInfo, error_obj);
}

bool CoreChecks::PreCallValidateCmdEndRenderPass2(VkCommandBuffer commandBuffer, const VkSubpassEndInfo* pSubpassEndInfo,
                                                  const ErrorObject& error_obj) const {
    bool skip = false;

    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmdEndRenderPass(cb_state, error_obj);

    const auto* rp_state_ptr = cb_state.active_render_pass.get();
    if (rp_state_ptr && pSubpassEndInfo) {
        const auto* fdm_offset_end_info =
            vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapOffsetEndInfoEXT>(pSubpassEndInfo->pNext);
        if (fdm_offset_end_info && fdm_offset_end_info->fragmentDensityOffsetCount != 0) {
            skip |= ValidateFragmentDensityMapOffsetEnd(
                cb_state, *rp_state_ptr, *fdm_offset_end_info,
                error_obj.location.dot(Field::pSubpassEndInfo).pNext(Struct::VkRenderPassFragmentDensityMapOffsetEndInfoEXT));
        }
    }

    return skip;
}

bool CoreChecks::VerifyRenderAreaBounds(const VkRenderPassBeginInfo& begin_info, const Location& begin_info_loc) const {
    bool skip = false;

    const auto* device_group_render_pass_begin_info =
        vku::FindStructInPNextChain<VkDeviceGroupRenderPassBeginInfo>(begin_info.pNext);
    const uint32_t device_group_area_count =
        device_group_render_pass_begin_info ? device_group_render_pass_begin_info->deviceRenderAreaCount : 0;

    auto framebuffer_state = Get<vvl::Framebuffer>(begin_info.framebuffer);
    ASSERT_AND_RETURN_SKIP(framebuffer_state);
    const auto* framebuffer_info = &framebuffer_state->create_info;
    // These VUs depend on count being non-zero, or else acts like struct is not there
    if (device_group_area_count > 0) {
        for (uint32_t i = 0; i < device_group_area_count; ++i) {
            const Location render_area_loc =
                begin_info_loc.pNext(Struct::VkDeviceGroupRenderPassBeginInfo, Field::pDeviceRenderAreas, i);
            const auto& deviceRenderArea = device_group_render_pass_begin_info->pDeviceRenderAreas[i];
            if (deviceRenderArea.offset.x < 0) {
                skip |= LogError("VUID-VkDeviceGroupRenderPassBeginInfo-offset-06166", begin_info.renderPass,
                                 render_area_loc.dot(Field::offset).dot(Field::x), "is negative (%" PRId32 ").",
                                 deviceRenderArea.offset.x);
            }
            if (deviceRenderArea.offset.y < 0) {
                skip |= LogError("VUID-VkDeviceGroupRenderPassBeginInfo-offset-06167", begin_info.renderPass,
                                 render_area_loc.dot(Field::offset).dot(Field::y), "is negative (%" PRId32 ").",
                                 deviceRenderArea.offset.y);
            }
            if ((deviceRenderArea.offset.x + deviceRenderArea.extent.width) > framebuffer_info->width) {
                const LogObjectList objlist(begin_info.renderPass, framebuffer_state->Handle());
                skip |=
                    LogError("VUID-VkRenderPassBeginInfo-pNext-02856", objlist, render_area_loc,
                             "offset.x (%" PRId32 ") + extent.width (%" PRIu32 ") is greater than framebuffer width (%" PRIu32 ").",
                             deviceRenderArea.offset.x, deviceRenderArea.extent.width, framebuffer_info->width);
            }
            if ((deviceRenderArea.offset.y + deviceRenderArea.extent.height) > framebuffer_info->height) {
                const LogObjectList objlist(begin_info.renderPass, framebuffer_state->Handle());
                skip |= LogError("VUID-VkRenderPassBeginInfo-pNext-02857", objlist, render_area_loc,
                                 "offset.y (%" PRId32 ") + extent.height (%" PRIu32 ") is greater than framebuffer height (%" PRIu32
                                 ").",
                                 deviceRenderArea.offset.y, deviceRenderArea.extent.height, framebuffer_info->height);
            }
        }
    } else {
        const Location render_area_loc = begin_info_loc.dot(Field::renderArea);
        if (begin_info.renderArea.offset.x < 0) {
            skip |= LogError("VUID-VkRenderPassBeginInfo-pNext-02850", begin_info.renderPass,
                             render_area_loc.dot(Field::offset).dot(Field::x), "is %" PRId32 " (offset can't be negative).",
                             begin_info.renderArea.offset.x);
        }
        if (begin_info.renderArea.offset.y < 0) {
            skip |= LogError("VUID-VkRenderPassBeginInfo-pNext-02851", begin_info.renderPass,
                             render_area_loc.dot(Field::offset).dot(Field::y), "is %" PRId32 " (offset can't be negative).",
                             begin_info.renderArea.offset.y);
        }

        const auto x_adjusted_extent =
            static_cast<int64_t>(begin_info.renderArea.offset.x) + static_cast<int64_t>(begin_info.renderArea.extent.width);
        if (x_adjusted_extent > static_cast<int64_t>(framebuffer_info->width)) {
            const LogObjectList objlist(begin_info.renderPass, framebuffer_state->Handle());
            skip |= LogError("VUID-VkRenderPassBeginInfo-pNext-02852", objlist, render_area_loc,
                             "offset.x (%" PRId32 ") + extent.width (%" PRIu32 ") is greater than framebuffer width (%" PRIu32 ").",
                             begin_info.renderArea.offset.x, begin_info.renderArea.extent.width, framebuffer_info->width);
        }

        const auto y_adjusted_extent =
            static_cast<int64_t>(begin_info.renderArea.offset.y) + static_cast<int64_t>(begin_info.renderArea.extent.height);
        if (y_adjusted_extent > static_cast<int64_t>(framebuffer_info->height)) {
            const LogObjectList objlist(begin_info.renderPass, framebuffer_state->Handle());
            skip |=
                LogError("VUID-VkRenderPassBeginInfo-pNext-02853", objlist, render_area_loc,
                         "offset.y (%" PRId32 ") + extent.height (%" PRIu32 ") is greater than framebuffer height (%" PRIu32 ").",
                         begin_info.renderArea.offset.y, begin_info.renderArea.extent.height, framebuffer_info->height);
        }
    }
    return skip;
}

bool CoreChecks::VerifyFramebufferAndRenderPassImageViews(const VkRenderPassBeginInfo& begin_info,
                                                          const Location& begin_info_loc) const {
    bool skip = false;
    const auto* render_pass_attachment_begin_info = vku::FindStructInPNextChain<VkRenderPassAttachmentBeginInfo>(begin_info.pNext);
    if (!render_pass_attachment_begin_info || render_pass_attachment_begin_info->attachmentCount == 0) {
        return false;
    }

    const auto framebuffer_state = Get<vvl::Framebuffer>(begin_info.framebuffer);
    ASSERT_AND_RETURN_SKIP(framebuffer_state);

    const auto& framebuffer_create_info = framebuffer_state->create_info;
    if ((framebuffer_create_info.flags & VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT) == 0) {
        const LogObjectList objlist(begin_info.renderPass, begin_info.framebuffer);
        skip |= LogError("VUID-VkRenderPassBeginInfo-framebuffer-03207", objlist,
                         begin_info_loc.pNext(Struct::VkRenderPassAttachmentBeginInfo, Field::attachmentCount),
                         "is %" PRIu32 ", but the VkFramebuffer create flags (%s) has no VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT.",
                         render_pass_attachment_begin_info->attachmentCount,
                         string_VkFramebufferCreateFlags(framebuffer_create_info.flags).c_str());
        return skip;  // not marked as imageless so ignore rest of checks
    }

    const auto* framebuffer_attachments_create_info =
        vku::FindStructInPNextChain<VkFramebufferAttachmentsCreateInfo>(framebuffer_create_info.pNext);
    if (!framebuffer_attachments_create_info) {
        return skip;
    }

    if (framebuffer_attachments_create_info->attachmentImageInfoCount != render_pass_attachment_begin_info->attachmentCount) {
        const LogObjectList objlist(begin_info.renderPass, begin_info.framebuffer);
        skip |= LogError(
            "VUID-VkRenderPassBeginInfo-framebuffer-03208", objlist,
            begin_info_loc.pNext(Struct::VkRenderPassAttachmentBeginInfo, Field::attachmentCount),
            "is %" PRIu32
            ", but VkFramebuffer was created with VkFramebufferAttachmentsCreateInfo::attachmentImageInfoCount = %" PRIu32 ".",
            render_pass_attachment_begin_info->attachmentCount, framebuffer_attachments_create_info->attachmentImageInfoCount);
        return skip;  // the indexing below is assuming the counts are matching
    }

    auto render_pass_state = Get<vvl::RenderPass>(begin_info.renderPass);
    ASSERT_AND_RETURN_SKIP(render_pass_state);
    const auto* render_pass_create_info = &render_pass_state->create_info;
    for (uint32_t i = 0; i < render_pass_attachment_begin_info->attachmentCount; ++i) {
        const Location attachment_loc = begin_info_loc.pNext(Struct::VkRenderPassAttachmentBeginInfo, Field::pAttachments, i);
        auto image_view_state = Get<vvl::ImageView>(render_pass_attachment_begin_info->pAttachments[i]);
        ASSERT_AND_CONTINUE(image_view_state);

        const VkImageViewCreateInfo *image_view_create_info = &image_view_state->create_info;
        const auto &subresource_range = image_view_state->normalized_subresource_range;
        const VkFramebufferAttachmentImageInfo* framebuffer_attachment_image_info =
            &framebuffer_attachments_create_info->pAttachmentImageInfos[i];
        const VkImageCreateFlags2KHR fb_att_image_create_flags = GetImageCreateFlags(*framebuffer_attachment_image_info);
        const VkImageUsageFlags2KHR fb_att_image_usage_flags = GetImageUsageFlags(*framebuffer_attachment_image_info);
        const auto image_state = image_view_state->image_state;
        const LogObjectList objlist(begin_info.renderPass, begin_info.framebuffer, image_view_state->Handle(),
                                    image_view_state->image_state->Handle());

        if (fb_att_image_create_flags != image_state->create_flags) {
            skip |= LogError("VUID-VkRenderPassBeginInfo-framebuffer-03209", objlist,
                             GetFlagsLocation(*framebuffer_attachment_image_info, attachment_loc),
                             "is %s, but the VkFramebuffer was created with "
                             "VkFramebufferAttachmentsCreateInfo::pAttachmentImageInfos[%" PRIu32 "].flags = %s",
                             string_VkImageCreateFlags2KHR(image_state->create_flags).c_str(), i,
                             string_VkImageCreateFlags2KHR(fb_att_image_create_flags).c_str());
        }

        if (fb_att_image_usage_flags != image_view_state->inherited_usage) {
            skip |= LogError("VUID-VkRenderPassBeginInfo-framebuffer-04627", objlist,
                             GetUsageLocation(*framebuffer_attachment_image_info, attachment_loc),
                             "is (%s), but the VkFramebuffer was created with "
                             "VkFramebufferAttachmentsCreateInfo::pAttachmentImageInfos[%" PRIu32 "].usage = %s.\n%s",
                             string_VkImageUsageFlags2KHR(image_view_state->inherited_usage).c_str(), i,
                             string_VkImageUsageFlags2KHR(fb_att_image_usage_flags).c_str(),
                             image_view_state->DescribeImageUsage(*this).c_str());
        }

        const bool corner_sampled = (image_state->create_flags & VK_IMAGE_CREATE_CORNER_SAMPLED_BIT_NV) != 0;
        const uint32_t view_width = GetMipLevelSize(image_state->GetExtent().width, subresource_range.baseMipLevel, corner_sampled);
        if (framebuffer_attachment_image_info->width != view_width) {
            skip |= LogError("VUID-VkRenderPassBeginInfo-framebuffer-03211", objlist, attachment_loc,
                             "has VkImageView width (%" PRIu32 ") at mip level %" PRIu32 " (%" PRIu32
                             ") != VkFramebufferAttachmentsCreateInfo::pAttachmentImageInfos[%" PRIu32 "].width (%" PRIu32 ").",
                             image_state->GetExtent().width, subresource_range.baseMipLevel, view_width, i,
                             framebuffer_attachment_image_info->width);
        }

        const bool is_1d = (image_view_create_info->viewType == VK_IMAGE_VIEW_TYPE_1D) ||
                           (image_view_create_info->viewType == VK_IMAGE_VIEW_TYPE_1D_ARRAY);
        const uint32_t view_height =
            is_1d ? image_state->GetExtent().height
                  : GetMipLevelSize(image_state->GetExtent().height, subresource_range.baseMipLevel, corner_sampled);
        if (framebuffer_attachment_image_info->height != view_height) {
            skip |= LogError("VUID-VkRenderPassBeginInfo-framebuffer-03212", objlist, attachment_loc,
                             "has VkImageView height (%" PRIu32 ") at mip level %" PRIu32 " (%" PRIu32
                             ") != VkFramebufferAttachmentsCreateInfo::pAttachmentImageInfos[%" PRIu32 "].height (%" PRIu32 ").",
                             image_state->GetExtent().height, subresource_range.baseMipLevel, view_height, i,
                             framebuffer_attachment_image_info->height);
        }

        // TODO - Need to understand when this rule actually applies everywhere. There is some special language around
        // vk_khr_maintenance9 where this logic isn't true for pipeline barriers
        const uint32_t layer_count = subresource_range.layerCount;
        if (framebuffer_attachment_image_info->layerCount != layer_count) {
            skip |=
                LogError("VUID-VkRenderPassBeginInfo-framebuffer-03213", objlist, attachment_loc,
                         "has a subresource range with a layerCount of %" PRIu32
                         ", but VkFramebufferAttachmentsCreateInfo::pAttachmentImageInfos[%" PRIu32 "].layerCount is %" PRIu32 ".",
                         layer_count, i, framebuffer_attachment_image_info->layerCount);
        }

        const auto* image_format_list_create_info =
            vku::FindStructInPNextChain<VkImageFormatListCreateInfo>(image_state->GetPNext());
        if (image_format_list_create_info) {
            if (image_format_list_create_info->viewFormatCount != framebuffer_attachment_image_info->viewFormatCount) {
                skip |= LogError(
                    "VUID-VkRenderPassBeginInfo-framebuffer-03214", objlist, attachment_loc,
                    "internal VkImage was created with a VkImageFormatListCreateInfo::viewFormatCount of %" PRIu32
                    " but VkFramebufferAttachmentsCreateInfo::pAttachmentImageInfos[%" PRIu32 "].viewFormatCount is %" PRIu32 ".",
                    image_format_list_create_info->viewFormatCount, i, framebuffer_attachment_image_info->viewFormatCount);
            }

            for (uint32_t j = 0; j < image_format_list_create_info->viewFormatCount; ++j) {
                bool format_found = false;
                for (uint32_t k = 0; k < framebuffer_attachment_image_info->viewFormatCount; ++k) {
                    if (image_format_list_create_info->pViewFormats[j] == framebuffer_attachment_image_info->pViewFormats[k]) {
                        format_found = true;
                    }
                }
                if (!format_found) {
                    skip |= LogError("VUID-VkRenderPassBeginInfo-framebuffer-03215", objlist, attachment_loc,
                                     "internal VkImage was created with VkImageFormatListCreateInfo::pViewFormats[%" PRIu32
                                     "] = %s, "
                                     "but not found in VkFramebufferAttachmentsCreateInfo::pAttachmentImageInfos[%" PRIu32
                                     "].pViewFormats.",
                                     j, string_VkFormat(image_format_list_create_info->pViewFormats[j]), i);
                }
            }
        }

        if (render_pass_create_info->pAttachments[i].format != image_view_create_info->format) {
            skip |= LogError("VUID-VkRenderPassBeginInfo-framebuffer-03216", objlist, attachment_loc.dot(Field::format),
                             "is %s, but the VkRenderPass was created with a pAttachments[%" PRIu32 "].format of %s.",
                             string_VkFormat(image_view_create_info->format), i,
                             string_VkFormat(render_pass_create_info->pAttachments[i].format));
        } else if (image_view_create_info->format == VK_FORMAT_UNDEFINED) {
            // both have external foramts
            const uint64_t attachment_external_format = GetExternalFormat(render_pass_create_info->pAttachments[i].pNext);
            if (image_view_state->image_state->ahb_format != attachment_external_format) {
                skip |= LogError("VUID-VkRenderPassBeginInfo-framebuffer-09354", objlist, attachment_loc,
                                 "externalFormat is %" PRIu64 ", but the VkRenderPass was created with a pAttachments[%" PRIu32
                                 "] with externalFormat of %" PRIu64 ".",
                                 image_view_state->image_state->ahb_format, i, attachment_external_format);
            }
        }

        const VkSampleCountFlagBits attachment_samples = render_pass_create_info->pAttachments[i].samples;
        const auto* ms_render_to_single_sample =
            vku::FindStructInPNextChain<VkMultisampledRenderToSingleSampledInfoEXT>(begin_info.pNext);
        const bool single_sample_enabled = ms_render_to_single_sample &&
                                           ms_render_to_single_sample->multisampledRenderToSingleSampledEnable &&
                                           (attachment_samples == VK_SAMPLE_COUNT_1_BIT);
        if (attachment_samples != image_state->GetSamples() && !single_sample_enabled) {
            skip |= LogError("VUID-VkRenderPassBeginInfo-framebuffer-09047", objlist, attachment_loc,
                             "internal VkImage was created with %s samples, "
                             "but the VkRenderPass was created with a pAttachments[%" PRIu32 "].samples of %s.",
                             string_VkSampleCountFlagBits(image_state->GetSamples()), i,
                             string_VkSampleCountFlagBits(render_pass_create_info->pAttachments[i].samples));
        }

        if (subresource_range.levelCount != 1) {
            skip |= LogError("VUID-VkRenderPassAttachmentBeginInfo-pAttachments-03218", objlist, attachment_loc,
                             "was created with mip levelCount %s but only a single mip level (levelCount == 1) is allowed.",
                             string_LevelCount(image_state->GetMipLevels(), image_view_create_info->subresourceRange).c_str());
        }

        if (IsIdentitySwizzle(image_view_create_info->components) == false) {
            skip |= LogError("VUID-VkRenderPassAttachmentBeginInfo-pAttachments-03219", objlist, attachment_loc,
                             "was created with non-identity swizzle. All "
                             "framebuffer attachments must have been created with the identity swizzle. Here are the actual "
                             "swizzle values:\n%s",
                             string_VkComponentMapping(image_view_create_info->components).c_str());
        }

        if (image_view_create_info->viewType == VK_IMAGE_VIEW_TYPE_3D) {
            skip |= LogError("VUID-VkRenderPassAttachmentBeginInfo-pAttachments-04114", objlist, attachment_loc,
                             "was created with viewType of VK_IMAGE_VIEW_TYPE_3D.");
        } else if (image_state->GetImageType() == VK_IMAGE_TYPE_3D && vkuFormatIsDepthOrStencil(image_view_create_info->format)) {
            skip |=
                LogError("VUID-VkRenderPassAttachmentBeginInfo-pAttachments-12562", objlist, attachment_loc,
                         "is a %s view of a 3D image, but the format is %s (a depth/stencil format).",
                         string_VkImageViewType(image_view_create_info->viewType), string_VkFormat(image_view_create_info->format));
        }
    }

    if (enabled_features.externalFormatResolve && !device_state->android_external_format_resolve_null_color_attachment_prop) {
        for (const auto [i, subpass] : vvl::enumerate(render_pass_create_info->pSubpasses, render_pass_create_info->subpassCount)) {
            if (!subpass.pResolveAttachments || !subpass.pColorAttachments) {
                continue;
            }
            const uint32_t resolve_attachment = subpass.pResolveAttachments[0].attachment;
            const uint32_t color_attachment = subpass.pColorAttachments[0].attachment;
            if (resolve_attachment == VK_ATTACHMENT_UNUSED || color_attachment == VK_ATTACHMENT_UNUSED) {
                continue;
            }
            const uint64_t attachment_external_format =
                GetExternalFormat(render_pass_create_info->pAttachments[resolve_attachment].pNext);
            const VkFormat ahb_resolve_format = device_state->GetExternalFormatResolveANDROID(attachment_external_format);
            const VkFormat color_format = render_pass_create_info->pAttachments[color_attachment].format;
            if (ahb_resolve_format != VK_FORMAT_UNDEFINED && ahb_resolve_format != color_format) {
                const LogObjectList objlist(begin_info.renderPass, begin_info.framebuffer);
                skip |= LogError("VUID-VkRenderPassBeginInfo-framebuffer-09353", objlist, begin_info_loc,
                                 "subpass[%" PRIu32 "].pResolveAttachments[0].attachment %" PRIu32 " has externalFormat %" PRIu64
                                 " which corresponds to needing a color attachment format of %s, but the format is %s.",
                                 i, resolve_attachment, attachment_external_format, string_VkFormat(ahb_resolve_format),
                                 string_VkFormat(color_format));
            }
        }
    }

    skip |= ValidateTileMemoryAttachments(render_pass_attachment_begin_info->pAttachments, begin_info_loc, *render_pass_state,
                                          *render_pass_create_info->ptr());

    return skip;
}

bool CoreChecks::ValidateAttachmentIndex(uint32_t attachment, uint32_t attachment_count, const Location& loc) const {
    bool skip = false;
    const bool use_rp2 = loc.function != Func::vkCreateRenderPass;
    assert(attachment != VK_ATTACHMENT_UNUSED);
    if (attachment >= attachment_count) {
        const char* vuid =
            use_rp2 ? "VUID-VkRenderPassCreateInfo2-attachment-03051" : "VUID-VkRenderPassCreateInfo-attachment-00834";
        skip |= LogError(vuid, device, loc.dot(Field::attachment),
                         "is %" PRIu32 ", but must be less than the total number of attachments (%" PRIu32 ").", attachment,
                         attachment_count);
    }
    return skip;
}

enum AttachmentType {
    ATTACHMENT_COLOR = 1,
    ATTACHMENT_DEPTH = 2,
    ATTACHMENT_INPUT = 4,
    ATTACHMENT_PRESERVE = 8,
    ATTACHMENT_RESOLVE = 16,
};

const char* StringAttachmentType(uint8_t type) {
    switch (type) {
        case ATTACHMENT_COLOR:
            return "color";
        case ATTACHMENT_DEPTH:
            return "depth";
        case ATTACHMENT_INPUT:
            return "input";
        case ATTACHMENT_PRESERVE:
            return "preserve";
        case ATTACHMENT_RESOLVE:
            return "resolve";
        default:
            return "(multiple)";
    }
}

bool CoreChecks::AddAttachmentUse(std::vector<uint8_t>& attachment_uses, std::vector<VkImageLayout>& attachment_layouts,
                                  uint32_t attachment, uint8_t new_use, VkImageLayout new_layout, const Location& loc) const {
    if (attachment >= attachment_uses.size()) return false; /* out of range, but already reported */

    bool skip = false;
    auto& uses = attachment_uses[attachment];
    const bool use_rp2 = loc.function != Func::vkCreateRenderPass;
    const char* vuid;

    if (uses & new_use) {
        if (attachment_layouts[attachment] != new_layout) {
            vuid = use_rp2 ? "VUID-VkSubpassDescription2-layout-02528" : "VUID-VkSubpassDescription-layout-02519";
            skip |= LogError(vuid, device, loc, "already uses attachment %" PRIu32 " with a different image layout (%s vs %s).",
                             attachment, string_VkImageLayout(attachment_layouts[attachment]), string_VkImageLayout(new_layout));
        }
    } else if (((new_use & ATTACHMENT_COLOR) && (uses & ATTACHMENT_DEPTH)) ||
               ((uses & ATTACHMENT_COLOR) && (new_use & ATTACHMENT_DEPTH))) {
        vuid = use_rp2 ? "VUID-VkSubpassDescription2-pDepthStencilAttachment-04440"
                       : "VUID-VkSubpassDescription-pDepthStencilAttachment-04438";
        skip |= LogError(vuid, device, loc, "uses attachment %" PRIu32 " as both %s and %s attachment.", attachment,
                         StringAttachmentType(uses), StringAttachmentType(new_use));
    } else if ((uses && (new_use & ATTACHMENT_PRESERVE)) || (new_use && (uses & ATTACHMENT_PRESERVE))) {
        vuid = use_rp2 ? "VUID-VkSubpassDescription2-pPreserveAttachments-03074"
                       : "VUID-VkSubpassDescription-pPreserveAttachments-00854";
        skip |= LogError(vuid, device, loc, "uses attachment %" PRIu32 " as both %s and %s attachment.", attachment,
                         StringAttachmentType(uses), StringAttachmentType(new_use));
    } else {
        attachment_layouts[attachment] = new_layout;
        uses |= new_use;
    }

    return skip;
}

// Handles attachment references regardless of type (input, color, depth, etc)
// Input attachments have extra VUs associated with them
bool CoreChecks::ValidateAttachmentReference(VkAttachmentReference2 reference, const Location& loc) const {
    bool skip = false;
    const bool use_rp2 = loc.function != Func::vkCreateRenderPass;
    const char* vuid;

    // Currently all VUs require attachment to not be UNUSED
    assert(reference.attachment != VK_ATTACHMENT_UNUSED);

    // currently VkAttachmentReference and VkAttachmentReference2 have no overlapping VUs
    const auto* attachment_reference_stencil_layout =
        vku::FindStructInPNextChain<VkAttachmentReferenceStencilLayout>(reference.pNext);
    switch (reference.layout) {
        case VK_IMAGE_LAYOUT_UNDEFINED:
        case VK_IMAGE_LAYOUT_PREINITIALIZED:
        case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
        case VK_IMAGE_LAYOUT_ZERO_INITIALIZED_EXT:
            vuid = (use_rp2) ? "VUID-VkAttachmentReference2-layout-03077" : "VUID-VkAttachmentReference-layout-03077";
            skip |= LogError(vuid, device, loc.dot(Field::layout), "is %s.", string_VkImageLayout(reference.layout));
            break;

        // Only other layouts in VUs to be checked
        case VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL:
        case VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL:
        case VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL:
        case VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL:
            // First need to make sure feature bit is enabled and the format is actually a depth and/or stencil
            if (!enabled_features.separateDepthStencilLayouts) {
                vuid = (use_rp2) ? "VUID-VkAttachmentReference2-separateDepthStencilLayouts-03313"
                                 : "VUID-VkAttachmentReference-separateDepthStencilLayouts-03313";
                skip |= LogError(vuid, device, loc.dot(Field::layout), "is %s (and separateDepthStencilLayouts was not enabled).",
                                 string_VkImageLayout(reference.layout));
            } else if (IsImageLayoutDepthOnly(reference.layout)) {
                if (attachment_reference_stencil_layout) {
                    // This check doesn't rely on the aspect mask value
                    const VkImageLayout stencil_layout = attachment_reference_stencil_layout->stencilLayout;
                    if (stencil_layout == VK_IMAGE_LAYOUT_UNDEFINED || stencil_layout == VK_IMAGE_LAYOUT_PREINITIALIZED ||
                        stencil_layout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ||
                        stencil_layout == VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL ||
                        stencil_layout == VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL ||
                        stencil_layout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL ||
                        stencil_layout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL ||
                        stencil_layout == VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL ||
                        stencil_layout == VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL ||
                        stencil_layout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR) {
                        skip |= LogError("VUID-VkAttachmentReferenceStencilLayout-stencilLayout-03318", device,
                                         loc.pNext(Struct::VkAttachmentReferenceStencilLayout, Field::stencilLayout),
                                         "(%s) is not a valid VkImageLayout.", string_VkImageLayout(stencil_layout));
                    }
                }
            }
            break;
        case VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL:
        case VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL:
            if (!enabled_features.synchronization2) {
                vuid = (use_rp2) ? "VUID-VkAttachmentReference2-synchronization2-06910"
                                 : "VUID-VkAttachmentReference-synchronization2-06910";
                skip |= LogError(vuid, device, loc.dot(Field::layout), "is %s (and synchronization2 was not enabled).",
                                 string_VkImageLayout(reference.layout));
            }
            break;
        case VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT:
            if (!enabled_features.attachmentFeedbackLoopLayout) {
                vuid = (use_rp2) ? "VUID-VkAttachmentReference2-attachmentFeedbackLoopLayout-07311"
                                 : "VUID-VkAttachmentReference-attachmentFeedbackLoopLayout-07311";
                skip |= LogError(vuid, device, loc.dot(Field::layout),
                                 "is VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT, but the "
                                 "attachmentFeedbackLoopLayout feature was not enabled.");
            }
            break;
        case VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ:
            if (!enabled_features.dynamicRenderingLocalRead) {
                vuid = (use_rp2) ? "VUID-VkAttachmentReference2-dynamicRenderingLocalRead-09546"
                                 : "VUID-VkAttachmentReference-dynamicRenderingLocalRead-09546";
                skip |= LogError(vuid, device, loc.dot(Field::layout),
                                 "is VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ, but the "
                                 "dynamicRenderingLocalRead feature was not enabled.");
            }
            break;

        default:
            break;
    }

    return skip;
}

bool CoreChecks::ValidateRenderpassAttachmentUsage(const VkRenderPassCreateInfo2& create_info,
                                                   const Location& create_info_loc) const {
    bool skip = false;
    const bool use_rp2 = create_info_loc.function != Func::vkCreateRenderPass;

    const auto* fragment_density_map_info =
        vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapCreateInfoEXT>(create_info.pNext);

    // Track when we're observing the first use of an attachment
    std::vector<bool> attach_first_use(create_info.attachmentCount, true);

    for (uint32_t i = 0; i < create_info.subpassCount; ++i) {
        const Location subpass_loc = create_info_loc.dot(Field::pSubpasses, i);
        const VkSubpassDescription2& subpass = create_info.pSubpasses[i];
        const auto ms_render_to_single_sample =
            vku::FindStructInPNextChain<VkMultisampledRenderToSingleSampledInfoEXT>(subpass.pNext);
        const auto subpass_depth_stencil_resolve =
            vku::FindStructInPNextChain<VkSubpassDescriptionDepthStencilResolve>(subpass.pNext);
        std::vector<uint8_t> attachment_uses(create_info.attachmentCount);
        std::vector<VkImageLayout> attachment_layouts(create_info.attachmentCount);

        if (subpass.pipelineBindPoint != VK_PIPELINE_BIND_POINT_GRAPHICS &&
            subpass.pipelineBindPoint != VK_PIPELINE_BIND_POINT_SUBPASS_SHADING_HUAWEI) {
            const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-pipelineBindPoint-04953"
                                       : "VUID-VkSubpassDescription-pipelineBindPoint-04952";
            skip |= LogError(vuid, device, subpass_loc.dot(Field::pipelineBindPoint), "is %s.",
                             string_VkPipelineBindPoint(subpass.pipelineBindPoint));
        }

        // Check input attachments first
        // - so we can detect first-use-as-input for VU #00349
        // - if other color or depth/stencil is also input, it limits valid layouts
        for (uint32_t j = 0; j < subpass.inputAttachmentCount; ++j) {
            auto const& attachment_ref = subpass.pInputAttachments[j];
            const uint32_t attachment_index = attachment_ref.attachment;
            if (attachment_index == VK_ATTACHMENT_UNUSED) {
                continue;
            }
            const VkImageAspectFlags aspect_mask = attachment_ref.aspectMask;
            const Location input_loc = subpass_loc.dot(Field::pInputAttachments, j);
            const Location attachment_loc = create_info_loc.dot(Field::pAttachments, attachment_index);

            skip |= ValidateAttachmentIndex(attachment_index, create_info.attachmentCount, input_loc);

            if (aspect_mask & VK_IMAGE_ASPECT_METADATA_BIT) {
                const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-attachment-02801"
                                           : "VUID-VkInputAttachmentAspectReference-aspectMask-01964";
                skip |= LogError(vuid, device, input_loc.dot(Field::aspectMask), "is %s.",
                                 string_VkImageAspectFlags(aspect_mask).c_str());
            } else if (aspect_mask & kMemoryPlaneAspects) {
                const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-attachment-04563"
                                           : "VUID-VkInputAttachmentAspectReference-aspectMask-02250";
                skip |= LogError(vuid, device, input_loc.dot(Field::aspectMask), "is %s.",
                                 string_VkImageAspectFlags(aspect_mask).c_str());
            }

            const VkImageLayout attachment_layout = attachment_ref.layout;
            if (IsValueIn(attachment_layout,
                          {VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL})) {
                const char* vuid =
                    use_rp2 ? "VUID-VkSubpassDescription2-attachment-06912" : "VUID-VkSubpassDescription-attachment-06912";
                skip |= LogError(vuid, device, input_loc.dot(Field::layout), "(%s) must not be used for an input attachment.",
                                 string_VkImageLayout(attachment_layout));
            }
            if (IsValueIn(attachment_layout,
                          {VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL})) {
                const char* vuid =
                    use_rp2 ? "VUID-VkSubpassDescription2-attachment-06918" : "VUID-VkSubpassDescription-attachment-06918";
                skip |= LogError(vuid, device, input_loc.dot(Field::layout), "(%s) must not be used for an input attachment.",
                                 string_VkImageLayout(attachment_layout));
            }
            if (attachment_layout == VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL) {
                const char* vuid =
                    use_rp2 ? "VUID-VkSubpassDescription2-attachment-06921" : "VUID-VkSubpassDescription-attachment-06921";
                skip |= LogError(vuid, device, input_loc.dot(Field::layout), "(%s) must not be used for an input attachment.",
                                 string_VkImageLayout(attachment_layout));
            }

            if (fragment_density_map_info) {
                const auto& fdm_attachment_index = fragment_density_map_info->fragmentDensityMapAttachment.attachment;
                if ((fdm_attachment_index != VK_ATTACHMENT_UNUSED) && (attachment_index == fdm_attachment_index)) {
                    skip |= LogError("VUID-VkRenderPassFragmentDensityMapCreateInfoEXT-fragmentDensityMapAttachment-02548", device,
                                     input_loc,
                                     "is also referenced by "
                                     "VkRenderPassFragmentDensityMapCreateInfoEXT::fragmentDensityMapAttachment");
                }
            }

            // safe to dereference pCreateInfo->pAttachments[]
            if (attachment_index < create_info.attachmentCount) {
                const VkAttachmentDescription2& attachment_description = create_info.pAttachments[attachment_index];
                const VkFormat attachment_format = attachment_description.format;
                skip |= ValidateAttachmentReference(attachment_ref, input_loc);

                skip |= AddAttachmentUse(attachment_uses, attachment_layouts, attachment_index, ATTACHMENT_INPUT,
                                         attachment_ref.layout, input_loc);

                {
                    const char* vuid =
                        use_rp2 ? "VUID-VkRenderPassCreateInfo2-attachment-02525" : "VUID-VkRenderPassCreateInfo-pNext-01963";
                    // Assuming no disjoint image since there's no handle
                    skip |= ValidateImageAspectMask(VK_NULL_HANDLE, attachment_format, aspect_mask, false, create_info_loc, vuid);
                }

                if (attach_first_use[attachment_index]) {
                    skip |= ValidateLayoutVsAttachmentDescription(subpass.pInputAttachments[j].layout, attachment_index,
                                                                  attachment_description, input_loc.dot(Field::layout));

                    const bool used_as_depth = (subpass.pDepthStencilAttachment != NULL &&
                                                subpass.pDepthStencilAttachment->attachment == attachment_index);
                    bool used_as_color = false;
                    for (uint32_t k = 0; !used_as_depth && !used_as_color && k < subpass.colorAttachmentCount; ++k) {
                        used_as_color = (subpass.pColorAttachments[k].attachment == attachment_index);
                    }
                    if (!used_as_depth && !used_as_color && attachment_description.loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR) {
                        const char* vuid =
                            use_rp2 ? "VUID-VkSubpassDescription2-loadOp-00846" : "VUID-VkSubpassDescription-loadOp-00846";
                        skip |= LogError(vuid, device, attachment_loc.dot(Field::loadOp), "is VK_ATTACHMENT_LOAD_OP_CLEAR.");
                    }
                }
                attach_first_use[attachment_index] = false;

                const VkFormatFeatureFlags2 valid_flags =
                    VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT;
                const VkFormatFeatureFlags2 format_features = GetPotentialFormatFeatures(attachment_format);
                const void* pNext = (use_rp2) ? attachment_description.pNext : nullptr;
                if ((format_features & valid_flags) == 0 && GetExternalFormat(pNext) == 0) {
                    if (!enabled_features.linearColorAttachment) {
                        const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-pInputAttachments-02897"
                                                   : "VUID-VkSubpassDescription-pInputAttachments-02647";
                        skip |= LogError(vuid, device, attachment_loc.dot(Field::format),
                                         "%s (referenced by %s) doesn't support "
                                         "VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BIT\n(supported features: %s).",
                                         string_VkFormat(attachment_format), input_loc.Fields().c_str(),
                                         string_VkFormatFeatureFlags2(format_features).c_str());
                    } else if ((format_features & VK_FORMAT_FEATURE_2_LINEAR_COLOR_ATTACHMENT_BIT_NV) == 0) {
                        const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-linearColorAttachment-06499"
                                                   : "VUID-VkSubpassDescription-linearColorAttachment-06496";
                        skip |= LogError(vuid, device, attachment_loc.dot(Field::format),
                                         "%s (referenced by %s) doesn't support "
                                         "VK_FORMAT_FEATURE_2_LINEAR_COLOR_ATTACHMENT_BIT_NV\n(supported features: %s).",
                                         string_VkFormat(attachment_format), input_loc.Fields().c_str(),
                                         string_VkFormatFeatureFlags2(format_features).c_str());
                    }
                }
            }

            if (use_rp2) {
                // These are validated automatically as part of parameter validation for create renderpass 1
                // as they are in a struct that only applies to input attachments - not so for v2.

                // Check for 0
                if (aspect_mask == 0) {
                    skip |= LogError("VUID-VkSubpassDescription2-attachment-02800", device, input_loc.dot(Field::aspectMask),
                                     "is zero.");
                } else {
                    const VkImageAspectFlags valid_bits =
                        (VK_IMAGE_ASPECT_COLOR_BIT | VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT |
                         VK_IMAGE_ASPECT_METADATA_BIT | VK_IMAGE_ASPECT_PLANE_0_BIT | VK_IMAGE_ASPECT_PLANE_1_BIT |
                         VK_IMAGE_ASPECT_PLANE_2_BIT | VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT |
                         VK_IMAGE_ASPECT_MEMORY_PLANE_1_BIT_EXT | VK_IMAGE_ASPECT_MEMORY_PLANE_2_BIT_EXT |
                         VK_IMAGE_ASPECT_MEMORY_PLANE_3_BIT_EXT);

                    // Check for valid aspect mask bits
                    if (aspect_mask & ~valid_bits) {
                        skip |= LogError("VUID-VkSubpassDescription2-attachment-02799", device, input_loc.dot(Field::aspectMask),
                                         "(%s) is invalid.", string_VkImageAspectFlags(aspect_mask).c_str());
                    }
                }
            }
        }

        for (uint32_t j = 0; j < subpass.preserveAttachmentCount; ++j) {
            const Location preserve_loc = subpass_loc.dot(Field::pPreserveAttachments, j);
            const uint32_t preserve_index = subpass.pPreserveAttachments[j];
            if (preserve_index == VK_ATTACHMENT_UNUSED) {
                const char* vuid =
                    use_rp2 ? "VUID-VkSubpassDescription2-attachment-03073" : "VUID-VkSubpassDescription-attachment-00853";
                skip |= LogError(vuid, device, preserve_loc, "must not be VK_ATTACHMENT_UNUSED.");
            } else {
                skip |= ValidateAttachmentIndex(preserve_index, create_info.attachmentCount, preserve_loc);
                if (preserve_index < create_info.attachmentCount) {
                    skip |= AddAttachmentUse(attachment_uses, attachment_layouts, preserve_index, ATTACHMENT_PRESERVE,
                                             VkImageLayout(0) /* preserve doesn't have any layout */, preserve_loc);
                }

                if (fragment_density_map_info) {
                    const uint32_t fdm_attachment_index = fragment_density_map_info->fragmentDensityMapAttachment.attachment;
                    if (fdm_attachment_index != VK_ATTACHMENT_UNUSED && preserve_index == fdm_attachment_index) {
                        skip |= LogError("VUID-VkRenderPassFragmentDensityMapCreateInfoEXT-fragmentDensityMapAttachment-02548",
                                         device, preserve_loc,
                                         "is also referenced by "
                                         "VkRenderPassFragmentDensityMapCreateInfoEXT::fragmentDensityMapAttachment");
                    }
                }
            }
        }

        bool subpass_performs_resolve = false;

        for (uint32_t j = 0; j < subpass.colorAttachmentCount; ++j) {
            if (!subpass.pResolveAttachments) {
                continue;
            }
            auto const& attachment_ref = subpass.pResolveAttachments[j];
            if (attachment_ref.attachment == VK_ATTACHMENT_UNUSED) {
                continue;
            }
            const Location resolve_loc = subpass_loc.dot(Field::pResolveAttachments, j);
            const Location attachment_loc = create_info_loc.dot(Field::pAttachments, attachment_ref.attachment);

            skip |= ValidateAttachmentIndex(attachment_ref.attachment, create_info.attachmentCount, resolve_loc);

            const VkImageLayout attachment_layout = attachment_ref.layout;
            if (IsValueIn(attachment_layout,
                          {VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL})) {
                const char* vuid =
                    use_rp2 ? "VUID-VkSubpassDescription2-attachment-06914" : "VUID-VkSubpassDescription-attachment-06914";
                skip |= LogError(vuid, device, resolve_loc.dot(Field::layout), "(%s) must not be used for a resolve attachment.",
                                 string_VkImageLayout(attachment_layout));
            }
            if (IsValueIn(attachment_layout, {VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL,
                                              VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL})) {
                const char* vuid =
                    use_rp2 ? "VUID-VkSubpassDescription2-attachment-06917" : "VUID-VkSubpassDescription-attachment-06917";
                skip |= LogError(vuid, device, resolve_loc.dot(Field::layout), "(%s) must not be used for a resolve attachment.",
                                 string_VkImageLayout(attachment_layout));
            }
            if (IsValueIn(attachment_layout,
                          {VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
                           VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL})) {
                const char* vuid =
                    use_rp2 ? "VUID-VkSubpassDescription2-attachment-06920" : "VUID-VkSubpassDescription-attachment-06920";
                skip |= LogError(vuid, device, resolve_loc.dot(Field::layout), "(%s) must not be used for a resolve attachment.",
                                 string_VkImageLayout(attachment_layout));
            }
            if (attachment_layout == VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL) {
                const char* vuid =
                    use_rp2 ? "VUID-VkSubpassDescription2-attachment-06923" : "VUID-VkSubpassDescription-attachment-06923";
                skip |= LogError(vuid, device, resolve_loc.dot(Field::layout), "(%s) must not be used for a resolve attachment.",
                                 string_VkImageLayout(attachment_layout));
            }

            if (fragment_density_map_info) {
                const auto& fdm_attachment_index = fragment_density_map_info->fragmentDensityMapAttachment.attachment;
                if ((fdm_attachment_index != VK_ATTACHMENT_UNUSED) && (attachment_ref.attachment == fdm_attachment_index)) {
                    skip |= LogError("VUID-VkRenderPassFragmentDensityMapCreateInfoEXT-fragmentDensityMapAttachment-02548", device,
                                     resolve_loc,
                                     "is also referenced by "
                                     "VkRenderPassFragmentDensityMapCreateInfoEXT::fragmentDensityMapAttachment");
                }
            }

            // safe to dereference pCreateInfo->pAttachments[]
            if (attachment_ref.attachment < create_info.attachmentCount) {
                const VkFormat attachment_format = create_info.pAttachments[attachment_ref.attachment].format;
                skip |= ValidateAttachmentReference(attachment_ref, resolve_loc);
                skip |= AddAttachmentUse(attachment_uses, attachment_layouts, attachment_ref.attachment, ATTACHMENT_RESOLVE,
                                         attachment_ref.layout, resolve_loc);

                subpass_performs_resolve = true;

                if (create_info.pAttachments[attachment_ref.attachment].samples != VK_SAMPLE_COUNT_1_BIT) {
                    const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-pResolveAttachments-03067"
                                               : "VUID-VkSubpassDescription-pResolveAttachments-00849";
                    skip |= LogError(vuid, device, attachment_loc.dot(Field::samples), "is %s (referenced by %s).",
                                     string_VkSampleCountFlagBits(create_info.pAttachments[attachment_ref.attachment].samples),
                                     resolve_loc.Fields().c_str());
                }

                const VkFormatFeatureFlags2 format_features = GetPotentialFormatFeatures(attachment_format);
                // Can be VK_FORMAT_UNDEFINED with VK_ANDROID_external_format_resolve
                if ((format_features & VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BIT) == 0 && attachment_format != VK_FORMAT_UNDEFINED) {
                    if (!enabled_features.linearColorAttachment) {
                        const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-pResolveAttachments-09343"
                                                   : "VUID-VkSubpassDescription-pResolveAttachments-02649";

                        skip |= LogError(vuid, device, attachment_loc.dot(Field::format),
                                         "%s (referenced by %s) doesn't support "
                                         "VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BIT\n(supported features: %s).",
                                         string_VkFormat(attachment_format), resolve_loc.Fields().c_str(),
                                         string_VkFormatFeatureFlags2(format_features).c_str());
                    } else if ((format_features & VK_FORMAT_FEATURE_2_LINEAR_COLOR_ATTACHMENT_BIT_NV) == 0) {
                        const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-linearColorAttachment-06501"
                                                   : "VUID-VkSubpassDescription-linearColorAttachment-06498";
                        skip |= LogError(vuid, device, attachment_loc.dot(Field::format),
                                         "%s (referenced by %s) doesn't support "
                                         "VK_FORMAT_FEATURE_2_LINEAR_COLOR_ATTACHMENT_BIT_NV\n(supported features: %s).",
                                         string_VkFormat(attachment_format), resolve_loc.Fields().c_str(),
                                         string_VkFormatFeatureFlags2(format_features).c_str());
                    }
                }

                if ((subpass.flags & VK_SUBPASS_DESCRIPTION_CUSTOM_RESOLVE_BIT_EXT) != 0) {
                    const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-flags-04907" : "VUID-VkSubpassDescription-flags-03341";
                    skip |= LogError(vuid, device, resolve_loc,
                                     "contains a reference to attachment %" PRIu32 " instead of being VK_ATTACHMENT_UNUSED.",
                                     attachment_ref.attachment);
                }
            }
        }

        if (subpass.pDepthStencilAttachment && subpass.pDepthStencilAttachment->attachment != VK_ATTACHMENT_UNUSED) {
            const uint32_t attachment = subpass.pDepthStencilAttachment->attachment;
            const VkImageLayout image_layout = subpass.pDepthStencilAttachment->layout;
            const Location ds_loc = subpass_loc.dot(Field::pDepthStencilAttachment);
            const Location attachment_loc = create_info_loc.dot(Field::pAttachments, attachment);

            skip |= ValidateAttachmentIndex(attachment, create_info.attachmentCount, ds_loc);

            const VkImageLayout attachment_layout = subpass.pDepthStencilAttachment->layout;
            if (IsValueIn(attachment_layout,
                          {VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL})) {
                const char* vuid =
                    use_rp2 ? "VUID-VkSubpassDescription2-attachment-06915" : "VUID-VkSubpassDescription-attachment-06915";
                skip |= LogError(vuid, device, ds_loc.dot(Field::layout), "(%s) must not be used for a depth/stencil attachment.",
                                 string_VkImageLayout(attachment_layout));
            }

            if (use_rp2 && IsValueIn(attachment_layout,
                                     {VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL})) {
                if (vku::FindStructInPNextChain<VkAttachmentReferenceStencilLayout>(subpass.pDepthStencilAttachment->pNext)) {
                    const char* vuid = "VUID-VkSubpassDescription2-attachment-06251";
                    skip |= LogError(vuid, device, ds_loc.dot(Field::layout),
                                     "(%s) must not be used for a depth/stencil attachment when its pNext chain includes "
                                     "VkAttachmentReferenceStencilLayout.",
                                     string_VkImageLayout(attachment_layout));
                }
            }

            if (fragment_density_map_info) {
                const auto& fdm_attachment_index = fragment_density_map_info->fragmentDensityMapAttachment.attachment;
                if ((fdm_attachment_index != VK_ATTACHMENT_UNUSED) && (attachment == fdm_attachment_index)) {
                    skip |= LogError("VUID-VkRenderPassFragmentDensityMapCreateInfoEXT-fragmentDensityMapAttachment-02548", device,
                                     ds_loc,
                                     "is also referenced by "
                                     "VkRenderPassFragmentDensityMapCreateInfoEXT::fragmentDensityMapAttachment");
                }
            }

            // safe to dereference pCreateInfo->pAttachments[]
            if (attachment < create_info.attachmentCount) {
                const auto& depth_stencil_attachment = create_info.pAttachments[attachment];
                const VkFormat attachment_format = depth_stencil_attachment.format;
                skip |= ValidateAttachmentReference(*subpass.pDepthStencilAttachment, ds_loc);
                skip |= AddAttachmentUse(attachment_uses, attachment_layouts, attachment, ATTACHMENT_DEPTH, image_layout, ds_loc);

                if (attach_first_use[attachment]) {
                    skip |= ValidateLayoutVsAttachmentDescription(image_layout, attachment, depth_stencil_attachment,
                                                                  ds_loc.dot(Field::layout));
                }
                attach_first_use[attachment] = false;

                const VkFormatFeatureFlags2 format_features = GetPotentialFormatFeatures(attachment_format);
                if ((format_features & VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
                    const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-pDepthStencilAttachment-02900"
                                               : "VUID-VkSubpassDescription-pDepthStencilAttachment-02650";
                    skip |= LogError(vuid, device, attachment_loc.dot(Field::format),
                                     "%s (referenced by %s) doesn't support "
                                     "VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT\n(supported features: %s).",
                                     string_VkFormat(attachment_format), ds_loc.Fields().c_str(),
                                     string_VkFormatFeatureFlags2(format_features).c_str());
                }

                if (use_rp2 && enabled_features.multisampledRenderToSingleSampled && ms_render_to_single_sample &&
                    ms_render_to_single_sample->multisampledRenderToSingleSampledEnable) {
                    const auto depth_stencil_sample_count = depth_stencil_attachment.samples;
                    if ((depth_stencil_sample_count == VK_SAMPLE_COUNT_1_BIT) &&
                        (!subpass_depth_stencil_resolve ||
                         (subpass_depth_stencil_resolve->pDepthStencilResolveAttachment != VK_NULL_HANDLE &&
                          subpass_depth_stencil_resolve->pDepthStencilResolveAttachment->attachment != VK_ATTACHMENT_UNUSED))) {
                        std::ostringstream message;
                        message << "has a VkMultisampledRenderToSingleSampledInfoEXT struct in its "
                                   "VkSubpassDescription2 pNext chain with multisampledRenderToSingleSampledEnable set to "
                                   "VK_TRUE and pDepthStencilAttachment has a sample count of VK_SAMPLE_COUNT_1_BIT ";
                        if (!subpass_depth_stencil_resolve) {
                            message << "but there is no VkSubpassDescriptionDepthStencilResolve in the pNext chain of "
                                       "the VkSubpassDescription2 struct for this subpass";
                        } else {
                            message << "but the pDepthStencilResolveAttachment member of the "
                                       "VkSubpassDescriptionDepthStencilResolve in the pNext chain of "
                                       "the VkSubpassDescription2 struct for this subpass is not NULL, and its attachment "
                                       "is not VK_ATTACHMENT_UNUSED";
                        }
                        message << "\n" << PrintPNextChain(Struct::VkSubpassDescription2, subpass.pNext);
                        skip |=
                            LogError("VUID-VkSubpassDescription2-pNext-06871", device, subpass_loc, "%s", message.str().c_str());
                    }
                    if (subpass_depth_stencil_resolve) {
                        if (subpass_depth_stencil_resolve->depthResolveMode == VK_RESOLVE_MODE_NONE &&
                            subpass_depth_stencil_resolve->stencilResolveMode == VK_RESOLVE_MODE_NONE) {
                            skip |= LogError(
                                "VUID-VkSubpassDescriptionDepthStencilResolve-pNext-06873", device,
                                subpass_loc.pNext(Struct::VkSubpassDescriptionDepthStencilResolve, Field::depthResolveMode),
                                "and stencilResolveMode are VK_RESOLVE_MODE_NONE, and "
                                "VkMultisampledRenderToSingleSampledInfoEXT::multisampledRenderToSingleSampledEnable was set to "
                                "VK_TRUE.");
                        }
                        if (vkuFormatHasDepth(attachment_format)) {
                            if (subpass_depth_stencil_resolve->depthResolveMode != VK_RESOLVE_MODE_NONE &&
                                !(subpass_depth_stencil_resolve->depthResolveMode &
                                  phys_dev_props_core12.supportedDepthResolveModes)) {
                                skip |= LogError(
                                    "VUID-VkSubpassDescriptionDepthStencilResolve-pNext-06874", device,
                                    subpass_loc.pNext(Struct::VkSubpassDescriptionDepthStencilResolve, Field::depthResolveMode),
                                    "(%s) is not supported in supportedDepthResolveModes (%s), and %s is %s, and "
                                    "VkMultisampledRenderToSingleSampledInfoEXT::multisampledRenderToSingleSampledEnable was "
                                    "set to VK_TRUE.",
                                    string_VkResolveModeFlagBits(subpass_depth_stencil_resolve->depthResolveMode),
                                    string_VkResolveModeFlags(phys_dev_props_core12.supportedDepthResolveModes).c_str(),
                                    attachment_loc.dot(Field::format).Fields().c_str(), string_VkFormat(attachment_format));
                            }
                        }
                        if (vkuFormatHasStencil(attachment_format)) {
                            if (subpass_depth_stencil_resolve->stencilResolveMode != VK_RESOLVE_MODE_NONE &&
                                !(subpass_depth_stencil_resolve->stencilResolveMode &
                                  phys_dev_props_core12.supportedStencilResolveModes)) {
                                skip |= LogError(
                                    "VUID-VkSubpassDescriptionDepthStencilResolve-pNext-06875", device,
                                    subpass_loc.pNext(Struct::VkSubpassDescriptionDepthStencilResolve, Field::stencilResolveMode),
                                    "(%s) is not supported in supportedStencilResolveModes (%s), and %s is %s, and "
                                    "VkMultisampledRenderToSingleSampledInfoEXT::multisampledRenderToSingleSampledEnable was "
                                    "set to VK_TRUE.",
                                    string_VkResolveModeFlagBits(subpass_depth_stencil_resolve->stencilResolveMode),
                                    string_VkResolveModeFlags(phys_dev_props_core12.supportedStencilResolveModes).c_str(),
                                    attachment_loc.dot(Field::format).Fields().c_str(), string_VkFormat(attachment_format));
                            }
                        }
                        if (vkuFormatIsDepthAndStencil(attachment_format)) {
                            if (phys_dev_props_core12.independentResolve == VK_FALSE &&
                                phys_dev_props_core12.independentResolveNone == VK_FALSE &&
                                (subpass_depth_stencil_resolve->stencilResolveMode !=
                                 subpass_depth_stencil_resolve->depthResolveMode)) {
                                skip |= LogError(
                                    "VUID-VkSubpassDescriptionDepthStencilResolve-pNext-06876", device,
                                    subpass_loc.pNext(Struct::VkSubpassDescriptionDepthStencilResolve, Field::depthResolveMode),
                                    "(%s) is different from stencilResolveMode (%s), and %s is %s, and "
                                    "VkMultisampledRenderToSingleSampledInfoEXT::multisampledRenderToSingleSampledEnable was "
                                    "set to VK_TRUE.",
                                    string_VkResolveModeFlagBits(subpass_depth_stencil_resolve->depthResolveMode),
                                    string_VkResolveModeFlagBits(subpass_depth_stencil_resolve->stencilResolveMode),
                                    attachment_loc.dot(Field::format).Fields().c_str(), string_VkFormat(attachment_format));
                            }
                            if (phys_dev_props_core12.independentResolve == VK_FALSE &&
                                phys_dev_props_core12.independentResolveNone == VK_TRUE &&
                                ((subpass_depth_stencil_resolve->stencilResolveMode !=
                                  subpass_depth_stencil_resolve->depthResolveMode) &&
                                 ((subpass_depth_stencil_resolve->depthResolveMode != VK_RESOLVE_MODE_NONE) &&
                                  (subpass_depth_stencil_resolve->stencilResolveMode != VK_RESOLVE_MODE_NONE)))) {
                                skip |= LogError(
                                    "VUID-VkSubpassDescriptionDepthStencilResolve-pNext-06877", device,
                                    subpass_loc.pNext(Struct::VkSubpassDescriptionDepthStencilResolve, Field::depthResolveMode),
                                    "(%s) is different from stencilResolveMode (%s), and %s is %s, and "
                                    "VkMultisampledRenderToSingleSampledInfoEXT::multisampledRenderToSingleSampledEnable was "
                                    "set to VK_TRUE.",
                                    string_VkResolveModeFlagBits(subpass_depth_stencil_resolve->depthResolveMode),
                                    string_VkResolveModeFlagBits(subpass_depth_stencil_resolve->stencilResolveMode),
                                    attachment_loc.dot(Field::format).Fields().c_str(), string_VkFormat(attachment_format));
                            }
                        }
                    }
                }

                if (IsImageLayoutDepthOnly(subpass.pDepthStencilAttachment->layout)) {
                    if (vku::FindStructInPNextChain<VkAttachmentReferenceStencilLayout>(subpass.pDepthStencilAttachment->pNext) ==
                        nullptr) {
                        if (vkuFormatIsDepthAndStencil(attachment_format)) {
                            skip |=
                                LogError("VUID-VkRenderPassCreateInfo2-attachment-06244", device, attachment_loc.dot(Field::format),
                                         "(%s) has both depth and stencil components (referenced by %s).",
                                         string_VkFormat(attachment_format), ds_loc.Fields().c_str());
                        }
                    }
                    if (vkuFormatIsStencilOnly(attachment_format)) {
                        skip |= LogError("VUID-VkRenderPassCreateInfo2-attachment-06246", device, attachment_loc.dot(Field::format),
                                         "(%s) only has a stencil component (referenced by %s).",
                                         string_VkFormat(attachment_format), ds_loc.Fields().c_str());
                    }
                }

                if (IsImageLayoutStencilOnly(subpass.pDepthStencilAttachment->layout)) {
                    if (!vkuFormatIsStencilOnly(attachment_format)) {
                        skip |= LogError("VUID-VkRenderPassCreateInfo2-attachment-06245", device, attachment_loc.dot(Field::format),
                                         "(%s) does not only have a stencil component (referenced by %s).",
                                         string_VkFormat(attachment_format), ds_loc.Fields().c_str());
                    }
                }
            }
        }

        uint32_t last_sample_count_attachment = VK_ATTACHMENT_UNUSED;
        for (uint32_t j = 0; j < subpass.colorAttachmentCount; ++j) {
            auto const& attachment_ref = subpass.pColorAttachments[j];
            const uint32_t attachment_index = attachment_ref.attachment;
            const Location color_loc = subpass_loc.dot(Field::pColorAttachments, j);
            if (attachment_index != VK_ATTACHMENT_UNUSED) {
                const Location attachment_loc = create_info_loc.dot(Field::pAttachments, attachment_index);
                skip |= ValidateAttachmentIndex(attachment_index, create_info.attachmentCount, color_loc);

                const VkImageLayout attachment_layout = attachment_ref.layout;
                if (IsValueIn(attachment_layout,
                              {VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL})) {
                    const char* vuid =
                        use_rp2 ? "VUID-VkSubpassDescription2-attachment-06913" : "VUID-VkSubpassDescription-attachment-06913";
                    skip |= LogError(vuid, device, color_loc.dot(Field::layout), "(%s) must not be used for a color attachment.",
                                     string_VkImageLayout(attachment_layout));
                }
                if (IsValueIn(attachment_layout, {VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL,
                                                  VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL})) {
                    const char* vuid =
                        use_rp2 ? "VUID-VkSubpassDescription2-attachment-06916" : "VUID-VkSubpassDescription-attachment-06916";
                    skip |= LogError(vuid, device, color_loc.dot(Field::layout), "(%s) must not be used for a color attachment.",
                                     string_VkImageLayout(attachment_layout));
                }
                if (IsValueIn(attachment_layout,
                              {VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
                               VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL})) {
                    const char* vuid =
                        use_rp2 ? "VUID-VkSubpassDescription2-attachment-06919" : "VUID-VkSubpassDescription-attachment-06919";
                    skip |= LogError(vuid, device, color_loc.dot(Field::layout), "(%s) must not be used for a color attachment.",
                                     string_VkImageLayout(attachment_layout));
                }
                if (attachment_layout == VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL) {
                    const char* vuid =
                        use_rp2 ? "VUID-VkSubpassDescription2-attachment-06922" : "VUID-VkSubpassDescription-attachment-06922";
                    skip |= LogError(vuid, device, color_loc.dot(Field::layout), "(%s) must not be used for a color attachment.",
                                     string_VkImageLayout(attachment_layout));
                }

                if (fragment_density_map_info) {
                    const auto& fdm_attachment_index = fragment_density_map_info->fragmentDensityMapAttachment.attachment;
                    if ((fdm_attachment_index != VK_ATTACHMENT_UNUSED) && (attachment_index == fdm_attachment_index)) {
                        skip |= LogError("VUID-VkRenderPassFragmentDensityMapCreateInfoEXT-fragmentDensityMapAttachment-02548",
                                         device, color_loc,
                                         "is also referenced by "
                                         "VkRenderPassFragmentDensityMapCreateInfoEXT::fragmentDensityMapAttachment");
                    }
                }

                // safe to dereference pCreateInfo->pAttachments[]
                if (attachment_index < create_info.attachmentCount) {
                    const VkAttachmentDescription2& attachment_description = create_info.pAttachments[attachment_index];
                    const VkFormat attachment_format = attachment_description.format;
                    skip |= ValidateAttachmentReference(attachment_ref, color_loc);
                    skip |= AddAttachmentUse(attachment_uses, attachment_layouts, attachment_index, ATTACHMENT_COLOR,
                                             attachment_ref.layout, color_loc);

                    VkSampleCountFlagBits current_sample_count = attachment_description.samples;
                    if (use_rp2 && enabled_features.multisampledRenderToSingleSampled && ms_render_to_single_sample &&
                        ms_render_to_single_sample->multisampledRenderToSingleSampledEnable) {
                        if (current_sample_count != VK_SAMPLE_COUNT_1_BIT &&
                            current_sample_count != ms_render_to_single_sample->rasterizationSamples) {
                            skip |= LogError("VUID-VkSubpassDescription2-pNext-06870", device,
                                             create_info_loc.pNext(Struct::VkMultisampledRenderToSingleSampledInfoEXT,
                                                                   Field::rasterizationSamples),
                                             "(%s) doesn't match %s (%s) (referenced by %s).",
                                             string_VkSampleCountFlagBits(ms_render_to_single_sample->rasterizationSamples),
                                             attachment_loc.dot(Field::samples).Fields().c_str(),
                                             string_VkSampleCountFlagBits(current_sample_count), color_loc.Fields().c_str());
                        }
                    }
                    if (last_sample_count_attachment != VK_ATTACHMENT_UNUSED) {
                        if (!IsMixSamplingSupported()) {
                            VkSampleCountFlagBits last_sample_count =
                                create_info.pAttachments[subpass.pColorAttachments[last_sample_count_attachment].attachment]
                                    .samples;
                            if (current_sample_count != last_sample_count) {
                                const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-multisampledRenderToSingleSampled-06872"
                                                           : "VUID-VkSubpassDescription-pColorAttachments-09430";
                                skip |= LogError(vuid, device, attachment_loc.dot(Field::samples),
                                                 "is %s, but the pColorAttachments[%" PRIu32 "] has sample count %s.",
                                                 string_VkSampleCountFlagBits(current_sample_count), last_sample_count_attachment,
                                                 string_VkSampleCountFlagBits(last_sample_count));
                            }
                        }
                    }
                    last_sample_count_attachment = j;

                    if (subpass.pResolveAttachments && subpass.pResolveAttachments[j].attachment != VK_ATTACHMENT_UNUSED &&
                        current_sample_count == VK_SAMPLE_COUNT_1_BIT && !enabled_features.externalFormatResolve) {
                        const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-externalFormatResolve-09338"
                                                   : "VUID-VkSubpassDescription-pResolveAttachments-00848";
                        skip |= LogError(vuid, device, attachment_loc.dot(Field::samples), "is VK_SAMPLE_COUNT_1_BIT.");
                    }

                    if (subpass.pDepthStencilAttachment && subpass.pDepthStencilAttachment->attachment != VK_ATTACHMENT_UNUSED &&
                        subpass.pDepthStencilAttachment->attachment < create_info.attachmentCount) {
                        const auto depth_stencil_sample_count =
                            create_info.pAttachments[subpass.pDepthStencilAttachment->attachment].samples;

                        if (IsExtEnabled(extensions.vk_amd_mixed_attachment_samples) ||
                            IsExtEnabled(extensions.vk_nv_framebuffer_mixed_samples)) {
                            if (current_sample_count > depth_stencil_sample_count) {
                                const char* vuid =
                                    use_rp2 ? "VUID-VkSubpassDescription2-None-09456" : "VUID-VkSubpassDescription-None-09431";
                                skip |= LogError(vuid, device, attachment_loc.dot(Field::samples),
                                                 "(%s) (referenced by %s) is larger than pCreateInfo->pAttachments[%" PRIu32
                                                 "].samples (%s) (referenced by %s).",
                                                 string_VkSampleCountFlagBits(current_sample_count), color_loc.Fields().c_str(),
                                                 subpass.pDepthStencilAttachment->attachment,
                                                 string_VkSampleCountFlagBits(depth_stencil_sample_count),
                                                 subpass_loc.dot(Field::pDepthStencilAttachment).Fields().c_str());

                                break;
                            }
                        }

                        if (!IsMixSamplingSupported() && current_sample_count != depth_stencil_sample_count) {
                            const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-multisampledRenderToSingleSampled-06872"
                                                       : "VUID-VkSubpassDescription-pDepthStencilAttachment-01418";
                            skip |= LogError(vuid, device, attachment_loc.dot(Field::samples),
                                             "(%s) (referenced by %s) is different from pCreateInfo->pAttachments[%" PRIu32
                                             "].samples (%s) (referenced by %s).",
                                             string_VkSampleCountFlagBits(current_sample_count), color_loc.Fields().c_str(),
                                             subpass.pDepthStencilAttachment->attachment,
                                             string_VkSampleCountFlagBits(depth_stencil_sample_count),
                                             subpass_loc.dot(Field::pDepthStencilAttachment).Fields().c_str());
                            break;
                        }
                    }

                    const VkFormatFeatureFlags2 format_features = GetPotentialFormatFeatures(attachment_format);
                    // Can be VK_FORMAT_UNDEFINED with VK_ANDROID_external_format_resolve
                    if ((format_features & VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BIT) == 0 &&
                        attachment_format != VK_FORMAT_UNDEFINED) {
                        if (!enabled_features.linearColorAttachment) {
                            const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-pColorAttachments-02898"
                                                       : "VUID-VkSubpassDescription-pColorAttachments-02648";
                            skip |= LogError(vuid, device, attachment_loc.dot(Field::format),
                                             "(%s) (referenced by %s) doesn't support "
                                             "VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BIT\n(supported features: %s)",
                                             string_VkFormat(attachment_format), color_loc.Fields().c_str(),
                                             string_VkFormatFeatureFlags2(format_features).c_str());
                        } else if ((format_features & VK_FORMAT_FEATURE_2_LINEAR_COLOR_ATTACHMENT_BIT_NV) == 0) {
                            const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-linearColorAttachment-06500"
                                                       : "VUID-VkSubpassDescription-linearColorAttachment-06497";
                            skip |= LogError(vuid, device, attachment_loc.dot(Field::format),
                                             "(%s) (referenced by %s) doesn't support "
                                             "VK_FORMAT_FEATURE_2_LINEAR_COLOR_ATTACHMENT_BIT_NV\n(supported features: %s)",
                                             string_VkFormat(attachment_format), color_loc.Fields().c_str(),
                                             string_VkFormatFeatureFlags2(format_features).c_str());
                        }
                    }

                    if (attach_first_use[attachment_index]) {
                        skip |= ValidateLayoutVsAttachmentDescription(subpass.pColorAttachments[j].layout, attachment_index,
                                                                      attachment_description, color_loc.dot(Field::layout));
                    }
                    attach_first_use[attachment_index] = false;
                }
            }

            if (subpass_performs_resolve && subpass.pResolveAttachments[j].attachment != VK_ATTACHMENT_UNUSED &&
                subpass.pResolveAttachments[j].attachment < create_info.attachmentCount) {
                auto const& resolve_attachment_ref = subpass.pResolveAttachments[j];
                const uint32_t resolve_attachment_index = resolve_attachment_ref.attachment;
                const auto& resolve_desc = create_info.pAttachments[resolve_attachment_index];
                const Location& resolve_loc = subpass_loc.dot(Field::pResolveAttachments, j);
                if (enabled_features.externalFormatResolve && resolve_desc.format == VK_FORMAT_UNDEFINED) {
                    if (attachment_index == VK_ATTACHMENT_UNUSED) {
                        if (!device_state->android_external_format_resolve_null_color_attachment_prop) {
                            skip |= LogError("VUID-VkSubpassDescription2-nullColorAttachmentWithExternalFormatResolve-09336",
                                             device, resolve_loc.dot(Field::attachment),
                                             "is %" PRIu32 ", pAttachments[%" PRIu32
                                             "].format is VK_FORMAT_UNDEFINED, nullColorAttachmentWithExternalFormatResolve is "
                                             "VK_FALSE, but %s is VK_ATTACHMENT_UNUSED.",
                                             resolve_attachment_index, resolve_attachment_index,
                                             color_loc.dot(Field::attachment).Fields().c_str());
                        }

                    } else {
                        if (device_state->android_external_format_resolve_null_color_attachment_prop) {
                            skip |= LogError("VUID-VkSubpassDescription2-nullColorAttachmentWithExternalFormatResolve-09337",
                                             device, resolve_loc.dot(Field::attachment),
                                             "is %" PRIu32 ", pAttachments[%" PRIu32
                                             "].format is VK_FORMAT_UNDEFINED, nullColorAttachmentWithExternalFormatResolve is "
                                             "VK_TRUE, but %s is %" PRIu32 ".",
                                             resolve_attachment_index, resolve_attachment_index,
                                             color_loc.dot(Field::attachment).Fields().c_str(), attachment_index);
                        }

                        if (attachment_index < create_info.attachmentCount &&
                            create_info.pAttachments[attachment_index].samples != VK_SAMPLE_COUNT_1_BIT) {
                            const auto& color_desc = create_info.pAttachments[attachment_index];
                            skip |= LogError("VUID-VkSubpassDescription2-externalFormatResolve-09345", device,
                                             create_info_loc.dot(Field::pAttachments, attachment_index).dot(Field::samples),
                                             "is %s (referenced by %s).", string_VkSampleCountFlagBits(color_desc.samples),
                                             color_loc.Fields().c_str());
                        }
                    }

                    if (subpass.colorAttachmentCount != 1) {
                        skip |= LogError("VUID-VkSubpassDescription2-externalFormatResolve-09344", device,
                                         resolve_loc.dot(Field::attachment),
                                         "is %" PRIu32 ", pAttachments[%" PRIu32
                                         "].format is VK_FORMAT_UNDEFINED, but colorAttachmentCount is %" PRIu32 ".",
                                         resolve_attachment_index, resolve_attachment_index, subpass.colorAttachmentCount);
                        // if this is more then 1, will spam for every instance so just break loop
                        break;
                    }
                    if (subpass.viewMask != 0) {
                        skip |= LogError("VUID-VkSubpassDescription2-externalFormatResolve-09346", device,
                                         resolve_loc.dot(Field::attachment),
                                         "is %" PRIu32 ", pAttachments[%" PRIu32
                                         "].format is VK_FORMAT_UNDEFINED, but viewMask is 0x%" PRIx32 ".",
                                         resolve_attachment_index, resolve_attachment_index, subpass.viewMask);
                    }

                    for (uint32_t k = 0; k < subpass.inputAttachmentCount; ++k) {
                        const uint32_t input_attachment_index = subpass.pInputAttachments[k].attachment;
                        if (input_attachment_index == VK_ATTACHMENT_UNUSED) {
                            continue;
                        }
                        const VkImageAspectFlags input_aspect_mask = subpass.pInputAttachments[k].aspectMask;
                        if (input_attachment_index == resolve_attachment_index && IsAnyPlaneAspect(input_aspect_mask)) {
                            skip |= LogError("VUID-VkSubpassDescription2-externalFormatResolve-09348", device,
                                             resolve_loc.dot(Field::attachment),
                                             "is %" PRIu32 " (also referenced by pInputAttachments[%" PRIu32
                                             "]), but pInputAttachments[%" PRIu32 "].aspectMask is %s.",
                                             resolve_attachment_index, k, k, string_VkImageAspectFlags(input_aspect_mask).c_str());
                        } else if (input_attachment_index == attachment_index && IsAnyPlaneAspect(input_aspect_mask)) {
                            skip |= LogError("VUID-VkSubpassDescription2-externalFormatResolve-09348", device,
                                             color_loc.dot(Field::attachment),
                                             "is %" PRIu32 " (also referenced by pInputAttachments[%" PRIu32
                                             "]), but pInputAttachments[%" PRIu32 "].aspectMask is %s.",
                                             attachment_index, k, k, string_VkImageAspectFlags(input_aspect_mask).c_str());
                        }
                    }

                    const auto* fragment_shading_rate_info =
                        vku::FindStructInPNextChain<VkFragmentShadingRateAttachmentInfoKHR>(create_info.pNext);
                    if (fragment_shading_rate_info && fragment_shading_rate_info->pFragmentShadingRateAttachment &&
                        fragment_shading_rate_info->pFragmentShadingRateAttachment->attachment != VK_ATTACHMENT_UNUSED) {
                        skip |= LogError(
                            "VUID-VkSubpassDescription2-externalFormatResolve-09347", device,
                            create_info_loc
                                .pNext(Struct::VkFragmentShadingRateAttachmentInfoKHR, Field::pFragmentShadingRateAttachment)
                                .dot(Field::attachment),
                            "is %" PRIu32 ".", fragment_shading_rate_info->pFragmentShadingRateAttachment->attachment);
                    }

                    if (fragment_density_map_info &&
                        fragment_density_map_info->fragmentDensityMapAttachment.attachment != VK_ATTACHMENT_UNUSED) {
                        skip |= LogError(
                            "VUID-VkRenderPassCreateInfo2-pResolveAttachments-09331", device,
                            create_info_loc.dot(Field::pAttachments, resolve_attachment_index).dot(Field::format),
                            "is VK_FORMAT_UNDEFINED (referenced by %s) but %s is %" PRIu32 ".", resolve_loc.Fields().c_str(),
                            create_info_loc
                                .pNext(Struct::VkRenderPassFragmentDensityMapCreateInfoEXT, Field::fragmentDensityMapAttachment)
                                .dot(Field::attachment)
                                .Fields()
                                .c_str(),
                            fragment_density_map_info->fragmentDensityMapAttachment.attachment);
                    }
                } else if (attachment_index == VK_ATTACHMENT_UNUSED) {
                    const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-externalFormatResolve-09335"
                                               : "VUID-VkSubpassDescription-pResolveAttachments-00847";
                    skip |= LogError(vuid, device, resolve_loc.dot(Field::attachment),
                                     "is %" PRIu32 ", but %s is VK_ATTACHMENT_UNUSED.", resolve_attachment_index,
                                     color_loc.dot(Field::attachment).Fields().c_str());
                } else if (attachment_index < create_info.attachmentCount) {
                    const auto& color_desc = create_info.pAttachments[attachment_index];
                    if (color_desc.format != resolve_desc.format) {
                        const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-externalFormatResolve-09339"
                                                   : "VUID-VkSubpassDescription-pResolveAttachments-00850";
                        skip |= LogError(
                            vuid, device, create_info_loc.dot(Field::pAttachments, attachment_index).dot(Field::format),
                            "(%s) (referenced by %s) is different than pAttachments[%" PRIu32 "].format (%s) (referenced by %s).",
                            string_VkFormat(color_desc.format), color_loc.Fields().c_str(), resolve_attachment_index,
                            string_VkFormat(resolve_desc.format), resolve_loc.Fields().c_str());
                    }
                }
            }
        }

        if (use_rp2 && enabled_features.multisampledRenderToSingleSampled && ms_render_to_single_sample) {
            if (ms_render_to_single_sample->rasterizationSamples == VK_SAMPLE_COUNT_1_BIT) {
                skip |= LogError("VUID-VkMultisampledRenderToSingleSampledInfoEXT-rasterizationSamples-06878", device,
                                 subpass_loc.pNext(Struct::VkMultisampledRenderToSingleSampledInfoEXT, Field::rasterizationSamples),
                                 "is VK_SAMPLE_COUNT_1_BIT, which is not allowed.");
            }
        }
    }
    return skip;
}

bool CoreChecks::ValidateRenderPassDAG(const VkRenderPassCreateInfo2& create_info, const Location& create_info_loc) const {
    bool skip = false;
    const char* vuid;
    const bool use_rp2 = create_info_loc.function != Func::vkCreateRenderPass;

    for (uint32_t i = 0; i < create_info.dependencyCount; ++i) {
        const Location dependencies_loc = create_info_loc.dot(Field::pDependencies, i);
        const VkSubpassDependency2& dependency = create_info.pDependencies[i];

        // The first subpass here serves as a good proxy for "is multiview enabled" - since all view masks need to be non-zero if
        // any are, which enables multiview.
        if (use_rp2 && (dependency.dependencyFlags & VK_DEPENDENCY_VIEW_LOCAL_BIT) && (create_info.pSubpasses[0].viewMask == 0)) {
            skip |= LogError("VUID-VkRenderPassCreateInfo2-viewMask-03059", device, dependencies_loc,
                             "specifies the VK_DEPENDENCY_VIEW_LOCAL_BIT, but multiview is not enabled for this render pass.");
        } else if (use_rp2 && !(dependency.dependencyFlags & VK_DEPENDENCY_VIEW_LOCAL_BIT) && dependency.viewOffset != 0) {
            skip |= LogError("VUID-VkSubpassDependency2-dependencyFlags-03092", device, dependencies_loc,
                             "does not specify VK_DEPENDENCY_VIEW_LOCAL_BIT, but specifies a view offset of %" PRId32 ".",
                             dependency.viewOffset);
        } else if (dependency.srcSubpass == VK_SUBPASS_EXTERNAL || dependency.dstSubpass == VK_SUBPASS_EXTERNAL) {
            if (dependency.srcSubpass == dependency.dstSubpass) {
                vuid = use_rp2 ? "VUID-VkSubpassDependency2-srcSubpass-03085" : "VUID-VkSubpassDependency-srcSubpass-00865";
                skip |= LogError(vuid, device, dependencies_loc, "srcSubpass and dstSubpass are both VK_SUBPASS_EXTERNAL.");
            } else if (dependency.dependencyFlags & VK_DEPENDENCY_VIEW_LOCAL_BIT) {
                if (dependency.srcSubpass == VK_SUBPASS_EXTERNAL) {
                    vuid = "VUID-VkSubpassDependency-dependencyFlags-02520";
                } else {  // dependency.dstSubpass == VK_SUBPASS_EXTERNAL
                    vuid = "VUID-VkSubpassDependency-dependencyFlags-02521";
                }
                if (use_rp2) {
                    // Create render pass 2 distinguishes between source and destination external dependencies.
                    if (dependency.srcSubpass == VK_SUBPASS_EXTERNAL) {
                        vuid = "VUID-VkSubpassDependency2-dependencyFlags-03090";
                    } else {
                        vuid = "VUID-VkSubpassDependency2-dependencyFlags-03091";
                    }
                }
                skip |= LogError(vuid, device, dependencies_loc,
                                 "specifies an external dependency but also specifies VK_DEPENDENCY_VIEW_LOCAL_BIT.");
            }
        } else if (dependency.srcSubpass > dependency.dstSubpass) {
            vuid = use_rp2 ? "VUID-VkSubpassDependency2-srcSubpass-03084" : "VUID-VkSubpassDependency-srcSubpass-00864";
            skip |= LogError(vuid, device, dependencies_loc,
                             "specifies a dependency from a later subpass (%" PRIu32 ") to an earlier subpass (%" PRIu32
                             "), which is "
                             "disallowed to prevent cyclic dependencies.",
                             dependency.srcSubpass, dependency.dstSubpass);
        } else if (dependency.srcSubpass == dependency.dstSubpass) {
            if (dependency.viewOffset != 0) {
                vuid = use_rp2 ? "VUID-VkSubpassDependency2-viewOffset-02530" : "VUID-VkRenderPassCreateInfo-pNext-01930";
                skip |=
                    LogError(vuid, device, dependencies_loc,
                             "specifies a self-dependency but has a non-zero view offset of %" PRIu32 "", dependency.viewOffset);
            } else if ((dependency.dependencyFlags | VK_DEPENDENCY_VIEW_LOCAL_BIT) != dependency.dependencyFlags &&
                       CountSetBits(create_info.pSubpasses[dependency.srcSubpass].viewMask) > 1) {
                vuid = use_rp2 ? "VUID-VkRenderPassCreateInfo2-pDependencies-03060" : "VUID-VkSubpassDependency-srcSubpass-00872";
                skip |= LogError(vuid, device, dependencies_loc,
                                 "specifies a self-dependency for subpass %" PRIu32 " with a viewMask 0x%" PRIx32
                                 ", but does not "
                                 "specify VK_DEPENDENCY_VIEW_LOCAL_BIT.",
                                 dependency.srcSubpass, create_info.pSubpasses[dependency.srcSubpass].viewMask);
            } else if (HasFramebufferStagePipelineStageFlags(dependency.srcStageMask) &&
                       HasNonFramebufferStagePipelineStageFlags(dependency.dstStageMask)) {
                vuid = use_rp2 ? "VUID-VkSubpassDependency2-srcSubpass-06810" : "VUID-VkSubpassDependency-srcSubpass-06809";
                skip |= LogError(vuid, device, dependencies_loc,
                                 "specifies a self-dependency from stage(s) that access framebuffer space %s to stage(s) that "
                                 "access non-framebuffer space %s.",
                                 string_VkPipelineStageFlags(dependency.srcStageMask).c_str(),
                                 string_VkPipelineStageFlags(dependency.dstStageMask).c_str());
            } else if (HasFramebufferStagePipelineStageFlags(dependency.srcStageMask) &&
                       HasFramebufferStagePipelineStageFlags(dependency.dstStageMask) &&
                       (HasNonFramebufferStagePipelineStageFlags(dependency.srcStageMask) == false) &&
                       (HasNonFramebufferStagePipelineStageFlags(dependency.dstStageMask) == false) &&
                       ((dependency.dependencyFlags & VK_DEPENDENCY_BY_REGION_BIT) == 0)) {
                vuid = use_rp2 ? "VUID-VkSubpassDependency2-srcSubpass-02245" : "VUID-VkSubpassDependency-srcSubpass-02243";
                skip |= LogError(vuid, device, dependencies_loc,
                                 "specifies a self-dependency for subpass %" PRIu32
                                 " with both stages including a "
                                 "framebuffer-space stage, but does not specify VK_DEPENDENCY_BY_REGION_BIT in dependencyFlags.",
                                 dependency.srcSubpass);
            }
        } else if ((dependency.srcSubpass < dependency.dstSubpass) &&
                   ((create_info.pSubpasses[dependency.srcSubpass].flags & VK_SUBPASS_DESCRIPTION_CUSTOM_RESOLVE_BIT_EXT) != 0)) {
            vuid = use_rp2 ? "VUID-VkSubpassDescription2-flags-04909" : "VUID-VkSubpassDescription-flags-03343";
            skip |= LogError(vuid, device, dependencies_loc,
                             "specifies that subpass %" PRIu32
                             " has a dependency on a later subpass "
                             "and includes VK_SUBPASS_DESCRIPTION_CUSTOM_RESOLVE_BIT_EXT subpass flags.",
                             dependency.srcSubpass);
        }
    }
    return skip;
}

bool CoreChecks::ValidateCreateRenderPass(const VkRenderPassCreateInfo2& create_info, const Location& loc) const {
    bool skip = false;
    const bool use_rp2 = loc.function != Func::vkCreateRenderPass;
    const Location create_info_loc = loc.dot(Field::pCreateInfo);

    skip |= ValidateRenderpassAttachmentUsage(create_info, create_info_loc);
    skip |= ValidateRenderPassDAG(create_info, create_info_loc);
    skip |= ValidateFragmentShadingRateAttachments(create_info, create_info_loc);
    skip |= ValidateFragmentDensityMapAttachments(create_info, create_info_loc);

    // Validate multiview correlation and view masks
    bool view_mask_zero = false;
    bool view_mask_non_zero = false;

    for (uint32_t i = 0; i < create_info.subpassCount; ++i) {
        const Location subpass_loc = create_info_loc.dot(Field::pSubpasses, i);
        const VkSubpassDescription2& subpass = create_info.pSubpasses[i];

        skip |= ValidateDepthStencilResolve(create_info, subpass, subpass_loc);
        skip |= ValidatePreserveAttachment(create_info, subpass, subpass_loc);

        if (subpass.viewMask != 0) {
            view_mask_non_zero = true;
            if (!enabled_features.multiview) {
                skip |= LogError("VUID-VkSubpassDescription2-multiview-06558", device, subpass_loc.dot(Field::viewMask),
                                 "is 0x%" PRIx32 ", but multiview feature is not enabled.", subpass.viewMask);
            }
            int highest_view_bit = MostSignificantBit(subpass.viewMask);
            if (highest_view_bit > 0 && static_cast<uint32_t>(highest_view_bit) >= phys_dev_props_core11.maxMultiviewViewCount) {
                skip |= LogError("VUID-VkSubpassDescription2-viewMask-06706", device, subpass_loc.dot(Field::viewMask),
                                 "highest bit (%" PRIu32
                                 ") is not less than VkPhysicalDeviceMultiviewProperties::maxMultiviewViewCount (%" PRIu32 ").",
                                 highest_view_bit, phys_dev_props_core11.maxMultiviewViewCount);
            }
        } else {
            view_mask_zero = true;
        }

        if ((subpass.flags & VK_SUBPASS_DESCRIPTION_PER_VIEW_POSITION_X_ONLY_BIT_NVX) != 0 &&
            (subpass.flags & VK_SUBPASS_DESCRIPTION_PER_VIEW_ATTRIBUTES_BIT_NVX) == 0) {
            const char* vuid = use_rp2 ? "VUID-VkSubpassDescription2-flags-03076" : "VUID-VkSubpassDescription-flags-00856";
            skip |= LogError(vuid, device, subpass_loc,
                             "The flags parameter of subpass description %" PRIu32
                             " includes "
                             "VK_SUBPASS_DESCRIPTION_PER_VIEW_POSITION_X_ONLY_BIT_NVX but does not also include "
                             "VK_SUBPASS_DESCRIPTION_PER_VIEW_ATTRIBUTES_BIT_NVX.",
                             i);
        }
    }

    if (use_rp2) {
        if (view_mask_non_zero && view_mask_zero) {
            skip |= LogError("VUID-VkRenderPassCreateInfo2-viewMask-03058", device, loc,
                             "Some view masks are non-zero whilst others are zero.");
        }

        if (view_mask_zero && create_info.correlatedViewMaskCount != 0) {
            skip |= LogError("VUID-VkRenderPassCreateInfo2-viewMask-03057", device, loc,
                             "Multiview is not enabled but correlation masks are still provided");
        }
    }
    uint32_t aggregated_cvms = 0;
    for (uint32_t i = 0; i < create_info.correlatedViewMaskCount; ++i) {
        if (aggregated_cvms & create_info.pCorrelatedViewMasks[i]) {
            const char* vuid = use_rp2 ? "VUID-VkRenderPassCreateInfo2-pCorrelatedViewMasks-03056"
                                       : "VUID-VkRenderPassMultiviewCreateInfo-pCorrelationMasks-00841";
            skip |= LogError(vuid, device, create_info_loc.dot(Field::pCorrelatedViewMasks, i),
                             "contains a previously appearing view bit.");
        }
        aggregated_cvms |= create_info.pCorrelatedViewMasks[i];
    }

    auto func_name = use_rp2 ? Func::vkCreateRenderPass2 : Func::vkCreateRenderPass;
    auto structure = use_rp2 ? Struct::VkSubpassDependency2 : Struct::VkSubpassDependency;
    for (uint32_t i = 0; i < create_info.dependencyCount; ++i) {
        auto const& dependency = create_info.pDependencies[i];
        const Location dependency_loc(func_name, structure, Field::pDependencies, i);
        skip |= ValidateSubpassDependency(dependency_loc, dependency);
    }
    return skip;
}

bool CoreChecks::PreCallValidateCreateRenderPass(VkDevice device, const VkRenderPassCreateInfo* pCreateInfo,
                                                 const VkAllocationCallbacks* pAllocator, VkRenderPass* pRenderPass,
                                                 const ErrorObject& error_obj) const {
    bool skip = false;
    skip |= ValidateDeviceQueueSupport(error_obj.location);
    // Handle extension structs from KHR_multiview and KHR_maintenance2 that can only be validated for RP1 (indices out of bounds)
    const VkRenderPassMultiviewCreateInfo* multiview_info =
        vku::FindStructInPNextChain<VkRenderPassMultiviewCreateInfo>(pCreateInfo->pNext);
    if (multiview_info) {
        if (multiview_info->subpassCount && multiview_info->subpassCount != pCreateInfo->subpassCount) {
            skip |= LogError("VUID-VkRenderPassCreateInfo-pNext-01928", device, error_obj.location,
                             "Subpass count is %" PRIu32 " but multiview info has a subpass count of %" PRIu32 ".",
                             pCreateInfo->subpassCount, multiview_info->subpassCount);
        } else if (multiview_info->dependencyCount && multiview_info->dependencyCount != pCreateInfo->dependencyCount) {
            skip |= LogError("VUID-VkRenderPassCreateInfo-pNext-01929", device, error_obj.location,
                             "Dependency count is %" PRIu32 " but multiview info has a dependency count of %" PRIu32 ".",
                             pCreateInfo->dependencyCount, multiview_info->dependencyCount);
        }
        bool all_zero = true;
        bool all_not_zero = true;
        for (uint32_t i = 0; i < multiview_info->subpassCount; ++i) {
            if (!enabled_features.multiview && multiview_info->pViewMasks[i] != 0) {
                skip |= LogError("VUID-VkRenderPassMultiviewCreateInfo-multiview-06555", device, error_obj.location,
                                 "multiview feature is not enabled, but "
                                 "VkRenderPassMultiviewCreateInfo::pViewMasks[%" PRIu32 "] is 0x%" PRIx32 ".",
                                 i, multiview_info->pViewMasks[i]);
            }
            all_zero &= multiview_info->pViewMasks[i] == 0;
            all_not_zero &= multiview_info->pViewMasks[i] != 0;
            if (MostSignificantBit(multiview_info->pViewMasks[i]) >=
                static_cast<int32_t>(phys_dev_props_core11.maxMultiviewViewCount)) {
                skip |= LogError("VUID-VkRenderPassMultiviewCreateInfo-pViewMasks-06697", device, error_obj.location,
                                 "Most significant bit (%d) in "
                                 "VkRenderPassMultiviewCreateInfo::pViewMasks[%" PRIu32 "] (0x%" PRIx32
                                 ") must be less than maxMultiviewViewCount (%" PRIu32 ").",
                                 MostSignificantBit(multiview_info->pViewMasks[i]), i, multiview_info->pViewMasks[i],
                                 phys_dev_props_core11.maxMultiviewViewCount);
            }
        }
        if (!all_zero && !all_not_zero) {
            skip |= LogError("VUID-VkRenderPassCreateInfo-pNext-02513", device, error_obj.location,
                             "elements of VkRenderPassMultiviewCreateInfo pViewMasks must all be either 0 or not 0.");
        }
        if (all_zero && multiview_info->correlationMaskCount != 0) {
            skip |= LogError("VUID-VkRenderPassCreateInfo-pNext-02515", device, error_obj.location,
                             "VkRenderPassMultiviewCreateInfo::correlationMaskCount is %" PRIu32
                             ", but all elements of pViewMasks are 0.",
                             multiview_info->correlationMaskCount);
        }
        for (uint32_t i = 0; i < pCreateInfo->dependencyCount; ++i) {
            if ((pCreateInfo->pDependencies[i].dependencyFlags & VK_DEPENDENCY_VIEW_LOCAL_BIT) == 0) {
                if (i < multiview_info->dependencyCount && multiview_info->pViewOffsets[i] != 0) {
                    skip |= LogError(
                        "VUID-VkRenderPassCreateInfo-pNext-02512", device,
                        error_obj.location.dot(Field::pCreateInfo).dot(Field::pDependencies, i).dot(Field::dependencyFlags),
                        "does not have VK_DEPENDENCY_VIEW_LOCAL_BIT bit set, but the corresponding "
                        "VkRenderPassMultiviewCreateInfo::pViewOffsets[%" PRIu32 "] is %" PRId32 ".",
                        i, multiview_info->pViewOffsets[i]);
                }
            } else if (all_zero) {
                skip |=
                    LogError("VUID-VkRenderPassCreateInfo-pNext-02514", device,
                             error_obj.location.dot(Field::pCreateInfo).dot(Field::pDependencies, i).dot(Field::dependencyFlags),
                             "contains VK_DEPENDENCY_VIEW_LOCAL_BIT bit, but all elements of pViewMasks are 0.");
            }
        }
    }
    const VkRenderPassInputAttachmentAspectCreateInfo* input_attachment_aspect_info =
        vku::FindStructInPNextChain<VkRenderPassInputAttachmentAspectCreateInfo>(pCreateInfo->pNext);
    if (input_attachment_aspect_info) {
        for (uint32_t i = 0; i < input_attachment_aspect_info->aspectReferenceCount; ++i) {
            uint32_t subpass = input_attachment_aspect_info->pAspectReferences[i].subpass;
            uint32_t attachment = input_attachment_aspect_info->pAspectReferences[i].inputAttachmentIndex;
            if (subpass >= pCreateInfo->subpassCount) {
                skip |= LogError("VUID-VkRenderPassCreateInfo-pNext-01926", device,
                                 error_obj.location.dot(Field::pCreateInfo)
                                     .pNext(Struct::VkRenderPassInputAttachmentAspectCreateInfo, Field::pAspectReferences, i)
                                     .dot(Field::subpass),
                                 "is %" PRIu32 " which is not less than pCreateInfo->subpassCount (%" PRIu32 ").", subpass,
                                 pCreateInfo->subpassCount);
            } else if (pCreateInfo->pSubpasses && attachment >= pCreateInfo->pSubpasses[subpass].inputAttachmentCount) {
                skip |= LogError("VUID-VkRenderPassCreateInfo-pNext-01927", device,
                                 error_obj.location.dot(Field::pCreateInfo)
                                     .pNext(Struct::VkRenderPassInputAttachmentAspectCreateInfo, Field::pAspectReferences, i)
                                     .dot(Field::inputAttachmentIndex),
                                 "is %" PRIu32 " which is not less than pCreateInfo->pSubpasses[%" PRIu32
                                 "].inputAttachmentCount (%" PRIu32 ").",
                                 attachment, subpass, pCreateInfo->pSubpasses[subpass].inputAttachmentCount);
            }
        }
    }

    if (!skip) {
        vku::safe_VkRenderPassCreateInfo2 create_info_2 = ConvertVkRenderPassCreateInfoToV2KHR(*pCreateInfo);
        skip |= ValidateCreateRenderPass(*create_info_2.ptr(), error_obj.location);
    }

    return skip;
}

// VK_KHR_depth_stencil_resolve was added with a requirement on VK_KHR_create_renderpass2 so this will never be able to use
// VkRenderPassCreateInfo
bool CoreChecks::ValidateDepthStencilResolve(const VkRenderPassCreateInfo2& create_info, const VkSubpassDescription2& subpass,
                                             const Location& subpass_loc) const {
    bool skip = false;

    // If the pNext chain in VkSubpassDescription2 includes a VkSubpassDescriptionDepthStencilResolve structure,
    // then that structure describes depth/stencil resolve operations for the subpass.
    const auto* resolve = vku::FindStructInPNextChain<VkSubpassDescriptionDepthStencilResolve>(subpass.pNext);

    // All of the VUs are wrapped in the wording:
    // "If pDepthStencilResolveAttachment is not NULL"
    if (resolve == nullptr || resolve->pDepthStencilResolveAttachment == nullptr) {
        return skip;
    }

    // The spec says
    // "If pDepthStencilAttachment is NULL, or if its attachment index is VK_ATTACHMENT_UNUSED, it indicates that no
    // depth/stencil attachment will be used in the subpass."
    if (subpass.pDepthStencilAttachment == nullptr) {
        return skip;
    } else if (subpass.pDepthStencilAttachment->attachment == VK_ATTACHMENT_UNUSED) {
        if (resolve->pDepthStencilResolveAttachment->attachment != VK_ATTACHMENT_UNUSED) {
            skip |=
                LogError("VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-03177", device, subpass_loc,
                         "includes a VkSubpassDescriptionDepthStencilResolve "
                         "structure with resolve attachment %" PRIu32 ", but pDepthStencilAttachment is VK_ATTACHMENT_UNUSED.",
                         resolve->pDepthStencilResolveAttachment->attachment);
        }
        return skip;
    }

    const uint32_t ds_attachment = subpass.pDepthStencilAttachment->attachment;
    const uint32_t resolve_attachment = resolve->pDepthStencilResolveAttachment->attachment;

    // ValidateAttachmentIndex() should catch if this is invalid, but skip to avoid crashing
    if (ds_attachment >= create_info.attachmentCount) {
        return skip;
    }

    // All VUs in VkSubpassDescriptionDepthStencilResolve are wrapped with language saying it is not unused
    if (resolve_attachment == VK_ATTACHMENT_UNUSED) {
        return skip;
    }

    const Location ds_resolve_loc =
        subpass_loc.pNext(Struct::VkSubpassDescriptionDepthStencilResolve, Field::pDepthStencilResolveAttachment);
    if (resolve_attachment >= create_info.attachmentCount) {
        skip |= LogError("VUID-VkRenderPassCreateInfo2-pSubpasses-06473", device, ds_resolve_loc.dot(Field::attachment),
                         "must be less than attachmentCount (%" PRIu32 ") of this render pass.", create_info.attachmentCount);
        // if the index is invalid need to skip everything else to prevent out of bounds index accesses crashing
        return skip;
    }

    const VkFormat ds_attachment_format = create_info.pAttachments[ds_attachment].format;
    const VkFormat resolve_attachment_format = create_info.pAttachments[resolve_attachment].format;

    // "depthResolveMode is ignored if the VkFormat of the pDepthStencilResolveAttachment does not have a depth component"
    const bool resolve_has_depth = vkuFormatHasDepth(resolve_attachment_format);
    // "stencilResolveMode is ignored if the VkFormat of the pDepthStencilResolveAttachment does not have a stencil component"
    const bool resolve_has_stencil = vkuFormatHasStencil(resolve_attachment_format);

    if (resolve_has_depth) {
        if (!(resolve->depthResolveMode == VK_RESOLVE_MODE_NONE ||
              resolve->depthResolveMode & phys_dev_props_core12.supportedDepthResolveModes)) {
            skip |= LogError("VUID-VkSubpassDescriptionDepthStencilResolve-depthResolveMode-03183", device,
                             subpass_loc.pNext(Struct::VkSubpassDescriptionDepthStencilResolve, Field::depthResolveMode),
                             "(%s) must be VK_RESOLVE_MODE_NONE or a value from "
                             "supportedDepthResolveModes (%s).\npAttachments[%" PRIu32 "].format is %s",
                             string_VkResolveModeFlagBits(resolve->depthResolveMode),
                             string_VkResolveModeFlags(phys_dev_props_core12.supportedDepthResolveModes).c_str(),
                             resolve_attachment, string_VkFormat(resolve_attachment_format));
        }
    }

    if (resolve_has_stencil) {
        if (!(resolve->stencilResolveMode == VK_RESOLVE_MODE_NONE ||
              resolve->stencilResolveMode & phys_dev_props_core12.supportedStencilResolveModes)) {
            skip |= LogError("VUID-VkSubpassDescriptionDepthStencilResolve-stencilResolveMode-03184", device,
                             subpass_loc.pNext(Struct::VkSubpassDescriptionDepthStencilResolve, Field::stencilResolveMode),
                             "(%s) must be VK_RESOLVE_MODE_NONE or a value from "
                             "supportedStencilResolveModes (%s).\npAttachments[%" PRIu32 "].format is %s",
                             string_VkResolveModeFlagBits(resolve->stencilResolveMode),
                             string_VkResolveModeFlags(phys_dev_props_core12.supportedStencilResolveModes).c_str(),
                             resolve_attachment, string_VkFormat(resolve_attachment_format));
        }
    }

    if (resolve_has_depth && resolve_has_stencil) {
        if (phys_dev_props_core12.independentResolve == VK_FALSE && phys_dev_props_core12.independentResolveNone == VK_FALSE &&
            resolve->depthResolveMode != resolve->stencilResolveMode) {
            skip |= LogError(
                "VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-03185", device, subpass_loc,
                "includes a VkSubpassDescriptionDepthStencilResolve "
                "structure. The values of depthResolveMode (%s) and stencilResolveMode (%s) must be "
                "identical.\npAttachments[%" PRIu32 "].format is %s",
                string_VkResolveModeFlagBits(resolve->depthResolveMode), string_VkResolveModeFlagBits(resolve->stencilResolveMode),
                resolve_attachment, string_VkFormat(resolve_attachment_format));
        }

        if (phys_dev_props_core12.independentResolve == VK_FALSE && phys_dev_props_core12.independentResolveNone == VK_TRUE &&
            !(resolve->depthResolveMode == resolve->stencilResolveMode || resolve->depthResolveMode == VK_RESOLVE_MODE_NONE ||
              resolve->stencilResolveMode == VK_RESOLVE_MODE_NONE)) {
            skip |= LogError(
                "VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-03186", device, subpass_loc,
                "includes a VkSubpassDescriptionDepthStencilResolve "
                "structure. The values of depthResolveMode (%s) and stencilResolveMode (%s) must be identical, or "
                "one of them must be VK_RESOLVE_MODE_NONE.\npAttachments[%" PRIu32 "].format is %s",
                string_VkResolveModeFlagBits(resolve->depthResolveMode), string_VkResolveModeFlagBits(resolve->stencilResolveMode),
                resolve_attachment, string_VkFormat(resolve_attachment_format));
        }
    }

    // Same VU, but better error message if one of the resolves are ignored
    if (resolve_has_depth && !resolve_has_stencil && resolve->depthResolveMode == VK_RESOLVE_MODE_NONE) {
        skip |=
            LogError("VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-03178", device, ds_resolve_loc,
                     "is not NULL, but the depth resolve mode is VK_RESOLVE_MODE_NONE (stencil resolve mode is "
                     "ignored due to format not having stencil component).\npAttachments[%" PRIu32 "].format is %s",
                     resolve_attachment, string_VkFormat(resolve_attachment_format));
    } else if (!resolve_has_depth && resolve_has_stencil && resolve->stencilResolveMode == VK_RESOLVE_MODE_NONE) {
        skip |=
            LogError("VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-03178", device, ds_resolve_loc,
                     "is not NULL, but the stencil resolve mode is VK_RESOLVE_MODE_NONE (depth resolve mode is "
                     "ignored due to format not having depth component).\npAttachments[%" PRIu32 "].format is %s",
                     resolve_attachment, string_VkFormat(resolve_attachment_format));
    } else if (resolve_has_depth && resolve_has_stencil && resolve->depthResolveMode == VK_RESOLVE_MODE_NONE &&
               resolve->stencilResolveMode == VK_RESOLVE_MODE_NONE) {
        skip |=
            LogError("VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-03178", device, ds_resolve_loc,
                     "is not NULL, but both depth and stencil resolve modes are VK_RESOLVE_MODE_NONE.\npAttachments[%" PRIu32
                     "].format is %s",
                     resolve_attachment, string_VkFormat(resolve_attachment_format));
    }

    const uint32_t resolve_depth_size = vkuFormatDepthSize(resolve_attachment_format);
    const uint32_t resolve_stencil_size = vkuFormatStencilSize(resolve_attachment_format);

    if (resolve_depth_size > 0 &&
        ((vkuFormatDepthSize(ds_attachment_format) != resolve_depth_size) ||
         (vkuFormatDepthNumericalType(ds_attachment_format) != vkuFormatDepthNumericalType(resolve_attachment_format)))) {
        skip |= LogError(
            "VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-03181", device, ds_resolve_loc,
            "has a depth component (size %" PRIu32 ") because pAttachments[%" PRIu32
            "].format is %s.\nThe depth component "
            "of pDepthStencilAttachment must have the same number of bits (currently %" PRIu32 ") and the same numerical type.",
            resolve_depth_size, resolve_attachment, string_VkFormat(resolve_attachment_format),
            vkuFormatDepthSize(ds_attachment_format));
    }

    if (resolve_stencil_size > 0 &&
        ((vkuFormatStencilSize(ds_attachment_format) != resolve_stencil_size) ||
         (vkuFormatStencilNumericalType(ds_attachment_format) != vkuFormatStencilNumericalType(resolve_attachment_format)))) {
        skip |= LogError(
            "VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-03182", device, ds_resolve_loc,
            "has a stencil component (size %" PRIu32 ") because pAttachments[%" PRIu32
            "].format is %s.\nThe stencil component "
            "of pDepthStencilAttachment must have the same number of bits (currently %" PRIu32 ") and the same numerical type.",
            resolve_stencil_size, resolve_attachment, string_VkFormat(resolve_attachment_format),
            vkuFormatStencilSize(ds_attachment_format));
    }

    if (create_info.pAttachments[ds_attachment].samples == VK_SAMPLE_COUNT_1_BIT) {
        skip |= LogError("VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-03179", device,
                         ds_resolve_loc, "is not NULL, however pDepthStencilAttachment has sample count of VK_SAMPLE_COUNT_1_BIT.");
    }

    if (create_info.pAttachments[resolve_attachment].samples != VK_SAMPLE_COUNT_1_BIT) {
        skip |= LogError("VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-03180", device,
                         ds_resolve_loc, "has sample count of %s, but it must be VK_SAMPLE_COUNT_1_BIT.",
                         string_VkSampleCountFlagBits(create_info.pAttachments[resolve_attachment].samples));
    }

    const VkFormatFeatureFlags2 potential_format_features = GetPotentialFormatFeatures(resolve_attachment_format);
    if ((potential_format_features & VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
        skip |= LogError(
            "VUID-VkSubpassDescriptionDepthStencilResolve-pDepthStencilResolveAttachment-02651", device, ds_resolve_loc,
            "has a format %s which doesn't support VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT\n(supported features: %s).",
            string_VkFormat(resolve_attachment_format), string_VkFormatFeatureFlags2(potential_format_features).c_str());
    }

    if ((subpass.flags & VK_SUBPASS_DESCRIPTION_CUSTOM_RESOLVE_BIT_EXT) != 0) {
        skip |= LogError("VUID-VkSubpassDescription2-flags-04908", device, subpass_loc,
                         "includes VK_SUBPASS_DESCRIPTION_CUSTOM_RESOLVE_BIT_EXT, which requires the depth/stencil resolve "
                         "attachment to be VK_ATTACHMENT_UNUSED, but a reference to attachment %" PRIu32 " was found instead.",
                         resolve_attachment);
    }

    return skip;
}

static bool SubpassUsesOrPreservesAttachment(const VkSubpassDescription2& subpass, uint32_t attachment) {
    for (uint32_t i = 0; i < subpass.inputAttachmentCount; ++i) {
        if (subpass.pInputAttachments[i].attachment == attachment) return true;
    }
    for (uint32_t i = 0; i < subpass.colorAttachmentCount; ++i) {
        if (subpass.pColorAttachments[i].attachment == attachment) return true;
        if (subpass.pResolveAttachments && subpass.pResolveAttachments[i].attachment == attachment) return true;
    }
    if (subpass.pDepthStencilAttachment && subpass.pDepthStencilAttachment->attachment == attachment) return true;
    if (const auto* ds_resolve = vku::FindStructInPNextChain<VkSubpassDescriptionDepthStencilResolve>(subpass.pNext)) {
        if (ds_resolve->pDepthStencilResolveAttachment && ds_resolve->pDepthStencilResolveAttachment->attachment == attachment) {
            return true;
        }
    }
    if (const auto* fsr = vku::FindStructInPNextChain<VkFragmentShadingRateAttachmentInfoKHR>(subpass.pNext)) {
        if (fsr->pFragmentShadingRateAttachment && fsr->pFragmentShadingRateAttachment->attachment == attachment) {
            return true;
        }
    }
    for (uint32_t i = 0; i < subpass.preserveAttachmentCount; ++i) {
        if (subpass.pPreserveAttachments[i] == attachment) return true;
    }
    return false;
}

bool CoreChecks::ValidatePreserveAttachment(const VkRenderPassCreateInfo2& create_info, const VkSubpassDescription2& subpass,
                                            const Location& subpass_loc) const {
    bool skip = false;
    const uint32_t subpass_index = subpass_loc.index;

    for (uint32_t preserve_idx = 0; preserve_idx < subpass.preserveAttachmentCount; ++preserve_idx) {
        const uint32_t attachment = subpass.pPreserveAttachments[preserve_idx];
        if (attachment == VK_ATTACHMENT_UNUSED || attachment >= create_info.attachmentCount) {
            continue;  // validated in ValidateRenderpassAttachmentUsage
        }

        // VK_SUBPASS_EXTERNAL is not a prior subpass, so the first subpass can never preserve an attachment
        bool found_dependency = false;
        for (uint32_t dep_idx = 0; dep_idx < create_info.dependencyCount; ++dep_idx) {
            const VkSubpassDependency2& dependency = create_info.pDependencies[dep_idx];
            if (dependency.dstSubpass == subpass_index && dependency.srcSubpass < subpass_index &&
                SubpassUsesOrPreservesAttachment(create_info.pSubpasses[dependency.srcSubpass], attachment)) {
                found_dependency = true;
                break;
            }
        }

        if (!found_dependency) {
            const bool use_rp2 = subpass_loc.function != Func::vkCreateRenderPass;
            const char* vuid = use_rp2 ? "VUID-VkRenderPassCreateInfo2-None-10916" : "VUID-VkRenderPassCreateInfo-None-10915";
            const Location preserve_loc = subpass_loc.dot(Field::pPreserveAttachments, preserve_idx);
            if (subpass_index == 0) {
                skip |= LogError(vuid, device, preserve_loc,
                                 "is attachment %" PRIu32
                                 ", but the first subpass has no prior subpass that could have used or preserved it.",
                                 attachment);
            } else {
                skip |= LogError(vuid, device, preserve_loc,
                                 "is attachment %" PRIu32 ", but there is no VkSubpassDependency with dstSubpass %" PRIu32
                                 " whose srcSubpass is a prior subpass that uses or preserves attachment %" PRIu32 ".",
                                 attachment, subpass_index, attachment);
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCreateRenderPass2(VkDevice device, const VkRenderPassCreateInfo2* pCreateInfo,
                                                  const VkAllocationCallbacks* pAllocator, VkRenderPass* pRenderPass,
                                                  const ErrorObject& error_obj) const {
    bool skip = false;
    skip |= ValidateDeviceQueueSupport(error_obj.location);
    skip |= ValidateCreateRenderPass(*pCreateInfo, error_obj.location);
    return skip;
}

bool CoreChecks::ValidateFragmentShadingRateAttachments(const VkRenderPassCreateInfo2& create_info,
                                                        const Location& create_info_loc) const {
    bool skip = false;

    std::vector<std::vector<uint32_t>> fsr_subpasses_per_attachment(create_info.attachmentCount);

    for (uint32_t subpass = 0; subpass < create_info.subpassCount; ++subpass) {
        const auto* fragment_shading_rate_attachment =
            vku::FindStructInPNextChain<VkFragmentShadingRateAttachmentInfoKHR>(create_info.pSubpasses[subpass].pNext);
        if (!fragment_shading_rate_attachment || !fragment_shading_rate_attachment->pFragmentShadingRateAttachment) {
            continue;
        }

        const Location subpass_loc = create_info_loc.dot(Field::pSubpasses, subpass);
        const Location fragment_loc =
            subpass_loc.pNext(Struct::VkFragmentShadingRateAttachmentInfoKHR, Field::pFragmentShadingRateAttachment);
        const VkAttachmentReference2& attachment_reference = *(fragment_shading_rate_attachment->pFragmentShadingRateAttachment);
        if (attachment_reference.attachment == VK_ATTACHMENT_UNUSED) {
            continue;
        }

        if (attachment_reference.attachment >= create_info.attachmentCount) {
            skip |= LogError("VUID-VkRenderPassCreateInfo2-pSubpasses-12529", device, fragment_loc.dot(Field::attachment),
                             "(%" PRIu32 ") must be less than attachmentCount (%" PRIu32 ").", attachment_reference.attachment,
                             create_info.attachmentCount);
        } else {
            fsr_subpasses_per_attachment[attachment_reference.attachment].push_back(subpass);

            if (create_info.pAttachments[attachment_reference.attachment].loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR) {
                skip |= LogError("VUID-VkRenderPassCreateInfo2-pAttachments-09387", device, fragment_loc.dot(Field::attachment),
                                 "(%" PRIu32 ") has a loadOp of VK_ATTACHMENT_LOAD_OP_CLEAR", attachment_reference.attachment);
            }

            const VkFormatFeatureFlags2 potential_format_features =
                GetPotentialFormatFeatures(create_info.pAttachments[attachment_reference.attachment].format);

            if (!(potential_format_features & VK_FORMAT_FEATURE_2_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR)) {
                skip |= LogError("VUID-VkRenderPassCreateInfo2-pAttachments-04586", device,
                                 create_info_loc.dot(Field::pAttachments, attachment_reference.attachment).dot(Field::format),
                                 "is %s and used in %s as a fragment shading rate attachment, but the format doesn't support "
                                 "VK_FORMAT_FEATURE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR\n(supported features: %s)",
                                 string_VkFormat(create_info.pAttachments[attachment_reference.attachment].format),
                                 subpass_loc.Fields().c_str(), string_VkFormatFeatureFlags2(potential_format_features).c_str());
            }
        }

        if ((create_info.flags & VK_RENDER_PASS_CREATE_TRANSFORM_BIT_QCOM) != 0) {
            skip |= LogError("VUID-VkRenderPassCreateInfo2-flags-04521", device, fragment_loc.dot(Field::attachment),
                             "is not VK_ATTACHMENT_UNUSED, but render pass includes VK_RENDER_PASS_CREATE_TRANSFORM_BIT_QCOM");
        }

        if (attachment_reference.layout != VK_IMAGE_LAYOUT_GENERAL &&
            attachment_reference.layout != VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR) {
            skip |=
                LogError("VUID-VkFragmentShadingRateAttachmentInfoKHR-pFragmentShadingRateAttachment-04524", device,
                         fragment_loc.dot(Field::layout), "has a layout of %s.", string_VkImageLayout(attachment_reference.layout));
        }

        const VkExtent2D texel_size = fragment_shading_rate_attachment->shadingRateAttachmentTexelSize;
        const Location texel_loc =
            subpass_loc.pNext(Struct::VkFragmentShadingRateAttachmentInfoKHR, Field::shadingRateAttachmentTexelSize);
        if (!IsPowerOfTwo(texel_size.width)) {
            skip |= LogError("VUID-VkFragmentShadingRateAttachmentInfoKHR-pFragmentShadingRateAttachment-04525", device,
                             texel_loc.dot(Field::width), "(%" PRIu32 ") is a non-power-of-two.", texel_size.width);
        }
        if (texel_size.width < phys_dev_ext_props.fragment_shading_rate_props.minFragmentShadingRateAttachmentTexelSize.width) {
            skip |= LogError("VUID-VkFragmentShadingRateAttachmentInfoKHR-pFragmentShadingRateAttachment-04527", device,
                             texel_loc.dot(Field::width),
                             "(%" PRIu32 ") is less than minFragmentShadingRateAttachmentTexelSize.width (%" PRIu32 ").",
                             texel_size.width,
                             phys_dev_ext_props.fragment_shading_rate_props.minFragmentShadingRateAttachmentTexelSize.width);
        }
        if (texel_size.width > phys_dev_ext_props.fragment_shading_rate_props.maxFragmentShadingRateAttachmentTexelSize.width) {
            skip |= LogError("VUID-VkFragmentShadingRateAttachmentInfoKHR-pFragmentShadingRateAttachment-04526", device,
                             texel_loc.dot(Field::width),
                             "(%" PRIu32 ") is greater than maxFragmentShadingRateAttachmentTexelSize.width (%" PRIu32 ").",
                             texel_size.width,
                             phys_dev_ext_props.fragment_shading_rate_props.maxFragmentShadingRateAttachmentTexelSize.width);
        }
        if (!IsPowerOfTwo(texel_size.height)) {
            skip |= LogError("VUID-VkFragmentShadingRateAttachmentInfoKHR-pFragmentShadingRateAttachment-04528", device,
                             texel_loc.dot(Field::height), "(%" PRIu32 ") is a non-power-of-two.", texel_size.height);
        }
        if (texel_size.height < phys_dev_ext_props.fragment_shading_rate_props.minFragmentShadingRateAttachmentTexelSize.height) {
            skip |= LogError("VUID-VkFragmentShadingRateAttachmentInfoKHR-pFragmentShadingRateAttachment-04530", device,
                             texel_loc.dot(Field::height),
                             "(%" PRIu32 ") is less than minFragmentShadingRateAttachmentTexelSize.height (%" PRIu32 ").",
                             texel_size.height,
                             phys_dev_ext_props.fragment_shading_rate_props.minFragmentShadingRateAttachmentTexelSize.height);
        }
        if (texel_size.height > phys_dev_ext_props.fragment_shading_rate_props.maxFragmentShadingRateAttachmentTexelSize.height) {
            skip |= LogError("VUID-VkFragmentShadingRateAttachmentInfoKHR-pFragmentShadingRateAttachment-04529", device,
                             texel_loc.dot(Field::height),
                             "(%" PRIu32 ") is greater than maxFragmentShadingRateAttachmentTexelSize.height (%" PRIu32 ").",
                             texel_size.height,
                             phys_dev_ext_props.fragment_shading_rate_props.maxFragmentShadingRateAttachmentTexelSize.height);
        }
        const uint32_t aspect_ratio = static_cast<uint32_t>(SafeDivision(texel_size.width, texel_size.height));
        if (aspect_ratio > phys_dev_ext_props.fragment_shading_rate_props.maxFragmentShadingRateAttachmentTexelSizeAspectRatio) {
            skip |= LogError("VUID-VkFragmentShadingRateAttachmentInfoKHR-pFragmentShadingRateAttachment-04531", device, texel_loc,
                             "has a texel size of %" PRIu32 " by %" PRIu32 ", which has an aspect ratio of %" PRIu32
                             ", which is greater than maxFragmentShadingRateAttachmentTexelSizeAspectRatio (%" PRIu32 ").",
                             texel_size.width, texel_size.height, aspect_ratio,
                             phys_dev_ext_props.fragment_shading_rate_props.maxFragmentShadingRateAttachmentTexelSizeAspectRatio);
        }
        const uint32_t inverse_aspect_ratio = static_cast<uint32_t>(SafeDivision(texel_size.height, texel_size.width));
        if (inverse_aspect_ratio >
            phys_dev_ext_props.fragment_shading_rate_props.maxFragmentShadingRateAttachmentTexelSizeAspectRatio) {
            skip |= LogError("VUID-VkFragmentShadingRateAttachmentInfoKHR-pFragmentShadingRateAttachment-04532", device, texel_loc,
                             "has a texel size of %" PRIu32 " by %" PRIu32 ", which has an inverse aspect ratio of %" PRIu32
                             ", which is greater than maxFragmentShadingRateAttachmentTexelSizeAspectRatio (%" PRIu32 ").",
                             texel_size.width, texel_size.height, inverse_aspect_ratio,
                             phys_dev_ext_props.fragment_shading_rate_props.maxFragmentShadingRateAttachmentTexelSizeAspectRatio);
        }
    }

    for (uint32_t attachment_description = 0; attachment_description < create_info.attachmentCount; ++attachment_description) {
        const std::vector<uint32_t>& fsr_subpasses = fsr_subpasses_per_attachment[attachment_description];
        if (fsr_subpasses.empty()) {
            continue;
        }

        // Turn the subpass indices into a string, e.g. "0, 1, 2"
        std::ostringstream ss;
        for (size_t i = 0; i < fsr_subpasses.size(); i++) {
            ss << (i == 0 ? "" : ", ") << fsr_subpasses[i];
        }
        const std::string fsr_attachment_subpasses_string = ss.str();

        for (uint32_t subpass = 0; subpass < create_info.subpassCount; ++subpass) {
            const Location subpass_loc = create_info_loc.dot(Field::pSubpasses, subpass);
            const VkSubpassDescription2& subpass_info = create_info.pSubpasses[subpass];

            for (uint32_t attachment = 0; attachment < subpass_info.colorAttachmentCount; ++attachment) {
                if (subpass_info.pColorAttachments[attachment].attachment == attachment_description) {
                    skip |= LogError("VUID-VkRenderPassCreateInfo2-pAttachments-04585", device,
                                     subpass_loc.dot(Field::pColorAttachments, attachment).dot(Field::attachment),
                                     "is also used in pAttachments[%" PRIu32
                                     "] as a fragment shading rate attachment in subpass(es) %s",
                                     attachment_description, fsr_attachment_subpasses_string.c_str());
                }
            }
            for (uint32_t attachment = 0; attachment < subpass_info.colorAttachmentCount; ++attachment) {
                if (subpass_info.pResolveAttachments &&
                    subpass_info.pResolveAttachments[attachment].attachment == attachment_description) {
                    skip |= LogError("VUID-VkRenderPassCreateInfo2-pAttachments-04585", device,
                                     subpass_loc.dot(Field::pResolveAttachments, attachment).dot(Field::attachment),
                                     "is also used in pAttachments[%" PRIu32
                                     "] as a fragment shading rate attachment in subpass(es) %s",
                                     attachment_description, fsr_attachment_subpasses_string.c_str());
                }
            }
            for (uint32_t attachment = 0; attachment < subpass_info.inputAttachmentCount; ++attachment) {
                if (subpass_info.pInputAttachments[attachment].attachment == attachment_description) {
                    skip |= LogError("VUID-VkRenderPassCreateInfo2-pAttachments-04585", device,
                                     subpass_loc.dot(Field::pInputAttachments, attachment).dot(Field::attachment),
                                     "is also used in pAttachments[%" PRIu32
                                     "] as a fragment shading rate attachment in subpass(es) %s",
                                     attachment_description, fsr_attachment_subpasses_string.c_str());
                }
            }
            if (subpass_info.pDepthStencilAttachment) {
                if (subpass_info.pDepthStencilAttachment->attachment == attachment_description) {
                    skip |= LogError("VUID-VkRenderPassCreateInfo2-pAttachments-04585", device,
                                     subpass_loc.dot(Field::pDepthStencilAttachment).dot(Field::attachment),
                                     "is also used in pAttachments[%" PRIu32
                                     "] as a fragment shading rate attachment in subpass(es) %s",
                                     attachment_description, fsr_attachment_subpasses_string.c_str());
                }
            }
            const auto* depth_stencil_resolve_attachment =
                vku::FindStructInPNextChain<VkSubpassDescriptionDepthStencilResolve>(subpass_info.pNext);
            if (depth_stencil_resolve_attachment && depth_stencil_resolve_attachment->pDepthStencilResolveAttachment) {
                if (depth_stencil_resolve_attachment->pDepthStencilResolveAttachment->attachment == attachment_description) {
                    skip |= LogError(
                        "VUID-VkRenderPassCreateInfo2-pAttachments-04585", device,
                        subpass_loc.pNext(Struct::VkSubpassDescriptionDepthStencilResolve, Field::pDepthStencilResolveAttachment)
                            .dot(Field::attachment),
                        "is also used in pAttachments[%" PRIu32 "] as a fragment shading rate attachment in subpass(es) %s",
                        attachment_description, fsr_attachment_subpasses_string.c_str());
                }
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidateFragmentDensityMapAttachments(const VkRenderPassCreateInfo2& create_info,
                                                       const Location& create_info_loc) const {
    bool skip = false;

    const auto* fragment_density_map_info =
        vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapCreateInfoEXT>(create_info.pNext);
    if (!fragment_density_map_info) {
        return skip;
    }

    const bool use_rp2 = create_info_loc.function != Func::vkCreateRenderPass;
    if (fragment_density_map_info->fragmentDensityMapAttachment.attachment != VK_ATTACHMENT_UNUSED) {
        const Location fragment_loc =
            create_info_loc.pNext(Struct::VkRenderPassFragmentDensityMapCreateInfoEXT, Field::fragmentDensityMapAttachment);
        const Location attchment_loc = fragment_loc.dot(Field::attachment);

        if (fragment_density_map_info->fragmentDensityMapAttachment.attachment >= create_info.attachmentCount) {
            const char* vuid = use_rp2 ? "VUID-VkRenderPassCreateInfo2-fragmentDensityMapAttachment-06472"
                                       : "VUID-VkRenderPassCreateInfo-fragmentDensityMapAttachment-06471";
            skip |= LogError(vuid, device, attchment_loc,
                             "(%" PRIu32 ") must be less than attachmentCount %" PRIu32 " of this render pass.",
                             fragment_density_map_info->fragmentDensityMapAttachment.attachment, create_info.attachmentCount);
        } else {
            if (!(fragment_density_map_info->fragmentDensityMapAttachment.layout ==
                      VK_IMAGE_LAYOUT_FRAGMENT_DENSITY_MAP_OPTIMAL_EXT ||
                  fragment_density_map_info->fragmentDensityMapAttachment.layout == VK_IMAGE_LAYOUT_GENERAL)) {
                skip |= LogError("VUID-VkRenderPassFragmentDensityMapCreateInfoEXT-fragmentDensityMapAttachment-02549", device,
                                 attchment_loc,
                                 "(%" PRIu32
                                 ") layout must be equal to "
                                 "VK_IMAGE_LAYOUT_FRAGMENT_DENSITY_MAP_OPTIMAL_EXT or VK_IMAGE_LAYOUT_GENERAL.",
                                 fragment_density_map_info->fragmentDensityMapAttachment.attachment);
            }
            if (!(create_info.pAttachments[fragment_density_map_info->fragmentDensityMapAttachment.attachment].loadOp ==
                      VK_ATTACHMENT_LOAD_OP_LOAD ||
                  create_info.pAttachments[fragment_density_map_info->fragmentDensityMapAttachment.attachment].loadOp ==
                      VK_ATTACHMENT_LOAD_OP_DONT_CARE)) {
                skip |= LogError("VUID-VkRenderPassFragmentDensityMapCreateInfoEXT-fragmentDensityMapAttachment-02550", device,
                                 attchment_loc,
                                 "(%" PRIu32
                                 ") must reference an attachment with a loadOp "
                                 "equal to VK_ATTACHMENT_LOAD_OP_LOAD or VK_ATTACHMENT_LOAD_OP_DONT_CARE.",
                                 fragment_density_map_info->fragmentDensityMapAttachment.attachment);
            }
            if (create_info.pAttachments[fragment_density_map_info->fragmentDensityMapAttachment.attachment].storeOp !=
                VK_ATTACHMENT_STORE_OP_DONT_CARE) {
                skip |= LogError("VUID-VkRenderPassFragmentDensityMapCreateInfoEXT-fragmentDensityMapAttachment-02551", device,
                                 attchment_loc,
                                 "(%" PRIu32
                                 ") must reference an attachment with a storeOp "
                                 "equal to VK_ATTACHMENT_STORE_OP_DONT_CARE.",
                                 fragment_density_map_info->fragmentDensityMapAttachment.attachment);
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCreateRenderPass2KHR(VkDevice device, const VkRenderPassCreateInfo2* pCreateInfo,
                                                     const VkAllocationCallbacks* pAllocator, VkRenderPass* pRenderPass,
                                                     const ErrorObject& error_obj) const {
    return PreCallValidateCreateRenderPass2(device, pCreateInfo, pAllocator, pRenderPass, error_obj);
}

bool CoreChecks::ValidateRenderingAttachmentInfo(const core::RenderingAttachment& vvl_attachment) const {
    bool skip = false;

    // "If imageView is VK_NULL_HANDLE, and resolveMode is not VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID, other members
    // of this structure are ignored"
    if (!vvl_attachment.image_view_state) {
        return skip;
    }
    const vvl::ImageView& image_view_state = *vvl_attachment.image_view_state;

    if (image_view_state.image_state) {
        skip |= ValidateMemoryIsBoundToImage(vvl_attachment.GetObjectList(), *image_view_state.image_state,
                                             vvl_attachment.Loc().dot(Field::imageView),
                                             "UNASSIGNED-VkRenderingAttachmentInfo-BoundResourceFreedMemoryAccess");
    }

    skip |= ValidateRenderingAttachmentInfoResolveMode(vvl_attachment);
    skip |= ValidateRenderingAttachmentInfoMultisampledResolveMode(vvl_attachment);
    skip |= ValidateRenderingAttachmentInfoFeedbackLoop(vvl_attachment);
    skip |= ValidateRenderingAttachmentFlagsInfo(vvl_attachment);

    if (image_view_state.create_info.viewType == VK_IMAGE_VIEW_TYPE_3D) {
        skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-12470", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::imageView), "was created with VK_IMAGE_VIEW_TYPE_3D");
    }

    // These are Resolve mode checks that can be validated even if resolveImageView is null
    const VkFormat image_view_format = image_view_state.create_info.format;
    if ((!vkuFormatIsSINT(image_view_format) && !vkuFormatIsUINT(image_view_format)) && vkuFormatIsColor(image_view_format) &&
        !IsValueIn(vvl_attachment.info.resolveMode,
                   {VK_RESOLVE_MODE_NONE, VK_RESOLVE_MODE_AVERAGE_BIT, VK_RESOLVE_MODE_CUSTOM_BIT_EXT,
                    VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID})) {
        skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-06129", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveMode),
                         "(%s) is not valid for non-integer formats (%s)\nValid resolveMode: NONE, AVERAGE, CUSTOM, "
                         "EXTERNAL_FORMAT_DOWNSAMPLE",
                         string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode), string_VkFormat(image_view_format));
    }

    if ((vkuFormatIsSINT(image_view_format) || vkuFormatIsUINT(image_view_format)) && vkuFormatIsColor(image_view_format) &&
        !IsValueIn(vvl_attachment.info.resolveMode,
                   {VK_RESOLVE_MODE_NONE, VK_RESOLVE_MODE_SAMPLE_ZERO_BIT, VK_RESOLVE_MODE_CUSTOM_BIT_EXT,
                    VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID})) {
        skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-06130", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveMode),
                         "(%s) is not valid for integer formats (%s)\nValid resolveMode: NONE, SAMPLE_ZERO, CUSTOM, "
                         "EXTERNAL_FORMAT_DOWNSAMPLE",
                         string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode), string_VkFormat(image_view_format));
    }

    const VkComponentMapping components = image_view_state.create_info.components;
    if (!IsIdentitySwizzle(components)) {
        const char* vuid = vvl_attachment.IsColor()   ? "VUID-VkRenderingInfo-colorAttachmentCount-09479"
                           : vvl_attachment.IsDepth() ? "VUID-VkRenderingInfo-pDepthAttachment-09481"
                                                      : "VUID-VkRenderingInfo-pStencilAttachment-09483";
        skip |= LogError(vuid, vvl_attachment.GetObjectList(), vvl_attachment.Loc(),
                         "has a non-identity swizzle component, here are the actual swizzle values:\n%s",
                         string_VkComponentMapping(components).c_str());
    }

    const VkRenderingInfo& rendering_info = vvl_attachment.rendering_info;
    if (rendering_info.viewMask == 0 && rendering_info.layerCount > image_view_state.normalized_subresource_range.layerCount) {
        const char* vuid = vvl_attachment.IsColor()   ? "VUID-VkRenderingInfo-viewMask-10859"
                           : vvl_attachment.IsDepth() ? "VUID-VkRenderingInfo-viewMask-10860"
                                                      : "VUID-VkRenderingInfo-viewMask-10861";
        skip |= LogError(vuid, vvl_attachment.GetObjectList(), vvl_attachment.Loc().dot(Field::layerCount),
                         "(%" PRIu32 ") is greater than the imageView which was created with a layerCount of %" PRIu32 ".",
                         rendering_info.layerCount, image_view_state.normalized_subresource_range.layerCount);
    }

    if (rendering_info.viewMask != 0 &&
        image_view_state.normalized_subresource_range.layerCount <= (uint32_t)MostSignificantBit(rendering_info.viewMask)) {
        const char* vuid = vvl_attachment.IsColor()   ? "VUID-VkRenderingInfo-viewMask-12403"
                           : vvl_attachment.IsDepth() ? "VUID-VkRenderingInfo-viewMask-12404"
                                                      : "VUID-VkRenderingInfo-viewMask-12405";
        skip |= LogError(vuid, vvl_attachment.GetObjectList(), vvl_attachment.Loc().dot(Field::imageView),
                         "must have a layerCount (%" PRIu32
                         ") greater than the most significant bit index (%d) in viewMask (0x%" PRIx32 ")",
                         image_view_state.normalized_subresource_range.layerCount, MostSignificantBit(rendering_info.viewMask),
                         rendering_info.viewMask);
    }

    if (image_view_state.normalized_subresource_range.levelCount != 1) {
        skip |= LogError(
            "VUID-VkRenderingAttachmentInfo-imageView-12486", vvl_attachment.GetObjectList(),
            vvl_attachment.Loc().dot(Field::imageView),
            "was created with mip levelCount %s but only a single mip level (levelCount == 1) is allowed.",
            string_LevelCount(image_view_state.image_state->GetMipLevels(), image_view_state.create_info.subresourceRange).c_str());
    }

    auto device_group_render_pass_begin_info = vku::FindStructInPNextChain<VkDeviceGroupRenderPassBeginInfo>(rendering_info.pNext);
    if (!device_group_render_pass_begin_info || device_group_render_pass_begin_info->deviceRenderAreaCount == 0) {
        const vvl::Image& image_state = *image_view_state.image_state;

        const VkExtent3D effective_extent = image_state.GetMipExtentWithArrayLayers(image_view_state.create_info.subresourceRange);

        // Upcasting to handle overflow
        const bool x_extent_valid =
            static_cast<int64_t>(effective_extent.width) >=
            static_cast<int64_t>(rendering_info.renderArea.offset.x) + static_cast<int64_t>(rendering_info.renderArea.extent.width);
        if (!x_extent_valid) {
            std::ostringstream ss;
            ss << "width (" << effective_extent.width << ") is less than pRenderingInfo->renderArea.offset.x ("
               << rendering_info.renderArea.offset.x << ") + pRenderingInfo->renderArea.extent.width ("
               << rendering_info.renderArea.extent.width << ").";
            if (image_view_state.normalized_subresource_range.baseMipLevel != 0) {
                ss << "\nThe VkImageView baseMipLevel (" << image_view_state.normalized_subresource_range.baseMipLevel
                   << ") has an effective extent [" << string_VkExtent3D(effective_extent) << "] based off the VkImage extent ["
                   << string_VkExtent3D(image_state.GetExtent()) << "]";
                if (rendering_info.renderArea.extent.width == image_state.GetExtent().width) {
                    ss << "\nHint: Did you forget to adjust the renderArea::extent for the mip level?";
                }
            }
            skip |= LogError("VUID-VkRenderingInfo-pNext-06079", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::imageView), "%s", ss.str().c_str());
        }

        const bool y_extent_valid =
            static_cast<int64_t>(effective_extent.height) >= static_cast<int64_t>(rendering_info.renderArea.offset.y) +
                                                                 static_cast<int64_t>(rendering_info.renderArea.extent.height);
        if (!y_extent_valid) {
            std::ostringstream ss;
            ss << "height (" << effective_extent.height << ") is less than pRenderingInfo->renderArea.offset.y ("
               << rendering_info.renderArea.offset.y << ") + pRenderingInfo->renderArea.extent.height ("
               << rendering_info.renderArea.extent.height << ").";
            if (image_view_state.normalized_subresource_range.baseMipLevel != 0) {
                ss << "\nThe VkImageView baseMipLevel (" << image_view_state.normalized_subresource_range.baseMipLevel
                   << ") has an effective extent [" << string_VkExtent3D(effective_extent) << "] based off the VkImage extent ["
                   << string_VkExtent3D(image_state.GetExtent()) << "]";
                if (rendering_info.renderArea.extent.height == image_state.GetExtent().height) {
                    ss << "\nHint: Did you forget to adjust the renderArea::extent for the mip level?";
                }
            }
            skip |= LogError("VUID-VkRenderingInfo-pNext-06080", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::imageView), "%s", ss.str().c_str());
        }
    }

    return skip;
}

bool CoreChecks::ValidateRenderingAttachmentInfoResolveMode(const core::RenderingAttachment& vvl_attachment) const {
    bool skip = false;

    // We can just check |resolveImageView| instead of |resolveMode|
    // https://gitlab.khronos.org/vulkan/vulkan/-/merge_requests/8445
    // The checks below that don't use |resolve_view_state| are still ignored if there is resolve occuring
    if (!vvl_attachment.resolve_view_state) {
        return skip;
    }
    const vvl::ImageView& resolve_view_state = *vvl_attachment.resolve_view_state;

    if (vvl_attachment.image_view_state) {
        if (resolve_view_state.samples != VK_SAMPLE_COUNT_1_BIT && vvl_attachment.info.resolveMode != VK_RESOLVE_MODE_NONE) {
            skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-06864", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::resolveMode),
                             "is %s but resolveImageView has a sample count of %s (only valid with VK_RESOLVE_MODE_NONE)",
                             string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode),
                             string_VkSampleCountFlagBits(resolve_view_state.samples));
        }

        const VkFormat image_view_format = vvl_attachment.image_view_state->create_info.format;
        if (image_view_format != resolve_view_state.create_info.format &&
            !IsValueIn(vvl_attachment.info.resolveMode, {VK_RESOLVE_MODE_NONE, VK_RESOLVE_MODE_CUSTOM_BIT_EXT,
                                                         VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID})) {
            skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-06865", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::resolveImageView),
                             "format (%s) and %s format (%s) are different (resolveMode is %s).",
                             string_VkFormat(resolve_view_state.create_info.format),
                             vvl_attachment.Loc().dot(Field::imageView).Fields().c_str(), string_VkFormat(image_view_format),
                             string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
        }
    }

    if (resolve_view_state.create_info.viewType == VK_IMAGE_VIEW_TYPE_3D) {
        skip |= LogError("VUID-VkRenderingAttachmentInfo-resolveImageView-12471", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveImageView), "was created with VK_IMAGE_VIEW_TYPE_3D");
    }

    if (enabled_features.tileMemoryHeap && !resolve_view_state.image_state->GetBoundMemoryStates().empty()) {
        for (const auto& bound_memory : resolve_view_state.image_state->GetBoundMemoryStates()) {
            if (bound_memory && HasTileMemoryType(bound_memory->allocate_info.memoryTypeIndex)) {
                LogObjectList objlist = vvl_attachment.GetObjectList();
                objlist.add(bound_memory->Handle());
                skip |= LogError("VUID-VkRenderingAttachmentInfo-resolveImageView-10728", objlist,
                                 vvl_attachment.Loc().dot(Field::resolveImageView),
                                 "was created with %s which is bound to %s created from a VkMemoryHeap with"
                                 " VK_MEMORY_HEAP_TILE_MEMORY_BIT_QCOM",
                                 FormatHandle(resolve_view_state.image_state->Handle()).c_str(),
                                 FormatHandle(bound_memory->Handle()).c_str());
            }
        }
    }

    if (vvl_attachment.info.resolveImageLayout == VK_IMAGE_LAYOUT_PRESENT_SRC_KHR) {
        skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-06146", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveImageLayout),
                         "must not be VK_IMAGE_LAYOUT_PRESENT_SRC_KHR (resolveMode is %s)",
                         string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
    }

    if (vvl_attachment.info.resolveImageLayout == VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR) {
        const char* vuid = IsExtEnabled(extensions.vk_khr_fragment_shading_rate) ? "VUID-VkRenderingAttachmentInfo-imageView-06144"
                                                                                 : "VUID-VkRenderingAttachmentInfo-imageView-06139";
        skip |= LogError(vuid, vvl_attachment.GetObjectList(), vvl_attachment.Loc().dot(Field::resolveImageLayout),
                         "must not be VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR "
                         "(or the alias VK_IMAGE_LAYOUT_SHADING_RATE_OPTIMAL_NV) (resolveMode is %s)",
                         string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
    }

    if (vvl_attachment.info.resolveImageLayout == VK_IMAGE_LAYOUT_FRAGMENT_DENSITY_MAP_OPTIMAL_EXT) {
        skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-06141", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveImageLayout),
                         "must not be VK_IMAGE_LAYOUT_FRAGMENT_DENSITY_MAP_OPTIMAL_EXT (resolveMode is %s)",
                         string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
    }

    if (vvl_attachment.info.resolveImageLayout == VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL) {
        skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-06142", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveImageLayout),
                         "must not be VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL (resolveMode is %s)",
                         string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
    }

    if (IsValueIn(vvl_attachment.info.resolveImageLayout,
                  {VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PREINITIALIZED, VK_IMAGE_LAYOUT_ZERO_INITIALIZED_EXT})) {
        skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-06136", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveImageLayout), "is %s (resolveMode is %s).",
                         string_VkImageLayout(vvl_attachment.info.resolveImageLayout),
                         string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
    }

    if (((vvl_attachment.info.resolveImageLayout == VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL) ||
         (vvl_attachment.info.resolveImageLayout == VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL))) {
        skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-06137", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveImageLayout), "is %s (resolveMode is %s).",
                         string_VkImageLayout(vvl_attachment.info.resolveImageLayout),
                         string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
    }

    return skip;
}

bool CoreChecks::ValidateRenderingAttachmentInfoMultisampledResolveMode(const core::RenderingAttachment& vvl_attachment) const {
    bool skip = false;
    assert(vvl_attachment.image_view_state);
    const auto msrtss_info =
        vku::FindStructInPNextChain<VkMultisampledRenderToSingleSampledInfoEXT>(vvl_attachment.rendering_info.pNext);
    const bool is_multisampled_resolve = msrtss_info && msrtss_info->multisampledRenderToSingleSampledEnable;

    const VkSampleCountFlagBits image_view_samples = vvl_attachment.image_view_state->samples;
    if (is_multisampled_resolve) {
        if (image_view_samples == VK_SAMPLE_COUNT_1_BIT) {
            if (vvl_attachment.info.resolveMode == VK_RESOLVE_MODE_NONE &&
                vvl_attachment.info.storeOp == VK_ATTACHMENT_STORE_OP_STORE) {
                skip |= LogError("VUID-VkRenderingAttachmentInfo-None-12256", vvl_attachment.GetObjectList(),
                                 vvl_attachment.Loc().dot(Field::resolveMode),
                                 "is VK_RESOLVE_MODE_NONE but storeOp is VK_ATTACHMENT_STORE_OP_STORE, imageView is "
                                 "VK_SAMPLE_COUNT_1_BIT, and "
                                 "VkMultisampledRenderToSingleSampledInfoEXT::multisampledRenderToSingleSampledEnable is VK_TRUE");
            }
            if (vvl_attachment.info.resolveMode != VK_RESOLVE_MODE_NONE && vvl_attachment.info.resolveImageView != VK_NULL_HANDLE) {
                skip |= LogError(
                    "VUID-VkRenderingAttachmentInfo-imageView-06863", vvl_attachment.GetObjectList(),
                    vvl_attachment.Loc().dot(Field::resolveMode),
                    "is %s and VkMultisampledRenderToSingleSampledInfoEXT::multisampledRenderToSingleSampledEnable is VK_TRUE, and "
                    "%s.imageView has a sample count of VK_SAMPLE_COUNT_1_BIT, and resolveImageView (%s) is not VK_NULL_HANDLE.",
                    string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode), vvl_attachment.Loc().Fields().c_str(),
                    FormatHandle(vvl_attachment.info.resolveImageView).c_str());
            }
        }
    } else if (vvl_attachment.info.resolveMode != VK_RESOLVE_MODE_NONE) {
        if (vvl_attachment.info.resolveImageView == VK_NULL_HANDLE) {
            skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-06862", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::resolveMode),
                             "(%s) is not VK_RESOLVE_MODE_NONE, resolveImageView must not be VK_NULL_HANDLE",
                             string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
        } else if (image_view_samples == VK_SAMPLE_COUNT_1_BIT &&
                   vvl_attachment.info.resolveMode != VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID) {
            skip |=
                LogError("VUID-VkRenderingAttachmentInfo-imageView-06861", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::imageView), "must not have a VK_SAMPLE_COUNT_1_BIT when resolveMode is %s",
                         string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
        }
    }

    return skip;
}

bool CoreChecks::ValidateRenderingAttachmentInfoFeedbackLoop(const core::RenderingAttachment& vvl_attachment) const {
    bool skip = false;
    assert(vvl_attachment.image_view_state);
    const auto attachment_feedback_loop_info =
        vku::FindStructInPNextChain<VkAttachmentFeedbackLoopInfoEXT>(vvl_attachment.info.pNext);
    bool explicit_enabled = attachment_feedback_loop_info && attachment_feedback_loop_info->feedbackLoopEnable;

    if (vvl_attachment.info.imageLayout == VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT || explicit_enabled) {
        VkImageUsageFlags2KHR usage = vvl_attachment.image_view_state->inherited_usage;
        const bool has_feedback_loop = usage & VK_IMAGE_USAGE_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT;
        const bool has_color_ds = usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        const bool has_input_sample = usage & (VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        if (!has_feedback_loop || !has_color_ds || !has_input_sample) {
            if (explicit_enabled) {
                skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-10780", vvl_attachment.GetObjectList(),
                                 vvl_attachment.Loc().pNext(Struct::VkAttachmentFeedbackLoopInfoEXT, Field::feedbackLoopEnable),
                                 "is VK_TRUE, but image view usage is %s.\n%s", string_VkImageUsageFlags2KHR(usage).c_str(),
                                 vvl_attachment.image_view_state->DescribeImageUsage(*this).c_str());
            } else {
                skip |= LogError("VUID-VkRenderingAttachmentInfo-imageView-10780", vvl_attachment.GetObjectList(),
                                 vvl_attachment.Loc().dot(Field::imageLayout),
                                 "is VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT, but image view usage is %s.\n%s",
                                 string_VkImageUsageFlags2KHR(usage).c_str(),
                                 vvl_attachment.image_view_state->DescribeImageUsage(*this).c_str());
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidateRenderingAttachmentFlagsInfo(const core::RenderingAttachment& vvl_attachment) const {
    bool skip = false;
    assert(vvl_attachment.image_view_state);
    const auto attachment_flags = vku::FindStructInPNextChain<VkRenderingAttachmentFlagsInfoKHR>(vvl_attachment.info.pNext);
    if (!attachment_flags) {
        return skip;
    }

    if (attachment_flags->flags & (VK_RENDERING_ATTACHMENT_RESOLVE_SKIP_TRANSFER_FUNCTION_BIT_KHR |
                                   VK_RENDERING_ATTACHMENT_RESOLVE_ENABLE_TRANSFER_FUNCTION_BIT_KHR)) {
        if (!vkuFormatIsSRGB(vvl_attachment.image_view_state->create_info.format)) {
            skip |= LogError("VUID-VkRenderingAttachmentInfo-pNext-11752", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().pNext(Struct::VkRenderingAttachmentFlagsInfoKHR, Field::flags),
                             "is %s but image view has format %s.",
                             string_VkRenderingAttachmentFlagsKHR(attachment_flags->flags).c_str(),
                             string_VkFormat(vvl_attachment.image_view_state->create_info.format));
        }
        if (vvl_attachment.info.resolveMode != VK_RESOLVE_MODE_AVERAGE_BIT) {
            skip |=
                LogError("VUID-VkRenderingAttachmentInfo-pNext-11753", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveMode),
                         "is %s but a VkRenderingAttachmentFlagsInfoKHR is included in the attachment pNext chain with flags (%s).",
                         string_VkResolveModeFlags(vvl_attachment.info.resolveMode).c_str(),
                         string_VkRenderingAttachmentFlagsKHR(attachment_flags->flags).c_str());
        }
    }
    if (attachment_flags->flags & VK_RENDERING_ATTACHMENT_INPUT_ATTACHMENT_FEEDBACK_BIT_KHR) {
        if (!(vvl_attachment.image_view_state->inherited_usage & VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT)) {
            skip |= LogError("VUID-VkRenderingAttachmentInfo-pNext-11754", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().pNext(Struct::VkRenderingAttachmentFlagsInfoKHR, Field::flags),
                             "is %s but references an image which was not created with VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT\n%s.",
                             string_VkRenderingAttachmentFlagsKHR(attachment_flags->flags).c_str(),
                             vvl_attachment.image_view_state->DescribeImageUsage(*this).c_str());
        }
        if (!enabled_features.dynamicRenderingLocalRead) {
            skip |= LogError("VUID-VkRenderingAttachmentFlagsInfoKHR-flags-11755", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().pNext(Struct::VkRenderingAttachmentFlagsInfoKHR, Field::flags),
                             "is %s, but the dynamicRenderingLocalRead feature was not enabled.",
                             string_VkRenderingAttachmentFlagsKHR(attachment_flags->flags).c_str());
        }
    }

    if (attachment_flags->flags & VK_RENDERING_ATTACHMENT_RESOLVE_SKIP_TRANSFER_FUNCTION_BIT_KHR) {
        if (attachment_flags->flags & VK_RENDERING_ATTACHMENT_RESOLVE_ENABLE_TRANSFER_FUNCTION_BIT_KHR) {
            skip |= LogError("VUID-VkRenderingAttachmentFlagsInfoKHR-flags-11756", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().pNext(Struct::VkRenderingAttachmentFlagsInfoKHR, Field::flags), "is %s.",
                             string_VkRenderingAttachmentFlagsKHR(attachment_flags->flags).c_str());
        }
    }

    if (attachment_flags->flags & (VK_RENDERING_ATTACHMENT_RESOLVE_SKIP_TRANSFER_FUNCTION_BIT_KHR |
                                   VK_RENDERING_ATTACHMENT_RESOLVE_ENABLE_TRANSFER_FUNCTION_BIT_KHR)) {
        if (!phys_dev_ext_props.maintenance10_props.resolveSrgbFormatSupportsTransferFunctionControl) {
            skip |= LogError("VUID-VkRenderingAttachmentFlagsInfoKHR-flags-11757", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().pNext(Struct::VkRenderingAttachmentFlagsInfoKHR, Field::flags),
                             "is %s but resolveSrgbFormatSupportsTransferFunctionControl is VK_FALSE.",
                             string_VkRenderingAttachmentFlagsKHR(attachment_flags->flags).c_str());
        }
    }
    return skip;
}

bool CoreChecks::ValidateBeginRenderingFragmentDensityMap(const LogObjectList& objlist,
                                                          const VkRenderingFragmentDensityMapAttachmentInfoEXT& fdm_attachment_info,
                                                          const VkRenderingInfo& rendering_info,
                                                          const Location& rendering_info_loc) const {
    bool skip = false;
    if (fdm_attachment_info.imageView == VK_NULL_HANDLE) {
        return skip;
    }

    auto fdm_image_view = Get<vvl::ImageView>(fdm_attachment_info.imageView);
    ASSERT_AND_RETURN_SKIP(fdm_image_view);
    vvl::Image* fdm_image_state = fdm_image_view->image_state.get();
    ASSERT_AND_RETURN_SKIP(fdm_image_state);
    const Location view_loc = rendering_info_loc.pNext(Struct::VkRenderingFragmentDensityMapAttachmentInfoEXT, Field::imageView);

    if (!enabled_features.fragmentDensityMapNonSubsampledImages) {
        for (uint32_t j = 0; j < rendering_info.colorAttachmentCount; ++j) {
            if (rendering_info.pColorAttachments[j].imageView != VK_NULL_HANDLE) {
                auto image_view_state = Get<vvl::ImageView>(rendering_info.pColorAttachments[j].imageView);
                if (!image_view_state) {
                    continue;
                }
                if (!(image_view_state->image_state->create_flags & VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT)) {
                    skip |= LogError("VUID-VkRenderingInfo-imageView-06107",
                                     LogObjectList(objlist, rendering_info.pColorAttachments[j].imageView),
                                     rendering_info_loc.dot(Field::pColorAttachments, j).dot(Field::imageView),
                                     "must be created with VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT.\nHint: This can be allowed if the "
                                     "fragmentDensityMapNonSubsampledImages feature is enabled.");
                }
            }
        }

        if (rendering_info.pDepthAttachment && (rendering_info.pDepthAttachment->imageView != VK_NULL_HANDLE)) {
            auto depth_view_state = Get<vvl::ImageView>(rendering_info.pDepthAttachment->imageView);
            if (depth_view_state && !(depth_view_state->image_state->create_flags & VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT)) {
                skip |= LogError("VUID-VkRenderingInfo-imageView-06107",
                                 LogObjectList(objlist, rendering_info.pDepthAttachment->imageView),
                                 rendering_info_loc.dot(Field::pDepthAttachment).dot(Field::imageView),
                                 "must be created with VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT.\nHint: This can be allowed if the "
                                 "fragmentDensityMapNonSubsampledImages feature is enabled.");
            }
        }

        if (rendering_info.pStencilAttachment && (rendering_info.pStencilAttachment->imageView != VK_NULL_HANDLE)) {
            auto stencil_view_state = Get<vvl::ImageView>(rendering_info.pStencilAttachment->imageView);
            if (stencil_view_state && !(stencil_view_state->image_state->create_flags & VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT)) {
                skip |= LogError("VUID-VkRenderingInfo-imageView-06107",
                                 LogObjectList(objlist, rendering_info.pStencilAttachment->imageView),
                                 rendering_info_loc.dot(Field::pStencilAttachment).dot(Field::imageView),
                                 "must be created with VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT.\nHint: This can be allowed if the "
                                 "fragmentDensityMapNonSubsampledImages feature is enabled.");
            }
        }
    }

    if ((fdm_image_view->inherited_usage & VK_IMAGE_USAGE_FRAGMENT_DENSITY_MAP_BIT_EXT) == 0) {
        skip |= LogError("VUID-VkRenderingFragmentDensityMapAttachmentInfoEXT-imageView-06158",
                         LogObjectList(objlist, fdm_attachment_info.imageView, fdm_image_state->Handle()), view_loc,
                         "references %s which was not created with VK_IMAGE_USAGE_FRAGMENT_DENSITY_MAP_BIT_EXT.\n%s",
                         FormatHandle(fdm_image_state->Handle()).c_str(), fdm_image_view->DescribeImageUsage(*this).c_str());
    }
    if ((fdm_image_state->create_flags & VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT) != 0) {
        skip |= LogError("VUID-VkRenderingFragmentDensityMapAttachmentInfoEXT-imageView-06159",
                         LogObjectList(objlist, fdm_attachment_info.imageView, fdm_image_state->Handle()), view_loc,
                         "references %s which was created with VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT "
                         "(VkRenderingFragmentDensityMapAttachmentInfoEXT is for non-subsampled images).",
                         FormatHandle(fdm_image_state->Handle()).c_str());
    }
    int32_t layer_count = static_cast<int32_t>(fdm_image_view->normalized_subresource_range.layerCount);
    if (layer_count != 1 && !enabled_features.multiview && api_version < VK_API_VERSION_1_1) {
        skip |= LogError("VUID-VkRenderingFragmentDensityMapAttachmentInfoEXT-apiVersion-07908",
                         LogObjectList(objlist, fdm_attachment_info.imageView), view_loc,
                         "must have a layerCount (%" PRId32
                         ") equal to 1.\nHint: This can be allowed in some cases if the multiview feature is enabled.",
                         layer_count);
    }
    if ((rendering_info.viewMask == 0) && (layer_count != 1) &&
        (rendering_info.flags & VK_RENDERING_PER_LAYER_FRAGMENT_DENSITY_BIT_VALVE) == 0) {
        skip |= LogError("VUID-VkRenderingInfo-imageView-06109", LogObjectList(objlist, fdm_attachment_info.imageView), view_loc,
                         "must have a layerCount (%" PRId32
                         ") equal to 1 when viewMask is equal to 0 and flags does not contain "
                         "VK_RENDERING_PER_LAYER_FRAGMENT_DENSITY_BIT_VALVE",
                         layer_count);
    }

    if ((rendering_info.viewMask != 0) && (layer_count <= MostSignificantBit(rendering_info.viewMask))) {
        skip |= LogError("VUID-VkRenderingInfo-imageView-06108", LogObjectList(objlist, fdm_attachment_info.imageView), view_loc,
                         "must have a layerCount (%" PRId32
                         ") greater than the index of the most significant bit (%d) in viewMask (0x%" PRIx32 ")",
                         layer_count, MostSignificantBit(rendering_info.viewMask), rendering_info.viewMask);
    }

    const VkComponentMapping components = fdm_image_view->create_info.components;
    if (!IsIdentitySwizzle(components)) {
        skip |= LogError("VUID-VkRenderingInfo-imageView-09486", LogObjectList(objlist, fdm_image_view->Handle()), view_loc,
                         "has a non-identity swizzle component, here are the actual swizzle values:\n%s",
                         string_VkComponentMapping(components).c_str());
    }

    const auto* device_group_begin_info = vku::FindStructInPNextChain<VkDeviceGroupRenderPassBeginInfo>(rendering_info.pNext);
    const bool non_zero_device_render_area = device_group_begin_info && device_group_begin_info->deviceRenderAreaCount != 0;
    if (!non_zero_device_render_area) {
        // Upcasting to handle overflow
        const VkRect2D& render_area = rendering_info.renderArea;
        const int64_t x_adjusted_extent =
            static_cast<int64_t>(render_area.offset.x) + static_cast<int64_t>(render_area.extent.width);
        const int64_t y_adjusted_extent =
            static_cast<int64_t>(render_area.offset.y) + static_cast<int64_t>(render_area.extent.height);

        if (fdm_image_state->GetExtent().width <
            vvl::GetQuotientCeil(
                x_adjusted_extent,
                static_cast<int64_t>(phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.width))) {
            skip |=
                LogError("VUID-VkRenderingInfo-pNext-06112",
                         LogObjectList(objlist, fdm_attachment_info.imageView, fdm_image_state->Handle()),
                         rendering_info_loc.pNext(Struct::VkRenderingFragmentDensityMapAttachmentInfoEXT, Field::imageView),
                         "width (%" PRIu32 ") must not be less than (pRenderingInfo->renderArea.offset.x (%" PRId32
                         ") + pRenderingInfo->renderArea.extent.width (%" PRIu32
                         ") ) / VkPhysicalDeviceFragmentDensityMapPropertiesEXT::maxFragmentDensityTexelSize.width (%" PRIu32 ").",
                         fdm_image_state->GetExtent().width, render_area.offset.x, render_area.extent.width,
                         phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.width);
        }
        if (fdm_image_state->GetExtent().height <
            vvl::GetQuotientCeil(
                y_adjusted_extent,
                static_cast<int64_t>(phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.height))) {
            skip |=
                LogError("VUID-VkRenderingInfo-pNext-06114",
                         LogObjectList(objlist, fdm_attachment_info.imageView, fdm_image_state->Handle()),
                         rendering_info_loc.pNext(Struct::VkRenderingFragmentDensityMapAttachmentInfoEXT, Field::imageView),
                         "height (%" PRIu32 ") must not be less than (pRenderingInfo->renderArea.offset.y (%" PRId32
                         ") + pRenderingInfo->renderArea.extent.height (%" PRIu32
                         ") ) / VkPhysicalDeviceFragmentDensityMapPropertiesEXT::maxFragmentDensityTexelSize.height (%" PRIu32 ").",
                         fdm_image_state->GetExtent().height, render_area.offset.y, render_area.extent.height,
                         phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.height);
        }
    }

    return skip;
}

bool CoreChecks::ValidateBeginRenderingFragmentShadingRate(
    const LogObjectList& objlist, const VkRenderingFragmentShadingRateAttachmentInfoKHR& fsr_attachment_info,
    const VkRenderingInfo& rendering_info, const Location& rendering_info_loc) const {
    bool skip = false;
    if (fsr_attachment_info.imageView == VK_NULL_HANDLE) {
        return skip;
    }

    auto view_state = Get<vvl::ImageView>(fsr_attachment_info.imageView);
    ASSERT_AND_RETURN_SKIP(view_state);
    const LogObjectList view_objlist(objlist, view_state->Handle());
    if (rendering_info.viewMask == 0) {
        if (view_state->normalized_subresource_range.layerCount != 1 &&
            view_state->normalized_subresource_range.layerCount < rendering_info.layerCount) {
            skip |= LogError("VUID-VkRenderingInfo-imageView-06123", view_objlist, rendering_info_loc.dot(Field::layerCount),
                             "is (%" PRIu32
                             ") but VkRenderingFragmentShadingRateAttachmentInfoKHR::imageView was created with (%" PRIu32 ").",
                             rendering_info.layerCount, view_state->normalized_subresource_range.layerCount);
        }
    } else {
        int highest_view_bit = MostSignificantBit(rendering_info.viewMask);
        int32_t layer_count = view_state->normalized_subresource_range.layerCount;
        if (layer_count != 1 && layer_count <= highest_view_bit) {
            skip |= LogError("VUID-VkRenderingInfo-imageView-06124", view_objlist,
                             rendering_info_loc.pNext(Struct::VkRenderingFragmentShadingRateAttachmentInfoKHR, Field::imageView),
                             "has a layerCount (%" PRId32
                             ") but must either be equal to 1 or greater than the index of the most "
                             "significant bit (%d) in viewMask (0x%" PRIx32 ")",
                             layer_count, highest_view_bit, rendering_info.viewMask);
        }
    }

    if ((view_state->inherited_usage & VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR) == 0) {
        skip |=
            LogError("VUID-VkRenderingFragmentShadingRateAttachmentInfoKHR-imageView-06148", view_objlist,
                     rendering_info_loc.pNext(Struct::VkRenderingFragmentShadingRateAttachmentInfoKHR, Field::imageView),
                     "references an image which was not created with VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR.\n%s",
                     view_state->DescribeImageUsage(*this).c_str());
    }

    const VkComponentMapping components = view_state->create_info.components;
    if (!IsIdentitySwizzle(components)) {
        skip |= LogError("VUID-VkRenderingInfo-imageView-09485", view_objlist,
                         rendering_info_loc.pNext(Struct::VkRenderingFragmentShadingRateAttachmentInfoKHR, Field::imageView),
                         "has a non-identity swizzle component, here are the actual swizzle values:\n%s",
                         string_VkComponentMapping(components).c_str());
    }

    skip |= ValidateBeginRenderingFragmentShadingRateRenderArea(objlist, *view_state, fsr_attachment_info, rendering_info,
                                                                rendering_info_loc);
    return skip;
}

bool CoreChecks::ValidateBeginRenderingFragmentShadingRateRenderArea(
    const LogObjectList& objlist, const vvl::ImageView& view_state,
    const VkRenderingFragmentShadingRateAttachmentInfoKHR& fsr_attachment_info, const VkRenderingInfo& rendering_info,
    const Location& rendering_info_loc) const {
    bool skip = false;

    // All these VUs can be skipped if all conditions are met
    if (enabled_features.maintenance7 && phys_dev_ext_props.maintenance7_props.robustFragmentShadingRateAttachmentAccess &&
        view_state.create_info.subresourceRange.baseMipLevel == 0) {
        return skip;
    }

    const LogObjectList view_objlist(objlist, view_state.Handle());
    const auto* device_group_begin_info = vku::FindStructInPNextChain<VkDeviceGroupRenderPassBeginInfo>(rendering_info.pNext);
    const bool non_zero_device_render_area = device_group_begin_info && device_group_begin_info->deviceRenderAreaCount != 0;
    if (!non_zero_device_render_area) {
        const VkRect2D& render_area = rendering_info.renderArea;
        // Upcasting to handle overflow
        const int64_t x_adjusted_extent =
            static_cast<int64_t>(render_area.offset.x) + static_cast<int64_t>(render_area.extent.width);
        const int64_t y_adjusted_extent =
            static_cast<int64_t>(render_area.offset.y) + static_cast<int64_t>(render_area.extent.height);

        if (static_cast<int64_t>(view_state.image_state->GetExtent().width) <
            vvl::GetQuotientCeil(x_adjusted_extent,
                                 static_cast<int64_t>(fsr_attachment_info.shadingRateAttachmentTexelSize.width))) {
            skip |= LogError("VUID-VkRenderingInfo-pNext-06119", view_objlist,
                             rendering_info_loc.pNext(Struct::VkRenderingFragmentShadingRateAttachmentInfoKHR, Field::imageView),
                             "width (%" PRIu32 ") must not be less than (pRenderingInfo->renderArea.offset.x (%" PRId32
                             ") + pRenderingInfo->renderArea.extent.width (%" PRIu32
                             ") ) / shadingRateAttachmentTexelSize.width (%" PRIu32 ").%s",
                             view_state.image_state->GetExtent().width, render_area.offset.x, render_area.extent.width,
                             fsr_attachment_info.shadingRateAttachmentTexelSize.width,
                             enabled_features.maintenance7
                                 ? ""
                                 : "\nHint: This can be allowed in some cases if maintenance7 feature is enabled.");
        }

        if (static_cast<int64_t>(view_state.image_state->GetExtent().height) <
            vvl::GetQuotientCeil(y_adjusted_extent,
                                 static_cast<int64_t>(fsr_attachment_info.shadingRateAttachmentTexelSize.height))) {
            skip |= LogError("VUID-VkRenderingInfo-pNext-06121", view_objlist,
                             rendering_info_loc.pNext(Struct::VkRenderingFragmentShadingRateAttachmentInfoKHR, Field::imageView),
                             "height (%" PRIu32 ") must not be less than (pRenderingInfo->renderArea.offset.y (%" PRId32
                             ") + pRenderingInfo->renderArea.extent.height (%" PRIu32
                             ") ) / shadingRateAttachmentTexelSize.height (%" PRIu32 ").%s",
                             view_state.image_state->GetExtent().height, render_area.offset.y, render_area.extent.height,
                             fsr_attachment_info.shadingRateAttachmentTexelSize.height,
                             enabled_features.maintenance7
                                 ? ""
                                 : "\nHint: This can be allowed in some cases if maintenance7 feature is enabled.");
        }
    } else {
        if (device_group_begin_info) {
            for (uint32_t deviceRenderAreaIndex = 0; deviceRenderAreaIndex < device_group_begin_info->deviceRenderAreaCount;
                 ++deviceRenderAreaIndex) {
                const int32_t offset_x = device_group_begin_info->pDeviceRenderAreas[deviceRenderAreaIndex].offset.x;
                const uint32_t width = device_group_begin_info->pDeviceRenderAreas[deviceRenderAreaIndex].extent.width;
                const int32_t offset_y = device_group_begin_info->pDeviceRenderAreas[deviceRenderAreaIndex].offset.y;
                const uint32_t height = device_group_begin_info->pDeviceRenderAreas[deviceRenderAreaIndex].extent.height;

                vvl::Image* image_state = view_state.image_state.get();
                if (image_state->GetExtent().width <
                    vvl::GetQuotientCeil(offset_x + width, fsr_attachment_info.shadingRateAttachmentTexelSize.width)) {
                    skip |= LogError(
                        "VUID-VkRenderingInfo-pNext-06120", view_objlist,
                        rendering_info_loc.pNext(Struct::VkRenderingFragmentShadingRateAttachmentInfoKHR, Field::imageView),
                        "width (%" PRIu32 ") must not be less than (VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32
                        "].offset.x (%" PRId32 ") + VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32
                        "].extent.width (%" PRIu32 ") ) / shadingRateAttachmentTexelSize.width (%" PRIu32 ").%s",
                        image_state->GetExtent().width, deviceRenderAreaIndex, offset_x, deviceRenderAreaIndex, width,
                        fsr_attachment_info.shadingRateAttachmentTexelSize.width,
                        enabled_features.maintenance7
                            ? ""
                            : "\nHint: This can be allowed in some cases if maintenance7 feature is enabled.");
                }
                if (image_state->GetExtent().height <
                    vvl::GetQuotientCeil(offset_y + height, fsr_attachment_info.shadingRateAttachmentTexelSize.height)) {
                    skip |= LogError(
                        "VUID-VkRenderingInfo-pNext-06122", view_objlist,
                        rendering_info_loc.pNext(Struct::VkRenderingFragmentShadingRateAttachmentInfoKHR, Field::imageView),
                        "height (%" PRIu32 ") must not be less than (VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32
                        "].offset.y (%" PRId32 ") + VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32
                        "].extent.height (%" PRIu32
                        ") ) / shadingRateAttachmentTexelSize.height "
                        "(%" PRIu32 ").%s",
                        image_state->GetExtent().height, deviceRenderAreaIndex, offset_y, deviceRenderAreaIndex, height,
                        fsr_attachment_info.shadingRateAttachmentTexelSize.height,
                        enabled_features.maintenance7
                            ? ""
                            : "\nHint: This can be allowed in some cases if maintenance7 feature is enabled.");
                }
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidateBeginRenderingSampleCount(const LogObjectList& objlist, const VkRenderingInfo& rendering_info,
                                                   const Location& rendering_info_loc) const {
    bool skip = false;
    const VkSampleCountFlagBits unused = VK_SAMPLE_COUNT_FLAG_BITS_MAX_ENUM;

    // If the AMD/NV extension are enabled, then we only check color attachments
    if (!IsMixSamplingSupported()) {
        VkSampleCountFlagBits color_sample_count = unused;
        uint32_t first_color_index = 0;
        for (uint32_t i = 0; i < rendering_info.colorAttachmentCount; ++i) {
            const VkRenderingAttachmentInfo& color_attachment = rendering_info.pColorAttachments[i];
            if (color_attachment.imageView == VK_NULL_HANDLE) {
                continue;
            }
            const auto image_view = Get<vvl::ImageView>(color_attachment.imageView);
            ASSERT_AND_CONTINUE(image_view);
            if (color_sample_count == unused) {
                color_sample_count = image_view->samples;
                first_color_index = i;
            }
            if (color_sample_count != image_view->samples) {
                const LogObjectList view_objlist(objlist, color_attachment.imageView,
                                                 rendering_info.pColorAttachments[first_color_index].imageView);
                skip |= LogError("VUID-VkRenderingInfo-multisampledRenderToSingleSampled-06857", view_objlist,
                                 rendering_info_loc.dot(Field::pColorAttachments, i).dot(Field::imageView),
                                 "was created with %s, but the pColorAttachments[%" PRIu32 "].imageView was created with %s.",
                                 string_VkSampleCountFlagBits(image_view->samples), first_color_index,
                                 string_VkSampleCountFlagBits(color_sample_count));
                return skip;
            }
        }

        VkSampleCountFlagBits depth_sample_count = unused;
        if (rendering_info.pDepthAttachment && rendering_info.pDepthAttachment->imageView != VK_NULL_HANDLE) {
            const auto image_view = Get<vvl::ImageView>(rendering_info.pDepthAttachment->imageView);
            ASSERT_AND_RETURN_SKIP(image_view);
            depth_sample_count = image_view->samples;
        }

        VkSampleCountFlagBits stencil_sample_count = unused;
        if (rendering_info.pStencilAttachment && rendering_info.pStencilAttachment->imageView != VK_NULL_HANDLE) {
            const auto image_view = Get<vvl::ImageView>(rendering_info.pStencilAttachment->imageView);
            ASSERT_AND_RETURN_SKIP(image_view);
            stencil_sample_count = image_view->samples;
        }

        // Now we have sample from all 3 (color, depth, stencil), check each combo to produce a helpful message
        if (depth_sample_count != stencil_sample_count && depth_sample_count != unused && stencil_sample_count != unused) {
            const LogObjectList view_objlist(objlist, rendering_info.pDepthAttachment->imageView,
                                             rendering_info.pStencilAttachment->imageView);
            skip |= LogError("VUID-VkRenderingInfo-multisampledRenderToSingleSampled-06857", view_objlist,
                             rendering_info_loc.dot(Field::pDepthAttachment).dot(Field::imageView),
                             "was created with %s, but the pStencilAttachment->imageView was created with %s.",
                             string_VkSampleCountFlagBits(depth_sample_count), string_VkSampleCountFlagBits(stencil_sample_count));
        } else if (depth_sample_count != color_sample_count && depth_sample_count != unused && color_sample_count != unused) {
            const LogObjectList view_objlist(objlist, rendering_info.pDepthAttachment->imageView,
                                             rendering_info.pColorAttachments[first_color_index].imageView);
            skip |= LogError("VUID-VkRenderingInfo-multisampledRenderToSingleSampled-06857", view_objlist,
                             rendering_info_loc.dot(Field::pDepthAttachment).dot(Field::imageView),
                             "was created with %s, but the pColorAttachments[%" PRIu32 "].imageView was created with %s.",
                             string_VkSampleCountFlagBits(depth_sample_count), first_color_index,
                             string_VkSampleCountFlagBits(color_sample_count));
        } else if (stencil_sample_count != color_sample_count && stencil_sample_count != unused && color_sample_count != unused) {
            const LogObjectList view_objlist(objlist, rendering_info.pStencilAttachment->imageView,
                                             rendering_info.pColorAttachments[first_color_index].imageView);
            skip |= LogError("VUID-VkRenderingInfo-multisampledRenderToSingleSampled-06857", view_objlist,
                             rendering_info_loc.dot(Field::pStencilAttachment).dot(Field::imageView),
                             "was created with %s, but the pColorAttachments[%" PRIu32 "].imageView was created with %s.",
                             string_VkSampleCountFlagBits(stencil_sample_count), first_color_index,
                             string_VkSampleCountFlagBits(color_sample_count));
        }

    } else if (!enabled_features.multisampledRenderToSingleSampled) {
        // If all things are disabled, everything must match
        VkSampleCountFlagBits first_sample_count = unused;
        uint32_t first_color_index = 0;
        for (uint32_t j = 0; j < rendering_info.colorAttachmentCount; ++j) {
            const VkRenderingAttachmentInfo& color_attachment = rendering_info.pColorAttachments[j];
            if (color_attachment.imageView == VK_NULL_HANDLE) {
                continue;
            }

            const auto image_view = Get<vvl::ImageView>(color_attachment.imageView);
            ASSERT_AND_CONTINUE(image_view);
            if (first_sample_count == unused) {
                first_sample_count = image_view->samples;
                first_color_index = j;
            }
            if (first_sample_count != image_view->samples) {
                const LogObjectList view_objlist(objlist, color_attachment.imageView,
                                                 rendering_info.pColorAttachments[first_color_index].imageView);
                skip |= LogError("VUID-VkRenderingInfo-imageView-09429", view_objlist,
                                 rendering_info_loc.dot(Field::pColorAttachments, j).dot(Field::imageView),
                                 "was created with %s, but pColorAttachments[%" PRIu32
                                 "].imageView was created with %s.\nHint: This can be "
                                 "allowed in some cases if the multisampledRenderToSingleSampled feature is enabled.",
                                 string_VkSampleCountFlagBits(image_view->samples), first_color_index,
                                 string_VkSampleCountFlagBits(first_sample_count));
            }
        }
    } else if (enabled_features.multisampledRenderToSingleSampled) {
        skip |= ValidateBeginRenderingMultisampledRenderToSingleSampled(objlist, rendering_info, rendering_info_loc);
    }

    return skip;
}

bool CoreChecks::ValidateBeginRenderingDeviceGroup(const LogObjectList& objlist, const VkRenderingInfo& rendering_info,
                                                   const Location& rendering_info_loc) const {
    bool skip = false;
    const auto* device_group_begin_info = vku::FindStructInPNextChain<VkDeviceGroupRenderPassBeginInfo>(rendering_info.pNext);

    const bool non_zero_device_render_area = device_group_begin_info && device_group_begin_info->deviceRenderAreaCount != 0;
    if (!non_zero_device_render_area) {
        const VkRect2D& render_area = rendering_info.renderArea;
        // if the renderArea was set with garbage, only want to report 1 error
        if (render_area.offset.x < 0) {
            skip |= LogError("VUID-VkRenderingInfo-pNext-06077", objlist,
                             rendering_info_loc.dot(Field::renderArea).dot(Field::offset).dot(Field::x),
                             "is %" PRId32 " (offset can't be negative).", render_area.offset.x);
        } else if (render_area.offset.y < 0) {
            skip |= LogError("VUID-VkRenderingInfo-pNext-06078", objlist,
                             rendering_info_loc.dot(Field::renderArea).dot(Field::offset).dot(Field::y),
                             "is %" PRId32 " (offset can't be negative).", render_area.offset.y);
        } else if (render_area.extent.width == 0) {
            skip |= LogError("VUID-VkRenderingInfo-None-08994", objlist,
                             rendering_info_loc.dot(Field::renderArea).dot(Field::extent).dot(Field::width), "is zero.");
        } else if (render_area.extent.height == 0) {
            skip |= LogError("VUID-VkRenderingInfo-None-08995", objlist,
                             rendering_info_loc.dot(Field::renderArea).dot(Field::extent).dot(Field::height), "is zero.");
        }

        // Upcasting to handle overflow
        const int64_t x_adjusted_extent =
            static_cast<int64_t>(render_area.offset.x) + static_cast<int64_t>(render_area.extent.width);
        const int64_t y_adjusted_extent =
            static_cast<int64_t>(render_area.offset.y) + static_cast<int64_t>(render_area.extent.height);
        if (x_adjusted_extent > phys_dev_props.limits.maxFramebufferWidth) {
            skip |= LogError("VUID-VkRenderingInfo-pNext-07815", objlist, rendering_info_loc.dot(Field::renderArea),
                             "offset.x (%" PRId32 ") + extent.width (%" PRIu32
                             ") is not less than or equal to maxFramebufferWidth (%" PRIu32 ").",
                             render_area.offset.x, render_area.extent.width, phys_dev_props.limits.maxFramebufferWidth);
        }
        if (y_adjusted_extent > phys_dev_props.limits.maxFramebufferHeight) {
            skip |= LogError("VUID-VkRenderingInfo-pNext-07816", objlist, rendering_info_loc.dot(Field::renderArea),
                             "offset.y (%" PRId32 ") + extent.height (%" PRIu32
                             ") is not less than or equal to maxFramebufferHeight (%" PRIu32 ").",
                             render_area.offset.y, render_area.extent.height, phys_dev_props.limits.maxFramebufferHeight);
        }
    }

    if (!device_group_begin_info) {
        return skip;
    }

    for (uint32_t dra_i = 0; dra_i < device_group_begin_info->deviceRenderAreaCount; ++dra_i) {
        const Location group_loc =
            rendering_info_loc.pNext(Struct::VkDeviceGroupRenderPassBeginInfo, Field::pDeviceRenderAreas, dra_i);
        const VkRect2D render_area = device_group_begin_info->pDeviceRenderAreas[dra_i];
        const int32_t offset_x = render_area.offset.x;
        const uint32_t width = render_area.extent.width;
        const int32_t offset_y = render_area.offset.y;
        const uint32_t height = render_area.extent.height;

        if (offset_x < 0) {
            skip |= LogError("VUID-VkDeviceGroupRenderPassBeginInfo-offset-06166", objlist,
                             group_loc.dot(Field::offset).dot(Field::x), "is %" PRId32 " (offset can't be negative).", offset_x);
        } else if (offset_y < 0) {
            skip |= LogError("VUID-VkDeviceGroupRenderPassBeginInfo-offset-06167", objlist,
                             group_loc.dot(Field::offset).dot(Field::y), "is %" PRId32 " (offset can't be negative).", offset_y);
        } else if (width == 0) {
            skip |= LogError("VUID-VkDeviceGroupRenderPassBeginInfo-extent-08998", objlist,
                             group_loc.dot(Field::extent).dot(Field::width), "is zero.");
        } else if (height == 0) {
            skip |= LogError("VUID-VkDeviceGroupRenderPassBeginInfo-extent-08999", objlist,
                             group_loc.dot(Field::extent).dot(Field::height), "is zero.");
        }

        if ((offset_x + width) > phys_dev_props.limits.maxFramebufferWidth) {
            skip |= LogError("VUID-VkDeviceGroupRenderPassBeginInfo-offset-06168", objlist, group_loc,
                             "sum of offset.x (%" PRId32 ") and extent.width (%" PRIu32
                             ") is greater than maxFramebufferWidth (%" PRIu32 ").",
                             offset_x, width, phys_dev_props.limits.maxFramebufferWidth);
        }
        if ((offset_y + height) > phys_dev_props.limits.maxFramebufferHeight) {
            skip |= LogError("VUID-VkDeviceGroupRenderPassBeginInfo-offset-06169", objlist, group_loc,
                             "sum of offset.y (%" PRId32 ") and extent.height (%" PRIu32
                             ") is greater than maxFramebufferHeight (%" PRIu32 ").",
                             offset_y, height, phys_dev_props.limits.maxFramebufferHeight);
        }

        for (uint32_t j = 0; j < rendering_info.colorAttachmentCount; ++j) {
            if (rendering_info.pColorAttachments[j].imageView == VK_NULL_HANDLE) continue;
            auto image_view_state = Get<vvl::ImageView>(rendering_info.pColorAttachments[j].imageView);
            ASSERT_AND_CONTINUE(image_view_state);
            vvl::Image* image_state = image_view_state->image_state.get();
            if (image_state->GetExtent().width < offset_x + width) {
                skip |= LogError(
                    "VUID-VkRenderingInfo-pNext-06083", LogObjectList(objlist, image_view_state->Handle(), image_state->Handle()),
                    rendering_info_loc.dot(Field::pColorAttachments, j).dot(Field::imageView),
                    "width (%" PRIu32
                    ") must be greater than or equal to "
                    "VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].offset.x (%" PRId32
                    ") + VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].extent.width (%" PRIu32 ").",
                    image_state->GetExtent().width, dra_i, offset_x, dra_i, width);
            }
            if (image_state->GetExtent().height < offset_y + height) {
                skip |= LogError(
                    "VUID-VkRenderingInfo-pNext-06084", LogObjectList(objlist, image_view_state->Handle(), image_state->Handle()),
                    rendering_info_loc.dot(Field::pColorAttachments, j).dot(Field::imageView),
                    "height (%" PRIu32
                    ") must be greater than or equal to "
                    "VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].offset.y (%" PRId32
                    ") + VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].extent.height (%" PRIu32 ").",
                    image_state->GetExtent().height, dra_i, offset_y, dra_i, height);
            }
        }

        if (rendering_info.pDepthAttachment && rendering_info.pDepthAttachment->imageView != VK_NULL_HANDLE) {
            auto depth_view_state = Get<vvl::ImageView>(rendering_info.pDepthAttachment->imageView);
            ASSERT_AND_RETURN_SKIP(depth_view_state);
            vvl::Image* image_state = depth_view_state->image_state.get();
            if (image_state->GetExtent().width < offset_x + width) {
                skip |= LogError(
                    "VUID-VkRenderingInfo-pNext-06083", LogObjectList(objlist, depth_view_state->Handle(), image_state->Handle()),
                    rendering_info_loc.dot(Field::pDepthAttachment).dot(Field::imageView),
                    "width (%" PRIu32
                    ") must be greater than or equal to "
                    "VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].offset.x (%" PRId32
                    ") + VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].extent.width (%" PRIu32 ").",
                    image_state->GetExtent().width, dra_i, offset_x, dra_i, width);
            }
            if (image_state->GetExtent().height < offset_y + height) {
                skip |= LogError(
                    "VUID-VkRenderingInfo-pNext-06084", LogObjectList(objlist, depth_view_state->Handle(), image_state->Handle()),
                    rendering_info_loc.dot(Field::pDepthAttachment).dot(Field::imageView),
                    "height (%" PRIu32
                    ") must be greater than or equal to "
                    "VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].offset.y (%" PRId32
                    ") + VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].extent.height (%" PRIu32 ").",
                    image_state->GetExtent().height, dra_i, offset_y, dra_i, height);
            }
        }

        if (rendering_info.pStencilAttachment && rendering_info.pStencilAttachment->imageView != VK_NULL_HANDLE) {
            auto stencil_view_state = Get<vvl::ImageView>(rendering_info.pStencilAttachment->imageView);
            ASSERT_AND_RETURN_SKIP(stencil_view_state);
            vvl::Image* image_state = stencil_view_state->image_state.get();
            if (image_state->GetExtent().width < offset_x + width) {
                skip |= LogError(
                    "VUID-VkRenderingInfo-pNext-06083", LogObjectList(objlist, stencil_view_state->Handle(), image_state->Handle()),
                    rendering_info_loc.dot(Field::pStencilAttachment).dot(Field::imageView),
                    "width (%" PRIu32
                    ") must be greater than or equal to "
                    "VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].offset.x (%" PRId32
                    ") + VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].extent.width (%" PRIu32 ").",
                    image_state->GetExtent().width, dra_i, offset_x, dra_i, width);
            }
            if (image_state->GetExtent().height < offset_y + height) {
                skip |= LogError(
                    "VUID-VkRenderingInfo-pNext-06084", LogObjectList(objlist, stencil_view_state->Handle(), image_state->Handle()),
                    rendering_info_loc.dot(Field::pStencilAttachment).dot(Field::imageView),
                    "height (%" PRIu32
                    ") must be greater than or equal to "
                    "VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].offset.y (%" PRId32
                    ") + VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32 "].extent.height (%" PRIu32 ").",
                    image_state->GetExtent().height, dra_i, offset_y, dra_i, height);
            }
        }

        const auto* fragment_density_map_attachment_info =
            vku::FindStructInPNextChain<VkRenderingFragmentDensityMapAttachmentInfoEXT>(rendering_info.pNext);
        if (fragment_density_map_attachment_info && fragment_density_map_attachment_info->imageView != VK_NULL_HANDLE) {
            auto view_state = Get<vvl::ImageView>(fragment_density_map_attachment_info->imageView);
            ASSERT_AND_RETURN_SKIP(view_state);
            vvl::Image* image_state = view_state->image_state.get();
            ASSERT_AND_RETURN_SKIP(image_state);
            if (image_state->GetExtent().width <
                vvl::GetQuotientCeil(offset_x + width,
                                     phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.width)) {
                skip |= LogError(
                    "VUID-VkRenderingInfo-pNext-06113", LogObjectList(objlist, view_state->Handle(), image_state->Handle()),
                    rendering_info_loc.pNext(Struct::VkRenderingFragmentDensityMapAttachmentInfoEXT, Field::imageView),
                    "width (%" PRIu32 ") must not be less than (VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32
                    "].offset.x (%" PRId32 ") + VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32
                    "].extent.width (%" PRIu32
                    ") ) / VkPhysicalDeviceFragmentDensityMapPropertiesEXT::maxFragmentDensityTexelSize.width (%" PRIu32 ").",
                    image_state->GetExtent().width, dra_i, offset_x, dra_i, width,
                    phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.width);
            }
            if (image_state->GetExtent().height <
                vvl::GetQuotientCeil(offset_y + height,
                                     phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.height)) {
                skip |= LogError(
                    "VUID-VkRenderingInfo-pNext-06115", LogObjectList(objlist, view_state->Handle(), image_state->Handle()),
                    rendering_info_loc.pNext(Struct::VkRenderingFragmentDensityMapAttachmentInfoEXT, Field::imageView),
                    "height (%" PRIu32 ") must not be less than (VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32
                    "].offset.y (%" PRId32 ") + VkDeviceGroupRenderPassBeginInfo::pDeviceRenderAreas[%" PRIu32
                    "].extent.height (%" PRIu32
                    ") ) / VkPhysicalDeviceFragmentDensityMapPropertiesEXT::maxFragmentDensityTexelSize.height (%" PRIu32 ").",
                    image_state->GetExtent().height, dra_i, offset_y, dra_i, height,
                    phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.height);
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidateBeginRenderingMultisampledRenderToSingleSampled(const LogObjectList& objlist,
                                                                         const VkRenderingInfo& rendering_info,
                                                                         const Location& rendering_info_loc) const {
    bool skip = false;

    const auto* msrtss_info = vku::FindStructInPNextChain<VkMultisampledRenderToSingleSampledInfoEXT>(rendering_info.pNext);
    if (!msrtss_info) {
        return false;
    }
    for (uint32_t j = 0; j < rendering_info.colorAttachmentCount; ++j) {
        if (rendering_info.pColorAttachments[j].imageView != VK_NULL_HANDLE) {
            if (const auto image_view_state = Get<vvl::ImageView>(rendering_info.pColorAttachments[j].imageView)) {
                skip |= ValidateMultisampledRenderToSingleSampleView(
                    objlist, *image_view_state, *msrtss_info,
                    rendering_info_loc.dot(Field::pColorAttachments, j).dot(Field::imageView), rendering_info_loc);
            }
        }
    }
    if (rendering_info.pDepthAttachment && rendering_info.pDepthAttachment->imageView != VK_NULL_HANDLE) {
        if (const auto depth_view_state = Get<vvl::ImageView>(rendering_info.pDepthAttachment->imageView)) {
            skip |= ValidateMultisampledRenderToSingleSampleView(
                objlist, *depth_view_state, *msrtss_info, rendering_info_loc.dot(Field::pDepthAttachment).dot(Field::imageView),
                rendering_info_loc);
        }
    }
    if (rendering_info.pStencilAttachment && rendering_info.pStencilAttachment->imageView != VK_NULL_HANDLE) {
        if (const auto stencil_view_state = Get<vvl::ImageView>(rendering_info.pStencilAttachment->imageView)) {
            skip |= ValidateMultisampledRenderToSingleSampleView(
                objlist, *stencil_view_state, *msrtss_info, rendering_info_loc.dot(Field::pStencilAttachment).dot(Field::imageView),
                rendering_info_loc);
        }
    }
    if (msrtss_info->rasterizationSamples == VK_SAMPLE_COUNT_1_BIT) {
        skip |= LogError("VUID-VkMultisampledRenderToSingleSampledInfoEXT-rasterizationSamples-06878", objlist,
                         rendering_info_loc.pNext(Struct::VkMultisampledRenderToSingleSampledInfoEXT, Field::rasterizationSamples),
                         "is VK_SAMPLE_COUNT_1_BIT.");
    }
    return skip;
}

// Shared by vkCmdBeginRendering and vkGetDynamicRenderingTilePropertiesQCOM
// QCOM extension can query, so |cb_state| can be null
bool CoreChecks::ValidateRenderingInfo(const vvl::CommandBuffer* cb_state, const LogObjectList& objlist,
                                       const VkRenderingInfo& rendering_info, const Location& rendering_info_loc) const {
    bool skip = false;

    // --- Color
    for (uint32_t i = 0; i < rendering_info.colorAttachmentCount; ++i) {
        const core::RenderingAttachment color_attachment(*this, cb_state, rendering_info, rendering_info.pColorAttachments[i],
                                                         core::RenderingAttachment::Type::Color, objlist,
                                                         rendering_info_loc.dot(Field::pColorAttachments, i));
        skip |= ValidateBeginRenderingColorAttachment(color_attachment);
    }

    // --- Depth
    std::optional<core::RenderingAttachment> depth_attachment;
    if (rendering_info.pDepthAttachment) {
        depth_attachment.emplace(*this, cb_state, rendering_info, *rendering_info.pDepthAttachment,
                                 core::RenderingAttachment::Type::Depth, objlist, rendering_info_loc.dot(Field::pDepthAttachment));
        skip |= ValidateBeginRenderingDepthAttachment(*depth_attachment);
    }

    // --- Stencil
    std::optional<core::RenderingAttachment> stencil_attachment;
    if (rendering_info.pStencilAttachment) {
        stencil_attachment.emplace(*this, cb_state, rendering_info, *rendering_info.pStencilAttachment,
                                   core::RenderingAttachment::Type::Stencil, objlist,
                                   rendering_info_loc.dot(Field::pStencilAttachment));
        skip |= ValidateBeginRenderingStencilAttachment(*stencil_attachment);
    }

    if (depth_attachment.has_value() && stencil_attachment.has_value()) {
        skip |= ValidateBeginRenderingDepthAndStencilAttachment(*depth_attachment, *stencil_attachment);
    }

    // VK_AMD_mixed_attachment_samples / VK_NV_framebuffer_mixed_samples / VK_EXT_multisampled_render_to_single_sampled
    skip |= ValidateBeginRenderingSampleCount(objlist, rendering_info, rendering_info_loc);

    // VK_KHR_device_group
    skip |= ValidateBeginRenderingDeviceGroup(objlist, rendering_info, rendering_info_loc);

    // VK_EXT_fragment_density_map
    if (const auto* fdm_attachment_info =
            vku::FindStructInPNextChain<VkRenderingFragmentDensityMapAttachmentInfoEXT>(rendering_info.pNext)) {
        skip |= ValidateBeginRenderingFragmentDensityMap(objlist, *fdm_attachment_info, rendering_info, rendering_info_loc);
    }

    // VK_KHR_fragment_shading_rate
    if (const auto* fsr_attachment_info =
            vku::FindStructInPNextChain<VkRenderingFragmentShadingRateAttachmentInfoKHR>(rendering_info.pNext)) {
        skip |= ValidateBeginRenderingFragmentShadingRate(objlist, *fsr_attachment_info, rendering_info, rendering_info_loc);
    }

    // VK_ARM_performance_counters_by_region
    if (const auto counters_begin_info =
            vku::FindStructInPNextChain<VkRenderPassPerformanceCountersByRegionBeginInfoARM>(rendering_info.pNext)) {
        uint32_t layer_or_view_count = 0;
        if (rendering_info.viewMask != 0) {
            layer_or_view_count = MostSignificantBit(rendering_info.viewMask) + 1;
        } else {
            layer_or_view_count = rendering_info.layerCount;
        }

        skip |= ValidateRenderPassPerformanceCountersByRegionBeginInfo(*counters_begin_info, objlist, 1u, layer_or_view_count,
                                                                       rendering_info.renderArea, rendering_info_loc);
    }

    // VK_QCOM_tile_shading
    if (enabled_features.tileShading) {
        if (const auto* rp_tile_shading_ci =
                vku::FindStructInPNextChain<VkRenderPassTileShadingCreateInfoQCOM>(rendering_info.pNext)) {
            skip |= ValidateRenderingInfoTileShadingCreateInfo(cb_state, objlist, *rp_tile_shading_ci, rendering_info,
                                                               rendering_info_loc);
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdBeginRendering(VkCommandBuffer commandBuffer, const VkRenderingInfo* pRenderingInfo,
                                                  const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    bool skip = false;
    skip |= ValidateCmd(*cb_state, error_obj.location);

    const Location rendering_info_loc = error_obj.location.dot(Field::pRenderingInfo);

    if (cb_state->IsSecondary() && ((pRenderingInfo->flags & VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT) != 0) &&
        !enabled_features.nestedCommandBuffer) {
        skip |= LogError("VUID-vkCmdBeginRendering-commandBuffer-06068", commandBuffer, rendering_info_loc.dot(Field::flags),
                         "must not include VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT in a secondary command "
                         "buffer.\nHint: This can be allowed if the nestedCommandBuffer feature is enabled.");
    }

    const LogObjectList objlist(commandBuffer);
    skip |= ValidateRenderingInfo(cb_state.get(), objlist, *pRenderingInfo, rendering_info_loc);

    skip |= ValidateBeginRenderingResume(*cb_state, *pRenderingInfo, rendering_info_loc);

    return skip;
}

bool CoreChecks::PreCallValidateGetDynamicRenderingTilePropertiesQCOM(VkDevice device, const VkRenderingInfo* pRenderingInfo,
                                                                      VkTilePropertiesQCOM* pProperties,
                                                                      const ErrorObject& error_obj) const {
    bool skip = false;
    const LogObjectList objlist(device);
    skip |= ValidateRenderingInfo(nullptr, objlist, *pRenderingInfo, error_obj.location.dot(Field::pRenderingInfo));
    return skip;
}

static bool CheckAttachmentNullMismatch(const CoreChecks& validator, const char* vuid, const LogObjectList& objlist,
                                        const VkRenderingAttachmentInfo* resume_attachment,
                                        const VkRenderingAttachmentInfo* suspend_attachment,
                                        const Location& resume_attachment_loc) {
    bool skip = false;
    if ((resume_attachment != nullptr) != (suspend_attachment != nullptr)) {
        if (resume_attachment == nullptr) {
            skip |= validator.LogError(vuid, objlist, resume_attachment_loc,
                                       "is null, but it was not null in the suspended rendering instance.");
        } else {
            skip |= validator.LogError(vuid, objlist, resume_attachment_loc,
                                       "is not null, but it was null in the suspended rendering instance.");
        }
    }
    return skip;
}

static bool CheckAttachmentInfoMismatch(const CoreChecks& validator, const char* vuid, const LogObjectList& objlist,
                                        const VkRenderingAttachmentInfo& resume_attachment,
                                        const VkRenderingAttachmentInfo& suspend_attachment,
                                        const Location& resume_attachment_loc) {
    bool skip = false;
    const char* message = "(%s) does not match %s used by the suspended rendering instance.";
    if (resume_attachment.imageView != suspend_attachment.imageView) {
        const Location loc = resume_attachment_loc.dot(vvl::Field::imageView);
        const std::string resume_handle = validator.FormatHandle(resume_attachment.imageView);
        const std::string suspend_handle = validator.FormatHandle(suspend_attachment.imageView);
        const LogObjectList view_objlist(objlist, resume_attachment.imageView, suspend_attachment.imageView);
        skip |= validator.LogError(vuid, view_objlist, loc, message, resume_handle.c_str(), suspend_handle.c_str());
    } else if (resume_attachment.imageLayout != suspend_attachment.imageLayout) {
        const Location loc = resume_attachment_loc.dot(vvl::Field::imageLayout);
        skip |= validator.LogError(vuid, objlist, loc, message, string_VkImageLayout(resume_attachment.imageLayout),
                                   string_VkImageLayout(suspend_attachment.imageLayout));
    } else if (resume_attachment.resolveMode != suspend_attachment.resolveMode) {
        const Location loc = resume_attachment_loc.dot(vvl::Field::resolveMode);
        skip |= validator.LogError(vuid, objlist, loc, message, string_VkResolveModeFlagBits(resume_attachment.resolveMode),
                                   string_VkResolveModeFlagBits(suspend_attachment.resolveMode));
    } else if (resume_attachment.resolveImageView != suspend_attachment.resolveImageView) {
        const Location loc = resume_attachment_loc.dot(vvl::Field::resolveImageView);
        const std::string resume_handle = validator.FormatHandle(resume_attachment.resolveImageView);
        const std::string suspend_handle = validator.FormatHandle(suspend_attachment.resolveImageView);
        const LogObjectList view_objlist(objlist, resume_attachment.resolveImageView, suspend_attachment.resolveImageView);
        skip |= validator.LogError(vuid, view_objlist, loc, message, resume_handle.c_str(), suspend_handle.c_str());
    } else if (resume_attachment.resolveImageLayout != suspend_attachment.resolveImageLayout) {
        const Location loc = resume_attachment_loc.dot(vvl::Field::resolveImageLayout);
        skip |= validator.LogError(vuid, objlist, loc, message, string_VkImageLayout(resume_attachment.resolveImageLayout),
                                   string_VkImageLayout(suspend_attachment.resolveImageLayout));
    } else if (resume_attachment.loadOp != suspend_attachment.loadOp) {
        const Location loc = resume_attachment_loc.dot(vvl::Field::loadOp);
        skip |= validator.LogError(vuid, objlist, loc, message, string_VkAttachmentLoadOp(resume_attachment.loadOp),
                                   string_VkAttachmentLoadOp(suspend_attachment.loadOp));
    } else if (resume_attachment.storeOp != suspend_attachment.storeOp) {
        const Location loc = resume_attachment_loc.dot(vvl::Field::storeOp);
        skip |= validator.LogError(vuid, objlist, loc, message, string_VkAttachmentStoreOp(resume_attachment.storeOp),
                                   string_VkAttachmentStoreOp(suspend_attachment.storeOp));
    } else if (auto view_state = validator.Get<vvl::ImageView>(resume_attachment.imageView)) {
        if (vkuFormatIsDepthOrStencil(view_state->create_info.format)) {
            if (resume_attachment.clearValue.depthStencil.depth != suspend_attachment.clearValue.depthStencil.depth ||
                resume_attachment.clearValue.depthStencil.stencil != suspend_attachment.clearValue.depthStencil.stencil) {
                const Location clear_value_loc = resume_attachment_loc.dot(vvl::Field::clearValue);
                const Location loc = clear_value_loc.dot(vvl::Field::depthStencil);
                std::ostringstream ss_resume;
                ss_resume << "depth = " << resume_attachment.clearValue.depthStencil.depth
                          << ", stencil = " << resume_attachment.clearValue.depthStencil.stencil;
                std::ostringstream ss_suspend;
                ss_suspend << "(depth = " << suspend_attachment.clearValue.depthStencil.depth
                           << ", stencil = " << suspend_attachment.clearValue.depthStencil.stencil << ")";
                skip |= validator.LogError(vuid, objlist, loc, message, ss_resume.str().c_str(), ss_suspend.str().c_str());
            }
        } else {
            if (std::memcmp(resume_attachment.clearValue.color.uint32, suspend_attachment.clearValue.color.uint32,
                            sizeof(uint32_t) * 4) != 0) {
                const Location clear_value_loc = resume_attachment_loc.dot(vvl::Field::clearValue);
                const Location loc = clear_value_loc.dot(vvl::Field::color);
                std::ostringstream ss_resume;
                ss_resume << std::hex << "0x" << resume_attachment.clearValue.color.uint32[0] << ", 0x"
                          << resume_attachment.clearValue.color.uint32[1] << ", 0x" << resume_attachment.clearValue.color.uint32[2]
                          << ", 0x" << resume_attachment.clearValue.color.uint32[3];
                std::ostringstream ss_suspend;
                ss_suspend << std::hex << "(0x" << suspend_attachment.clearValue.color.uint32[0] << ", 0x"
                           << suspend_attachment.clearValue.color.uint32[1] << ", 0x"
                           << suspend_attachment.clearValue.color.uint32[2] << ", 0x"
                           << suspend_attachment.clearValue.color.uint32[3] << ")";
                skip |= validator.LogError(vuid, objlist, loc, message, ss_resume.str().c_str(), ss_suspend.str().c_str());
            }
        }
    }
    return skip;
}

bool CoreChecks::ValidateSuspendResumeMismatch(const char* vuid, const LogObjectList& objlist,
                                               const VkRenderingInfo& rendering_info, const VkRenderingInfo& last_rendering_info,
                                               const Location& rendering_info_loc) const {
    bool skip = false;

    const bool is_suspend_resume =
        (last_rendering_info.flags & VK_RENDERING_SUSPENDING_BIT) != 0 && (rendering_info.flags & VK_RENDERING_RESUMING_BIT) != 0;

    if (!is_suspend_resume) {
        return skip;
    }
    const VkRenderingInfo& resume_info = rendering_info;
    const VkRenderingInfo& suspend_info = last_rendering_info;
    const Location& resume_info_loc = rendering_info_loc;

    const char* message_str = "(%s) does not match %s used by the suspended rendering instance.";
    const char* message_uint = "(%" PRIu32 ") does not match %" PRIu32 " used by the suspended rendering instance.";

    // Flags to ignore mentioned by the spec
    const VkRenderingFlags ignore_flags =
        VK_RENDERING_RESUMING_BIT | VK_RENDERING_SUSPENDING_BIT | VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT;

    const VkRenderingFlags suspend_compare_flags = suspend_info.flags & ~ignore_flags;
    const VkRenderingFlags resume_compare_flags = resume_info.flags & ~ignore_flags;

    if (resume_compare_flags != suspend_compare_flags) {
        const Location loc = resume_info_loc.dot(vvl::Field::flags);
        skip |= LogError(vuid, objlist, loc, message_str, string_VkRenderingFlags(resume_compare_flags).c_str(),
                         string_VkRenderingFlags(suspend_compare_flags).c_str());
    } else if (resume_info.renderArea.offset.x != suspend_info.renderArea.offset.x ||
               resume_info.renderArea.offset.y != suspend_info.renderArea.offset.y ||
               resume_info.renderArea.extent.width != suspend_info.renderArea.extent.width ||
               resume_info.renderArea.extent.height != suspend_info.renderArea.extent.height) {
        const Location loc = resume_info_loc.dot(vvl::Field::renderArea);
        const std::string suspend_render_area = "(" + string_VkRect2D(suspend_info.renderArea) + ")";
        skip |=
            LogError(vuid, objlist, loc, message_str, string_VkRect2D(resume_info.renderArea).c_str(), suspend_render_area.c_str());
    } else if (resume_info.layerCount != suspend_info.layerCount) {
        const Location loc = resume_info_loc.dot(vvl::Field::layerCount);
        skip |= LogError(vuid, objlist, loc, message_uint, resume_info.layerCount, suspend_info.layerCount);
    } else if (resume_info.viewMask != suspend_info.viewMask) {
        const Location loc = resume_info_loc.dot(vvl::Field::viewMask);
        skip |= LogError(vuid, objlist, loc, message_uint, resume_info.viewMask, suspend_info.viewMask);
    } else if (resume_info.colorAttachmentCount != suspend_info.colorAttachmentCount) {
        const Location loc = resume_info_loc.dot(vvl::Field::colorAttachmentCount);
        skip |= LogError(vuid, objlist, loc, message_uint, resume_info.colorAttachmentCount, suspend_info.colorAttachmentCount);
    }

    if (resume_info.pColorAttachments && suspend_info.pColorAttachments) {
        const uint32_t color_attachment_count = std::min(resume_info.colorAttachmentCount, suspend_info.colorAttachmentCount);
        for (uint32_t i = 0; i < color_attachment_count; i++) {
            const Location attachment_loc = resume_info_loc.dot(vvl::Field::pColorAttachments, i);
            skip |= CheckAttachmentInfoMismatch(*this, vuid, objlist, resume_info.pColorAttachments[i],
                                                suspend_info.pColorAttachments[i], attachment_loc);
        }
        // NOTE: we do not check color attachment for null mismatch (as we do for depth/stencil) because it
        // will never be reported since other validations handle this (either colorAttachmentCount mismatch
        // is detected or the stateless validation detects null pointer for not zero colorAttachmentCount).
    }

    skip |= CheckAttachmentNullMismatch(*this, vuid, objlist, resume_info.pDepthAttachment, suspend_info.pDepthAttachment,
                                        resume_info_loc.dot(vvl::Field::pDepthAttachment));
    if (resume_info.pDepthAttachment && suspend_info.pDepthAttachment) {
        const Location attachment_loc = resume_info_loc.dot(vvl::Field::pDepthAttachment);
        skip |= CheckAttachmentInfoMismatch(*this, vuid, objlist, *resume_info.pDepthAttachment, *suspend_info.pDepthAttachment,
                                            attachment_loc);
    }

    skip |= CheckAttachmentNullMismatch(*this, vuid, objlist, resume_info.pStencilAttachment, suspend_info.pStencilAttachment,
                                        resume_info_loc.dot(vvl::Field::pStencilAttachment));
    if (resume_info.pStencilAttachment && suspend_info.pStencilAttachment) {
        const Location attachment_loc = resume_info_loc.dot(vvl::Field::pStencilAttachment);
        skip |= CheckAttachmentInfoMismatch(*this, vuid, objlist, *resume_info.pStencilAttachment, *suspend_info.pStencilAttachment,
                                            attachment_loc);
    }
    return skip;
}

bool CoreChecks::ValidateBeginRenderingResume(const vvl::CommandBuffer& cb_state, const VkRenderingInfo& rendering_info,
                                              const Location& rendering_info_loc) const {
    bool skip = false;
    if (!cb_state.last_rendering_info.has_value()) {
        return skip;
    }
    // TODO: VUID is being discussed https://gitlab.khronos.org/vulkan/vulkan/-/issues/4554
    skip |= ValidateSuspendResumeMismatch("UNASSIGNED-RenderingInfo-SuspendResume-Mismatch", cb_state.Handle(), rendering_info,
                                          *cb_state.last_rendering_info.value().ptr(), rendering_info_loc);
    return skip;
}

bool CoreChecks::ValidateBeginRenderingExternalDownsample(const core::RenderingAttachment& vvl_attachment) const {
    bool skip = false;
    if (vvl_attachment.info.resolveMode != VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID) {
        return skip;
    }

    if (!enabled_features.externalFormatResolve) {
        skip |=
            LogError("VUID-VkRenderingAttachmentInfo-externalFormatResolve-09323", vvl_attachment.GetObjectList(),
                     vvl_attachment.Loc().dot(Field::resolveMode), "is VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID.");
    }
    const VkRenderingInfo& rendering_info = vvl_attachment.rendering_info;
    if (rendering_info.colorAttachmentCount != 1) {
        skip |= LogError("VUID-VkRenderingInfo-colorAttachmentCount-09320", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveMode),
                         "is VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID and colorAttachmentCount is %" PRIu32 ".",
                         rendering_info.colorAttachmentCount);
    }
    const auto* fragment_density_info_ext =
        vku::FindStructInPNextChain<VkRenderingFragmentDensityMapAttachmentInfoEXT>(rendering_info.pNext);
    if (fragment_density_info_ext && fragment_density_info_ext->imageView != VK_NULL_HANDLE) {
        LogObjectList objlist = vvl_attachment.GetObjectList();
        objlist.add(fragment_density_info_ext->imageView);
        skip |= LogError("VUID-VkRenderingInfo-resolveMode-09321", objlist, vvl_attachment.Loc().dot(Field::resolveMode),
                         "is VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID but "
                         "VkRenderingFragmentDensityMapAttachmentInfoEXT::imageView is not null (%s).",
                         FormatHandle(fragment_density_info_ext->imageView).c_str());
    }
    const auto* fragment_shading_rate_info_khr =
        vku::FindStructInPNextChain<VkRenderingFragmentShadingRateAttachmentInfoKHR>(rendering_info.pNext);
    if (fragment_shading_rate_info_khr && fragment_shading_rate_info_khr->imageView != VK_NULL_HANDLE) {
        LogObjectList objlist = vvl_attachment.GetObjectList();
        objlist.add(fragment_shading_rate_info_khr->imageView);
        skip |= LogError("VUID-VkRenderingInfo-resolveMode-09322", objlist, vvl_attachment.Loc().dot(Field::resolveMode),
                         "is VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID but "
                         "VkRenderingFragmentShadingRateAttachmentInfoKHR::imageView is not null (%s).",
                         FormatHandle(fragment_shading_rate_info_khr->imageView).c_str());
    }

    if (!vvl_attachment.resolve_view_state) {
        skip |= LogError("VUID-VkRenderingAttachmentInfo-resolveMode-09324", vvl_attachment.GetObjectList(),
                         vvl_attachment.Loc().dot(Field::resolveImageView), "is not valid (%s).",
                         FormatHandle(vvl_attachment.info.resolveImageView).c_str());
    } else {
        const vvl::ImageView& resolve_view_state = *vvl_attachment.resolve_view_state;
        if (device_state->android_external_format_resolve_null_color_attachment_prop &&
            resolve_view_state.image_state->GetSamples() != VK_SAMPLE_COUNT_1_BIT) {
            skip |=
                LogError("VUID-VkRenderingAttachmentInfo-nullColorAttachmentWithExternalFormatResolve-09325",
                         vvl_attachment.GetObjectList(), vvl_attachment.Loc().dot(Field::resolveImageView),
                         "image was created with %s.", string_VkSampleCountFlagBits(resolve_view_state.image_state->GetSamples()));
        }
        if (!resolve_view_state.image_state->HasAHBFormat()) {
            skip |= LogError("VUID-VkRenderingAttachmentInfo-resolveMode-09326", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::resolveImageView), "was not created with an external format.");
        }
        if (resolve_view_state.create_info.subresourceRange.layerCount != 1) {
            skip |= LogError("VUID-VkRenderingAttachmentInfo-resolveMode-09327", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::resolveImageView),
                             "was created with subresourceRange.layerCount of %" PRIu32 ".",
                             resolve_view_state.create_info.subresourceRange.layerCount);
        }
        if (vvl_attachment.image_view_state) {
            if (device_state->android_external_format_resolve_null_color_attachment_prop) {
                skip |= LogError("VUID-VkRenderingAttachmentInfo-resolveMode-09328", vvl_attachment.GetObjectList(),
                                 vvl_attachment.Loc().dot(Field::imageView), "is not null (%s).",
                                 FormatHandle(vvl_attachment.info.imageView).c_str());
            } else {
                const VkFormat ahb_resolve_format =
                    device_state->GetExternalFormatResolveANDROID(resolve_view_state.image_state->ahb_format);
                if (ahb_resolve_format != VK_FORMAT_UNDEFINED &&
                    ahb_resolve_format != vvl_attachment.image_view_state->create_info.format) {
                    skip |= LogError("VUID-VkRenderingAttachmentInfo-resolveMode-09330", vvl_attachment.GetObjectList(),
                                     vvl_attachment.Loc().dot(Field::imageView),
                                     "was created with format %s, but resolveImageView has externalFormat %" PRIu64
                                     " which corresponds to needing a color attachment format of %s.",
                                     string_VkFormat(vvl_attachment.image_view_state->create_info.format),
                                     resolve_view_state.image_state->ahb_format, string_VkFormat(ahb_resolve_format));
                }
            }
        } else if (!device_state->android_external_format_resolve_null_color_attachment_prop) {
            skip |= LogError("VUID-VkRenderingAttachmentInfo-resolveMode-09329", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::imageView), "is not valid.");
        }
    }

    return skip;
}

bool CoreChecks::ValidateBeginRenderingColorAttachment(const core::RenderingAttachment& vvl_attachment) const {
    bool skip = false;

    skip |= ValidateRenderingAttachmentInfo(vvl_attachment);
    skip |= ValidateRenderingAttachmentCurrentLayout(vvl_attachment);
    skip |= ValidateBeginRenderingColorResolveAttachment(vvl_attachment);
    // VK_ANDROID_external_format_resolve
    skip |= ValidateBeginRenderingExternalDownsample(vvl_attachment);

    if (vvl_attachment.image_view_state) {
        if (!(vvl_attachment.image_view_state->inherited_usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) {
            skip |= LogError("VUID-VkRenderingInfo-colorAttachmentCount-06087", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::imageView),
                             "references an image which was not created with VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT.\n%s",
                             vvl_attachment.image_view_state->DescribeImageUsage(*this).c_str());
        }
    }

    return skip;
}

bool CoreChecks::ValidateBeginRenderingColorResolveAttachment(const core::RenderingAttachment& vvl_attachment) const {
    bool skip = false;

    const VkRenderingInfo& rendering_info = vvl_attachment.rendering_info;
    if (vvl_attachment.resolve_view_state) {
        const vvl::ImageView& resolve_view_state = *vvl_attachment.resolve_view_state;
        if (rendering_info.viewMask == 0 &&
            rendering_info.layerCount > resolve_view_state.normalized_subresource_range.layerCount) {
            skip |= LogError(
                "VUID-VkRenderingInfo-viewMask-10859", vvl_attachment.GetObjectList(), vvl_attachment.Loc().dot(Field::layerCount),
                "(%" PRIu32 ") is greater than the resolveImageView which was created with a layerCount of %" PRIu32 ".",
                rendering_info.layerCount, resolve_view_state.normalized_subresource_range.layerCount);
        }

        if (rendering_info.viewMask != 0 &&
            resolve_view_state.normalized_subresource_range.layerCount <= (uint32_t)MostSignificantBit(rendering_info.viewMask)) {
            skip |= LogError("VUID-VkRenderingInfo-viewMask-12403", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::resolveImageView),
                             "must have a layerCount (%" PRIu32
                             ") greater than the most significant bit index (%d) in viewMask (0x%" PRIx32 ")",
                             resolve_view_state.normalized_subresource_range.layerCount,
                             MostSignificantBit(rendering_info.viewMask), rendering_info.viewMask);
        }

        if (resolve_view_state.normalized_subresource_range.levelCount != 1) {
            skip |= LogError(
                "VUID-VkRenderingAttachmentInfo-resolveImageView-12487", vvl_attachment.GetObjectList(),
                vvl_attachment.Loc().dot(Field::resolveImageView),
                "was created with mip levelCount %s but only a single mip level (levelCount == 1) is allowed.",
                string_LevelCount(resolve_view_state.image_state->GetMipLevels(), resolve_view_state.create_info.subresourceRange)
                    .c_str());
        }
    }

    if (vvl_attachment.info.resolveMode != VK_RESOLVE_MODE_NONE && vvl_attachment.resolve_view_state) {
        const VkComponentMapping components = vvl_attachment.resolve_view_state->create_info.components;
        if (!IsIdentitySwizzle(components)) {
            skip |= LogError("VUID-VkRenderingInfo-colorAttachmentCount-09480", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::resolveImageView),
                             "has a non-identity swizzle component, here are the actual swizzle values:\n%s",
                             string_VkComponentMapping(components).c_str());
        }

        if ((vvl_attachment.resolve_view_state->inherited_usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0) {
            skip |= LogError("VUID-VkRenderingInfo-colorAttachmentCount-09476", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::resolveImageView),
                             "references an image which was not created with VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT "
                             "(resolveMode is %s).\n%s",
                             string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode),
                             vvl_attachment.resolve_view_state->DescribeImageUsage(*this).c_str());
        }
    }
    return skip;
}

bool CoreChecks::ValidateBeginRenderingDepthAttachment(const core::RenderingAttachment& vvl_attachment) const {
    bool skip = false;
    skip |= ValidateRenderingAttachmentInfo(vvl_attachment);
    skip |= ValidateRenderingAttachmentCurrentLayout(vvl_attachment);

    if (vvl_attachment.image_view_state) {
        if (!(vvl_attachment.image_view_state->inherited_usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) {
            skip |= LogError("VUID-VkRenderingInfo-pDepthAttachment-06088", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::imageView),
                             "references an image which was not created with VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT.\n%s",
                             vvl_attachment.image_view_state->DescribeImageUsage(*this).c_str());
        }

        if (!vkuFormatHasDepth(vvl_attachment.image_view_state->create_info.format)) {
            skip |= LogError("VUID-VkRenderingInfo-pDepthAttachment-06547", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::imageView),
                             "was created with a format (%s) that does not have a depth aspect.",
                             string_VkFormat(vvl_attachment.image_view_state->create_info.format));
        }
    }

    if (vvl_attachment.info.resolveMode != VK_RESOLVE_MODE_NONE) {
        if (vvl_attachment.info.resolveMode == VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID) {
            skip |= LogError("VUID-VkRenderingInfo-pDepthAttachment-09318", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::resolveMode),
                             "is VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID.");
        }
        if (vvl_attachment.resolve_view_state) {
            const vvl::ImageView& resolve_view_state = *vvl_attachment.resolve_view_state;
            const VkComponentMapping components = resolve_view_state.create_info.components;
            if (!IsIdentitySwizzle(components)) {
                skip |= LogError("VUID-VkRenderingInfo-pDepthAttachment-09482", vvl_attachment.GetObjectList(),
                                 vvl_attachment.Loc().dot(Field::resolveImageView),
                                 "has a non-identity swizzle component, here are the actual swizzle values:\n%s",
                                 string_VkComponentMapping(components).c_str());
            }
            if ((resolve_view_state.inherited_usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
                skip |= LogError("VUID-VkRenderingInfo-pDepthAttachment-09477", vvl_attachment.GetObjectList(),
                                 vvl_attachment.Loc().dot(Field::resolveImageView),
                                 "references an image which was not created with VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT "
                                 "(resolveMode is %s).\n%s",
                                 string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode),
                                 resolve_view_state.DescribeImageUsage(*this).c_str());
            }

            const VkRenderingInfo& rendering_info = vvl_attachment.rendering_info;
            if (rendering_info.viewMask == 0 &&
                rendering_info.layerCount > resolve_view_state.normalized_subresource_range.layerCount) {
                skip |=
                    LogError("VUID-VkRenderingInfo-viewMask-10860", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::layerCount),
                             "(%" PRIu32 ") is greater than the resolveImageView which was created with a layerCount of %" PRIu32
                             " (resolveMode is %s).",
                             rendering_info.layerCount, resolve_view_state.normalized_subresource_range.layerCount,
                             string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
            }

            if (rendering_info.viewMask != 0 && resolve_view_state.normalized_subresource_range.layerCount <=
                                                    (uint32_t)MostSignificantBit(rendering_info.viewMask)) {
                skip |= LogError("VUID-VkRenderingInfo-viewMask-12404", vvl_attachment.GetObjectList(),
                                 vvl_attachment.Loc().dot(Field::resolveImageView),
                                 "must have a layerCount (%" PRIu32
                                 ") greater than the most significant bit index (%d) in viewMask (0x%" PRIx32 ")",
                                 resolve_view_state.normalized_subresource_range.layerCount,
                                 MostSignificantBit(rendering_info.viewMask), rendering_info.viewMask);
            }
        }
    }
    return skip;
}

bool CoreChecks::ValidateBeginRenderingStencilAttachment(const core::RenderingAttachment& vvl_attachment) const {
    bool skip = false;

    skip |= ValidateRenderingAttachmentInfo(vvl_attachment);
    skip |= ValidateRenderingAttachmentCurrentLayout(vvl_attachment);

    if (vvl_attachment.image_view_state) {
        if (!(vvl_attachment.image_view_state->inherited_usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) {
            skip |= LogError("VUID-VkRenderingInfo-pStencilAttachment-06089", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::imageView),
                             "references an image which was not created with VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT.\n%s",
                             vvl_attachment.image_view_state->DescribeImageUsage(*this).c_str());
        }

        if (!vkuFormatHasStencil(vvl_attachment.image_view_state->create_info.format)) {
            skip |= LogError("VUID-VkRenderingInfo-pStencilAttachment-06548", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::imageView),
                             "was created with a format (%s) that does not have a stencil aspect.",
                             string_VkFormat(vvl_attachment.image_view_state->create_info.format));
        }
    }

    if (vvl_attachment.info.resolveMode != VK_RESOLVE_MODE_NONE) {
        if (vvl_attachment.info.resolveMode == VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID) {
            skip |= LogError("VUID-VkRenderingInfo-pStencilAttachment-09319", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::resolveMode),
                             "is VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID.");
        }

        if (vvl_attachment.resolve_view_state) {
            const vvl::ImageView& resolve_view_state = *vvl_attachment.resolve_view_state;
            const VkComponentMapping components = resolve_view_state.create_info.components;
            if (!IsIdentitySwizzle(components)) {
                skip |= LogError("VUID-VkRenderingInfo-pStencilAttachment-09484", vvl_attachment.GetObjectList(),
                                 vvl_attachment.Loc().dot(Field::resolveImageView),
                                 "has a non-identity swizzle component, here are the actual swizzle values:\n%s",
                                 string_VkComponentMapping(components).c_str());
            }
            if ((resolve_view_state.inherited_usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
                skip |= LogError("VUID-VkRenderingInfo-pStencilAttachment-09478", vvl_attachment.GetObjectList(),
                                 vvl_attachment.Loc().dot(Field::resolveImageView),
                                 "references an image which was not created with VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT "
                                 "(resolveMode is %s).\n%s",
                                 string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode),
                                 resolve_view_state.DescribeImageUsage(*this).c_str());
            }

            const VkRenderingInfo& rendering_info = vvl_attachment.rendering_info;
            if (rendering_info.viewMask == 0 &&
                rendering_info.layerCount > resolve_view_state.normalized_subresource_range.layerCount) {
                skip |=
                    LogError("VUID-VkRenderingInfo-viewMask-10861", vvl_attachment.GetObjectList(),
                             vvl_attachment.Loc().dot(Field::layerCount),
                             "(%" PRIu32 ") is greater than the resolveImageView which was created with a layerCount of %" PRIu32
                             " (resolveMode is %s).",
                             rendering_info.layerCount, resolve_view_state.normalized_subresource_range.layerCount,
                             string_VkResolveModeFlagBits(vvl_attachment.info.resolveMode));
            }

            if (rendering_info.viewMask != 0 && resolve_view_state.normalized_subresource_range.layerCount <=
                                                    (uint32_t)MostSignificantBit(rendering_info.viewMask)) {
                skip |= LogError("VUID-VkRenderingInfo-viewMask-12405", vvl_attachment.GetObjectList(),
                                 vvl_attachment.Loc().dot(Field::resolveImageView),
                                 "must have a layerCount (%" PRIu32
                                 ") greater than the most significant bit index (%d) in viewMask (0x%" PRIx32 ")",
                                 resolve_view_state.normalized_subresource_range.layerCount,
                                 MostSignificantBit(rendering_info.viewMask), rendering_info.viewMask);
            }
        }
    }
    return skip;
}

bool CoreChecks::ValidateBeginRenderingDepthAndStencilAttachment(const core::RenderingAttachment& depth_attachment,
                                                                 const core::RenderingAttachment& stencil_attachment) const {
    bool skip = false;

    if (depth_attachment.image_view_state && stencil_attachment.image_view_state) {
        if (depth_attachment.image_view_state->VkHandle() != stencil_attachment.image_view_state->VkHandle()) {
            skip |= LogError("VUID-VkRenderingInfo-pDepthAttachment-06085", depth_attachment.GetObjectList(stencil_attachment),
                             depth_attachment.Loc().dot(Field::imageView),
                             "and pStencilAttachment->imageView are not the same VkImageView handle.");
        }

        if ((phys_dev_props_core12.independentResolveNone == VK_FALSE) &&
            (depth_attachment.info.resolveMode != stencil_attachment.info.resolveMode)) {
            skip |= LogError("VUID-VkRenderingInfo-pDepthAttachment-06104", depth_attachment.GetObjectList(stencil_attachment),
                             depth_attachment.Loc().dot(Field::resolveMode),
                             "(%s) and pStencilAttachment->resolveMode (%s) must be identical.",
                             string_VkResolveModeFlagBits(depth_attachment.info.resolveMode),
                             string_VkResolveModeFlagBits(stencil_attachment.info.resolveMode));
        }

        if ((phys_dev_props_core12.independentResolve == VK_FALSE) && (depth_attachment.info.resolveMode != VK_RESOLVE_MODE_NONE) &&
            (stencil_attachment.info.resolveMode != VK_RESOLVE_MODE_NONE) &&
            (stencil_attachment.info.resolveMode != depth_attachment.info.resolveMode)) {
            skip |= LogError("VUID-VkRenderingInfo-pDepthAttachment-06105", depth_attachment.GetObjectList(stencil_attachment),
                             depth_attachment.Loc().dot(Field::resolveMode),
                             "(%s) and pStencilAttachment->resolveMode (%s) must "
                             "be identical, or one of them must be VK_RESOLVE_MODE_NONE.",
                             string_VkResolveModeFlagBits(depth_attachment.info.resolveMode),
                             string_VkResolveModeFlagBits(stencil_attachment.info.resolveMode));
        }
    }

    if (depth_attachment.info.resolveMode != VK_RESOLVE_MODE_NONE && stencil_attachment.info.resolveMode != VK_RESOLVE_MODE_NONE) {
        if (depth_attachment.info.resolveImageView != stencil_attachment.info.resolveImageView) {
            skip |= LogError("VUID-VkRenderingInfo-pDepthAttachment-06086", depth_attachment.GetObjectList(stencil_attachment),
                             depth_attachment.Loc().dot(Field::resolveImageView),
                             "(%s) and pStencilAttachment->resolveImageView (%s) must be the same.\ndepth resolveMode is "
                             "%s and stencil resolveMode is %s",
                             FormatHandle(depth_attachment.info.resolveImageView).c_str(),
                             FormatHandle(stencil_attachment.info.resolveImageView).c_str(),
                             string_VkResolveModeFlagBits(depth_attachment.info.resolveMode),
                             string_VkResolveModeFlagBits(stencil_attachment.info.resolveMode));
        }
    }
    return skip;
}

bool CoreChecks::ValidateRenderingInfoTileShadingCreateInfo(const vvl::CommandBuffer* cb_state, const LogObjectList& objlist,
                                                            const VkRenderPassTileShadingCreateInfoQCOM& rp_tile_shading_ci,
                                                            const VkRenderingInfo& rendering_info,
                                                            const Location& rendering_info_loc) const {
    bool skip = false;
    const bool has_rp_enable_bit = (rp_tile_shading_ci.flags & VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM) != 0;
    const auto* fragment_density_map_info =
            vku::FindStructInPNextChain<VkRenderingFragmentDensityMapAttachmentInfoEXT>(rendering_info.pNext);

    if (fragment_density_map_info && fragment_density_map_info->imageView != VK_NULL_HANDLE && has_rp_enable_bit) {
        const LogObjectList fdm_objlist(objlist, fragment_density_map_info->imageView);
        skip |= LogError("VUID-VkRenderingInfo-imageView-10643", fdm_objlist,
                         rendering_info_loc.pNext(Struct::VkRenderingFragmentDensityMapAttachmentInfoEXT, Field::imageView),
                         "is not VK_NULL_HANDLE, but VkRenderPassTileShadingCreateInfoQCOM::flags (%s) includes "
                         "VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM bit.",
                         string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci.flags).c_str());
    }

    for (uint32_t index = 0; index < rendering_info.colorAttachmentCount; ++index) {
        if (rendering_info.pColorAttachments[index].resolveMode == VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID &&
            has_rp_enable_bit) {
            const LogObjectList resolve_objlist(objlist, rendering_info.pColorAttachments[index].resolveImageView);
            skip |= LogError(
                "VUID-VkRenderingInfo-resolveMode-10644", resolve_objlist,
                rendering_info_loc.dot(Field::pColorAttachments, index).dot(Field::resolveMode),
                "is VK_RESOLVE_MODE_EXTERNAL_FORMAT_DOWNSAMPLE_BIT_ANDROID, but "
                "VkRenderPassTileShadingCreateInfoQCOM::flags (%s) includes VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM bit",
                string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci.flags).c_str());
        }
    }

    // Command buffer state is not available in vkGetDynamicRenderingTilePropertiesQCOM
    if (cb_state) {
        const bool has_rp_per_tile_exec_bit =
            (rp_tile_shading_ci.flags & VK_TILE_SHADING_RENDER_PASS_PER_TILE_EXECUTION_BIT_QCOM) != 0;
        if (has_rp_enable_bit && (cb_state->begin_info_flags & VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT) != 0) {
            skip |= LogError("VUID-vkCmdBeginRendering-flags-10641", objlist,
                             rendering_info_loc.pNext(Struct::VkRenderPassTileShadingCreateInfoQCOM, Field::flags),
                             "(%s) includes VK_TILE_SHADING_RENDER_PASS_ENABLE_BIT_QCOM bit, but commandBuffer "
                             "is being recorded with VkCommandBufferUsageFlags (%s).",
                             string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci.flags).c_str(),
                             string_VkCommandBufferUsageFlags(cb_state->begin_info_flags).c_str());
        }

        if (has_rp_per_tile_exec_bit) {
            skip |= LogError("VUID-vkCmdBeginRendering-flags-10642", objlist,
                             rendering_info_loc.pNext(Struct::VkRenderPassTileShadingCreateInfoQCOM, Field::flags),
                             "(%s) includes VK_TILE_SHADING_RENDER_PASS_PER_TILE_EXECUTION_BIT_QCOM bit.",
                             string_VkTileShadingRenderPassFlagsQCOM(rp_tile_shading_ci.flags).c_str());
        }
    }

    return skip;
}

// Flags validation error if the associated call is made inside a render pass. The apiName routine should ONLY be called outside a
// render pass.
bool CoreChecks::InsideRenderPass(const vvl::CommandBuffer& cb_state, const Location& loc, const char* vuid) const {
    bool skip = false;
    if (!cb_state.active_render_pass) {
        return skip;
    }

    // Note: According to the spec, inside the per-tile execution model scope, the following dispatch commands
    //       can be called inside a tile shading render pass instance.
    if (cb_state.per_tile_execution_model_enabled && cb_state.active_render_pass->has_tile_shading_enabled &&
        vvl::IsCommandDispatch(loc.function)) {
        return skip;
    }

    // because we generate a VUID list from CoreChecks::ValidateCmd, we need to pass in |vuid| as a string, but for the cases its
    // from another command, which we have a few strange cases of, we get the VUID here
    const char* final_vuid = vuid;
    if (!final_vuid) {
        if (loc.function == vvl::Func::vkCmdExecuteGeneratedCommandsEXT) {
            final_vuid = "VUID-vkCmdExecuteGeneratedCommandsEXT-indirectCommandsLayout-12202";
        } else if (loc.function == vvl::Func::vkEndCommandBuffer) {
            final_vuid = "VUID-vkEndCommandBuffer-commandBuffer-00060";
        } else if (loc.function == vvl::Func::vkCmdDispatch) {
            final_vuid = "VUID-vkCmdDispatch-None-10672";
        } else if (loc.function == vvl::Func::vkCmdDispatchIndirect) {
            final_vuid = "VUID-vkCmdDispatchIndirect-None-10672";
        } else if (loc.function == vvl::Func::vkCmdDispatchBase) {
            final_vuid = "VUID-vkCmdDispatchBase-None-10672";
        } else if (loc.function == vvl::Func::vkCmdDispatchTileQCOM) {
            final_vuid = "VUID-vkCmdDispatchTileQCOM-None-10672";
        } else {
            final_vuid = kVUIDUndefined;
        }
    }

    if (cb_state.active_render_pass->use_dynamic_rendering) {
        skip |= LogError(final_vuid, cb_state.Handle(), loc,
                         "It is invalid to issue this call inside an active render pass instance begun with vkCmdBeginRendering.");
    } else if (cb_state.active_render_pass->use_dynamic_rendering_inherited) {
        skip |= LogError(final_vuid, cb_state.Handle(), loc,
                         "It is invalid to issue this call inside this secondary command buffer as it was begun with "
                         "VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT and viewed as being inside a render pass instance begun "
                         "with vkCmdBeginRendering.");
    } else {
        const LogObjectList objlist(cb_state.Handle(), cb_state.active_render_pass->Handle());
        skip |= LogError(final_vuid, objlist, loc, "It is invalid to issue this call inside an active %s.",
                         FormatHandle(cb_state.active_render_pass->Handle()).c_str());
    }
    return skip;
}

// Flags validation error if the associated call is made outside a render pass. The apiName
// routine should ONLY be called inside a render pass.
bool CoreChecks::OutsideRenderPass(const vvl::CommandBuffer& cb_state, const Location& loc, const char* vuid) const {
    bool outside = false;
    if ((cb_state.IsPrimary() && (!cb_state.active_render_pass)) ||
        (cb_state.IsSecondary() && (!cb_state.active_render_pass) &&
         !(cb_state.begin_info_flags & VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT))) {
        outside = LogError(vuid, cb_state.Handle(), loc, "This call must be issued inside an active render pass.");
    }
    return outside;
}

bool CoreChecks::ValidateCmdEndRendering(const vvl::CommandBuffer& cb_state, const ErrorObject& error_obj) const {
    bool skip = false;

    skip |= ValidateCmd(cb_state, error_obj.location);
    if (!cb_state.active_render_pass) {
        return skip;
    }

    const bool is_2 =
        error_obj.location.function != Func::vkCmdEndRendering && error_obj.location.function != Func::vkCmdEndRenderingKHR;

    if (!cb_state.active_render_pass->UsesDynamicRendering()) {
        const char* vuid = is_2 ? "VUID-vkCmdEndRendering2KHR-None-10610" : "VUID-vkCmdEndRendering-None-06161";
        skip |= LogError(vuid, cb_state.Handle(), error_obj.location,
                         "in a render pass instance that was not begun with vkCmdBeginRendering().");
    }
    if (cb_state.active_render_pass->use_dynamic_rendering_inherited) {
        const char* vuid = is_2 ? "VUID-vkCmdEndRendering2KHR-commandBuffer-10611" : "VUID-vkCmdEndRendering-commandBuffer-06162";
        skip |= LogError(vuid, cb_state.Handle(), error_obj.location,
                         "in a render pass instance that was not begun in this command buffer.");
    }
    if (cb_state.transform_feedback_active) {
        const char* vuid = is_2 ? "VUID-vkCmdEndRendering2KHR-None-10612" : "VUID-vkCmdEndRendering-None-06781";
        skip |= LogError(vuid, cb_state.Handle(), error_obj.location,
                         "transform feedback is still active (it must be ended before the render pass instance is ended).");
    }
    for (const auto& query : cb_state.render_pass_queries) {
        const LogObjectList objlist(cb_state.Handle(), query.pool);
        const char* vuid = is_2 ? "VUID-vkCmdEndRendering2KHR-None-10613" : "VUID-vkCmdEndRendering-None-06999";
        skip |=
            LogError(vuid, objlist, error_obj.location, "query %" PRIu32 " from %s was begun in the render pass, but never ended.",
                     query.slot, FormatHandle(query.pool).c_str());
    }
    if (cb_state.per_tile_execution_model_enabled) {
        skip |= LogError("VUID-vkCmdEndRendering-None-10645", cb_state.Handle(), error_obj.location,
                         "per-tile execution model is still enabled in this command buffer. (Did you forget to call "
                         "vkCmdEndPerTileExecutionQCOM)");
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdEndRendering(VkCommandBuffer commandBuffer, const ErrorObject& error_obj) const {
    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    return ValidateCmdEndRendering(cb_state, error_obj);
}

bool CoreChecks::PreCallValidateCmdEndRendering2KHR(VkCommandBuffer commandBuffer, const VkRenderingEndInfoKHR* pRenderingEndInfo,
                                                    const ErrorObject& error_obj) const {
    bool skip = false;

    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmdEndRendering(cb_state, error_obj);

    const auto* rp_state_ptr = cb_state.active_render_pass.get();
    if (!rp_state_ptr || !pRenderingEndInfo) {
        return skip;
    }

    if (const auto* fdm_offset_end_info =
            vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapOffsetEndInfoEXT>(pRenderingEndInfo->pNext)) {
        if (fdm_offset_end_info->fragmentDensityOffsetCount != 0) {
            skip |= ValidateFragmentDensityMapOffsetEnd(
                cb_state, *rp_state_ptr, *fdm_offset_end_info,
                error_obj.location.dot(Field::pRenderingEndInfo).pNext(Struct::VkRenderPassFragmentDensityMapOffsetEndInfoEXT));
        }

        const auto& cb_sub_state = core::SubState(cb_state);
        const uint32_t previous_count = static_cast<uint32_t>(cb_sub_state.fragment_density_offsets.size());
        if (previous_count > 0) {
            if (fdm_offset_end_info->fragmentDensityOffsetCount != previous_count) {
                skip |=
                    LogError("VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-pFragmentDensityOffsets-10730", commandBuffer,
                             error_obj.location.dot(Field::pRenderingEndInfo)
                                 .pNext(Struct::VkRenderPassFragmentDensityMapOffsetEndInfoEXT, Field::fragmentDensityOffsetCount),
                             "%" PRIu32 " does not match previous fragmentDensityOffsetCount (%" PRIu32 ") used in the render pass",
                             fdm_offset_end_info->fragmentDensityOffsetCount, previous_count);
            } else {
                for (uint32_t i = 0; i < fdm_offset_end_info->fragmentDensityOffsetCount; ++i) {
                    if (fdm_offset_end_info->pFragmentDensityOffsets[i].x != cb_sub_state.fragment_density_offsets[i].x ||
                        fdm_offset_end_info->pFragmentDensityOffsets[i].y != cb_sub_state.fragment_density_offsets[i].y) {
                        skip |= LogError(
                            "VUID-VkRenderPassFragmentDensityMapOffsetEndInfoEXT-pFragmentDensityOffsets-10730", commandBuffer,
                            error_obj.location.dot(Field::pRenderingEndInfo)
                                .pNext(Struct::VkRenderPassFragmentDensityMapOffsetEndInfoEXT, Field::pFragmentDensityOffsets, i),
                            "is (%s) which does not match previous pFragmentDensityOffsets[%" PRIu32
                            "] used in the render pass (%s)",
                            string_VkOffset2D(fdm_offset_end_info->pFragmentDensityOffsets[i]).c_str(), i,
                            string_VkOffset2D(cb_sub_state.fragment_density_offsets[i]).c_str());
                        break;
                    }
                }
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdEndRendering2EXT(VkCommandBuffer commandBuffer, const VkRenderingEndInfoEXT* pRenderingEndInfo,
                                                    const ErrorObject& error_obj) const {
    return PreCallValidateCmdEndRendering2KHR(commandBuffer, pRenderingEndInfo, error_obj);
}

bool CoreChecks::PreCallValidateCmdEndRenderingKHR(VkCommandBuffer commandBuffer, const ErrorObject& error_obj) const {
    return PreCallValidateCmdEndRendering(commandBuffer, error_obj);
}

bool CoreChecks::ValidateMultisampledRenderToSingleSampleView(const LogObjectList& objlist, const vvl::ImageView& image_view_state,
                                                              const VkMultisampledRenderToSingleSampledInfoEXT& msrtss_info,
                                                              const Location& attachment_loc,
                                                              const Location& rendering_info_loc) const {
    bool skip = false;
    if (!msrtss_info.multisampledRenderToSingleSampledEnable) {
        return false;
    }
    if ((image_view_state.samples != VK_SAMPLE_COUNT_1_BIT) && (image_view_state.samples != msrtss_info.rasterizationSamples)) {
        const LogObjectList view_objlist(objlist, image_view_state.Handle());
        skip |= LogError("VUID-VkRenderingInfo-imageView-06858", view_objlist,
                         rendering_info_loc.pNext(Struct::VkMultisampledRenderToSingleSampledInfoEXT, Field::rasterizationSamples),
                         "is %s, but %s was created with %s, which is not VK_SAMPLE_COUNT_1_BIT.",
                         string_VkSampleCountFlagBits(msrtss_info.rasterizationSamples), attachment_loc.Fields().c_str(),
                         string_VkSampleCountFlagBits(image_view_state.samples));
    }
    vvl::Image* image_state = image_view_state.image_state.get();
    if ((image_view_state.samples == VK_SAMPLE_COUNT_1_BIT) &&
        !(image_state->create_flags & VK_IMAGE_CREATE_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_BIT_EXT)) {
        const LogObjectList view_objlist(objlist, image_view_state.Handle(), image_state->Handle());
        skip |= LogError("VUID-VkRenderingInfo-imageView-06859", view_objlist, attachment_loc,
                         "was created with VK_SAMPLE_COUNT_1_BIT but "
                         "VK_IMAGE_CREATE_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_BIT_EXT was not set in "
                         "pImageCreateInfo.flags when the image used to create the imageView (%s) was created",
                         FormatHandle(image_state->Handle()).c_str());
    }
    if (!image_state->image_format_properties.sampleCounts) {
        if (GetPhysicalDeviceImageFormatProperties(*image_state, "VUID-VkMultisampledRenderToSingleSampledInfoEXT-pNext-06880",
                                                   attachment_loc)) {
            return true;
        }
    }
    if (!(image_state->image_format_properties.sampleCounts & msrtss_info.rasterizationSamples)) {
        const LogObjectList view_objlist(objlist, image_view_state.Handle());
        skip |= LogError("VUID-VkMultisampledRenderToSingleSampledInfoEXT-pNext-06880", view_objlist,
                         rendering_info_loc.pNext(Struct::VkMultisampledRenderToSingleSampledInfoEXT, Field::rasterizationSamples),
                         "is %s, but %s format %s does not support sample count %s from an image with imageType: %s, tiling: "
                         "%s, usage: %s, flags: %s.",
                         string_VkSampleCountFlagBits(msrtss_info.rasterizationSamples), attachment_loc.Fields().c_str(),
                         string_VkFormat(image_view_state.create_info.format),
                         string_VkSampleCountFlagBits(msrtss_info.rasterizationSamples),
                         string_VkImageType(image_state->GetImageType()), string_VkImageTiling(image_state->GetTiling()),
                         string_VkImageUsageFlags2KHR(image_state->usage).c_str(),
                         string_VkImageCreateFlags2KHR(image_state->create_flags).c_str());
    }
    return skip;
}

bool CoreChecks::PreCallValidateCmdBeginRenderingKHR(VkCommandBuffer commandBuffer, const VkRenderingInfoKHR* pRenderingInfo,
                                                     const ErrorObject& error_obj) const {
    return PreCallValidateCmdBeginRendering(commandBuffer, pRenderingInfo, error_obj);
}

// If a renderpass is active, verify that the given command type is appropriate for current subpass state
bool CoreChecks::ValidateCmdSubpassState(const vvl::CommandBuffer& cb_state, const Location& loc, const char* vuid) const {
    if (!cb_state.active_render_pass || cb_state.active_render_pass->UsesDynamicRendering()) return false;
    bool skip = false;
    if (cb_state.IsPrimary() && cb_state.active_subpass_contents == VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS &&
        !IsValueIn(loc.function,
                   {Func::vkCmdExecuteCommands, Func::vkCmdNextSubpass, Func::vkCmdEndRenderPass, Func::vkCmdNextSubpass2,
                    Func::vkCmdNextSubpass2KHR, Func::vkCmdEndRenderPass2, Func::vkCmdEndRenderPass2KHR})) {
        skip |= LogError(
            vuid, cb_state.Handle(), loc,
            "cannot be called on this primary command buffer because the current subpass was begun with "
            "VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS (by vkCmdBeginRenderPass or vkCmdNextSubpass).\n"
            "Only vkCmdExecuteCommands is allowed in this subpass until vkCmdNextSubpass or vkCmdEndRenderPass is called.");
    }
    return skip;
}

bool CoreChecks::ValidateCmdNextSubpass(VkCommandBuffer commandBuffer, const ErrorObject& error_obj) const {
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    bool skip = false;
    const bool use_rp2 = error_obj.location.function != Func::vkCmdNextSubpass;
    const char* vuid;

    skip |= ValidateCmd(*cb_state, error_obj.location);
    if (!cb_state->active_render_pass) {
        return skip;
    }

    if (cb_state->active_render_pass->UsesDynamicRendering()) {
        vuid = use_rp2 ? "VUID-vkCmdNextSubpass2-None-03102" : "VUID-vkCmdNextSubpass-None-00909";
        skip |= LogError(vuid, commandBuffer, error_obj.location,
                         "Called when the render pass instance was begun with vkCmdBeginRendering().\nEither use "
                         "vkCmdBeginRenderPass or if trying to migrate to using dynamic rendering, look at "
                         "VK_KHR_dynamic_rendering_local_read as there are no more subpasses.");
        return skip;
    }

    auto subpass_count = cb_state->active_render_pass->create_info.subpassCount;
    if (cb_state->GetActiveSubpass() + 1 >= subpass_count) {
        vuid = use_rp2 ? "VUID-vkCmdNextSubpass2-None-03102" : "VUID-vkCmdNextSubpass-None-00909";
        skip |= LogError(vuid, commandBuffer, error_obj.location, "Attempted to advance beyond final subpass.");
    }
    if (cb_state->transform_feedback_active) {
        vuid = use_rp2 ? "VUID-vkCmdNextSubpass2-None-02350" : "VUID-vkCmdNextSubpass-None-02349";
        skip |= LogError(vuid, commandBuffer, error_obj.location, "transform feedback is active.");
    }
    return skip;
}

bool CoreChecks::PreCallValidateCmdNextSubpass(VkCommandBuffer commandBuffer, VkSubpassContents contents,
                                               const ErrorObject& error_obj) const {
    return ValidateCmdNextSubpass(commandBuffer, error_obj);
}

bool CoreChecks::PreCallValidateCmdNextSubpass2KHR(VkCommandBuffer commandBuffer, const VkSubpassBeginInfo* pSubpassBeginInfo,
                                                   const VkSubpassEndInfo* pSubpassEndInfo, const ErrorObject& error_obj) const {
    return PreCallValidateCmdNextSubpass2(commandBuffer, pSubpassBeginInfo, pSubpassEndInfo, error_obj);
}

bool CoreChecks::PreCallValidateCmdNextSubpass2(VkCommandBuffer commandBuffer, const VkSubpassBeginInfo* pSubpassBeginInfo,
                                                const VkSubpassEndInfo* pSubpassEndInfo, const ErrorObject& error_obj) const {
    return ValidateCmdNextSubpass(commandBuffer, error_obj);
}

bool CoreChecks::MatchUsage(uint32_t count, const VkAttachmentReference2* attachments, const VkFramebufferCreateInfo& fbci,
                            VkImageUsageFlagBits usage_flag, const char* vuid, const Location& create_info_loc) const {
    bool skip = false;

    if (!attachments) {
        return false;
    }
    for (uint32_t attach = 0; attach < count; attach++) {
        const uint32_t fb_attachment = attachments[attach].attachment;
        // Attachment counts are verified elsewhere, but prevent an invalid access
        if (fb_attachment == VK_ATTACHMENT_UNUSED || fb_attachment >= fbci.attachmentCount) {
            continue;
        }
        if ((fbci.flags & VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT) == 0) {
            const VkImageView* image_view = &fbci.pAttachments[fb_attachment];
            if (auto view_state = Get<vvl::ImageView>(*image_view)) {
                if ((view_state->inherited_usage & usage_flag) == 0) {
                    const LogObjectList objlist(*image_view, view_state->create_info.image);
                    skip |= LogError(vuid, objlist, create_info_loc.dot(Field::pAttachments, fb_attachment),
                                     "expected usage (%s) conflicts with the image %s.", string_VkImageUsageFlagBits(usage_flag),
                                     view_state->DescribeImageUsage(*this).c_str());
                }
            }
        } else {
            const VkFramebufferAttachmentsCreateInfo* fbaci =
                vku::FindStructInPNextChain<VkFramebufferAttachmentsCreateInfo>(fbci.pNext);
            if (fbaci != nullptr && fbaci->pAttachmentImageInfos != nullptr && fbaci->attachmentImageInfoCount > fb_attachment) {
                const VkImageUsageFlags2KHR image_usage = GetImageUsageFlags(fbaci->pAttachmentImageInfos[fb_attachment]);
                if ((image_usage & usage_flag) == 0) {
                    skip |= LogError(
                        vuid, device,
                        create_info_loc.pNext(Struct::VkFramebufferAttachmentsCreateInfo, Field::pAttachmentImageInfos,
                                              fb_attachment),
                        "expected usage (%s) conflicts with the VkFramebufferAttachmentsCreateInfo::pAttachmentImageInfos[%" PRIu32
                        "].usage flags (%s).",
                        string_VkImageUsageFlagBits(usage_flag), fb_attachment, string_VkImageUsageFlags2KHR(image_usage).c_str());
                }
            }
        }
    }
    return skip;
}

bool CoreChecks::MsRenderedToSingleSampledValidateFBAttachments(uint32_t count, const VkAttachmentReference2* attachments,
                                                                const VkFramebufferCreateInfo& fbci,
                                                                const VkRenderPassCreateInfo2& rpci, uint32_t subpass,
                                                                VkSampleCountFlagBits sample_count,
                                                                const Location& create_info_loc) const {
    bool skip = false;

    for (uint32_t attach = 0; attach < count; attach++) {
        const uint32_t fb_attachment = attachments[attach].attachment;
        if (fb_attachment == VK_ATTACHMENT_UNUSED || fb_attachment >= fbci.attachmentCount) {
            continue;
        }

        const auto renderpass_samples = rpci.pAttachments[fb_attachment].samples;
        if (renderpass_samples == VK_SAMPLE_COUNT_1_BIT) {
            const VkImageView* image_view = &fbci.pAttachments[fb_attachment];
            auto view_state = Get<vvl::ImageView>(*image_view);
            ASSERT_AND_CONTINUE(view_state);
            auto image_state = view_state->image_state;
            if (!(image_state->create_flags & VK_IMAGE_CREATE_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_BIT_EXT)) {
                const LogObjectList objlist(*image_view, image_state->Handle());
                skip |= LogError("VUID-VkFramebufferCreateInfo-samples-06881", objlist, create_info_loc,
                                 "Renderpass subpass %" PRIu32
                                 " enables "
                                 "multisampled-render-to-single-sampled and attachment %" PRIu32
                                 " is specified with "
                                 "VK_SAMPLE_COUNT_1_BIT samples, but image (%s) was created without "
                                 "VK_IMAGE_CREATE_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_BIT_EXT in its pCreateInfo->flags.",
                                 subpass, fb_attachment, FormatHandle(*image_state).c_str());
            }
            if (!image_state->image_format_properties.sampleCounts) {
                skip |= GetPhysicalDeviceImageFormatProperties(*image_state.get(), "VUID-VkFramebufferCreateInfo-samples-07009",
                                                               create_info_loc);
            }
            if (!(image_state->image_format_properties.sampleCounts & sample_count)) {
                const LogObjectList objlist(*image_view, image_state->Handle());
                skip |= LogError(
                    "VUID-VkFramebufferCreateInfo-samples-07009", objlist, create_info_loc,
                    "Renderpass subpass %" PRIu32 " enables multisampled-render-to-single-sampled and attachment %" PRIu32
                    " is specified with VK_SAMPLE_COUNT_1_BIT samples, but %s was created with\n%s"
                    "which does not support a rasterizationSamples count of %s",
                    subpass, fb_attachment, FormatHandle(*image_state).c_str(),
                    string_VkPhysicalDeviceImageFormatInfo2(image_state->create_flags, image_state->usage, image_state->GetFormat(),
                                                            image_state->GetImageType(), image_state->GetTiling())
                        .c_str(),
                    string_VkSampleCountFlagBits(sample_count));
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCreateFramebuffer(VkDevice device, const VkFramebufferCreateInfo* pCreateInfo,
                                                  const VkAllocationCallbacks* pAllocator, VkFramebuffer* pFramebuffer,
                                                  const ErrorObject& error_obj) const {
    // TODO : Verify that renderPass FB is created with is compatible with FB
    bool skip = false;
    skip |= ValidateDeviceQueueSupport(error_obj.location);
    const Location create_info_loc = error_obj.location.dot(Field::pCreateInfo);

    auto rp_state = Get<vvl::RenderPass>(pCreateInfo->renderPass);
    ASSERT_AND_RETURN_SKIP(rp_state);

    const VkRenderPassCreateInfo2* rpci = rp_state->create_info.ptr();

    if (rpci->attachmentCount != pCreateInfo->attachmentCount) {
        skip |= LogError("VUID-VkFramebufferCreateInfo-attachmentCount-00876", pCreateInfo->renderPass,
                         create_info_loc.dot(Field::attachmentCount),
                         "(%" PRIu32 ") does not match attachmentCount of %" PRIu32 " of %s being used to create Framebuffer.",
                         pCreateInfo->attachmentCount, rpci->attachmentCount, FormatHandle(pCreateInfo->renderPass).c_str());
        return skip;  // nothing else to validate
    }

    const auto* framebuffer_attachments_create_info =
        vku::FindStructInPNextChain<VkFramebufferAttachmentsCreateInfo>(pCreateInfo->pNext);
    if (framebuffer_attachments_create_info) {
        for (const auto [i, attachment_image_info] :
             vvl::enumerate(framebuffer_attachments_create_info->pAttachmentImageInfos,
                            framebuffer_attachments_create_info->attachmentImageInfoCount)) {
            const Location attachment_image_info_loc =
                create_info_loc.pNext(Struct::VkFramebufferAttachmentsCreateInfo, Field::pAttachmentImageInfos, i);
            for (const auto [j, view_format] :
                 vvl::enumerate(attachment_image_info.pViewFormats, attachment_image_info.viewFormatCount)) {
                // VK_ANDROID_external_format_resolve can have a valid undefined format
                if (view_format == VK_FORMAT_UNDEFINED && rp_state->create_info.pAttachments[i].format != VK_FORMAT_UNDEFINED) {
                    skip |= LogError("VUID-VkFramebufferAttachmentImageInfo-viewFormatCount-09536", device,
                                     attachment_image_info_loc.dot(Field::pViewFormats, j), "is VK_FORMAT_UNDEFINED.");
                }
            }
        }
    }

    // attachmentCounts match, so make sure corresponding attachment details line up
    if ((pCreateInfo->flags & VK_FRAMEBUFFER_CREATE_IMAGELESS_BIT) == 0) {
        skip |= ValidateFrameBufferSubpasses(*pCreateInfo, create_info_loc, *rpci);
        skip |= ValidateFrameBufferAttachments(*pCreateInfo, create_info_loc, *rp_state, *rpci);
        skip |= ValidateTileMemoryAttachments(pCreateInfo->pAttachments, create_info_loc, *rp_state, *rpci);
    } else if (framebuffer_attachments_create_info &&
               framebuffer_attachments_create_info->attachmentImageInfoCount == pCreateInfo->attachmentCount) {
        // attachmentImageInfoCount is allowed to be zero, then there is nothing to check
        skip |= ValidateFrameBufferAttachmentsImageless(*pCreateInfo, create_info_loc, *rpci, *framebuffer_attachments_create_info);
    }

    if (rp_state->has_multiview_enabled && pCreateInfo->layers != 1) {
        skip |=
            LogError("VUID-VkFramebufferCreateInfo-renderPass-02531", pCreateInfo->renderPass, create_info_loc.dot(Field::layers),
                     "is %" PRIu32 " but renderPass (%s) was specified with non-zero view masks.", pCreateInfo->layers,
                     FormatHandle(pCreateInfo->renderPass).c_str());
    }

    if (rp_state->create_info.flags & VK_RENDER_PASS_CREATE_PER_LAYER_FRAGMENT_DENSITY_BIT_VALVE) {
        if (pCreateInfo->layers > phys_dev_ext_props.fragment_density_map_layered_props.maxFragmentDensityMapLayers) {
            skip |=
                LogError("VUID-VkFramebufferCreateInfo-renderPass-10830", pCreateInfo->renderPass,
                         create_info_loc.dot(Field::layers), "is %" PRIu32 " but the maxFragmentDensityMapLayers is %" PRIu32 ".",
                         pCreateInfo->layers, phys_dev_ext_props.fragment_density_map_layered_props.maxFragmentDensityMapLayers);
        }
    }

    return skip;
}

bool CoreChecks::ValidateFrameBufferAttachments(const VkFramebufferCreateInfo& create_info, const Location& create_info_loc,
                                                const vvl::RenderPass& rp_state, const VkRenderPassCreateInfo2& rpci) const {
    bool skip = false;

    const VkImageView* image_views = create_info.pAttachments;
    const bool per_layer_fdm = (rpci.flags & VK_RENDER_PASS_CREATE_PER_LAYER_FRAGMENT_DENSITY_BIT_VALVE) != 0;
    for (uint32_t i = 0; i < create_info.attachmentCount; ++i) {
        const Location attachment_loc = create_info_loc.dot(Field::pAttachments, i);
        auto view_state = Get<vvl::ImageView>(image_views[i]);
        ASSERT_AND_CONTINUE(view_state);
        auto& ivci = view_state->create_info;
        auto& subresource_range = view_state->normalized_subresource_range;
        if (ivci.format != rpci.pAttachments[i].format) {
            LogObjectList objlist(create_info.renderPass, image_views[i]);
            skip |= LogError("VUID-VkFramebufferCreateInfo-pAttachments-00880", objlist, attachment_loc,
                             "has format of %s that does not match the format of %s used by the corresponding attachment for %s.",
                             string_VkFormat(ivci.format), string_VkFormat(rpci.pAttachments[i].format),
                             FormatHandle(create_info.renderPass).c_str());
        } else if (ivci.format == VK_FORMAT_UNDEFINED) {
            // both have external foramts
            const uint64_t attachment_external_format = GetExternalFormat(rpci.pAttachments[i].pNext);
            if (view_state->image_state->ahb_format != attachment_external_format) {
                LogObjectList objlist(create_info.renderPass, image_views[i]);
                skip |= LogError("VUID-VkFramebufferCreateInfo-pAttachments-09350", objlist, attachment_loc,
                                 "has externalFormat %" PRIu64 " that does not match the externalFormat of %" PRIu64
                                 " used by the corresponding attachment for %s.",
                                 view_state->image_state->ahb_format, attachment_external_format,
                                 FormatHandle(create_info.renderPass).c_str());
            }
        }

        //const auto& ici = view_state->image_state->create_info;
        const auto image_state = view_state->image_state;
        if (image_state->GetSamples() != rpci.pAttachments[i].samples) {
            LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
            skip |= LogError("VUID-VkFramebufferCreateInfo-pAttachments-00881", objlist, attachment_loc,
                             "has %s samples that do not match the %s samples used by the corresponding attachment for %s.",
                             string_VkSampleCountFlagBits(image_state->GetSamples()), string_VkSampleCountFlagBits(rpci.pAttachments[i].samples),
                             FormatHandle(create_info.renderPass).c_str());
        }

        // Verify that image memory is valid
        // VU being worked on https://gitlab.khronos.org/vulkan/vulkan/-/merge_requests/5598
        // Use the view's reference because the image may already be removed from the map if it was destroyed
        skip |= ValidateMemoryIsBoundToImage(LogObjectList(ivci.image), *image_state, attachment_loc,
                                             "UNASSIGNED-VkFramebufferCreateInfo-BoundResourceFreedMemoryAccess");

        // Verify that view only has a single mip level
        if (subresource_range.levelCount != 1) {
            LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
            skip |= LogError(
                "VUID-VkFramebufferCreateInfo-pAttachments-00883", objlist, attachment_loc,
                "has mip levelCount of %s but only a single mip level (levelCount == 1) is allowed when creating a Framebuffer.",
                string_LevelCount(image_state->GetMipLevels(), view_state->create_info.subresourceRange).c_str());
        }
        const uint32_t mip_level = subresource_range.baseMipLevel;
        const bool corner_sampled = (image_state->create_flags & VK_IMAGE_CREATE_CORNER_SAMPLED_BIT_NV) != 0;
        const uint32_t mip_width = GetMipLevelSize(image_state->GetExtent().width, mip_level, corner_sampled);
        const uint32_t mip_height = GetMipLevelSize(image_state->GetExtent().height, mip_level, corner_sampled);
        bool used_as_input_color_resolve_depth_stencil_attachment = false;
        bool used_as_fragment_shading_rate_attachment = false;
        bool fsr_non_zero_viewmasks = false;

        for (uint32_t j = 0; j < rpci.subpassCount; ++j) {
            const VkSubpassDescription2& subpass = rpci.pSubpasses[j];

            // if viewmask is zero, will return -1 (so layerCount is always lower)
            int highest_view_bit = MostSignificantBit(subpass.viewMask);

            for (uint32_t k = 0; k < rpci.pSubpasses[j].inputAttachmentCount; ++k) {
                if (subpass.pInputAttachments[k].attachment == i) {
                    used_as_input_color_resolve_depth_stencil_attachment = true;
                    break;
                }
            }

            for (uint32_t k = 0; k < rpci.pSubpasses[j].colorAttachmentCount; ++k) {
                if (subpass.pColorAttachments[k].attachment == i ||
                    (subpass.pResolveAttachments && subpass.pResolveAttachments[k].attachment == i)) {
                    used_as_input_color_resolve_depth_stencil_attachment = true;
                    break;
                }
            }

            if (subpass.pDepthStencilAttachment && subpass.pDepthStencilAttachment->attachment == i) {
                used_as_input_color_resolve_depth_stencil_attachment = true;
            }

            if (used_as_input_color_resolve_depth_stencil_attachment) {
                if (static_cast<int32_t>(subresource_range.layerCount) <= highest_view_bit) {
                    LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                    skip |= LogError("VUID-VkFramebufferCreateInfo-renderPass-04536", objlist, attachment_loc,
                                     "has a layer count (%" PRIu32
                                     ") less than or equal to the highest bit in the view mask (%i) of subpass %" PRIu32 ".",
                                     subresource_range.layerCount, highest_view_bit, j);
                }
            }

            if (enabled_features.attachmentFragmentShadingRate) {
                const auto* fsr_attachment = vku::FindStructInPNextChain<VkFragmentShadingRateAttachmentInfoKHR>(subpass.pNext);
                if (fsr_attachment && fsr_attachment->pFragmentShadingRateAttachment &&
                    fsr_attachment->pFragmentShadingRateAttachment->attachment == i) {
                    used_as_fragment_shading_rate_attachment = true;
                    const bool validate_render_area =
                        !enabled_features.maintenance7 ||
                        !phys_dev_ext_props.maintenance7_props.robustFragmentShadingRateAttachmentAccess;
                    if (validate_render_area &&
                        (mip_width * fsr_attachment->shadingRateAttachmentTexelSize.width) < create_info.width) {
                        LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                        skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04539", objlist, attachment_loc,
                                         "mip level %" PRIu32
                                         " is used as a "
                                         "fragment shading rate attachment in subpass %" PRIu32
                                         ", but the product of its "
                                         "width (%" PRIu32
                                         ") and the "
                                         "specified shading rate texel width (%" PRIu32
                                         ") is smaller than the "
                                         "corresponding framebuffer width (%" PRIu32 ").%s",
                                         subresource_range.baseMipLevel, j, mip_width,
                                         fsr_attachment->shadingRateAttachmentTexelSize.width, create_info.width,
                                         enabled_features.maintenance7
                                             ? ""
                                             : "\nHint: This can be allowed in some cases if maintenance7 feature is enabled.");
                    }
                    if (validate_render_area &&
                        (mip_height * fsr_attachment->shadingRateAttachmentTexelSize.height) < create_info.height) {
                        LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                        skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04540", objlist, attachment_loc,
                                         "mip level %" PRIu32
                                         " is used as a "
                                         "fragment shading rate attachment in subpass %" PRIu32
                                         ", but the product of its "
                                         "height (%" PRIu32
                                         ") and the "
                                         "specified shading rate texel height (%" PRIu32
                                         ") is smaller than the corresponding "
                                         "framebuffer height (%" PRIu32 ").%s",
                                         subresource_range.baseMipLevel, j, mip_height,
                                         fsr_attachment->shadingRateAttachmentTexelSize.height, create_info.height,
                                         enabled_features.maintenance7
                                             ? ""
                                             : "\nHint: This can be allowed in some cases if maintenance7 feature is enabled.");
                    }
                    if (highest_view_bit >= 0) {
                        fsr_non_zero_viewmasks = true;
                    }
                    if (static_cast<int32_t>(subresource_range.layerCount) <= highest_view_bit &&
                        subresource_range.layerCount != 1) {
                        LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                        skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04537", objlist, attachment_loc,
                                         "has a layer count (%" PRIu32
                                         ") less than or equal to the highest bit in the view mask (%i) of subpass %" PRIu32 ".",
                                         subresource_range.layerCount, highest_view_bit, j);
                    }
                }
            }

            if (enabled_features.fragmentDensityMap && api_version >= VK_API_VERSION_1_1 && !per_layer_fdm) {
                const auto* fdm_attachment = vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapCreateInfoEXT>(rpci.pNext);

                if (fdm_attachment && fdm_attachment->fragmentDensityMapAttachment.attachment == i) {
                    int32_t layer_count = view_state->normalized_subresource_range.layerCount;
                    if (rp_state.has_multiview_enabled && layer_count != 1 && layer_count <= highest_view_bit) {
                        LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                        skip |=
                            LogError("VUID-VkFramebufferCreateInfo-renderPass-02746", objlist, attachment_loc,
                                     "has a layer count (%" PRId32
                                     ") that is not 1 and not greater than the index of the most significant bit (%d) in viewMask "
                                     "(0x%" PRIx32 ") but renderPass (%s) was specified with non-zero view masks.",
                                     layer_count, highest_view_bit, subpass.viewMask, FormatHandle(create_info.renderPass).c_str());
                    }

                    if (!rp_state.has_multiview_enabled && layer_count != 1) {
                        LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                        skip |= LogError("VUID-VkFramebufferCreateInfo-renderPass-02746", objlist, attachment_loc,
                                         "has a layer count (%" PRIu32
                                         ") not equal to 1 but renderPass (%s) was not specified with non-zero view masks.",
                                         layer_count, FormatHandle(create_info.renderPass).c_str());
                    }
                }
            }

            if (enabled_features.externalFormatResolve &&
                !device_state->android_external_format_resolve_null_color_attachment_prop && subpass.pResolveAttachments &&
                subpass.pResolveAttachments[0].attachment == i && subpass.pColorAttachments) {
                const uint64_t attachment_external_format =
                    GetExternalFormat(rpci.pAttachments[subpass.pResolveAttachments[0].attachment].pNext);
                const VkFormat ahb_resolve_format = device_state->GetExternalFormatResolveANDROID(attachment_external_format);
                const VkFormat color_format = rpci.pAttachments[subpass.pColorAttachments[0].attachment].format;
                if (ahb_resolve_format != VK_FORMAT_UNDEFINED && ahb_resolve_format != color_format) {
                    LogObjectList objlist(create_info.renderPass, image_views[i]);
                    skip |= LogError(
                        "VUID-VkFramebufferCreateInfo-nullColorAttachmentWithExternalFormatResolve-09349", objlist, attachment_loc,
                        "subpass[%" PRIu32 "].pResolveAttachments[0].attachment %" PRIu32 " has externalFormat %" PRIu64
                        " which corresponds to needing a color attachment format of %s, but the format is %s.",
                        j, i, attachment_external_format, string_VkFormat(ahb_resolve_format), string_VkFormat(color_format));
                }
            }
        }

        if (enabled_features.fragmentDensityMap) {
            const auto* fdm_attachment = vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapCreateInfoEXT>(rpci.pNext);
            if (fdm_attachment && fdm_attachment->fragmentDensityMapAttachment.attachment != VK_ATTACHMENT_UNUSED) {
                if (fdm_attachment->fragmentDensityMapAttachment.attachment == i) {
                    uint32_t ceiling_width = vvl::GetQuotientCeil(
                        create_info.width, phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.width);
                    if (mip_width < ceiling_width) {
                        LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                        skip |= LogError("VUID-VkFramebufferCreateInfo-pAttachments-02555", objlist, attachment_loc,
                                         "mip level %" PRIu32 " has width (%" PRIu32 ") smaller than the ceiling (%" PRIu32
                                         ") of framebuffer width (%" PRIu32 ") / maxFragmentDensityTexelSize.width (%" PRIu32 ").",
                                         subresource_range.baseMipLevel, mip_width, ceiling_width, create_info.width,
                                         phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.width);
                    }
                    uint32_t ceiling_height = vvl::GetQuotientCeil(
                        create_info.height, phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.height);
                    if (mip_height < ceiling_height) {
                        LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                        skip |=
                            LogError("VUID-VkFramebufferCreateInfo-pAttachments-02556", objlist, attachment_loc,
                                     "mip level %" PRIu32 " has height (%" PRIu32 ") smaller than the ceiling (%" PRIu32
                                     ") of framebuffer height (%" PRIu32 ") / maxFragmentDensityTexelSize.height (%" PRIu32 ").",
                                     subresource_range.baseMipLevel, mip_height, ceiling_height, create_info.height,
                                     phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize.height);
                    }
                    if (!per_layer_fdm && view_state->normalized_subresource_range.layerCount != 1 &&
                        !IsExtEnabled(extensions.vk_khr_multiview)) {
                        LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                        skip |= LogError("VUID-VkFramebufferCreateInfo-renderPass-02746", objlist, attachment_loc,
                                         "is referenced by "
                                         "VkRenderPassFragmentDensityMapCreateInfoEXT::fragmentDensityMapAttachment in "
                                         "the pNext chain, but it was created with subresourceRange.layerCount (%" PRIu32
                                         ") different from 1.",
                                         view_state->normalized_subresource_range.layerCount);
                    }
                    if ((image_state->create_flags & VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT) != 0) {
                        LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                        skip |= LogError("VUID-VkFramebufferCreateInfo-pAttachments-02552", objlist, attachment_loc,
                                         "must not be created with flag value VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT if it is "
                                         "used as a fragment density map");
                    }
                } else if (!enabled_features.fragmentDensityMapNonSubsampledImages &&
                           (image_state->create_flags & VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT) == 0) {
                    LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                    skip |= LogError("VUID-VkFramebufferCreateInfo-renderPass-02553", objlist, attachment_loc,
                                     "is not created with flag value "
                                     "VK_IMAGE_CREATE_SUBSAMPLED_BIT_EXT and "
                                     "fragmentDensityMapNonSubsampledImages is not enabled");
                }
            }
        }

        if (used_as_input_color_resolve_depth_stencil_attachment) {
            if (mip_width < create_info.width) {
                LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04533", objlist, attachment_loc,
                                 "mip level %" PRIu32 " has width (%" PRIu32
                                 ") smaller than the corresponding framebuffer width (%" PRIu32 ").",
                                 mip_level, mip_width, create_info.width);
            }
            if (mip_height < create_info.height) {
                LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04534", objlist, attachment_loc,
                                 "mip level %" PRIu32 " has height (%" PRIu32
                                 ") smaller than the corresponding framebuffer height (%" PRIu32 ").",
                                 mip_level, mip_height, create_info.height);
            }
            uint32_t layerCount = view_state->GetAttachmentLayerCount();
            if (layerCount < create_info.layers) {
                LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04535", objlist, attachment_loc,
                                 "has a VkImageViewCreateInfo::subresourceRange::layerCount of %" PRIu32
                                 " which is smaller than VkFramebufferCreateInfo::layers (%" PRIu32 ").",
                                 layerCount, create_info.layers);
            }
        }

        if (used_as_fragment_shading_rate_attachment && !fsr_non_zero_viewmasks) {
            if (subresource_range.layerCount != 1 && subresource_range.layerCount < create_info.layers) {
                LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04538", objlist, attachment_loc,
                                 "has a layer count (%" PRIu32
                                 ") "
                                 "smaller than the corresponding framebuffer layer count (%" PRIu32 ").",
                                 subresource_range.layerCount, create_info.layers);
            }
        }

        if (IsIdentitySwizzle(ivci.components) == false) {
            LogObjectList objlist(create_info.renderPass, image_views[i]);
            skip |= LogError("VUID-VkFramebufferCreateInfo-pAttachments-00884", objlist, attachment_loc,
                             "has non-identity swizzle. All "
                             "framebuffer attachments must have been created with the identity swizzle. Here are the actual "
                             "swizzle values:\n%s",
                             string_VkComponentMapping(ivci.components).c_str());
        }
        if ((ivci.viewType == VK_IMAGE_VIEW_TYPE_2D) || (ivci.viewType == VK_IMAGE_VIEW_TYPE_2D_ARRAY)) {
            if (image_state && image_state->GetImageType() == VK_IMAGE_TYPE_3D) {
                if (vkuFormatIsDepthOrStencil(ivci.format)) {
                    LogObjectList objlist(create_info.renderPass, image_views[i], ivci.image);
                    skip |= LogError("VUID-VkFramebufferCreateInfo-pAttachments-00891", objlist, attachment_loc,
                                     "has an image view type of %s which was taken from image %s of type "
                                     "VK_IMAGE_TYPE_3D, but the image view format is a "
                                     "depth/stencil format %s.",
                                     string_VkImageViewType(ivci.viewType), FormatHandle(ivci.image).c_str(),
                                     string_VkFormat(ivci.format));
                }
            }
        }
        if (ivci.viewType == VK_IMAGE_VIEW_TYPE_3D) {
            LogObjectList objlist(create_info.renderPass, image_views[i]);
            skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04113", objlist, attachment_loc,
                             "has an image view type of VK_IMAGE_VIEW_TYPE_3D.");
        }
    }

    return skip;
}

bool CoreChecks::ValidateTileMemoryAttachments(const VkImageView* image_views, const Location& loc, const vvl::RenderPass& rp_state,
                                               const VkRenderPassCreateInfo2& rpci) const {
    bool skip = false;
    if (!enabled_features.tileMemoryHeap) {
        return skip;
    }

    vvl::unordered_set<uint32_t> resolve_attachment_indexes;

    for (const auto [i, subpass] : vvl::enumerate(rpci.pSubpasses, rpci.subpassCount)) {
        if (!subpass.pResolveAttachments || !subpass.pColorAttachments) {
            continue;
        }

        for (uint32_t j = 0; j < subpass.colorAttachmentCount; ++j) {
            if (subpass.pResolveAttachments[j].attachment != VK_ATTACHMENT_UNUSED) {
                resolve_attachment_indexes.insert(subpass.pResolveAttachments[j].attachment);
            }
        }
    }

    for (uint32_t i = 0; i < rp_state.create_info.attachmentCount; ++i) {
        if (resolve_attachment_indexes.find(i) == resolve_attachment_indexes.end()) {
            continue;
        }
        const Location attachment_loc = loc.dot(Field::pAttachments, i);
        auto image_view_state = Get<vvl::ImageView>(image_views[i]);
        ASSERT_AND_CONTINUE(image_view_state);

        auto bound_memory_states = image_view_state->image_state->GetBoundMemoryStates();
        for (const auto& bound_memory : bound_memory_states) {
            if (bound_memory && HasTileMemoryType(bound_memory->allocate_info.memoryTypeIndex)) {
                const bool is_imageless = loc.function != Func::vkCreateFramebuffer;
                const char* vuid = is_imageless ? "VUID-VkRenderPassBeginInfo-framebuffer-12328"
                                                : "VUID-VkFramebufferCreateInfo-pAttachments-12327";
                LogObjectList objlist(rp_state.VkHandle(), image_views[i], bound_memory->VkHandle());
                skip |= LogError(vuid, objlist, attachment_loc,
                                 "%s (attachment %" PRIu32
                                 ", used as a resolve attachment by renderPass)"
                                 " is bound to %s created from a VkMemoryHeap with"
                                 " VK_MEMORY_HEAP_TILE_MEMORY_BIT_QCOM.",
                                 FormatHandle(image_view_state->Handle()).c_str(), i, FormatHandle(bound_memory->Handle()).c_str());
            }
        }
    }
    return skip;
}

bool CoreChecks::ValidateFrameBufferAttachmentsImageless(
    const VkFramebufferCreateInfo& create_info, const Location& create_info_loc, const VkRenderPassCreateInfo2& rpci,
    const VkFramebufferAttachmentsCreateInfo& framebuffer_attachments_create_info) const {
    bool skip = false;

    for (uint32_t i = 0; i < create_info.attachmentCount; ++i) {
        const Location attachment_loc = create_info_loc.dot(Field::pAttachments, i);
        auto& aii = framebuffer_attachments_create_info.pAttachmentImageInfos[i];
        bool format_found = false;
        for (uint32_t j = 0; j < aii.viewFormatCount; ++j) {
            if (aii.pViewFormats[j] == rpci.pAttachments[i].format) {
                format_found = true;
            }
        }
        if (!format_found) {
            skip |= LogError("VUID-VkFramebufferCreateInfo-flags-03205", create_info.renderPass,
                             create_info_loc.pNext(Struct::VkFramebufferAttachmentsCreateInfo, Field::pAttachmentImageInfos, i)
                                 .dot(Field::pViewFormats),
                             "does not include format %s used by the corresponding attachment for renderPass (%s).",
                             string_VkFormat(rpci.pAttachments[i].format), FormatHandle(create_info.renderPass).c_str());
        }

        bool used_as_input_color_resolve_depth_stencil_attachment = false;
        bool used_as_fragment_shading_rate_attachment = false;
        bool fsr_non_zero_viewmasks = false;

        for (uint32_t j = 0; j < rpci.subpassCount; ++j) {
            const VkSubpassDescription2& subpass = rpci.pSubpasses[j];

            int highest_view_bit = MostSignificantBit(subpass.viewMask);

            for (uint32_t k = 0; k < rpci.pSubpasses[j].inputAttachmentCount; ++k) {
                if (subpass.pInputAttachments[k].attachment == i) {
                    used_as_input_color_resolve_depth_stencil_attachment = true;
                    break;
                }
            }

            for (uint32_t k = 0; k < rpci.pSubpasses[j].colorAttachmentCount; ++k) {
                if (subpass.pColorAttachments[k].attachment == i ||
                    (subpass.pResolveAttachments && subpass.pResolveAttachments[k].attachment == i)) {
                    used_as_input_color_resolve_depth_stencil_attachment = true;
                    break;
                }
            }

            if (subpass.pDepthStencilAttachment && subpass.pDepthStencilAttachment->attachment == i) {
                used_as_input_color_resolve_depth_stencil_attachment = true;
            }

            if (enabled_features.attachmentFragmentShadingRate) {
                const auto* fsr_attachment = vku::FindStructInPNextChain<VkFragmentShadingRateAttachmentInfoKHR>(subpass.pNext);
                if (fsr_attachment && fsr_attachment->pFragmentShadingRateAttachment &&
                    fsr_attachment->pFragmentShadingRateAttachment->attachment == i) {
                    used_as_fragment_shading_rate_attachment = true;
                    const bool validate_render_area =
                        !enabled_features.maintenance7 ||
                        !phys_dev_ext_props.maintenance7_props.robustFragmentShadingRateAttachmentAccess;
                    if (validate_render_area &&
                        (aii.width * fsr_attachment->shadingRateAttachmentTexelSize.width) < create_info.width) {
                        skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04543", create_info.renderPass, attachment_loc,
                                         "is used as a fragment shading rate attachment in subpass %" PRIu32
                                         ", but the product of its width (%" PRIu32
                                         ") and the "
                                         "specified shading rate texel width (%" PRIu32
                                         ") is smaller than the corresponding framebuffer "
                                         "width (%" PRIu32 ").%s",
                                         j, aii.width, fsr_attachment->shadingRateAttachmentTexelSize.width, create_info.width,
                                         enabled_features.maintenance7
                                             ? ""
                                             : "\nHint: This can be allowed in some cases if maintenance7 feature is enabled.");
                    }
                    if (validate_render_area &&
                        (aii.height * fsr_attachment->shadingRateAttachmentTexelSize.height) < create_info.height) {
                        skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04544", create_info.renderPass, attachment_loc,
                                         "is used as a fragment shading rate attachment in subpass %" PRIu32
                                         ", but the product of its "
                                         "height (%" PRIu32
                                         ") and the "
                                         "specified shading rate texel height (%" PRIu32
                                         ") is smaller than the corresponding "
                                         "framebuffer height (%" PRIu32 ").%s",
                                         j, aii.height, fsr_attachment->shadingRateAttachmentTexelSize.height, create_info.height,
                                         enabled_features.maintenance7
                                             ? ""
                                             : "\nHint: This can be allowed in some cases if maintenance7 feature is enabled.");
                    }
                    if (highest_view_bit >= 0) {
                        fsr_non_zero_viewmasks = true;
                    }
                    if (aii.layerCount != 1 && static_cast<int32_t>(aii.layerCount) <= highest_view_bit) {
                        skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04587", create_info.renderPass, attachment_loc,
                                         "has a layer count (%" PRIu32
                                         ") "
                                         "less than or equal to the highest bit in the view mask (%i) of subpass %" PRIu32 ".",
                                         aii.layerCount, highest_view_bit, j);
                    }
                }
            }

            if (enabled_features.fragmentDensityMap) {
                const auto* fdm_attachment = vku::FindStructInPNextChain<VkRenderPassFragmentDensityMapCreateInfoEXT>(rpci.pNext);

                if (fdm_attachment && fdm_attachment->fragmentDensityMapAttachment.attachment == i) {
                    const auto& maxFragmentDensityTexelSize =
                        phys_dev_ext_props.fragment_density_map_props.maxFragmentDensityTexelSize;
                    const uint32_t ceiling_width = vvl::GetQuotientCeil(create_info.width, maxFragmentDensityTexelSize.width);
                    if (aii.width < ceiling_width) {
                        LogObjectList objlist(create_info.renderPass);
                        skip |= LogError("VUID-VkFramebufferCreateInfo-flags-03196", objlist, attachment_loc,
                                         "is used as a fragment density map attachment in subpass %" PRIu32
                                         ", but the quotient of the framebuffer width (%" PRIu32
                                         ") and the allowed maximum fragment density texel width (%" PRIu32
                                         ") is greater than the corresponding fragment density attachment "
                                         "width (%" PRIu32 ").",
                                         j, create_info.width, maxFragmentDensityTexelSize.width, aii.width);
                    }
                    const uint32_t ceiling_height = vvl::GetQuotientCeil(create_info.height, maxFragmentDensityTexelSize.height);
                    if (aii.height < ceiling_height) {
                        LogObjectList objlist(create_info.renderPass);
                        skip |= LogError("VUID-VkFramebufferCreateInfo-flags-03197", objlist, attachment_loc,
                                         "is used as a fragment density map attachment in subpass %" PRIu32
                                         ", but the quotient of the framebuffer height (%" PRIu32
                                         ") and the allowed maximum fragment density texel height (%" PRIu32
                                         ") is greater than the corresponding fragment density attachment "
                                         "height (%" PRIu32 ").",
                                         j, create_info.height, maxFragmentDensityTexelSize.height, aii.height);
                    }
                }
            }
        }

        if (used_as_input_color_resolve_depth_stencil_attachment) {
            if (aii.width < create_info.width) {
                skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04541", create_info.renderPass, attachment_loc,
                                 "has a width of only %" PRIu32 ", but framebuffer has a width of %" PRIu32 ".", aii.width,
                                 create_info.width);
            }

            if (aii.height < create_info.height) {
                skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04542", create_info.renderPass, attachment_loc,
                                 "has a height of only %" PRIu32 ", but framebuffer has a height of %" PRIu32 ".", aii.height,
                                 create_info.height);
            }

            if ((rpci.subpassCount == 0) || (rpci.pSubpasses[0].viewMask == 0)) {
                if (aii.layerCount < create_info.layers) {
                    skip |= LogError("VUID-VkFramebufferCreateInfo-renderPass-04546", create_info.renderPass, attachment_loc,
                                     "has only %" PRIu32 " layers, but framebuffer has %" PRIu32 " layers.", aii.layerCount,
                                     create_info.layers);
                }
            }
        }

        if (used_as_fragment_shading_rate_attachment && !fsr_non_zero_viewmasks) {
            if (aii.layerCount != 1 && aii.layerCount < create_info.layers) {
                skip |= LogError("VUID-VkFramebufferCreateInfo-flags-04545", create_info.renderPass, attachment_loc,
                                 "has a layer count (%" PRIu32 ") smaller than the corresponding framebuffer layer count (%" PRIu32
                                 ").",
                                 aii.layerCount, create_info.layers);
            }
        }
    }

    // Validate image usage
    uint32_t attachment_index = VK_ATTACHMENT_UNUSED;
    for (uint32_t i = 0; i < rpci.subpassCount; ++i) {
        const VkSubpassDescription2& subpass = rpci.pSubpasses[i];

        skip |= MatchUsage(subpass.colorAttachmentCount, subpass.pColorAttachments, create_info,
                           VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, "VUID-VkFramebufferCreateInfo-flags-03201", create_info_loc);
        skip |= MatchUsage(subpass.colorAttachmentCount, subpass.pResolveAttachments, create_info,
                           VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, "VUID-VkFramebufferCreateInfo-flags-03201", create_info_loc);
        skip |= MatchUsage(1, subpass.pDepthStencilAttachment, create_info, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                           "VUID-VkFramebufferCreateInfo-flags-03202", create_info_loc);
        skip |= MatchUsage(subpass.inputAttachmentCount, subpass.pInputAttachments, create_info,
                           VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT, "VUID-VkFramebufferCreateInfo-flags-03204", create_info_loc);

        const auto* depth_stencil_resolve = vku::FindStructInPNextChain<VkSubpassDescriptionDepthStencilResolve>(subpass.pNext);
        if (depth_stencil_resolve != nullptr) {
            skip |= MatchUsage(1, depth_stencil_resolve->pDepthStencilResolveAttachment, create_info,
                               VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, "VUID-VkFramebufferCreateInfo-flags-03203",
                               create_info_loc);
        }

        const auto* fragment_shading_rate_attachment_info =
            vku::FindStructInPNextChain<VkFragmentShadingRateAttachmentInfoKHR>(subpass.pNext);
        if (enabled_features.attachmentFragmentShadingRate && fragment_shading_rate_attachment_info != nullptr) {
            skip |= MatchUsage(1, fragment_shading_rate_attachment_info->pFragmentShadingRateAttachment, create_info,
                               VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR, "VUID-VkFramebufferCreateInfo-flags-04549",
                               create_info_loc);
        }
    }

    // VUID-VkSubpassDescription2-multiview-06558 forces viewMask to be zero if not using multiView
    if ((rpci.subpassCount > 0) && (rpci.pSubpasses[0].viewMask != 0)) {
        for (uint32_t i = 0; i < rpci.subpassCount; ++i) {
            const VkSubpassDescription2& subpass = rpci.pSubpasses[i];
            const auto* depth_stencil_resolve = vku::FindStructInPNextChain<VkSubpassDescriptionDepthStencilResolve>(subpass.pNext);
            uint32_t view_bits = subpass.viewMask;
            int highest_view_bit = MostSignificantBit(view_bits);

            for (uint32_t j = 0; j < subpass.colorAttachmentCount; ++j) {
                attachment_index = subpass.pColorAttachments[j].attachment;
                if (attachment_index != VK_ATTACHMENT_UNUSED) {
                    int32_t layer_count = framebuffer_attachments_create_info.pAttachmentImageInfos[attachment_index].layerCount;
                    if (layer_count <= highest_view_bit) {
                        skip |= LogError(
                            "VUID-VkFramebufferCreateInfo-renderPass-03198", create_info.renderPass,
                            create_info_loc
                                .pNext(Struct::VkFramebufferAttachmentsCreateInfo, Field::pAttachmentImageInfos, attachment_index)
                                .dot(Field::layerCount),
                            "is %" PRId32 ", but the view mask for subpass %" PRIu32
                            " in renderPass (%s) "
                            "includes layer %i, with that attachment specified as a color attachment %" PRIu32 ".",
                            layer_count, i, FormatHandle(create_info.renderPass).c_str(), highest_view_bit, j);
                    }
                }
                if (subpass.pResolveAttachments) {
                    attachment_index = subpass.pResolveAttachments[j].attachment;
                    if (attachment_index != VK_ATTACHMENT_UNUSED) {
                        int32_t layer_count =
                            framebuffer_attachments_create_info.pAttachmentImageInfos[attachment_index].layerCount;
                        if (layer_count <= highest_view_bit) {
                            skip |=
                                LogError("VUID-VkFramebufferCreateInfo-renderPass-03198", create_info.renderPass,
                                         create_info_loc
                                             .pNext(Struct::VkFramebufferAttachmentsCreateInfo, Field::pAttachmentImageInfos,
                                                    attachment_index)
                                             .dot(Field::layerCount),
                                         "is %" PRId32 ", but the view mask for subpass %" PRIu32
                                         " in renderPass (%s) "
                                         "includes layer %i, with that attachment specified as a resolve attachment %" PRIu32 ".",
                                         layer_count, i, FormatHandle(create_info.renderPass).c_str(), highest_view_bit, j);
                        }
                    }
                }
            }

            for (uint32_t j = 0; j < subpass.inputAttachmentCount; ++j) {
                attachment_index = subpass.pInputAttachments[j].attachment;
                if (attachment_index != VK_ATTACHMENT_UNUSED) {
                    int32_t layer_count = framebuffer_attachments_create_info.pAttachmentImageInfos[attachment_index].layerCount;
                    if (layer_count <= highest_view_bit) {
                        skip |= LogError(
                            "VUID-VkFramebufferCreateInfo-renderPass-03198", create_info.renderPass,
                            create_info_loc
                                .pNext(Struct::VkFramebufferAttachmentsCreateInfo, Field::pAttachmentImageInfos, attachment_index)
                                .dot(Field::layerCount),
                            "is %" PRId32 ", but the view mask for subpass %" PRIu32
                            " in renderPass (%s) "
                            "includes layer %i, with that attachment specified as an input attachment %" PRIu32 ".",
                            layer_count, i, FormatHandle(create_info.renderPass).c_str(), highest_view_bit, j);
                    }
                }
            }

            if (subpass.pDepthStencilAttachment != nullptr) {
                attachment_index = subpass.pDepthStencilAttachment->attachment;
                if (attachment_index != VK_ATTACHMENT_UNUSED) {
                    int32_t layer_count = framebuffer_attachments_create_info.pAttachmentImageInfos[attachment_index].layerCount;
                    if (layer_count <= highest_view_bit) {
                        skip |= LogError(
                            "VUID-VkFramebufferCreateInfo-renderPass-03198", create_info.renderPass,
                            create_info_loc
                                .pNext(Struct::VkFramebufferAttachmentsCreateInfo, Field::pAttachmentImageInfos, attachment_index)
                                .dot(Field::layerCount),
                            "is %" PRId32 ", but the view mask for subpass %" PRIu32
                            " in renderPass (%s) "
                            "includes layer %i, with that attachment specified as a depth/stencil attachment.",
                            layer_count, i, FormatHandle(create_info.renderPass).c_str(), highest_view_bit);
                    }
                }

                if (depth_stencil_resolve != nullptr && depth_stencil_resolve->pDepthStencilResolveAttachment != nullptr) {
                    attachment_index = depth_stencil_resolve->pDepthStencilResolveAttachment->attachment;
                    if (attachment_index != VK_ATTACHMENT_UNUSED) {
                        int32_t layer_count =
                            framebuffer_attachments_create_info.pAttachmentImageInfos[attachment_index].layerCount;
                        if (layer_count <= highest_view_bit) {
                            skip |= LogError("VUID-VkFramebufferCreateInfo-renderPass-03198", create_info.renderPass,
                                             create_info_loc
                                                 .pNext(Struct::VkFramebufferAttachmentsCreateInfo, Field::pAttachmentImageInfos,
                                                        attachment_index)
                                                 .dot(Field::layerCount),
                                             "is %" PRId32 ", but the view mask for subpass %" PRIu32
                                             " in renderPass (%s) "
                                             "includes layer %i, with that attachment specified as a depth/stencil resolve "
                                             "attachment.",
                                             layer_count, i, FormatHandle(create_info.renderPass).c_str(), highest_view_bit);
                        }
                    }
                }
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidateFrameBufferSubpasses(const VkFramebufferCreateInfo& create_info, const Location& create_info_loc,
                                              const VkRenderPassCreateInfo2& rpci) const {
    bool skip = false;
    for (uint32_t subpass = 0; subpass < rpci.subpassCount; subpass++) {
        const VkSubpassDescription2& subpass_description = rpci.pSubpasses[subpass];
        // Verify input attachments:
        skip |= MatchUsage(subpass_description.inputAttachmentCount, subpass_description.pInputAttachments, create_info,
                           VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT, "VUID-VkFramebufferCreateInfo-pAttachments-00879", create_info_loc);
        // Verify color attachments:
        skip |= MatchUsage(subpass_description.colorAttachmentCount, subpass_description.pColorAttachments, create_info,
                           VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, "VUID-VkFramebufferCreateInfo-pAttachments-00877", create_info_loc);
        // Verify depth/stencil attachments:
        skip |= MatchUsage(1, subpass_description.pDepthStencilAttachment, create_info, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                           "VUID-VkFramebufferCreateInfo-pAttachments-02633", create_info_loc);
        // Verify depth/stecnil resolve
        if (const auto* ds_resolve =
                vku::FindStructInPNextChain<VkSubpassDescriptionDepthStencilResolve>(subpass_description.pNext)) {
            skip |=
                MatchUsage(1, ds_resolve->pDepthStencilResolveAttachment, create_info, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                           "VUID-VkFramebufferCreateInfo-pAttachments-02634", create_info_loc);
        }

        // Verify fragment shading rate attachments
        if (const auto* fragment_shading_rate_attachment_info =
                vku::FindStructInPNextChain<VkFragmentShadingRateAttachmentInfoKHR>(subpass_description.pNext)) {
            skip |= MatchUsage(1, fragment_shading_rate_attachment_info->pFragmentShadingRateAttachment, create_info,
                               VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR, "VUID-VkFramebufferCreateInfo-flags-04548",
                               create_info_loc);
        }

        const auto* ms_rendered_to_single_sampled =
            vku::FindStructInPNextChain<VkMultisampledRenderToSingleSampledInfoEXT>(subpass_description.pNext);
        if (ms_rendered_to_single_sampled && ms_rendered_to_single_sampled->multisampledRenderToSingleSampledEnable) {
            skip |= MsRenderedToSingleSampledValidateFBAttachments(
                subpass_description.inputAttachmentCount, subpass_description.pInputAttachments, create_info, rpci, subpass,
                ms_rendered_to_single_sampled->rasterizationSamples, create_info_loc);
            skip |= MsRenderedToSingleSampledValidateFBAttachments(
                subpass_description.colorAttachmentCount, subpass_description.pColorAttachments, create_info, rpci, subpass,
                ms_rendered_to_single_sampled->rasterizationSamples, create_info_loc);
            if (subpass_description.pDepthStencilAttachment) {
                skip |= MsRenderedToSingleSampledValidateFBAttachments(
                    1, subpass_description.pDepthStencilAttachment, create_info, rpci, subpass,
                    ms_rendered_to_single_sampled->rasterizationSamples, create_info_loc);
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateDestroyFramebuffer(VkDevice device, VkFramebuffer framebuffer,
                                                   const VkAllocationCallbacks* pAllocator, const ErrorObject& error_obj) const {
    bool skip = false;
    if (auto framebuffer_state = Get<vvl::Framebuffer>(framebuffer)) {
        skip |= ValidateObjectNotInUse(framebuffer_state.get(), error_obj.location, "VUID-vkDestroyFramebuffer-framebuffer-00892");
    }
    return skip;
}

bool CoreChecks::ValidateInheritanceInfoFramebuffer(const vvl::CommandBuffer& cb_state,
                                                    const core::CommandBufferSubState& secondary_cb_state,
                                                    const VkCommandBufferInheritanceInfo& secondary_inheritance_info,
                                                    const Location& loc) const {
    bool skip = false;
    if (cb_state.IsSecondary() && !cb_state.active_framebuffer) {
        return skip;  // Nested secondary command buffer, the framebuffer of the render pass instance is not known yet
    }
    VkFramebuffer primary_fb = cb_state.active_framebuffer ? cb_state.active_framebuffer->VkHandle() : VK_NULL_HANDLE;
    VkFramebuffer secondary_fb = secondary_inheritance_info.framebuffer;
    if (secondary_fb != VK_NULL_HANDLE && primary_fb != secondary_fb) {
        const LogObjectList objlist(cb_state.Handle(), secondary_cb_state.Handle(), secondary_fb, primary_fb);
        skip |= LogError("VUID-vkCmdExecuteCommands-pCommandBuffers-00099", objlist, loc,
                         "called with invalid secondary %s which has a %s"
                         " that is not the same as the primary command buffer's current active %s.",
                         FormatHandle(secondary_cb_state.Handle()).c_str(), FormatHandle(secondary_fb).c_str(),
                         FormatHandle(primary_fb).c_str());
    }
    return skip;
}

// TODO - loc_info makes no sense coming from a secondary command buffer
bool CoreChecks::ValidateRenderingAttachmentLocations(const VkRenderingAttachmentLocationInfo& location_info,
                                                      const LogObjectList objlist, const Location& loc_info) const {
    bool skip = false;

    if (location_info.pColorAttachmentLocations) {
        vvl::unordered_map<uint32_t, uint32_t> unique;

        for (uint32_t i = 0; i < location_info.colorAttachmentCount; ++i) {
            const uint32_t location = location_info.pColorAttachmentLocations[i];
            const Location loc = loc_info.dot(Struct::VkRenderingAttachmentLocationInfo, Field::pColorAttachmentLocations, i);

            if (!enabled_features.dynamicRenderingLocalRead && location != i) {
                skip |= LogError("VUID-VkRenderingAttachmentLocationInfo-dynamicRenderingLocalRead-09512", objlist, loc,
                                 "is %" PRIu32 " while expected to be %" PRIu32
                                 " because the dynamicRenderingLocalRead feature is not enabled",
                                 location, i);
            }

            if (location == VK_ATTACHMENT_UNUSED) {
                continue;
            }

            if (unique.find(location) != unique.end()) {
                skip |= LogError("VUID-VkRenderingAttachmentLocationInfo-pColorAttachmentLocations-09513", objlist, loc,
                                 "(%" PRIu32 ") has same value as pColorAttachmentLocations[%" PRIu32 "] (%" PRIu32 ").", location,
                                 unique[location], location);
            } else
                unique[location] = i;

            if (location >= phys_dev_props.limits.maxColorAttachments) {
                skip |= LogError("VUID-VkRenderingAttachmentLocationInfo-pColorAttachmentLocations-09515", objlist, loc,
                                 "(%" PRIu32 ") is greater than or equal to maxColorAttachments (%" PRIu32 ")", location,
                                 phys_dev_props.limits.maxColorAttachments);
            }
        }
    }

    if (location_info.colorAttachmentCount > phys_dev_props.limits.maxColorAttachments) {
        skip |=
            LogError("VUID-VkRenderingAttachmentLocationInfo-colorAttachmentCount-09514", objlist,
                     loc_info.dot(Field::colorAttachmentCount), "(%" PRIu32 ") is greater than maxColorAttachments (%" PRIu32 ").",
                     location_info.colorAttachmentCount, phys_dev_props.limits.maxColorAttachments);
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdSetRenderingAttachmentLocations(VkCommandBuffer commandBuffer,
                                                                   const VkRenderingAttachmentLocationInfo* pLocationInfo,
                                                                   const ErrorObject& error_obj) const {
    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    bool skip = false;

    if (!enabled_features.dynamicRenderingLocalRead) {
        skip |= LogError("VUID-vkCmdSetRenderingAttachmentLocations-dynamicRenderingLocalRead-09509", commandBuffer,
                         error_obj.location, "dynamicRenderingLocalRead was not enabled.");
    }

    skip |= ValidateCmd(cb_state, error_obj.location);

    const auto* rp_state_ptr = cb_state.active_render_pass.get();
    if (!rp_state_ptr) {
        return skip;  // called outside a render pass (validated elsewhere)
    }

    const auto& rp_state = *rp_state_ptr;
    if (!rp_state.use_dynamic_rendering) {
        const LogObjectList objlist(commandBuffer, rp_state.VkHandle());
        if (!rp_state.use_dynamic_rendering_inherited) {
            skip |= LogError("VUID-vkCmdSetRenderingAttachmentLocations-commandBuffer-09511", commandBuffer, error_obj.location,
                             "is called inside vkCmdBeginRenderPass, but this command is only used for dynamic rendering "
                             "(vkCmdBeginRendering).");
        } else {
            assert(cb_state.IsSecondary());
            skip |= LogError("VUID-vkCmdSetRenderingAttachmentLocations-commandBuffer-09511", objlist, error_obj.location,
                             "is not allowed in secondary command buffers using an inherited (VkCommandBufferInheritanceInfo) "
                             "render pass, vkCmdBeginRendering needs to have been called prior to this command.");
        }
    }

    if (pLocationInfo->colorAttachmentCount != cb_state.GetDynamicRenderingColorAttachmentCount()) {
        skip |= LogError("VUID-vkCmdSetRenderingAttachmentLocations-pLocationInfo-09510", commandBuffer,
                         error_obj.location.dot(Field::pLocationInfo).dot(Field::colorAttachmentCount),
                         "(%" PRIu32 ") is not equal to %s::colorAttachmentCount (%" PRIu32 ") when render pass began",
                         pLocationInfo->colorAttachmentCount,
                         rp_state.use_dynamic_rendering_inherited ? "VkCommandBufferInheritanceRenderingInfo" : "VkRenderingInfo",
                         cb_state.GetDynamicRenderingColorAttachmentCount());
    }

    skip |= ValidateRenderingAttachmentLocations(*pLocationInfo, commandBuffer, error_obj.location.dot(Field::pLocationInfo));

    return skip;
}

bool CoreChecks::PreCallValidateCmdSetRenderingAttachmentLocationsKHR(VkCommandBuffer commandBuffer,
                                                                      const VkRenderingAttachmentLocationInfoKHR* pLocationInfo,
                                                                      const ErrorObject& error_obj) const {
    return PreCallValidateCmdSetRenderingAttachmentLocations(commandBuffer, pLocationInfo, error_obj);
}

// TODO - loc_info makes no sense coming from a secondary command buffer
bool CoreChecks::ValidateRenderingInputAttachmentIndices(const VkRenderingInputAttachmentIndexInfo& index_info,
                                                         const LogObjectList objlist, const Location& loc_info) const {
    bool skip = false;

    const bool maintenance12 = enabled_features.maintenance12;
    const uint32_t max_index = maintenance12 ? phys_dev_ext_props.maintenance12_props.maxInputAttachmentIndex
                                             : phys_dev_props.limits.maxPerStageDescriptorInputAttachments;

    vvl::unordered_map<uint32_t, uint32_t> unique;
    if (index_info.pColorAttachmentInputIndices) {
        for (uint32_t i = 0; i < index_info.colorAttachmentCount; ++i) {
            const uint32_t color_index = index_info.pColorAttachmentInputIndices[i];
            if (color_index == VK_ATTACHMENT_UNUSED) {
                continue;
            } else if (!enabled_features.dynamicRenderingLocalRead) {
                skip |= LogError("VUID-VkRenderingInputAttachmentIndexInfo-dynamicRenderingLocalRead-09519", objlist,
                                 loc_info.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::pColorAttachmentInputIndices, i),
                                 "is %" PRIu32 " but must be VK_ATTACHMENT_UNUSED", color_index);
            }

            if (unique.find(color_index) != unique.end()) {
                skip |= LogError("VUID-VkRenderingInputAttachmentIndexInfo-pColorAttachmentInputIndices-09522", objlist,
                                 loc_info.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::pColorAttachmentInputIndices, i),
                                 "(%" PRIu32 ") has same value as in pColorAttachmentInputIndices[%" PRIu32 "] (%" PRIu32 ").",
                                 color_index, unique[color_index], index_info.pColorAttachmentInputIndices[unique[color_index]]);
            } else {
                unique[color_index] = i;
            }

            if (color_index >= max_index) {
                const char* vuid = maintenance12 ? "VUID-VkRenderingInputAttachmentIndexInfo-pDepthInputAttachmentIndex-12537"
                                                 : "VUID-VkRenderingInputAttachmentIndexInfo-pDepthInputAttachmentIndex-12274";
                skip |=
                    LogError(vuid, objlist,
                             loc_info.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::pColorAttachmentInputIndices, i),
                             "(%" PRIu32 ") is not less than %s (%" PRIu32 ").%s", color_index,
                             maintenance12 ? "maxInputAttachmentIndex" : "maxPerStageDescriptorInputAttachments", max_index,
                             maintenance12 ? "" : "\nHint: This can be allowed in some cases if maintenance12 feature is enabled.");
            }
        }
    }

    if (index_info.pDepthInputAttachmentIndex && *index_info.pDepthInputAttachmentIndex != VK_ATTACHMENT_UNUSED) {
        const uint32_t depth_index = *index_info.pDepthInputAttachmentIndex;
        if (!enabled_features.dynamicRenderingLocalRead) {
            skip |= LogError("VUID-VkRenderingInputAttachmentIndexInfo-dynamicRenderingLocalRead-09520", objlist,
                             loc_info.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::pDepthInputAttachmentIndex),
                             "is %" PRIu32 " but must be VK_ATTACHMENT_UNUSED", depth_index);
        }

        if (unique.find(depth_index) != unique.end()) {
            skip |= LogError("VUID-VkRenderingInputAttachmentIndexInfo-pColorAttachmentInputIndices-09523", objlist,
                             loc_info.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::pDepthInputAttachmentIndex),
                             "(%" PRIu32 ") has same value as in pColorAttachmentInputIndices[%" PRIu32 "] (%" PRIu32 ").",
                             depth_index, unique[depth_index], index_info.pColorAttachmentInputIndices[unique[depth_index]]);
        }

        if (depth_index >= max_index) {
            const char* vuid = maintenance12 ? "VUID-VkRenderingInputAttachmentIndexInfo-pDepthInputAttachmentIndex-12537"
                                             : "VUID-VkRenderingInputAttachmentIndexInfo-pDepthInputAttachmentIndex-12274";
            skip |= LogError(vuid, objlist,
                             loc_info.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::pDepthInputAttachmentIndex),
                             "(%" PRIu32 ") is not less than %s (%" PRIu32 ").%s", depth_index,
                             maintenance12 ? "maxInputAttachmentIndex" : "maxPerStageDescriptorInputAttachments", max_index,
                             maintenance12 ? "" : "\nHint: This can be allowed in some cases if maintenance12 feature is enabled.");
        }
    }

    if (index_info.pStencilInputAttachmentIndex && *index_info.pStencilInputAttachmentIndex != VK_ATTACHMENT_UNUSED) {
        const uint32_t stencil_index = *index_info.pStencilInputAttachmentIndex;
        if (!enabled_features.dynamicRenderingLocalRead) {
            skip |= LogError("VUID-VkRenderingInputAttachmentIndexInfo-dynamicRenderingLocalRead-09521", objlist,
                             loc_info.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::pStencilInputAttachmentIndex),
                             "is %" PRIu32 " but must be VK_ATTACHMENT_UNUSED", stencil_index);
        }

        if (unique.find(stencil_index) != unique.end()) {
            skip |= LogError("VUID-VkRenderingInputAttachmentIndexInfo-pColorAttachmentInputIndices-09524", objlist,
                             loc_info.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::pStencilInputAttachmentIndex),
                             "(%" PRIu32 ") has same value as in pColorAttachmentInputIndices[%" PRIu32 "] (%" PRIu32 ").",
                             stencil_index, unique[stencil_index], index_info.pColorAttachmentInputIndices[unique[stencil_index]]);
        }

        if (stencil_index >= max_index) {
            const char* vuid = maintenance12 ? "VUID-VkRenderingInputAttachmentIndexInfo-pDepthInputAttachmentIndex-12537"
                                             : "VUID-VkRenderingInputAttachmentIndexInfo-pDepthInputAttachmentIndex-12274";
            skip |= LogError(vuid, objlist,
                             loc_info.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::pStencilInputAttachmentIndex),
                             "(%" PRIu32 ") is not less than %s (%" PRIu32 ").%s", stencil_index,
                             maintenance12 ? "maxInputAttachmentIndex" : "maxPerStageDescriptorInputAttachments", max_index,
                             maintenance12 ? "" : "\nHint: This can be allowed in some cases if maintenance12 feature is enabled.");
        }
    }

    if (index_info.colorAttachmentCount > phys_dev_props.limits.maxColorAttachments) {
        skip |= LogError("VUID-VkRenderingInputAttachmentIndexInfo-colorAttachmentCount-09525", objlist,
                         loc_info.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::colorAttachmentCount),
                         "(%" PRIu32 ") is greater than maxColorAttachments (%" PRIu32 ").", index_info.colorAttachmentCount,
                         phys_dev_props.limits.maxColorAttachments);
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdSetRenderingInputAttachmentIndices(VkCommandBuffer commandBuffer,
                                                                      const VkRenderingInputAttachmentIndexInfo* pLocationInfo,
                                                                      const ErrorObject& error_obj) const {
    const auto& cb_state = *GetRead<vvl::CommandBuffer>(commandBuffer);
    bool skip = false;

    if (!enabled_features.dynamicRenderingLocalRead) {
        skip |= LogError("VUID-vkCmdSetRenderingInputAttachmentIndices-dynamicRenderingLocalRead-09516", commandBuffer,
                         error_obj.location, "dynamicRenderingLocalRead was not enabled.");
    }

    skip |= ValidateCmd(cb_state, error_obj.location);

    const auto* rp_state_ptr = cb_state.active_render_pass.get();
    if (!rp_state_ptr) {
        return skip;  // called outside a render pass (validated elsewhere)
    }

    const auto& rp_state = *rp_state_ptr;
    if (!rp_state.use_dynamic_rendering) {
        const LogObjectList objlist(commandBuffer, rp_state.VkHandle());
        if (!rp_state.use_dynamic_rendering_inherited) {
            skip |= LogError("VUID-vkCmdSetRenderingInputAttachmentIndices-commandBuffer-09518", objlist, error_obj.location,
                             "is called inside vkCmdBeginRenderPass, but this command is only used for dynamic rendering "
                             "(vkCmdBeginRendering).");
        } else {
            assert(cb_state.IsSecondary());
            skip |= LogError("VUID-vkCmdSetRenderingInputAttachmentIndices-commandBuffer-09518", objlist, error_obj.location,
                             "is not allowed in secondary command buffers using an inherited (VkCommandBufferInheritanceInfo) "
                             "render pass, vkCmdBeginRendering needs to have been called prior to this command.");
        }
    }

    if (pLocationInfo->colorAttachmentCount != cb_state.GetDynamicRenderingColorAttachmentCount()) {
        const Location loc = error_obj.location.dot(Struct::VkRenderingInputAttachmentIndexInfo, Field::colorAttachmentCount);

        skip |= LogError("VUID-vkCmdSetRenderingInputAttachmentIndices-pInputAttachmentIndexInfo-09517", commandBuffer, loc,
                         "(%" PRIu32 ") is not equal to %s::colorAttachmentCount (%" PRIu32 ") when render pass began",
                         pLocationInfo->colorAttachmentCount,
                         rp_state.use_dynamic_rendering_inherited ? "VkCommandBufferInheritanceRenderingInfo" : "VkRenderingInfo",
                         cb_state.GetDynamicRenderingColorAttachmentCount());
    }

    skip |= ValidateRenderingInputAttachmentIndices(*pLocationInfo, commandBuffer, error_obj.location);

    return skip;
}

bool CoreChecks::PreCallValidateCmdSetRenderingInputAttachmentIndicesKHR(
    VkCommandBuffer commandBuffer, const VkRenderingInputAttachmentIndexInfoKHR* pLocationInfo,
    const ErrorObject& error_obj) const {
    return PreCallValidateCmdSetRenderingInputAttachmentIndices(commandBuffer, pLocationInfo, error_obj);
}

bool CoreChecks::ValidateCustomResolveCreateInfoEXT(const VkCustomResolveCreateInfoEXT& create_info, const Location& loc) const {
    bool skip = false;
    if (create_info.colorAttachmentCount > phys_dev_props.limits.maxColorAttachments) {
        skip |= LogError("VUID-VkCustomResolveCreateInfoEXT-colorAttachmentCount-11507", device,
                         loc.pNext(Struct::VkCustomResolveCreateInfoEXT, Field::colorAttachmentCount),
                         "(%" PRIu32
                         ") must be less than or equal to "
                         "maxColorAttachments (%" PRIu32 ").",
                         create_info.colorAttachmentCount, phys_dev_props.limits.maxColorAttachments);
    }
    for (uint32_t i = 0; i < create_info.colorAttachmentCount; i++) {
        const VkFormat color_format = create_info.pColorAttachmentFormats[i];
        if (color_format == VK_FORMAT_UNDEFINED) {
            continue;
        }
        if (!vkuFormatIsColor(color_format)) {
            skip |= LogError("VUID-VkCustomResolveCreateInfoEXT-pColorAttachmentFormats-11510", device,
                             loc.pNext(Struct::VkCustomResolveCreateInfoEXT, Field::pColorAttachmentFormats, i),
                             "(%s) is not a valid color format.", string_VkFormat(color_format));
        } else {
            const VkFormatFeatureFlags2 format_features = GetPotentialFormatFeatures(color_format);
            if ((format_features & (VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_2_LINEAR_COLOR_ATTACHMENT_BIT_NV)) ==
                0) {
                skip |= LogError("VUID-VkCustomResolveCreateInfoEXT-pColorAttachmentFormats-11510", device,
                                 loc.pNext(Struct::VkCustomResolveCreateInfoEXT, Field::pColorAttachmentFormats, i),
                                 "(%s) is missing VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT or "
                                 "VK_FORMAT_FEATURE_2_LINEAR_COLOR_ATTACHMENT_BIT_NV support\n(supported features: %s)",
                                 string_VkFormat(color_format), string_VkFormatFeatureFlags2(format_features).c_str());
            }
        }
    }
    if (create_info.depthAttachmentFormat != VK_FORMAT_UNDEFINED) {
        if (!vkuFormatHasDepth(create_info.depthAttachmentFormat)) {
            skip |= LogError("VUID-VkCustomResolveCreateInfoEXT-depthAttachmentFormat-11508", device,
                             loc.pNext(Struct::VkCustomResolveCreateInfoEXT, Field::depthAttachmentFormat),
                             "(%s) is not a valid depth format.", string_VkFormat(create_info.depthAttachmentFormat));
        } else {
            const VkFormatFeatureFlags2 format_features = GetPotentialFormatFeatures(create_info.depthAttachmentFormat);
            if ((format_features & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
                skip |= LogError("VUID-VkCustomResolveCreateInfoEXT-depthAttachmentFormat-11509", device,
                                 loc.pNext(Struct::VkCustomResolveCreateInfoEXT, Field::depthAttachmentFormat),
                                 "(%s) is missing VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT support\n(supported features: %s)",
                                 string_VkFormat(create_info.depthAttachmentFormat),
                                 string_VkFormatFeatureFlags2(format_features).c_str());
            }
        }
    }
    if (create_info.stencilAttachmentFormat != VK_FORMAT_UNDEFINED) {
        if (!vkuFormatHasStencil(create_info.stencilAttachmentFormat)) {
            skip |= LogError("VUID-VkCustomResolveCreateInfoEXT-stencilAttachmentFormat-11511", device,
                             loc.pNext(Struct::VkCustomResolveCreateInfoEXT, Field::stencilAttachmentFormat),
                             "(%s) is not a valid stencil format.", string_VkFormat(create_info.stencilAttachmentFormat));
        } else {
            const VkFormatFeatureFlags2 format_features = GetPotentialFormatFeatures(create_info.stencilAttachmentFormat);
            if ((format_features & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0) {
                skip |= LogError("VUID-VkCustomResolveCreateInfoEXT-stencilAttachmentFormat-11512", device,
                                 loc.pNext(Struct::VkCustomResolveCreateInfoEXT, Field::stencilAttachmentFormat),
                                 "(%s) is missing VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT support\n(supported features: %s)",
                                 string_VkFormat(create_info.stencilAttachmentFormat),
                                 string_VkFormatFeatureFlags2(format_features).c_str());
            }
        }

        if (create_info.depthAttachmentFormat != VK_FORMAT_UNDEFINED &&
            create_info.stencilAttachmentFormat != VK_FORMAT_UNDEFINED &&
            create_info.stencilAttachmentFormat != create_info.depthAttachmentFormat) {
            skip |=
                LogError("VUID-VkCustomResolveCreateInfoEXT-depthAttachmentFormat-11513", device,
                         loc.pNext(Struct::VkCustomResolveCreateInfoEXT, Field::stencilAttachmentFormat),
                         "(%s) is not the same as depthAttachmentFormat (%s).",
                         string_VkFormat(create_info.stencilAttachmentFormat), string_VkFormat(create_info.depthAttachmentFormat));
        }
    }
    return skip;
}
