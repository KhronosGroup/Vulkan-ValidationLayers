/* Copyright (c) 2015-2026 The Khronos Group Inc.
 * Copyright (c) 2015-2026 Valve Corporation
 * Copyright (c) 2015-2026 LunarG, Inc.
 * Copyright (C) 2015-2026 Google Inc.
 * Copyright (c) 2025 Arm Limited.
 * Modifications Copyright (C) 2020-2022,2025-2026 Advanced Micro Devices, Inc. All rights reserved.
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

#include <assert.h>
#include <sstream>
#include <string>

#include <vulkan/utility/vk_format_utils.h>
#include <vulkan/vulkan_core.h>
#include "error_message/logging.h"
#include "generated/error_location_helper.h"
#include "generated/pnext_chain_extraction.h"
#include "core_validation.h"
#include "cc_buffer_address.h"
#include "state_tracker/image_state.h"
#include "state_tracker/tensor_state.h"
#include "state_tracker/buffer_state.h"
#include "state_tracker/ray_tracing_state.h"
#include "state_tracker/wsi_state.h"
#include "error_message/error_strings.h"
#include "utils/assert_utils.h"
#include "utils/image_utils.h"
#include "utils/math_utils.h"
#include "state_tracker/data_graph_pipeline_session_state.h"
#include "state_tracker/cmd_buffer_state.h"
#include "containers/container_utils.h"

// For given mem object, verify that it is not null or UNBOUND, if it is, report error. Return skip value.
bool CoreChecks::VerifyBoundMemoryIsValid(const vvl::DeviceMemory* memory_state, const LogObjectList& objlist,
                                          const VulkanTypedHandle& typed_handle, const Location& loc, const char* vuid) const {
    bool skip = false;
    if (!memory_state) {
        const char* type_name = string_VulkanObjectType(typed_handle.type);
        skip |=
            LogError(vuid, objlist, loc, "(%s) is used with no memory bound. Memory should be bound by calling vkBind%sMemory().",
                     FormatHandle(typed_handle).c_str(), type_name + 2);
    } else if (memory_state->Destroyed()) {
        skip |= LogError(vuid, objlist, loc, "(%s) is used, but the bound memory (%s) was freed.",
                         FormatHandle(typed_handle).c_str(), FormatHandle(memory_state->Handle()).c_str());
    }
    return skip;
}

bool CoreChecks::VerifyBoundMemoryIsDeviceVisible(const vvl::DeviceMemory* memory_state, const LogObjectList& objlist,
                                                  const VulkanTypedHandle& typed_handle, const Location& loc,
                                                  const char* vuid) const {
    bool result = false;
    if (memory_state) {
        if ((phys_dev_mem_props.memoryTypes[memory_state->allocate_info.memoryTypeIndex].propertyFlags &
             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) == 0) {
            result |= LogError(vuid, objlist, loc, "(%s) used with memory that is not device visible.",
                               FormatHandle(typed_handle).c_str());
        }
    }
    return result;
}

// Check to see if memory was ever bound to this image
bool CoreChecks::ValidateMemoryIsBoundToImage(const LogObjectList& objlist, const vvl::Image& image_state, const Location& loc,
                                              const char* vuid) const {
    bool result = false;
    if (image_state.Destroyed()) {
        // Can be reached through a still-valid VkImageView whose VkImage was destroyed
        // https://github.com/KhronosGroup/Vulkan-ValidationLayers/issues/10549
        result |= LogError(vuid, objlist, loc, "(%s) was destroyed.", FormatHandle(image_state).c_str());
        return result;
    }
    if (image_state.create_from_swapchain != VK_NULL_HANDLE) {
        if (!image_state.bind_swapchain) {
            result |= LogError(vuid, objlist, loc,
                               "(%s) is created by %s, and the image should be bound by calling vkBindImageMemory2() with "
                               "VkBindImageMemorySwapchainInfoKHR in the pNext chain.",
                               FormatHandle(image_state).c_str(), FormatHandle(image_state.create_from_swapchain).c_str());
        } else if (image_state.create_from_swapchain != image_state.bind_swapchain->VkHandle()) {
            result |=
                LogError(vuid, objlist, loc,
                         "(%s) is created by %s, but the image is bound by %s. The image should be created and bound by the same "
                         "swapchain",
                         FormatHandle(image_state).c_str(), FormatHandle(image_state.create_from_swapchain).c_str(),
                         FormatHandle(image_state.bind_swapchain->Handle()).c_str());
        } else if ((image_state.bind_swapchain->create_info.flags & VK_SWAPCHAIN_CREATE_DEFERRED_MEMORY_ALLOCATION_BIT_KHR) &&
                   image_state.swapchain_image_index < image_state.bind_swapchain->images.size() &&
                   !image_state.bind_swapchain->images[image_state.swapchain_image_index].ever_acquired) {
            result |= LogError(vuid, objlist, loc,
                               "(%s) is image index %" PRIu32
                               " of %s, which was created with VK_SWAPCHAIN_CREATE_DEFERRED_MEMORY_ALLOCATION_BIT_KHR, but that "
                               "index has not yet been returned by vkAcquireNextImageKHR or vkAcquireNextImage2KHR. The "
                               "implementation may defer allocating the memory of each swapchain image until its index is first "
                               "acquired, so the image is not guaranteed to be backed by memory yet.",
                               FormatHandle(image_state).c_str(), image_state.swapchain_image_index,
                               FormatHandle(image_state.bind_swapchain->Handle()).c_str());
        }
    } else if (image_state.IsExternalBuffer()) {
        // TODO look into how to properly check for a valid bound memory for an external AHB
    } else if (!image_state.sparse) {
        // No need to optimize this since the size will only be 3 at most
        const auto& memory_states = image_state.GetBoundMemoryStates();
        if (memory_states.empty()) {
            const char* metal_hint = "";
#ifdef VK_USE_PLATFORM_METAL_EXT
            if (vku::FindStructInPNextChain<VkImportMetalTextureInfoEXT>(image_state.GetPNext())) {
                metal_hint =
                    "\nHint: The image was created with VkImportMetalTextureInfoEXT, which the spec says is treated as bound to a "
                    "VkDeviceMemory, but this VU does not account for that. This is a spec issue "
                    "(https://github.com/KhronosGroup/Vulkan-Docs/issues/2843), not a validation layer bug. Use "
                    "VK_EXT_external_memory_metal instead, which imports the MTLTexture as a VkDeviceMemory that can be bound "
                    "with vkBindImageMemory().";
            }
#endif  // VK_USE_PLATFORM_METAL_EXT
            result |= LogError(vuid, objlist, loc,
                               "%s used with no memory bound. Memory should be bound by calling vkBindImageMemory().%s",
                               FormatHandle(image_state).c_str(), metal_hint);
        } else {
            for (const auto& state : memory_states) {
                result |= VerifyBoundMemoryIsValid(state.get(), objlist, image_state.Handle(), loc, vuid);
            }
        }
    }
    return result;
}

bool CoreChecks::ValidateMemoryIsBoundToTensor(const LogObjectList& objlist, const vvl::Tensor& tensor_state, const Location& loc,
                                               const char* vuid) const {
    bool result = false;
    const auto& memory_states = tensor_state.GetBoundMemoryStates();
    if (memory_states.empty()) {
        result |= LogError(vuid, objlist, loc, "has no memory bound. Memory should be bound by calling vkBindTensorMemory().");
    } else {
        for (const auto& state : memory_states) {
            result |= VerifyBoundMemoryIsValid(state.get(), objlist, tensor_state.Handle(), loc, vuid);
        }
        if (!tensor_state.sparse) {
            if (memory_states.size() > 1) {
                result |= LogError(vuid, objlist, loc, "is non-sparse and bound to %zu memory allocations.", memory_states.size());
            }
        }
    }
    return result;
}

bool CoreChecks::ValidateAccelStructsMemoryDoNotOverlap(const Location& function_loc, LogObjectList objlist,
                                                        const vvl::AccelerationStructureKHR& accel_struct_a, const Location& loc_a,
                                                        const vvl::AccelerationStructureKHR& accel_struct_b, const Location& loc_b,
                                                        const char* vuid) const {
    bool skip = false;

    const vvl::BufferAndOffset& buffer_a = accel_struct_a.GetFirstValidBuffer(*device_state);
    const vvl::BufferAndOffset& buffer_b = accel_struct_b.GetFirstValidBuffer(*device_state);
    if (!buffer_a || !buffer_b) {
        return skip;
    }
    const vvl::range<VkDeviceSize> range_a(buffer_a.offset, accel_struct_a.GetSize());
    const vvl::range<VkDeviceSize> range_b(buffer_b.offset, accel_struct_b.GetSize());

    if (const auto [memory, overlap_range] = buffer_a.state->GetResourceMemoryOverlap(range_a, buffer_b.state, range_b);
        memory != VK_NULL_HANDLE) {
        objlist.add(accel_struct_a.Handle(), buffer_a.state->Handle(), accel_struct_b.Handle(), buffer_b.state->Handle());

        const std::string loc_a_str = loc_a.Fields();
        const std::string loc_b_str = loc_b.Fields();
        skip |= LogError(vuid, objlist, function_loc,
                         "%s and %s memory overlap.\n"
                         "%s (%s) is backed by buffer (%s) on range %s.\n"
                         "%s (%s) is backed by buffer (%s) on range %s.\n"
                         "The overlapping range for memory (%s) is %s.",
                         loc_a_str.c_str(), loc_b_str.c_str(), loc_a_str.c_str(), FormatHandle(accel_struct_a.Handle()).c_str(),
                         FormatHandle(buffer_a.state->Handle()).c_str(), string_range_hex(range_a).c_str(), loc_b_str.c_str(),
                         FormatHandle(accel_struct_b.Handle()).c_str(), FormatHandle(buffer_b.state->Handle()).c_str(),
                         string_range_hex(range_b).c_str(), FormatHandle(memory).c_str(), string_range(overlap_range).c_str());
    }

    return skip;
}

// Check to see if host-visible memory was bound to this buffer
bool CoreChecks::ValidateAccelStructBufferMemoryIsHostVisible(const vvl::AccelerationStructureKHR& as, const Location& buffer_loc,
                                                              const char* vuid) const {
    bool skip = false;
    const auto as_buffer = as.GetFirstValidBuffer(*device_state);
    if (!as_buffer) {
        return skip;
    }
    skip |= ValidateMemoryIsBoundToBuffer(device, *as_buffer.state, buffer_loc, vuid);
    if (const auto memory_state = as_buffer.state->MemoryState()) {
        if ((phys_dev_mem_props.memoryTypes[memory_state->allocate_info.memoryTypeIndex].propertyFlags &
             VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) == 0) {
            const LogObjectList objlist(as.Handle(), as_buffer.state->Handle(), memory_state->Handle());
            skip |= LogError(vuid, objlist, buffer_loc, "has been created with a buffer whose bound memory is not host visible.");
        }
    }

    return skip;
}

bool CoreChecks::ValidateAccelStructBufferMemoryIsNotMultiInstance(const vvl::AccelerationStructureKHR& as,
                                                                   const Location& accel_struct_loc, const char* vuid) const {
    bool skip = false;
    const auto as_buffer = as.GetFirstValidBuffer(*device_state);
    if (!as_buffer) {
        return skip;
    }
    if (const vvl::DeviceMemory* memory_state = as_buffer.state->MemoryState()) {
        if (memory_state->multi_instance) {
            const LogObjectList objlist(as.Handle(), as_buffer.state->Handle(), memory_state->Handle());
            skip |= LogError(vuid, objlist, accel_struct_loc,
                             "has been created with a buffer bound to memory (%s) that was allocated with multiple instances.",
                             FormatHandle(memory_state->Handle()).c_str());
        }
    }
    return skip;
}

// Valid usage checks for a call to SetMemBinding().
// For NULL mem case, output warning
// Make sure given object is in global object map
//  IF a previous binding existed, output validation error
//  Otherwise, add reference from objectInfo to memoryInfo
//  Add reference off of objInfo
bool CoreChecks::ValidateSetMemBinding(const vvl::DeviceMemory& memory_state, const vvl::Bindable& mem_binding,
                                       const Location& loc) const {
    bool skip = false;

    const bool bind_2 = (loc.function != Func::vkBindBufferMemory) && (loc.function != Func::vkBindImageMemory);
    auto typed_handle = mem_binding.Handle();
    const bool is_buffer = typed_handle.type == kVulkanObjectTypeBuffer;
    const bool is_image = typed_handle.type == kVulkanObjectTypeImage;
    const bool is_tensor = typed_handle.type == kVulkanObjectTypeTensorARM;

    if (mem_binding.sparse) {
        const char* vuid = kVUIDUndefined;
        const char* handle_type = is_buffer ? "BUFFER" : is_image ? "IMAGE" : "TENSOR";
        if (is_buffer) {
            vuid = bind_2 ? "VUID-VkBindBufferMemoryInfo-buffer-01030" : "VUID-vkBindBufferMemory-buffer-01030";
        } else if (is_image) {
            vuid = bind_2 ? "VUID-VkBindImageMemoryInfo-image-01045" : "VUID-vkBindImageMemory-image-01045";
        } else {
            /* only buffer and image can be sparse */
            assert(false);
        }

        const LogObjectList objlist(memory_state.Handle(), typed_handle);
        skip |= LogError(vuid, objlist, loc,
                         "attempting to bind %s to %s which was created with sparse memory flags "
                         "(VK_%s_CREATE_SPARSE_*_BIT).",
                         FormatHandle(memory_state.Handle()).c_str(), FormatHandle(typed_handle).c_str(), handle_type);
    }

    const auto* prev_binding = mem_binding.MemoryState();
    if (prev_binding || mem_binding.indeterminate_state) {
        const char* vuid = kVUIDUndefined;
        if (is_buffer) {
            vuid = bind_2 ? "VUID-VkBindBufferMemoryInfo-buffer-07459" : "VUID-vkBindBufferMemory-buffer-07459";
        } else if (is_image) {
            vuid = bind_2 ? "VUID-VkBindImageMemoryInfo-image-07460" : "VUID-vkBindImageMemory-image-07460";
        } else if (is_tensor) {
            vuid = "VUID-VkBindTensorMemoryInfoARM-tensor-09712";
        }

        if (mem_binding.indeterminate_state) {
            Func bind_call = is_buffer  ? Func::vkBindBufferMemory2
                             : is_image ? Func::vkBindImageMemory2
                                        : Func::vkBindTensorMemoryARM;
            const char* handle_type = is_buffer ? "buffer" : is_image ? "image" : "tensor";
            const LogObjectList objlist(memory_state.Handle(), typed_handle);
            skip |= LogError(
                vuid, objlist, loc,
                "attempting to bind %s to %s which is in an indeterminate (possibly bound) state. A previous call to %s failed and "
                "we have to assume the %s was bound (but the best advice is to handle the case and recreate the %s).",
                FormatHandle(memory_state.Handle()).c_str(), FormatHandle(typed_handle).c_str(), String(bind_call), handle_type,
                handle_type);
        } else {
            const LogObjectList objlist(memory_state.Handle(), typed_handle, prev_binding->Handle());
            skip |= LogError(vuid, objlist, loc, "attempting to bind %s to %s which has already been bound to %s.",
                             FormatHandle(memory_state.Handle()).c_str(), FormatHandle(typed_handle).c_str(),
                             FormatHandle(prev_binding->Handle()).c_str());
        }
    }
    return skip;
}

bool CoreChecks::IgnoreAllocationSize(const VkMemoryAllocateInfo& allocate_info) const {
#ifdef VK_USE_PLATFORM_WIN32_KHR
    const VkExternalMemoryHandleTypeFlags ignored_allocation = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT |
                                                               VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_KMT_BIT |
                                                               VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT;
    const auto import_memory_win32 = vku::FindStructInPNextChain<VkImportMemoryWin32HandleInfoKHR>(allocate_info.pNext);
    if (import_memory_win32 && (import_memory_win32->handleType & ignored_allocation) != 0) {
        return true;
    }
#elif VK_USE_PLATFORM_METAL_EXT
    const VkExternalMemoryHandleTypeFlags ignored_allocation = VK_EXTERNAL_MEMORY_HANDLE_TYPE_MTLBUFFER_BIT_EXT |
                                                               VK_EXTERNAL_MEMORY_HANDLE_TYPE_MTLTEXTURE_BIT_EXT |
                                                               VK_EXTERNAL_MEMORY_HANDLE_TYPE_MTLHEAP_BIT_EXT;
    const auto import_memory_metal = vku::FindStructInPNextChain<VkImportMemoryMetalHandleInfoEXT>(allocate_info.pNext);
    if (import_memory_metal && (import_memory_metal->handleType & ignored_allocation) != 0) {
        return true;
    }
#endif  // VK_USE_PLATFORM_METAL_EXT
    // Handles 01874 cases
    const auto export_info = vku::FindStructInPNextChain<VkExportMemoryAllocateInfo>(allocate_info.pNext);
    if (export_info && (export_info->handleTypes & VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID)) {
        const auto dedicated_info = vku::FindStructInPNextChain<VkMemoryDedicatedAllocateInfo>(allocate_info.pNext);
        if (dedicated_info && dedicated_info->image) {
            return true;
        }
    }
    return false;
}

// fd and host pointer imports have their own VUID for this, not just the Win32 one
static const char* GetImportSupportVuid(const vvl::DeviceMemory& memory) {
#ifdef VK_USE_PLATFORM_WIN32_KHR
    if (vku::FindStructInPNextChain<VkImportMemoryWin32HandleInfoKHR>(memory.allocate_info.pNext)) {
        return "VUID-VkImportMemoryWin32HandleInfoKHR-handleType-09861";
    }
#endif
    if (vku::FindStructInPNextChain<VkImportMemoryFdInfoKHR>(memory.allocate_info.pNext)) {
        return "VUID-VkImportMemoryFdInfoKHR-handleType-09862";
    }
    if (vku::FindStructInPNextChain<VkImportMemoryHostPointerInfoEXT>(memory.allocate_info.pNext)) {
        return "VUID-VkImportMemoryHostPointerInfoEXT-handleType-01747";
    }
    return kVUIDUndefined;
}

bool CoreChecks::GetExternalMemoryPropertiesBuffer(const vvl::Buffer& buffer, VkExternalMemoryHandleTypeFlagBits handle_type,
                                                   VkExternalMemoryProperties& out_properties) const {
    VkPhysicalDeviceExternalBufferInfo info = vku::InitStructHelper();
    info.flags = buffer.GetFlags();
    // TODO - Add VkBufferUsageFlags2CreateInfo support
    info.usage = static_cast<VkBufferUsageFlags>(buffer.usage);
    info.handleType = handle_type;
    VkExternalBufferProperties properties = vku::InitStructHelper();
    DispatchGetPhysicalDeviceExternalBufferPropertiesHelper(api_version, physical_device, &info, &properties);
    out_properties = properties.externalMemoryProperties;
    return true;
}

bool CoreChecks::HasExternalMemoryImportSupport(const vvl::Buffer& buffer, VkExternalMemoryHandleTypeFlagBits handle_type) const {
    VkExternalMemoryProperties properties{};
    return GetExternalMemoryPropertiesBuffer(buffer, handle_type, properties) &&
           (properties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) != 0;
}

// Returns false if the image format query fails, in which case the handle type is not supported for the image at all
bool CoreChecks::GetExternalMemoryPropertiesImage(const vvl::Image& image, VkExternalMemoryHandleTypeFlagBits handle_type,
                                                  VkExternalMemoryProperties& out_properties) const {
    VkPhysicalDeviceExternalImageFormatInfo external_info = vku::InitStructHelper();
    external_info.handleType = handle_type;
    VkPhysicalDeviceImageFormatInfo2 info = image.GetImageFormatInfo2(&external_info);

    // TODO - Want to use vvl::PnextChainExtract, but would need to cleanup (and test) rest of how we add the other pNext here
    // Note - some pNext structs that can be found in VkImageCreateInfo::pNext are not allowed in VkPhysicalDeviceImageFormatInfo2
    VkImageFormatListCreateInfo format_list = vku::InitStructHelper();
    if (auto original_format_list = vku::FindStructInPNextChain<VkImageFormatListCreateInfo>(image.GetPNext())) {
        format_list.pViewFormats = original_format_list->pViewFormats;
        format_list.viewFormatCount = original_format_list->viewFormatCount;
        vvl::PnextChainAdd(&external_info, &format_list);
    }
    VkImageStencilUsageCreateInfo stencil_usage = vku::InitStructHelper();
    if (auto original_stencil_usage = vku::FindStructInPNextChain<VkImageStencilUsageCreateInfo>(image.GetPNext())) {
        stencil_usage.stencilUsage = original_stencil_usage->stencilUsage;
        vvl::PnextChainAdd(&external_info, &stencil_usage);
    }
    VkPhysicalDeviceImageViewImageFormatInfoEXT image_view_format = vku::InitStructHelper();
    if (auto original_image_view_format =
            vku::FindStructInPNextChain<VkPhysicalDeviceImageViewImageFormatInfoEXT>(image.GetPNext())) {
        image_view_format.imageViewType = original_image_view_format->imageViewType;
        vvl::PnextChainAdd(&external_info, &image_view_format);
    }

    VkExternalImageFormatProperties external_properties = vku::InitStructHelper();
    VkImageFormatProperties2 properties = vku::InitStructHelper(&external_properties);
    if (image.GetTiling() != VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT) {
        // Can't get into function with using external memory extensions which require GPDP2
        if (DispatchGetPhysicalDeviceImageFormatProperties2Helper(api_version, physical_device, &info, &properties) != VK_SUCCESS) {
            return false;
        }
    } else {
        VkPhysicalDeviceImageDrmFormatModifierInfoEXT drm_format_modifier = vku::InitStructHelper();
        drm_format_modifier.sharingMode = image.GetSharingMode();
        drm_format_modifier.queueFamilyIndexCount = image.GetQueueFamilyIndexCount();
        drm_format_modifier.pQueueFamilyIndices = image.GetQueueFamilyIndices();
        vvl::PnextChainScopedAdd scoped_add_drm_fmt_mod(&info, &drm_format_modifier);

        VkImageDrmFormatModifierPropertiesEXT drm_format_properties = vku::InitStructHelper();
        if (DispatchGetImageDrmFormatModifierPropertiesEXT(device, image.VkHandle(), &drm_format_properties) != VK_SUCCESS) {
            return false;
        }
        drm_format_modifier.drmFormatModifier = drm_format_properties.drmFormatModifier;
        if (DispatchGetPhysicalDeviceImageFormatProperties2Helper(api_version, physical_device, &info, &properties) != VK_SUCCESS) {
            return false;
        }
    }
    out_properties = external_properties.externalMemoryProperties;
    return true;
}

bool CoreChecks::HasExternalMemoryImportSupport(const vvl::Image& image, VkExternalMemoryHandleTypeFlagBits handle_type) const {
    VkExternalMemoryProperties properties{};
    return GetExternalMemoryPropertiesImage(image, handle_type, properties) &&
           (properties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) != 0;
}

bool CoreChecks::ValidateDedicatedAllocationExportBuffer(const vvl::Buffer& buffer, const VkMemoryAllocateInfo& allocate_info,
                                                         const Location allocate_info_loc) const {
    bool skip = false;
    const auto export_info = vku::FindStructInPNextChain<VkExportMemoryAllocateInfo>(allocate_info.pNext);
    if (!export_info || export_info->handleTypes == 0) {
        return skip;
    }

    const VkExternalMemoryHandleTypeFlags handle_types = export_info->handleTypes;
    const Location handle_types_loc = allocate_info_loc.pNext(Struct::VkExportMemoryAllocateInfo, Field::handleTypes);

    bool all_exportable = true;
    VkExternalMemoryHandleTypeFlags compatible_types = handle_types;
    IterateFlags<VkExternalMemoryHandleTypeFlagBits>(handle_types, [&](VkExternalMemoryHandleTypeFlagBits flag) {
        VkExternalMemoryProperties properties{};
        if (!GetExternalMemoryPropertiesBuffer(buffer, flag, properties) ||
            (properties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT) == 0) {
            all_exportable = false;
            skip |= LogError("VUID-VkMemoryAllocateInfo-pNext-12538", buffer.Handle(), handle_types_loc,
                             "(%s) includes %s, which is not reported as exportable for the dedicated %s.",
                             string_VkExternalMemoryHandleTypeFlags(handle_types).c_str(),
                             string_VkExternalMemoryHandleTypeFlagBits(flag), FormatHandle(buffer).c_str());
        } else {
            compatible_types &= properties.compatibleHandleTypes;
        }
    });

    // Compatibility only matters once every handle type can be exported
    if (all_exportable && compatible_types != handle_types) {
        skip |= LogError("VUID-VkMemoryAllocateInfo-pNext-12538", buffer.Handle(), handle_types_loc,
                         "(%s) are not all reported as compatible with each other for the dedicated %s (only %s are).",
                         string_VkExternalMemoryHandleTypeFlags(handle_types).c_str(), FormatHandle(buffer).c_str(),
                         string_VkExternalMemoryHandleTypeFlags(compatible_types).c_str());
    }
    return skip;
}

