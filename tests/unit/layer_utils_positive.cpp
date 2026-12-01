
/*
 * Copyright (c) 2023-2026 Valve Corporation
 * Copyright (c) 2023-2026 LunarG, Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 */

#include "layer_validation_tests.h"
#include "utils/image_utils.h"
#include "utils/text_utils.h"

class PositiveLayerUtils : public VkLayerTest {};

// These test check utils in the layer without needing to create a full Vulkan instance

TEST_F(PositiveLayerUtils, GetMipLevelExtent) {
    TEST_DESCRIPTION("Test unlikely GetMipLevelExtent edge cases");

    const VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    VkExtent3D extent = {};

    // Return zero extent if mip level doesn't exist
    {
        extent = GetMipLevelExtent(0, {1, 1, 1}, format, 0, VK_IMAGE_ASPECT_COLOR_BIT, 1);
        ASSERT_TRUE(extent.width == 0);
        ASSERT_TRUE(extent.height == 0);
        ASSERT_TRUE(extent.depth == 0);

        extent = GetMipLevelExtent(1, {1, 1, 1}, format, 0, VK_IMAGE_ASPECT_COLOR_BIT, 1);
        ASSERT_TRUE(extent.width == 0);
        ASSERT_TRUE(extent.height == 0);
        ASSERT_TRUE(extent.depth == 0);
    }

    // Check that 0 based extent is respected
    {
        extent = GetMipLevelExtent(2, {0, 0, 0}, format, 0, VK_IMAGE_ASPECT_COLOR_BIT, 1);
        ASSERT_TRUE(extent.width == 0);
        ASSERT_TRUE(extent.height == 0);
        ASSERT_TRUE(extent.depth == 0);

        extent = GetMipLevelExtent(2, {16, 32, 0}, format, 0, VK_IMAGE_ASPECT_COLOR_BIT, 1);
        ASSERT_TRUE(extent.width == 8);
        ASSERT_TRUE(extent.height == 16);
        ASSERT_TRUE(extent.depth == 0);
    }

    // Corner sampled images
    {
        const VkImageCreateFlags2KHR flags = VK_IMAGE_CREATE_CORNER_SAMPLED_BIT_NV;
        extent = GetMipLevelExtent(2, {1, 1, 1}, format, flags, VK_IMAGE_ASPECT_COLOR_BIT, 1);
        // The minimum level size is 2x2x2 for 3D corner sampled images.
        ASSERT_TRUE(extent.width == 2);
        ASSERT_TRUE(extent.height == 2);
        ASSERT_TRUE(extent.depth == 2);

        extent = GetMipLevelExtent(2, {4, 8, 16}, format, flags, VK_IMAGE_ASPECT_COLOR_BIT, 1);
        ASSERT_TRUE(extent.width == 2);
        ASSERT_TRUE(extent.height == 4);
        ASSERT_TRUE(extent.depth == 8);

        extent = GetMipLevelExtent(3, {8, 16, 32}, format, flags, VK_IMAGE_ASPECT_COLOR_BIT, 2);
        ASSERT_TRUE(extent.width == 2);
        ASSERT_TRUE(extent.height == 4);
        ASSERT_TRUE(extent.depth == 8);

        // Mipmap extents round up
        extent = GetMipLevelExtent(2, {5, 5, 5}, format, flags, VK_IMAGE_ASPECT_COLOR_BIT, 1);
        ASSERT_TRUE(extent.width == 3);
        ASSERT_TRUE(extent.height == 3);
        ASSERT_TRUE(extent.depth == 3);
    }
}

TEST_F(PositiveLayerUtils, IsOnlyOneValidPlaneAspect) {
    const VkFormat two_plane_format = VK_FORMAT_G8_B8R8_2PLANE_422_UNORM;
    ASSERT_FALSE(IsOnlyOneValidPlaneAspect(two_plane_format, 0));
    ASSERT_FALSE(IsOnlyOneValidPlaneAspect(two_plane_format, VK_IMAGE_ASPECT_COLOR_BIT));
    ASSERT_TRUE(IsOnlyOneValidPlaneAspect(two_plane_format, VK_IMAGE_ASPECT_PLANE_0_BIT));
    ASSERT_FALSE(IsOnlyOneValidPlaneAspect(two_plane_format, VK_IMAGE_ASPECT_PLANE_0_BIT | VK_IMAGE_ASPECT_PLANE_1_BIT));
    ASSERT_FALSE(IsOnlyOneValidPlaneAspect(two_plane_format, VK_IMAGE_ASPECT_PLANE_0_BIT | VK_IMAGE_ASPECT_PLANE_2_BIT));
    ASSERT_FALSE(IsOnlyOneValidPlaneAspect(two_plane_format, VK_IMAGE_ASPECT_PLANE_2_BIT));
}

