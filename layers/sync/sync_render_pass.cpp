/* Copyright (c) 2019-2026 The Khronos Group Inc.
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

#include "sync/sync_render_pass.h"
#include "sync/sync_validation.h"
#include "sync/sync_image.h"
#include "state_tracker/render_pass_state.h"
#include "state_tracker/pipeline_state.h"
#include "utils/vk_api_utils.h"
#include "utils/math_utils.h"
#include <vulkan/utility/vk_format_utils.h>
#include <algorithm>

namespace syncval {

class ValidateResolveAction {
  public:
    ValidateResolveAction(const SyncEnvironment& env, VulkanTypedHandle render_pass_handle, uint32_t subpass, uint32_t view_mask,
                          const AccessContext& access_context, const ErrorReporter& reporter)
        : env_(env),
          render_pass_handle_(render_pass_handle),
          subpass_(subpass),
          view_mask_(view_mask),
          context_(access_context),
          reporter_(reporter),
          skip_(false) {}

    void operator()(const char* aspect_name, const char* resolve_action_name, uint32_t src_at, uint32_t dst_at,
                    const AttachmentViewGen& view_gen, AttachmentViewGen::Gen gen_type, SyncAccessIndex current_usage,
                    const AttachmentAccess& attachment_access) {
        const HazardResult hazard =
            context_.DetectAttachmentHazard(view_gen, gen_type, current_usage, attachment_access, view_mask_, env_.queue_id);
        if (hazard.IsHazard()) {
            const SyncValidator& validator = env_.validator;
            const LogObjectList objlist = BaseObjectList(env_, reporter_, render_pass_handle_);

            std::ostringstream ss;
            ss << validator.FormatHandle(view_gen.GetViewState()->Handle());
            ss << " (" << resolve_action_name << " of " << aspect_name << " multisample attachment " << src_at;
            ss << " in subpass " << subpass_ << " of " << validator.FormatHandle(render_pass_handle_) << ")";
            const std::string resource_description = ss.str();
            const std::string error =
                validator.error_messages_.RenderPassResolveError(env_, hazard, reporter_, resource_description);
            skip_ |= reporter_.ReportHazard(hazard, view_gen.GetViewState()->Handle(), objlist, reporter_.loc, error);
        }
    }
    // Providing a mechanism for the constructing caller to get the result of the validation
    bool GetSkip() const { return skip_; }

  private:
    const SyncEnvironment& env_;
    const VulkanTypedHandle render_pass_handle_;
    const uint32_t subpass_;
    const uint32_t view_mask_;
    const AccessContext& context_;
    const ErrorReporter& reporter_;
    bool skip_;
};

class UpdateStateResolveAction {
  public:
    UpdateStateResolveAction(AccessContext& context, uint32_t view_mask, ResourceUsageTag tag, QueueId queue_id)
        : context_(context), view_mask_(view_mask), tag_(tag), queue_id_(queue_id) {}
    void operator()(const char*, const char*, uint32_t, uint32_t, const AttachmentViewGen& view_gen,
                    AttachmentViewGen::Gen gen_type, SyncAccessIndex current_usage, const AttachmentAccess& attachment_access) {
        context_.UpdateAttachmentAccessState(view_gen, gen_type, current_usage, attachment_access, ResourceUsageTagEx{tag_},
                                             view_mask_, queue_id_);
    }

  private:
    AccessContext& context_;
    const uint32_t view_mask_;
    const ResourceUsageTag tag_;
    const QueueId queue_id_;
};

std::unique_ptr<AccessContext[]> InitSubpassContexts(VkQueueFlags queue_flags, const vvl::RenderPass& rp_state,
                                                     const AccessContext& external_context, QueueId queue_id) {
    const uint32_t subpass_count = rp_state.create_info.subpassCount;
    auto subpass_contexts = std::make_unique<AccessContext[]>(subpass_count);
    // Add this for all subpasses here so that they exsist during next subpass validation
    for (uint32_t pass = 0; pass < subpass_count; pass++) {
        subpass_contexts[pass].validator = external_context.validator;
        subpass_contexts[pass].InitFrom(pass, queue_flags, rp_state.subpass_dependency_infos, subpass_contexts.get(),
                                        external_context, queue_id);
    }
    return subpass_contexts;
}

static SyncAccessIndex ColorLoadUsage(VkAttachmentLoadOp load_op) {
    if (load_op == VK_ATTACHMENT_LOAD_OP_NONE) {
        return SYNC_ACCESS_INDEX_NONE;
    } else if (load_op == VK_ATTACHMENT_LOAD_OP_LOAD) {
        return SYNC_COLOR_ATTACHMENT_OUTPUT_COLOR_ATTACHMENT_READ;
    } else {
        return SYNC_COLOR_ATTACHMENT_OUTPUT_COLOR_ATTACHMENT_WRITE;
    }
}

static SyncAccessIndex DepthStencilLoadUsage(VkAttachmentLoadOp load_op) {
    if (load_op == VK_ATTACHMENT_LOAD_OP_NONE) {
        return SYNC_ACCESS_INDEX_NONE;
    } else if (load_op == VK_ATTACHMENT_LOAD_OP_LOAD) {
        return SYNC_EARLY_FRAGMENT_TESTS_DEPTH_STENCIL_ATTACHMENT_READ;
    } else {
        return SYNC_EARLY_FRAGMENT_TESTS_DEPTH_STENCIL_ATTACHMENT_WRITE;
    }
}

// Keeps only those bits in view_mask for which subpass is "enabled" based on subpass_per_view.
static std::optional<uint32_t> FilterViewMask(uint32_t view_mask, uint32_t subpass,
                                              const vvl::RenderPass::SubpassPerView& subpass_per_view) {
    // Special case when multiview is disabled to unify caller code
    if (view_mask == 0) {
        return (subpass_per_view[0] == subpass) ? std::optional<uint32_t>(0) : std::nullopt;
    }

    uint32_t filtered_view_mask = 0;
    const auto view_indices = GetSetBitIndices(view_mask);
    for (uint8_t view_index : view_indices) {
        if (subpass_per_view[view_index] == subpass) {
            filtered_view_mask |= 1 << view_index;
        }
    }
    return (filtered_view_mask != 0) ? std::optional<uint32_t>(filtered_view_mask) : std::nullopt;
}

// Caller must manage returned pointer
static AccessContext* CreateStoreResolveProxyContext(const AccessContext& context, const vvl::RenderPass& rp_state,
                                                     uint32_t render_pass_instance_id, uint32_t subpass, uint32_t view_mask,
                                                     const AttachmentViewGenVector& attachment_views, QueueId queue_id) {
    auto* proxy = new AccessContext(*context.validator);
    proxy->InitFrom(context);
    RenderPassAccessContext::UpdateAttachmentResolveAccess(rp_state, attachment_views, render_pass_instance_id, subpass, view_mask,
                                                           kInvalidTag, *proxy, queue_id);
    RenderPassAccessContext::UpdateAttachmentStoreAccess(rp_state, attachment_views, render_pass_instance_id, subpass, view_mask,
                                                         kInvalidTag, *proxy, queue_id);
    return proxy;
}

static bool ExternalDependenciesMissInitialTransition(const vvl::RenderPass& render_pass, uint32_t attachment) {
    // Skip the hint when dependency coverage is uncertain
    if (render_pass.create_info.pAttachments[attachment].flags & VK_ATTACHMENT_DESCRIPTION_MAY_ALIAS_BIT) {
        return false;
    }
    const auto& first_subpasses = render_pass.attachment_first_subpass[attachment];
    const uint32_t first_subpass = *std::min_element(first_subpasses.begin(), first_subpasses.end());
    bool found_external = false;
    for (uint32_t i = 0; i < render_pass.create_info.dependencyCount; ++i) {
        const auto& dependency = render_pass.create_info.pDependencies[i];
        if (dependency.srcSubpass == VK_SUBPASS_EXTERNAL) {
            if (dependency.dstSubpass >= first_subpass) {
                return false;
            }
            // Skip the hint when dependency coverage is uncertain
            if (render_pass.create_info.pSubpasses[dependency.dstSubpass].pNext) {
                return false;
            }
            found_external = true;
        }
    }
    // Returns true for a proven miss. False includes uncertain cases
    return found_external;
}

// Layout transitions are handled as if the were occuring in the beginning of the next subpass
bool RenderPassAccessContext::ValidateLayoutTransitions(const SyncEnvironment& env, const AccessContext& access_context,
                                                        const vvl::RenderPass& rp_state, uint32_t render_pass_instance_id,
                                                        uint32_t subpass, uint32_t view_mask,
                                                        const AttachmentViewGenVector& attachment_views,
                                                        const ErrorReporter& reporter) {
    bool skip = false;
    // As validation methods are const and precede the record/update phase, for any tranistions from the immediately
    // previous subpass, we have to validate them against a copy of the AccessContext, with resolve operations applied, as
    // those affects have not been recorded yet.
    //
    // Note: we could be more efficient by tracking whether or not we actually *have* any changes (e.g. attachment resolve)
    // to apply and only copy then, if this proves a hot spot.
    std::unique_ptr<AccessContext> src_context_proxy;
    SubpassBarrier proxy_subpass_barrier;

    const auto& transitions = rp_state.subpass_transitions[subpass];
    for (const auto& transition : transitions) {
        const SubpassBarrier& subpass_barrier = access_context.GetSubpassBarrier(transition.src_subpass);
        const SubpassBarrier* p_subpass_barrier = &subpass_barrier;

        const bool src_context_needs_proxy =
            transition.src_subpass != VK_SUBPASS_EXTERNAL && (transition.src_subpass + 1 == subpass);

        if (src_context_needs_proxy) {
            if (!src_context_proxy) {
                // TODO: this looks wrong to create proxy once for all iterations.
                // Proxy depends on current iteration (transition.src_subpass), so it should be recreated
                // each time when needed. Write a test that exposes this and make a fix.
                src_context_proxy.reset(CreateStoreResolveProxyContext(*subpass_barrier.src_subpass_context, rp_state,
                                                                       render_pass_instance_id, transition.src_subpass, view_mask,
                                                                       attachment_views, env.queue_id));
                proxy_subpass_barrier = subpass_barrier;
                proxy_subpass_barrier.src_subpass_context = src_context_proxy.get();
            }
            p_subpass_barrier = &proxy_subpass_barrier;
        }
        auto hazard = access_context.DetectSubpassTransitionHazard(*p_subpass_barrier, attachment_views[transition.attachment]);
        if (hazard.IsHazard()) {
            const SyncValidator& validator = env.validator;
            const LogObjectList objlist = BaseObjectList(env, reporter, rp_state.Handle());

            const vvl::ImageView* attachment_view = attachment_views[transition.attachment].GetViewState();
            std::ostringstream ss;
            ss << "in subpass " << subpass << " of " << validator.FormatHandle(rp_state.Handle());
            ss << " on attachment " << transition.attachment << " (";
            ss << validator.FormatHandle(attachment_view->Handle());
            ss << ", " << validator.FormatHandle(GetImage(*attachment_view)->Handle());
            ss << ", oldLayout " << string_VkImageLayout(transition.old_layout);
            ss << ", newLayout " << string_VkImageLayout(transition.new_layout);
            ss << ")";
            const std::string resource_description = ss.str();

            if (hazard.PriorTag() == kInvalidTag) {
                const std::string error = validator.error_messages_.RenderPassLayoutTransitionVsResolveError(
                    env, hazard, reporter, resource_description, rp_state.Handle(), transition.old_layout, transition.new_layout,
                    transition.src_subpass);
                skip |= reporter.ReportHazard(hazard, attachment_view->Handle(), objlist, reporter.loc, error);
            } else {
                const bool external_dependencies_miss_initial_transition =
                    transition.src_subpass == VK_SUBPASS_EXTERNAL &&
                    ExternalDependenciesMissInitialTransition(rp_state, transition.attachment);
                const std::string error = validator.error_messages_.RenderPassLayoutTransitionError(
                    env, hazard, reporter, resource_description, transition.old_layout, transition.new_layout,
                    external_dependencies_miss_initial_transition);
                skip |= reporter.ReportHazard(hazard, attachment_view->Handle(), objlist, reporter.loc, error);
            }
        }
    }
    return skip;
}

bool RenderPassAccessContext::ValidateLoadOperation(const SyncEnvironment& env, const AccessContext& access_context,
                                                    const vvl::RenderPass& rp_state, uint32_t render_pass_instance_id,
                                                    uint32_t subpass, uint32_t view_mask,
                                                    const AttachmentViewGenVector& attachment_views,
                                                    const ErrorReporter& reporter) {
    bool skip = false;

    AttachmentAccess attachment_access;
    attachment_access.type = AttachmentAccessType::LoadOp;
    attachment_access.render_pass_instance_id = render_pass_instance_id;
    attachment_access.subpass = subpass;

    for (uint32_t i = 0; i < rp_state.create_info.attachmentCount; i++) {
        if (auto filtered_view_mask = FilterViewMask(view_mask, subpass, rp_state.attachment_first_subpass[i])) {
            const auto& view_gen = attachment_views[i];
            const auto& ci = rp_state.create_info.pAttachments[i];

            // Need check in the following way
            // 1) if the usage bit isn't in the dest_access_scope, and there is layout traniition for initial use, report hazard
            //    vs. transition
            // 2) if there isn't a layout transition, we need to look at the  external context with a "detect hazard" operation
            //    for each aspect loaded.

            const bool has_depth = vkuFormatHasDepth(ci.format);
            const bool has_stencil = vkuFormatHasStencil(ci.format);
            const bool is_color = !(has_depth || has_stencil);

            const SyncAccessIndex load_index = has_depth ? DepthStencilLoadUsage(ci.loadOp) : ColorLoadUsage(ci.loadOp);
            const SyncAccessIndex stencil_load_index = has_stencil ? DepthStencilLoadUsage(ci.stencilLoadOp) : load_index;

            HazardResult hazard;
            const char* aspect = nullptr;

            bool checked_stencil = false;
            if (is_color && (load_index != SYNC_ACCESS_INDEX_NONE)) {
                attachment_access.ordering = AttachmentOrdering::kColorAttachment;
                hazard = access_context.DetectAttachmentHazard(view_gen, view_gen.GetLoadGen(VK_IMAGE_ASPECT_COLOR_BIT, ci.loadOp),
                                                               load_index, attachment_access, *filtered_view_mask, env.queue_id);
                aspect = "color";
            } else {
                if (has_depth && (load_index != SYNC_ACCESS_INDEX_NONE)) {
                    attachment_access.ordering = AttachmentOrdering::kDepthStencilAttachment;
                    hazard =
                        access_context.DetectAttachmentHazard(view_gen, view_gen.GetLoadGen(VK_IMAGE_ASPECT_DEPTH_BIT, ci.loadOp),
                                                              load_index, attachment_access, *filtered_view_mask, env.queue_id);
                    aspect = "depth";
                }
                if (!hazard.IsHazard() && has_stencil && (stencil_load_index != SYNC_ACCESS_INDEX_NONE)) {
                    attachment_access.ordering = AttachmentOrdering::kDepthStencilAttachment;
                    hazard = access_context.DetectAttachmentHazard(
                        view_gen, view_gen.GetLoadGen(VK_IMAGE_ASPECT_STENCIL_BIT, ci.stencilLoadOp), stencil_load_index,
                        attachment_access, *filtered_view_mask, env.queue_id);
                    aspect = "stencil";
                    checked_stencil = true;
                }
            }

            if (hazard.IsHazard()) {
                const VkAttachmentLoadOp load_op = checked_stencil ? ci.stencilLoadOp : ci.loadOp;
                const SyncValidator& validator = env.validator;
                const LogObjectList objlist = BaseObjectList(env, reporter, rp_state.Handle());

                std::ostringstream ss;
                ss << "the " << aspect << " aspect of attachment " << i;
                ss << " (" << validator.FormatHandle(view_gen.GetViewState()->Handle()) << ")";
                ss << " in subpass " << subpass;
                ss << " of " << validator.FormatHandle(rp_state.Handle());
                ss << " (loadOp " << string_VkAttachmentLoadOp(load_op) << ")";
                const std::string resource_description = ss.str();

                if (hazard.PriorTag() == kInvalidTag) {  // Hazard vs. ILT
                    const std::string error = validator.error_messages_.RenderPassLoadOpVsLayoutTransitionError(
                        env, hazard, reporter, resource_description, load_op, is_color);
                    skip |= reporter.ReportHazard(hazard, view_gen.GetViewState()->Handle(), objlist, reporter.loc, error);
                } else {
                    const std::string error = validator.error_messages_.RenderPassLoadOpError(
                        env, hazard, reporter, resource_description, subpass, i, load_op, is_color);
                    skip |= reporter.ReportHazard(hazard, view_gen.GetViewState()->Handle(), objlist, reporter.loc, error);
                }
            }
        }
    }
    return skip;
}

// Store operation validation can ignore resolve (before it) and layout tranistions after it.  The first is ignored
// because of the ordering guarantees w.r.t. sample access and that the resolve validation hasn't altered the state, because
// store is part of the same Next/End operation.
// The latter is handled in layout transistion validation directly
bool RenderPassAccessContext::ValidateStoreOperation(const SyncEnvironment& env, const ErrorReporter& reporter) const {
    bool skip = false;

    const AttachmentAccess attachment_access =
        GetAttachmentAccess(AttachmentOrdering::kColorAndDepthStencil, AttachmentAccessType::StoreOp);
    const uint32_t view_mask = rp_state_->create_info.pSubpasses[current_subpass_].viewMask;

    for (uint32_t i = 0; i < rp_state_->create_info.attachmentCount; i++) {
        if (auto filtered_view_mask = FilterViewMask(view_mask, current_subpass_, rp_state_->attachment_last_subpass[i])) {
            const AttachmentViewGen& view_gen = attachment_views_[i];
            const auto& ci = rp_state_->create_info.pAttachments[i];

            // The spec states that "don't care" is an operation with VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            // so we assume that an implementation is *free* to write in that case, meaning that for correctness
            // sake, we treat DONT_CARE as writing.
            const bool has_depth = vkuFormatHasDepth(ci.format);
            const bool has_stencil = vkuFormatHasStencil(ci.format);
            const bool is_color = !(has_depth || has_stencil);
            const bool has_store_write = StoreOpWrites(ci.storeOp, ci.loadOp);
            if (!has_stencil && !has_store_write) {
                continue;
            }

            HazardResult hazard;
            const char* aspect = nullptr;
            bool checked_stencil = false;
            if (is_color) {
                hazard = CurrentContext().DetectAttachmentHazard(view_gen, view_gen.GetStoreGen(VK_IMAGE_ASPECT_COLOR_BIT),
                                                                 SYNC_COLOR_ATTACHMENT_OUTPUT_COLOR_ATTACHMENT_WRITE,
                                                                 attachment_access, *filtered_view_mask, env.queue_id);
                aspect = "color";
            } else {
                const bool has_stencil_store_write = StoreOpWrites(ci.stencilStoreOp, ci.stencilLoadOp);
                if (has_depth && has_store_write) {
                    hazard = CurrentContext().DetectAttachmentHazard(view_gen, view_gen.GetStoreGen(VK_IMAGE_ASPECT_DEPTH_BIT),
                                                                     SYNC_LATE_FRAGMENT_TESTS_DEPTH_STENCIL_ATTACHMENT_WRITE,
                                                                     attachment_access, *filtered_view_mask, env.queue_id);
                    aspect = "depth";
                }
                if (!hazard.IsHazard() && has_stencil && has_stencil_store_write) {
                    hazard = CurrentContext().DetectAttachmentHazard(view_gen, view_gen.GetStoreGen(VK_IMAGE_ASPECT_STENCIL_BIT),
                                                                     SYNC_LATE_FRAGMENT_TESTS_DEPTH_STENCIL_ATTACHMENT_WRITE,
                                                                     attachment_access, *filtered_view_mask, env.queue_id);
                    aspect = "stencil";
                    checked_stencil = true;
                }
            }

            if (hazard.IsHazard()) {
                const SyncValidator& validator = env.validator;
                const char* const op_type_string = checked_stencil ? "stencilStoreOp" : "storeOp";
                const VkAttachmentStoreOp store_op = checked_stencil ? ci.stencilStoreOp : ci.storeOp;
                const LogObjectList objlist = BaseObjectList(env, reporter, rp_state_->Handle());

                std::ostringstream ss;
                ss << validator.FormatHandle(view_gen.GetViewState()->Handle());
                ss << " (subpass " << current_subpass_ << " of " << validator.FormatHandle(rp_state_->Handle());
                ss << ", attachment " << i;
                ss << ", aspect " << aspect << " during store with " << op_type_string;
                ss << " " << string_VkAttachmentStoreOp(store_op) << ")";
                const std::string resource_description = ss.str();

                const std::string error =
                    validator.error_messages_.RenderPassStoreOpError(env, hazard, reporter, resource_description, store_op);
                skip |= reporter.ReportHazard(hazard, view_gen.GetViewState()->Handle(), objlist, reporter.loc, error);
            }
        }
    }
    return skip;
}

// Traverse the attachment resolves for this a specific subpass, and do action() to them.
// Used by both validation and record operations
//
// The signature for Action() reflect the needs of both uses.
template <typename Action>
void ResolveOperation(Action& action, const vvl::RenderPass& rp_state, const AttachmentViewGenVector& attachment_views,
                      uint32_t render_pass_instance_id, uint32_t subpass) {
    const auto& rp_ci = rp_state.create_info;
    const auto* attachment_ci = rp_ci.pAttachments;
    const auto& subpass_ci = rp_ci.pSubpasses[subpass];

    AttachmentAccess attachment_access;
    attachment_access.render_pass_instance_id = render_pass_instance_id;
    attachment_access.subpass = subpass;

    // Color resolve requires an inuse color attachment and a matching inuse resolve attachment
    if (subpass_ci.pResolveAttachments && subpass_ci.pColorAttachments) {
        attachment_access.ordering = AttachmentOrdering::kColorAttachment;
        for (uint32_t i = 0; i < subpass_ci.colorAttachmentCount; i++) {
            const uint32_t color_attach = subpass_ci.pColorAttachments[i].attachment;
            const uint32_t resolve_attach = subpass_ci.pResolveAttachments[i].attachment;
            if (color_attach != VK_ATTACHMENT_UNUSED && resolve_attach != VK_ATTACHMENT_UNUSED) {
                const auto gen_type = AttachmentViewGen::GetRenderAreaGen(VK_IMAGE_ASPECT_COLOR_BIT);
                attachment_access.type = AttachmentAccessType::ResolveRead;
                action("color", "resolve read", color_attach, resolve_attach, attachment_views[color_attach], gen_type,
                       SYNC_COLOR_ATTACHMENT_OUTPUT_COLOR_ATTACHMENT_READ, attachment_access);

                attachment_access.type = AttachmentAccessType::ResolveWrite;
                action("color", "resolve write", color_attach, resolve_attach, attachment_views[resolve_attach], gen_type,
                       SYNC_COLOR_ATTACHMENT_OUTPUT_COLOR_ATTACHMENT_WRITE, attachment_access);
            }
        }
    }

    // Depth stencil resolve only if the extension is present
    const auto ds_resolve = vku::FindStructInPNextChain<VkSubpassDescriptionDepthStencilResolve>(subpass_ci.pNext);
    if (ds_resolve && ds_resolve->pDepthStencilResolveAttachment &&
        (ds_resolve->pDepthStencilResolveAttachment->attachment != VK_ATTACHMENT_UNUSED) && subpass_ci.pDepthStencilAttachment &&
        (subpass_ci.pDepthStencilAttachment->attachment != VK_ATTACHMENT_UNUSED)) {
        const auto src_at = subpass_ci.pDepthStencilAttachment->attachment;
        const auto src_ci = attachment_ci[src_at];
        // The formats are required to match so we can pick either
        const bool resolve_depth = (ds_resolve->depthResolveMode != VK_RESOLVE_MODE_NONE) && vkuFormatHasDepth(src_ci.format);
        const bool resolve_stencil = (ds_resolve->stencilResolveMode != VK_RESOLVE_MODE_NONE) && vkuFormatHasStencil(src_ci.format);
        const auto dst_at = ds_resolve->pDepthStencilResolveAttachment->attachment;

        // Figure out which aspects are actually touched during resolve operations
        const char* aspect_string = nullptr;
        VkImageAspectFlags aspect_mask = kDepthStencilAspects;
        if (resolve_depth && resolve_stencil) {
            aspect_string = "depth/stencil";
        } else if (resolve_depth) {
            // Validate depth only
            aspect_mask = VK_IMAGE_ASPECT_DEPTH_BIT;
            aspect_string = "depth";
        } else if (resolve_stencil) {
            // Validate all stencil only
            aspect_mask = VK_IMAGE_ASPECT_STENCIL_BIT;
            aspect_string = "stencil";
        }

        if (aspect_string) {
            const auto gen_type = AttachmentViewGen::GetRenderAreaGen(aspect_mask);
            attachment_access.ordering = AttachmentOrdering::kColorAndDepthStencil;

            attachment_access.type = AttachmentAccessType::ResolveRead;
            action(aspect_string, "resolve read", src_at, dst_at, attachment_views[src_at], gen_type,
                   SYNC_COLOR_ATTACHMENT_OUTPUT_COLOR_ATTACHMENT_READ, attachment_access);

            attachment_access.type = AttachmentAccessType::ResolveWrite;
            action(aspect_string, "resolve write", src_at, dst_at, attachment_views[dst_at], gen_type,
                   SYNC_COLOR_ATTACHMENT_OUTPUT_COLOR_ATTACHMENT_WRITE, attachment_access);
        }
    }
}

bool RenderPassAccessContext::ValidateResolveOperations(const SyncEnvironment& env, const ErrorReporter& reporter) const {
    const uint32_t view_mask = rp_state_->create_info.pSubpasses[current_subpass_].viewMask;
    ValidateResolveAction validate_action(env, rp_state_->Handle(), current_subpass_, view_mask, CurrentContext(), reporter);
    ResolveOperation(validate_action, *rp_state_, attachment_views_, render_pass_instance_id_, current_subpass_);
    return validate_action.GetSkip();
}

void RenderPassAccessContext::UpdateAttachmentResolveAccess(const vvl::RenderPass& rp_state,
                                                            const AttachmentViewGenVector& attachment_views,
                                                            uint32_t render_pass_instance_id, uint32_t subpass, uint32_t view_mask,
                                                            const ResourceUsageTag tag, AccessContext& access_context,
                                                            QueueId queue_id) {
    UpdateStateResolveAction update(access_context, view_mask, tag, queue_id);
    ResolveOperation(update, rp_state, attachment_views, render_pass_instance_id, subpass);
}

void RenderPassAccessContext::UpdateAttachmentStoreAccess(const vvl::RenderPass& rp_state,
                                                          const AttachmentViewGenVector& attachment_views,
                                                          uint32_t render_pass_instance_id, uint32_t subpass, uint32_t view_mask,
                                                          const ResourceUsageTag tag, AccessContext& access_context,
                                                          QueueId queue_id) {
    AttachmentAccess attachment_access;
    attachment_access.type = AttachmentAccessType::StoreOp;
    attachment_access.ordering = AttachmentOrdering::kColorAndDepthStencil;
    attachment_access.render_pass_instance_id = render_pass_instance_id;
    attachment_access.subpass = subpass;

    for (uint32_t i = 0; i < rp_state.create_info.attachmentCount; i++) {
        if (auto filtered_view_mask = FilterViewMask(view_mask, subpass, rp_state.attachment_last_subpass[i])) {
            const auto& view_gen = attachment_views[i];

            const auto& ci = rp_state.create_info.pAttachments[i];
            const bool has_depth = vkuFormatHasDepth(ci.format);
            const bool has_stencil = vkuFormatHasStencil(ci.format);
            const bool is_color = !(has_depth || has_stencil);
            const bool has_store_write = StoreOpWrites(ci.storeOp, ci.loadOp);

            if (is_color && has_store_write) {
                access_context.UpdateAttachmentAccessState(view_gen, view_gen.GetStoreGen(VK_IMAGE_ASPECT_COLOR_BIT),
                                                           SYNC_COLOR_ATTACHMENT_OUTPUT_COLOR_ATTACHMENT_WRITE, attachment_access,
                                                           ResourceUsageTagEx{tag}, *filtered_view_mask, queue_id);
            } else {
                if (has_depth && has_store_write) {
                    access_context.UpdateAttachmentAccessState(view_gen, view_gen.GetStoreGen(VK_IMAGE_ASPECT_DEPTH_BIT),
                                                               SYNC_LATE_FRAGMENT_TESTS_DEPTH_STENCIL_ATTACHMENT_WRITE,
                                                               attachment_access, ResourceUsageTagEx{tag}, *filtered_view_mask,
                                                               queue_id);
                }
                const bool has_stencil_store_write = StoreOpWrites(ci.stencilStoreOp, ci.stencilLoadOp);
                if (has_stencil && has_stencil_store_write) {
                    access_context.UpdateAttachmentAccessState(view_gen, view_gen.GetStoreGen(VK_IMAGE_ASPECT_STENCIL_BIT),
                                                               SYNC_LATE_FRAGMENT_TESTS_DEPTH_STENCIL_ATTACHMENT_WRITE,
                                                               attachment_access, ResourceUsageTagEx{tag}, *filtered_view_mask,
                                                               queue_id);
                }
            }
        }
    }
}

void RenderPassAccessContext::RecordLayoutTransitions(const vvl::RenderPass& rp_state, uint32_t subpass,
                                                      const AttachmentViewGenVector& attachment_views, const ResourceUsageTag tag,
                                                      AccessContext& access_context) {
    const auto& transitions = rp_state.subpass_transitions[subpass];
    for (const auto& transition : transitions) {
        const auto& view_gen = attachment_views[transition.attachment];
        const SubpassBarrier& subpass_barrier = access_context.GetSubpassBarrier(transition.src_subpass);
        const AccessContext& src_subpass_context = *subpass_barrier.src_subpass_context;

        // Import the attachments into the current context
        ApplySubpassTransitionBarrierAction barrier_action(subpass_barrier, tag);
        ImageRangeGen attachment_gen = view_gen.GetRangeGen(AttachmentViewGen::Gen::kViewSubresource);
        access_context.ResolveFromSubpassContext(barrier_action, src_subpass_context, attachment_gen);
    }
}

static uint32_t GetSubpassDepthStencilAttachmentIndex(const vku::safe_VkPipelineDepthStencilStateCreateInfo* pipe_ds_ci,
                                                      const vku::safe_VkAttachmentReference2* depth_stencil_ref) {
    return (pipe_ds_ci && depth_stencil_ref) ? depth_stencil_ref->attachment : VK_ATTACHMENT_UNUSED;
}

bool RenderPassAccessContext::ValidateDrawSubpassAttachment(const SyncEnvironment& env, const ErrorReporter& reporter,
                                                            const vvl::Pipeline* pipeline, uint32_t color_write_enabled_mask,
                                                            bool depth_write_enabled, bool stencil_write_enabled) const {
    bool skip = false;
    if (!pipeline || pipeline->RasterizationDisabled()) {
        return skip;
    }
    const auto& list = pipeline->fs_writable_output_location_list;
    const auto& subpass = rp_state_->create_info.pSubpasses[current_subpass_];
    const AccessContext& current_context = CurrentContext();

    auto report_atachment_hazard = [&env, &reporter](const HazardResult& hazard, const vvl::ImageView& attachment_view,
                                                     std::string_view attachment_description) {
        const SyncValidator& validator = env.validator;
        const vvl::Image& attachment_image = *GetImage(attachment_view);
        LogObjectList objlist = BaseObjectList(env, reporter, attachment_view.Handle());
        objlist.add(attachment_image.Handle());

        std::ostringstream ss;
        ss << attachment_description;
        ss << " (" << validator.FormatHandle(attachment_view.Handle());
        ss << ", " << validator.FormatHandle(attachment_image.Handle()) << ")";
        const std::string resource_description = ss.str();

        const std::string error = validator.error_messages_.RenderPassAttachmentError(env, hazard, reporter, resource_description);
        return reporter.ReportHazard(hazard, attachment_view.Handle(), objlist, reporter.loc, error);
    };

    // Input attachment accesses are validated by ShaderAccessCommand
    if (subpass.pColorAttachments && subpass.colorAttachmentCount && !list.empty()) {
        for (const auto location : list) {
            if (!IsColorAttachmentWriteEnabled(location, subpass.colorAttachmentCount, color_write_enabled_mask) ||
                subpass.pColorAttachments[location].attachment == VK_ATTACHMENT_UNUSED) {
                continue;
            }
            const AttachmentAccess attachment_access = GetAttachmentAccess(AttachmentOrdering::kColorAttachment);
            const AttachmentViewGen& view_gen = attachment_views_[subpass.pColorAttachments[location].attachment];
            HazardResult hazard = current_context.DetectAttachmentHazard(view_gen, view_gen.GetDrawGen(VK_IMAGE_ASPECT_COLOR_BIT),
                                                                         SYNC_COLOR_ATTACHMENT_OUTPUT_COLOR_ATTACHMENT_WRITE,
                                                                         attachment_access, subpass.viewMask, env.queue_id);
            if (hazard.IsHazard()) {
                std::ostringstream ss;
                ss << "color attachment " << location << " in subpass " << current_subpass_;
                const std::string attachment_description = ss.str();
                skip |= report_atachment_hazard(hazard, *view_gen.GetViewState(), attachment_description);
            }
        }
    }

    // TODO: Read operations for both depth and stencil are possible in the future.
    const auto ds_state = pipeline->DepthStencilState();
    const uint32_t depth_stencil_attachment = GetSubpassDepthStencilAttachmentIndex(ds_state, subpass.pDepthStencilAttachment);

    if (depth_stencil_attachment != VK_ATTACHMENT_UNUSED) {
        const AttachmentViewGen& view_gen = attachment_views_[depth_stencil_attachment];
        const vvl::ImageView& view_state = *view_gen.GetViewState();
        const VkFormat ds_format = view_state.create_info.format;
        const bool depth_write = depth_write_enabled && vkuFormatHasDepth(ds_format);
        const bool stencil_write = stencil_write_enabled && vkuFormatHasStencil(ds_format);

        if (depth_write) {
            const AttachmentOrdering ordering =
                GetPipelineAttachmentOrdering(*pipeline, VK_IMAGE_ASPECT_DEPTH_BIT, AttachmentOrdering::kDepthStencilAttachment);
            const AttachmentAccess attachment_access = GetAttachmentAccess(ordering);
            HazardResult hazard = current_context.DetectAttachmentHazard(view_gen, view_gen.GetDrawGen(VK_IMAGE_ASPECT_DEPTH_BIT),
                                                                         SYNC_LATE_FRAGMENT_TESTS_DEPTH_STENCIL_ATTACHMENT_WRITE,
                                                                         attachment_access, subpass.viewMask, env.queue_id);
            if (hazard.IsHazard()) {
                std::ostringstream ss;
                ss << "depth aspect of depth-stencil attachment in subpass " << current_subpass_;
                const std::string attachment_description = ss.str();
                skip |= report_atachment_hazard(hazard, view_state, attachment_description);
            }
        }
        if (stencil_write) {
            const AttachmentOrdering ordering =
                GetPipelineAttachmentOrdering(*pipeline, VK_IMAGE_ASPECT_STENCIL_BIT, AttachmentOrdering::kDepthStencilAttachment);
            const AttachmentAccess attachment_access = GetAttachmentAccess(ordering);
            HazardResult hazard = current_context.DetectAttachmentHazard(view_gen, view_gen.GetDrawGen(VK_IMAGE_ASPECT_STENCIL_BIT),
                                                                         SYNC_LATE_FRAGMENT_TESTS_DEPTH_STENCIL_ATTACHMENT_WRITE,
                                                                         attachment_access, subpass.viewMask, env.queue_id);
            if (hazard.IsHazard()) {
                std::ostringstream ss;
                ss << "stencil aspect of depth-stencil attachment in subpass " << current_subpass_;
                const std::string attachment_description = ss.str();
                skip |= report_atachment_hazard(hazard, view_state, attachment_description);
            }
        }
    }
    return skip;
}

void RenderPassAccessContext::RecordDrawSubpassAttachment(const vvl::Pipeline* pipeline, uint32_t color_write_enabled_mask,
                                                          bool depth_write_enabled, bool stencil_write_enabled,
                                                          ResourceUsageTag tag, QueueId queue_id) {
    if (!pipeline || pipeline->RasterizationDisabled()) {
        return;
    }
    const auto& list = pipeline->fs_writable_output_location_list;
    const auto& subpass = rp_state_->create_info.pSubpasses[current_subpass_];
    AccessContext& current_context = CurrentContext();

    // Input attachment accesses are recorded by ShaderAccessCommand
    if (subpass.pColorAttachments && subpass.colorAttachmentCount && !list.empty()) {
        for (const auto location : list) {
            if (!IsColorAttachmentWriteEnabled(location, subpass.colorAttachmentCount, color_write_enabled_mask) ||
                subpass.pColorAttachments[location].attachment == VK_ATTACHMENT_UNUSED) {
                continue;
            }
            const AttachmentAccess attachment_access = GetAttachmentAccess(AttachmentOrdering::kColorAttachment);
            const AttachmentViewGen& view_gen = attachment_views_[subpass.pColorAttachments[location].attachment];
            current_context.UpdateAttachmentAccessState(view_gen, view_gen.GetDrawGen(VK_IMAGE_ASPECT_COLOR_BIT),
                                                        SYNC_COLOR_ATTACHMENT_OUTPUT_COLOR_ATTACHMENT_WRITE, attachment_access,
                                                        ResourceUsageTagEx{tag}, subpass.viewMask, queue_id);
        }
    }

    // TODO: Read operations for both depth and stencil are possible in the future
    const auto* ds_state = pipeline->DepthStencilState();
    const uint32_t depth_stencil_attachment = GetSubpassDepthStencilAttachmentIndex(ds_state, subpass.pDepthStencilAttachment);
    if (depth_stencil_attachment != VK_ATTACHMENT_UNUSED) {
        const AttachmentViewGen& view_gen = attachment_views_[depth_stencil_attachment];
        const vvl::ImageView& view_state = *view_gen.GetViewState();
        const VkFormat ds_format = view_state.create_info.format;
        const bool depth_write = depth_write_enabled && vkuFormatHasDepth(ds_format);
        const bool stencil_write = stencil_write_enabled && vkuFormatHasStencil(ds_format);

        if (depth_write) {
            const AttachmentOrdering ordering =
                GetPipelineAttachmentOrdering(*pipeline, VK_IMAGE_ASPECT_DEPTH_BIT, AttachmentOrdering::kDepthStencilAttachment);
            const AttachmentAccess attachment_access = GetAttachmentAccess(ordering);
            current_context.UpdateAttachmentAccessState(view_gen, view_gen.GetDrawGen(VK_IMAGE_ASPECT_DEPTH_BIT),
                                                        SYNC_LATE_FRAGMENT_TESTS_DEPTH_STENCIL_ATTACHMENT_WRITE, attachment_access,
                                                        ResourceUsageTagEx{tag}, subpass.viewMask, queue_id);
        }
        if (stencil_write) {
            const AttachmentOrdering ordering =
                GetPipelineAttachmentOrdering(*pipeline, VK_IMAGE_ASPECT_STENCIL_BIT, AttachmentOrdering::kDepthStencilAttachment);
            const AttachmentAccess attachment_access = GetAttachmentAccess(ordering);
            current_context.UpdateAttachmentAccessState(view_gen, view_gen.GetDrawGen(VK_IMAGE_ASPECT_STENCIL_BIT),
                                                        SYNC_LATE_FRAGMENT_TESTS_DEPTH_STENCIL_ATTACHMENT_WRITE, attachment_access,
                                                        ResourceUsageTagEx{tag}, subpass.viewMask, queue_id);
        }
    }
}

const vvl::ImageView* RenderPassAccessContext::GetClearAttachmentView(const VkClearAttachment& clear_attachment) const {
    const auto& subpass = rp_state_->create_info.pSubpasses[current_subpass_];
    uint32_t attachment_index = VK_ATTACHMENT_UNUSED;
    if (clear_attachment.aspectMask & VK_IMAGE_ASPECT_COLOR_BIT) {
        if (clear_attachment.colorAttachment < subpass.colorAttachmentCount) {
            attachment_index = subpass.pColorAttachments[clear_attachment.colorAttachment].attachment;
        }
    } else if (clear_attachment.aspectMask & kDepthStencilAspects) {
        if (subpass.pDepthStencilAttachment) {
            attachment_index = subpass.pDepthStencilAttachment->attachment;
        }
    }
    // This catches both out of bounds attachment index and VK_ATTACHMENT_UNUSED special value.
    if (attachment_index >= rp_state_->create_info.attachmentCount) {
        return nullptr;
    }
    return attachment_views_[attachment_index].GetViewState();
}

bool RenderPassAccessContext::ValidateNextSubpass(const SyncEnvironment& env, const ErrorReporter& reporter) const {
    bool skip = false;
    skip |= ValidateResolveOperations(env, reporter);
    skip |= ValidateStoreOperation(env, reporter);

    const auto next_subpass = current_subpass_ + 1;
    if (next_subpass >= rp_state_->create_info.subpassCount) {
        return skip;
    }
    const uint32_t next_subpass_view_mask = rp_state_->create_info.pSubpasses[next_subpass].viewMask;
    const auto& next_context = subpass_contexts_[next_subpass];
    skip |= ValidateLayoutTransitions(env, next_context, *rp_state_, render_pass_instance_id_, next_subpass, next_subpass_view_mask,
                                      attachment_views_, reporter);
    if (!skip) {
        // To avoid complex (and buggy) duplication of the affect of layout transitions on load operations, we'll record them
        // on a copy of the (empty) next context.
        // Note: The resource access map should be empty so hopefully this copy isn't too horrible from a perf POV.
        AccessContext temp_context(env.validator);
        temp_context.InitFrom(next_context);
        RecordLayoutTransitions(*rp_state_, next_subpass, attachment_views_, kInvalidTag, temp_context);
        skip |= ValidateLoadOperation(env, temp_context, *rp_state_, render_pass_instance_id_, next_subpass, next_subpass_view_mask,
                                      attachment_views_, reporter);
    }
    return skip;
}

bool RenderPassAccessContext::ValidateEndRenderPass(const SyncEnvironment& env, const ErrorReporter& reporter) const {
    bool skip = false;
    skip |= ValidateResolveOperations(env, reporter);
    skip |= ValidateStoreOperation(env, reporter);
    skip |= ValidateFinalSubpassLayoutTransitions(env, reporter);
    return skip;
}

AccessContext* RenderPassAccessContext::CreateStoreResolveProxy(QueueId queue_id) const {
    return CreateStoreResolveProxyContext(CurrentContext(), *rp_state_, render_pass_instance_id_, current_subpass_,
                                          rp_state_->create_info.pSubpasses[current_subpass_].viewMask, attachment_views_,
                                          queue_id);
}

bool RenderPassAccessContext::ValidateFinalSubpassLayoutTransitions(const SyncEnvironment& env,
                                                                    const ErrorReporter& reporter) const {
    bool skip = false;

    // As validation methods are const and precede the record/update phase, for any tranistions from the current (last)
    // subpass, we have to validate them against a copy of the current AccessContext, with resolve operations applied.
    // Note: we could be more efficient by tracking whether or not we actually *have* any changes (e.g. attachment resolve)
    // to apply and only copy then, if this proves a hot spot.
    std::unique_ptr<AccessContext> proxy_for_current;

    const AccessContext* context = nullptr;

    // Validate the "finalLayout" transitions to external
    // Get them from where there we're hidding in the extra entry.
    const auto& final_transitions = rp_state_->subpass_transitions.back();
    for (const auto& transition : final_transitions) {
        SyncBarrier merged_barrier;
        const auto& view_gen = attachment_views_[transition.attachment];
        if (transition.src_subpass != VK_SUBPASS_EXTERNAL) {
            const SubpassBarrier& subpass_barrier = subpass_contexts_[transition.src_subpass].GetDstExternalSubpassBarrier();
            merged_barrier = SyncBarrier(subpass_barrier.barriers);
            if (transition.src_subpass != current_subpass_) {
                context = subpass_barrier.src_subpass_context;
            } else {
                if (!proxy_for_current) {
                    // We haven't recorded resolve ofor the current_subpass, so we need to copy current and update it *as if*
                    proxy_for_current.reset(CreateStoreResolveProxy(env.queue_id));
                }
                context = proxy_for_current.get();
            }
        } else {
            context = external_context_;
            // NOTE: Unused attachments still transition from initialLayout to finalLayout, but no
            // subpass uses them, so there is no external subpass dependency barrier to merge.
        }

        // Use the merged barrier for the hazard check (safe since it just considers the src (first) scope.
        auto hazard = context->DetectImageBarrierHazard(view_gen, merged_barrier, AccessContext::DetectOptions::kDetectPrevious,
                                                        env.queue_id);
        if (hazard.IsHazard()) {
            const SyncValidator& validator = env.validator;
            const LogObjectList objlist = BaseObjectList(env, reporter, rp_state_->Handle());

            std::ostringstream ss;
            ss << "on attachment " << transition.attachment << " (";
            ss << validator.FormatHandle(view_gen.GetViewState()->Handle());
            ss << ", " << validator.FormatHandle(GetImage(*view_gen.GetViewState())->Handle());
            ss << ", oldLayout " << string_VkImageLayout(transition.old_layout);
            ss << ", newLayout " << string_VkImageLayout(transition.new_layout);
            ss << ")";
            const std::string resource_description = ss.str();

            if (hazard.PriorTag() == kInvalidTag) {  // Hazard vs. store/resolve
                const std::string error = validator.error_messages_.RenderPassFinalLayoutTransitionVsStoreOrResolveError(
                    env, hazard, reporter, resource_description, rp_state_->Handle(), transition.old_layout, transition.new_layout,
                    transition.src_subpass);
                skip |= reporter.ReportHazard(hazard, view_gen.GetViewState()->Handle(), objlist, reporter.loc, error);
            } else {
                const std::string error = validator.error_messages_.RenderPassFinalLayoutTransitionError(
                    env, hazard, reporter, resource_description, rp_state_->Handle(), transition.old_layout, transition.new_layout);
                skip |= reporter.ReportHazard(hazard, view_gen.GetViewState()->Handle(), objlist, reporter.loc, error);
            }
        }
    }
    return skip;
}

void RenderPassAccessContext::RecordLayoutTransitions(const ResourceUsageTag tag) {
    RecordLayoutTransitions(*rp_state_, current_subpass_, attachment_views_, tag, CurrentContext());
}

void RenderPassAccessContext::RecordLoadOperations(const ResourceUsageTag tag, QueueId queue_id) {
    const auto* attachment_ci = rp_state_->create_info.pAttachments;
    auto& subpass_context = CurrentContext();
    const uint32_t view_mask = rp_state_->create_info.pSubpasses[current_subpass_].viewMask;

    for (uint32_t i = 0; i < rp_state_->create_info.attachmentCount; i++) {
        if (auto filtered_view_mask = FilterViewMask(view_mask, current_subpass_, rp_state_->attachment_first_subpass[i])) {
            const AttachmentViewGen& view_gen = attachment_views_[i];

            const VkAttachmentDescription2& ci = *attachment_ci[i].ptr();
            const bool has_depth = vkuFormatHasDepth(ci.format);
            const bool has_stencil = vkuFormatHasStencil(ci.format);
            const bool is_color = !(has_depth || has_stencil);

            if (is_color) {
                const SyncAccessIndex load_op_access = ColorLoadUsage(ci.loadOp);
                if (load_op_access != SYNC_ACCESS_INDEX_NONE) {
                    const AttachmentAccess attachment_access =
                        GetAttachmentAccess(AttachmentOrdering::kColorAttachment, AttachmentAccessType::LoadOp);
                    subpass_context.UpdateAttachmentAccessState(view_gen, view_gen.GetLoadGen(VK_IMAGE_ASPECT_COLOR_BIT, ci.loadOp),
                                                                load_op_access, attachment_access, ResourceUsageTagEx{tag},
                                                                *filtered_view_mask, queue_id);
                }
            } else {
                // TODO: Update depth/stencil aspects separately only if separateDepthStencilAttachmentAccess is defined,
                // otherwise both should be updated.
                const AttachmentAccess attachment_access =
                    GetAttachmentAccess(AttachmentOrdering::kDepthStencilAttachment, AttachmentAccessType::LoadOp);
                if (has_depth) {
                    const SyncAccessIndex load_op = DepthStencilLoadUsage(ci.loadOp);
                    if (load_op != SYNC_ACCESS_INDEX_NONE) {
                        subpass_context.UpdateAttachmentAccessState(
                            view_gen, view_gen.GetLoadGen(VK_IMAGE_ASPECT_DEPTH_BIT, ci.loadOp), load_op, attachment_access,
                            ResourceUsageTagEx{tag}, *filtered_view_mask, queue_id);
                    }
                }
                if (has_stencil) {
                    const SyncAccessIndex load_op = DepthStencilLoadUsage(ci.stencilLoadOp);
                    if (load_op != SYNC_ACCESS_INDEX_NONE) {
                        subpass_context.UpdateAttachmentAccessState(
                            view_gen, view_gen.GetLoadGen(VK_IMAGE_ASPECT_STENCIL_BIT, ci.stencilLoadOp), load_op,
                            attachment_access, ResourceUsageTagEx{tag}, *filtered_view_mask, queue_id);
                    }
                }
            }
        }
    }
}

static std::vector<bool> GetAttachmentFeedbacks(const vvl::RenderPass& rp_state) {
    std::vector<bool> feedback_enabled(rp_state.create_info.attachmentCount, false);
    auto check_feedback = [&](const auto& ref) {
        if (ref.attachment == VK_ATTACHMENT_UNUSED) {
            return;
        }
        const auto* stencil = vku::FindStructInPNextChain<VkAttachmentReferenceStencilLayout>(ref.pNext);
        if (ref.layout == VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT ||
            (stencil && stencil->stencilLayout == VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT)) {
            feedback_enabled[ref.attachment] = true;
        }
    };
    for (uint32_t i = 0; i < rp_state.create_info.subpassCount; i++) {
        const auto& subpass = rp_state.create_info.pSubpasses[i];
        for (uint32_t j = 0; j < subpass.inputAttachmentCount; j++) {
            check_feedback(subpass.pInputAttachments[j]);
        }
        for (uint32_t j = 0; j < subpass.colorAttachmentCount; j++) {
            check_feedback(subpass.pColorAttachments[j]);
            if (subpass.pResolveAttachments) {
                check_feedback(subpass.pResolveAttachments[j]);
            }
        }
        if (subpass.pDepthStencilAttachment) {
            check_feedback(*subpass.pDepthStencilAttachment);
        }
        const auto* resolve = vku::FindStructInPNextChain<VkSubpassDescriptionDepthStencilResolve>(subpass.pNext);
        if (resolve && resolve->pDepthStencilResolveAttachment) {
            check_feedback(*resolve->pDepthStencilResolveAttachment);
        }
    }
    return feedback_enabled;
}

AttachmentViewGenVector RenderPassAccessContext::CreateAttachmentViewGen(
    const vvl::RenderPass& rp_state, const VkRect2D& render_area,
    vvl::span<const std::shared_ptr<const vvl::ImageView>> attachment_views) {
    AttachmentViewGenVector view_gens;
    VkExtent3D extent = CastTo3D(render_area.extent);
    VkOffset3D offset = CastTo3D(render_area.offset);

    const std::vector<bool> feedback_enabled = GetAttachmentFeedbacks(rp_state);

    view_gens.reserve(attachment_views.size());
    for (uint32_t i = 0; i < attachment_views.size(); i++) {
        const auto& attachment = rp_state.create_info.pAttachments[i];
        VkImageAspectFlags use_full_extent_aspects = 0;
        VkImageAspectFlags try_full_extent_aspects = 0;

        // a) Draws can use the whole subresource after writing loads (LOAD_OP_CLEAR/DONT_CARE).
        // b) After LOAD_OP_LOAD, draws can use the whole subresource only if a store follows
        //    and AccessContext reports no hazard for that access
        if (!feedback_enabled[i]) {
            if (LoadOpWrites(attachment.loadOp)) {
                use_full_extent_aspects |= VK_IMAGE_ASPECT_COLOR_BIT | VK_IMAGE_ASPECT_DEPTH_BIT;
            }
            if (LoadOpWrites(attachment.stencilLoadOp)) {
                use_full_extent_aspects |= VK_IMAGE_ASPECT_STENCIL_BIT;
            }
            if (attachment.loadOp == VK_ATTACHMENT_LOAD_OP_LOAD && attachment.storeOp != VK_ATTACHMENT_STORE_OP_NONE) {
                try_full_extent_aspects |= VK_IMAGE_ASPECT_COLOR_BIT | VK_IMAGE_ASPECT_DEPTH_BIT;
            }
            if (attachment.stencilLoadOp == VK_ATTACHMENT_LOAD_OP_LOAD &&
                attachment.stencilStoreOp != VK_ATTACHMENT_STORE_OP_NONE) {
                try_full_extent_aspects |= VK_IMAGE_ASPECT_STENCIL_BIT;
            }
        }
        view_gens.emplace_back(*attachment_views[i], offset, extent, feedback_enabled[i], use_full_extent_aspects,
                               try_full_extent_aspects);
    }
    return view_gens;
}

RenderPassAccessContext::RenderPassAccessContext(const vvl::RenderPass& rp_state, const VkRect2D& render_area,
                                                 VkQueueFlags queue_flags,
                                                 vvl::span<const std::shared_ptr<const vvl::ImageView>> attachment_views,
                                                 const AccessContext& external_context, uint32_t render_pass_instance_id,
                                                 QueueId queue_id)
    : rp_state_(&rp_state),
      render_area_(render_area),
      attachment_views_(CreateAttachmentViewGen(rp_state, render_area, attachment_views)),
      external_context_(&external_context),
      subpass_contexts_(InitSubpassContexts(queue_flags, rp_state, external_context, queue_id)),
      render_pass_instance_id_(render_pass_instance_id),
      current_subpass_(0) {}

void RenderPassAccessContext::RecordBeginRenderPass(const ResourceUsageTag transition_tag, const ResourceUsageTag load_op_tag,
                                                    QueueId queue_id) {
    AccessContext& current_context = CurrentContext();
    current_context.SetStartTag(transition_tag);

    RecordLayoutTransitions(transition_tag);
    RecordLoadOperations(load_op_tag, queue_id);
}

bool RenderPassAccessContext::AdvanceSubpass() {
    if (current_subpass_ + 1 >= rp_state_->create_info.subpassCount) {
        return false;
    }
    current_subpass_++;
    return true;
}

void RenderPassAccessContext::RecordNextSubpass(ResourceUsageTag resolve_tag, const ResourceUsageTag store_tag,
                                                const ResourceUsageTag transition_tag, const ResourceUsageTag load_tag,
                                                QueueId queue_id) {
    // AdvanceSubpass must already be called
    assert(current_subpass_ > 0);

    // The resolve and store are logically part of the previous subpass
    const uint32_t prev_subpass = current_subpass_ - 1;
    const uint32_t view_mask = rp_state_->create_info.pSubpasses[prev_subpass].viewMask;
    UpdateAttachmentResolveAccess(*rp_state_, attachment_views_, render_pass_instance_id_, prev_subpass, view_mask, resolve_tag,
                                  subpass_contexts_[prev_subpass], queue_id);
    UpdateAttachmentStoreAccess(*rp_state_, attachment_views_, render_pass_instance_id_, prev_subpass, view_mask, store_tag,
                                subpass_contexts_[prev_subpass], queue_id);

    // Layout transition and load are from the current subpass
    AccessContext& current_context = CurrentContext();
    current_context.SetStartTag(transition_tag);
    RecordLayoutTransitions(transition_tag);
    RecordLoadOperations(load_tag, queue_id);
}

static bool ExternalDependenciesMissFinalTransition(const vvl::RenderPass& render_pass, uint32_t attachment,
                                                    uint32_t last_subpass) {
    // Skip the hint when dependency coverage is uncertain
    if (render_pass.create_info.pAttachments[attachment].flags & VK_ATTACHMENT_DESCRIPTION_MAY_ALIAS_BIT) {
        return false;
    }
    bool found_external = false;
    for (uint32_t i = 0; i < render_pass.create_info.dependencyCount; ++i) {
        const auto& dependency = render_pass.create_info.pDependencies[i];
        if (dependency.dstSubpass == VK_SUBPASS_EXTERNAL) {
            if (dependency.srcSubpass <= last_subpass) {
                return false;
            }
            // Skip the hint when dependency coverage is uncertain
            if (dependency.srcSubpass >= render_pass.create_info.subpassCount ||
                render_pass.create_info.pSubpasses[dependency.srcSubpass].pNext) {
                return false;
            }
            found_external = true;
        }
    }
    // Returns true for a proven miss. False includes uncertain cases
    return found_external;
}

void RenderPassAccessContext::RecordEndRenderPass(AccessContext& external_context, const ResourceUsageTag store_tag,
                                                  const ResourceUsageTag transition_tag, QueueId queue_id) {
    const uint32_t view_mask = rp_state_->create_info.pSubpasses[current_subpass_].viewMask;

    // Add the resolve and store accesses
    UpdateAttachmentResolveAccess(*rp_state_, attachment_views_, render_pass_instance_id_, current_subpass_, view_mask, store_tag,
                                  CurrentContext(), queue_id);
    UpdateAttachmentStoreAccess(*rp_state_, attachment_views_, render_pass_instance_id_, current_subpass_, view_mask, store_tag,
                                CurrentContext(), queue_id);

    // Export the accesses from the renderpass...
    external_context.ResolveChildContexts(GetSubpassContexts());

    // Add the "finalLayout" transitions to external
    // Get them from where there we're hidding in the extra entry.
    // Not that since *final* always comes from *one* subpass per view, we don't have to accumulate the barriers
    // TODO Aliasing we may need to reconsider barrier accumulation... though I don't know that it would be valid for aliasing
    //      that had mulitple final layout transistions from mulitple final subpasses.
    const auto& final_transitions = rp_state_->subpass_transitions.back();
    for (const auto& transition : final_transitions) {
        const AttachmentViewGen& view_gen = attachment_views_[transition.attachment];
        ImageRangeGen range_gen = view_gen.GetRangeGen(AttachmentViewGen::Gen::kViewSubresource);

        ImageRangeGen markup_range_gen = range_gen;  // second copy, preserve range_gen to use later
        ApplyMarkupFunctor markup_action(true);
        external_context.UpdateMemoryAccessState(markup_action, markup_range_gen);

        PendingBarriers pending_barriers;
        if (transition.src_subpass != VK_SUBPASS_EXTERNAL) {
            const SubpassBarrier& dst_external_barrier = subpass_contexts_[transition.src_subpass].GetDstExternalSubpassBarrier();
            assert(&subpass_contexts_[transition.src_subpass] == dst_external_barrier.src_subpass_context);
            for (const auto& barrier : dst_external_barrier.barriers) {
                const BarrierScope barrier_scope(barrier, queue_id);
                CollectBarriersFunctor collect_barriers(external_context, barrier_scope, barrier, true, vvl::kNoIndex32,
                                                        pending_barriers);
                external_context.UpdateMemoryAccessState(collect_barriers, range_gen);
            }
        } else {
            // Unused attachments still transition from initialLayout to finalLayout, but no subpass
            // uses them, so record the transition without applying a subpass dependency barrier.
            const SyncBarrier empty_barrier;
            CollectBarriersFunctor collect_barriers(external_context, BarrierScope(empty_barrier, queue_id), empty_barrier, true,
                                                    vvl::kNoIndex32, pending_barriers);
            external_context.UpdateMemoryAccessState(collect_barriers, range_gen);
        }
        SyncFlags flags = 0;
        if (transition.src_subpass != VK_SUBPASS_EXTERNAL &&
            ExternalDependenciesMissFinalTransition(*rp_state_, transition.attachment, transition.src_subpass)) {
            flags |= SyncFlag::kExternalDependenciesMissFinalTransition;
        }
        pending_barriers.Apply(transition_tag, flags);
    }
}

AccessContext& RenderPassAccessContext::CurrentContext() {
    assert(current_subpass_ < rp_state_->create_info.subpassCount);
    return subpass_contexts_[current_subpass_];
}

const AccessContext& RenderPassAccessContext::CurrentContext() const {
    assert(current_subpass_ < rp_state_->create_info.subpassCount);
    return subpass_contexts_[current_subpass_];
}

vvl::span<const AccessContext> RenderPassAccessContext::GetSubpassContexts() const {
    return vvl::make_span<const AccessContext>(subpass_contexts_.get(), rp_state_->create_info.subpassCount);
}

vvl::span<AccessContext> RenderPassAccessContext::GetSubpassContexts() {
    return vvl::make_span<AccessContext>(subpass_contexts_.get(), rp_state_->create_info.subpassCount);
}

AttachmentAccess RenderPassAccessContext::GetAttachmentAccess(AttachmentOrdering ordering, AttachmentAccessType type) const {
    AttachmentAccess attachment_access;
    attachment_access.type = type;
    attachment_access.ordering = ordering;
    attachment_access.render_pass_instance_id = render_pass_instance_id_;
    attachment_access.subpass = current_subpass_;
    return attachment_access;
}

}  // namespace syncval