bool CoreChecks::ValidateDedicatedAllocationExportImage(const vvl::Image& image, const VkMemoryAllocateInfo& allocate_info,
                                                        const Location allocate_info_loc) const {
    bool skip = false;

    const auto export_info = vku::FindStructInPNextChain<VkExportMemoryAllocateInfo>(allocate_info.pNext);
    if (!export_info || export_info->handleTypes == 0) {
        return skip;
    }

    // An external Android format has no VkFormat to query export support with
    if (image.HasAHBFormat()) {
        return skip;
    }

    const VkExternalMemoryHandleTypeFlags handle_types = export_info->handleTypes;
    const Location handle_types_loc = allocate_info_loc.pNext(Struct::VkExportMemoryAllocateInfo, Field::handleTypes);

    bool all_exportable = true;
    VkExternalMemoryHandleTypeFlags compatible_types = handle_types;
    IterateFlags<VkExternalMemoryHandleTypeFlagBits>(handle_types, [&](VkExternalMemoryHandleTypeFlagBits flag) {
        VkExternalMemoryProperties properties{};
        if (!GetExternalMemoryPropertiesImage(image, flag, properties) ||
            (properties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT) == 0) {
            all_exportable = false;
            skip |= LogError("VUID-VkMemoryAllocateInfo-pNext-12539", image.Handle(), handle_types_loc,
                             "(%s) includes %s, which is not reported as exportable for the dedicated %s.",
                             string_VkExternalMemoryHandleTypeFlags(handle_types).c_str(),
                             string_VkExternalMemoryHandleTypeFlagBits(flag), FormatHandle(image).c_str());
        } else {
            compatible_types &= properties.compatibleHandleTypes;
        }
    });

    // Compatibility only matters once every handle type can be exported
    if (all_exportable && compatible_types != handle_types) {
        skip |= LogError("VUID-VkMemoryAllocateInfo-pNext-12539", image.Handle(), handle_types_loc,
                         "(%s) are not all reported as compatible with each other for the dedicated %s (only %s are).",
                         string_VkExternalMemoryHandleTypeFlags(handle_types).c_str(), FormatHandle(image).c_str(),
                         string_VkExternalMemoryHandleTypeFlags(compatible_types).c_str());
    }
    return skip;
}

bool CoreChecks::HasExternalMemoryImportSupport(const vvl::Tensor& tensor, VkExternalMemoryHandleTypeFlagBits handle_type) const {
    VkPhysicalDeviceExternalTensorInfoARM info = vku::InitStructHelper();
    info.flags = tensor.create_info.flags;
    info.handleType = handle_type;
    VkExternalTensorPropertiesARM properties = vku::InitStructHelper();
    dispatch_instance_->GetPhysicalDeviceExternalTensorPropertiesARM(physical_device, &info, &properties);
    return (properties.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) != 0;
}

bool CoreChecks::PreCallValidateAllocateMemory(VkDevice device, const VkMemoryAllocateInfo* pAllocateInfo,
                                               const VkAllocationCallbacks* pAllocator, VkDeviceMemory* pMemory,
                                               const ErrorObject& error_obj) const {
    bool skip = false;
    if (Count<vvl::DeviceMemory>() >= phys_dev_props.limits.maxMemoryAllocationCount) {
        skip |=
            LogError("VUID-vkAllocateMemory-maxMemoryAllocationCount-04101", device, error_obj.location,
                     "The number of currently valid memory objects (%zu) is not less than maxMemoryAllocationCount (%" PRIu32 ").",
                     Count<vvl::DeviceMemory>(), phys_dev_props.limits.maxMemoryAllocationCount);
    }

    const Location allocate_info_loc = error_obj.location.dot(Field::pAllocateInfo);
    if (IsExtEnabled(extensions.vk_khr_maintenance3) &&
        pAllocateInfo->allocationSize > phys_dev_props_core11.maxMemoryAllocationSize) {
        // Discussed in https://gitlab.khronos.org/vulkan/vulkan/-/issues/4119 and finalized in
        // https://gitlab.khronos.org/vulkan/vulkan/-/merge_requests/7073 This is a limit the Working Group feels should be alerted
        // to the user as if it was a VU. While some drivers should report VK_ERROR_OUT_OF_DEVICE_MEMORY, each platform has small
        // quirks to it and there is no way for us to test the drivers will return the correct VkError here.
        LogError("UNASSIGNED-vkAllocateMemory-maxMemoryAllocationSize", device, allocate_info_loc.dot(Field::allocationSize),
                 "(%" PRIu64 ") is larger than maxMemoryAllocationSize (%" PRIu64
                 "). While this might work locally on your machine, there are many external factors each platform has that is used "
                 "to determine this limit. You should receive VK_ERROR_OUT_OF_DEVICE_MEMORY from this call, but even if you do "
                 "not, it is highly advised from all hardware vendors to not ignore this limit.",
                 pAllocateInfo->allocationSize, phys_dev_props_core11.maxMemoryAllocationSize);
    }

    /* HasTileMemoryType requires that the index be valid */
    if (!enabled_features.tileMemoryHeap && pAllocateInfo->memoryTypeIndex < phys_dev_mem_props.memoryTypeCount &&
        HasTileMemoryType(pAllocateInfo->memoryTypeIndex)) {
        skip |= LogError("VUID-vkAllocateMemory-tileMemoryHeap-10976", device, allocate_info_loc.dot(Field::memoryTypeIndex),
                         "(%" PRIu32
                         ") identifies a memory type that corresponds to a VkMemoryHeap with the"
                         " VK_MEMORY_HEAP_TILE_MEMORY_BIT_QCOM property, but the tileMemory feature "
                         "is not enabled.",
                         pAllocateInfo->memoryTypeIndex);
    }

    if (IsExtEnabled(extensions.vk_android_external_memory_android_hardware_buffer)) {
        skip |= ValidateAllocateMemoryANDROID(*pAllocateInfo, allocate_info_loc);
    } else {
        if (!IgnoreAllocationSize(*pAllocateInfo) && 0 == pAllocateInfo->allocationSize) {
            skip |= LogError("VUID-VkMemoryAllocateInfo-allocationSize-07899", device, allocate_info_loc.dot(Field::allocationSize),
                             "is 0.");
        }
    }

    auto chained_flags_struct = vku::FindStructInPNextChain<VkMemoryAllocateFlagsInfo>(pAllocateInfo->pNext);
    const VkMemoryAllocateFlags memory_allocate_flags = chained_flags_struct ? chained_flags_struct->flags : 0;

    if (memory_allocate_flags & VK_MEMORY_ALLOCATE_DEVICE_MASK_BIT) {
        skip |= ValidateDeviceMaskToPhysicalDeviceCount(
            chained_flags_struct->deviceMask, device, allocate_info_loc.pNext(Struct::VkMemoryAllocateFlagsInfo, Field::deviceMask),
            "VUID-VkMemoryAllocateFlagsInfo-deviceMask-00675");
        skip |= ValidateDeviceMaskToZero(chained_flags_struct->deviceMask, device,
                                         allocate_info_loc.pNext(Struct::VkMemoryAllocateFlagsInfo, Field::deviceMask),
                                         "VUID-VkMemoryAllocateFlagsInfo-deviceMask-00676");
    }
    if (memory_allocate_flags & VK_MEMORY_ALLOCATE_ZERO_INITIALIZE_BIT_EXT) {
        const auto import_handle_type = vvl::GetImportHandleType(*pAllocateInfo);
        if (import_handle_type.has_value()) {
            skip |= LogError("VUID-VkMemoryAllocateFlagsInfo-flags-10760", device,
                             allocate_info_loc.pNext(Struct::VkMemoryAllocateFlagsInfo, Field::flags),
                             "contains VK_MEMORY_ALLOCATE_ZERO_INITIALIZE_BIT_EXT, but also trying to import memory from %s.",
                             string_VkExternalMemoryHandleTypeFlagBits(*import_handle_type));
        }
    }

    if (pAllocateInfo->memoryTypeIndex >= phys_dev_mem_props.memoryTypeCount) {
        skip |= LogError("VUID-vkAllocateMemory-pAllocateInfo-01714", device, allocate_info_loc.dot(Field::memoryTypeIndex),
                         "(%" PRIu32 ") is not a valid index. Device only advertises %" PRIu32 " memory types.",
                         pAllocateInfo->memoryTypeIndex, phys_dev_mem_props.memoryTypeCount);
    } else {
        const VkMemoryType memory_type = phys_dev_mem_props.memoryTypes[pAllocateInfo->memoryTypeIndex];
        if (!IgnoreAllocationSize(*pAllocateInfo) &&
            pAllocateInfo->allocationSize > phys_dev_mem_props.memoryHeaps[memory_type.heapIndex].size) {
            skip |= LogError("VUID-vkAllocateMemory-pAllocateInfo-01713", device, allocate_info_loc.dot(Field::allocationSize),
                             "is %" PRIu64 " bytes from heap %" PRIu32 ", but the size of that heap is only %" PRIu64 " bytes.",
                             pAllocateInfo->allocationSize, memory_type.heapIndex,
                             phys_dev_mem_props.memoryHeaps[memory_type.heapIndex].size);
        }

        if (!enabled_features.deviceCoherentMemory &&
            ((memory_type.propertyFlags & VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD) != 0)) {
            skip |= LogError(
                "VUID-vkAllocateMemory-deviceCoherentMemory-02790", device, allocate_info_loc.dot(Field::memoryTypeIndex),
                "(%" PRIu32
                ") includes the VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD memory property, but the deviceCoherentMemory feature "
                "is not enabled.",
                pAllocateInfo->memoryTypeIndex);
        }

        if (memory_type.propertyFlags & VK_MEMORY_PROPERTY_PROTECTED_BIT) {
            if (!enabled_features.protectedMemory) {
                skip |= LogError("VUID-VkMemoryAllocateInfo-memoryTypeIndex-01872", device,
                                 allocate_info_loc.dot(Field::memoryTypeIndex),
                                 "(%" PRIu32
                                 ") includes the VK_MEMORY_PROPERTY_PROTECTED_BIT memory property, but the protectedMemory feature "
                                 "is not enabled.",
                                 pAllocateInfo->memoryTypeIndex);
            }

            if (memory_allocate_flags & VK_MEMORY_ALLOCATE_ZERO_INITIALIZE_BIT_EXT) {
                skip |= LogError("VUID-VkMemoryAllocateFlagsInfo-flags-10761", device,
                                 allocate_info_loc.pNext(Struct::VkMemoryAllocateFlagsInfo, Field::flags),
                                 "contains VK_MEMORY_ALLOCATE_ZERO_INITIALIZE_BIT_EXT, but this memory type contains "
                                 "VK_MEMORY_PROPERTY_PROTECTED_BIT and you can't zero initialize protected memory.");
            }
        }
    }

    bool imported_ahb_buffer = false;
    bool imported_qnx_buffer = false;
#if defined(VK_USE_PLATFORM_ANDROID_KHR)
    //  "memory is not an imported Android Hardware Buffer" refers to VkImportAndroidHardwareBufferInfoANDROID with a non-NULL
    //  buffer value. Memory imported has another VUID to check size and allocationSize match up
    if (auto imported_ahb_info = vku::FindStructInPNextChain<VkImportAndroidHardwareBufferInfoANDROID>(pAllocateInfo->pNext);
        imported_ahb_info != nullptr) {
        imported_ahb_buffer = imported_ahb_info->buffer != nullptr;
    }
#endif  // VK_USE_PLATFORM_ANDROID_KHR
#if defined(VK_USE_PLATFORM_SCREEN_QNX)
    //  "memory is not an imported QNX Screen Buffer" refers to VkImportScreenBufferInfoQNX with a non-NULL
    //  buffer value. Memory imported has another VUID to check size and allocationSize match up
    if (auto imported_buffer_info = vku::FindStructInPNextChain<VkImportScreenBufferInfoQNX>(pAllocateInfo->pNext);
        imported_buffer_info != nullptr) {
        imported_qnx_buffer = imported_buffer_info->buffer != nullptr;
    }
#endif  // VK_USE_PLATFORM_SCREEN_QNX
    const bool is_external_memory = imported_ahb_buffer || imported_qnx_buffer;

    VkBuffer dedicated_buffer = VK_NULL_HANDLE;
    VkImage dedicated_image = VK_NULL_HANDLE;
    auto dedicated_allocate_info = vku::FindStructInPNextChain<VkMemoryDedicatedAllocateInfo>(pAllocateInfo->pNext);
    if (dedicated_allocate_info) {
        dedicated_buffer = dedicated_allocate_info->buffer;
        dedicated_image = dedicated_allocate_info->image;
        if ((dedicated_buffer != VK_NULL_HANDLE) && (dedicated_image != VK_NULL_HANDLE)) {
            skip |= LogError("VUID-VkMemoryDedicatedAllocateInfo-image-01432", device, allocate_info_loc,
                             "pNext<VkMemoryDedicatedAllocateInfo> buffer (%s) or image (%s) has to be VK_NULL_HANDLE.",
                             FormatHandle(dedicated_buffer).c_str(), FormatHandle(dedicated_image).c_str());
        } else if (dedicated_image != VK_NULL_HANDLE) {
            // Dedicated VkImage
            const LogObjectList objlist(device, dedicated_image);
            const Location image_loc = allocate_info_loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::image);
            auto image_state = Get<vvl::Image>(dedicated_image);
            ASSERT_AND_RETURN_SKIP(image_state);
            if (image_state->disjoint == true) {
                skip |= LogError("VUID-VkMemoryDedicatedAllocateInfo-image-01797", objlist, image_loc,
                                 "(%s) was created with VK_IMAGE_CREATE_DISJOINT_BIT.", FormatHandle(dedicated_image).c_str());
            } else {
                if (!IgnoreAllocationSize(*pAllocateInfo) && !is_external_memory &&
                    (pAllocateInfo->allocationSize < image_state->requirements[0].size)) {
                    skip |= LogError(
                        "VUID-VkMemoryDedicatedAllocateInfo-image-02964", objlist, allocate_info_loc.dot(Field::allocationSize),
                        "(%" PRIu64 ") needs to be greater than or equal to %s (%s) VkMemoryRequirements::size (%" PRIu64 ").",
                        pAllocateInfo->allocationSize, image_loc.Fields().c_str(), FormatHandle(dedicated_image).c_str(),
                        image_state->requirements[0].size);
                }
                if ((image_state->create_flags & VK_IMAGE_CREATE_SPARSE_BINDING_BIT) != 0) {
                    skip |= LogError("VUID-VkMemoryDedicatedAllocateInfo-image-01434", objlist, image_loc,
                                     "(%s): was created with VK_IMAGE_CREATE_SPARSE_BINDING_BIT.",
                                     FormatHandle(dedicated_image).c_str());
                }
            }
            skip |= ValidateDedicatedAllocationExportImage(*image_state, *pAllocateInfo, allocate_info_loc);
        } else if (dedicated_buffer != VK_NULL_HANDLE) {
            // Dedicated VkBuffer
            const LogObjectList objlist(device, dedicated_buffer);
            const Location buffer_loc = allocate_info_loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::buffer);
            if (auto buffer_state = Get<vvl::Buffer>(dedicated_buffer)) {
                if (!IgnoreAllocationSize(*pAllocateInfo) && !is_external_memory &&
                    (pAllocateInfo->allocationSize < buffer_state->requirements.size)) {
                    skip |= LogError(
                        "VUID-VkMemoryDedicatedAllocateInfo-buffer-02965", objlist, allocate_info_loc.dot(Field::allocationSize),
                        "(%" PRIu64 ") needs to be greater than or equal to %s (%s) VkMemoryRequirements::size (%" PRIu64 ").",
                        pAllocateInfo->allocationSize, buffer_loc.Fields().c_str(), FormatHandle(dedicated_buffer).c_str(),
                        buffer_state->requirements.size);
                }
                if ((buffer_state->GetFlags() & VK_BUFFER_CREATE_SPARSE_BINDING_BIT) != 0) {
                    skip |= LogError("VUID-VkMemoryDedicatedAllocateInfo-buffer-01436", objlist, buffer_loc,
                                     "(%s) was created with VK_BUFFER_CREATE_SPARSE_BINDING_BIT.",
                                     FormatHandle(dedicated_buffer).c_str());
                }
                skip |= ValidateDedicatedAllocationExportBuffer(*buffer_state, *pAllocateInfo, allocate_info_loc);
            }
        }
    }

    const auto dedicated_allocate_info_tensor =
        vku::FindStructInPNextChain<VkMemoryDedicatedAllocateInfoTensorARM>(pAllocateInfo->pNext);
    if (dedicated_allocate_info_tensor) {
        const VkTensorARM dedicated_tensor = dedicated_allocate_info_tensor->tensor;
        const auto tensor_state = Get<vvl::Tensor>(dedicated_tensor);
        ASSERT_AND_RETURN_SKIP(tensor_state);
        auto mem_reqs = tensor_state->MemReqs()->memoryRequirements;
        if (!IgnoreAllocationSize(*pAllocateInfo) && (pAllocateInfo->allocationSize != mem_reqs.size)) {
            const Location tensor_loc = allocate_info_loc.pNext(Struct::VkMemoryDedicatedAllocateInfoTensorARM, Field::tensor);
            const LogObjectList objlist(device, dedicated_tensor);
            skip |= LogError("VUID-VkMemoryDedicatedAllocateInfoTensorARM-allocationSize-09710", objlist,
                             allocate_info_loc.dot(Field::allocationSize),
                             "(%" PRIu64 ") needs to be equal to %s (%s) VkMemoryRequirements::size (%" PRIu64 ").",
                             pAllocateInfo->allocationSize, tensor_loc.Fields().c_str(), FormatHandle(dedicated_tensor).c_str(),
                             mem_reqs.size);
        }
    }

    if (const auto import_memory_fd_info = vku::FindStructInPNextChain<VkImportMemoryFdInfoKHR>(pAllocateInfo->pNext)) {
        if (import_memory_fd_info->handleType == VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT &&
            pAllocateInfo->memoryTypeIndex < phys_dev_mem_props.memoryTypeCount) {
            const uint32_t heap_index = phys_dev_mem_props.memoryTypes[pAllocateInfo->memoryTypeIndex].heapIndex;
            const VkMemoryHeap& memory_heap = phys_dev_mem_props.memoryHeaps[heap_index];
            if (vvl::IsMultiInstance(*pAllocateInfo, memory_heap, device_state->physical_device_count)) {
                const char* reason =
                    chained_flags_struct && (chained_flags_struct->flags & VK_MEMORY_ALLOCATE_DEVICE_MASK_BIT)
                        ? "VkMemoryAllocateFlagsInfo::deviceMask has more than one bit set"
                        : "the heap has VK_MEMORY_HEAP_MULTI_INSTANCE_BIT and the logical device has more than one physical device";
                skip |=
                    LogError("VUID-VkMemoryAllocateInfo-None-12523", device,
                             allocate_info_loc.pNext(Struct::VkImportMemoryFdInfoKHR, Field::handleType),
                             "is VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, but more than one instance of the memory will be "
                             "allocated (%s). (memoryTypeIndex %" PRIu32 " is from heap %" PRIu32
                             " [flags = %s] and the logical device was created with %" PRIu32 " physical devices).",
                             reason, pAllocateInfo->memoryTypeIndex, heap_index,
                             string_VkMemoryHeapFlags(memory_heap.flags).c_str(), device_state->physical_device_count);
            }
        }
        if (import_memory_fd_info->handleType == VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT) {
            // There is no reasonable way to query all variations of Image/Buffer creation to see what is supported, but if the
            // import has dedicated Image/Buffer, we can at least validate that it has import support
            // https://gitlab.khronos.org/vulkan/vulkan/-/issues/3667
            // Non-dedicated imports and other handle types (like DMA_BUF) are only caught at bind time, with the VUID of the import
            // struct used. Strictly these VUIDs only need import support by any one resource type, so that is best effort.
            if (dedicated_image != VK_NULL_HANDLE) {
                auto dedicated_image_state = Get<vvl::Image>(dedicated_image);
                if (dedicated_image_state &&
                    !HasExternalMemoryImportSupport(*dedicated_image_state, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT)) {
                    skip |= LogError("VUID-VkImportMemoryFdInfoKHR-handleType-09862", dedicated_image,
                                     allocate_info_loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::image),
                                     "is %s but vkGetPhysicalDeviceImageFormatProperties2 shows no support for "
                                     "VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT.",
                                     FormatHandle(dedicated_image).c_str());
                }
            }
            if (dedicated_buffer != VK_NULL_HANDLE) {
                auto dedicated_buffer_state = Get<vvl::Buffer>(dedicated_buffer);
                if (dedicated_buffer_state &&
                    !HasExternalMemoryImportSupport(*dedicated_buffer_state, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT)) {
                    skip |= LogError("VUID-VkImportMemoryFdInfoKHR-handleType-09862", dedicated_buffer,
                                     allocate_info_loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::buffer),
                                     "is %s but vkGetPhysicalDeviceExternalBufferProperties shows no support for "
                                     "VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT.",
                                     FormatHandle(dedicated_buffer).c_str());
                }
            }
        }
    }

#ifdef VK_USE_PLATFORM_WIN32_KHR
    if (const auto import_memory_win32_info = vku::FindStructInPNextChain<VkImportMemoryWin32HandleInfoKHR>(pAllocateInfo->pNext)) {
        if (const auto payload_info = device_state->GetOpaqueInfoFromWin32Handle(import_memory_win32_info->handle)) {
            if (IsValueIn(import_memory_win32_info->handleType,
                          {VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_KMT_BIT})) {
                const Location import_loc = allocate_info_loc.pNext(Struct::VkImportMemoryWin32HandleInfoKHR, Field::handle);
                static_assert(sizeof(HANDLE) == sizeof(uintptr_t));  // to use PRIxPTR for HANDLE formatting
                if (pAllocateInfo->allocationSize != payload_info->allocation_size) {
                    skip |= LogError("VUID-VkMemoryAllocateInfo-allocationSize-01743", device,
                                     allocate_info_loc.dot(Field::allocationSize),
                                     "(%" PRIu64 ") does not match %s (0x%" PRIxPTR ") of type %s allocationSize (%" PRIu64 ").",
                                     pAllocateInfo->allocationSize, import_loc.Fields().c_str(),
                                     reinterpret_cast<std::uintptr_t>(import_memory_win32_info->handle),
                                     string_VkExternalMemoryHandleTypeFlagBits(import_memory_win32_info->handleType),
                                     payload_info->allocation_size);
                }
                if (pAllocateInfo->memoryTypeIndex != payload_info->memory_type_index) {
                    skip |= LogError("VUID-VkMemoryAllocateInfo-allocationSize-01743", device,
                                     allocate_info_loc.dot(Field::memoryTypeIndex),
                                     "(%" PRIu32 ") does not match %s (0x%" PRIxPTR ") of type %s memoryTypeIndex (%" PRIu32 ").",
                                     pAllocateInfo->memoryTypeIndex, import_loc.Fields().c_str(),
                                     reinterpret_cast<std::uintptr_t>(import_memory_win32_info->handle),
                                     string_VkExternalMemoryHandleTypeFlagBits(import_memory_win32_info->handleType),
                                     payload_info->memory_type_index);
                }
            }
            const Location import_loc = allocate_info_loc.pNext(Struct::VkImportMemoryWin32HandleInfoKHR, Field::handle);
            if (dedicated_image != VK_NULL_HANDLE) {
                if (IsValueIn(
                        import_memory_win32_info->handleType,
                        {VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_KMT_BIT,
                         VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT, VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_KMT_BIT,
                         VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_HEAP_BIT, VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT})) {
                    if (payload_info->dedicated_image == VK_NULL_HANDLE) {
                        skip |= LogError("VUID-VkMemoryDedicatedAllocateInfo-image-01876", dedicated_image,
                                         allocate_info_loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::image),
                                         "is %s but %s (0x%" PRIxPTR ") was not created with a dedicated image.",
                                         FormatHandle(dedicated_image).c_str(), import_loc.Fields().c_str(),
                                         reinterpret_cast<std::uintptr_t>(import_memory_win32_info->handle));
                    } else {
                        auto dedicated_image_state = Get<vvl::Image>(dedicated_image);
                        auto payload_image_state = Get<vvl::Image>(payload_info->dedicated_image);
                        if (!dedicated_image_state || !payload_image_state ||
                            !dedicated_image_state->CompareCreateInfo(*payload_image_state)) {
                            // TODO - Print out info about image creation info
                            const LogObjectList objlist(payload_info->dedicated_image, dedicated_image);
                            skip |= LogError("VUID-VkMemoryDedicatedAllocateInfo-image-01876", objlist,
                                             allocate_info_loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::image),
                                             "is %s but %s (0x%" PRIxPTR ") was created with a dedicated image %s.",
                                             FormatHandle(dedicated_image).c_str(), import_loc.Fields().c_str(),
                                             reinterpret_cast<std::uintptr_t>(import_memory_win32_info->handle),
                                             FormatHandle(payload_info->dedicated_image).c_str());
                        }
                    }
                }
            }
            if (dedicated_buffer != VK_NULL_HANDLE) {
                if (IsValueIn(
                        import_memory_win32_info->handleType,
                        {VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT, VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_KMT_BIT,
                         VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT, VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_KMT_BIT,
                         VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_HEAP_BIT, VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT})) {
                    if (payload_info->dedicated_buffer == VK_NULL_HANDLE) {
                        skip |=
                            LogError("VUID-VkMemoryDedicatedAllocateInfo-buffer-01877", dedicated_buffer,
                                     allocate_info_loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::buffer),
                                     "is %s but %s (0x%" PRIxPTR ") was not created with a dedicated buffer with handleType %s.",
                                     FormatHandle(dedicated_buffer).c_str(), import_loc.Fields().c_str(),
                                     reinterpret_cast<std::uintptr_t>(import_memory_win32_info->handle),
                                     string_VkExternalMemoryHandleTypeFlagBits(import_memory_win32_info->handleType));

                    } else {
                        auto dedicated_buffer_state = Get<vvl::Buffer>(dedicated_buffer);
                        auto payload_buffer_state = Get<vvl::Buffer>(payload_info->dedicated_buffer);
                        if (!dedicated_buffer_state || !payload_buffer_state ||
                            !dedicated_buffer_state->CompareCreateInfo(*payload_buffer_state)) {
                            // TODO - Print out info about buffer creation info
                            const LogObjectList objlist(payload_info->dedicated_buffer, dedicated_buffer);
                            skip |=
                                LogError("VUID-VkMemoryDedicatedAllocateInfo-buffer-01877", objlist,
                                         allocate_info_loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::buffer),
                                         "is %s but %s (0x%" PRIxPTR ") was created with a dedicated buffer %s with handleType %s.",
                                         FormatHandle(dedicated_buffer).c_str(), import_loc.Fields().c_str(),
                                         reinterpret_cast<std::uintptr_t>(import_memory_win32_info->handle),
                                         FormatHandle(payload_info->dedicated_buffer).c_str(),
                                         string_VkExternalMemoryHandleTypeFlagBits(import_memory_win32_info->handleType));
                        }
                    }
                }
            }
        } else {  // Handle created by non-Vulkan API (as opposite to using vkGetMemoryWin32HandleKHR)
            constexpr VkExternalMemoryHandleTypeFlags nt_handles_outside_vulkan_api =
                VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT | VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_HEAP_BIT |
                VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT;
            constexpr VkExternalMemoryHandleTypeFlags global_share_handles_outside_vulkan_api =
                VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_KMT_BIT;

            if ((import_memory_win32_info->handleType &
                 (nt_handles_outside_vulkan_api | global_share_handles_outside_vulkan_api)) != 0 &&
                import_memory_win32_info->handle != nullptr) {
                VkMemoryWin32HandlePropertiesKHR handle_properties = vku::InitStructHelper();
                const VkResult result = DispatchGetMemoryWin32HandlePropertiesKHR(
                    device, import_memory_win32_info->handleType, import_memory_win32_info->handle, &handle_properties);
                if (result == VK_SUCCESS && ((1 << pAllocateInfo->memoryTypeIndex) & handle_properties.memoryTypeBits) == 0) {
                    skip |= LogError(
                        "VUID-VkMemoryAllocateInfo-memoryTypeIndex-00645", device, allocate_info_loc.dot(Field::memoryTypeIndex),
                        "is %" PRIu32 " but VkMemoryWin32HandlePropertiesKHR::memoryTypeBits is 0x%" PRIx32 " with handleType %s.",
                        pAllocateInfo->memoryTypeIndex, handle_properties.memoryTypeBits,
                        string_VkExternalMemoryHandleTypeFlagBits(import_memory_win32_info->handleType));
                }
            }
        }
    }
