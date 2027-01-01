// NativeBufferUtils requires DEVICE_LOCAL for imported surfaces. The CPU
// composer also maps the same allocation. Keep the driver's actual FD bits.
#pragma once
static inline uint32_t dm_display_types(const VkPhysicalDeviceMemoryProperties *memory, uint32_t bits)
{
    if (!memory->memoryTypeCount || memory->memoryTypeCount>VK_MAX_MEMORY_TYPES) return 0;
    const VkMemoryPropertyFlags flags=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const VkMemoryPropertyFlags exclude=VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD |
        VK_MEMORY_PROPERTY_DEVICE_UNCACHED_BIT_AMD | VK_MEMORY_PROPERTY_PROTECTED_BIT;
    uint32_t compatible=0,cached=0;
    for (uint32_t i=0;i<memory->memoryTypeCount;i++) {
        VkMemoryPropertyFlags f=memory->memoryTypes[i].propertyFlags;
        if ((bits&(1u<<i)) && (f&flags)==flags && !(f&exclude)) {
            compatible|=1u<<i;
            if (f&VK_MEMORY_PROPERTY_HOST_CACHED_BIT) cached|=1u<<i;
        }
    }
    return cached?cached:compatible;
}
