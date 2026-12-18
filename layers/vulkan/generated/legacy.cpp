// *** THIS FILE IS GENERATED - DO NOT EDIT ***
// See legacy_generator.py for modifications

/***************************************************************************
 *
 * Copyright (c) 2025-2026 The Khronos Group Inc.
 * Copyright (c) 2025-2026 Valve Corporation
 * Copyright (c) 2025-2026 LunarG, Inc.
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
 ****************************************************************************/

// NOLINTBEGIN

#include "legacy.h"

namespace legacy {

bool Instance::PreCallValidateGetPhysicalDeviceFeatures(VkPhysicalDevice physicalDevice, VkPhysicalDeviceFeatures* pFeatures,
                                                        const ErrorObject& error_obj) const {
    if (reported_GetPhysicalDeviceFeatures) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_1) {
        reported_GetPhysicalDeviceFeatures = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceFeatures is a legacy command and this VkInstance was created with VK_VERSION_1_1 which "
                   "contains vkGetPhysicalDeviceFeatures2 that can be used instead.\nNOTE: Many implicit layers and libraries "
                   "(such as VMA) are known to still be using these functions. One may add \"WARNING-legacy-gpdp2\" to their VUID "
                   "Mute Message list to ignore these.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceFeatures = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceFeatures is a legacy command and this VkInstance enabled the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceFeatures2KHR that can be used "
            "instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. One may "
            "add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about this legacy "
            "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceFeatures = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceFeatures is a legacy command and this VkInstance supports the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceFeatures2KHR that can be used "
            "instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. One may "
            "add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about this legacy "
            "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.always) {
        reported_GetPhysicalDeviceFeatures = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceFeatures is a legacy command and there is now the VK_KHR_get_physical_device_properties2 "
                   "extension which contains vkGetPhysicalDeviceFeatures2KHR that can be used instead.\nNOTE: Many implicit layers "
                   "and libraries (such as VMA) are known to still be using these functions. One may add \"WARNING-legacy-gpdp2\" "
                   "to their VUID Mute Message list to ignore these.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2\nTo limit warnings by only what the "
                   "VkInstance currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Instance::PreCallValidateGetPhysicalDeviceFormatProperties(VkPhysicalDevice physicalDevice, VkFormat format,
                                                                VkFormatProperties* pFormatProperties,
                                                                const ErrorObject& error_obj) const {
    if (reported_GetPhysicalDeviceFormatProperties) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_1) {
        reported_GetPhysicalDeviceFormatProperties = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceFormatProperties is a legacy command and this VkInstance was created with VK_VERSION_1_1 "
                   "which contains vkGetPhysicalDeviceFormatProperties2 that can be used instead.\nNOTE: Many implicit layers and "
                   "libraries (such as VMA) are known to still be using these functions. One may add \"WARNING-legacy-gpdp2\" to "
                   "their VUID Mute Message list to ignore these.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceFormatProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceFormatProperties is a legacy command and this VkInstance enabled the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceFormatProperties2KHR that can be "
            "used instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. "
            "One may add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceFormatProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceFormatProperties is a legacy command and this VkInstance supports the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceFormatProperties2KHR that can be "
            "used instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. "
            "One may add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.always) {
        reported_GetPhysicalDeviceFormatProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceFormatProperties is a legacy command and there is now the VK_KHR_get_physical_device_properties2 "
            "extension which contains vkGetPhysicalDeviceFormatProperties2KHR that can be used instead.\nNOTE: Many implicit "
            "layers and libraries (such as VMA) are known to still be using these functions. One may add \"WARNING-legacy-gpdp2\" "
            "to their VUID Mute Message list to ignore these.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2\nTo limit warnings by only what the "
            "VkInstance currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) "
            "setting.");
    }
    return false;
}

bool Instance::PreCallValidateGetPhysicalDeviceImageFormatProperties(VkPhysicalDevice physicalDevice, VkFormat format,
                                                                     VkImageType type, VkImageTiling tiling,
                                                                     VkImageUsageFlags usage, VkImageCreateFlags flags,
                                                                     VkImageFormatProperties* pImageFormatProperties,
                                                                     const ErrorObject& error_obj) const {
    if (reported_GetPhysicalDeviceImageFormatProperties) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_1) {
        reported_GetPhysicalDeviceImageFormatProperties = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceImageFormatProperties is a legacy command and this VkInstance was created with "
                   "VK_VERSION_1_1 which contains vkGetPhysicalDeviceImageFormatProperties2 that can be used instead.\nNOTE: Many "
                   "implicit layers and libraries (such as VMA) are known to still be using these functions. One may add "
                   "\"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about this "
                   "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceImageFormatProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceImageFormatProperties is a legacy command and this VkInstance enabled the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceImageFormatProperties2KHR that can "
            "be used instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. "
            "One may add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceImageFormatProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceImageFormatProperties is a legacy command and this VkInstance supports the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceImageFormatProperties2KHR that can "
            "be used instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. "
            "One may add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.always) {
        reported_GetPhysicalDeviceImageFormatProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceImageFormatProperties is a legacy command and there is now the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceImageFormatProperties2KHR that can "
            "be used instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. "
            "One may add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2\nTo limit "
            "warnings by only what the VkInstance currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Instance::PreCallValidateGetPhysicalDeviceProperties(VkPhysicalDevice physicalDevice, VkPhysicalDeviceProperties* pProperties,
                                                          const ErrorObject& error_obj) const {
    if (reported_GetPhysicalDeviceProperties) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_1) {
        reported_GetPhysicalDeviceProperties = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceProperties is a legacy command and this VkInstance was created with VK_VERSION_1_1 which "
                   "contains vkGetPhysicalDeviceProperties2 that can be used instead.\nNOTE: Many implicit layers and libraries "
                   "(such as VMA) are known to still be using these functions. One may add \"WARNING-legacy-gpdp2\" to their VUID "
                   "Mute Message list to ignore these.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceProperties is a legacy command and this VkInstance enabled the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceProperties2KHR that can be used "
            "instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. One may "
            "add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about this legacy "
            "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceProperties is a legacy command and this VkInstance supports the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceProperties2KHR that can be used "
            "instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. One may "
            "add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about this legacy "
            "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.always) {
        reported_GetPhysicalDeviceProperties = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceProperties is a legacy command and there is now the VK_KHR_get_physical_device_properties2 "
                   "extension which contains vkGetPhysicalDeviceProperties2KHR that can be used instead.\nNOTE: Many implicit "
                   "layers and libraries (such as VMA) are known to still be using these functions. One may add "
                   "\"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about this "
                   "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2\nTo limit "
                   "warnings by only what the VkInstance currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Instance::PreCallValidateGetPhysicalDeviceQueueFamilyProperties(VkPhysicalDevice physicalDevice,
                                                                     uint32_t* pQueueFamilyPropertyCount,
                                                                     VkQueueFamilyProperties* pQueueFamilyProperties,
                                                                     const ErrorObject& error_obj) const {
    if (reported_GetPhysicalDeviceQueueFamilyProperties) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_1) {
        reported_GetPhysicalDeviceQueueFamilyProperties = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceQueueFamilyProperties is a legacy command and this VkInstance was created with "
                   "VK_VERSION_1_1 which contains vkGetPhysicalDeviceQueueFamilyProperties2 that can be used instead.\nNOTE: Many "
                   "implicit layers and libraries (such as VMA) are known to still be using these functions. One may add "
                   "\"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about this "
                   "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceQueueFamilyProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceQueueFamilyProperties is a legacy command and this VkInstance enabled the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceQueueFamilyProperties2KHR that can "
            "be used instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. "
            "One may add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceQueueFamilyProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceQueueFamilyProperties is a legacy command and this VkInstance supports the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceQueueFamilyProperties2KHR that can "
            "be used instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. "
            "One may add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.always) {
        reported_GetPhysicalDeviceQueueFamilyProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceQueueFamilyProperties is a legacy command and there is now the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceQueueFamilyProperties2KHR that can "
            "be used instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. "
            "One may add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2\nTo limit "
            "warnings by only what the VkInstance currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Instance::PreCallValidateGetPhysicalDeviceMemoryProperties(VkPhysicalDevice physicalDevice,
                                                                VkPhysicalDeviceMemoryProperties* pMemoryProperties,
                                                                const ErrorObject& error_obj) const {
    if (reported_GetPhysicalDeviceMemoryProperties) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_1) {
        reported_GetPhysicalDeviceMemoryProperties = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceMemoryProperties is a legacy command and this VkInstance was created with VK_VERSION_1_1 "
                   "which contains vkGetPhysicalDeviceMemoryProperties2 that can be used instead.\nNOTE: Many implicit layers and "
                   "libraries (such as VMA) are known to still be using these functions. One may add \"WARNING-legacy-gpdp2\" to "
                   "their VUID Mute Message list to ignore these.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceMemoryProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceMemoryProperties is a legacy command and this VkInstance enabled the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceMemoryProperties2KHR that can be "
            "used instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. "
            "One may add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceMemoryProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceMemoryProperties is a legacy command and this VkInstance supports the "
            "VK_KHR_get_physical_device_properties2 extension which contains vkGetPhysicalDeviceMemoryProperties2KHR that can be "
            "used instead.\nNOTE: Many implicit layers and libraries (such as VMA) are known to still be using these functions. "
            "One may add \"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.always) {
        reported_GetPhysicalDeviceMemoryProperties = true;
        LogWarning(
            "WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceMemoryProperties is a legacy command and there is now the VK_KHR_get_physical_device_properties2 "
            "extension which contains vkGetPhysicalDeviceMemoryProperties2KHR that can be used instead.\nNOTE: Many implicit "
            "layers and libraries (such as VMA) are known to still be using these functions. One may add \"WARNING-legacy-gpdp2\" "
            "to their VUID Mute Message list to ignore these.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2\nTo limit warnings by only what the "
            "VkInstance currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) "
            "setting.");
    }
    return false;
}

bool Instance::PreCallValidateEnumerateDeviceLayerProperties(VkPhysicalDevice physicalDevice, uint32_t* pPropertyCount,
                                                             VkLayerProperties* pProperties, const ErrorObject& error_obj) const {
    if (reported_EnumerateDeviceLayerProperties) return false;

    reported_EnumerateDeviceLayerProperties = true;
    LogWarning("WARNING-legacy-devicelayers", physicalDevice, error_obj.location,
               "vkEnumerateDeviceLayerProperties is a legacy command.\nSee more information about this legacy in the "
               "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-devicelayers");

    return false;
}