TEST_F(PositiveLayerUtils, IsValidPlaneAspect) {
    const VkFormat two_plane_format = VK_FORMAT_G8_B8R8_2PLANE_422_UNORM;
    ASSERT_FALSE(IsValidPlaneAspect(two_plane_format, 0));
    ASSERT_FALSE(IsValidPlaneAspect(two_plane_format, VK_IMAGE_ASPECT_COLOR_BIT));
    ASSERT_TRUE(IsValidPlaneAspect(two_plane_format, VK_IMAGE_ASPECT_PLANE_0_BIT));
    ASSERT_TRUE(IsValidPlaneAspect(two_plane_format, VK_IMAGE_ASPECT_PLANE_0_BIT | VK_IMAGE_ASPECT_PLANE_1_BIT));
    ASSERT_FALSE(IsValidPlaneAspect(two_plane_format, VK_IMAGE_ASPECT_PLANE_0_BIT | VK_IMAGE_ASPECT_PLANE_2_BIT));
    ASSERT_FALSE(IsValidPlaneAspect(two_plane_format, VK_IMAGE_ASPECT_PLANE_2_BIT));
}

TEST_F(PositiveLayerUtils, IsMultiplePlaneAspect) {
    ASSERT_FALSE(IsMultiplePlaneAspect(0));
    ASSERT_FALSE(IsMultiplePlaneAspect(VK_IMAGE_ASPECT_COLOR_BIT));
    ASSERT_FALSE(IsMultiplePlaneAspect(VK_IMAGE_ASPECT_PLANE_0_BIT));
    ASSERT_TRUE(IsMultiplePlaneAspect(VK_IMAGE_ASPECT_PLANE_0_BIT | VK_IMAGE_ASPECT_PLANE_1_BIT));
    ASSERT_TRUE(IsMultiplePlaneAspect(VK_IMAGE_ASPECT_PLANE_0_BIT | VK_IMAGE_ASPECT_PLANE_1_BIT | VK_IMAGE_ASPECT_PLANE_2_BIT));
    ASSERT_TRUE(IsMultiplePlaneAspect(VK_IMAGE_ASPECT_PLANE_0_BIT | VK_IMAGE_ASPECT_PLANE_2_BIT));
    ASSERT_FALSE(IsMultiplePlaneAspect(VK_IMAGE_ASPECT_PLANE_2_BIT));
}