#endif

#ifdef VK_USE_PLATFORM_METAL_EXT
    if (IsExtEnabled(extensions.vk_ext_external_memory_metal)) {
        skip |= ValidateAllocateMemoryMetal(*pAllocateInfo, dedicated_allocate_info, allocate_info_loc);
    }
#endif  // VK_USE_PLATFORM_METAL_EXT

    return skip;
}

bool CoreChecks::PreCallValidateFreeMemory(VkDevice device, VkDeviceMemory memory, const VkAllocationCallbacks* pAllocator,
                                           const ErrorObject& error_obj) const {
    bool skip = false;
    if (auto mem_info = Get<vvl::DeviceMemory>(memory)) {
        skip |= ValidateObjectNotInUse(mem_info.get(), error_obj.location, "VUID-vkFreeMemory-memory-00677");
    }
    return skip;
}

bool CoreChecks::ValidateInsertMemoryRange(const VulkanTypedHandle& typed_handle, const vvl::DeviceMemory& mem_info,
                                           VkDeviceSize memoryOffset, const Location& loc) const {
    bool skip = false;

    if (!IgnoreAllocationSize(mem_info.allocate_info) && memoryOffset >= mem_info.allocate_info.allocationSize) {
        const char* vuid = nullptr;
        if (typed_handle.type == kVulkanObjectTypeBuffer) {
            vuid = loc.function == Func::vkBindBufferMemory ? "VUID-vkBindBufferMemory-memoryOffset-01031"
                                                            : "VUID-VkBindBufferMemoryInfo-memoryOffset-01031";
        } else if (typed_handle.type == kVulkanObjectTypeImage) {
            vuid = loc.function == Func::vkBindImageMemory ? "VUID-vkBindImageMemory-memoryOffset-01046"
                                                           : "VUID-VkBindImageMemoryInfo-memoryOffset-01046";
        } else if (typed_handle.type == kVulkanObjectTypeTensorARM) {
            vuid = "VUID-VkBindTensorMemoryInfoARM-memoryOffset-09713";
        } else if (typed_handle.type == kVulkanObjectTypeDataGraphPipelineSessionARM) {
            vuid = "VUID-VkBindDataGraphPipelineSessionMemoryInfoARM-memoryOffset-09787";
        } else {
            assert(false);  // Unsupported object type
        }

        LogObjectList objlist(mem_info.Handle(), typed_handle);
        skip |= LogError(vuid, objlist, loc,
                         "attempting to bind %s to %s, but the memoryOffset (%" PRIu64
                         ") must be less than the memory allocation size (%" PRIu64 ").",
                         FormatHandle(mem_info.Handle()).c_str(), FormatHandle(typed_handle).c_str(), memoryOffset,
                         mem_info.allocate_info.allocationSize);
    }

    return skip;
}

bool CoreChecks::ValidateMemoryTypes(const vvl::DeviceMemory& mem_info, const uint32_t memory_type_bits,
                                     const Location& resource_loc, const char* vuid) const {
    bool skip = false;
    const uint32_t allocated_index = mem_info.allocate_info.memoryTypeIndex;

    if (((1 << allocated_index) & memory_type_bits) == 0) {
        std::ostringstream ss;

        // strip the verbose "VK_MEMORY_PROPERTY_" prefix
        auto strip_prefix = [](VkMemoryPropertyFlags flags) {
            std::string str = string_VkMemoryPropertyFlags(flags);
            std::string prefix = "VK_MEMORY_PROPERTY_";
            size_t pos = 0;
            while ((pos = str.find(prefix, pos)) != std::string::npos) {
                str.erase(pos, prefix.length());
            }
            return str.empty() ? "None" : str;
        };

        const VkMemoryPropertyFlags allocated_flags = phys_dev_mem_props.memoryTypes[allocated_index].propertyFlags;
        ss << "requires memoryTypeBits (0x" << std::hex << memory_type_bits << std::dec << ") but bound memory ("
           << FormatHandle(mem_info.Handle()) << ") was allocated with memoryTypeIndex (" << allocated_index
           << ").\nThe allocated memoryTypeIndex (" << allocated_index << ") provides: " << strip_prefix(allocated_flags) << "\n";

        if (memory_type_bits == 0) {
            ss << "There are currently no memoryTypeIndex that would have worked:\n";
            for (uint32_t i = 0; i < phys_dev_mem_props.memoryTypeCount; ++i) {
                ss << "    - Index " << i << " (" << strip_prefix(phys_dev_mem_props.memoryTypes[i].propertyFlags) << ")\n";
            }
        } else {
            bool print_note = false;
            ss << "The following are memoryTypeIndex that would have worked:\n";
            for (uint32_t i = 0; i < phys_dev_mem_props.memoryTypeCount; ++i) {
                if ((1 << i) & memory_type_bits) {
                    const VkMemoryAllocateFlags flags_i = phys_dev_mem_props.memoryTypes[i].propertyFlags;
                    ss << "    - Index " << i << " (" << strip_prefix(flags_i) << ")\n";
                    if (allocated_flags == flags_i) {
                        print_note = true;
                    }
                }
            }
            if (print_note) {
                ss << "Note: Memory types with identical propertyFlags are not interchangeable, drivers may internal hardware "
                      "restrictions between image tiling (linear vs optimal), resource type (buffer vs image), or specific format "
                      "support.\n";
            }
        }

        skip |= LogError(vuid, mem_info.Handle(), resource_loc, "%s", ss.str().c_str());
    }
    return skip;
}

bool CoreChecks::HasTileMemoryType(uint32_t memory_type_index) const {
    assert(memory_type_index < phys_dev_mem_props.memoryTypeCount);
    const uint32_t memory_heap_index = phys_dev_mem_props.memoryTypes[memory_type_index].heapIndex;
    return (phys_dev_mem_props.memoryHeaps[memory_heap_index].flags & VK_MEMORY_HEAP_TILE_MEMORY_BIT_QCOM);
}

bool CoreChecks::ValidateTileMemoryBindInfo(const VkTileMemoryBindInfoQCOM& tile_memory_bind_info, const Location& loc) const {
    bool skip = false;
    auto dev_mem = Get<vvl::DeviceMemory>(tile_memory_bind_info.memory);
    if (dev_mem && !HasTileMemoryType(dev_mem->allocate_info.memoryTypeIndex)) {
        skip |= LogError("VUID-VkTileMemoryBindInfoQCOM-memory-10726", tile_memory_bind_info.memory,
                         loc.dot(Field::pCreateInfo).dot(Field::memory),
                         "was allocated from a VkMemoryHeap without the VK_MEMORY_HEAP_TILE_MEMORY_BIT_QCOM property.");
    }

    return skip;
}

bool CoreChecks::ValidateBindBufferMemory(VkBuffer buffer, VkDeviceMemory memory, VkDeviceSize memoryOffset, const void* pNext,
                                          const Location& loc) const {
    bool skip = false;

    const auto& device_group_create_info = device_state->device_group_create_info;
    // Validate device group information
    if (const auto* bind_buffer_memory_device_group_info = vku::FindStructInPNextChain<VkBindBufferMemoryDeviceGroupInfo>(pNext)) {
        if (bind_buffer_memory_device_group_info->deviceIndexCount != 0 &&
            bind_buffer_memory_device_group_info->deviceIndexCount != device_group_create_info.physicalDeviceCount &&
            device_group_create_info.physicalDeviceCount > 0) {
            const LogObjectList objlist(buffer, memory);
            skip |= LogError("VUID-VkBindBufferMemoryDeviceGroupInfo-deviceIndexCount-01606", objlist,
                             loc.pNext(Struct::VkBindBufferMemoryDeviceGroupInfo, Field::deviceIndexCount),
                             "(%" PRIu32 ") is not the same as the number of physical devices in the logical device (%" PRIu32 ").",
                             bind_buffer_memory_device_group_info->deviceIndexCount, device_group_create_info.physicalDeviceCount);
        } else {
            for (uint32_t i = 0; i < bind_buffer_memory_device_group_info->deviceIndexCount; ++i) {
                if (bind_buffer_memory_device_group_info->pDeviceIndices[i] >= device_group_create_info.physicalDeviceCount) {
                    const LogObjectList objlist(buffer, memory);
                    skip |= LogError(
                        "VUID-VkBindBufferMemoryDeviceGroupInfo-pDeviceIndices-01607", objlist,
                        loc.pNext(Struct::VkBindBufferMemoryDeviceGroupInfo, Field::pDeviceIndices, i),
                        "(%" PRIu32 ") is larger than the number of physical devices in the logical device (%" PRIu32 ").",
                        bind_buffer_memory_device_group_info->pDeviceIndices[i], device_group_create_info.physicalDeviceCount);
                }
            }
        }
    }

    auto buffer_state = Get<vvl::Buffer>(buffer);
    ASSERT_AND_RETURN_SKIP(buffer_state);

    const bool bind_buffer_mem_2 = loc.function != Func::vkBindBufferMemory;

    if (auto mem_info = Get<vvl::DeviceMemory>(memory)) {
        const char* mem_type_vuid =
            bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-memory-01035" : "VUID-vkBindBufferMemory-memory-01035";

        if (!HasTileMemoryType(mem_info->allocate_info.memoryTypeIndex)) {
            skip |=
                ValidateMemoryTypes(*mem_info, buffer_state->requirements.memoryTypeBits, loc.dot(Field::buffer), mem_type_vuid);

            if (!IsIntegerMultipleOf(memoryOffset, buffer_state->requirements.alignment)) {
                const char* vuid =
                    bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-None-10739" : "VUID-vkBindBufferMemory-None-10739";
                const LogObjectList objlist(buffer, memory);
                skip |= LogError(vuid, objlist, loc.dot(Field::memoryOffset),
                                 "is %" PRIu64 ", but must be a multiple of the VkMemoryRequirements::alignment (%" PRIu64
                                 ")\nThe alignment is returned by calling vkGetBufferMemoryRequirements with %s.",
                                 memoryOffset, buffer_state->requirements.alignment, FormatHandle(buffer).c_str());
            }

            if (buffer_state->requirements.size > (mem_info->allocate_info.allocationSize - memoryOffset)) {
                const char* vuid =
                    bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-None-10741" : "VUID-vkBindBufferMemory-None-10741";
                const LogObjectList objlist(buffer, memory);
                std::ostringstream ss;
                const bool offset_mattered =
                    memoryOffset != 0 && buffer_state->requirements.size <= mem_info->allocate_info.allocationSize;
                ss << "Trying to bind the VkBuffer to the VkDeviceMemory but";
                if (offset_mattered) {
                    ss << " the memoryOffset applied is outside the range of the VkDeviceMemory.";
                } else {
                    ss << " the VkDeviceMemory is not large enough.";
                }
                ss << "\n"
                   << FormatHandle(buffer) << " called with vkGetBufferMemoryRequirements returns a VkMemoryRequirements::size of "
                   << buffer_state->requirements.size;
                ss << "\n"
                   << FormatHandle(memory) << " was created with an allocationSize of " << mem_info->allocate_info.allocationSize;
                if (offset_mattered) {
                    ss << ", but with memoryOffset (" << memoryOffset << ") the buffer still needs "
                       << buffer_state->requirements.size - (mem_info->allocate_info.allocationSize - memoryOffset)
                       << " bytes of memory.";
                }
                skip |= LogError(vuid, objlist, loc, "%s", ss.str().c_str());
            }
        } else {
            VkBufferMemoryRequirementsInfo2 buffer_memory_requirements_info_2 = vku::InitStructHelper();
            buffer_memory_requirements_info_2.buffer = buffer;
            VkTileMemoryRequirementsQCOM tile_memory_requirements = vku::InitStructHelper();
            VkMemoryRequirements2 memory_requirements = vku::InitStructHelper(&tile_memory_requirements);
            DispatchGetBufferMemoryRequirements2Helper(api_version, device, &buffer_memory_requirements_info_2,
                                                       &memory_requirements);

            skip |= ValidateMemoryTypes(*mem_info, memory_requirements.memoryRequirements.memoryTypeBits, loc.dot(Field::buffer),
                                        mem_type_vuid);

            if (!IsIntegerMultipleOf(memoryOffset, tile_memory_requirements.alignment)) {
                const char* vuid =
                    bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-memory-10740" : "VUID-vkBindBufferMemory-memory-10740";
                const LogObjectList objlist(buffer, memory);
                skip |= LogError(vuid, objlist, loc.dot(Field::memoryOffset),
                                 "is %" PRIu64 ", but must be a multiple of the VkTileMemoryRequirementsQCOM::alignment (%" PRIu64
                                 ")\nThe alignment is returned by calling vkGetBufferMemoryRequirements2 with %s.",
                                 memoryOffset, tile_memory_requirements.alignment, FormatHandle(buffer).c_str());
            }

            if (tile_memory_requirements.size > (mem_info->allocate_info.allocationSize - memoryOffset)) {
                const char* vuid =
                    bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-memory-10742" : "VUID-vkBindBufferMemory-memory-10742";
                const LogObjectList objlist(buffer, memory);
                skip |= LogError(vuid, objlist, loc,
                                 "allocationSize (%" PRIu64 ") minus memoryOffset (%" PRIu64 ") is %" PRIu64
                                 " but must be at least as large as VkTileMemoryRequirementsQCOM::size value %" PRIu64
                                 ", returned from a call to vkGetBufferMemoryRequirements2 with buffer.",
                                 mem_info->allocate_info.allocationSize, memoryOffset,
                                 mem_info->allocate_info.allocationSize - memoryOffset, tile_memory_requirements.size);
            }
        }

        // Track objects tied to memory
        skip |= ValidateSetMemBinding(*mem_info, *buffer_state, loc);

        // Validate VkExportMemoryAllocateInfo's VUs that can't be checked during vkAllocateMemory
        // because they require buffer information. Dedicated allocations were already checked there.
        if (mem_info->IsExport() && !mem_info->IsDedicatedBuffer()) {
            VkPhysicalDeviceExternalBufferInfo external_info = vku::InitStructHelper();
            external_info.flags = buffer_state->GetFlags();
            // TODO: for now, there is no VkBufferUsageFlags2 flag that exceeds 32-bit but should be revisited later
            external_info.usage = VkBufferUsageFlags(buffer_state->usage);
            VkExternalBufferProperties external_properties = vku::InitStructHelper();
            bool export_supported = true;

            auto validate_export_handle_types = [&](VkExternalMemoryHandleTypeFlagBits flag) {
                external_info.handleType = flag;
                DispatchGetPhysicalDeviceExternalBufferPropertiesHelper(api_version, physical_device, &external_info,
                                                                        &external_properties);
                const auto external_features = external_properties.externalMemoryProperties.externalMemoryFeatures;
                if ((external_features & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT) == 0) {
                    export_supported = false;
                    const LogObjectList objlist(buffer, memory);
                    skip |= LogError("VUID-VkExportMemoryAllocateInfo-handleTypes-09860", objlist, loc,
                                     "The VkDeviceMemory (%s) has VkExportMemoryAllocateInfo::handleTypes with the %s flag "
                                     "set, which does not support VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT with the buffer "
                                     "create flags (%s) and usage flags (%s).",
                                     FormatHandle(memory).c_str(), string_VkExternalMemoryHandleTypeFlagBits(flag),
                                     string_VkBufferCreateFlags(external_info.flags).c_str(),
                                     string_VkBufferUsageFlags(external_info.usage).c_str());
                }
                if ((external_features & VK_EXTERNAL_MEMORY_FEATURE_DEDICATED_ONLY_BIT) != 0) {
                    const LogObjectList objlist(buffer, memory);
                    skip |= LogError("VUID-VkMemoryAllocateInfo-pNext-00639", objlist, loc.dot(Field::memory),
                                     "(%s) has VkExportMemoryAllocateInfo::handleTypes with the %s flag "
                                     "set, which requires dedicated allocation for the buffer created with flags (%s) and "
                                     "usage flags (%s), but the memory is allocated without dedicated allocation support.",
                                     FormatHandle(memory).c_str(), string_VkExternalMemoryHandleTypeFlagBits(flag),
                                     string_VkBufferCreateFlags(external_info.flags).c_str(),
                                     string_VkBufferUsageFlags(external_info.usage).c_str());
                }
            };
            IterateFlags<VkExternalMemoryHandleTypeFlagBits>(mem_info->export_handle_types, validate_export_handle_types);

            // The types of external memory handles must be compatible
            const auto compatible_types = external_properties.externalMemoryProperties.compatibleHandleTypes;
            if (export_supported && (mem_info->export_handle_types & compatible_types) != mem_info->export_handle_types) {
                const LogObjectList objlist(buffer, memory);
                skip |= LogError("VUID-VkExportMemoryAllocateInfo-handleTypes-09860", objlist, loc.dot(Field::memory),
                                 "(%s) has VkExportMemoryAllocateInfo::handleTypes (%s) that are not "
                                 "reported as compatible by vkGetPhysicalDeviceExternalBufferProperties with the buffer create "
                                 "flags (%s) and usage flags (%s).",
                                 FormatHandle(memory).c_str(),
                                 string_VkExternalMemoryHandleTypeFlags(mem_info->export_handle_types).c_str(),
                                 string_VkBufferCreateFlags(external_info.flags).c_str(),
                                 string_VkBufferUsageFlags(external_info.usage).c_str());
            }
        }

        // Validate bound memory range information
        skip |= ValidateInsertMemoryRange(VulkanTypedHandle(buffer, kVulkanObjectTypeBuffer), *mem_info, memoryOffset, loc);

        // Validate dedicated allocation
        const VkBuffer dedicated_buffer = mem_info->GetDedicatedBuffer();
        if (dedicated_buffer != VK_NULL_HANDLE && ((dedicated_buffer != buffer) || (memoryOffset != 0))) {
            const char* vuid =
                bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-memory-01508" : "VUID-vkBindBufferMemory-memory-01508";
            const LogObjectList objlist(buffer, memory, dedicated_buffer);
            skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                             "(%s) is dedicated allocation, but VkMemoryDedicatedAllocateInfo::buffer %s must be equal "
                             "to %s and memoryOffset %" PRIu64 " must be zero.",
                             FormatHandle(memory).c_str(), FormatHandle(dedicated_buffer).c_str(), FormatHandle(buffer).c_str(),
                             memoryOffset);
        } else if (IsExtEnabled(extensions.vk_khr_dedicated_allocation)) {
            VkBufferMemoryRequirementsInfo2 buffer_memory_requirements_info_2 = vku::InitStructHelper();
            buffer_memory_requirements_info_2.buffer = buffer;
            VkMemoryDedicatedRequirements memory_dedicated_requirements = vku::InitStructHelper();
            VkMemoryRequirements2 memory_requirements = vku::InitStructHelper(&memory_dedicated_requirements);
            DispatchGetBufferMemoryRequirements2Helper(api_version, device, &buffer_memory_requirements_info_2,
                                                       &memory_requirements);

            if (memory_dedicated_requirements.requiresDedicatedAllocation) {
                const char* vuid =
                    bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-buffer-01444" : "VUID-vkBindBufferMemory-buffer-01444";
                if (dedicated_buffer == VK_NULL_HANDLE) {
                    const LogObjectList objlist(buffer, memory);
                    skip |= LogError(
                        vuid, objlist, loc.dot(Field::memory),
                        "was created without a VkMemoryDedicatedAllocateInfo in the pNext chain, but the buffer, if queried with "
                        "vkGetBufferMemoryRequirements2() reports VkMemoryDedicatedRequirements::requiresDedicatedAllocation is "
                        "VK_TRUE.\n%s",
                        PrintPNextChain(Struct::VkBindBufferMemoryInfo, pNext).c_str());
                } else if (dedicated_buffer != buffer) {
                    const LogObjectList objlist(buffer, memory, dedicated_buffer);
                    skip |=
                        LogError(vuid, objlist, loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::pNext).dot(Field::buffer),
                                 "is %s, but VkBindBufferMemoryInfo::buffer is %s.", FormatHandle(dedicated_buffer).c_str(),
                                 FormatHandle(buffer).c_str());
                }
            }
        }
        const VkImage dedicated_image = mem_info->GetDedicatedImage();
        if (dedicated_image != VK_NULL_HANDLE) {
            const LogObjectList objlist(buffer, memory);
            const char* vuid =
                bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-memory-10925" : "VUID-vkBindBufferMemory-memory-10925";
            skip |= LogError(vuid, objlist, loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::pNext).dot(Field::image),
                             "is %s (not VK_NULL_HANDLE), but VkBindBufferMemoryInfo::buffer is %s.",
                             FormatHandle(dedicated_image).c_str(), FormatHandle(buffer).c_str());
        }

        auto chained_flags_struct = vku::FindStructInPNextChain<VkMemoryAllocateFlagsInfo>(mem_info->allocate_info.pNext);
        if (enabled_features.bufferDeviceAddress && (buffer_state->usage & VK_BUFFER_USAGE_2_SHADER_DEVICE_ADDRESS_BIT) &&
            (!chained_flags_struct || !(chained_flags_struct->flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT))) {
            const LogObjectList objlist(buffer, memory);
            const char* vuid = bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-bufferDeviceAddress-03339"
                                                 : "VUID-vkBindBufferMemory-bufferDeviceAddress-03339";
            skip |= LogError(vuid, objlist, loc.dot(Field::buffer),
                             "was created with VK_BUFFER_USAGE_2_SHADER_DEVICE_ADDRESS_BIT, "
                             "but the memory was not allocated with VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT%s.",
                             chained_flags_struct ? "" : " (Need to add VkMemoryAllocateFlagsInfo to VkMemoryAllocateInfo::pNext)");
        }
        const VkMemoryAllocateFlags memory_allocate_flags = chained_flags_struct ? chained_flags_struct->flags : 0;
        if (buffer_state->GetFlags() & VK_BUFFER_CREATE_DESCRIPTOR_BUFFER_CAPTURE_REPLAY_BIT_EXT) {
            if (!(memory_allocate_flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT)) {
                const char* vuid = bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-descriptorBufferCaptureReplay-08112"
                                                     : "VUID-vkBindBufferMemory-descriptorBufferCaptureReplay-08112";
                const LogObjectList objlist(buffer, memory);
                skip |= LogError(vuid, objlist, loc.dot(Field::buffer),
                                 "was created with VK_BUFFER_CREATE_DESCRIPTOR_BUFFER_CAPTURE_REPLAY_BIT_EXT, "
                                 "but the bound memory was not allocated with VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT "
                                 "(VkMemoryAllocateFlags::flags were %s).",
                                 string_VkMemoryAllocateFlags(memory_allocate_flags).c_str());
            }

            if (!(memory_allocate_flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT)) {
                const char* vuid =
                    bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-buffer-09201" : "VUID-vkBindBufferMemory-buffer-09201";
                const LogObjectList objlist(buffer, memory);
                skip |= LogError(vuid, objlist, loc.dot(Field::buffer),
                                 "was created with VK_BUFFER_CREATE_DESCRIPTOR_BUFFER_CAPTURE_REPLAY_BIT_EXT, "
                                 "but the bound memory was not allocated with VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT "
                                 "(VkMemoryAllocateFlags::flags were %s).",
                                 string_VkMemoryAllocateFlags(memory_allocate_flags).c_str());
            }

            if (enabled_features.descriptorBufferCaptureReplay) {
                if (!(memory_allocate_flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT)) {
                    const char* vuid = bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-bufferDeviceAddressCaptureReplay-09200"
                                                         : "VUID-vkBindBufferMemory-bufferDeviceAddressCaptureReplay-09200";
                    const LogObjectList objlist(buffer, memory);
                    skip |= LogError(vuid, objlist, loc.dot(Field::buffer),
                                     "was created with VK_BUFFER_CREATE_DESCRIPTOR_BUFFER_CAPTURE_REPLAY_BIT_EXT, "
                                     "but the bound memory was not allocated with "
                                     "VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT (VkMemoryAllocateFlags::flags were %s).",
                                     string_VkMemoryAllocateFlags(memory_allocate_flags).c_str());
                }
            }
        }
        if ((buffer_state->usage & VK_BUFFER_USAGE_2_DESCRIPTOR_HEAP_BIT_EXT) != 0) {
            if (!(memory_allocate_flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT)) {
                const char* vuid =
                    bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-buffer-11408" : "VUID-vkBindBufferMemory-buffer-11408";
                const LogObjectList objlist(buffer, memory);
                skip |= LogError(vuid, objlist, loc.dot(Field::buffer),
                                 "was created with VK_BUFFER_USAGE_2_DESCRIPTOR_HEAP_BIT_EXT, "
                                 "but the bound memory was not allocated with VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT "
                                 "(VkMemoryAllocateFlags::flags were %s).",
                                 string_VkMemoryAllocateFlags(memory_allocate_flags).c_str());
            }
        }
        // Validate export memory handles. Check if the memory meets the buffer's external memory requirements
        if (mem_info->IsExport() && (mem_info->export_handle_types & buffer_state->external_memory_handle_types) == 0) {
            const char* vuid =
                bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-memory-02726" : "VUID-vkBindBufferMemory-memory-02726";
            const LogObjectList objlist(buffer, memory);
            skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                             "(%s) has an external handleType of %s which does not include at least one "
                             "handle from VkBuffer (%s) handleType %s.",
                             FormatHandle(memory).c_str(),
                             string_VkExternalMemoryHandleTypeFlags(mem_info->export_handle_types).c_str(),
                             FormatHandle(buffer).c_str(),
                             string_VkExternalMemoryHandleTypeFlags(buffer_state->external_memory_handle_types).c_str());
        }

        // Validate import memory handles
        if (mem_info->IsImportAHB()) {
            skip |= ValidateBufferImportedHandleANDROID(buffer_state->external_memory_handle_types, memory, buffer, loc);
        } else if (mem_info->IsImport()) {
            if ((mem_info->import_handle_type.value() & buffer_state->external_memory_handle_types) == 0) {
                const char* vuid =
                    bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-memory-02985" : "VUID-vkBindBufferMemory-memory-02985";
                const LogObjectList objlist(buffer, memory);
                skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                                 "(%s) was created with an import operation with handleType of %s which "
                                 "is not set in the VkBuffer (%s) VkExternalMemoryBufferCreateInfo::handleTypes (%s)",
                                 FormatHandle(memory).c_str(),
                                 string_VkExternalMemoryHandleTypeFlagBits(mem_info->import_handle_type.value()),
                                 FormatHandle(buffer).c_str(),
                                 string_VkExternalMemoryHandleTypeFlags(buffer_state->external_memory_handle_types).c_str());
            }
            // Check if buffer can be bound to memory imported from specific handle type
            if (!HasExternalMemoryImportSupport(*buffer_state, mem_info->import_handle_type.value())) {
                const LogObjectList objlist(buffer, memory);
                skip |= LogError(
                    GetImportSupportVuid(*mem_info), objlist, loc.dot(Field::memory),
                    "(%s) was imported from handleType %s but VkExternalBufferProperties does not report it as importable.",
                    FormatHandle(memory).c_str(), string_VkExternalMemoryHandleTypeFlagBits(mem_info->import_handle_type.value()));
            }
        }

        // Validate mix of protected buffer and memory
        if ((buffer_state->unprotected == false) && (mem_info->unprotected == true)) {
            const char* vuid = bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-None-01898" : "VUID-vkBindBufferMemory-None-01898";
            const LogObjectList objlist(buffer, memory);
            skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                             "(%s) was not created with protected memory but the VkBuffer (%s) was set "
                             "to use protected memory.",
                             FormatHandle(memory).c_str(), FormatHandle(buffer).c_str());
        } else if ((buffer_state->unprotected == true) && (mem_info->unprotected == false)) {
            const char* vuid = bind_buffer_mem_2 ? "VUID-VkBindBufferMemoryInfo-None-01899" : "VUID-vkBindBufferMemory-None-01899";
            const LogObjectList objlist(buffer, memory);
            skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                             "(%s) was created with protected memory but the VkBuffer (%s) was not set "
                             "to use protected memory.",
                             FormatHandle(memory).c_str(), FormatHandle(buffer).c_str());
        }
    }
    return skip;
}

