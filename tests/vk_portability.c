// Exercise the legacy ICD contract without requiring portability hardware.
#include <assert.h>
#include <stddef.h>
#include <string.h>
#include <vulkan/vulkan.h>
#if defined(TEST_FALLBACK) && defined(VK_KHR_portability_subset)
#define COMPARE_NATIVE
#undef VK_KHR_portability_subset
#endif
#include "vk_portability.h"

#ifdef COMPARE_NATIVE
#define SAME(field) _Static_assert(offsetof(PcPortabilityFeatures,field) == \
    offsetof(VkPhysicalDevicePortabilitySubsetFeaturesKHR,field), #field)
SAME(pNext);
SAME(imageViewFormatSwizzle);
SAME(vertexAttributeAccessBeyondStride);
_Static_assert(sizeof(PcPortabilityFeatures)==sizeof(VkPhysicalDevicePortabilitySubsetFeaturesKHR),"size");
_Static_assert(PC_PORTABILITY_TYPE==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR,"type");
#endif

VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceFeatures2(VkPhysicalDevice device, VkPhysicalDeviceFeatures2 *query) {
    assert(device == VK_NULL_HANDLE);
    assert(query->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2);
    PcPortabilityFeatures *subset = query->pNext;
    assert(subset->sType == (VkStructureType)1000163000 && !subset->pNext);
    subset->imageViewFormatSwizzle = VK_TRUE;
    subset->vertexAttributeAccessBeyondStride = VK_TRUE;
}

int main(void) {
    const char *extensions[4] = {"a", "b", "c"};
    VkPhysicalDevicePerformanceQueryFeaturesKHR prior = {.performanceCounterQueryPools = VK_TRUE};
    VkDeviceCreateInfo info = {.enabledExtensionCount=3, .ppEnabledExtensionNames=extensions, .pNext=&prior};
    PcPortabilityFeatures subset;
    pc_enable_portability(VK_NULL_HANDLE, &info, extensions, &subset);
    assert(info.enabledExtensionCount==4 && !strcmp(info.ppEnabledExtensionNames[3],"VK_KHR_portability_subset"));
    assert(info.pNext==&subset && subset.pNext==&prior && prior.performanceCounterQueryPools);
    assert(subset.imageViewFormatSwizzle && subset.vertexAttributeAccessBeyondStride && !subset.events);
}
