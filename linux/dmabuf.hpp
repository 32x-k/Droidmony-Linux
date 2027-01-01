// The AMD display server owns device-local DMA-BUFs. Import a duplicate.
// The handle originally supplied by OHOS remains with its producer.
#pragma once
#include "dma_type.h"
static constexpr auto hrHandle=VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
static VkPhysicalDeviceMemoryProperties hrMemory;

static u32 fd_types(VkDevice device,int fd) {
    VkMemoryFdPropertiesKHR p{VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
    auto get=D(vkGetMemoryFdPropertiesKHR);
    if (fd<0 || !get || get(device,hrHandle,fd,&p)!=VK_SUCCESS) return 0;
    return dm_display_types(&hrMemory,p.memoryTypeBits);
}

static VkResult import(VkDevice device,const BufferHandle *h,const void *next,VkDeviceMemory *out) {
    if (!h || h->fd<0 || h->size<=0) return VK_ERROR_INVALID_EXTERNAL_HANDLE;
    off_t bytes=lseek(h->fd,0,SEEK_END);
    if (bytes<h->size || bytes>(257ll<<20) || (bytes&4095)) return VK_ERROR_INVALID_EXTERNAL_HANDLE;
    u32 types=fd_types(device,h->fd);
    if (!types) return VK_ERROR_INVALID_EXTERNAL_HANDLE;
    int copy=fcntl(h->fd,F_DUPFD_CLOEXEC,0);
    if (copy<0) return VK_ERROR_TOO_MANY_OBJECTS;
    VkImportMemoryFdInfoKHR handle{VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR,next,hrHandle,copy};
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,&handle,
                               (VkDeviceSize)bytes,(u32)__builtin_ctz(types)};
    VkResult result=D(vkAllocateMemory)(device,&alloc,nullptr,out);
    if (result!=VK_SUCCESS) close(copy);
    return result;
}

API void x_vkFreeMemory(VkDevice device,VkDeviceMemory memory,const VkAllocationCallbacks *a) {
    D(vkFreeMemory)(device,memory,a);
}

// Synchronous release, including the case where OHOS supplies no image.
// The composer can read the shared allocation after completion.
static VkResult hrRelease(VkQueue q,u32 count,const VkSemaphore *wait,VkImage,int *fd) {
    if (fd) *fd=-1;
    if (count>16 || (count && !wait)) return VK_ERROR_FEATURE_NOT_PRESENT;
    if (count) {
        VkPipelineStageFlags stages[16];
        for (auto &s:stages) s=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO,nullptr,count,wait,stages};
        VkResult r=D(vkQueueSubmit)(q,1,&submit,VK_NULL_HANDLE);
        if (r!=VK_SUCCESS) return r;
    }
    return D(vkQueueWaitIdle)(q);
}
