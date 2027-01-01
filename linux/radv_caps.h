// SPDX-License-Identifier: AGPL-3.0-only OR MIT
// See licenses/Renderer-MIT.txt.
// The 7.0 PC system allocator omits coherent-only AMD memory pools, then
// calls FreeEmptyBlock on every visible memory type. The OHOS adapter does
// not implement VK_AMD_device_coherent_memory. Expose the base types and
// keep all indices stable. See also the layout preflight and caps_test.c.
#pragma once
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#ifndef DM_GENERATED_ABI
#include <vulkan/vulkan.h>
#endif

static inline uint32_t dm_base_count(const VkPhysicalDeviceMemoryProperties *p)
{
    if (p->memoryTypeCount>VK_MAX_MEMORY_TYPES) return 0;
    uint32_t count=0;
    const VkMemoryPropertyFlags extra=VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD |
                                      VK_MEMORY_PROPERTY_DEVICE_UNCACHED_BIT_AMD;
    for (uint32_t i=0;i<p->memoryTypeCount;i++) {
        if (!(p->memoryTypes[i].propertyFlags&extra)) {
            if (i!=count) return 0; // Would require remapping the ordinary types.
            count++;
        }
    }
    return count;
}

#ifndef DM_LAYOUT_ONLY
// One physical device per sandbox. The guest ICD reads the properties
// before creating a logical device. vkAllocateMemory must use this table too.
static _Atomic uint32_t dm_memory_bits;

static void dm_properties(VkPhysicalDeviceMemoryProperties *p)
{
    const uint32_t count=dm_base_count(p);
    atomic_store(&dm_memory_bits,count ? UINT32_MAX>>(32-count) : 0);
    if (count && count<p->memoryTypeCount)
        memset(p->memoryTypes+count,0,(p->memoryTypeCount-count)*sizeof(VkMemoryType));
    p->memoryTypeCount=count;
}

static int dm_memory_index(uint32_t index)
{
    return index<32 && (atomic_load(&dm_memory_bits)&(1u<<index));
}

static void dm_features(VkPhysicalDeviceFeatures2 *features)
{
    VkBaseOutStructure *p=features->pNext;
    for (unsigned n=0;p && n<128;p=p->pNext,n++)
        if (p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COHERENT_MEMORY_FEATURES_AMD)
            ((VkPhysicalDeviceCoherentMemoryFeaturesAMD *)p)->deviceCoherentMemory=VK_FALSE;
}

static int dm_device_allowed(const VkDeviceCreateInfo *info)
{
    if (!atomic_load(&dm_memory_bits)) return 0;
    for (uint32_t i=0;i<info->enabledExtensionCount;i++)
        if (!strcmp(info->ppEnabledExtensionNames[i],VK_AMD_DEVICE_COHERENT_MEMORY_EXTENSION_NAME))
            return 0;
    const VkBaseInStructure *p=info->pNext;
    for (unsigned n=0;p && n<128;p=p->pNext,n++)
        if (p->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COHERENT_MEMORY_FEATURES_AMD &&
            ((const VkPhysicalDeviceCoherentMemoryFeaturesAMD *)p)->deviceCoherentMemory)
            return 0;
    return 1;
}

static VkResult dm_extensions(PFN_vkEnumerateDeviceExtensionProperties list,
                             VkPhysicalDevice device,const char *layer,
                             uint32_t *count,VkExtensionProperties *out)
{
    uint32_t n=0;
    VkResult r=list(device,layer,&n,NULL);
    if (r!=VK_SUCCESS) return r;
    if (n>4096) return VK_ERROR_INITIALIZATION_FAILED;
    if (!n) { *count=0; return VK_SUCCESS; }
    VkExtensionProperties *props=calloc(n,sizeof(*props));
    if (!props) return VK_ERROR_OUT_OF_HOST_MEMORY;
    r=list(device,layer,&n,props);
    if (r==VK_SUCCESS) {
        uint32_t cap=out?*count:UINT32_MAX,kept=0;
        for (uint32_t i=0;i<n;i++) {
            if (!strcmp(props[i].extensionName,VK_AMD_DEVICE_COHERENT_MEMORY_EXTENSION_NAME)) continue;
            if (kept==cap) { r=VK_INCOMPLETE; break; }
            if (out) out[kept]=props[i];
            kept++;
        }
        *count=kept;
    }
    free(props);
    return r;
}
#endif