bool CoreChecks::PreCallValidateBindBufferMemory(VkDevice device, VkBuffer buffer, VkDeviceMemory memory, VkDeviceSize memoryOffset,
                                                 const ErrorObject& error_obj) const {
    return ValidateBindBufferMemory(buffer, memory, memoryOffset, nullptr, error_obj.location);
}

bool CoreChecks::PreCallValidateBindBufferMemory2(VkDevice device, uint32_t bindInfoCount, const VkBindBufferMemoryInfo* pBindInfos,
                                                  const ErrorObject& error_obj) const {
    bool skip = false;
    for (uint32_t i = 0; i < bindInfoCount; i++) {
        const Location loc = error_obj.location.dot(Field::pBindInfos, i);
        skip |= ValidateBindBufferMemory(pBindInfos[i].buffer, pBindInfos[i].memory, pBindInfos[i].memoryOffset,
                                         pBindInfos[i].pNext, loc);
    }
    return skip;
}

bool CoreChecks::PreCallValidateBindBufferMemory2KHR(VkDevice device, uint32_t bindInfoCount,
                                                     const VkBindBufferMemoryInfo* pBindInfos, const ErrorObject& error_obj) const {
    return PreCallValidateBindBufferMemory2(device, bindInfoCount, pBindInfos, error_obj);
}

bool CoreChecks::PreCallValidateGetImageMemoryRequirements(VkDevice device, VkImage image,
                                                           VkMemoryRequirements* pMemoryRequirements,
                                                           const ErrorObject& error_obj) const {
    bool skip = false;
    const Location image_loc = error_obj.location.dot(Field::image);
    skip |= ValidateGetImageMemoryRequirementsANDROID(image, image_loc);

    if (auto image_state = Get<vvl::Image>(image)) {
        // Checks for no disjoint bit
        if (image_state->disjoint == true) {
            skip |= LogError("VUID-vkGetImageMemoryRequirements-image-01588", image, image_loc,
                             "(%s) must not have been created with the VK_IMAGE_CREATE_DISJOINT_BIT "
                             "(need to use vkGetImageMemoryRequirements2).",
                             FormatHandle(image).c_str());
        }
    }
    return skip;
}