bool Device::PreCallValidateQueueSubmit(VkQueue queue, uint32_t submitCount, const VkSubmitInfo* pSubmits, VkFence fence,
                                        const ErrorObject& error_obj) const {
    if (reported_QueueSubmit) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_3) {
        reported_QueueSubmit = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkQueueSubmit is a legacy command and this VkDevice was created with VK_VERSION_1_3 which contains "
                   "vkQueueSubmit2 that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_3) {
        reported_QueueSubmit = true;
        LogWarning(
            "WARNING-deprecation-sync2", device, error_obj.location,
            "vkQueueSubmit is a legacy command and this VkDevice supports VK_VERSION_1_3 (from "
            "VkPhysicalDeviceProperties::apiVersion) which contains vkQueueSubmit2 that can be used instead.\nSee more information "
            "about this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_synchronization2)) {
        reported_QueueSubmit = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkQueueSubmit is a legacy command and this VkDevice enabled the VK_KHR_synchronization2 extension which "
                   "contains vkQueueSubmit2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_synchronization2)) {
        reported_QueueSubmit = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkQueueSubmit is a legacy command and this VkDevice supports the VK_KHR_synchronization2 extension which "
                   "contains vkQueueSubmit2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.always) {
        reported_QueueSubmit = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkQueueSubmit is a legacy command and there is now the VK_KHR_synchronization2 extension which contains "
                   "vkQueueSubmit2KHR that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Instance::PreCallValidateGetPhysicalDeviceSparseImageFormatProperties(VkPhysicalDevice physicalDevice, VkFormat format,
                                                                           VkImageType type, VkSampleCountFlagBits samples,
                                                                           VkImageUsageFlags usage, VkImageTiling tiling,
                                                                           uint32_t* pPropertyCount,
                                                                           VkSparseImageFormatProperties* pProperties,
                                                                           const ErrorObject& error_obj) const {
    if (reported_GetPhysicalDeviceSparseImageFormatProperties) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_1) {
        reported_GetPhysicalDeviceSparseImageFormatProperties = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceSparseImageFormatProperties is a legacy command and this VkInstance was created with "
                   "VK_VERSION_1_1 which contains vkGetPhysicalDeviceSparseImageFormatProperties2 that can be used instead.\nNOTE: "
                   "Many implicit layers and libraries (such as VMA) are known to still be using these functions. One may add "
                   "\"WARNING-legacy-gpdp2\" to their VUID Mute Message list to ignore these.\nSee more information about this "
                   "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceSparseImageFormatProperties = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceSparseImageFormatProperties is a legacy command and this VkInstance enabled the "
                   "VK_KHR_get_physical_device_properties2 extension which contains "
                   "vkGetPhysicalDeviceSparseImageFormatProperties2KHR that can be used instead.\nNOTE: Many implicit layers and "
                   "libraries (such as VMA) are known to still be using these functions. One may add \"WARNING-legacy-gpdp2\" to "
                   "their VUID Mute Message list to ignore these.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_get_physical_device_properties2)) {
        reported_GetPhysicalDeviceSparseImageFormatProperties = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceSparseImageFormatProperties is a legacy command and this VkInstance supports the "
                   "VK_KHR_get_physical_device_properties2 extension which contains "
                   "vkGetPhysicalDeviceSparseImageFormatProperties2KHR that can be used instead.\nNOTE: Many implicit layers and "
                   "libraries (such as VMA) are known to still be using these functions. One may add \"WARNING-legacy-gpdp2\" to "
                   "their VUID Mute Message list to ignore these.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2");
    } else if (legacy_detection_settings.always) {
        reported_GetPhysicalDeviceSparseImageFormatProperties = true;
        LogWarning("WARNING-legacy-gpdp2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceSparseImageFormatProperties is a legacy command and there is now the "
                   "VK_KHR_get_physical_device_properties2 extension which contains "
                   "vkGetPhysicalDeviceSparseImageFormatProperties2KHR that can be used instead.\nNOTE: Many implicit layers and "
                   "libraries (such as VMA) are known to still be using these functions. One may add \"WARNING-legacy-gpdp2\" to "
                   "their VUID Mute Message list to ignore these.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdp2\nTo limit warnings by only what the "
                   "VkInstance currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdUpdateBuffer(VkCommandBuffer commandBuffer, VkBuffer dstBuffer, VkDeviceSize dstOffset,
                                            VkDeviceSize dataSize, const void* pData, const ErrorObject& error_obj) const {
    if (reported_CmdUpdateBuffer) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdUpdateBuffer = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdUpdateBuffer is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
                   "which contains vkCmdUpdateMemoryKHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdUpdateBuffer = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdUpdateBuffer is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
                   "which contains vkCmdUpdateMemoryKHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdUpdateBuffer = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdUpdateBuffer is a legacy command and there is now the VK_KHR_device_address_commands extension which "
                   "contains vkCmdUpdateMemoryKHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdFillBuffer(VkCommandBuffer commandBuffer, VkBuffer dstBuffer, VkDeviceSize dstOffset,
                                          VkDeviceSize size, uint32_t data, const ErrorObject& error_obj) const {
    if (reported_CmdFillBuffer) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdFillBuffer = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdFillBuffer is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
                   "which contains vkCmdFillMemoryKHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdFillBuffer = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdFillBuffer is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
                   "which contains vkCmdFillMemoryKHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdFillBuffer = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdFillBuffer is a legacy command and there is now the VK_KHR_device_address_commands extension which "
                   "contains vkCmdFillMemoryKHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdPipelineBarrier(VkCommandBuffer commandBuffer, VkPipelineStageFlags srcStageMask,
                                               VkPipelineStageFlags dstStageMask, VkDependencyFlags dependencyFlags,
                                               uint32_t memoryBarrierCount, const VkMemoryBarrier* pMemoryBarriers,
                                               uint32_t bufferMemoryBarrierCount,
                                               const VkBufferMemoryBarrier* pBufferMemoryBarriers, uint32_t imageMemoryBarrierCount,
                                               const VkImageMemoryBarrier* pImageMemoryBarriers,
                                               const ErrorObject& error_obj) const {
    if (reported_CmdPipelineBarrier) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_3) {
        reported_CmdPipelineBarrier = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdPipelineBarrier is a legacy command and this VkDevice was created with VK_VERSION_1_3 which contains "
                   "vkCmdPipelineBarrier2 that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_3) {
        reported_CmdPipelineBarrier = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdPipelineBarrier is a legacy command and this VkDevice supports VK_VERSION_1_3 (from "
                   "VkPhysicalDeviceProperties::apiVersion) which contains vkCmdPipelineBarrier2 that can be used instead.\nSee "
                   "more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_synchronization2)) {
        reported_CmdPipelineBarrier = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdPipelineBarrier is a legacy command and this VkDevice enabled the VK_KHR_synchronization2 extension which "
                   "contains vkCmdPipelineBarrier2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_synchronization2)) {
        reported_CmdPipelineBarrier = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdPipelineBarrier is a legacy command and this VkDevice supports the VK_KHR_synchronization2 extension "
                   "which contains vkCmdPipelineBarrier2KHR that can be used instead.\nSee more information about this legacy in "
                   "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.always) {
        reported_CmdPipelineBarrier = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdPipelineBarrier is a legacy command and there is now the VK_KHR_synchronization2 extension which contains "
                   "vkCmdPipelineBarrier2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2\nTo limit warnings "
                   "by only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdWriteTimestamp(VkCommandBuffer commandBuffer, VkPipelineStageFlagBits pipelineStage,
                                              VkQueryPool queryPool, uint32_t query, const ErrorObject& error_obj) const {
    if (reported_CmdWriteTimestamp) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_3) {
        reported_CmdWriteTimestamp = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdWriteTimestamp is a legacy command and this VkDevice was created with VK_VERSION_1_3 which contains "
                   "vkCmdWriteTimestamp2 that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_3) {
        reported_CmdWriteTimestamp = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdWriteTimestamp is a legacy command and this VkDevice supports VK_VERSION_1_3 (from "
                   "VkPhysicalDeviceProperties::apiVersion) which contains vkCmdWriteTimestamp2 that can be used instead.\nSee "
                   "more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_synchronization2)) {
        reported_CmdWriteTimestamp = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdWriteTimestamp is a legacy command and this VkDevice enabled the VK_KHR_synchronization2 extension which "
                   "contains vkCmdWriteTimestamp2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_synchronization2)) {
        reported_CmdWriteTimestamp = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdWriteTimestamp is a legacy command and this VkDevice supports the VK_KHR_synchronization2 extension which "
                   "contains vkCmdWriteTimestamp2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.always) {
        reported_CmdWriteTimestamp = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdWriteTimestamp is a legacy command and there is now the VK_KHR_synchronization2 extension which contains "
                   "vkCmdWriteTimestamp2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2\nTo limit warnings "
                   "by only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdCopyQueryPoolResults(VkCommandBuffer commandBuffer, VkQueryPool queryPool, uint32_t firstQuery,
                                                    uint32_t queryCount, VkBuffer dstBuffer, VkDeviceSize dstOffset,
                                                    VkDeviceSize stride, VkQueryResultFlags flags,
                                                    const ErrorObject& error_obj) const {
    if (reported_CmdCopyQueryPoolResults) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdCopyQueryPoolResults = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdCopyQueryPoolResults is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
            "which contains vkCmdCopyQueryPoolResultsToMemoryKHR that can be used instead.\nSee more information about this legacy "
            "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdCopyQueryPoolResults = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdCopyQueryPoolResults is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
            "which contains vkCmdCopyQueryPoolResultsToMemoryKHR that can be used instead.\nSee more information about this legacy "
            "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdCopyQueryPoolResults = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdCopyQueryPoolResults is a legacy command and there is now the VK_KHR_device_address_commands extension which "
            "contains vkCmdCopyQueryPoolResultsToMemoryKHR that can be used instead.\nSee more information about this legacy in "
            "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
            "warnings by only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCreateBufferView(VkDevice device, const VkBufferViewCreateInfo* pCreateInfo,
                                             const VkAllocationCallbacks* pAllocator, VkBufferView* pView,
                                             const ErrorObject& error_obj) const {
    if (reported_CreateBufferView) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CreateBufferView = true;
        LogWarning("WARNING-legacy-resource-objects", device, error_obj.location,
                   "vkCreateBufferView is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-resource-objects");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CreateBufferView = true;
        LogWarning("WARNING-legacy-resource-objects", device, error_obj.location,
                   "vkCreateBufferView is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-resource-objects");
    } else if (legacy_detection_settings.always) {
        reported_CreateBufferView = true;
        LogWarning("WARNING-legacy-resource-objects", device, error_obj.location,
                   "vkCreateBufferView is a legacy command and there is now the VK_EXT_descriptor_heap extension which contains "
                   "the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-resource-objects\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCreatePipelineLayout(VkDevice device, const VkPipelineLayoutCreateInfo* pCreateInfo,
                                                 const VkAllocationCallbacks* pAllocator, VkPipelineLayout* pPipelineLayout,
                                                 const ErrorObject& error_obj) const {
    if (reported_CreatePipelineLayout) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CreatePipelineLayout = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCreatePipelineLayout is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CreatePipelineLayout = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCreatePipelineLayout is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CreatePipelineLayout = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCreatePipelineLayout is a legacy command and there is now the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCreateSampler(VkDevice device, const VkSamplerCreateInfo* pCreateInfo,
                                          const VkAllocationCallbacks* pAllocator, VkSampler* pSampler,
                                          const ErrorObject& error_obj) const {
    if (reported_CreateSampler) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CreateSampler = true;
        LogWarning("WARNING-legacy-resource-objects", device, error_obj.location,
                   "vkCreateSampler is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-resource-objects");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CreateSampler = true;
        LogWarning("WARNING-legacy-resource-objects", device, error_obj.location,
                   "vkCreateSampler is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-resource-objects");
    } else if (legacy_detection_settings.always) {
        reported_CreateSampler = true;
        LogWarning("WARNING-legacy-resource-objects", device, error_obj.location,
                   "vkCreateSampler is a legacy command and there is now the VK_EXT_descriptor_heap extension which contains the "
                   "new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-resource-objects\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCreateDescriptorSetLayout(VkDevice device, const VkDescriptorSetLayoutCreateInfo* pCreateInfo,
                                                      const VkAllocationCallbacks* pAllocator, VkDescriptorSetLayout* pSetLayout,
                                                      const ErrorObject& error_obj) const {
    if (reported_CreateDescriptorSetLayout) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CreateDescriptorSetLayout = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCreateDescriptorSetLayout is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CreateDescriptorSetLayout = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCreateDescriptorSetLayout is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CreateDescriptorSetLayout = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCreateDescriptorSetLayout is a legacy command and there is now the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCreateDescriptorPool(VkDevice device, const VkDescriptorPoolCreateInfo* pCreateInfo,
                                                 const VkAllocationCallbacks* pAllocator, VkDescriptorPool* pDescriptorPool,
                                                 const ErrorObject& error_obj) const {
    if (reported_CreateDescriptorPool) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CreateDescriptorPool = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCreateDescriptorPool is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CreateDescriptorPool = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCreateDescriptorPool is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CreateDescriptorPool = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCreateDescriptorPool is a legacy command and there is now the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateResetDescriptorPool(VkDevice device, VkDescriptorPool descriptorPool, VkDescriptorPoolResetFlags flags,
                                                const ErrorObject& error_obj) const {
    if (reported_ResetDescriptorPool) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_ResetDescriptorPool = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkResetDescriptorPool is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_ResetDescriptorPool = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkResetDescriptorPool is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_ResetDescriptorPool = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkResetDescriptorPool is a legacy command and there is now the VK_EXT_descriptor_heap extension which contains "
                   "the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateAllocateDescriptorSets(VkDevice device, const VkDescriptorSetAllocateInfo* pAllocateInfo,
                                                   VkDescriptorSet* pDescriptorSets, const ErrorObject& error_obj) const {
    if (reported_AllocateDescriptorSets) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_AllocateDescriptorSets = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkAllocateDescriptorSets is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_AllocateDescriptorSets = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkAllocateDescriptorSets is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_AllocateDescriptorSets = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkAllocateDescriptorSets is a legacy command and there is now the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateUpdateDescriptorSets(VkDevice device, uint32_t descriptorWriteCount,
                                                 const VkWriteDescriptorSet* pDescriptorWrites, uint32_t descriptorCopyCount,
                                                 const VkCopyDescriptorSet* pDescriptorCopies, const ErrorObject& error_obj) const {
    if (reported_UpdateDescriptorSets) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_UpdateDescriptorSets = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkUpdateDescriptorSets is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_UpdateDescriptorSets = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkUpdateDescriptorSets is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_UpdateDescriptorSets = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkUpdateDescriptorSets is a legacy command and there is now the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBindDescriptorSets(VkCommandBuffer commandBuffer, VkPipelineBindPoint pipelineBindPoint,
                                                  VkPipelineLayout layout, uint32_t firstSet, uint32_t descriptorSetCount,
                                                  const VkDescriptorSet* pDescriptorSets, uint32_t dynamicOffsetCount,
                                                  const uint32_t* pDynamicOffsets, const ErrorObject& error_obj) const {
    if (reported_CmdBindDescriptorSets) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CmdBindDescriptorSets = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorSets is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CmdBindDescriptorSets = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorSets is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CmdBindDescriptorSets = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorSets is a legacy command and there is now the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdDispatchIndirect(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset,
                                                const ErrorObject& error_obj) const {
    if (reported_CmdDispatchIndirect) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdDispatchIndirect = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDispatchIndirect is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
            "which contains vkCmdDispatchIndirect2KHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdDispatchIndirect = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDispatchIndirect is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
            "which contains vkCmdDispatchIndirect2KHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdDispatchIndirect = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdDispatchIndirect is a legacy command and there is now the VK_KHR_device_address_commands extension which "
                   "contains vkCmdDispatchIndirect2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdSetEvent(VkCommandBuffer commandBuffer, VkEvent event, VkPipelineStageFlags stageMask,
                                        const ErrorObject& error_obj) const {
    if (reported_CmdSetEvent) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_3) {
        reported_CmdSetEvent = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdSetEvent is a legacy command and this VkDevice was created with VK_VERSION_1_3 which contains "
                   "vkCmdSetEvent2 that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_3) {
        reported_CmdSetEvent = true;
        LogWarning(
            "WARNING-deprecation-sync2", device, error_obj.location,
            "vkCmdSetEvent is a legacy command and this VkDevice supports VK_VERSION_1_3 (from "
            "VkPhysicalDeviceProperties::apiVersion) which contains vkCmdSetEvent2 that can be used instead.\nSee more information "
            "about this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_synchronization2)) {
        reported_CmdSetEvent = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdSetEvent is a legacy command and this VkDevice enabled the VK_KHR_synchronization2 extension which "
                   "contains vkCmdSetEvent2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_synchronization2)) {
        reported_CmdSetEvent = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdSetEvent is a legacy command and this VkDevice supports the VK_KHR_synchronization2 extension which "
                   "contains vkCmdSetEvent2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.always) {
        reported_CmdSetEvent = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdSetEvent is a legacy command and there is now the VK_KHR_synchronization2 extension which contains "
                   "vkCmdSetEvent2KHR that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdResetEvent(VkCommandBuffer commandBuffer, VkEvent event, VkPipelineStageFlags stageMask,
                                          const ErrorObject& error_obj) const {
    if (reported_CmdResetEvent) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_3) {
        reported_CmdResetEvent = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdResetEvent is a legacy command and this VkDevice was created with VK_VERSION_1_3 which contains "
                   "vkCmdResetEvent2 that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_3) {
        reported_CmdResetEvent = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdResetEvent is a legacy command and this VkDevice supports VK_VERSION_1_3 (from "
                   "VkPhysicalDeviceProperties::apiVersion) which contains vkCmdResetEvent2 that can be used instead.\nSee more "
                   "information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_synchronization2)) {
        reported_CmdResetEvent = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdResetEvent is a legacy command and this VkDevice enabled the VK_KHR_synchronization2 extension which "
                   "contains vkCmdResetEvent2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_synchronization2)) {
        reported_CmdResetEvent = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdResetEvent is a legacy command and this VkDevice supports the VK_KHR_synchronization2 extension which "
                   "contains vkCmdResetEvent2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.always) {
        reported_CmdResetEvent = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdResetEvent is a legacy command and there is now the VK_KHR_synchronization2 extension which contains "
                   "vkCmdResetEvent2KHR that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdWaitEvents(VkCommandBuffer commandBuffer, uint32_t eventCount, const VkEvent* pEvents,
                                          VkPipelineStageFlags srcStageMask, VkPipelineStageFlags dstStageMask,
                                          uint32_t memoryBarrierCount, const VkMemoryBarrier* pMemoryBarriers,
                                          uint32_t bufferMemoryBarrierCount, const VkBufferMemoryBarrier* pBufferMemoryBarriers,
                                          uint32_t imageMemoryBarrierCount, const VkImageMemoryBarrier* pImageMemoryBarriers,
                                          const ErrorObject& error_obj) const {
    if (reported_CmdWaitEvents) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_3) {
        reported_CmdWaitEvents = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdWaitEvents is a legacy command and this VkDevice was created with VK_VERSION_1_3 which contains "
                   "vkCmdWaitEvents2 that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_3) {
        reported_CmdWaitEvents = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdWaitEvents is a legacy command and this VkDevice supports VK_VERSION_1_3 (from "
                   "VkPhysicalDeviceProperties::apiVersion) which contains vkCmdWaitEvents2 that can be used instead.\nSee more "
                   "information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_synchronization2)) {
        reported_CmdWaitEvents = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdWaitEvents is a legacy command and this VkDevice enabled the VK_KHR_synchronization2 extension which "
                   "contains vkCmdWaitEvents2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_synchronization2)) {
        reported_CmdWaitEvents = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdWaitEvents is a legacy command and this VkDevice supports the VK_KHR_synchronization2 extension which "
                   "contains vkCmdWaitEvents2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2");
    } else if (legacy_detection_settings.always) {
        reported_CmdWaitEvents = true;
        LogWarning("WARNING-deprecation-sync2", device, error_obj.location,
                   "vkCmdWaitEvents is a legacy command and there is now the VK_KHR_synchronization2 extension which contains "
                   "vkCmdWaitEvents2KHR that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#deprecation-sync2\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdPushConstants(VkCommandBuffer commandBuffer, VkPipelineLayout layout, VkShaderStageFlags stageFlags,
                                             uint32_t offset, uint32_t size, const void* pValues,
                                             const ErrorObject& error_obj) const {
    if (reported_CmdPushConstants) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CmdPushConstants = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdPushConstants is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CmdPushConstants = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdPushConstants is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CmdPushConstants = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdPushConstants is a legacy command and there is now the VK_EXT_descriptor_heap extension which contains "
                   "the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCreateFramebuffer(VkDevice device, const VkFramebufferCreateInfo* pCreateInfo,
                                              const VkAllocationCallbacks* pAllocator, VkFramebuffer* pFramebuffer,
                                              const ErrorObject& error_obj) const {
    if (reported_CreateFramebuffer) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_4) {
        reported_CreateFramebuffer = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCreateFramebuffer is a legacy command and this VkDevice was created with VK_VERSION_1_4 which contains the "
                   "new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_4) {
        reported_CreateFramebuffer = true;
        LogWarning(
            "WARNING-legacy-dynamicrendering", device, error_obj.location,
            "vkCreateFramebuffer is a legacy command and this VkDevice supports VK_VERSION_1_4 (from "
            "VkPhysicalDeviceProperties::apiVersion) which contains the new feature to replace it.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_CreateFramebuffer = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCreateFramebuffer is a legacy command and this VkDevice enabled the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_CreateFramebuffer = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCreateFramebuffer is a legacy command and this VkDevice supports the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.always) {
        reported_CreateFramebuffer = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCreateFramebuffer is a legacy command and there is now the VK_KHR_dynamic_rendering_local_read extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCreateRenderPass(VkDevice device, const VkRenderPassCreateInfo* pCreateInfo,
                                             const VkAllocationCallbacks* pAllocator, VkRenderPass* pRenderPass,
                                             const ErrorObject& error_obj) const {
    if (reported_CreateRenderPass) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_2) {
        reported_CreateRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCreateRenderPass is a legacy command and this VkDevice was created with VK_VERSION_1_2 which contains "
                   "vkCreateRenderPass2 that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_2) {
        reported_CreateRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCreateRenderPass is a legacy command and this VkDevice supports VK_VERSION_1_2 (from "
                   "VkPhysicalDeviceProperties::apiVersion) which contains vkCreateRenderPass2 that can be used instead.\nSee more "
                   "information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_create_renderpass2)) {
        reported_CreateRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCreateRenderPass is a legacy command and this VkDevice enabled the VK_KHR_create_renderpass2 extension which "
                   "contains vkCreateRenderPass2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_create_renderpass2)) {
        reported_CreateRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCreateRenderPass is a legacy command and this VkDevice supports the VK_KHR_create_renderpass2 extension "
                   "which contains vkCreateRenderPass2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.always) {
        reported_CreateRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCreateRenderPass is a legacy command and there is now the VK_KHR_create_renderpass2 extension which contains "
                   "vkCreateRenderPass2KHR that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateGetRenderAreaGranularity(VkDevice device, VkRenderPass renderPass, VkExtent2D* pGranularity,
                                                     const ErrorObject& error_obj) const {
    if (reported_GetRenderAreaGranularity) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_4) {
        reported_GetRenderAreaGranularity = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkGetRenderAreaGranularity is a legacy command and this VkDevice was created with VK_VERSION_1_4 which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_4) {
        reported_GetRenderAreaGranularity = true;
        LogWarning(
            "WARNING-legacy-dynamicrendering", device, error_obj.location,
            "vkGetRenderAreaGranularity is a legacy command and this VkDevice supports VK_VERSION_1_4 (from "
            "VkPhysicalDeviceProperties::apiVersion) which contains the new feature to replace it.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_GetRenderAreaGranularity = true;
        LogWarning(
            "WARNING-legacy-dynamicrendering", device, error_obj.location,
            "vkGetRenderAreaGranularity is a legacy command and this VkDevice enabled the VK_KHR_dynamic_rendering_local_read "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_GetRenderAreaGranularity = true;
        LogWarning(
            "WARNING-legacy-dynamicrendering", device, error_obj.location,
            "vkGetRenderAreaGranularity is a legacy command and this VkDevice supports the VK_KHR_dynamic_rendering_local_read "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.always) {
        reported_GetRenderAreaGranularity = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkGetRenderAreaGranularity is a legacy command and there is now the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdDrawIndirect(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset, uint32_t drawCount,
                                            uint32_t stride, const ErrorObject& error_obj) const {
    if (reported_CmdDrawIndirect) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawIndirect = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdDrawIndirect is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
                   "which contains vkCmdDrawIndirect2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawIndirect = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdDrawIndirect is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
                   "which contains vkCmdDrawIndirect2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdDrawIndirect = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdDrawIndirect is a legacy command and there is now the VK_KHR_device_address_commands extension which "
                   "contains vkCmdDrawIndirect2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdDrawIndexedIndirect(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset,
                                                   uint32_t drawCount, uint32_t stride, const ErrorObject& error_obj) const {
    if (reported_CmdDrawIndexedIndirect) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawIndexedIndirect = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawIndexedIndirect is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
            "which contains vkCmdDrawIndexedIndirect2KHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawIndexedIndirect = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawIndexedIndirect is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
            "which contains vkCmdDrawIndexedIndirect2KHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdDrawIndexedIndirect = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdDrawIndexedIndirect is a legacy command and there is now the VK_KHR_device_address_commands extension "
                   "which contains vkCmdDrawIndexedIndirect2KHR that can be used instead.\nSee more information about this legacy "
                   "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo "
                   "limit warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBeginRenderPass(VkCommandBuffer commandBuffer, const VkRenderPassBeginInfo* pRenderPassBegin,
                                               VkSubpassContents contents, const ErrorObject& error_obj) const {
    if (reported_CmdBeginRenderPass) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_2) {
        reported_CmdBeginRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdBeginRenderPass is a legacy command and this VkDevice was created with VK_VERSION_1_2 which contains "
                   "vkCmdBeginRenderPass2 that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_2) {
        reported_CmdBeginRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdBeginRenderPass is a legacy command and this VkDevice supports VK_VERSION_1_2 (from "
                   "VkPhysicalDeviceProperties::apiVersion) which contains vkCmdBeginRenderPass2 that can be used instead.\nSee "
                   "more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_create_renderpass2)) {
        reported_CmdBeginRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdBeginRenderPass is a legacy command and this VkDevice enabled the VK_KHR_create_renderpass2 extension "
                   "which contains vkCmdBeginRenderPass2KHR that can be used instead.\nSee more information about this legacy in "
                   "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_create_renderpass2)) {
        reported_CmdBeginRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdBeginRenderPass is a legacy command and this VkDevice supports the VK_KHR_create_renderpass2 extension "
                   "which contains vkCmdBeginRenderPass2KHR that can be used instead.\nSee more information about this legacy in "
                   "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.always) {
        reported_CmdBeginRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdBeginRenderPass is a legacy command and there is now the VK_KHR_create_renderpass2 extension which "
                   "contains vkCmdBeginRenderPass2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdNextSubpass(VkCommandBuffer commandBuffer, VkSubpassContents contents,
                                           const ErrorObject& error_obj) const {
    if (reported_CmdNextSubpass) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_2) {
        reported_CmdNextSubpass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdNextSubpass is a legacy command and this VkDevice was created with VK_VERSION_1_2 which contains "
                   "vkCmdNextSubpass2 that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_2) {
        reported_CmdNextSubpass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdNextSubpass is a legacy command and this VkDevice supports VK_VERSION_1_2 (from "
                   "VkPhysicalDeviceProperties::apiVersion) which contains vkCmdNextSubpass2 that can be used instead.\nSee more "
                   "information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_create_renderpass2)) {
        reported_CmdNextSubpass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdNextSubpass is a legacy command and this VkDevice enabled the VK_KHR_create_renderpass2 extension which "
                   "contains vkCmdNextSubpass2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_create_renderpass2)) {
        reported_CmdNextSubpass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdNextSubpass is a legacy command and this VkDevice supports the VK_KHR_create_renderpass2 extension which "
                   "contains vkCmdNextSubpass2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.always) {
        reported_CmdNextSubpass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdNextSubpass is a legacy command and there is now the VK_KHR_create_renderpass2 extension which contains "
                   "vkCmdNextSubpass2KHR that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdEndRenderPass(VkCommandBuffer commandBuffer, const ErrorObject& error_obj) const {
    if (reported_CmdEndRenderPass) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_2) {
        reported_CmdEndRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdEndRenderPass is a legacy command and this VkDevice was created with VK_VERSION_1_2 which contains "
                   "vkCmdEndRenderPass2 that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_2) {
        reported_CmdEndRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdEndRenderPass is a legacy command and this VkDevice supports VK_VERSION_1_2 (from "
                   "VkPhysicalDeviceProperties::apiVersion) which contains vkCmdEndRenderPass2 that can be used instead.\nSee more "
                   "information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_create_renderpass2)) {
        reported_CmdEndRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdEndRenderPass is a legacy command and this VkDevice enabled the VK_KHR_create_renderpass2 extension which "
                   "contains vkCmdEndRenderPass2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_create_renderpass2)) {
        reported_CmdEndRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdEndRenderPass is a legacy command and this VkDevice supports the VK_KHR_create_renderpass2 extension "
                   "which contains vkCmdEndRenderPass2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2");
    } else if (legacy_detection_settings.always) {
        reported_CmdEndRenderPass = true;
        LogWarning("WARNING-legacy-renderpass2", device, error_obj.location,
                   "vkCmdEndRenderPass is a legacy command and there is now the VK_KHR_create_renderpass2 extension which contains "
                   "vkCmdEndRenderPass2KHR that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-renderpass2\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdDrawIndirectCount(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset,
                                                 VkBuffer countBuffer, VkDeviceSize countBufferOffset, uint32_t maxDrawCount,
                                                 uint32_t stride, const ErrorObject& error_obj) const {
    if (reported_CmdDrawIndirectCount) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawIndirectCount = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawIndirectCount is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
            "which contains vkCmdDrawIndirectCount2KHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawIndirectCount = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawIndirectCount is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
            "which contains vkCmdDrawIndirectCount2KHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdDrawIndirectCount = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdDrawIndirectCount is a legacy command and there is now the VK_KHR_device_address_commands extension which "
                   "contains vkCmdDrawIndirectCount2KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdDrawIndexedIndirectCount(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset,
                                                        VkBuffer countBuffer, VkDeviceSize countBufferOffset, uint32_t maxDrawCount,
                                                        uint32_t stride, const ErrorObject& error_obj) const {
    if (reported_CmdDrawIndexedIndirectCount) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawIndexedIndirectCount = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawIndexedIndirectCount is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands "
            "extension which contains vkCmdDrawIndexedIndirectCount2KHR that can be used instead.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawIndexedIndirectCount = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawIndexedIndirectCount is a legacy command and this VkDevice supports the VK_KHR_device_address_commands "
            "extension which contains vkCmdDrawIndexedIndirectCount2KHR that can be used instead.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdDrawIndexedIndirectCount = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawIndexedIndirectCount is a legacy command and there is now the VK_KHR_device_address_commands extension which "
            "contains vkCmdDrawIndexedIndirectCount2KHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit warnings "
            "by only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCreateRenderPass2(VkDevice device, const VkRenderPassCreateInfo2* pCreateInfo,
                                              const VkAllocationCallbacks* pAllocator, VkRenderPass* pRenderPass,
                                              const ErrorObject& error_obj) const {
    if (reported_CreateRenderPass2) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_4) {
        reported_CreateRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCreateRenderPass2 is a legacy command and this VkDevice was created with VK_VERSION_1_4 which contains the "
                   "new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_4) {
        reported_CreateRenderPass2 = true;
        LogWarning(
            "WARNING-legacy-dynamicrendering", device, error_obj.location,
            "vkCreateRenderPass2 is a legacy command and this VkDevice supports VK_VERSION_1_4 (from "
            "VkPhysicalDeviceProperties::apiVersion) which contains the new feature to replace it.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_CreateRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCreateRenderPass2 is a legacy command and this VkDevice enabled the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_CreateRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCreateRenderPass2 is a legacy command and this VkDevice supports the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.always) {
        reported_CreateRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCreateRenderPass2 is a legacy command and there is now the VK_KHR_dynamic_rendering_local_read extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBeginRenderPass2(VkCommandBuffer commandBuffer, const VkRenderPassBeginInfo* pRenderPassBegin,
                                                const VkSubpassBeginInfo* pSubpassBeginInfo, const ErrorObject& error_obj) const {
    if (reported_CmdBeginRenderPass2) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_4) {
        reported_CmdBeginRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdBeginRenderPass2 is a legacy command and this VkDevice was created with VK_VERSION_1_4 which contains the "
                   "new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_4) {
        reported_CmdBeginRenderPass2 = true;
        LogWarning(
            "WARNING-legacy-dynamicrendering", device, error_obj.location,
            "vkCmdBeginRenderPass2 is a legacy command and this VkDevice supports VK_VERSION_1_4 (from "
            "VkPhysicalDeviceProperties::apiVersion) which contains the new feature to replace it.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_CmdBeginRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdBeginRenderPass2 is a legacy command and this VkDevice enabled the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_CmdBeginRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdBeginRenderPass2 is a legacy command and this VkDevice supports the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.always) {
        reported_CmdBeginRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdBeginRenderPass2 is a legacy command and there is now the VK_KHR_dynamic_rendering_local_read extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdNextSubpass2(VkCommandBuffer commandBuffer, const VkSubpassBeginInfo* pSubpassBeginInfo,
                                            const VkSubpassEndInfo* pSubpassEndInfo, const ErrorObject& error_obj) const {
    if (reported_CmdNextSubpass2) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_4) {
        reported_CmdNextSubpass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdNextSubpass2 is a legacy command and this VkDevice was created with VK_VERSION_1_4 which contains the new "
                   "feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_4) {
        reported_CmdNextSubpass2 = true;
        LogWarning(
            "WARNING-legacy-dynamicrendering", device, error_obj.location,
            "vkCmdNextSubpass2 is a legacy command and this VkDevice supports VK_VERSION_1_4 (from "
            "VkPhysicalDeviceProperties::apiVersion) which contains the new feature to replace it.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_CmdNextSubpass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdNextSubpass2 is a legacy command and this VkDevice enabled the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_CmdNextSubpass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdNextSubpass2 is a legacy command and this VkDevice supports the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.always) {
        reported_CmdNextSubpass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdNextSubpass2 is a legacy command and there is now the VK_KHR_dynamic_rendering_local_read extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdEndRenderPass2(VkCommandBuffer commandBuffer, const VkSubpassEndInfo* pSubpassEndInfo,
                                              const ErrorObject& error_obj) const {
    if (reported_CmdEndRenderPass2) return false;

    if (legacy_detection_settings.only_enabled && api_version >= VK_API_VERSION_1_4) {
        reported_CmdEndRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdEndRenderPass2 is a legacy command and this VkDevice was created with VK_VERSION_1_4 which contains the "
                   "new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && phys_dev_props.apiVersion >= VK_API_VERSION_1_4) {
        reported_CmdEndRenderPass2 = true;
        LogWarning(
            "WARNING-legacy-dynamicrendering", device, error_obj.location,
            "vkCmdEndRenderPass2 is a legacy command and this VkDevice supports VK_VERSION_1_4 (from "
            "VkPhysicalDeviceProperties::apiVersion) which contains the new feature to replace it.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_CmdEndRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdEndRenderPass2 is a legacy command and this VkDevice enabled the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_dynamic_rendering_local_read)) {
        reported_CmdEndRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdEndRenderPass2 is a legacy command and this VkDevice supports the VK_KHR_dynamic_rendering_local_read "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering");
    } else if (legacy_detection_settings.always) {
        reported_CmdEndRenderPass2 = true;
        LogWarning("WARNING-legacy-dynamicrendering", device, error_obj.location,
                   "vkCmdEndRenderPass2 is a legacy command and there is now the VK_KHR_dynamic_rendering_local_read extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-dynamicrendering\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdCopyBuffer2(VkCommandBuffer commandBuffer, const VkCopyBufferInfo2* pCopyBufferInfo,
                                           const ErrorObject& error_obj) const {
    if (reported_CmdCopyBuffer2) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdCopyBuffer2 = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdCopyBuffer2 is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
                   "which contains vkCmdCopyMemoryKHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdCopyBuffer2 = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdCopyBuffer2 is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
                   "which contains vkCmdCopyMemoryKHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdCopyBuffer2 = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdCopyBuffer2 is a legacy command and there is now the VK_KHR_device_address_commands extension which "
                   "contains vkCmdCopyMemoryKHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdCopyBufferToImage2(VkCommandBuffer commandBuffer,
                                                  const VkCopyBufferToImageInfo2* pCopyBufferToImageInfo,
                                                  const ErrorObject& error_obj) const {
    if (reported_CmdCopyBufferToImage2) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdCopyBufferToImage2 = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdCopyBufferToImage2 is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
            "which contains vkCmdCopyMemoryToImageKHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdCopyBufferToImage2 = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdCopyBufferToImage2 is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
            "which contains vkCmdCopyMemoryToImageKHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdCopyBufferToImage2 = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdCopyBufferToImage2 is a legacy command and there is now the VK_KHR_device_address_commands extension "
                   "which contains vkCmdCopyMemoryToImageKHR that can be used instead.\nSee more information about this legacy in "
                   "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdCopyImageToBuffer2(VkCommandBuffer commandBuffer,
                                                  const VkCopyImageToBufferInfo2* pCopyImageToBufferInfo,
                                                  const ErrorObject& error_obj) const {
    if (reported_CmdCopyImageToBuffer2) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdCopyImageToBuffer2 = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdCopyImageToBuffer2 is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
            "which contains vkCmdCopyImageToMemoryKHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdCopyImageToBuffer2 = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdCopyImageToBuffer2 is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
            "which contains vkCmdCopyImageToMemoryKHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdCopyImageToBuffer2 = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdCopyImageToBuffer2 is a legacy command and there is now the VK_KHR_device_address_commands extension "
                   "which contains vkCmdCopyImageToMemoryKHR that can be used instead.\nSee more information about this legacy in "
                   "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBindDescriptorSets2(VkCommandBuffer commandBuffer,
                                                   const VkBindDescriptorSetsInfo* pBindDescriptorSetsInfo,
                                                   const ErrorObject& error_obj) const {
    if (reported_CmdBindDescriptorSets2) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CmdBindDescriptorSets2 = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorSets2 is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CmdBindDescriptorSets2 = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorSets2 is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CmdBindDescriptorSets2 = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorSets2 is a legacy command and there is now the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdPushConstants2(VkCommandBuffer commandBuffer, const VkPushConstantsInfo* pPushConstantsInfo,
                                              const ErrorObject& error_obj) const {
    if (reported_CmdPushConstants2) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CmdPushConstants2 = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdPushConstants2 is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CmdPushConstants2 = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdPushConstants2 is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CmdPushConstants2 = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdPushConstants2 is a legacy command and there is now the VK_EXT_descriptor_heap extension which contains "
                   "the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBindIndexBuffer2(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset,
                                                VkDeviceSize size, VkIndexType indexType, const ErrorObject& error_obj) const {
    if (reported_CmdBindIndexBuffer2) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdBindIndexBuffer2 = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdBindIndexBuffer2 is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
            "which contains vkCmdBindIndexBuffer3KHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdBindIndexBuffer2 = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdBindIndexBuffer2 is a legacy command and this VkDevice supports the VK_KHR_device_address_commands extension "
            "which contains vkCmdBindIndexBuffer3KHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdBindIndexBuffer2 = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdBindIndexBuffer2 is a legacy command and there is now the VK_KHR_device_address_commands extension which "
                   "contains vkCmdBindIndexBuffer3KHR that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Instance::PreCallValidateGetPhysicalDeviceSurfaceCapabilitiesKHR(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface,
                                                                      VkSurfaceCapabilitiesKHR* pSurfaceCapabilities,
                                                                      const ErrorObject& error_obj) const {
    if (reported_GetPhysicalDeviceSurfaceCapabilitiesKHR) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_get_surface_capabilities2)) {
        reported_GetPhysicalDeviceSurfaceCapabilitiesKHR = true;
        LogWarning("WARNING-legacy-gpdsc2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceSurfaceCapabilitiesKHR is a legacy command and this VkInstance enabled the "
                   "VK_KHR_get_surface_capabilities2 extension which contains vkGetPhysicalDeviceSurfaceCapabilities2KHR that can "
                   "be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdsc2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_get_surface_capabilities2)) {
        reported_GetPhysicalDeviceSurfaceCapabilitiesKHR = true;
        LogWarning("WARNING-legacy-gpdsc2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceSurfaceCapabilitiesKHR is a legacy command and this VkInstance supports the "
                   "VK_KHR_get_surface_capabilities2 extension which contains vkGetPhysicalDeviceSurfaceCapabilities2KHR that can "
                   "be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdsc2");
    } else if (legacy_detection_settings.always) {
        reported_GetPhysicalDeviceSurfaceCapabilitiesKHR = true;
        LogWarning(
            "WARNING-legacy-gpdsc2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceSurfaceCapabilitiesKHR is a legacy command and there is now the VK_KHR_get_surface_capabilities2 "
            "extension which contains vkGetPhysicalDeviceSurfaceCapabilities2KHR that can be used instead.\nSee more information "
            "about this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdsc2\nTo "
            "limit warnings by only what the VkInstance currently supports/enables, you can adjust the "
            "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Instance::PreCallValidateGetPhysicalDeviceSurfaceFormatsKHR(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface,
                                                                 uint32_t* pSurfaceFormatCount, VkSurfaceFormatKHR* pSurfaceFormats,
                                                                 const ErrorObject& error_obj) const {
    if (reported_GetPhysicalDeviceSurfaceFormatsKHR) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_get_surface_capabilities2)) {
        reported_GetPhysicalDeviceSurfaceFormatsKHR = true;
        LogWarning("WARNING-legacy-gpdsc2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceSurfaceFormatsKHR is a legacy command and this VkInstance enabled the "
                   "VK_KHR_get_surface_capabilities2 extension which contains vkGetPhysicalDeviceSurfaceFormats2KHR that can be "
                   "used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdsc2");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_get_surface_capabilities2)) {
        reported_GetPhysicalDeviceSurfaceFormatsKHR = true;
        LogWarning("WARNING-legacy-gpdsc2", physicalDevice, error_obj.location,
                   "vkGetPhysicalDeviceSurfaceFormatsKHR is a legacy command and this VkInstance supports the "
                   "VK_KHR_get_surface_capabilities2 extension which contains vkGetPhysicalDeviceSurfaceFormats2KHR that can be "
                   "used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdsc2");
    } else if (legacy_detection_settings.always) {
        reported_GetPhysicalDeviceSurfaceFormatsKHR = true;
        LogWarning(
            "WARNING-legacy-gpdsc2", physicalDevice, error_obj.location,
            "vkGetPhysicalDeviceSurfaceFormatsKHR is a legacy command and there is now the VK_KHR_get_surface_capabilities2 "
            "extension which contains vkGetPhysicalDeviceSurfaceFormats2KHR that can be used instead.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-gpdsc2\nTo limit "
            "warnings by only what the VkInstance currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBindTransformFeedbackBuffers2EXT(VkCommandBuffer commandBuffer, uint32_t firstBinding,
                                                                uint32_t bindingCount,
                                                                const VkBindTransformFeedbackBuffer2InfoEXT* pBindingInfos,
                                                                const ErrorObject& error_obj) const {
    if (reported_CmdBindTransformFeedbackBuffers2EXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_transform_feedback)) {
        reported_CmdBindTransformFeedbackBuffers2EXT = true;
        LogWarning(
            "WARNING-legacy-transform-feedback", device, error_obj.location,
            "vkCmdBindTransformFeedbackBuffers2EXT is a legacy command and this VkDevice enabled the VK_EXT_transform_feedback "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_transform_feedback)) {
        reported_CmdBindTransformFeedbackBuffers2EXT = true;
        LogWarning(
            "WARNING-legacy-transform-feedback", device, error_obj.location,
            "vkCmdBindTransformFeedbackBuffers2EXT is a legacy command and this VkDevice supports the VK_EXT_transform_feedback "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.always) {
        reported_CmdBindTransformFeedbackBuffers2EXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdBindTransformFeedbackBuffers2EXT is a legacy command and there is now the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBeginTransformFeedback2EXT(VkCommandBuffer commandBuffer, uint32_t firstCounterRange,
                                                          uint32_t counterRangeCount,
                                                          const VkBindTransformFeedbackBuffer2InfoEXT* pCounterInfos,
                                                          const ErrorObject& error_obj) const {
    if (reported_CmdBeginTransformFeedback2EXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_transform_feedback)) {
        reported_CmdBeginTransformFeedback2EXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdBeginTransformFeedback2EXT is a legacy command and this VkDevice enabled the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_transform_feedback)) {
        reported_CmdBeginTransformFeedback2EXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdBeginTransformFeedback2EXT is a legacy command and this VkDevice supports the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.always) {
        reported_CmdBeginTransformFeedback2EXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdBeginTransformFeedback2EXT is a legacy command and there is now the VK_EXT_transform_feedback extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback\nTo limit warnings by "
                   "only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdEndTransformFeedback2EXT(VkCommandBuffer commandBuffer, uint32_t firstCounterRange,
                                                        uint32_t counterRangeCount,
                                                        const VkBindTransformFeedbackBuffer2InfoEXT* pCounterInfos,
                                                        const ErrorObject& error_obj) const {
    if (reported_CmdEndTransformFeedback2EXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_transform_feedback)) {
        reported_CmdEndTransformFeedback2EXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdEndTransformFeedback2EXT is a legacy command and this VkDevice enabled the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_transform_feedback)) {
        reported_CmdEndTransformFeedback2EXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdEndTransformFeedback2EXT is a legacy command and this VkDevice supports the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.always) {
        reported_CmdEndTransformFeedback2EXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdEndTransformFeedback2EXT is a legacy command and there is now the VK_EXT_transform_feedback extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback\nTo limit warnings by "
                   "only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdDrawIndirectByteCount2EXT(VkCommandBuffer commandBuffer, uint32_t instanceCount,
                                                         uint32_t firstInstance,
                                                         const VkBindTransformFeedbackBuffer2InfoEXT* pCounterInfo,
                                                         uint32_t counterOffset, uint32_t vertexStride,
                                                         const ErrorObject& error_obj) const {
    if (reported_CmdDrawIndirectByteCount2EXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_transform_feedback)) {
        reported_CmdDrawIndirectByteCount2EXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdDrawIndirectByteCount2EXT is a legacy command and this VkDevice enabled the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_transform_feedback)) {
        reported_CmdDrawIndirectByteCount2EXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdDrawIndirectByteCount2EXT is a legacy command and this VkDevice supports the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.always) {
        reported_CmdDrawIndirectByteCount2EXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdDrawIndirectByteCount2EXT is a legacy command and there is now the VK_EXT_transform_feedback extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback\nTo limit warnings by "
                   "only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdSetDescriptorBufferOffsets2EXT(
    VkCommandBuffer commandBuffer, const VkSetDescriptorBufferOffsetsInfoEXT* pSetDescriptorBufferOffsetsInfo,
    const ErrorObject& error_obj) const {
    if (reported_CmdSetDescriptorBufferOffsets2EXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CmdSetDescriptorBufferOffsets2EXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdSetDescriptorBufferOffsets2EXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CmdSetDescriptorBufferOffsets2EXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdSetDescriptorBufferOffsets2EXT is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CmdSetDescriptorBufferOffsets2EXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdSetDescriptorBufferOffsets2EXT is a legacy command and there is now the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBindDescriptorBufferEmbeddedSamplers2EXT(
    VkCommandBuffer commandBuffer, const VkBindDescriptorBufferEmbeddedSamplersInfoEXT* pBindDescriptorBufferEmbeddedSamplersInfo,
    const ErrorObject& error_obj) const {
    if (reported_CmdBindDescriptorBufferEmbeddedSamplers2EXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CmdBindDescriptorBufferEmbeddedSamplers2EXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkCmdBindDescriptorBufferEmbeddedSamplers2EXT is a legacy command and this VkDevice enabled the "
            "VK_EXT_descriptor_heap extension which contains the new feature to replace it.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CmdBindDescriptorBufferEmbeddedSamplers2EXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkCmdBindDescriptorBufferEmbeddedSamplers2EXT is a legacy command and this VkDevice supports the "
            "VK_EXT_descriptor_heap extension which contains the new feature to replace it.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CmdBindDescriptorBufferEmbeddedSamplers2EXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorBufferEmbeddedSamplers2EXT is a legacy command and there is now the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBindTransformFeedbackBuffersEXT(VkCommandBuffer commandBuffer, uint32_t firstBinding,
                                                               uint32_t bindingCount, const VkBuffer* pBuffers,
                                                               const VkDeviceSize* pOffsets, const VkDeviceSize* pSizes,
                                                               const ErrorObject& error_obj) const {
    if (reported_CmdBindTransformFeedbackBuffersEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_transform_feedback)) {
        reported_CmdBindTransformFeedbackBuffersEXT = true;
        LogWarning(
            "WARNING-legacy-transform-feedback", device, error_obj.location,
            "vkCmdBindTransformFeedbackBuffersEXT is a legacy command and this VkDevice enabled the VK_EXT_transform_feedback "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_transform_feedback)) {
        reported_CmdBindTransformFeedbackBuffersEXT = true;
        LogWarning(
            "WARNING-legacy-transform-feedback", device, error_obj.location,
            "vkCmdBindTransformFeedbackBuffersEXT is a legacy command and this VkDevice supports the VK_EXT_transform_feedback "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.always) {
        reported_CmdBindTransformFeedbackBuffersEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdBindTransformFeedbackBuffersEXT is a legacy command and there is now the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBeginTransformFeedbackEXT(VkCommandBuffer commandBuffer, uint32_t firstCounterBuffer,
                                                         uint32_t counterBufferCount, const VkBuffer* pCounterBuffers,
                                                         const VkDeviceSize* pCounterBufferOffsets,
                                                         const ErrorObject& error_obj) const {
    if (reported_CmdBeginTransformFeedbackEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_transform_feedback)) {
        reported_CmdBeginTransformFeedbackEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdBeginTransformFeedbackEXT is a legacy command and this VkDevice enabled the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_transform_feedback)) {
        reported_CmdBeginTransformFeedbackEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdBeginTransformFeedbackEXT is a legacy command and this VkDevice supports the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.always) {
        reported_CmdBeginTransformFeedbackEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdBeginTransformFeedbackEXT is a legacy command and there is now the VK_EXT_transform_feedback extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback\nTo limit warnings by "
                   "only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdEndTransformFeedbackEXT(VkCommandBuffer commandBuffer, uint32_t firstCounterBuffer,
                                                       uint32_t counterBufferCount, const VkBuffer* pCounterBuffers,
                                                       const VkDeviceSize* pCounterBufferOffsets,
                                                       const ErrorObject& error_obj) const {
    if (reported_CmdEndTransformFeedbackEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_transform_feedback)) {
        reported_CmdEndTransformFeedbackEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdEndTransformFeedbackEXT is a legacy command and this VkDevice enabled the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_transform_feedback)) {
        reported_CmdEndTransformFeedbackEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdEndTransformFeedbackEXT is a legacy command and this VkDevice supports the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.always) {
        reported_CmdEndTransformFeedbackEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdEndTransformFeedbackEXT is a legacy command and there is now the VK_EXT_transform_feedback extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback\nTo limit warnings by "
                   "only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdDrawIndirectByteCountEXT(VkCommandBuffer commandBuffer, uint32_t instanceCount,
                                                        uint32_t firstInstance, VkBuffer counterBuffer,
                                                        VkDeviceSize counterBufferOffset, uint32_t counterOffset,
                                                        uint32_t vertexStride, const ErrorObject& error_obj) const {
    if (reported_CmdDrawIndirectByteCountEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_transform_feedback)) {
        reported_CmdDrawIndirectByteCountEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdDrawIndirectByteCountEXT is a legacy command and this VkDevice enabled the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_transform_feedback)) {
        reported_CmdDrawIndirectByteCountEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdDrawIndirectByteCountEXT is a legacy command and this VkDevice supports the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.always) {
        reported_CmdDrawIndirectByteCountEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdDrawIndirectByteCountEXT is a legacy command and there is now the VK_EXT_transform_feedback extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback\nTo limit warnings by "
                   "only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBeginConditionalRenderingEXT(VkCommandBuffer commandBuffer,
                                                            const VkConditionalRenderingBeginInfoEXT* pConditionalRenderingBegin,
                                                            const ErrorObject& error_obj) const {
    if (reported_CmdBeginConditionalRenderingEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdBeginConditionalRenderingEXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdBeginConditionalRenderingEXT is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands "
            "extension which contains vkCmdBeginConditionalRendering2EXT that can be used instead.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdBeginConditionalRenderingEXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdBeginConditionalRenderingEXT is a legacy command and this VkDevice supports the VK_KHR_device_address_commands "
            "extension which contains vkCmdBeginConditionalRendering2EXT that can be used instead.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdBeginConditionalRenderingEXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdBeginConditionalRenderingEXT is a legacy command and there is now the VK_KHR_device_address_commands extension "
            "which contains vkCmdBeginConditionalRendering2EXT that can be used instead.\nSee more information about this legacy "
            "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
            "warnings by only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdWriteBufferMarker2AMD(VkCommandBuffer commandBuffer, VkPipelineStageFlags2 stage, VkBuffer dstBuffer,
                                                     VkDeviceSize dstOffset, uint32_t marker, const ErrorObject& error_obj) const {
    if (reported_CmdWriteBufferMarker2AMD) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdWriteBufferMarker2AMD = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdWriteBufferMarker2AMD is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
            "which contains vkCmdWriteMarkerToMemoryAMD that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdWriteBufferMarker2AMD = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdWriteBufferMarker2AMD is a legacy command and this VkDevice supports the VK_KHR_device_address_commands "
            "extension which contains vkCmdWriteMarkerToMemoryAMD that can be used instead.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdWriteBufferMarker2AMD = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdWriteBufferMarker2AMD is a legacy command and there is now the VK_KHR_device_address_commands extension "
                   "which contains vkCmdWriteMarkerToMemoryAMD that can be used instead.\nSee more information about this legacy "
                   "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo "
                   "limit warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBindVertexBuffers2EXT(VkCommandBuffer commandBuffer, uint32_t firstBinding, uint32_t bindingCount,
                                                     const VkBuffer* pBuffers, const VkDeviceSize* pOffsets,
                                                     const VkDeviceSize* pSizes, const VkDeviceSize* pStrides,
                                                     const ErrorObject& error_obj) const {
    if (reported_CmdBindVertexBuffers2EXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdBindVertexBuffers2EXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdBindVertexBuffers2EXT is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands extension "
            "which contains vkCmdBindVertexBuffers3KHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdBindVertexBuffers2EXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdBindVertexBuffers2EXT is a legacy command and this VkDevice supports the VK_KHR_device_address_commands "
            "extension which contains vkCmdBindVertexBuffers3KHR that can be used instead.\nSee more information about this legacy "
            "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdBindVertexBuffers2EXT = true;
        LogWarning("WARNING-legacy-buffer-commands", device, error_obj.location,
                   "vkCmdBindVertexBuffers2EXT is a legacy command and there is now the VK_KHR_device_address_commands extension "
                   "which contains vkCmdBindVertexBuffers3KHR that can be used instead.\nSee more information about this legacy in "
                   "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateGetDescriptorSetLayoutSizeEXT(VkDevice device, VkDescriptorSetLayout layout,
                                                          VkDeviceSize* pLayoutSizeInBytes, const ErrorObject& error_obj) const {
    if (reported_GetDescriptorSetLayoutSizeEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_GetDescriptorSetLayoutSizeEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetDescriptorSetLayoutSizeEXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_GetDescriptorSetLayoutSizeEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetDescriptorSetLayoutSizeEXT is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_GetDescriptorSetLayoutSizeEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetDescriptorSetLayoutSizeEXT is a legacy command and there is now the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateGetDescriptorSetLayoutBindingOffsetEXT(VkDevice device, VkDescriptorSetLayout layout, uint32_t binding,
                                                                   VkDeviceSize* pOffset, const ErrorObject& error_obj) const {
    if (reported_GetDescriptorSetLayoutBindingOffsetEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_GetDescriptorSetLayoutBindingOffsetEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetDescriptorSetLayoutBindingOffsetEXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_GetDescriptorSetLayoutBindingOffsetEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetDescriptorSetLayoutBindingOffsetEXT is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_GetDescriptorSetLayoutBindingOffsetEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetDescriptorSetLayoutBindingOffsetEXT is a legacy command and there is now the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateGetDescriptorEXT(VkDevice device, const VkDescriptorGetInfoEXT* pDescriptorInfo, size_t dataSize,
                                             void* pDescriptor, const ErrorObject& error_obj) const {
    if (reported_GetDescriptorEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_GetDescriptorEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetDescriptorEXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_GetDescriptorEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetDescriptorEXT is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_GetDescriptorEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetDescriptorEXT is a legacy command and there is now the VK_EXT_descriptor_heap extension which contains "
                   "the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBindDescriptorBuffersEXT(VkCommandBuffer commandBuffer, uint32_t bufferCount,
                                                        const VkDescriptorBufferBindingInfoEXT* pBindingInfos,
                                                        const ErrorObject& error_obj) const {
    if (reported_CmdBindDescriptorBuffersEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CmdBindDescriptorBuffersEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorBuffersEXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CmdBindDescriptorBuffersEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorBuffersEXT is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CmdBindDescriptorBuffersEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorBuffersEXT is a legacy command and there is now the VK_EXT_descriptor_heap extension which "
                   "contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdSetDescriptorBufferOffsetsEXT(VkCommandBuffer commandBuffer, VkPipelineBindPoint pipelineBindPoint,
                                                             VkPipelineLayout layout, uint32_t firstSet, uint32_t setCount,
                                                             const uint32_t* pBufferIndices, const VkDeviceSize* pOffsets,
                                                             const ErrorObject& error_obj) const {
    if (reported_CmdSetDescriptorBufferOffsetsEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CmdSetDescriptorBufferOffsetsEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdSetDescriptorBufferOffsetsEXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CmdSetDescriptorBufferOffsetsEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdSetDescriptorBufferOffsetsEXT is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CmdSetDescriptorBufferOffsetsEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdSetDescriptorBufferOffsetsEXT is a legacy command and there is now the VK_EXT_descriptor_heap extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit warnings by only "
                   "what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdBindDescriptorBufferEmbeddedSamplersEXT(VkCommandBuffer commandBuffer,
                                                                       VkPipelineBindPoint pipelineBindPoint,
                                                                       VkPipelineLayout layout, uint32_t set,
                                                                       const ErrorObject& error_obj) const {
    if (reported_CmdBindDescriptorBufferEmbeddedSamplersEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_CmdBindDescriptorBufferEmbeddedSamplersEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkCmdBindDescriptorBufferEmbeddedSamplersEXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_CmdBindDescriptorBufferEmbeddedSamplersEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkCmdBindDescriptorBufferEmbeddedSamplersEXT is a legacy command and this VkDevice supports the "
            "VK_EXT_descriptor_heap extension which contains the new feature to replace it.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_CmdBindDescriptorBufferEmbeddedSamplersEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkCmdBindDescriptorBufferEmbeddedSamplersEXT is a legacy command and there is now the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateGetBufferOpaqueCaptureDescriptorDataEXT(VkDevice device,
                                                                    const VkBufferCaptureDescriptorDataInfoEXT* pInfo, void* pData,
                                                                    const ErrorObject& error_obj) const {
    if (reported_GetBufferOpaqueCaptureDescriptorDataEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_GetBufferOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetBufferOpaqueCaptureDescriptorDataEXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_GetBufferOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetBufferOpaqueCaptureDescriptorDataEXT is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_GetBufferOpaqueCaptureDescriptorDataEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetBufferOpaqueCaptureDescriptorDataEXT is a legacy command and there is now the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateGetImageOpaqueCaptureDescriptorDataEXT(VkDevice device,
                                                                   const VkImageCaptureDescriptorDataInfoEXT* pInfo, void* pData,
                                                                   const ErrorObject& error_obj) const {
    if (reported_GetImageOpaqueCaptureDescriptorDataEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_GetImageOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetImageOpaqueCaptureDescriptorDataEXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_GetImageOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetImageOpaqueCaptureDescriptorDataEXT is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_GetImageOpaqueCaptureDescriptorDataEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetImageOpaqueCaptureDescriptorDataEXT is a legacy command and there is now the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateGetImageViewOpaqueCaptureDescriptorDataEXT(VkDevice device,
                                                                       const VkImageViewCaptureDescriptorDataInfoEXT* pInfo,
                                                                       void* pData, const ErrorObject& error_obj) const {
    if (reported_GetImageViewOpaqueCaptureDescriptorDataEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_GetImageViewOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetImageViewOpaqueCaptureDescriptorDataEXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_GetImageViewOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetImageViewOpaqueCaptureDescriptorDataEXT is a legacy command and this VkDevice supports the "
            "VK_EXT_descriptor_heap extension which contains the new feature to replace it.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_GetImageViewOpaqueCaptureDescriptorDataEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetImageViewOpaqueCaptureDescriptorDataEXT is a legacy command and there is now the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateGetSamplerOpaqueCaptureDescriptorDataEXT(VkDevice device,
                                                                     const VkSamplerCaptureDescriptorDataInfoEXT* pInfo,
                                                                     void* pData, const ErrorObject& error_obj) const {
    if (reported_GetSamplerOpaqueCaptureDescriptorDataEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_GetSamplerOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetSamplerOpaqueCaptureDescriptorDataEXT is a legacy command and this VkDevice enabled the VK_EXT_descriptor_heap "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_GetSamplerOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetSamplerOpaqueCaptureDescriptorDataEXT is a legacy command and this VkDevice supports the VK_EXT_descriptor_heap "
            "extension which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
            "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_GetSamplerOpaqueCaptureDescriptorDataEXT = true;
        LogWarning("WARNING-legacy-descriptor-sets", device, error_obj.location,
                   "vkGetSamplerOpaqueCaptureDescriptorDataEXT is a legacy command and there is now the VK_EXT_descriptor_heap "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateGetAccelerationStructureOpaqueCaptureDescriptorDataEXT(
    VkDevice device, const VkAccelerationStructureCaptureDescriptorDataInfoEXT* pInfo, void* pData,
    const ErrorObject& error_obj) const {
    if (reported_GetAccelerationStructureOpaqueCaptureDescriptorDataEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_descriptor_heap)) {
        reported_GetAccelerationStructureOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetAccelerationStructureOpaqueCaptureDescriptorDataEXT is a legacy command and this VkDevice enabled the "
            "VK_EXT_descriptor_heap extension which contains the new feature to replace it.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_descriptor_heap)) {
        reported_GetAccelerationStructureOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetAccelerationStructureOpaqueCaptureDescriptorDataEXT is a legacy command and this VkDevice supports the "
            "VK_EXT_descriptor_heap extension which contains the new feature to replace it.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets");
    } else if (legacy_detection_settings.always) {
        reported_GetAccelerationStructureOpaqueCaptureDescriptorDataEXT = true;
        LogWarning(
            "WARNING-legacy-descriptor-sets", device, error_obj.location,
            "vkGetAccelerationStructureOpaqueCaptureDescriptorDataEXT is a legacy command and there is now the "
            "VK_EXT_descriptor_heap extension which contains the new feature to replace it.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-descriptor-sets\nTo "
            "limit warnings by only what the VkDevice currently supports/enables, you can adjust the "
            "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateBuildMicromapsEXT(VkDevice device, VkDeferredOperationKHR deferredOperation, uint32_t infoCount,
                                              const VkMicromapBuildInfoEXT* pInfos, const ErrorObject& error_obj) const {
    if (reported_BuildMicromapsEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_opacity_micromap)) {
        reported_BuildMicromapsEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkBuildMicromapsEXT is a legacy command and this VkDevice enabled the VK_EXT_opacity_micromap extension which "
                   "contains vkCmdBuildMicromapsEXT that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_opacity_micromap)) {
        reported_BuildMicromapsEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkBuildMicromapsEXT is a legacy command and this VkDevice supports the VK_EXT_opacity_micromap extension which "
                   "contains vkCmdBuildMicromapsEXT that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.always) {
        reported_BuildMicromapsEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkBuildMicromapsEXT is a legacy command and there is now the VK_EXT_opacity_micromap extension which contains "
                   "vkCmdBuildMicromapsEXT that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCopyMicromapEXT(VkDevice device, VkDeferredOperationKHR deferredOperation,
                                            const VkCopyMicromapInfoEXT* pInfo, const ErrorObject& error_obj) const {
    if (reported_CopyMicromapEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_opacity_micromap)) {
        reported_CopyMicromapEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMicromapEXT is a legacy command and this VkDevice enabled the VK_EXT_opacity_micromap extension which "
                   "contains vkCmdCopyMicromapEXT that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_opacity_micromap)) {
        reported_CopyMicromapEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMicromapEXT is a legacy command and this VkDevice supports the VK_EXT_opacity_micromap extension which "
                   "contains vkCmdCopyMicromapEXT that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.always) {
        reported_CopyMicromapEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMicromapEXT is a legacy command and there is now the VK_EXT_opacity_micromap extension which contains "
                   "vkCmdCopyMicromapEXT that can be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCopyMicromapToMemoryEXT(VkDevice device, VkDeferredOperationKHR deferredOperation,
                                                    const VkCopyMicromapToMemoryInfoEXT* pInfo,
                                                    const ErrorObject& error_obj) const {
    if (reported_CopyMicromapToMemoryEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_opacity_micromap)) {
        reported_CopyMicromapToMemoryEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMicromapToMemoryEXT is a legacy command and this VkDevice enabled the VK_EXT_opacity_micromap extension "
                   "which contains vkCmdCopyMicromapToMemoryEXT that can be used instead.\nSee more information about this legacy "
                   "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_opacity_micromap)) {
        reported_CopyMicromapToMemoryEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMicromapToMemoryEXT is a legacy command and this VkDevice supports the VK_EXT_opacity_micromap extension "
                   "which contains vkCmdCopyMicromapToMemoryEXT that can be used instead.\nSee more information about this legacy "
                   "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.always) {
        reported_CopyMicromapToMemoryEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMicromapToMemoryEXT is a legacy command and there is now the VK_EXT_opacity_micromap extension which "
                   "contains vkCmdCopyMicromapToMemoryEXT that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCopyMemoryToMicromapEXT(VkDevice device, VkDeferredOperationKHR deferredOperation,
                                                    const VkCopyMemoryToMicromapInfoEXT* pInfo,
                                                    const ErrorObject& error_obj) const {
    if (reported_CopyMemoryToMicromapEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_opacity_micromap)) {
        reported_CopyMemoryToMicromapEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMemoryToMicromapEXT is a legacy command and this VkDevice enabled the VK_EXT_opacity_micromap extension "
                   "which contains vkCmdCopyMemoryToMicromapEXT that can be used instead.\nSee more information about this legacy "
                   "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_opacity_micromap)) {
        reported_CopyMemoryToMicromapEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMemoryToMicromapEXT is a legacy command and this VkDevice supports the VK_EXT_opacity_micromap extension "
                   "which contains vkCmdCopyMemoryToMicromapEXT that can be used instead.\nSee more information about this legacy "
                   "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.always) {
        reported_CopyMemoryToMicromapEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMemoryToMicromapEXT is a legacy command and there is now the VK_EXT_opacity_micromap extension which "
                   "contains vkCmdCopyMemoryToMicromapEXT that can be used instead.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateWriteMicromapsPropertiesEXT(VkDevice device, uint32_t micromapCount, const VkMicromapEXT* pMicromaps,
                                                        VkQueryType queryType, size_t dataSize, void* pData, size_t stride,
                                                        const ErrorObject& error_obj) const {
    if (reported_WriteMicromapsPropertiesEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_opacity_micromap)) {
        reported_WriteMicromapsPropertiesEXT = true;
        LogWarning(
            "WARNING-legacy-host-builds", device, error_obj.location,
            "vkWriteMicromapsPropertiesEXT is a legacy command and this VkDevice enabled the VK_EXT_opacity_micromap extension "
            "which contains vkCmdWriteMicromapsPropertiesEXT that can be used instead.\nSee more information about this legacy in "
            "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_opacity_micromap)) {
        reported_WriteMicromapsPropertiesEXT = true;
        LogWarning(
            "WARNING-legacy-host-builds", device, error_obj.location,
            "vkWriteMicromapsPropertiesEXT is a legacy command and this VkDevice supports the VK_EXT_opacity_micromap extension "
            "which contains vkCmdWriteMicromapsPropertiesEXT that can be used instead.\nSee more information about this legacy in "
            "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.always) {
        reported_WriteMicromapsPropertiesEXT = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkWriteMicromapsPropertiesEXT is a legacy command and there is now the VK_EXT_opacity_micromap extension which "
                   "contains vkCmdWriteMicromapsPropertiesEXT that can be used instead.\nSee more information about this legacy in "
                   "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds\nTo limit "
                   "warnings by only what the VkDevice currently supports/enables, you can adjust the "
                   "VK_LAYER_LEGACY_DETECTION_MODE (legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdSetRasterizationStreamEXT(VkCommandBuffer commandBuffer, uint32_t rasterizationStream,
                                                         const ErrorObject& error_obj) const {
    if (reported_CmdSetRasterizationStreamEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_ext_transform_feedback)) {
        reported_CmdSetRasterizationStreamEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdSetRasterizationStreamEXT is a legacy command and this VkDevice enabled the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_ext_transform_feedback)) {
        reported_CmdSetRasterizationStreamEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdSetRasterizationStreamEXT is a legacy command and this VkDevice supports the VK_EXT_transform_feedback "
                   "extension which contains the new feature to replace it.\nSee more information about this legacy in the "
                   "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback");
    } else if (legacy_detection_settings.always) {
        reported_CmdSetRasterizationStreamEXT = true;
        LogWarning("WARNING-legacy-transform-feedback", device, error_obj.location,
                   "vkCmdSetRasterizationStreamEXT is a legacy command and there is now the VK_EXT_transform_feedback extension "
                   "which contains the new feature to replace it.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-transform-feedback\nTo limit warnings by "
                   "only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCreateAccelerationStructureKHR(VkDevice device, const VkAccelerationStructureCreateInfoKHR* pCreateInfo,
                                                           const VkAllocationCallbacks* pAllocator,
                                                           VkAccelerationStructureKHR* pAccelerationStructure,
                                                           const ErrorObject& error_obj) const {
    if (reported_CreateAccelerationStructureKHR) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CreateAccelerationStructureKHR = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCreateAccelerationStructureKHR is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands "
            "extension which contains vkCreateAccelerationStructure2KHR that can be used instead.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CreateAccelerationStructureKHR = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCreateAccelerationStructureKHR is a legacy command and this VkDevice supports the VK_KHR_device_address_commands "
            "extension which contains vkCreateAccelerationStructure2KHR that can be used instead.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CreateAccelerationStructureKHR = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCreateAccelerationStructureKHR is a legacy command and there is now the VK_KHR_device_address_commands extension "
            "which contains vkCreateAccelerationStructure2KHR that can be used instead.\nSee more information about this legacy in "
            "the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
            "warnings by only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateBuildAccelerationStructuresKHR(VkDevice device, VkDeferredOperationKHR deferredOperation,
                                                           uint32_t infoCount,
                                                           const VkAccelerationStructureBuildGeometryInfoKHR* pInfos,
                                                           const VkAccelerationStructureBuildRangeInfoKHR* const* ppBuildRangeInfos,
                                                           const ErrorObject& error_obj) const {
    if (reported_BuildAccelerationStructuresKHR) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_acceleration_structure)) {
        reported_BuildAccelerationStructuresKHR = true;
        LogWarning(
            "WARNING-legacy-host-builds", device, error_obj.location,
            "vkBuildAccelerationStructuresKHR is a legacy command and this VkDevice enabled the VK_KHR_acceleration_structure "
            "extension which contains vkCmdBuildAccelerationStructuresKHR that can be used instead.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_acceleration_structure)) {
        reported_BuildAccelerationStructuresKHR = true;
        LogWarning(
            "WARNING-legacy-host-builds", device, error_obj.location,
            "vkBuildAccelerationStructuresKHR is a legacy command and this VkDevice supports the VK_KHR_acceleration_structure "
            "extension which contains vkCmdBuildAccelerationStructuresKHR that can be used instead.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.always) {
        reported_BuildAccelerationStructuresKHR = true;
        LogWarning(
            "WARNING-legacy-host-builds", device, error_obj.location,
            "vkBuildAccelerationStructuresKHR is a legacy command and there is now the VK_KHR_acceleration_structure extension "
            "which contains vkCmdBuildAccelerationStructuresKHR that can be used instead.\nSee more information about this legacy "
            "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds\nTo limit "
            "warnings by only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCopyAccelerationStructureKHR(VkDevice device, VkDeferredOperationKHR deferredOperation,
                                                         const VkCopyAccelerationStructureInfoKHR* pInfo,
                                                         const ErrorObject& error_obj) const {
    if (reported_CopyAccelerationStructureKHR) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_acceleration_structure)) {
        reported_CopyAccelerationStructureKHR = true;
        LogWarning(
            "WARNING-legacy-host-builds", device, error_obj.location,
            "vkCopyAccelerationStructureKHR is a legacy command and this VkDevice enabled the VK_KHR_acceleration_structure "
            "extension which contains vkCmdCopyAccelerationStructureKHR that can be used instead.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_acceleration_structure)) {
        reported_CopyAccelerationStructureKHR = true;
        LogWarning(
            "WARNING-legacy-host-builds", device, error_obj.location,
            "vkCopyAccelerationStructureKHR is a legacy command and this VkDevice supports the VK_KHR_acceleration_structure "
            "extension which contains vkCmdCopyAccelerationStructureKHR that can be used instead.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.always) {
        reported_CopyAccelerationStructureKHR = true;
        LogWarning(
            "WARNING-legacy-host-builds", device, error_obj.location,
            "vkCopyAccelerationStructureKHR is a legacy command and there is now the VK_KHR_acceleration_structure extension which "
            "contains vkCmdCopyAccelerationStructureKHR that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds\nTo limit warnings by "
            "only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCopyAccelerationStructureToMemoryKHR(VkDevice device, VkDeferredOperationKHR deferredOperation,
                                                                 const VkCopyAccelerationStructureToMemoryInfoKHR* pInfo,
                                                                 const ErrorObject& error_obj) const {
    if (reported_CopyAccelerationStructureToMemoryKHR) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_acceleration_structure)) {
        reported_CopyAccelerationStructureToMemoryKHR = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyAccelerationStructureToMemoryKHR is a legacy command and this VkDevice enabled the "
                   "VK_KHR_acceleration_structure extension which contains vkCmdCopyAccelerationStructureToMemoryKHR that can be "
                   "used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_acceleration_structure)) {
        reported_CopyAccelerationStructureToMemoryKHR = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyAccelerationStructureToMemoryKHR is a legacy command and this VkDevice supports the "
                   "VK_KHR_acceleration_structure extension which contains vkCmdCopyAccelerationStructureToMemoryKHR that can be "
                   "used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.always) {
        reported_CopyAccelerationStructureToMemoryKHR = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyAccelerationStructureToMemoryKHR is a legacy command and there is now the VK_KHR_acceleration_structure "
                   "extension which contains vkCmdCopyAccelerationStructureToMemoryKHR that can be used instead.\nSee more "
                   "information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCopyMemoryToAccelerationStructureKHR(VkDevice device, VkDeferredOperationKHR deferredOperation,
                                                                 const VkCopyMemoryToAccelerationStructureInfoKHR* pInfo,
                                                                 const ErrorObject& error_obj) const {
    if (reported_CopyMemoryToAccelerationStructureKHR) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_acceleration_structure)) {
        reported_CopyMemoryToAccelerationStructureKHR = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMemoryToAccelerationStructureKHR is a legacy command and this VkDevice enabled the "
                   "VK_KHR_acceleration_structure extension which contains vkCmdCopyMemoryToAccelerationStructureKHR that can be "
                   "used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_acceleration_structure)) {
        reported_CopyMemoryToAccelerationStructureKHR = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMemoryToAccelerationStructureKHR is a legacy command and this VkDevice supports the "
                   "VK_KHR_acceleration_structure extension which contains vkCmdCopyMemoryToAccelerationStructureKHR that can be "
                   "used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.always) {
        reported_CopyMemoryToAccelerationStructureKHR = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkCopyMemoryToAccelerationStructureKHR is a legacy command and there is now the VK_KHR_acceleration_structure "
                   "extension which contains vkCmdCopyMemoryToAccelerationStructureKHR that can be used instead.\nSee more "
                   "information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateWriteAccelerationStructuresPropertiesKHR(VkDevice device, uint32_t accelerationStructureCount,
                                                                     const VkAccelerationStructureKHR* pAccelerationStructures,
                                                                     VkQueryType queryType, size_t dataSize, void* pData,
                                                                     size_t stride, const ErrorObject& error_obj) const {
    if (reported_WriteAccelerationStructuresPropertiesKHR) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_acceleration_structure)) {
        reported_WriteAccelerationStructuresPropertiesKHR = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkWriteAccelerationStructuresPropertiesKHR is a legacy command and this VkDevice enabled the "
                   "VK_KHR_acceleration_structure extension which contains vkCmdWriteAccelerationStructuresPropertiesKHR that can "
                   "be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_acceleration_structure)) {
        reported_WriteAccelerationStructuresPropertiesKHR = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkWriteAccelerationStructuresPropertiesKHR is a legacy command and this VkDevice supports the "
                   "VK_KHR_acceleration_structure extension which contains vkCmdWriteAccelerationStructuresPropertiesKHR that can "
                   "be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds");
    } else if (legacy_detection_settings.always) {
        reported_WriteAccelerationStructuresPropertiesKHR = true;
        LogWarning("WARNING-legacy-host-builds", device, error_obj.location,
                   "vkWriteAccelerationStructuresPropertiesKHR is a legacy command and there is now the "
                   "VK_KHR_acceleration_structure extension which contains vkCmdWriteAccelerationStructuresPropertiesKHR that can "
                   "be used instead.\nSee more information about this legacy in the specification: "
                   "https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-host-builds\nTo limit warnings by only what "
                   "the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
                   "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdDrawMeshTasksIndirectEXT(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset,
                                                        uint32_t drawCount, uint32_t stride, const ErrorObject& error_obj) const {
    if (reported_CmdDrawMeshTasksIndirectEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawMeshTasksIndirectEXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawMeshTasksIndirectEXT is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands "
            "extension which contains vkCmdDrawMeshTasksIndirect2EXT that can be used instead.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawMeshTasksIndirectEXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawMeshTasksIndirectEXT is a legacy command and this VkDevice supports the VK_KHR_device_address_commands "
            "extension which contains vkCmdDrawMeshTasksIndirect2EXT that can be used instead.\nSee more information about this "
            "legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdDrawMeshTasksIndirectEXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawMeshTasksIndirectEXT is a legacy command and there is now the VK_KHR_device_address_commands extension which "
            "contains vkCmdDrawMeshTasksIndirect2EXT that can be used instead.\nSee more information about this legacy in the "
            "specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit warnings "
            "by only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

bool Device::PreCallValidateCmdDrawMeshTasksIndirectCountEXT(VkCommandBuffer commandBuffer, VkBuffer buffer, VkDeviceSize offset,
                                                             VkBuffer countBuffer, VkDeviceSize countBufferOffset,
                                                             uint32_t maxDrawCount, uint32_t stride,
                                                             const ErrorObject& error_obj) const {
    if (reported_CmdDrawMeshTasksIndirectCountEXT) return false;

    if (legacy_detection_settings.only_enabled && IsExtEnabled(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawMeshTasksIndirectCountEXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawMeshTasksIndirectCountEXT is a legacy command and this VkDevice enabled the VK_KHR_device_address_commands "
            "extension which contains vkCmdDrawMeshTasksIndirectCount2EXT that can be used instead.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.only_supported && IsExtSupported(extensions.vk_khr_device_address_commands)) {
        reported_CmdDrawMeshTasksIndirectCountEXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawMeshTasksIndirectCountEXT is a legacy command and this VkDevice supports the VK_KHR_device_address_commands "
            "extension which contains vkCmdDrawMeshTasksIndirectCount2EXT that can be used instead.\nSee more information about "
            "this legacy in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands");
    } else if (legacy_detection_settings.always) {
        reported_CmdDrawMeshTasksIndirectCountEXT = true;
        LogWarning(
            "WARNING-legacy-buffer-commands", device, error_obj.location,
            "vkCmdDrawMeshTasksIndirectCountEXT is a legacy command and there is now the VK_KHR_device_address_commands extension "
            "which contains vkCmdDrawMeshTasksIndirectCount2EXT that can be used instead.\nSee more information about this legacy "
            "in the specification: https://docs.vulkan.org/spec/latest/appendices/legacy.html#legacy-buffer-commands\nTo limit "
            "warnings by only what the VkDevice currently supports/enables, you can adjust the VK_LAYER_LEGACY_DETECTION_MODE "
            "(legacy_detection_mode) setting.");
    }
    return false;
}

ExtensionData GetExtensionData(vvl::Extension extension_name) {
    static const ExtensionData empty_data{Reason::Empty, vvl::Extension::Empty};
    static const vvl::unordered_map<vvl::Extension, ExtensionData> legacy_extensions = {
        {vvl::Extension::_VK_KHR_sampler_mirror_clamp_to_edge, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_dynamic_rendering, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_KHR_multiview, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_get_physical_device_properties2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_device_group, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_shader_draw_parameters, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_maintenance1, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_device_group_creation, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_external_memory_capabilities, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_external_memory, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_external_semaphore_capabilities, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_external_semaphore, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_push_descriptor, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_shader_float16_int8, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_16bit_storage, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_descriptor_update_template, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_imageless_framebuffer, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_create_renderpass2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_external_fence_capabilities, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_external_fence, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_maintenance2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_variable_pointers, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_dedicated_allocation, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_storage_buffer_storage_class, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_relaxed_block_layout, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_get_memory_requirements2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_image_format_list, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_sampler_ycbcr_conversion, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_bind_memory2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_maintenance3, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_KHR_draw_indirect_count, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_shader_subgroup_extended_types, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_8bit_storage, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_shader_atomic_int64, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_global_priority, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_driver_properties, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_shader_float_controls, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_depth_stencil_resolve, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_timeline_semaphore, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_vulkan_memory_model, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_shader_terminate_invocation, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_KHR_dynamic_rendering_local_read, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_spirv_1_4, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_separate_depth_stencil_layouts, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_uniform_buffer_standard_layout, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_buffer_device_address, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_KHR_map_memory2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_shader_integer_dot_product, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_KHR_shader_non_semantic_info, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_KHR_synchronization2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_KHR_zero_initialize_workgroup_memory, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_KHR_copy_commands2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_KHR_format_feature_flags2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_KHR_maintenance4, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_KHR_shader_subgroup_rotate, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_maintenance5, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_vertex_attribute_divisor, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_load_store_op_none, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_shader_float_controls2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_index_type_uint8, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_line_rasterization, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_shader_expect_assume, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_KHR_maintenance6, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_EXT_debug_report, {Reason::Superseded, {vvl::Extension::_VK_EXT_debug_utils}}},
        {vvl::Extension::_VK_NV_glsl_shader, {Reason::Superseded, {vvl::Extension::Empty}}},
        {vvl::Extension::_VK_EXT_debug_marker, {Reason::Promoted, {vvl::Extension::_VK_EXT_debug_utils}}},
        {vvl::Extension::_VK_NV_dedicated_allocation, {Reason::Superseded, {vvl::Extension::_VK_KHR_dedicated_allocation}}},
        {vvl::Extension::_VK_AMD_draw_indirect_count, {Reason::Promoted, {vvl::Extension::_VK_KHR_draw_indirect_count}}},
        {vvl::Extension::_VK_AMD_negative_viewport_height, {Reason::Obsoleted, {vvl::Extension::_VK_KHR_maintenance1}}},
        {vvl::Extension::_VK_AMD_gpu_shader_half_float, {Reason::Superseded, {vvl::Extension::_VK_KHR_shader_float16_int8}}},
        {vvl::Extension::_VK_IMG_format_pvrtc, {Reason::Superseded, {vvl::Extension::Empty}}},
        {vvl::Extension::_VK_NV_external_memory_capabilities,
         {Reason::Superseded, {vvl::Extension::_VK_KHR_external_memory_capabilities}}},
        {vvl::Extension::_VK_NV_external_memory, {Reason::Superseded, {vvl::Extension::_VK_KHR_external_memory}}},
        {vvl::Extension::_VK_NV_external_memory_win32, {Reason::Superseded, {vvl::Extension::_VK_KHR_external_memory_win32}}},
        {vvl::Extension::_VK_NV_win32_keyed_mutex, {Reason::Promoted, {vvl::Extension::_VK_KHR_win32_keyed_mutex}}},
        {vvl::Extension::_VK_EXT_validation_flags, {Reason::Superseded, {vvl::Extension::_VK_EXT_layer_settings}}},
        {vvl::Extension::_VK_EXT_shader_subgroup_ballot, {Reason::Superseded, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_EXT_shader_subgroup_vote, {Reason::Superseded, {vvl::Version::_VK_VERSION_1_1}}},
        {vvl::Extension::_VK_EXT_texture_compression_astc_hdr, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_pipeline_robustness, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_MVK_ios_surface, {Reason::Superseded, {vvl::Extension::_VK_EXT_metal_surface}}},
        {vvl::Extension::_VK_MVK_macos_surface, {Reason::Superseded, {vvl::Extension::_VK_EXT_metal_surface}}},
        {vvl::Extension::_VK_EXT_sampler_filter_minmax, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_AMD_gpu_shader_int16, {Reason::Superseded, {vvl::Extension::_VK_KHR_shader_float16_int8}}},
        {vvl::Extension::_VK_EXT_inline_uniform_block, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_descriptor_indexing, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_EXT_shader_viewport_index_layer, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_NV_ray_tracing, {Reason::Superseded, {vvl::Extension::_VK_KHR_ray_tracing_pipeline}}},
        {vvl::Extension::_VK_QCOM_render_pass_shader_resolve, {Reason::Promoted, {vvl::Extension::_VK_EXT_custom_resolve}}},
        {vvl::Extension::_VK_EXT_global_priority, {Reason::Promoted, {vvl::Extension::_VK_KHR_global_priority}}},
        {vvl::Extension::_VK_EXT_calibrated_timestamps, {Reason::Promoted, {vvl::Extension::_VK_KHR_calibrated_timestamps}}},
        {vvl::Extension::_VK_EXT_vertex_attribute_divisor, {Reason::Promoted, {vvl::Extension::_VK_KHR_vertex_attribute_divisor}}},
        {vvl::Extension::_VK_EXT_pipeline_creation_feedback, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_NV_shader_subgroup_partitioned,
         {Reason::Promoted, {vvl::Extension::_VK_EXT_shader_subgroup_partitioned}}},
        {vvl::Extension::_VK_NV_compute_shader_derivatives,
         {Reason::Promoted, {vvl::Extension::_VK_KHR_compute_shader_derivatives}}},
        {vvl::Extension::_VK_NV_fragment_shader_barycentric,
         {Reason::Promoted, {vvl::Extension::_VK_KHR_fragment_shader_barycentric}}},
        {vvl::Extension::_VK_EXT_scalar_block_layout, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_EXT_subgroup_size_control, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_buffer_device_address, {Reason::Superseded, {vvl::Extension::_VK_KHR_buffer_device_address}}},
        {vvl::Extension::_VK_EXT_tooling_info, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_separate_stencil_usage, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_EXT_validation_features, {Reason::Superseded, {vvl::Extension::_VK_EXT_layer_settings}}},
        {vvl::Extension::_VK_EXT_line_rasterization, {Reason::Promoted, {vvl::Extension::_VK_KHR_line_rasterization}}},
        {vvl::Extension::_VK_EXT_host_query_reset, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_2}}},
        {vvl::Extension::_VK_EXT_index_type_uint8, {Reason::Promoted, {vvl::Extension::_VK_KHR_index_type_uint8}}},
        {vvl::Extension::_VK_EXT_extended_dynamic_state, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_host_image_copy, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_EXT_surface_maintenance1, {Reason::Promoted, {vvl::Extension::_VK_KHR_surface_maintenance1}}},
        {vvl::Extension::_VK_EXT_swapchain_maintenance1, {Reason::Promoted, {vvl::Extension::_VK_KHR_swapchain_maintenance1}}},
        {vvl::Extension::_VK_EXT_shader_demote_to_helper_invocation, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_texel_buffer_alignment, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_robustness2, {Reason::Promoted, {vvl::Extension::_VK_KHR_robustness2}}},
        {vvl::Extension::_VK_EXT_private_data, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_pipeline_creation_cache_control, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_NV_low_latency, {Reason::Superseded, {vvl::Extension::_VK_NV_low_latency2}}},
        {vvl::Extension::_VK_EXT_descriptor_buffer, {Reason::Superseded, {vvl::Extension::_VK_EXT_descriptor_heap}}},
        {vvl::Extension::_VK_EXT_ycbcr_2plane_444_formats, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_image_robustness, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_4444_formats, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_device_fault, {Reason::Promoted, {vvl::Extension::_VK_KHR_device_fault}}},
        {vvl::Extension::_VK_ARM_rasterization_order_attachment_access,
         {Reason::Promoted, {vvl::Extension::_VK_EXT_rasterization_order_attachment_access}}},
        {vvl::Extension::_VK_VALVE_mutable_descriptor_type, {Reason::Promoted, {vvl::Extension::_VK_EXT_mutable_descriptor_type}}},
        {vvl::Extension::_VK_EXT_present_mode_fifo_latest_ready,
         {Reason::Promoted, {vvl::Extension::_VK_KHR_present_mode_fifo_latest_ready}}},
        {vvl::Extension::_VK_EXT_extended_dynamic_state2, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_3}}},
        {vvl::Extension::_VK_EXT_global_priority_query, {Reason::Promoted, {vvl::Extension::_VK_KHR_global_priority}}},
        {vvl::Extension::_VK_EXT_opacity_micromap, {Reason::Promoted, {vvl::Extension::_VK_KHR_opacity_micromap}}},
        {vvl::Extension::_VK_NV_displacement_micromap,
         {Reason::Superseded, {vvl::Extension::_VK_NV_cluster_acceleration_structure}}},
        {vvl::Extension::_VK_EXT_load_store_op_none, {Reason::Promoted, {vvl::Extension::_VK_KHR_load_store_op_none}}},
        {vvl::Extension::_VK_EXT_depth_clamp_zero_one, {Reason::Promoted, {vvl::Extension::_VK_KHR_depth_clamp_zero_one}}},
        {vvl::Extension::_VK_QCOM_fragment_density_map_offset,
         {Reason::Promoted, {vvl::Extension::_VK_EXT_fragment_density_map_offset}}},
        {vvl::Extension::_VK_NV_copy_memory_indirect, {Reason::Promoted, {vvl::Extension::_VK_KHR_copy_memory_indirect}}},
        {vvl::Extension::_VK_NV_memory_decompression, {Reason::Promoted, {vvl::Extension::_VK_EXT_memory_decompression}}},
        {vvl::Extension::_VK_EXT_pipeline_protected_access, {Reason::Promoted, {vvl::Version::_VK_VERSION_1_4}}},
        {vvl::Extension::_VK_NV_ray_tracing_invocation_reorder,
         {Reason::Promoted, {vvl::Extension::_VK_EXT_ray_tracing_invocation_reorder}}},
        {vvl::Extension::_VK_NV_cooperative_vector, {Reason::Promoted, {vvl::Extension::_VK_EXT_cooperative_vector}}},
        {vvl::Extension::_VK_EXT_pipeline_library_group_handles,
         {Reason::Promoted, {vvl::Extension::_VK_KHR_pipeline_library_group_handles}}},
        {vvl::Extension::_VK_NV_per_stage_descriptor_set, {Reason::Superseded, {vvl::Extension::_VK_EXT_descriptor_heap}}},
        {vvl::Extension::_VK_EXT_vertex_attribute_robustness, {Reason::Promoted, {vvl::Extension::_VK_KHR_maintenance9}}},
    };

    auto it = legacy_extensions.find(extension_name);
    return (it == legacy_extensions.end()) ? empty_data : it->second;
}
}  // namespace legacy
// NOLINTEND
