// The selected Mesa ICD is linked directly. Do not enumerate other drivers.
#define _GNU_SOURCE
#define VK_NO_PROTOTYPES 1
#include <vulkan/vulkan.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef DM_RADV
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "amdgpu_buffer.h"
#include "dma_type.h"
#include "rgba.h"
#define DM_LAYOUT_ONLY
#include "radv_caps.h"
#endif

typedef uint32_t u32;
typedef uint64_t u64;
#include "rows.hpp"

extern PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance,const char *);
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "layout probe failed at line %d\n",__LINE__); exit(1); } } while(0)
#define INSTANCE(f) PFN_##f f=(PFN_##f)vk_icdGetInstanceProcAddr(instance,#f); CHECK(f)
#define DEVICE(f) PFN_##f f=(PFN_##f)vkGetDeviceProcAddr(device,#f); CHECK(f)

#ifdef DM_RADV
static uint64_t stamp(void)
{
    struct timespec t;
    CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}

// Optional diagnostic on the same DMA-BUF as the real framebuffer test.
// The boot-time layout check never runs the benchmark.
static void measure_readback(int fd,uint8_t *mapping,u32 stride)
{
    const size_t bytes=stride*800, packed=1280*800*3;
    uint8_t *cached=aligned_alloc(64,bytes), *out=malloc(packed), *reference=malloc(packed);
    CHECK(cached && out && reference && stride==5120);
    puts("DMA-BUF readback in microseconds: A pixel copies, B bulk copy then pack, C direct packed rows");
    for (unsigned group=0;group<=8;group++) {
        uint32_t seed=group+71;
        for (unsigned i=0;i<bytes;i++) {
            seed=1664525u*seed+1013904223u;
            cached[i]=(uint8_t)(seed>>24);
        }
        for (unsigned i=0;i<packed;i++) reference[i]=cached[4*(i/3)+i%3];
        CHECK(dm_bo_sync(fd,DMA_BUF_SYNC_START|DMA_BUF_SYNC_WRITE)==0);
        memcpy(mapping,cached,bytes);
        CHECK(dm_bo_sync(fd,DMA_BUF_SYNC_END|DMA_BUF_SYNC_WRITE)==0);
        const char *order=!group?"ABC":(group%2?"ABCCBA":"CBAABC");
        printf("readback %u",group);
        for (const char *mode=order;*mode;mode++) {
            memset(out,0,packed);
            memset(cached,0,bytes);
            uint64_t start=stamp();
            CHECK(dm_bo_sync(fd,DMA_BUF_SYNC_START|DMA_BUF_SYNC_READ)==0);
            if (*mode=='B') memcpy(cached,mapping,bytes);
            for (unsigned y=0;y<800;y++) {
                uint8_t *dst=out+y*1280*3;
                const uint8_t *src=(*mode=='B'?cached:mapping)+y*stride;
                if (*mode=='A') {
                    for (unsigned i=0;i<1280;i++,src+=4,dst+=3) memcpy(dst,src,3);
                } else {
                    dm_rgb_row(dst,src,1280);
                }
            }
            CHECK(dm_bo_sync(fd,DMA_BUF_SYNC_END|DMA_BUF_SYNC_READ)==0);
            uint64_t elapsed=stamp()-start;
            CHECK(memcmp(reference,out,packed)==0);
            printf(" %c=%" PRIu64,*mode,elapsed/1000);
        }
        putchar('\n');
        fflush(stdout);
    }
    free(reference);
    free(out);
    free(cached);
}