bool CoreChecks::PreCallValidateGetImageMemoryRequirements2(VkDevice device, const VkImageMemoryRequirementsInfo2* pInfo,
                                                            VkMemoryRequirements2* pMemoryRequirements,
                                                            const ErrorObject& error_obj) const {
    bool skip = false;
    const Location info_loc = error_obj.location.dot(Field::pInfo);
    const Location image_loc = info_loc.dot(Field::image);
    skip |= ValidateGetImageMemoryRequirementsANDROID(pInfo->image, image_loc);

    auto image_state = Get<vvl::Image>(pInfo->image);
    ASSERT_AND_RETURN_SKIP(image_state);
    const VkFormat image_format = image_state->GetFormat();
    const VkImageTiling image_tiling = image_state->GetTiling();
    const auto* image_plane_info = vku::FindStructInPNextChain<VkImagePlaneMemoryRequirementsInfo>(pInfo->pNext);
    if (!image_plane_info && image_state->disjoint) {
        if (vkuFormatIsMultiplane(image_format)) {
            skip |= LogError("VUID-VkImageMemoryRequirementsInfo2-image-01589", pInfo->image, image_loc,
                             "(%s) was created with a multi-planar format (%s) and "
                             "VK_IMAGE_CREATE_DISJOINT_BIT, but the current pNext doesn't include a "
                             "VkImagePlaneMemoryRequirementsInfo struct",
                             FormatHandle(pInfo->image).c_str(), string_VkFormat(image_format));
        }
        if (image_tiling == VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT) {
            skip |= LogError("VUID-VkImageMemoryRequirementsInfo2-image-02279", pInfo->image, image_loc,
                             "(%s) was created with VK_IMAGE_CREATE_DISJOINT_BIT and has tiling of "
                             "VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT, "
                             "but the current pNext does not include a VkImagePlaneMemoryRequirementsInfo struct",
                             FormatHandle(pInfo->image).c_str());
        }
    } else if (image_plane_info) {
        if ((image_state->disjoint == false)) {
            skip |= LogError("VUID-VkImageMemoryRequirementsInfo2-image-01590", pInfo->image, image_loc,
                             "(%s) was not created with VK_IMAGE_CREATE_DISJOINT_BIT, "
                             "but the current pNext includes a VkImagePlaneMemoryRequirementsInfo struct",
                             FormatHandle(pInfo->image).c_str());
        }

        if ((vkuFormatIsMultiplane(image_format) == false) && (image_tiling != VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT)) {
            skip |= LogError("VUID-VkImageMemoryRequirementsInfo2-image-02280", pInfo->image, image_loc,
                             "(%s) is a single-plane format (%s) and does not have tiling of "
                             "VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT, "
                             "but the current pNext includes a VkImagePlaneMemoryRequirementsInfo struct",
                             FormatHandle(pInfo->image).c_str(), string_VkFormat(image_format));
        }

        const VkImageAspectFlags aspect = image_plane_info->planeAspect;
        if ((image_tiling == VK_IMAGE_TILING_LINEAR) || (image_tiling == VK_IMAGE_TILING_OPTIMAL)) {
            // Make sure planeAspect is only a single, valid plane
            if (vkuFormatIsMultiplane(image_format) && !IsOnlyOneValidPlaneAspect(image_format, aspect)) {
                skip |= LogError("VUID-VkImagePlaneMemoryRequirementsInfo-planeAspect-02281", pInfo->image,
                                 info_loc.pNext(Struct::VkImagePlaneMemoryRequirementsInfo, Field::planeAspect),
                                 "is %s but that is invalid for %s.", string_VkImageAspectFlags(aspect).c_str(),
                                 string_VkFormat(image_format));
            }
        } else if (image_tiling == VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT) {
            // TODO - Need to also check if lower then drmFormatModifierPlaneCount
            if (CountSetBits(aspect) > 1 ||
                !IsValueIn(VkImageAspectFlagBits(aspect),
                           {VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT, VK_IMAGE_ASPECT_MEMORY_PLANE_1_BIT_EXT,
                            VK_IMAGE_ASPECT_MEMORY_PLANE_2_BIT_EXT, VK_IMAGE_ASPECT_MEMORY_PLANE_3_BIT_EXT})) {
                skip |= LogError("VUID-VkImagePlaneMemoryRequirementsInfo-planeAspect-02282", pInfo->image,
                                 info_loc.pNext(Struct::VkImagePlaneMemoryRequirementsInfo, Field::planeAspect),
                                 "is %s but that is invalid for %s.", string_VkImageAspectFlags(aspect).c_str(),
                                 string_VkFormat(image_format));
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateGetImageMemoryRequirements2KHR(VkDevice device, const VkImageMemoryRequirementsInfo2* pInfo,
                                                               VkMemoryRequirements2* pMemoryRequirements,
                                                               const ErrorObject& error_obj) const {
    return PreCallValidateGetImageMemoryRequirements2(device, pInfo, pMemoryRequirements, error_obj);
}

bool CoreChecks::ValidateMapMemory(const vvl::DeviceMemory& mem_info, VkDeviceSize offset, VkDeviceSize size,
                                   const Location& offset_loc, const Location& size_loc) const {
    bool skip = false;
    const bool map2 = offset_loc.function != Func::vkMapMemory;
    const Location loc(offset_loc.function);
    const VkDeviceMemory memory = mem_info.VkHandle();

    const uint32_t memoryTypeIndex = mem_info.allocate_info.memoryTypeIndex;
    const VkMemoryPropertyFlags propertyFlags = phys_dev_mem_props.memoryTypes[memoryTypeIndex].propertyFlags;
    if ((propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) == 0) {
        skip |= LogError(map2 ? "VUID-VkMemoryMapInfo-memory-07962" : "VUID-vkMapMemory-memory-00682", memory, loc,
                         "Mapping memory without VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT set. "
                         "Memory has type %" PRIu32 " which has properties %s.",
                         memoryTypeIndex, string_VkMemoryPropertyFlags(propertyFlags).c_str());
    }

    if (mem_info.multi_instance) {
        skip |= LogError(map2 ? "VUID-VkMemoryMapInfo-memory-07963" : "VUID-vkMapMemory-memory-00683", memory, loc,
                         "Memory allocated with multiple instances.");
    }

    if (size == 0) {
        skip |= LogError(map2 ? "VUID-VkMemoryMapInfo-size-07960" : "VUID-vkMapMemory-size-00680", memory, size_loc, "is zero.");
    }

    // It is an application error to call VkMapMemory on an object that is already mapped
    if (mem_info.mapped_range.size != 0) {
        skip |= LogError(map2 ? "VUID-VkMemoryMapInfo-memory-07958" : "VUID-vkMapMemory-memory-00678", memory, loc,
                         "memory has already been mapped.");
    }

    // Validate offset is not over allocation size
    const VkDeviceSize allocationSize = mem_info.allocate_info.allocationSize;
    if (offset >= allocationSize) {
        skip |= LogError(map2 ? "VUID-VkMemoryMapInfo-offset-07959" : "VUID-vkMapMemory-offset-00679", memory, offset_loc,
                         "(0x%" PRIx64 ") is larger than the memory allocation size (0x%" PRIx64 ").", offset, allocationSize);
    }
    // Validate that offset + size is within object's allocationSize
    if (size != VK_WHOLE_SIZE) {
        if ((offset + size) > allocationSize) {
            skip |= LogError(map2 ? "VUID-VkMemoryMapInfo-size-07961" : "VUID-vkMapMemory-size-00681", memory, offset_loc,
                             "(0x%" PRIx64 ") plus size (0x%" PRIx64 ") ends at 0x%" PRIx64
                             ", which oversteps the memory allocation size "
                             "(0x%" PRIx64 ").",
                             offset, size, size + offset, allocationSize);
        }
    }
    return skip;
}

bool CoreChecks::PreCallValidateMapMemory(VkDevice device, VkDeviceMemory memory, VkDeviceSize offset, VkDeviceSize size,
                                          VkFlags flags, void** ppData, const ErrorObject& error_obj) const {
    bool skip = false;
    if (auto mem_info = Get<vvl::DeviceMemory>(memory)) {
        skip |= ValidateMapMemory(*mem_info.get(), offset, size, error_obj.location.dot(Field::offset),
                                  error_obj.location.dot(Field::size));

        if (flags & VK_MEMORY_MAP_PLACED_BIT_EXT) {
            skip |= LogError("VUID-vkMapMemory-flags-09568", memory, error_obj.location.dot(Field::flags),
                             "VK_MEMORY_MAP_PLACED_BIT_EXT is not allowed in vkMapMemory()");
        }
    }
    return skip;
}

bool CoreChecks::PreCallValidateMapMemory2(VkDevice device, const VkMemoryMapInfo* pMemoryMapInfo, void** ppData,
                                           const ErrorObject& error_obj) const {
    bool skip = false;
    auto mem_info = Get<vvl::DeviceMemory>(pMemoryMapInfo->memory);
    ASSERT_AND_RETURN_SKIP(mem_info);

    const Location info_loc = error_obj.location.dot(Field::pMemoryMapInfo);
    skip |= ValidateMapMemory(*mem_info.get(), pMemoryMapInfo->offset, pMemoryMapInfo->size, info_loc.dot(Field::offset),
                              info_loc.dot(Field::size));

    if (pMemoryMapInfo->flags & VK_MEMORY_MAP_PLACED_BIT_EXT) {
        if (!enabled_features.memoryMapPlaced) {
            skip |= LogError("VUID-VkMemoryMapInfo-flags-09569", pMemoryMapInfo->memory, error_obj.location,
                             "(%s) has VK_MEMORY_MAP_PLACED_BIT_EXT set but memoryMapPlaced is not enabled",
                             string_VkMemoryMapFlags(pMemoryMapInfo->flags).c_str());
        }

        if (enabled_features.memoryMapRangePlaced) {
            if (!IsIntegerMultipleOf(pMemoryMapInfo->offset,
                                     phys_dev_ext_props.map_memory_placed_props.minPlacedMemoryMapAlignment)) {
                skip |= LogError("VUID-VkMemoryMapInfo-flags-09573", pMemoryMapInfo->memory, info_loc.dot(Field::offset),
                                 "(0x%" PRIx64
                                 ") is not a multiple of "
                                 "minPlacedMemoryMapAlignment (0x%" PRIx64 ") while VK_MEMORY_MAP_PLACED_BIT_EXT is set",
                                 pMemoryMapInfo->offset, phys_dev_ext_props.map_memory_placed_props.minPlacedMemoryMapAlignment);
            }
        } else {
            if (pMemoryMapInfo->offset != 0) {
                skip |= LogError("VUID-VkMemoryMapInfo-flags-09571", pMemoryMapInfo->memory, info_loc.dot(Field::offset),
                                 "(0x%" PRIx64
                                 ") is not zero while VK_MEMORY_MAP_PLACED_BIT_EXT is set and "
                                 "memoryMapRangePlaced is not enabled.",
                                 pMemoryMapInfo->offset);
            }

            if (pMemoryMapInfo->size != VK_WHOLE_SIZE && pMemoryMapInfo->size != mem_info->allocate_info.allocationSize) {
                skip |= LogError("VUID-VkMemoryMapInfo-flags-09572", pMemoryMapInfo->memory, info_loc.dot(Field::size),
                                 "(0x%" PRIx64 ") is not VK_WHOLE_SIZE or the size of memory (%" PRIu64
                                 ") while VK_MEMORY_MAP_PLACED_BIT_EXT is set and memoryMapRangePlaced is not enabled.",
                                 pMemoryMapInfo->size, mem_info->allocate_info.allocationSize);
            }
        }

        if (pMemoryMapInfo->size == VK_WHOLE_SIZE) {
            if (!IsIntegerMultipleOf(mem_info->allocate_info.allocationSize,
                                     phys_dev_ext_props.map_memory_placed_props.minPlacedMemoryMapAlignment)) {
                skip |= LogError("VUID-VkMemoryMapInfo-flags-09651", pMemoryMapInfo->memory, info_loc.dot(Field::size),
                                 "is VK_WHOLE_SIZE but the size of the memory (0x%" PRIx64
                                 ") is not a multiple of minPlacedMemoryMapAlignment (0x%" PRIx64 ")",
                                 mem_info->allocate_info.allocationSize,
                                 phys_dev_ext_props.map_memory_placed_props.minPlacedMemoryMapAlignment);
            }
        } else {
            if (!IsIntegerMultipleOf(pMemoryMapInfo->size,
                                     phys_dev_ext_props.map_memory_placed_props.minPlacedMemoryMapAlignment)) {
                skip |= LogError("VUID-VkMemoryMapInfo-flags-09574", pMemoryMapInfo->memory, info_loc.dot(Field::size),
                                 "(0x%" PRIx64
                                 ") is not VK_WHOLE_SIZE and is not a multiple of "
                                 "minPlacedMemoryMapAlignment (0x%" PRIx64 ") while VK_MEMORY_MAP_PLACED_BIT_EXT is set",
                                 pMemoryMapInfo->size, phys_dev_ext_props.map_memory_placed_props.minPlacedMemoryMapAlignment);
            }
        }

        if (mem_info->IsImport() &&
            (mem_info->import_handle_type.value() == VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT ||
             mem_info->import_handle_type.value() == VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_MAPPED_FOREIGN_MEMORY_BIT_EXT)) {
            skip |= LogError("VUID-VkMemoryMapInfo-flags-09575", pMemoryMapInfo->memory, info_loc.dot(Field::flags),
                             "(%s) has VK_MEMORY_MAP_PLACED_BIT_EXT set but memory was imported with a handle type of %s",
                             string_VkMemoryMapFlags(pMemoryMapInfo->flags).c_str(),
                             string_VkExternalMemoryHandleTypeFlagBits(mem_info->import_handle_type.value()));
        }

        const auto placed_info = vku::FindStructInPNextChain<VkMemoryMapPlacedInfoEXT>(pMemoryMapInfo->pNext);
        const auto addr_loc = info_loc.pNext(Struct::VkMemoryMapPlacedInfoEXT, Field::pPlacedAddress);
        if (placed_info == NULL) {
            skip |=
                LogError("VUID-VkMemoryMapInfo-flags-09570", pMemoryMapInfo->memory, info_loc.dot(Field::pNext),
                         "does not contain VkMemoryMapPlacedInfoEXT, but VK_MEMORY_MAP_PLACED_BIT_EXT was set in flags (%s).\n%s",
                         string_VkMemoryMapFlags(pMemoryMapInfo->flags).c_str(),
                         PrintPNextChain(Struct::VkMemoryMapInfo, pMemoryMapInfo->pNext).c_str());
        } else if (placed_info->pPlacedAddress == NULL) {
            skip |= LogError("VUID-VkMemoryMapInfo-flags-09570", pMemoryMapInfo->memory, addr_loc,
                             "is NULL, but VK_MEMORY_MAP_PLACED_BIT_EXT was set in flags (%s)",
                             string_VkMemoryMapFlags(pMemoryMapInfo->flags).c_str());
        } else if (!IsPointerAligned(placed_info->pPlacedAddress,
                                     phys_dev_ext_props.map_memory_placed_props.minPlacedMemoryMapAlignment)) {
            skip |= LogError("VUID-VkMemoryMapPlacedInfoEXT-pPlacedAddress-09577", pMemoryMapInfo->memory, addr_loc,
                             "(%p) is not aligned to "
                             "minPlacedMemoryMapAlignment (0x%" PRIx64 ")",
                             placed_info->pPlacedAddress, phys_dev_ext_props.map_memory_placed_props.minPlacedMemoryMapAlignment);
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateMapMemory2KHR(VkDevice device, const VkMemoryMapInfoKHR* pMemoryMapInfo, void** ppData,
                                              const ErrorObject& error_obj) const {
    return PreCallValidateMapMemory2(device, pMemoryMapInfo, ppData, error_obj);
}

bool CoreChecks::PreCallValidateUnmapMemory(VkDevice device, VkDeviceMemory memory, const ErrorObject& error_obj) const {
    bool skip = false;
    auto mem_info = Get<vvl::DeviceMemory>(memory);
    ASSERT_AND_RETURN_SKIP(mem_info);
    if (!mem_info->mapped_range.size) {
        skip |= LogError("VUID-vkUnmapMemory-memory-00689", memory, error_obj.location,
                         "Unmapping Memory without memory being mapped.");
    }
    return skip;
}

bool CoreChecks::PreCallValidateUnmapMemory2(VkDevice device, const VkMemoryUnmapInfo* pMemoryUnmapInfo,
                                             const ErrorObject& error_obj) const {
    bool skip = false;
    auto mem_info = Get<vvl::DeviceMemory>(pMemoryUnmapInfo->memory);
    ASSERT_AND_RETURN_SKIP(mem_info);
    if (!mem_info->mapped_range.size) {
        skip |= LogError("VUID-VkMemoryUnmapInfo-memory-07964", pMemoryUnmapInfo->memory, error_obj.location,
                         "Unmapping Memory without memory being mapped.");
    }

    if (pMemoryUnmapInfo->flags & VK_MEMORY_UNMAP_RESERVE_BIT_EXT) {
        if (!enabled_features.memoryUnmapReserve) {
            skip |= LogError("VUID-VkMemoryUnmapInfo-flags-09579", pMemoryUnmapInfo->memory,
                             error_obj.location.dot(Field::pMemoryUnmapInfo).dot(Field::flags),
                             "VK_MEMORY_MAP_PLACED_BIT_EXT is set but memoryUnmapReserve is not enabled");
        }

        if (mem_info->IsImport() &&
            (mem_info->import_handle_type.value() == VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT ||
             mem_info->import_handle_type.value() == VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_MAPPED_FOREIGN_MEMORY_BIT_EXT)) {
            skip |= LogError("VUID-VkMemoryUnmapInfo-flags-09580", pMemoryUnmapInfo->memory,
                             error_obj.location.dot(Field::pMemoryUnmapInfo).dot(Field::flags),
                             "VK_MEMORY_MAP_PLACED_BIT_EXT is set but memory was imported with a handle type of %s",
                             string_VkExternalMemoryHandleTypeFlagBits(mem_info->import_handle_type.value()));
        }
    }
    return skip;
}

bool CoreChecks::PreCallValidateUnmapMemory2KHR(VkDevice device, const VkMemoryUnmapInfoKHR* pMemoryUnmapInfo,
                                                const ErrorObject& error_obj) const {
    return PreCallValidateUnmapMemory2(device, pMemoryUnmapInfo, error_obj);
}

bool CoreChecks::ValidateMemoryIsMapped(uint32_t mem_range_count, const VkMappedMemoryRange* mem_ranges,
                                        const ErrorObject& error_obj) const {
    bool skip = false;
    for (uint32_t i = 0; i < mem_range_count; ++i) {
        const Location memory_range_loc = error_obj.location.dot(Field::pMemoryRanges, i);
        auto mem_info = Get<vvl::DeviceMemory>(mem_ranges[i].memory);
        ASSERT_AND_CONTINUE(mem_info);
        // Makes sure the memory is already mapped
        if (mem_info->mapped_range.size == 0) {
            skip |= LogError("VUID-VkMappedMemoryRange-memory-00684", mem_ranges[i].memory, memory_range_loc,
                             "Attempting to use memory (%s) that is not currently host mapped.",
                             FormatHandle(mem_ranges[i].memory).c_str());
        }

        const uint64_t data_end = (mem_info->mapped_range.size == VK_WHOLE_SIZE)
                                      ? mem_info->allocate_info.allocationSize
                                      : (mem_info->mapped_range.offset + mem_info->mapped_range.size);

        if (mem_ranges[i].size == VK_WHOLE_SIZE) {
            if (mem_info->mapped_range.offset > mem_ranges[i].offset) {
                skip |= LogError("VUID-VkMappedMemoryRange-size-00686", mem_ranges[i].memory, memory_range_loc.dot(Field::offset),
                                 "(%" PRIu64 ") is less than the mapped memory offset (%" PRIu64 ") (and size is VK_WHOLE_SIZE).",
                                 mem_ranges[i].offset, mem_info->mapped_range.offset);
            } else if (mem_info->mapped_range.size != 0 && mem_ranges[i].offset >= data_end) {
                skip |= LogError("VUID-VkMappedMemoryRange-size-00686", mem_ranges[i].memory, memory_range_loc.dot(Field::offset),
                                 "(%" PRIu64 ") is not less than the end of the currently mapped range (%" PRIu64
                                 ") (and size is VK_WHOLE_SIZE).",
                                 mem_ranges[i].offset, data_end);
            }
        } else {
            if (mem_info->mapped_range.offset > mem_ranges[i].offset) {
                skip |=
                    LogError("VUID-VkMappedMemoryRange-size-00685", mem_ranges[i].memory, memory_range_loc.dot(Field::offset),
                             "(%" PRIu64 ") is less than the mapped memory offset (%" PRIu64 ") (and size is not VK_WHOLE_SIZE).",
                             mem_ranges[i].offset, mem_info->mapped_range.offset);
            }
            if ((data_end < (mem_ranges[i].offset + mem_ranges[i].size))) {
                skip |= LogError("VUID-VkMappedMemoryRange-size-00685", mem_ranges[i].memory, memory_range_loc,
                                 "size (%" PRIu64 ") + offset (%" PRIu64
                                 ") "
                                 "exceeds the end of the currently mapped range (%" PRIu64 ").",
                                 mem_ranges[i].size, mem_ranges[i].offset, data_end);
            }
        }
    }
    return skip;
}

bool CoreChecks::ValidateMappedMemoryRangeDeviceLimits(uint32_t mem_range_count, const VkMappedMemoryRange* mem_ranges,
                                                       const ErrorObject& error_obj) const {
    bool skip = false;
    for (uint32_t i = 0; i < mem_range_count; ++i) {
        const Location memory_range_loc = error_obj.location.dot(Field::pMemoryRanges, i);
        const VkDeviceSize atom_size = phys_dev_props.limits.nonCoherentAtomSize;
        const VkDeviceSize offset = mem_ranges[i].offset;
        const VkDeviceSize size = mem_ranges[i].size;

        if (!IsIntegerMultipleOf(offset, atom_size)) {
            skip |= LogError("VUID-VkMappedMemoryRange-offset-00687", mem_ranges[i].memory, memory_range_loc.dot(Field::offset),
                             "(%" PRIu64 ") is not a multiple of VkPhysicalDeviceLimits::nonCoherentAtomSize (%" PRIu64 ").",
                             offset, atom_size);
        }
        auto mem_info = Get<vvl::DeviceMemory>(mem_ranges[i].memory);
        ASSERT_AND_CONTINUE(mem_info);

        const VkDeviceSize allocation_size = mem_info->allocate_info.allocationSize;
        if (size == VK_WHOLE_SIZE) {
            const VkDeviceSize mapping_offset = mem_info->mapped_range.offset;
            const VkDeviceSize mapping_size = mem_info->mapped_range.size;
            const VkDeviceSize mapping_end = ((mapping_size == VK_WHOLE_SIZE) ? allocation_size : mapping_offset + mapping_size);
            if (!IsIntegerMultipleOf(mapping_end, atom_size) && mapping_end != allocation_size) {
                skip |= LogError("VUID-VkMappedMemoryRange-size-01389", mem_ranges[i].memory, memory_range_loc.dot(Field::size),
                                 "is VK_WHOLE_SIZE but the mapping is invalid\n1. The offset (%" PRIu64 ") + size (%" PRIu64
                                 ") ends at %" PRIu64
                                 " which is not a multiple of VkPhysicalDeviceLimits::nonCoherentAtomSize (%" PRIu64
                                 ")\n2. The memory has an allocation size of %" PRIu64
                                 ", which mean this would also be valid if the size was increased to %" PRIu64 "",
                                 mapping_offset, mapping_size, mapping_end, atom_size, allocation_size,
                                 mapping_size + (allocation_size - mapping_end));
            }
        } else {
            const VkDeviceSize range_end = size + offset;
            if (range_end != allocation_size && !IsIntegerMultipleOf(size, atom_size)) {
                skip |= LogError("VUID-VkMappedMemoryRange-size-01390", mem_ranges[i].memory, memory_range_loc.dot(Field::size),
                                 "(%" PRIu64 ") is not a multiple of VkPhysicalDeviceLimits::nonCoherentAtomSize (%" PRIu64
                                 ")\nThe offset (%" PRIu64 ") + size (%" PRIu64 ") ends at %" PRIu64
                                 " which is also not valid because it doesn't reach the end of the memory allocation size (%" PRIu64
                                 ").",
                                 size, atom_size, offset, size, range_end, allocation_size);
            }
        }
    }
    return skip;
}

bool CoreChecks::PreCallValidateFlushMappedMemoryRanges(VkDevice device, uint32_t memoryRangeCount,
                                                        const VkMappedMemoryRange* pMemoryRanges,
                                                        const ErrorObject& error_obj) const {
    bool skip = false;
    skip |= ValidateMappedMemoryRangeDeviceLimits(memoryRangeCount, pMemoryRanges, error_obj);
    skip |= ValidateMemoryIsMapped(memoryRangeCount, pMemoryRanges, error_obj);
    return skip;
}

bool CoreChecks::PreCallValidateInvalidateMappedMemoryRanges(VkDevice device, uint32_t memoryRangeCount,
                                                             const VkMappedMemoryRange* pMemoryRanges,
                                                             const ErrorObject& error_obj) const {
    bool skip = false;
    skip |= ValidateMappedMemoryRangeDeviceLimits(memoryRangeCount, pMemoryRanges, error_obj);
    skip |= ValidateMemoryIsMapped(memoryRangeCount, pMemoryRanges, error_obj);
    return skip;
}

bool CoreChecks::PreCallValidateGetDeviceMemoryCommitment(VkDevice device, VkDeviceMemory memory, VkDeviceSize* pCommittedMem,
                                                          const ErrorObject& error_obj) const {
    bool skip = false;
    if (auto mem_info = Get<vvl::DeviceMemory>(memory)) {
        if ((phys_dev_mem_props.memoryTypes[mem_info->allocate_info.memoryTypeIndex].propertyFlags &
             VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT) == 0) {
            skip |= LogError("VUID-vkGetDeviceMemoryCommitment-memory-00690", memory, error_obj.location,
                             "Querying commitment for memory without "
                             "VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT set: %s.",
                             FormatHandle(memory).c_str());
        }
    }
    return skip;
}

bool CoreChecks::ValidateBindTensorMemoryARM(uint32_t bindInfoCount, const VkBindTensorMemoryInfoARM* pBindInfos,
                                             const ErrorObject& error_obj) const {
    bool skip = false;
    for (uint32_t i = 0; i < bindInfoCount; i++) {
        const VkBindTensorMemoryInfoARM& bind_info = pBindInfos[i];
        const Location bind_info_loc = error_obj.location.dot(Field::pBindInfos, i);

        const auto tensor_state = Get<vvl::Tensor>(bind_info.tensor);
        const auto mem_info = Get<vvl::DeviceMemory>(bind_info.memory);
        ASSERT_AND_RETURN_SKIP(tensor_state && mem_info);

        skip |= ValidateSetMemBinding(*mem_info, *tensor_state, bind_info_loc);
        skip |= ValidateInsertMemoryRange(VulkanTypedHandle(bind_info.tensor, kVulkanObjectTypeTensorARM), *mem_info,
                                          bind_info.memoryOffset, bind_info_loc);
        auto mem_reqs = tensor_state->MemReqs()->memoryRequirements;
        skip |=
            ValidateMemoryTypes(*mem_info, mem_reqs.memoryTypeBits, bind_info_loc, "VUID-VkBindTensorMemoryInfoARM-memory-09714");

        if (!IsIntegerMultipleOf(bind_info.memoryOffset, mem_reqs.alignment)) {
            const LogObjectList objlist(bind_info.tensor, bind_info.memory);
            skip |= LogError("VUID-VkBindTensorMemoryInfoARM-memoryOffset-09715", objlist, bind_info_loc.dot(Field::memoryOffset),
                             "is %" PRIu64 ", but must be a multiple of the VkMemoryRequirements::alignment (%" PRIu64
                             ")\nThe alignment is returned by calling vkGetTensorMemoryRequirementsARM with %s.",
                             bind_info.memoryOffset, mem_reqs.alignment, FormatHandle(bind_info.tensor).c_str());
        }
        if (mem_reqs.size > (mem_info->allocate_info.allocationSize - bind_info.memoryOffset)) {
            const LogObjectList objlist(bind_info.tensor, bind_info.memory);
            skip |= LogError("VUID-VkBindTensorMemoryInfoARM-size-09716", objlist, bind_info_loc.dot(Field::tensor),
                             "size requirement (%" PRIu64 ") is greater than allocationSize (%" PRIu64 ") - memoryOffset (%" PRIu64
                             ").",
                             mem_reqs.size, mem_info->allocate_info.allocationSize, bind_info.memoryOffset);
        }

        if (!tensor_state->unprotected && mem_info->unprotected) {
            const LogObjectList objlist(bind_info.tensor, bind_info.memory);
            skip |= LogError("VUID-VkBindTensorMemoryInfoARM-tensor-09718", objlist, bind_info_loc.dot(Field::memory),
                             "(%s) was not created with protected memory but the VkTensorARM (%s) was "
                             "set to use protected memory.",
                             FormatHandle(bind_info.memory).c_str(), FormatHandle(bind_info.tensor).c_str());
        } else if (tensor_state->unprotected && !mem_info->unprotected) {
            const LogObjectList objlist(bind_info.tensor, bind_info.memory);
            skip |= LogError("VUID-VkBindTensorMemoryInfoARM-tensor-09719", objlist, bind_info_loc.dot(Field::memory),
                             "(%s) was created with protected memory but the VkTensorARM (%s) was not "
                             "set to use protected memory.",
                             FormatHandle(bind_info.memory).c_str(), FormatHandle(bind_info.tensor).c_str());
        }

        const VkTensorARM dedicated_tensor = mem_info->GetDedicatedTensor();
        if (dedicated_tensor != VK_NULL_HANDLE) {
            if (dedicated_tensor != bind_info.tensor) {
                const LogObjectList objlist(bind_info.tensor, bind_info.memory, dedicated_tensor);
                skip |= LogError("VUID-VkBindTensorMemoryInfoARM-tensor-09717", objlist, bind_info_loc.dot(Field::tensor),
                                 "(%s) (dedicated) is different from bound tensor (%s).", FormatHandle(dedicated_tensor).c_str(),
                                 FormatHandle(bind_info.tensor).c_str());
            }
            if (bind_info.memoryOffset != 0) {
                const LogObjectList objlist(bind_info.tensor, bind_info.memory, dedicated_tensor);
                skip |= LogError("VUID-VkBindTensorMemoryInfoARM-memory-09806", objlist, bind_info_loc.dot(Field::memoryOffset),
                                 "(%" PRIu64 ") for memory (%s) is not zero.", bind_info.memoryOffset,
                                 FormatHandle(bind_info.memory).c_str());
            }
        }

        // Validate export memory handles. Check if the memory meets the tensor's external memory requirements
        if (mem_info->IsExport() && (mem_info->export_handle_types & tensor_state->external_memory_handle_types) == 0) {
            const LogObjectList objlist(bind_info.tensor, bind_info.memory);
            skip |= LogError("VUID-VkBindTensorMemoryInfoARM-memory-09895", objlist, bind_info_loc.dot(Field::memory),
                             "(%s) has an external handleType of %s which does not include at least one "
                             "handle from VkTensorARM (%s) handleType %s.",
                             FormatHandle(bind_info.memory).c_str(),
                             string_VkExternalMemoryHandleTypeFlags(mem_info->export_handle_types).c_str(),
                             FormatHandle(bind_info.tensor).c_str(),
                             string_VkExternalMemoryHandleTypeFlags(tensor_state->external_memory_handle_types).c_str());
        }

        // Validate import memory handles
        if (mem_info->IsImportAHB()) {
            skip |= ValidateTensorImportedHandleANDROID(tensor_state->external_memory_handle_types, bind_info.memory,
                                                        bind_info.tensor, bind_info_loc);
        } else if (mem_info->IsImport()) {
            if ((mem_info->import_handle_type.value() & tensor_state->external_memory_handle_types) == 0) {
                const LogObjectList objlist(bind_info.tensor, bind_info.memory);
                skip |= LogError("VUID-VkBindTensorMemoryInfoARM-memory-09896", objlist, bind_info_loc.dot(Field::memory),
                                 "(%s) was created with an import operation with handleType of %s which "
                                 "is not set in VkExternalMemoryTensorCreateInfoARM::handleTypes (%s) for (%s)",
                                 FormatHandle(bind_info.memory).c_str(),
                                 string_VkExternalMemoryHandleTypeFlagBits(mem_info->import_handle_type.value()),
                                 string_VkExternalMemoryHandleTypeFlags(tensor_state->external_memory_handle_types).c_str(),
                                 FormatHandle(bind_info.tensor).c_str());
            }
            // Check if buffer can be bound to memory imported from specific handle type
            if (!HasExternalMemoryImportSupport(*tensor_state, mem_info->import_handle_type.value())) {
                const LogObjectList objlist(bind_info.tensor, bind_info.memory);
                skip |= LogError(
                    GetImportSupportVuid(*mem_info), objlist, bind_info_loc.dot(Field::memory),
                    "(%s) was imported from handleType %s but VkExternalTensorProperties does not report it as importable.",
                    FormatHandle(bind_info.memory).c_str(),
                    string_VkExternalMemoryHandleTypeFlagBits(mem_info->import_handle_type.value()));
            }
        }
        if (tensor_state->create_info.flags & VK_TENSOR_CREATE_DESCRIPTOR_BUFFER_CAPTURE_REPLAY_BIT_ARM) {
            const auto allocate_flags = vku::FindStructInPNextChain<VkMemoryAllocateFlagsInfo>(mem_info->allocate_info.pNext);
            if (allocate_flags) {
                if (!(allocate_flags->flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT)) {
                    const LogObjectList objlist(bind_info.tensor, bind_info.memory);
                    skip |= LogError("VUID-VkBindTensorMemoryInfoARM-tensor-09943", objlist, bind_info_loc.dot(Field::memory),
                                     "(%s) is missing VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT required for "
                                     "VK_TENSOR_CREATE_DESCRIPTOR_BUFFER_CAPTURE_REPLAY_BIT_ARM tensor (%s).",
                                     FormatHandle(bind_info.memory).c_str(), FormatHandle(bind_info.tensor).c_str());
                }
                if (!(allocate_flags->flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT)) {
                    const LogObjectList objlist(bind_info.tensor, bind_info.memory);
                    skip |= LogError("VUID-VkBindTensorMemoryInfoARM-tensor-09944", objlist, bind_info_loc.dot(Field::memory),
                                     "(%s) is missing VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT required for "
                                     "VK_TENSOR_CREATE_DESCRIPTOR_BUFFER_CAPTURE_REPLAY_BIT_ARM tensor (%s).",
                                     FormatHandle(bind_info.memory).c_str(), FormatHandle(bind_info.tensor).c_str());
                }
            }
        }
    }
    return skip;
}

bool CoreChecks::ValidateBindImageMemory(uint32_t bindInfoCount, const VkBindImageMemoryInfo* pBindInfos,
                                         const ErrorObject& error_obj) const {
    bool skip = false;
    const bool bind_image_mem_2 = error_obj.location.function != Func::vkBindImageMemory;

    // Track all image sub resources if they are bound for bind_image_mem_2
    // uint32_t[3] is which index in pBindInfos for max 3 planes
    // Non disjoint images act as a single plane
    vvl::unordered_map<VkImage, std::array<uint32_t, 3>> resources_bound;
    bool is_drm = false;

    for (uint32_t i = 0; i < bindInfoCount; i++) {
        const Location loc = bind_image_mem_2 ? error_obj.location.dot(Field::pBindInfos, i) : error_obj.location.function;
        const VkBindImageMemoryInfo& bind_info = pBindInfos[i];
        auto image_state = Get<vvl::Image>(bind_info.image);

        skip |= ValidateBindImageMemoryDeviceGroupInfo(bind_info, image_state.get(), loc);

        if (!image_state) {
            continue;
        }

        auto mem_info = Get<vvl::DeviceMemory>(bind_info.memory);
        if (mem_info) {
            skip |= ValidateSetMemBinding(*mem_info, *image_state, loc);
            skip |= ValidateBindImageMemoryResource(bind_info, *image_state, *mem_info, loc);
        }
        skip |= ValidateBindImageMemorySwapchainInfo(bind_info, *image_state, mem_info.get(), loc);

        const auto plane_info = vku::FindStructInPNextChain<VkBindImagePlaneMemoryInfo>(bind_info.pNext);
        if (plane_info) {
            skip |= ValidateBindImagePlaneMemoryInfo(bind_info, *plane_info, *image_state, loc);

            // Currently disjoint planes only work with non-DRM
            if (IsValueIn(plane_info->planeAspect,
                          {VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT, VK_IMAGE_ASPECT_MEMORY_PLANE_1_BIT_EXT,
                           VK_IMAGE_ASPECT_MEMORY_PLANE_2_BIT_EXT, VK_IMAGE_ASPECT_MEMORY_PLANE_3_BIT_EXT})) {
                is_drm = true;
            }
        } else if (image_state->disjoint) {
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError("VUID-VkBindImageMemoryInfo-image-07736", objlist, loc.dot(Field::image),
                             "is disjoint, add a VkBindImagePlaneMemoryInfo structure to the pNext chain of "
                             "VkBindImageMemoryInfo in order to bind planes of a disjoint image.");
        }

        // Need extra check for disjoint flag incase called without bindImage2 and don't want false positive errors
        // no 'else' case as if that happens another VUID is already being triggered for it being invalid
        if ((plane_info == nullptr) && (image_state->disjoint == false)) {
            // Check non-disjoint images VkMemoryRequirements
            // All validation using the image_state->requirements for external AHB is check in android only section
            if (!image_state->IsExternalBuffer() && mem_info) {
                const VkMemoryRequirements& mem_req = image_state->requirements[0];
                const VkMemoryAllocateInfo& allocate_info = mem_info->allocate_info;
                const char* vuid_mem_type =
                    bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-pNext-01615" : "VUID-vkBindImageMemory-memory-01047";

                if (!HasTileMemoryType(mem_info->allocate_info.memoryTypeIndex)) {
                    skip |= ValidateMemoryTypes(*mem_info, mem_req.memoryTypeBits, loc.dot(Field::image), vuid_mem_type);

                    if (!IsIntegerMultipleOf(bind_info.memoryOffset, mem_req.alignment)) {
                        const char* vuid =
                            bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-pNext-01616" : "VUID-vkBindImageMemory-None-10735";
                        const LogObjectList objlist(bind_info.image, bind_info.memory);
                        skip |= LogError(vuid, objlist, loc.dot(Field::memoryOffset),
                                         "is %" PRIu64 ", but must be a multiple of the VkMemoryRequirements::alignment (%" PRIu64
                                         ")\nThe alignment is returned by calling vkGetImageMemoryRequirements with %s.",
                                         bind_info.memoryOffset, mem_req.alignment, FormatHandle(bind_info.image).c_str());
                    }

                    if ((!IgnoreAllocationSize(allocate_info) &&
                         mem_req.size > allocate_info.allocationSize - bind_info.memoryOffset)) {
                        const char* vuid =
                            bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-pNext-01617" : "VUID-vkBindImageMemory-None-10737";
                        const LogObjectList objlist(bind_info.image, bind_info.memory);
                        std::ostringstream ss;
                        const bool offset_mattered = bind_info.memoryOffset != 0 && mem_req.size <= allocate_info.allocationSize;
                        ss << "Trying to bind the VkImage to the VkDeviceMemory but";
                        if (offset_mattered) {
                            ss << " the memoryOffset applied is outside the range of the VkDeviceMemory.";
                        } else {
                            ss << " the VkDeviceMemory is not large enough.";
                        }
                        ss << "\n"
                           << FormatHandle(bind_info.image)
                           << " called with vkGetImageMemoryRequirements returns a VkMemoryRequirements::size of " << mem_req.size;
                        ss << "\n"
                           << FormatHandle(bind_info.memory) << " was created with an allocationSize of "
                           << allocate_info.allocationSize;
                        if (offset_mattered) {
                            ss << ", but with memoryOffset (" << bind_info.memoryOffset << ") the image still needs "
                               << mem_req.size - (allocate_info.allocationSize - bind_info.memoryOffset) << " bytes of memory.";
                        }
                        skip |= LogError(vuid, objlist, loc, "%s", ss.str().c_str());
                    }
                } else {
                    VkImageMemoryRequirementsInfo2 image_memory_requirements_info_2 = vku::InitStructHelper();
                    image_memory_requirements_info_2.image = bind_info.image;
                    VkTileMemoryRequirementsQCOM tile_mem_requirements = vku::InitStructHelper();
                    VkMemoryRequirements2 memory_requirements = vku::InitStructHelper(&tile_mem_requirements);
                    DispatchGetImageMemoryRequirements2Helper(api_version, device, &image_memory_requirements_info_2,
                                                              &memory_requirements);

                    skip |= ValidateMemoryTypes(*mem_info, memory_requirements.memoryRequirements.memoryTypeBits,
                                                loc.dot(Field::image), vuid_mem_type);

                    if (!IsIntegerMultipleOf(bind_info.memoryOffset, tile_mem_requirements.alignment)) {
                        const char* vuid =
                            bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-pNext-12329" : "VUID-vkBindImageMemory-memory-10736";
                        const LogObjectList objlist(bind_info.image, bind_info.memory);
                        skip |= LogError(
                            vuid, objlist, loc.dot(Field::memoryOffset),
                            "is %" PRIu64 ", but must be a multiple of the VkTileMemoryRequirementsQCOM::alignment (%" PRIu64
                            ")\nThe alignment is returned by calling vkGetImageMemoryRequirements2 with %s.",
                            bind_info.memoryOffset, tile_mem_requirements.alignment, FormatHandle(bind_info.image).c_str());
                    }

                    if (!IgnoreAllocationSize(allocate_info) &&
                        tile_mem_requirements.size > allocate_info.allocationSize - bind_info.memoryOffset) {
                        const char* vuid =
                            bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-pNext-12330" : "VUID-vkBindImageMemory-memory-10738";
                        const LogObjectList objlist(bind_info.image, bind_info.memory);
                        skip |= LogError(vuid, objlist, loc,
                                         "allocationSize (%" PRIu64 ") minus memoryOffset (%" PRIu64 ") is %" PRIu64
                                         " (with memoryTypeIndex %" PRIu32
                                         "), but must be at least as large as VkTileMemoryRequirementsQCOM::size (%" PRIu64
                                         "), returned from a call to vkGetImageMemoryRequirements2 with image.",
                                         allocate_info.allocationSize, bind_info.memoryOffset,
                                         allocate_info.allocationSize - bind_info.memoryOffset,
                                         mem_info->allocate_info.memoryTypeIndex, tile_mem_requirements.size);
                    }
                }
            }

            if (bind_image_mem_2) {
                // since its a non-disjoint image, finding VkImage in map is a duplicate
                auto it = resources_bound.find(image_state->VkHandle());
                if (it == resources_bound.end()) {
                    std::array<uint32_t, 3> bound_index = {i, vvl::kNoIndex32, vvl::kNoIndex32};
                    resources_bound.emplace(image_state->VkHandle(), bound_index);
                } else {
                    const LogObjectList objlist(bind_info.image, bind_info.memory);
                    skip |= LogError("VUID-vkBindImageMemory2-pBindInfos-04006", objlist, loc.dot(Field::image),
                                     "is non-disjoint and is being bound twice at pBindInfos[%" PRIu32 "]", it->second[0]);
                }
            }
        } else if ((plane_info != nullptr) && (image_state->disjoint == true) && !is_drm) {
            // Check disjoint images VkMemoryRequirements for given plane
            int plane = 0;

            // All validation using the image_state->plane*_requirements for external AHB is check in android only section
            if (!image_state->IsExternalBuffer()) {
                const VkImageAspectFlagBits aspect = plane_info->planeAspect;
                plane = vkuGetPlaneIndex(aspect);
                const VkMemoryRequirements& disjoint_mem_req = image_state->requirements[plane];

                if (!IsIntegerMultipleOf(bind_info.memoryOffset, disjoint_mem_req.alignment)) {
                    const LogObjectList objlist(bind_info.image, bind_info.memory);
                    skip |=
                        LogError("VUID-VkBindImageMemoryInfo-pNext-01620", objlist, loc.dot(Field::memoryOffset),
                                 "is %" PRIu64 ", but must be a multiple of the VkMemoryRequirements::alignment (%" PRIu64
                                 ")\nThe alignment is returned by calling vkGetImageMemoryRequirements2 with disjoint image (%s) "
                                 "for aspect plane %s.",
                                 bind_info.memoryOffset, disjoint_mem_req.alignment, FormatHandle(bind_info.image).c_str(),
                                 string_VkImageAspectFlagBits(aspect));
                }

                if (mem_info) {
                    const VkMemoryAllocateInfo& allocate_info = mem_info->allocate_info;

                    auto chained_flags_struct = vku::FindStructInPNextChain<VkMemoryAllocateFlagsInfo>(allocate_info.pNext);
                    const VkMemoryAllocateFlags memory_allocate_flags = chained_flags_struct ? chained_flags_struct->flags : 0;
                    if (image_state->create_flags & VK_IMAGE_CREATE_DESCRIPTOR_HEAP_CAPTURE_REPLAY_BIT_EXT) {
                        if ((memory_allocate_flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT) == 0) {
                            const char* vuid =
                                bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-image-08113" : "VUID-vkBindImageMemory-image-08113";
                            const LogObjectList objlist(bind_info.image, bind_info.memory);
                            skip |= LogError(vuid, objlist, loc.dot(Field::image),
                                             "was created with the VK_IMAGE_CREATE_DESCRIPTOR_HEAP_CAPTURE_REPLAY_BIT_EXT bit set, "
                                             "but the bound memory was allocated with %s and needs "
                                             "VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT.",
                                             string_VkMemoryAllocateFlags(memory_allocate_flags).c_str());
                        }
                        if ((memory_allocate_flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT) == 0) {
                            const char* vuid =
                                bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-image-09202" : "VUID-vkBindImageMemory-image-09202";
                            const LogObjectList objlist(bind_info.image, bind_info.memory);
                            skip |= LogError(vuid, objlist, loc.dot(Field::image),
                                             "was created with the VK_IMAGE_CREATE_DESCRIPTOR_HEAP_CAPTURE_REPLAY_BIT_EXT bit set, "
                                             "but the bound memory was allocated with %s and needs "
                                             "VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT.",
                                             string_VkMemoryAllocateFlags(memory_allocate_flags).c_str());
                        }
                    }

                    if (disjoint_mem_req.size > allocate_info.allocationSize - bind_info.memoryOffset) {
                        const LogObjectList objlist(bind_info.image, bind_info.memory);
                        std::ostringstream ss;
                        const bool offset_mattered =
                            bind_info.memoryOffset != 0 && disjoint_mem_req.size <= allocate_info.allocationSize;
                        ss << "Trying to bind the VkImage to the VkDeviceMemory but";
                        if (offset_mattered) {
                            ss << " the memoryOffset applied is outside the range of the VkDeviceMemory.";
                        } else {
                            ss << " the VkDeviceMemory is not large enough.";
                        }
                        ss << "\ndisjoint image " << FormatHandle(bind_info.image)
                           << " called with vkGetImageMemoryRequirements for aspect plane " << string_VkImageAspectFlagBits(aspect)
                           << " returns a VkMemoryRequirements::size of " << disjoint_mem_req.size;
                        ss << "\n"
                           << FormatHandle(bind_info.memory) << " was created with an allocationSize of "
                           << allocate_info.allocationSize;
                        if (offset_mattered) {
                            ss << ", but with memoryOffset (" << bind_info.memoryOffset << ") the image still needs "
                               << disjoint_mem_req.size - (allocate_info.allocationSize - bind_info.memoryOffset)
                               << " bytes of memory.";
                        }
                        skip |= LogError("VUID-VkBindImageMemoryInfo-pNext-01621", objlist, loc, "%s", ss.str().c_str());
                    }

                    {
                        skip |= ValidateMemoryTypes(*mem_info, disjoint_mem_req.memoryTypeBits, loc.dot(Field::image),
                                                    "VUID-VkBindImageMemoryInfo-pNext-01619");
                    }
                }
            }

            auto it = resources_bound.find(image_state->VkHandle());
            if (it == resources_bound.end()) {
                std::array<uint32_t, 3> bound_index = {vvl::kNoIndex32, vvl::kNoIndex32, vvl::kNoIndex32};
                bound_index[plane] = i;
                resources_bound.emplace(image_state->VkHandle(), bound_index);
            } else {
                if (it->second[plane] == vvl::kNoIndex32) {
                    it->second[plane] = i;
                } else {
                    const LogObjectList objlist(bind_info.image, bind_info.memory);
                    skip |= LogError("VUID-vkBindImageMemory2-pBindInfos-04006", objlist, loc.dot(Field::image),
                                     "is a disjoint image for plane %" PRIu32
                                     " but is being bound twice at "
                                     "pBindInfos[%" PRIu32 "]",
                                     plane, it->second[plane]);
                }
            }
        }
    }

    // Check to make sure all disjoint planes were bound
    if (!is_drm) {
        for (auto& resource : resources_bound) {
            auto image_state = Get<vvl::Image>(resource.first);
            if (!image_state || !image_state->disjoint) {
                continue;
            }
            const uint32_t total_planes = vkuFormatPlaneCount(image_state->GetFormat());
            for (uint32_t i = 0; i < total_planes; i++) {
                if (resource.second[i] == vvl::kNoIndex32) {
                    skip |= LogError("VUID-vkBindImageMemory2-pBindInfos-02858", resource.first, error_obj.location,
                                     "Plane %" PRIu32 " of the disjoint image was not bound. All %" PRIu32
                                     " planes need to be bound individually "
                                     "in separate pBindInfos in a single call.",
                                     i, total_planes);
                }
            }
        }
    }

    return skip;
}

bool CoreChecks::ValidateBindImageMemoryResource(const VkBindImageMemoryInfo& bind_info, const vvl::Image& image_state,
                                                 const vvl::DeviceMemory& memory_state, const Location& loc) const {
    bool skip = false;
    const bool bind_image_mem_2 = loc.function != Func::vkBindImageMemory;

    // Validate bound memory range information
    // if memory is exported to an AHB then the mem_info->allocationSize must be zero and this check is not needed
    if (!memory_state.IsExport() ||
        ((memory_state.export_handle_types & VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID) == 0)) {
        skip |= ValidateInsertMemoryRange(VulkanTypedHandle(bind_info.image, kVulkanObjectTypeImage), memory_state,
                                          bind_info.memoryOffset, loc);
    }

    // Validate dedicated allocation
    const VkImage dedicated_image = memory_state.GetDedicatedImage();
    if (dedicated_image != VK_NULL_HANDLE) {
        if (enabled_features.dedicatedAllocationImageAliasing) {
            auto current_image_state = Get<vvl::Image>(bind_info.image);
            auto dedicated_image_state = Get<vvl::Image>(dedicated_image);
            if ((bind_info.memoryOffset != 0) || !current_image_state ||
                (dedicated_image_state &&
                 !current_image_state->IsCreateInfoDedicatedAllocationImageAliasingCompatible(*dedicated_image_state))) {
                const char* vuid =
                    bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-memory-02629" : "VUID-vkBindImageMemory-memory-02629";
                const LogObjectList objlist(bind_info.image, bind_info.memory, dedicated_image);
                skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                                 "(%s) is a dedicated memory allocation, but VkMemoryDedicatedAllocateInfo::%s must be compatible "
                                 "with %s and memoryOffset (%" PRIu64 ") must be zero.",
                                 FormatHandle(bind_info.memory).c_str(), FormatHandle(dedicated_image).c_str(),
                                 FormatHandle(bind_info.image).c_str(), bind_info.memoryOffset);
            }
        } else {
            if ((bind_info.memoryOffset != 0) || (dedicated_image != bind_info.image)) {
                const char* vuid =
                    bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-memory-02628" : "VUID-vkBindImageMemory-memory-02628";
                const LogObjectList objlist(bind_info.image, bind_info.memory, dedicated_image);
                skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                                 "(%s) is a dedicated memory allocation, but VkMemoryDedicatedAllocateInfo::%s must be the same "
                                 "image (%s) and memoryOffset (%" PRIu64 ") must be zero.",
                                 FormatHandle(bind_info.memory).c_str(), FormatHandle(dedicated_image).c_str(),
                                 FormatHandle(bind_info.image).c_str(), bind_info.memoryOffset);
            }
        }
    } else if (IsExtEnabled(extensions.vk_khr_dedicated_allocation) &&
               (image_state.create_flags & VK_IMAGE_CREATE_DISJOINT_BIT) == 0) {
        // If using Disjoint (for Multi-Planar, we need to include a VkImagePlaneMemoryRequirementsInfo) but if
        // disjoint, it can't also have dedicated allocations
        VkImageMemoryRequirementsInfo2 image_memory_requirements_info_2 = vku::InitStructHelper();
        image_memory_requirements_info_2.image = bind_info.image;
        VkMemoryDedicatedRequirements memory_dedicated_requirements = vku::InitStructHelper();
        VkMemoryRequirements2 memory_requirements = vku::InitStructHelper(&memory_dedicated_requirements);
        DispatchGetImageMemoryRequirements2Helper(api_version, device, &image_memory_requirements_info_2, &memory_requirements);

        if (memory_dedicated_requirements.requiresDedicatedAllocation) {
            const char* vuid = bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-image-01445" : "VUID-vkBindImageMemory-image-01445";
            if (dedicated_image == VK_NULL_HANDLE) {
                const LogObjectList objlist(bind_info.image, bind_info.memory);
                skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                                 "was created without a VkMemoryDedicatedAllocateInfo in the pNext chain, but "
                                 "vkGetImageMemoryRequirements2() reports "
                                 "VkMemoryDedicatedRequirements::requiresDedicatedAllocation = VK_TRUE.");
            } else if (dedicated_image != bind_info.image) {
                const LogObjectList objlist(bind_info.image, bind_info.memory);
                skip |= LogError(vuid, objlist, loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::pNext).dot(Field::image),
                                 "is %s, but VkBindImageMemoryInfo::image is %s.", FormatHandle(dedicated_image).c_str(),
                                 FormatHandle(bind_info.image).c_str());
            }
        }
    }
    const VkBuffer dedicated_buffer = memory_state.GetDedicatedBuffer();
    if (dedicated_buffer != VK_NULL_HANDLE) {
        const LogObjectList objlist(bind_info.image, bind_info.memory);
        const char* vuid = bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-memory-10926" : "VUID-vkBindImageMemory-memory-10926";
        skip |= LogError(vuid, objlist, loc.pNext(Struct::VkMemoryDedicatedAllocateInfo, Field::pNext).dot(Field::buffer),
                         "is %s (not VK_NULL_HANDLE), but VkBindImageMemoryInfo::image is %s.",
                         FormatHandle(dedicated_buffer).c_str(), FormatHandle(bind_info.image).c_str());
    }

    auto chained_flags_struct = vku::FindStructInPNextChain<VkMemoryAllocateFlagsInfo>(memory_state.allocate_info.pNext);
    const VkMemoryAllocateFlags memory_allocate_flags = chained_flags_struct ? chained_flags_struct->flags : 0;
    if (image_state.create_flags & VK_IMAGE_CREATE_DESCRIPTOR_BUFFER_CAPTURE_REPLAY_BIT_EXT) {
        if ((memory_allocate_flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT) == 0) {
            const char* vuid = bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-image-08113" : "VUID-vkBindImageMemory-image-08113";
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError(vuid, objlist, loc.dot(Field::image),
                             "was created with the VK_IMAGE_CREATE_DESCRIPTOR_BUFFER_CAPTURE_REPLAY_BIT_EXT bit set, "
                             "but the bound memory was allocated with %s and needs "
                             "VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT.",
                             string_VkMemoryAllocateFlags(memory_allocate_flags).c_str());
        }
        if ((memory_allocate_flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT) == 0) {
            const char* vuid = bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-image-09202" : "VUID-vkBindImageMemory-image-09202";
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError(vuid, objlist, loc.dot(Field::image),
                             "was created with the VK_IMAGE_CREATE_DESCRIPTOR_BUFFER_CAPTURE_REPLAY_BIT_EXT bit set, "
                             "but the bound memory was allocated with %s and needs "
                             "VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT.",
                             string_VkMemoryAllocateFlags(memory_allocate_flags).c_str());
        }
    }

    // Validate export memory handles
    if (memory_state.IsExport()) {
        VkPhysicalDeviceImageDrmFormatModifierInfoEXT drm_format_modifier = vku::InitStructHelper();
        drm_format_modifier.sharingMode = image_state.GetSharingMode();
        drm_format_modifier.queueFamilyIndexCount = image_state.GetQueueFamilyIndexCount();
        drm_format_modifier.pQueueFamilyIndices = image_state.GetQueueFamilyIndices();
        VkPhysicalDeviceExternalImageFormatInfo external_info = vku::InitStructHelper();

        VkPhysicalDeviceImageFormatInfo2 image_format_info = image_state.GetImageFormatInfo2();

        // TODO - Want to use vvl::PnextChainExtract, but would need to cleanup (and test) rest of how we add the other
        // pNext here
        VkImageFormatListCreateInfo format_list = vku::InitStructHelper();
        if (auto original_format_list = vku::FindStructInPNextChain<VkImageFormatListCreateInfo>(image_state.GetPNext())) {
            format_list.pViewFormats = original_format_list->pViewFormats;
            format_list.viewFormatCount = original_format_list->viewFormatCount;
            vvl::PnextChainAdd(&image_format_info, &format_list);
        }
        VkImageStencilUsageCreateInfo stencil_usage = vku::InitStructHelper();
        if (auto original_stencil_usage = vku::FindStructInPNextChain<VkImageStencilUsageCreateInfo>(image_state.GetPNext())) {
            stencil_usage.stencilUsage = original_stencil_usage->stencilUsage;
            vvl::PnextChainAdd(&image_format_info, &stencil_usage);
        }
        VkPhysicalDeviceImageViewImageFormatInfoEXT image_view_format = vku::InitStructHelper();
        if (auto original_image_view_format =
                vku::FindStructInPNextChain<VkPhysicalDeviceImageViewImageFormatInfoEXT>(image_state.GetPNext())) {
            image_view_format.imageViewType = original_image_view_format->imageViewType;
            vvl::PnextChainAdd(&image_format_info, &image_view_format);
        }

        // Add last as the Lambda will add to this
        vvl::PnextChainAdd(&image_format_info, &external_info);

        VkExternalImageFormatProperties external_properties = vku::InitStructHelper();
        VkImageFormatProperties2 image_properties = vku::InitStructHelper(&external_properties);
        bool export_supported = true;

        auto validate_export_handle_types = [&](VkExternalMemoryHandleTypeFlagBits flag) {
            external_info.handleType = flag;
            external_info.pNext = NULL;
            if (image_state.GetTiling() == VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT) {
                VkImageDrmFormatModifierPropertiesEXT drm_modifier_properties = vku::InitStructHelper();
                auto result = DispatchGetImageDrmFormatModifierPropertiesEXT(device, bind_info.image, &drm_modifier_properties);
                if (result == VK_SUCCESS) {
                    external_info.pNext = &drm_format_modifier;
                    drm_format_modifier.drmFormatModifier = drm_modifier_properties.drmFormatModifier;
                }
            }
            auto result = DispatchGetPhysicalDeviceImageFormatProperties2Helper(api_version, physical_device, &image_format_info,
                                                                                &image_properties);
            if (result != VK_SUCCESS) {
                export_supported = false;
                const LogObjectList objlist(bind_info.image, bind_info.memory);
                skip |= LogError("VUID-VkExportMemoryAllocateInfo-handleTypes-09860", objlist, loc,
                                 "The handle type (%s) specified by the memory's VkExportMemoryAllocateInfo, and the "
                                 "VkImageCreateInfo\n%s"
                                 "is not a supported combination of parameters. "
                                 "vkGetPhysicalDeviceImageFormatProperties2 returned back %s.",
                                 string_VkExternalMemoryHandleTypeFlagBits(flag),
                                 string_VkPhysicalDeviceImageFormatInfo2(image_format_info).c_str(), string_VkResult(result));
                return;  // this exits lambda, not parent function
            }
            const auto external_features = external_properties.externalMemoryProperties.externalMemoryFeatures;
            if ((external_features & VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT) == 0) {
                export_supported = false;
                const LogObjectList objlist(bind_info.image, bind_info.memory);
                skip |= LogError("VUID-VkExportMemoryAllocateInfo-handleTypes-09860", objlist, loc.dot(Field::memory),
                                 "(%s) has VkExportMemoryAllocateInfo::handleTypes with the %s "
                                 "flag set, which does not support VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT with the "
                                 "VkImageCreateInfo\n%s",
                                 FormatHandle(bind_info.memory).c_str(), string_VkExternalMemoryHandleTypeFlagBits(flag),
                                 string_VkPhysicalDeviceImageFormatInfo2(image_format_info).c_str());
            }
            if ((external_features & VK_EXTERNAL_MEMORY_FEATURE_DEDICATED_ONLY_BIT) != 0) {
                const LogObjectList objlist(bind_info.image, bind_info.memory);
                skip |= LogError("VUID-VkMemoryAllocateInfo-pNext-00639", objlist, loc.dot(Field::memory),
                                 "(%s) has VkExportMemoryAllocateInfo::handleTypes with the %s "
                                 "flag set, which requires dedicated allocation for the VkImageCreateInfo\n%s"
                                 "but the memory is allocated without dedicated allocation support.",
                                 FormatHandle(bind_info.memory).c_str(), string_VkExternalMemoryHandleTypeFlagBits(flag),
                                 string_VkPhysicalDeviceImageFormatInfo2(image_format_info).c_str());
            }
        };
        // Dedicated allocations were already checked during vkAllocateMemory
        if (!memory_state.IsDedicatedImage()) {
            IterateFlags<VkExternalMemoryHandleTypeFlagBits>(memory_state.export_handle_types, validate_export_handle_types);

            // The types of external memory handles must be compatible
            const auto compatible_types = external_properties.externalMemoryProperties.compatibleHandleTypes;
            if (export_supported && (memory_state.export_handle_types & compatible_types) != memory_state.export_handle_types) {
                const LogObjectList objlist(bind_info.image, bind_info.memory);
                skip |= LogError("VUID-VkExportMemoryAllocateInfo-handleTypes-09860", objlist, loc.dot(Field::memory),
                                 "(%s) has VkExportMemoryAllocateInfo::handleTypes (%s) that are not "
                                 "reported as compatible by vkGetPhysicalDeviceImageFormatProperties2 with VkImageCreateInfo\n%s",
                                 FormatHandle(bind_info.memory).c_str(),
                                 string_VkExternalMemoryHandleTypeFlags(memory_state.export_handle_types).c_str(),
                                 string_VkPhysicalDeviceImageFormatInfo2(image_format_info).c_str());
            }
        }

        // Check if the memory meets the image's external memory requirements
        if ((memory_state.export_handle_types & image_state.external_memory_handle_types) == 0) {
            const char* vuid = bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-memory-02728" : "VUID-vkBindImageMemory-memory-02728";
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                             "(%s) has an external handleType of %s which does not include at least "
                             "one handle from VkImage (%s) handleType %s.",
                             FormatHandle(bind_info.memory).c_str(),
                             string_VkExternalMemoryHandleTypeFlags(memory_state.export_handle_types).c_str(),
                             FormatHandle(bind_info.image).c_str(),
                             string_VkExternalMemoryHandleTypeFlags(image_state.external_memory_handle_types).c_str());
        }
    }

    // Validate import memory handles
    if (memory_state.IsImportAHB()) {
        skip |=
            ValidateImageImportedHandleANDROID(image_state.external_memory_handle_types, bind_info.memory, bind_info.image, loc);
    } else if (memory_state.IsImport()) {
        if ((memory_state.import_handle_type.value() & image_state.external_memory_handle_types) == 0) {
            const char* vuid = bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-memory-02989" : "VUID-vkBindImageMemory-memory-02989";
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                             "(%s) was created with an import operation with handleType of %s "
                             "which is not set in the VkImage (%s) VkExternalMemoryImageCreateInfo::handleTypes (%s)",
                             FormatHandle(bind_info.memory).c_str(),
                             string_VkExternalMemoryHandleTypeFlagBits(memory_state.import_handle_type.value()),
                             FormatHandle(bind_info.image).c_str(),
                             string_VkExternalMemoryHandleTypeFlags(image_state.external_memory_handle_types).c_str());
        }
        // Check if image can be bound to memory imported from specific handle type
        if (!HasExternalMemoryImportSupport(image_state, memory_state.import_handle_type.value())) {
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError(GetImportSupportVuid(memory_state), objlist, loc.dot(Field::memory),
                             "(%s) was imported from handleType %s but VkExternalImageFormatProperties does not report "
                             "it as importable.",
                             FormatHandle(bind_info.memory).c_str(),
                             string_VkExternalMemoryHandleTypeFlagBits(memory_state.import_handle_type.value()));
        }
    }

    // Validate mix of protected buffer and memory
    if (!image_state.unprotected && memory_state.unprotected) {
        const char* vuid = bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-None-01901" : "VUID-vkBindImageMemory-None-01901";
        const LogObjectList objlist(bind_info.image, bind_info.memory);
        skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                         "(%s) was not created with protected memory but the VkImage (%s) was "
                         "set to use protected memory.",
                         FormatHandle(bind_info.memory).c_str(), FormatHandle(bind_info.image).c_str());
    } else if (image_state.unprotected && !memory_state.unprotected) {
        const char* vuid = bind_image_mem_2 ? "VUID-VkBindImageMemoryInfo-None-01902" : "VUID-vkBindImageMemory-None-01902";
        const LogObjectList objlist(bind_info.image, bind_info.memory);
        skip |= LogError(vuid, objlist, loc.dot(Field::memory),
                         "(%s) was created with protected memory but the VkImage (%s) was not "
                         "set to use protected memory.",
                         FormatHandle(bind_info.memory).c_str(), FormatHandle(bind_info.image).c_str());
    }

    return skip;
}

