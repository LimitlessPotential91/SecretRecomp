// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <vulkan/vulkan.h>
#include <stdio.h>

// Revision 1 of VK_KHR_portability_subset. The 1.4.370 registry disables
// extension 164 and reserves its number. Older ICDs can still advertise it.
// Use private names so this also works with headers that expose only part
// of the old beta API. The structure type is an enum, not a macro.
#ifdef VK_KHR_portability_subset
typedef VkPhysicalDevicePortabilitySubsetFeaturesKHR PcPortabilityFeatures;
#define PC_PORTABILITY_TYPE VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR
#else
#define PC_PORTABILITY_TYPE ((VkStructureType)1000163000)
typedef struct {
    VkStructureType sType;
    void *pNext;
    VkBool32 constantAlphaColorBlendFactors;
    VkBool32 events;
    VkBool32 imageViewFormatReinterpretation;
    VkBool32 imageViewFormatSwizzle;
    VkBool32 imageView2DOn3DImage;
    VkBool32 multisampleArrayImage;
    VkBool32 mutableComparisonSamplers;
    VkBool32 pointPolygons;
    VkBool32 samplerMipLodBias;
    VkBool32 separateStencilMaskRef;
    VkBool32 shaderSampleRateInterpolationFunctions;
    VkBool32 tessellationIsolines;
    VkBool32 tessellationPointMode;
    VkBool32 triangleFans;
    VkBool32 vertexAttributeAccessBeyondStride;
} PcPortabilityFeatures;
#endif

// The caller owns storage until vkCreateDevice returns. Query only this
// feature set, so the driver cannot overwrite other requested features.
static inline void pc_enable_portability(VkPhysicalDevice device, VkDeviceCreateInfo *info,
                                         const char **extensions, PcPortabilityFeatures *subset) {
    *subset = (PcPortabilityFeatures){.sType = PC_PORTABILITY_TYPE};
    VkPhysicalDeviceFeatures2 features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = subset
    };
    vkGetPhysicalDeviceFeatures2(device, &features);
    if (!subset->imageViewFormatSwizzle)
        fprintf(stderr, "vulkan: this device can't swizzle, so one-channel copies will look wrong\n");
    extensions[info->enabledExtensionCount++] = "VK_KHR_portability_subset";
    subset->pNext = (void *)info->pNext;
    info->pNext = subset;
}