TEST_F(PositiveLayerUtils, IsImageLayoutDepthOnly) {
    ASSERT_TRUE(IsImageLayoutDepthOnly(VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL));
    ASSERT_TRUE(IsImageLayoutDepthOnly(VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL));
    ASSERT_TRUE(IsImageLayoutDepthOnly(VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL));
    ASSERT_TRUE(IsImageLayoutDepthOnly(VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL));

    constexpr std::array all_layouts_but_depth_only{
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_PREINITIALIZED, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL,
        // VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        // VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_VIDEO_DECODE_DST_KHR,
        VK_IMAGE_LAYOUT_VIDEO_DECODE_SRC_KHR, VK_IMAGE_LAYOUT_VIDEO_DECODE_DPB_KHR, VK_IMAGE_LAYOUT_SHARED_PRESENT_KHR,
        VK_IMAGE_LAYOUT_FRAGMENT_DENSITY_MAP_OPTIMAL_EXT, VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR,
#ifdef VK_ENABLE_BETA_EXTENSIONS
        VK_IMAGE_LAYOUT_VIDEO_ENCODE_DST_KHR,
#endif
#ifdef VK_ENABLE_BETA_EXTENSIONS
        VK_IMAGE_LAYOUT_VIDEO_ENCODE_SRC_KHR,
#endif
#ifdef VK_ENABLE_BETA_EXTENSIONS
        VK_IMAGE_LAYOUT_VIDEO_ENCODE_DPB_KHR,
#endif
        VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADING_RATE_OPTIMAL_NV,
        // VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        // VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_MAX_ENUM};

    for (auto layout : all_layouts_but_depth_only) {
        ASSERT_FALSE(IsImageLayoutDepthOnly(layout));
    }
}

TEST_F(PositiveLayerUtils, IsImageLayoutStencilOnly) {
    ASSERT_TRUE(IsImageLayoutStencilOnly(VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL));
    ASSERT_TRUE(IsImageLayoutStencilOnly(VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL));
    ASSERT_TRUE(IsImageLayoutStencilOnly(VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL));
    ASSERT_TRUE(IsImageLayoutStencilOnly(VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL));

    constexpr std::array all_layouts_but_stencil_only{
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_PREINITIALIZED, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
        // VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL,
        // VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        VK_IMAGE_LAYOUT_VIDEO_DECODE_DST_KHR, VK_IMAGE_LAYOUT_VIDEO_DECODE_SRC_KHR, VK_IMAGE_LAYOUT_VIDEO_DECODE_DPB_KHR,
        VK_IMAGE_LAYOUT_SHARED_PRESENT_KHR, VK_IMAGE_LAYOUT_FRAGMENT_DENSITY_MAP_OPTIMAL_EXT,
        VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR,
#ifdef VK_ENABLE_BETA_EXTENSIONS
        VK_IMAGE_LAYOUT_VIDEO_ENCODE_DST_KHR,
#endif
#ifdef VK_ENABLE_BETA_EXTENSIONS
        VK_IMAGE_LAYOUT_VIDEO_ENCODE_SRC_KHR,
#endif
#ifdef VK_ENABLE_BETA_EXTENSIONS
        VK_IMAGE_LAYOUT_VIDEO_ENCODE_DPB_KHR,
#endif
        VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADING_RATE_OPTIMAL_NV,
        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
        // VK_IMAGE_LAYOUT_STENCIL_ATTACHMENT_OPTIMAL,
        // VK_IMAGE_LAYOUT_STENCIL_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_MAX_ENUM};

    for (auto layout : all_layouts_but_stencil_only) {
        ASSERT_FALSE(IsImageLayoutStencilOnly(layout));
    }
}

TEST_F(PositiveLayerUtils, StringMatchesPattern) {
    // No '*', must match the whole string exactly
    ASSERT_TRUE(text::DoesStringMatchesPattern("vertex_foo", "vertex_foo"));
    ASSERT_FALSE(text::DoesStringMatchesPattern("vertex_foo_bar", "vertex_foo"));
    ASSERT_FALSE(text::DoesStringMatchesPattern("my_vertex_foo", "vertex_foo"));
    ASSERT_FALSE(text::DoesStringMatchesPattern("", "vertex_foo"));
    ASSERT_TRUE(text::DoesStringMatchesPattern("", ""));
    ASSERT_TRUE(text::DoesStringMatchesPattern("a", ""));

    // '*' matches any sequence, including empty
    ASSERT_TRUE(text::DoesStringMatchesPattern("", "*"));
    ASSERT_TRUE(text::DoesStringMatchesPattern("anything", "*"));
    ASSERT_TRUE(text::DoesStringMatchesPattern("anything", "**"));
    ASSERT_TRUE(text::DoesStringMatchesPattern("fragment_", "fragment_*"));
    ASSERT_TRUE(text::DoesStringMatchesPattern("fragment_bar", "fragment_*"));
    ASSERT_FALSE(text::DoesStringMatchesPattern("fragment", "fragment_*"));
    ASSERT_TRUE(text::DoesStringMatchesPattern("oh_my_pipeline", "*_my_pipeline*"));
    ASSERT_TRUE(text::DoesStringMatchesPattern("oh_my_pipeline_2", "*_my_pipeline*"));
    ASSERT_FALSE(text::DoesStringMatchesPattern("my_pipeline", "*_my_pipeline*"));
    ASSERT_TRUE(text::DoesStringMatchesPattern("vertex_foo", "vert*_foo"));
    ASSERT_TRUE(text::DoesStringMatchesPattern("my_oh_my_ray_gen", "*ray*"));

    // Needs to backtrack: first "_foo" candidate is not the end of the string
    ASSERT_TRUE(text::DoesStringMatchesPattern("a_foo_foo", "*_foo"));
    ASSERT_TRUE(text::DoesStringMatchesPattern("aXbYbZc", "a*b*c"));
    ASSERT_FALSE(text::DoesStringMatchesPattern("aXbYbZ", "a*b*c"));

    // Characters that were special in regexes are now literal
    ASSERT_TRUE(text::DoesStringMatchesPattern("pass[0].main", "pass[0].main"));
    ASSERT_FALSE(text::DoesStringMatchesPattern("anything", ".*"));
}