bool CoreChecks::ValidateBindImagePlaneMemoryInfo(const VkBindImageMemoryInfo& bind_info,
                                                  const VkBindImagePlaneMemoryInfo& plane_info, const vvl::Image& image_state,
                                                  const Location& loc) const {
    bool skip = false;

    if (!image_state.disjoint) {
        const LogObjectList objlist(bind_info.image, bind_info.memory);
        skip |= LogError("VUID-VkBindImageMemoryInfo-pNext-01618", objlist, loc.dot(Field::image),
                         "(%s) is not created with VK_IMAGE_CREATE_DISJOINT_BIT, but pNext contains VkBindImagePlaneMemoryInfo.",
                         FormatHandle(bind_info.image).c_str());
    }

    // Make sure planeAspect is only a single, valid plane
    const VkFormat image_format = image_state.GetFormat();
    const VkImageAspectFlags aspect = plane_info.planeAspect;
    const VkImageTiling image_tiling = image_state.GetTiling();

    if ((image_tiling == VK_IMAGE_TILING_LINEAR) || (image_tiling == VK_IMAGE_TILING_OPTIMAL)) {
        if (vkuFormatIsMultiplane(image_format) && !IsOnlyOneValidPlaneAspect(image_format, aspect)) {
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError("VUID-VkBindImagePlaneMemoryInfo-planeAspect-02283", objlist,
                             loc.pNext(Struct::VkBindImagePlaneMemoryInfo, Field::planeAspect), "is %s but that is invalid for %s.",
                             string_VkImageAspectFlags(aspect).c_str(), string_VkFormat(image_format));
        }
    } else if (image_tiling == VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT) {
        // TODO - Need to also check if lower then drmFormatModifierPlaneCount
        if (CountSetBits(aspect) > 1 ||
            !IsValueIn(VkImageAspectFlagBits(aspect),
                       {VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT, VK_IMAGE_ASPECT_MEMORY_PLANE_1_BIT_EXT,
                        VK_IMAGE_ASPECT_MEMORY_PLANE_2_BIT_EXT, VK_IMAGE_ASPECT_MEMORY_PLANE_3_BIT_EXT})) {
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError("VUID-VkBindImagePlaneMemoryInfo-planeAspect-02284", objlist,
                             loc.pNext(Struct::VkBindImagePlaneMemoryInfo, Field::planeAspect), "is %s but that is invalid for %s.",
                             string_VkImageAspectFlags(aspect).c_str(), string_VkFormat(image_format));
        }
    }

    return skip;
}