// Verify what the composer actually reads, not just whether Vulkan accepts
// a handle. Queue family 0 is RADV's graphics queue on the selected device.
static void check_frame(VkDevice device, PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr,
                        VkImage image,int fd,const void *mapped,u32 stride)
{
    DEVICE(vkGetDeviceQueue);
    DEVICE(vkCreateCommandPool);
    DEVICE(vkAllocateCommandBuffers);
    DEVICE(vkBeginCommandBuffer);
    DEVICE(vkCmdPipelineBarrier);
    DEVICE(vkCmdClearColorImage);
    DEVICE(vkEndCommandBuffer);
    DEVICE(vkCreateFence);
    DEVICE(vkQueueSubmit);
    DEVICE(vkWaitForFences);
    DEVICE(vkDestroyFence);
    DEVICE(vkDestroyCommandPool);
    VkQueue queue;
    vkGetDeviceQueue(device,0,0,&queue);
    VkCommandPool pool;
    VkCommandPoolCreateInfo pi={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    CHECK(vkCreateCommandPool(device,&pi,NULL,&pool)==VK_SUCCESS);
    VkCommandBuffer cb;
    VkCommandBufferAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool=pool,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
    CHECK(vkAllocateCommandBuffers(device,&ai,&cb)==VK_SUCCESS);
    VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    CHECK(vkBeginCommandBuffer(cb,&begin)==VK_SUCCESS);
    VkImageMemoryBarrier barrier={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout=VK_IMAGE_LAYOUT_GENERAL,.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.image=image,
        .subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0,0,NULL,0,NULL,1,&barrier);
    const VkClearColorValue magenta={.float32={1,0,1,1}};
    vkCmdClearColorImage(cb,image,VK_IMAGE_LAYOUT_GENERAL,&magenta,1,&barrier.subresourceRange);
    barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
    barrier.oldLayout=VK_IMAGE_LAYOUT_GENERAL;
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                         0,0,NULL,0,NULL,1,&barrier);
    CHECK(vkEndCommandBuffer(cb)==VK_SUCCESS);
    VkFence fence;
    VkFenceCreateInfo fi={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    CHECK(vkCreateFence(device,&fi,NULL,&fence)==VK_SUCCESS);
    VkSubmitInfo submit={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
    CHECK(vkQueueSubmit(queue,1,&submit,fence)==VK_SUCCESS);
    CHECK(vkWaitForFences(device,1,&fence,VK_TRUE,5000000000ULL)==VK_SUCCESS);
    CHECK(dm_bo_sync(fd,DMA_BUF_SYNC_START|DMA_BUF_SYNC_READ)==0);
    for (unsigned y=0;y<800;y++) {
        const uint32_t *row=(const uint32_t *)((const unsigned char *)mapped+y*stride);
        for (unsigned x=0;x<1280;x++) CHECK(row[x]==UINT32_C(0xffff00ff));
    }
    CHECK(dm_bo_sync(fd,DMA_BUF_SYNC_END|DMA_BUF_SYNC_READ)==0);
    vkDestroyFence(device,fence,NULL);
    vkDestroyCommandPool(device,pool,NULL);
    puts("OK  1280x800 GPU writes visible through the composer's DMA-BUF mapping");
}
#endif

int main(int argc,char **argv)
{
#ifdef DM_RADV
    const int measure=argc==2 && !strcmp(argv[1],"--readback");
    CHECK(argc==1 || measure);
#else
    (void)argv;
    CHECK(argc==1);
#endif
    VkInstance instance=VK_NULL_HANDLE;
    INSTANCE(vkCreateInstance);
    const VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1};
    const VkInstanceCreateInfo ii={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    CHECK(vkCreateInstance(&ii,NULL,&instance)==VK_SUCCESS);
    INSTANCE(vkEnumeratePhysicalDevices);
    INSTANCE(vkGetPhysicalDeviceProperties);
    INSTANCE(vkCreateDevice);
    INSTANCE(vkGetDeviceProcAddr);
    INSTANCE(vkDestroyInstance);
    VkPhysicalDevice pd;
    uint32_t n=1;
    CHECK(vkEnumeratePhysicalDevices(instance,&n,&pd)==VK_SUCCESS && n==1);
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(pd,&properties);
#ifdef DM_RADV
    CHECK(properties.deviceType==VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU &&
          properties.vendorID==0x1002 && properties.deviceID==0x1586);
    CHECK(dm_bo_open()==0);
    INSTANCE(vkGetPhysicalDeviceMemoryProperties);
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    uint32_t base=dm_base_count(&mp);
    CHECK(base>0);
    printf("RADV memory types: %u base, %u optional AMD\n",base,mp.memoryTypeCount-base);
    mp.memoryTypeCount=base;
    printf("RADV iGPU %s, CPU-visible device-local DMA-BUF\n",properties.deviceName);
    const char *ext[]={"VK_KHR_external_memory_fd","VK_EXT_external_memory_dma_buf","VK_KHR_push_descriptor"};
#else
    CHECK(properties.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU && strstr(properties.deviceName,"llvmpipe"));
#endif
    const float priority=1;
    const VkDeviceQueueCreateInfo qi={
        .sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&priority
    };
    const VkDeviceCreateInfo di={
#ifdef DM_RADV
        .ppEnabledExtensionNames=ext,.enabledExtensionCount=3,
#endif
        .sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi
    };
    VkDevice device;
    CHECK(vkCreateDevice(pd,&di,NULL,&device)==VK_SUCCESS);
    DEVICE(vkCreateImage);
    DEVICE(vkGetImageMemoryRequirements);
    DEVICE(vkGetImageSubresourceLayout);
    DEVICE(vkDestroyImage);
    DEVICE(vkDestroyDevice);
#ifdef DM_RADV
    DEVICE(vkGetMemoryFdPropertiesKHR);
    DEVICE(vkAllocateMemory);
    DEVICE(vkFreeMemory);
    DEVICE(vkBindImageMemory);
    const VkExternalMemoryHandleTypeFlagBits handle=VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
    VkExternalMemoryImageCreateInfo shared={.sType=VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO,
                                            .handleTypes=handle};
#endif
    const struct { VkFormat format; uint32_t bytes,planes; } formats[]={
        {VK_FORMAT_R8_UNORM,1,1},{VK_FORMAT_R8G8_UNORM,2,1},{VK_FORMAT_R8G8B8A8_UNORM,4,1},
        {VK_FORMAT_R16G16B16A16_SFLOAT,8,1},{VK_FORMAT_G8_B8R8_2PLANE_420_UNORM,1,2},
        {VK_FORMAT_G10X6_B10X6R10X6_2PLANE_420_UNORM_3PACK16,2,2}
    };
    const uint32_t dims[][2]={{2,2},{8,6},{22,10},{62,12},{66,18},{124,28},{250,106},
                              {3120,2080},{1280,800},{1918,1078},{1080,2340},{320,242}};
    unsigned count=0;
    for(unsigned f=0;f<sizeof formats/sizeof formats[0];++f)
        for(unsigned i=0;i<sizeof dims/sizeof dims[0];++i) {
            VkImageCreateInfo ci={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                .imageType=VK_IMAGE_TYPE_2D,.format=formats[f].format,.extent={dims[i][0],dims[i][1],1},
                .mipLevels=1,.arrayLayers=1,.samples=VK_SAMPLE_COUNT_1_BIT,
                .tiling=VK_IMAGE_TILING_LINEAR,.usage=VK_IMAGE_USAGE_SAMPLED_BIT};
#ifdef DM_RADV
            ci.pNext=&shared;
            const int desktop=ci.extent.width==1280 && ci.extent.height==800 &&
                              ci.format==VK_FORMAT_R8G8B8A8_UNORM;
            if (desktop) ci.usage|=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
#endif
            VkImage image;
            CHECK(vkCreateImage(device,&ci,NULL,&image)==VK_SUCCESS);
            VkMemoryRequirements req;
            vkGetImageMemoryRequirements(device,image,&req);
            VkSubresourceLayout layout[2]={{0}};
            const uint32_t planes=formats[f].planes;
            for(unsigned p=0;p<planes;++p) {
                VkImageSubresource sub={.aspectMask=planes==1?VK_IMAGE_ASPECT_COLOR_BIT:
                    (p?VK_IMAGE_ASPECT_PLANE_1_BIT:VK_IMAGE_ASPECT_PLANE_0_BIT)};
                vkGetImageSubresourceLayout(device,image,&sub,&layout[p]);
            }
            const u32 stride=hr_row(ci.extent.width,formats[f].bytes);
            const u64 expected=planes==1?(u64)stride*hr_rows(ci.extent.height):
                hr_two_planes(stride,ci.extent.height);
            if (stride!=layout[0].rowPitch || layout[0].offset!=0 || expected<req.size ||
                (planes==2 && (layout[1].rowPitch!=stride ||
                               layout[1].offset!=hr_second(stride,ci.extent.height)))) {
                fprintf(stderr,"Layout mismatch: %ux%u format %u, %u/%" PRIu64
                        " bytes per row, %" PRIu64 "/%" PRIu64 " bytes total\n",
                        ci.extent.width,ci.extent.height,ci.format,stride,layout[0].rowPitch,expected,req.size);
                return 2;
            }
#ifdef DM_RADV
            // Check each format and the desktop framebuffer. A successful
            // import without DEVICE_LOCAL is unusable by the system renderer.
            if (i==4 || desktop) {
                size_t bytes=((expected+4095)&~UINT64_C(4095))+8192;
                int fd=dm_bo_alloc(bytes);
                CHECK(fd>=0);
                void *ptr=mmap(NULL,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
                CHECK(ptr!=MAP_FAILED && dm_bo_sync(fd,DMA_BUF_SYNC_START|DMA_BUF_SYNC_WRITE)==0);
                memset(ptr,0x5a,bytes);
                CHECK(dm_bo_sync(fd,DMA_BUF_SYNC_END|DMA_BUF_SYNC_WRITE)==0);
                VkMemoryFdPropertiesKHR props={.sType=VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
                CHECK(vkGetMemoryFdPropertiesKHR(device,handle,fd,&props)==VK_SUCCESS);
                uint32_t bits=dm_display_types(&mp,props.memoryTypeBits);
                if (!bits) fprintf(stderr,"No CPU-visible local memory for DMA-BUF mask %#x\n",props.memoryTypeBits);
                CHECK(bits && (req.memoryTypeBits&(1u<<__builtin_ctz(bits))));
                if (desktop) printf("Desktop DMA-BUF: types %#x, selected %u, properties %#x\n",
                                props.memoryTypeBits,__builtin_ctz(bits),mp.memoryTypes[__builtin_ctz(bits)].propertyFlags);
                int copy=dup(fd);
                CHECK(copy>=0);
                VkImportMemoryFdInfoKHR imp={.sType=VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR,
                    .handleType=handle,.fd=copy};
                VkMemoryAllocateInfo alloc={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.pNext=&imp,
                    .allocationSize=bytes,.memoryTypeIndex=__builtin_ctz(bits)};
                VkDeviceMemory memory;
                CHECK(vkAllocateMemory(device,&alloc,NULL,&memory)==VK_SUCCESS);
                CHECK(vkBindImageMemory(device,image,memory,0)==VK_SUCCESS);
                if (desktop) check_frame(device,vkGetDeviceProcAddr,image,fd,ptr,stride);
                vkDestroyImage(device,image,NULL);
                vkFreeMemory(device,memory,NULL);
                if (desktop && measure) measure_readback(fd,ptr,stride);
                CHECK(munmap(ptr,bytes)==0 && close(fd)==0);
                ++count;
                continue;
            }
#endif
            ++count;
            vkDestroyImage(device,image,NULL);
        }
    vkDestroyDevice(device,NULL);
    vkDestroyInstance(instance,NULL);
#ifdef DM_RADV
    CHECK(amdgpu_device_deinitialize(dm_bo_device)==0);
    puts("OK  7 DMA-BUF imports with device-local, CPU-visible, coherent memory");
#endif
    printf("OK  %u linear image layouts, including both YUV planes and allocation size\n",count);
    return 0;
}