bool CoreChecks::ValidateBindImageMemorySwapchainInfo(const VkBindImageMemoryInfo& bind_info, const vvl::Image& image_state,
                                                      const vvl::DeviceMemory* memory_state, const Location& loc) const {
    bool skip = false;

    if (const auto swapchain_info = vku::FindStructInPNextChain<VkBindImageMemorySwapchainInfoKHR>(bind_info.pNext)) {
        if (bind_info.memory != VK_NULL_HANDLE) {
            skip |= LogError("VUID-VkBindImageMemoryInfo-pNext-01631", bind_info.image, loc.dot(Field::memory),
                             "(%s) is not VK_NULL_HANDLE.", FormatHandle(bind_info.memory).c_str());
        }
        if (image_state.create_from_swapchain != swapchain_info->swapchain) {
            const LogObjectList objlist(bind_info.image, image_state.create_from_swapchain, swapchain_info->swapchain);
            // VU being worked on https://gitlab.khronos.org/vulkan/vulkan/-/merge_requests/5078
            skip |=
                LogError("UNASSIGNED-CoreValidation-BindImageMemory-Swapchain", objlist, loc.dot(Field::image),
                         "(%s) is created by %s, but the image is bound by %s. The image should be created and bound by the same "
                         "swapchain",
                         FormatHandle(bind_info.image).c_str(), FormatHandle(image_state.create_from_swapchain).c_str(),
                         FormatHandle(swapchain_info->swapchain).c_str());
        }
        if (auto swapchain_state = Get<vvl::Swapchain>(swapchain_info->swapchain)) {
            if (swapchain_state->images.size() <= swapchain_info->imageIndex) {
                const LogObjectList objlist(bind_info.image, swapchain_info->swapchain);
                skip |= LogError("VUID-VkBindImageMemorySwapchainInfoKHR-imageIndex-01644", objlist,
                                 loc.pNext(Struct::VkBindImageMemorySwapchainInfoKHR, Field::swapchain),
                                 "imageIndex (%" PRIu32 ") is out of bounds of %s images (size: %zu)", swapchain_info->imageIndex,
                                 FormatHandle(swapchain_info->swapchain).c_str(), swapchain_state->images.size());
            } else if (swapchain_state->create_info.flags & VK_SWAPCHAIN_CREATE_DEFERRED_MEMORY_ALLOCATION_BIT_EXT) {
                if (!swapchain_state->images[swapchain_info->imageIndex].ever_acquired) {
                    const LogObjectList objlist(bind_info.image, swapchain_info->swapchain);
                    skip |= LogError("VUID-VkBindImageMemorySwapchainInfoKHR-swapchain-07756", objlist,
                                     loc.pNext(Struct::VkBindImageMemorySwapchainInfoKHR, Field::swapchain),
                                     "was created with VK_SWAPCHAIN_CREATE_DEFERRED_MEMORY_ALLOCATION_BIT_EXT but "
                                     "imageIndex (%" PRIu32 ") has never been acquired",
                                     swapchain_info->imageIndex);
                }
            }
        }
    } else {
        if (image_state.create_from_swapchain) {
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError("VUID-VkBindImageMemoryInfo-image-01630", objlist, loc,
                             "pNext doesn't include VkBindImageMemorySwapchainInfoKHR.\n%s",
                             PrintPNextChain(Struct::VkBindImageMemoryInfo, bind_info.pNext).c_str());
        }
        if (!memory_state) {
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError("VUID-VkBindImageMemoryInfo-pNext-01632", objlist, loc.dot(Field::memory),
                             "(%s) is not a valid VkDeviceMemory handle.", FormatHandle(bind_info.memory).c_str());
        }
    }

    return skip;
}

bool CoreChecks::ValidateBindImageMemoryDeviceGroupInfo(const VkBindImageMemoryInfo& bind_info, const vvl::Image* image_state,
                                                        const Location& loc) const {
    bool skip = false;
    if (const auto bind_image_memory_device_group =
            vku::FindStructInPNextChain<VkBindImageMemoryDeviceGroupInfo>(bind_info.pNext)) {
        if (bind_image_memory_device_group->deviceIndexCount > 0 &&
            bind_image_memory_device_group->splitInstanceBindRegionCount > 0) {
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError("VUID-VkBindImageMemoryDeviceGroupInfo-deviceIndexCount-01633", objlist, loc,
                             "VkBindImageMemoryDeviceGroupInfo has both deviceIndexCount (%" PRIu32
                             ") and splitInstanceBindRegionCount (%" PRIu32 ") greater than 0.",
                             bind_image_memory_device_group->deviceIndexCount,
                             bind_image_memory_device_group->splitInstanceBindRegionCount);
        }
        if (bind_image_memory_device_group->deviceIndexCount != 0 &&
            bind_image_memory_device_group->deviceIndexCount != device_state->device_group_create_info.physicalDeviceCount &&
            device_state->device_group_create_info.physicalDeviceCount > 0) {
            const LogObjectList objlist(bind_info.image, bind_info.memory);
            skip |= LogError("VUID-VkBindImageMemoryDeviceGroupInfo-deviceIndexCount-01634", objlist,
                             loc.pNext(Struct::VkBindImageMemoryDeviceGroupInfo, Field::deviceIndexCount),
                             "is %" PRIu32 ", but the number of physical devices in the logical device is %" PRIu32 ".",
                             bind_image_memory_device_group->deviceIndexCount,
                             device_state->device_group_create_info.physicalDeviceCount);
        }

        if (image_state && bind_image_memory_device_group->splitInstanceBindRegionCount != 0) {
            if (!(image_state->create_flags & VK_IMAGE_CREATE_SPLIT_INSTANCE_BIND_REGIONS_BIT)) {
                const LogObjectList objlist(bind_info.image, bind_info.memory);
                skip |=
                    LogError("VUID-VkBindImageMemoryInfo-pNext-01627", objlist,
                             loc.pNext(Struct::VkBindImageMemoryDeviceGroupInfo, Field::splitInstanceBindRegionCount),
                             "(%" PRIu32
                             ") is not 0 and %s is not created with "
                             "VK_IMAGE_CREATE_SPLIT_INSTANCE_BIND_REGIONS_BIT.",
                             bind_image_memory_device_group->splitInstanceBindRegionCount, FormatHandle(bind_info.image).c_str());
            }
            uint32_t phy_dev_square = 1;
            if (device_state->device_group_create_info.physicalDeviceCount > 0) {
                phy_dev_square = device_state->device_group_create_info.physicalDeviceCount *
                                 device_state->device_group_create_info.physicalDeviceCount;
            }
            if (bind_image_memory_device_group->splitInstanceBindRegionCount != phy_dev_square) {
                const LogObjectList objlist(bind_info.image, bind_info.memory);
                skip |= LogError(
                    "VUID-VkBindImageMemoryDeviceGroupInfo-splitInstanceBindRegionCount-01636", objlist,
                    loc.pNext(Struct::VkBindImageMemoryDeviceGroupInfo, Field::splitInstanceBindRegionCount),
                    "(%" PRIu32
                    ") is not 0 and different from the number of physical devices in the logical device squared (%" PRIu32 ").",
                    bind_image_memory_device_group->splitInstanceBindRegionCount, phy_dev_square);
            }
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateBindImageMemory(VkDevice device, VkImage image, VkDeviceMemory memory, VkDeviceSize memoryOffset,
                                                const ErrorObject& error_obj) const {
    bool skip = false;
    if (auto image_state = Get<vvl::Image>(image)) {
        // Checks for no disjoint bit
        if (image_state->disjoint == true) {
            const LogObjectList objlist(image, memory);
            skip |= LogError("VUID-vkBindImageMemory-image-01608", objlist, error_obj.location.dot(Field::image),
                             "was created with the VK_IMAGE_CREATE_DISJOINT_BIT (need to use vkBindImageMemory2).");
        }
    }

    VkBindImageMemoryInfo bind_info = vku::InitStructHelper();
    bind_info.image = image;
    bind_info.memory = memory;
    bind_info.memoryOffset = memoryOffset;
    skip |= ValidateBindImageMemory(1, &bind_info, error_obj);
    return skip;
}

void CoreChecks::PostCallRecordBindImageMemory(VkDevice device, VkImage image, VkDeviceMemory memory, VkDeviceSize memoryOffset,
                                               const RecordObject& record_obj) {
    if (record_obj.result != VK_SUCCESS) {
        return;
    }

    if (auto image_state = Get<vvl::Image>(image)) {
        image_state->SetInitialLayoutMap();
    }
}

bool CoreChecks::PreCallValidateBindImageMemory2(VkDevice device, uint32_t bindInfoCount, const VkBindImageMemoryInfo* pBindInfos,
                                                 const ErrorObject& error_obj) const {
    return ValidateBindImageMemory(bindInfoCount, pBindInfos, error_obj);
}

void CoreChecks::PostCallRecordBindImageMemory2(VkDevice device, uint32_t bindInfoCount, const VkBindImageMemoryInfo* pBindInfos,
                                                const RecordObject& record_obj) {
    // Don't check |record_obj.result| as some binds might still be valid
    for (uint32_t i = 0; i < bindInfoCount; i++) {
        if (auto image_state = Get<vvl::Image>(pBindInfos[i].image)) {
            // Need to protect if some VkBindMemoryStatus are not VK_SUCCESS
            if (!image_state->HasBeenBound()) continue;

            image_state->SetInitialLayoutMap();
        }
    }
}

bool CoreChecks::PreCallValidateBindImageMemory2KHR(VkDevice device, uint32_t bindInfoCount,
                                                    const VkBindImageMemoryInfo* pBindInfos, const ErrorObject& error_obj) const {
    return PreCallValidateBindImageMemory2(device, bindInfoCount, pBindInfos, error_obj);
}

void CoreChecks::PostCallRecordBindImageMemory2KHR(VkDevice device, uint32_t bindInfoCount, const VkBindImageMemoryInfo* pBindInfos,
                                                   const RecordObject& record_obj) {
    PostCallRecordBindImageMemory2(device, bindInfoCount, pBindInfos, record_obj);
}

bool CoreChecks::ValidateBufferSparseMemoryBindAlignments(const VkSparseMemoryBind& bind, const vvl::Buffer& buffer,
                                                          const Location& bind_loc, const Location& buffer_bind_info_loc) const {
    bool skip = false;

    if (!IsIntegerMultipleOf(bind.resourceOffset, buffer.requirements.alignment)) {
        const LogObjectList objlist(bind.memory, buffer.Handle());
        skip |=
            LogError("VUID-VkSparseMemoryBind-resourceOffset-09491", objlist, buffer_bind_info_loc.dot(Field::buffer),
                     "(%s) is being bound, but %s.resourceOffset (%" PRIu64
                     ") is not a multiple of required memory alignment (%" PRIu64 ").",
                     FormatHandle(buffer).c_str(), bind_loc.Fields().c_str(), bind.resourceOffset, buffer.requirements.alignment);
    }

    if (!IsIntegerMultipleOf(bind.memoryOffset, buffer.requirements.alignment)) {
        const LogObjectList objlist(bind.memory, buffer.Handle());
        skip |= LogError("VUID-VkSparseMemoryBind-resourceOffset-09491", objlist, buffer_bind_info_loc.dot(Field::buffer),
                         "(%s) is being bound, but %s.memoryOffset (%" PRIu64
                         ") is not a multiple of required memory alignment (%" PRIu64 ").",
                         FormatHandle(buffer).c_str(), bind_loc.Fields().c_str(), bind.memoryOffset, buffer.requirements.alignment);
    }

    if (!IsIntegerMultipleOf(bind.size, buffer.requirements.alignment)) {
        const LogObjectList objlist(bind.memory, buffer.Handle());
        skip |=
            LogError("VUID-VkSparseMemoryBind-resourceOffset-09491", objlist, buffer_bind_info_loc.dot(Field::buffer),
                     "(%s) is being bound, but %s.size (%" PRIu64 ") is not a multiple of required memory alignment (%" PRIu64 ").",
                     FormatHandle(buffer).c_str(), bind_loc.Fields().c_str(), bind.size, buffer.requirements.alignment);
    }

    return skip;
}

bool CoreChecks::ValidateImageSparseMemoryBindAlignments(const VkSparseMemoryBind& bind, const vvl::Image& image,
                                                         const Location& bind_loc, const Location& image_bind_info_loc) const {
    bool skip = false;

    if (!IsIntegerMultipleOf(bind.resourceOffset, image.requirements[0].alignment)) {
        const LogObjectList objlist(bind.memory, image.Handle());
        skip |=
            LogError("VUID-VkSparseMemoryBind-resourceOffset-09492", objlist, image_bind_info_loc.dot(Field::image),
                     "(%s) is being bound, but %s.resourceOffset (%" PRIu64
                     ") is not a multiple of required memory alignment (%" PRIu64 ").",
                     FormatHandle(image).c_str(), bind_loc.Fields().c_str(), bind.resourceOffset, image.requirements[0].alignment);
    }

    if (!IsIntegerMultipleOf(bind.memoryOffset, image.requirements[0].alignment)) {
        const LogObjectList objlist(bind.memory, image.Handle());
        skip |= LogError(
            "VUID-VkSparseMemoryBind-resourceOffset-09492", objlist, image_bind_info_loc.dot(Field::image),
            "(%s) is being bound, but %s.memoryOffset (%" PRIu64 ") is not a multiple of required memory alignment (%" PRIu64 ").",
            FormatHandle(image).c_str(), bind_loc.Fields().c_str(), bind.memoryOffset, image.requirements[0].alignment);
    }

    return skip;
}

bool CoreChecks::ValidateSparseMemoryBind(const VkSparseMemoryBind& bind, const VkMemoryRequirements& requirements,
                                          VkDeviceSize resource_size, VkExternalMemoryHandleTypeFlags external_handle_types,
                                          const VulkanTypedHandle& resource_handle, const Location& loc) const {
    bool skip = false;
    if (auto memory_state = Get<vvl::DeviceMemory>(bind.memory)) {
        if (!((uint32_t(1) << memory_state->allocate_info.memoryTypeIndex) & requirements.memoryTypeBits)) {
            const LogObjectList objlist(bind.memory, resource_handle);
            skip |= LogError("VUID-VkSparseMemoryBind-memory-01096", objlist, loc.dot(Field::memory),
                             "has a type index (%" PRIu32 ") that is not among the allowed types mask (0x%" PRIX32
                             ") for this resource.",
                             memory_state->allocate_info.memoryTypeIndex, requirements.memoryTypeBits);
        }

        if (!IsIntegerMultipleOf(bind.memoryOffset, requirements.alignment)) {
            const LogObjectList objlist(bind.memory, resource_handle);
            skip |= LogError("VUID-VkSparseMemoryBind-memory-01096", objlist, loc.dot(Field::memoryOffset),
                             "(%" PRIu64 ") is not a multiple of required memory alignment (%" PRIu64 ")", bind.memoryOffset,
                             requirements.alignment);
        }

        if (phys_dev_mem_props.memoryTypes[memory_state->allocate_info.memoryTypeIndex].propertyFlags &
            VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT) {
            const LogObjectList objlist(bind.memory, resource_handle);
            skip |= LogError("VUID-VkSparseMemoryBind-memory-01097", objlist, loc.dot(Field::memory),
                             "type has VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT bit set.");
        }

        if (bind.memoryOffset >= memory_state->allocate_info.allocationSize) {
            const LogObjectList objlist(bind.memory, resource_handle);
            skip |= LogError("VUID-VkSparseMemoryBind-memoryOffset-01101", objlist, loc.dot(Field::memoryOffset),
                             "(%" PRIu64 ") must be less than the size of memory (%" PRIu64 ")", bind.memoryOffset,
                             memory_state->allocate_info.allocationSize);
        }

        if ((memory_state->allocate_info.allocationSize - bind.memoryOffset) < bind.size) {
            const LogObjectList objlist(bind.memory, resource_handle);
            skip |= LogError("VUID-VkSparseMemoryBind-size-01102", objlist, loc.dot(Field::size),
                             "(%" PRIu64 ") must be less than or equal to the size of memory (%" PRIu64
                             ") minus memoryOffset (%" PRIu64 ").",
                             bind.size, memory_state->allocate_info.allocationSize, bind.memoryOffset);
        }

        if (memory_state->IsExport()) {
            if (!(memory_state->export_handle_types & external_handle_types)) {
                const LogObjectList objlist(bind.memory, resource_handle);
                skip |= LogError("VUID-VkSparseMemoryBind-memory-02730", objlist,
                                 loc.dot(Field::memory).pNext(Struct::VkExportMemoryAllocateInfo).dot(Field::handleTypes),
                                 "is %s, but the external handle types specified in resource are %s.",
                                 string_VkExternalMemoryHandleTypeFlags(memory_state->export_handle_types).c_str(),
                                 string_VkExternalMemoryHandleTypeFlags(external_handle_types).c_str());
            }
        }

        if (memory_state->IsImport()) {
            if (!(*memory_state->import_handle_type & external_handle_types)) {
                const LogObjectList objlist(bind.memory, resource_handle);
                skip |= LogError("VUID-VkSparseMemoryBind-memory-02731", objlist, loc.dot(Field::memory),
                                 "was created with memory import operation, with handle type %s, but the external handle types "
                                 "specified in resource are %s.",
                                 string_VkExternalMemoryHandleTypeFlagBits(*memory_state->import_handle_type),
                                 string_VkExternalMemoryHandleTypeFlags(external_handle_types).c_str());
            }
        }
    }

    if (bind.size <= 0) {
        const LogObjectList objlist(bind.memory, resource_handle);
        skip |= LogError("VUID-VkSparseMemoryBind-size-01098", objlist, loc.dot(Field::size),
                         "(%" PRIu64 ") must be greater than 0.", bind.size);
    }

    if (resource_size <= bind.resourceOffset) {
        const LogObjectList objlist(bind.memory, resource_handle);
        skip |=
            LogError("VUID-VkSparseMemoryBind-resourceOffset-01099", objlist, loc.dot(Field::resourceOffset),
                     "(%" PRIu64 ") must be less than the size of the resource (%" PRIu64 ").", bind.resourceOffset, resource_size);
    }

    if ((resource_size - bind.resourceOffset) < bind.size) {
        const LogObjectList objlist(bind.memory, resource_handle);
        skip |= LogError("VUID-VkSparseMemoryBind-size-01100", objlist, loc.dot(Field::size),
                         "(%" PRIu64 ") must be less than or equal to the size of the resource (%" PRIu64
                         ") minus resourceOffset (%" PRIu64 ").",
                         bind.size, resource_size, bind.resourceOffset);
    }

    return skip;
}

bool CoreChecks::ValidateImageSubresourceSparseImageMemoryBind(vvl::Image const& image_state, VkImageSubresource const& subresource,
                                                               const Location& bind_loc, const Location& subresource_loc) const {
    bool skip = false;
    skip |= ValidateImageAspectMask(image_state.VkHandle(), image_state.GetFormat(), subresource.aspectMask, image_state.disjoint,
                                    bind_loc, "VUID-VkSparseImageMemoryBindInfo-subresource-01106");

    if (subresource.mipLevel >= image_state.GetMipLevels()) {
        skip |=
            LogError("VUID-VkSparseImageMemoryBindInfo-subresource-01722", image_state.Handle(),
                     subresource_loc.dot(Field::mipLevel), "(%" PRIu32 ") is not less than mipLevels (%" PRIu32 ") of %s.image.",
                     subresource.mipLevel, image_state.GetMipLevels(), bind_loc.Fields().c_str());
    }

    if (subresource.arrayLayer >= image_state.GetArrayLayers()) {
        skip |= LogError("VUID-VkSparseImageMemoryBindInfo-subresource-01723", image_state.Handle(),
                         subresource_loc.dot(Field::arrayLayer),
                         "(%" PRIu32 ") is not less than arrayLayers (%" PRIu32 ") of %s.image.", subresource.arrayLayer,
                         image_state.GetArrayLayers(), bind_loc.Fields().c_str());
    }

    return skip;
}

bool CoreChecks::ValidateSparseImageOpaqueMetadataBind(vvl::Image const& image_state, VkSparseMemoryBind const& bind,
                                                       const Location& bind_loc) const {
    bool skip = false;

    if ((bind.flags & VK_SPARSE_MEMORY_BIND_METADATA_BIT) == 0) {
        return skip;
    }

    const VkSparseImageMemoryRequirements* metadata_requirements = nullptr;
    for (const auto& requirements : image_state.sparse_requirements) {
        if (requirements.formatProperties.aspectMask & VK_IMAGE_ASPECT_METADATA_BIT) {
            metadata_requirements = &requirements;
            break;
        }
    }
    if (!metadata_requirements) {
        return skip;  // The image has no metadata aspect, so there is no mip tail region
    }

    // Without VK_SPARSE_IMAGE_FORMAT_SINGLE_MIPTAIL_BIT each array layer gets its own mip tail |imageMipTailStride| apart
    const bool single_mip_tail = (metadata_requirements->formatProperties.flags & VK_SPARSE_IMAGE_FORMAT_SINGLE_MIPTAIL_BIT) != 0;
    const uint32_t mip_tail_count = single_mip_tail ? 1u : image_state.GetArrayLayers();

    const VkDeviceSize bind_end = bind.resourceOffset + bind.size;
    for (uint32_t layer = 0; layer < mip_tail_count; layer++) {
        const VkDeviceSize mip_tail_offset =
            metadata_requirements->imageMipTailOffset + (layer * metadata_requirements->imageMipTailStride);
        const VkDeviceSize mip_tail_end = mip_tail_offset + metadata_requirements->imageMipTailSize;
        if ((bind.resourceOffset >= mip_tail_offset) && (bind_end <= mip_tail_end) && (bind_end >= bind.resourceOffset)) {
            return skip;
        }
    }

    std::stringstream valid_ranges;
    for (uint32_t layer = 0; layer < mip_tail_count; layer++) {
        const VkDeviceSize mip_tail_offset =
            metadata_requirements->imageMipTailOffset + (layer * metadata_requirements->imageMipTailStride);
        valid_ranges << "\n  [" << mip_tail_offset << ", " << (mip_tail_offset + metadata_requirements->imageMipTailSize) << ")";
    }

    skip |= LogError("VUID-VkSparseImageOpaqueMemoryBindInfo-pBinds-01103", image_state.Handle(), bind_loc,
                     "has VK_SPARSE_MEMORY_BIND_METADATA_BIT set, but the range it binds [%" PRIu64 ", %" PRIu64
                     ") is not inside the mip tail region of the metadata aspect of %s.\nThe metadata aspect mip tail "
                     "region:%s\nVkSparseImageMemoryRequirements: imageMipTailOffset = %" PRIu64 ", imageMipTailSize = %" PRIu64
                     ", imageMipTailStride = %" PRIu64 ", flags = %s",
                     bind.resourceOffset, bind_end, FormatHandle(image_state).c_str(), valid_ranges.str().c_str(),
                     metadata_requirements->imageMipTailOffset, metadata_requirements->imageMipTailSize,
                     metadata_requirements->imageMipTailStride,
                     string_VkSparseImageFormatFlags(metadata_requirements->formatProperties.flags).c_str());
    return skip;
}

// This will only be called after we are sure the image was created with VK_IMAGE_CREATE_SPARSE_RESIDENCY_BIT
bool CoreChecks::ValidateSparseImageMemoryBind(vvl::Image const* image_state, VkSparseImageMemoryBind const& bind,
                                               const Location& bind_loc, const Location& memory_loc) const {
    bool skip = false;

    if (auto const memory_state = Get<vvl::DeviceMemory>(bind.memory)) {
        // TODO: The closest one should be VUID-VkSparseImageMemoryBind-memory-01105 instead of the mentioned
        // one. We also need to check memory_bind.memory
        if (bind.memoryOffset >= memory_state->allocate_info.allocationSize) {
            skip |= LogError("VUID-VkSparseMemoryBind-memoryOffset-01101", bind.memory, bind_loc.dot(Field::memoryOffset),
                             "(%" PRIu64 ") is not less than the size (%" PRIu64 ") of memory.", bind.memoryOffset,
                             memory_state->allocate_info.allocationSize);
        }

        // TODO: We cannot validate the requirement size since there is no way
        // to calculate the size of an optimal tiled arbitrary image region (as of now).
        const VkMemoryRequirements& requirement = image_state->requirements[0];

        if (!IsIntegerMultipleOf(bind.memoryOffset, requirement.alignment)) {
            skip |= LogError("VUID-VkSparseImageMemoryBind-memory-01105", bind.memory, memory_loc.dot(Field::memoryOffset),
                             "(%" PRIu64 ") is not a multiple of the required alignment (%" PRIu64 ").", bind.memoryOffset,
                             requirement.alignment);
        }

        skip |= ValidateMemoryTypes(*memory_state.get(), requirement.memoryTypeBits, memory_loc.dot(Field::memory),
                                    "VUID-VkSparseImageMemoryBind-memory-01105");

        if (memory_state->IsExport()) {
            if (!(memory_state->export_handle_types & image_state->external_memory_handle_types)) {
                const LogObjectList objlist(bind.memory, image_state->Handle());
                skip |= LogError("VUID-VkSparseImageMemoryBind-memory-02732", objlist,
                                 memory_loc.dot(Field::memory).pNext(Struct::VkExportMemoryAllocateInfo).dot(Field::handleTypes),
                                 "is %s, but the external handle types specified in resource are %s.",
                                 string_VkExternalMemoryHandleTypeFlags(memory_state->export_handle_types).c_str(),
                                 string_VkExternalMemoryHandleTypeFlags(image_state->external_memory_handle_types).c_str());
            }
        }

        if (memory_state->IsImport()) {
            if (!(*memory_state->import_handle_type & image_state->external_memory_handle_types)) {
                const LogObjectList objlist(bind.memory, image_state->Handle());
                skip |= LogError("VUID-VkSparseImageMemoryBind-memory-02733", objlist, memory_loc.dot(Field::memory),
                                 "was created with memory import operation, with handle type %s, but the external handle types "
                                 "specified in resource are %s.",
                                 string_VkExternalMemoryHandleTypeFlagBits(*memory_state->import_handle_type),
                                 string_VkExternalMemoryHandleTypeFlags(image_state->external_memory_handle_types).c_str());
            }
        }
    }

    if (!image_state) {
        return skip;
    }

    skip |=
        ValidateImageSubresourceSparseImageMemoryBind(*image_state, bind.subresource, bind_loc, memory_loc.dot(Field::subresource));

    const VkSparseImageMemoryRequirements* requirements = nullptr;
    for (size_t memoryReqNdx = 0; memoryReqNdx < image_state->sparse_requirements.size(); ++memoryReqNdx) {
        if (image_state->sparse_requirements[memoryReqNdx].formatProperties.aspectMask & bind.subresource.aspectMask) {
            requirements = &image_state->sparse_requirements[memoryReqNdx];
            break;
        }
    }
    if (requirements) {
        VkExtent3D const& granularity = requirements->formatProperties.imageGranularity;
        if (!IsIntegerMultipleOf(bind.offset.x, granularity.width)) {
            skip |= LogError(
                "VUID-VkSparseImageMemoryBind-offset-01107", image_state->Handle(), bind_loc.dot(Field::offset).dot(Field::x),
                "(%" PRId32 ") must be a multiple of VkSparseImageFormatProperties::imageGranularity.width (%" PRIu32 ")",
                bind.offset.x, granularity.width);
        }

        if (!IsIntegerMultipleOf(bind.offset.y, granularity.height)) {
            skip |= LogError(
                "VUID-VkSparseImageMemoryBind-offset-01109", image_state->Handle(), bind_loc.dot(Field::offset).dot(Field::y),
                "(%" PRId32 ") must be a multiple of VkSparseImageFormatProperties::imageGranularity.height (%" PRIu32 ")",
                bind.offset.y, granularity.height);
        }

        if (!IsIntegerMultipleOf(bind.offset.z, granularity.depth)) {
            skip |= LogError(
                "VUID-VkSparseImageMemoryBind-offset-01111", image_state->Handle(), bind_loc.dot(Field::offset).dot(Field::z),
                "(%" PRId32 ") must be a multiple of VkSparseImageFormatProperties::imageGranularity.depth (%" PRIu32 ")",
                bind.offset.z, granularity.depth);
        }

        VkExtent3D const subresource_extent = image_state->GetMipExtentWithArrayLayers(bind.subresource);
        if (!IsIntegerMultipleOf(bind.extent.width, granularity.width) &&
            ((bind.extent.width + bind.offset.x) != subresource_extent.width)) {
            skip |= LogError(
                "VUID-VkSparseImageMemoryBind-extent-01108", image_state->Handle(), bind_loc.dot(Field::extent).dot(Field::width),
                "(%" PRIu32 ") must either be a multiple of VkSparseImageFormatProperties::imageGranularity.width (%" PRIu32
                "), or else (extent.width + offset.x) (%" PRIu32 ") must equal the width of the image subresource (%" PRIu32 ").",
                bind.extent.width, granularity.width, bind.extent.width + bind.offset.x, subresource_extent.width);
        }

        if (!IsIntegerMultipleOf(bind.extent.height, granularity.height) &&
            ((bind.extent.height + bind.offset.y) != subresource_extent.height)) {
            skip |= LogError(
                "VUID-VkSparseImageMemoryBind-extent-01110", image_state->Handle(), bind_loc.dot(Field::extent).dot(Field::height),
                "(%" PRIu32 ") must either be a multiple of VkSparseImageFormatProperties::imageGranularity.height (%" PRIu32
                "), or else (extent.height + offset.y) (%" PRIu32 ") must equal the height of the image subresource (%" PRIu32 ").",
                bind.extent.height, granularity.height, bind.extent.height + bind.offset.y, subresource_extent.height);
        }

        if (!IsIntegerMultipleOf(bind.extent.depth, granularity.depth) &&
            ((bind.extent.depth + bind.offset.z) != subresource_extent.depth)) {
            skip |= LogError(
                "VUID-VkSparseImageMemoryBind-extent-01112", image_state->Handle(), bind_loc.dot(Field::extent).dot(Field::depth),
                "(%" PRIu32 ") must either be a multiple of VkSparseImageFormatProperties::imageGranularity.depth (%" PRIu32
                "), or else (extent.depth + offset.z) (%" PRIu32 ") must equal the depth of the image subresource (%" PRIu32 ").",
                bind.extent.depth, granularity.depth, bind.extent.depth + bind.offset.z, subresource_extent.depth);
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateGetBufferDeviceAddress(VkDevice device, const VkBufferDeviceAddressInfo* pInfo,
                                                       const ErrorObject& error_obj) const {
    bool skip = false;
    const LogObjectList objlist(device, pInfo->buffer);
    if (!enabled_features.bufferDeviceAddress && !enabled_features.bufferDeviceAddressEXT) {
        skip |= LogError("VUID-vkGetBufferDeviceAddress-bufferDeviceAddress-03324", objlist, error_obj.location,
                         "The bufferDeviceAddress feature must be enabled.");
    }

    if (device_state->physical_device_count > 1 && !enabled_features.bufferDeviceAddressMultiDevice &&
        !enabled_features.bufferDeviceAddressMultiDeviceEXT) {
        skip |= LogError("VUID-vkGetBufferDeviceAddress-device-03325", objlist, error_obj.location,
                         "device was created with multiple physical devices (%" PRIu32
                         "), but the "
                         "bufferDeviceAddressMultiDevice feature was not enabled.",
                         device_state->physical_device_count);
    }

    if (auto buffer_state = Get<vvl::Buffer>(pInfo->buffer)) {
        const Location info_loc = error_obj.location.dot(Field::pInfo);
        if ((buffer_state->GetFlags() & VK_BUFFER_CREATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT) == 0) {
            skip |= ValidateMemoryIsBoundToBuffer(objlist, *buffer_state, info_loc.dot(Field::buffer),
                                                  "VUID-vkGetBufferDeviceAddress-bufferDeviceAddress-03324");
        }

        skip |= ValidateBufferUsageFlags(objlist, *buffer_state, VK_BUFFER_USAGE_2_SHADER_DEVICE_ADDRESS_BIT, true,
                                         "VUID-VkBufferDeviceAddressInfo-buffer-02601", info_loc.dot(Field::buffer));
    }

    return skip;
}

bool CoreChecks::PreCallValidateGetBufferDeviceAddressEXT(VkDevice device, const VkBufferDeviceAddressInfo* pInfo,
                                                          const ErrorObject& error_obj) const {
    return PreCallValidateGetBufferDeviceAddress(device, pInfo, error_obj);
}

bool CoreChecks::PreCallValidateGetBufferDeviceAddressKHR(VkDevice device, const VkBufferDeviceAddressInfo* pInfo,
                                                          const ErrorObject& error_obj) const {
    return PreCallValidateGetBufferDeviceAddress(device, pInfo, error_obj);
}

bool CoreChecks::PreCallValidateGetBufferOpaqueCaptureAddress(VkDevice device, const VkBufferDeviceAddressInfo* pInfo,
                                                              const ErrorObject& error_obj) const {
    bool skip = false;
    const LogObjectList objlist(device, pInfo->buffer);

    if (!enabled_features.bufferDeviceAddress || !enabled_features.bufferDeviceAddressCaptureReplay) {
        skip |= LogError("VUID-vkGetBufferOpaqueCaptureAddress-None-03326", objlist, error_obj.location,
                         "The bufferDeviceAddress and bufferDeviceAddressCaptureReplay features must be enabled.");
    }

    if (device_state->physical_device_count > 1 && !enabled_features.bufferDeviceAddressMultiDevice &&
        !enabled_features.bufferDeviceAddressMultiDeviceEXT) {
        skip |= LogError("VUID-vkGetBufferOpaqueCaptureAddress-device-03327", objlist, error_obj.location,
                         "device was created with multiple physical devices (%" PRIu32
                         "), but the "
                         "bufferDeviceAddressMultiDevice feature was not enabled.",
                         device_state->physical_device_count);
    }

    if (auto buffer_state = Get<vvl::Buffer>(pInfo->buffer)) {
        const Location info_loc = error_obj.location.dot(Field::pInfo);
        if ((buffer_state->GetFlags() & VK_BUFFER_CREATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT) == 0) {
            skip |= LogError("VUID-vkGetBufferOpaqueCaptureAddress-pInfo-10725", objlist, info_loc.dot(Field::buffer),
                             "was not created with VK_BUFFER_CREATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT.");
        }

        skip |= ValidateBufferUsageFlags(objlist, *buffer_state, VK_BUFFER_USAGE_2_SHADER_DEVICE_ADDRESS_BIT, true,
                                         "VUID-VkBufferDeviceAddressInfo-buffer-02601", info_loc.dot(Field::buffer));
    }

    return skip;
}

bool CoreChecks::PreCallValidateGetBufferOpaqueCaptureAddressKHR(VkDevice device, const VkBufferDeviceAddressInfo* pInfo,
                                                                 const ErrorObject& error_obj) const {
    return PreCallValidateGetBufferOpaqueCaptureAddress(device, pInfo, error_obj);
}

bool CoreChecks::PreCallValidateGetDeviceMemoryOpaqueCaptureAddress(VkDevice device,
                                                                    const VkDeviceMemoryOpaqueCaptureAddressInfo* pInfo,
                                                                    const ErrorObject& error_obj) const {
    bool skip = false;
    const LogObjectList objlst(device, pInfo->memory);

    if (!enabled_features.bufferDeviceAddress || !enabled_features.bufferDeviceAddressCaptureReplay) {
        skip |= LogError("VUID-vkGetDeviceMemoryOpaqueCaptureAddress-None-03334", objlst, error_obj.location,
                         "The bufferDeviceAddress and bufferDeviceAddressCaptureReplay features must be enabled.");
    }

    if (device_state->physical_device_count > 1 && !enabled_features.bufferDeviceAddressMultiDevice &&
        !enabled_features.bufferDeviceAddressMultiDeviceEXT) {
        skip |= LogError("VUID-vkGetDeviceMemoryOpaqueCaptureAddress-device-03335", objlst, error_obj.location,
                         "device was created with multiple physical devices (%" PRIu32
                         "), but the "
                         "bufferDeviceAddressMultiDevice feature was not enabled.",
                         device_state->physical_device_count);
    }

    if (auto mem_info = Get<vvl::DeviceMemory>(pInfo->memory)) {
        auto chained_flags_struct = vku::FindStructInPNextChain<VkMemoryAllocateFlagsInfo>(mem_info->allocate_info.pNext);
        if (!chained_flags_struct) {
            skip |= LogError("VUID-VkDeviceMemoryOpaqueCaptureAddressInfo-memory-03336", objlst, error_obj.location,
                             "memory was created without a VkMemoryAllocateFlagsInfo structure, which is needed as the memory must "
                             "have been allocated with both VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT and "
                             "VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT.");
        } else if ((chained_flags_struct->flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT) == 0) {
            skip |= LogError("VUID-VkDeviceMemoryOpaqueCaptureAddressInfo-memory-03336", objlst, error_obj.location,
                             "memory must have been allocated with VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT "
                             "(VkMemoryAllocateFlagsInfo::flags were %s).",
                             string_VkMemoryAllocateFlags(chained_flags_struct->flags).c_str());
        } else if ((chained_flags_struct->flags & VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT) == 0) {
            skip |= LogError("VUID-vkGetDeviceMemoryOpaqueCaptureAddress-pInfo-10727", objlst, error_obj.location,
                             "memory must have been allocated with VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_CAPTURE_REPLAY_BIT "
                             "(VkMemoryAllocateFlagsInfo::flags were %s).",
                             string_VkMemoryAllocateFlags(chained_flags_struct->flags).c_str());
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateGetDeviceMemoryOpaqueCaptureAddressKHR(VkDevice device,
                                                                       const VkDeviceMemoryOpaqueCaptureAddressInfo* pInfo,
                                                                       const ErrorObject& error_obj) const {
    return PreCallValidateGetDeviceMemoryOpaqueCaptureAddress(device, pInfo, error_obj);
}

bool CoreChecks::ValidateMemoryIsBoundToBuffer(LogObjectList objlist, const vvl::Buffer& buffer_state, const Location& buffer_loc,
                                               const char* vuid) const {
    bool skip = false;
    if (!buffer_state.sparse) {
        objlist.add(buffer_state.Handle());
        skip |= VerifyBoundMemoryIsValid(buffer_state.MemoryState(), objlist, buffer_state.Handle(), buffer_loc, vuid);
    }
    return skip;
}

// Used when only need to check a VkDeviceAddress is tied to a VkBuffer
bool CoreChecks::ValidateDeviceAddress(const Location& device_address_loc, const LogObjectList& objlist,
                                       VkDeviceAddress device_address) const {
    BufferAddressValidation<0> buffer_address_validator = {};
    return buffer_address_validator.ValidateDeviceAddress(*this, device_address_loc, objlist, device_address);
}

// Was added so VkDeviceAddressRangeEXT and VkStridedDeviceAddressRangeKHR could share 2 VUs
bool CoreChecks::ValidateDeviceAddressRange(VkDeviceAddress address, VkDeviceSize size, bool strided, const Location& loc,
                                            const LogObjectList& objlist, VkBufferUsageFlags2 usage, const char* usage_vuid,
                                            bool allow_no_buffer) const {
    bool skip = false;

    const char* vuid = kVUIDUndefined;
    if (size != 0 && address == 0) {
        vuid = strided ? "VUID-VkStridedDeviceAddressRangeKHR-size-11411" : "VUID-VkDeviceAddressRangeKHR-size-11411";
        skip |= LogError(vuid, objlist, loc.dot(Field::address), "is zero, but size is non-zero (%" PRIu64 ")", size);
    }

    vuid = strided ? "VUID-VkStridedDeviceAddressRangeKHR-address-11365" : "VUID-VkDeviceAddressRangeKHR-address-11365";
    BufferAddressValidation<1> buffer_address_validator = {
        {{{usage_vuid, [usage](const vvl::Buffer& buffer_state) { return (buffer_state.usage & usage) == 0; },
           [usage]() { return std::string("The following buffers are missing ") + string_VkBufferUsageFlags2(usage); },
           ErrorMsgBuffer::Usage}}}};

    skip |= buffer_address_validator.ValidateDeviceAddress(*this, loc.dot(Field::address), objlist, address, size, vuid,
                                                           allow_no_buffer);

    return skip;
}

bool CoreChecks::PreCallValidateBindTensorMemoryARM(VkDevice device, uint32_t bindInfoCount,
                                                    const VkBindTensorMemoryInfoARM* pBindInfos,
                                                    const ErrorObject& error_obj) const {
    bool skip = false;
    skip |= ValidateBindTensorMemoryARM(bindInfoCount, pBindInfos, error_obj);
    return skip;
}

bool CoreChecks::ValidateBindDataGraphPipelineSessionMemoryARM(const VkBindDataGraphPipelineSessionMemoryInfoARM& bind_info,
                                                               const Location& bind_info_loc) const {
    bool skip = false;
    auto session_state = Get<vvl::DataGraphPipelineSession>(bind_info.session);
    ASSERT_AND_RETURN_SKIP(session_state);
    const LogObjectList objlist(bind_info.session, bind_info.memory);

    const auto& bp_requirements = session_state->BindPointReqs();
    const auto bpr_match = std::find_if(
        bp_requirements.begin(), bp_requirements.end(),
        [bind_info](const VkDataGraphPipelineSessionBindPointRequirementARM& bpr) { return bpr.bindPoint == bind_info.bindPoint; });
    if (bpr_match == bp_requirements.end()) {
        std::ostringstream required_bindpoints;
        for (auto& bpr : bp_requirements) {
            if (!required_bindpoints.str().empty()) {
                required_bindpoints << ", ";
            }
            required_bindpoints << string_VkDataGraphPipelineSessionBindPointARM(bpr.bindPoint);
        }
        skip |= LogError("VUID-VkBindDataGraphPipelineSessionMemoryInfoARM-bindPoint-09786", objlist,
                         bind_info_loc.dot(Field::bindPoint), "(%s) was not found in the requirements (%s).",
                         string_VkDataGraphPipelineSessionBindPointARM(bind_info.bindPoint), required_bindpoints.str().c_str());
    } else {
        if (bind_info.objectIndex >= bpr_match->numObjects) {
            skip |= LogError("VUID-VkBindDataGraphPipelineSessionMemoryInfoARM-objectIndex-09805", objlist,
                             bind_info_loc.dot(Field::objectIndex),
                             "(%" PRIu32 ") is greater than or equal to numObjects (%" PRIu32 ") defined for bindPoint (%s)",
                             bind_info.objectIndex, bpr_match->numObjects,
                             string_VkDataGraphPipelineSessionBindPointARM(bind_info.bindPoint));
        }
    }

    /* no point continuing if the bindpoint isn't valid: either not found or the index will cause a buffer overrun later on */
    if (skip) {
        return true;
    }

    const auto& mem_reqs_map = session_state->MemReqsMap();
    const auto& bound_memory_map = session_state->BoundMemoryMap();
    if (bound_memory_map.find(bind_info.bindPoint) != bound_memory_map.end()) {
        for (const auto& bound_mem : bound_memory_map.at(bind_info.bindPoint)) {
            if (bound_mem.memory_state->VkHandle() == bind_info.memory) {
                skip |= LogError(
                    "VUID-VkBindDataGraphPipelineSessionMemoryInfoARM-session-09785", objlist, bind_info_loc.dot(Field::bindPoint),
                    "attempting to bind %s to %s which has already been bound to %s.", FormatHandle(bind_info.memory).c_str(),
                    FormatHandle(session_state->Handle()).c_str(), FormatHandle(bound_mem.memory_state->Handle()).c_str());
            }
        }
    }

    auto mem_info = Get<vvl::DeviceMemory>(bind_info.memory);
    ASSERT_AND_RETURN_SKIP(mem_info);
    skip |= ValidateInsertMemoryRange(VulkanTypedHandle(bind_info.session, kVulkanObjectTypeDataGraphPipelineSessionARM), *mem_info,
                                      bind_info.memoryOffset, bind_info_loc.dot(Field::memoryOffset));
    if (mem_reqs_map.find(bind_info.bindPoint) != mem_reqs_map.end()) {
        const auto& mem_reqs = mem_reqs_map.at(bind_info.bindPoint)[bind_info.objectIndex];
        skip |= ValidateMemoryTypes(*mem_info, mem_reqs.memoryTypeBits, bind_info_loc.dot(Field::session),
                                    "VUID-VkBindDataGraphPipelineSessionMemoryInfoARM-memory-09788");
        if (!IsIntegerMultipleOf(bind_info.memoryOffset, mem_reqs.alignment)) {
            skip |= LogError("VUID-VkBindDataGraphPipelineSessionMemoryInfoARM-memoryOffset-09789", objlist,
                             bind_info_loc.dot(Field::memoryOffset),
                             "(%" PRIu64 ") must be a multiple of VkMemoryRequirements::alignment (%" PRIu64
                             ")\nThe alignment is returned by calling vkGetDataGraphPipelineSessionMemoryRequirementsARM with %s",
                             bind_info.memoryOffset, mem_reqs.alignment, FormatHandle(bind_info.session).c_str());
        }
        if (mem_reqs.size > (mem_info->allocate_info.allocationSize - bind_info.memoryOffset)) {
            skip |= LogError(
                "VUID-VkBindDataGraphPipelineSessionMemoryInfoARM-size-09790", objlist, bind_info_loc.dot(Field::allocationSize),
                "(%" PRIu64 ") minus memoryOffset (%" PRIu64 ") is less than VkMemoryRequirements::size (%" PRIu64 ").",
                mem_info->allocate_info.allocationSize, bind_info.memoryOffset, mem_reqs.size);
        }
    }

    // Validate compatible protected session and memory
    if (!session_state->Unprotected() && mem_info->unprotected) {
        const char* vuid = "VUID-VkBindDataGraphPipelineSessionMemoryInfoARM-session-09791";
        skip |= LogError(vuid, objlist, bind_info_loc.dot(Field::memory),
                         "(%s) was not created with protected memory but the VkDataGraphPipelineSessionARM (%s) was "
                         "set to use protected memory.",
                         FormatHandle(bind_info.memory).c_str(), FormatHandle(bind_info.session).c_str());
    } else if (session_state->Unprotected() && !mem_info->unprotected) {
        const char* vuid = "VUID-VkBindDataGraphPipelineSessionMemoryInfoARM-session-09792";
        skip |= LogError(vuid, objlist, bind_info_loc.dot(Field::memory),
                         "(%s) was created with protected memory but the VkDataGraphPipelineSessionARM (%s) was not "
                         "set to use protected memory.",
                         FormatHandle(bind_info.memory).c_str(), FormatHandle(bind_info.session).c_str());
    }

    return skip;
}

bool CoreChecks::PreCallValidateBindDataGraphPipelineSessionMemoryARM(VkDevice device, uint32_t bindInfoCount,
                                                                      const VkBindDataGraphPipelineSessionMemoryInfoARM* pBindInfos,
                                                                      const ErrorObject& error_obj) const {
    bool skip = false;
    for (uint32_t i = 0; i < bindInfoCount; i++) {
        skip |= ValidateBindDataGraphPipelineSessionMemoryARM(pBindInfos[i], error_obj.location.dot(Field::pBindInfos, i));
    }
    return skip;
}

bool CoreChecks::PreCallValidateCmdDecompressMemoryEXT(VkCommandBuffer commandBuffer,
                                                       const VkDecompressMemoryInfoEXT* pDecompressMemoryInfoEXT,
                                                       const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);
    const LogObjectList objlist(cb_state->Handle());

    const Location memory_info_loc = error_obj.location.dot(Field::pDecompressMemoryInfoEXT);
    for (uint32_t i = 0; i < pDecompressMemoryInfoEXT->regionCount; ++i) {
        const auto& region = pDecompressMemoryInfoEXT->pRegions[i];
        const Location region_loc = memory_info_loc.dot(Field::pRegions, i);
        if (region.compressedSize > 0) {
            const VkDeviceAddress start = region.srcAddress;
            const VkDeviceSize size = region.compressedSize;

            BufferAddressValidation<1> buffer_address_validator = {
                {{{"VUID-VkDecompressMemoryRegionEXT-srcAddress-11764",
                   [](const vvl::Buffer& buffer_state) {
                       return (buffer_state.usage & VK_BUFFER_USAGE_2_MEMORY_DECOMPRESSION_BIT_EXT) == 0;
                   },
                   []() { return "The following buffers are missing VK_BUFFER_USAGE_2_MEMORY_DECOMPRESSION_BIT_EXT"; },
                   ErrorMsgBuffer::Usage}}}};

            const Location src_loc = region_loc.dot(Field::srcAddress);
            skip |= buffer_address_validator.ValidateDeviceAddress(*this, src_loc, objlist, start, size,
                                                                   "VUID-VkDecompressMemoryRegionEXT-srcAddress-07686");
        }

        if (region.decompressedSize > 0) {
            const VkDeviceAddress start = region.dstAddress;
            const VkDeviceSize size = region.decompressedSize;
            BufferAddressValidation<1> dst_range_validator = {
                {{{"VUID-VkDecompressMemoryRegionEXT-dstAddress-11765",
                   [](const vvl::Buffer& buffer_state) {
                       return (buffer_state.usage & VK_BUFFER_USAGE_2_MEMORY_DECOMPRESSION_BIT_EXT) == 0;
                   },
                   []() { return "The following buffers are missing VK_BUFFER_USAGE_2_MEMORY_DECOMPRESSION_BIT_EXT"; },
                   ErrorMsgBuffer::Usage}}}};

            const Location dst_loc = region_loc.dot(Field::dstAddress);
            skip |= dst_range_validator.ValidateDeviceAddress(*this, dst_loc, objlist, start, size,
                                                              "VUID-VkDecompressMemoryRegionEXT-dstAddress-07688");
        }
    }

    return skip;
}

bool CoreChecks::PreCallValidateCmdDecompressMemoryIndirectCountEXT(VkCommandBuffer commandBuffer,
                                                                    VkMemoryDecompressionMethodFlagsEXT decompressionMethod,
                                                                    VkDeviceAddress indirectCommandsAddress,
                                                                    VkDeviceAddress indirectCommandsCountAddress,
                                                                    uint32_t maxDecompressionCount, uint32_t stride,
                                                                    const ErrorObject& error_obj) const {
    bool skip = false;
    auto cb_state = GetRead<vvl::CommandBuffer>(commandBuffer);
    skip |= ValidateCmd(*cb_state, error_obj.location);
    const LogObjectList objlist(cb_state->Handle());

    {
        const VkDeviceSize max_range_size = static_cast<VkDeviceSize>(stride) * static_cast<VkDeviceSize>(maxDecompressionCount);
        BufferAddressValidation<2> buffer_address_validator = {
            {{{"VUID-vkCmdDecompressMemoryIndirectCountEXT-indirectCommandsAddress-07694",
               [](const vvl::Buffer& buffer_state) { return (buffer_state.usage & VK_BUFFER_USAGE_2_INDIRECT_BUFFER_BIT) == 0; },
               []() { return "The following buffers are missing VK_BUFFER_USAGE_2_INDIRECT_BUFFER_BIT"; }, ErrorMsgBuffer::Usage},

              {"VUID-vkCmdDecompressMemoryIndirectCountEXT-indirectCommandsAddress-11794",
               [indirectCommandsAddress, max_range_size](const vvl::Buffer& buffer_state) {
                   if (max_range_size == 0) return false;
                   const vvl::range<VkDeviceSize> required_range(indirectCommandsAddress, indirectCommandsAddress + max_range_size);
                   const vvl::range<VkDeviceSize> buffer_address_range = buffer_state.DeviceAddressRange();
                   return !buffer_address_range.includes(required_range);
               },
               [stride, maxDecompressionCount, max_range_size]() {
                   return "The required " + std::to_string(max_range_size) + " byte (stride [" + std::to_string(stride) +
                          "] * maxDecompressionCount [" + std::to_string(maxDecompressionCount) + "]) does not fit in any buffer";
               },
               ErrorMsgBuffer::Empty}}}};

        const Location ic_addr_loc = error_obj.location.dot(Field::indirectCommandsAddress);
        skip |=
            buffer_address_validator.ValidateDeviceAddress(*this, ic_addr_loc, objlist, indirectCommandsAddress, max_range_size);
    }

    {
        BufferAddressValidation<1> buffer_address_validator = {
            {{{"VUID-vkCmdDecompressMemoryIndirectCountEXT-indirectCommandsCountAddress-07697",
               [](const vvl::Buffer& buffer_state) { return (buffer_state.usage & VK_BUFFER_USAGE_2_INDIRECT_BUFFER_BIT) == 0; },
               []() { return "The following buffers are missing VK_BUFFER_USAGE_2_INDIRECT_BUFFER_BIT"; },
               ErrorMsgBuffer::Usage}}}};

        const Location ic_count_loc = error_obj.location.dot(Field::indirectCommandsCountAddress);
        skip |= buffer_address_validator.ValidateDeviceAddress(*this, ic_count_loc, objlist, indirectCommandsCountAddress);
    }

    return skip;
}
