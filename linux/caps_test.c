// CPU-only: verify the generated dispatch against a synthetic implementation.
// No Vulkan library or device is opened here.
#ifndef DM_RGB_ONLY
#define DM_RADV 1
#define DM_CAPS_FIXTURE 1
#include "lvp.c"
#include "dma_type.h"
#endif
#include <stdlib.h>
#include "rgba.h"
#include <stdio.h>

#define REQUIRE(cond) do { if (!(cond)) { fprintf(stderr,"caps test failed at %d\n",__LINE__); exit(1); } } while(0)
#ifndef DM_RGB_ONLY
static const uint32_t flags[]={1,1,6,7,7,14,14,0xc1,0xc6,0xc7,0xce};
static unsigned creates,allocations;
#endif

static void check_pixels(void)
{
    _Alignas(64) uint8_t input[1280*4+64],expected[1280*3+64],got[sizeof expected];
    uint32_t seed=1465;
    for (unsigned i=0;i<sizeof input;i++) {
        seed=1664525u*seed+1013904223u;
        input[i]=seed>>24;
    }
    unsigned count=0;
    for (unsigned offset=0;offset<64;offset++) {
        for (unsigned n=0;n<=67;n++) {
            unsigned width=n<=64?n:1213+n;
            unsigned start=1+(offset*7)%31;
            memset(got,0xaa,sizeof got);
            memset(expected,0xaa,sizeof expected);
            for (unsigned x=0;x<width;x++)
                for (unsigned c=0;c<3;c++)
                    expected[start+3*x+c]=input[offset+4*x+c];
            dm_rgb_row(got+start,input+offset,width);
            REQUIRE(!memcmp(got,expected,sizeof got));
            got[start]^=1;
            REQUIRE(memcmp(got,expected,sizeof got));
            count++;
        }
    }
    printf("OK  %u RGB rows with cropped starts, unaligned stores, tails and guards\n",count);
}

#ifdef DM_RGB_ONLY
int main(void)
{
    check_pixels();
    return 0;
}
#else
static void properties(VkPhysicalDevice ignored,VkPhysicalDeviceMemoryProperties *p)
{
    (void)ignored;
    *p=(VkPhysicalDeviceMemoryProperties){.memoryTypeCount=11,.memoryHeapCount=2};
    for (unsigned i=0;i<11;i++) p->memoryTypes[i]=(VkMemoryType){flags[i],i%2};
}

static void properties2(VkPhysicalDevice pd,VkPhysicalDeviceMemoryProperties2 *p)
{
    properties(pd,&p->memoryProperties);
}

static void features(VkPhysicalDevice pd,VkPhysicalDeviceFeatures2 *p)
{
    (void)pd;
    ((VkPhysicalDeviceCoherentMemoryFeaturesAMD*)p->pNext)->deviceCoherentMemory=VK_TRUE;
}

static VkResult extensions(VkPhysicalDevice pd,const char *layer,uint32_t *count,VkExtensionProperties *props)
{
    (void)pd;
    if (layer) return VK_ERROR_LAYER_NOT_PRESENT;
    if (props) {
        REQUIRE(*count>=3);
        strcpy(props[0].extensionName,"VK_KHR_push_descriptor");
        strcpy(props[1].extensionName,VK_AMD_DEVICE_COHERENT_MEMORY_EXTENSION_NAME);
        strcpy(props[2].extensionName,"VK_EXT_external_memory_dma_buf");
    }
    *count=3;
    return VK_SUCCESS;
}

static void requirements(VkDevice d,VkImage i,VkMemoryRequirements *r)
{
    (void)d; (void)i;
    *r=(VkMemoryRequirements){4096,256,0x7ad};
}

static void requirements2(VkDevice d,const VkBufferMemoryRequirementsInfo2 *i,VkMemoryRequirements2 *r)
{
    (void)i;
    requirements(d,VK_NULL_HANDLE,&r->memoryRequirements);
}

static VkResult create(VkPhysicalDevice pd,const VkDeviceCreateInfo *ci,const VkAllocationCallbacks *cb,VkDevice *d)
{
    (void)pd; (void)ci; (void)cb; (void)d;
    creates++;
    return VK_SUCCESS;
}

static VkResult allocate(VkDevice d,const VkMemoryAllocateInfo *a,const VkAllocationCallbacks *cb,VkDeviceMemory *m)
{
    (void)d; (void)a; (void)cb; (void)m;
    allocations++;
    return VK_SUCCESS;
}

PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance i,const char *key)
{
    (void)i; (void)key;
    return NULL;
}

PFN_vkVoidFunction vk_icdGetPhysicalDeviceProcAddr(VkInstance i,const char *key)
{
    return vk_icdGetInstanceProcAddr(i,key);
}

static int invoke(const char *name,PFN_vkVoidFunction fn,const void *packet,uint32_t bytes)
{
    for (uint32_t i=1;i<sizeof(names)/sizeof(names[0]);i++)
        if (!strcmp(name,names[i])) {
            functions[i]=fn;
            return (int)dm_icd_dispatch_v1(i,packet,bytes);
        }
    REQUIRE(0);
    return -1;
}
#define TEST(name,fn,...) invoke(#name,(PFN_vkVoidFunction)fn,&(Args_##name){__VA_ARGS__},sizeof(Args_##name))

int main(void)
{
    check_pixels();
    VkPhysicalDeviceMemoryProperties raw;
    properties(VK_NULL_HANDLE,&raw);
    REQUIRE(dm_base_count(&raw)==7);
    REQUIRE(dm_display_types(&raw,0x20)==0); // Cached system memory from a GTT FD.
    REQUIRE(dm_display_types(&raw,1)==0);    // Inaccessible to the CPU composer.
    REQUIRE(dm_display_types(&raw,0x200)==0); // Extra coherent-only AMD type.
    REQUIRE(dm_display_types(&raw,0x28)==8);  // Use the local type allowed by this FD.
    REQUIRE(dm_display_types(&raw,0x10)==0x10);
    REQUIRE(dm_display_types(&raw,0)==0);
    raw.memoryTypes[4].propertyFlags|=VK_MEMORY_PROPERTY_PROTECTED_BIT;
    REQUIRE(dm_display_types(&raw,0x10)==0);
    raw.memoryTypes[4].propertyFlags=flags[4]|VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    REQUIRE(dm_display_types(&raw,0x18)==0x10);
    raw.memoryTypes[8].propertyFlags=1;
    REQUIRE(dm_base_count(&raw)==0);
    raw.memoryTypeCount=33;
    REQUIRE(dm_base_count(&raw)==0);
    REQUIRE(dm_display_types(&raw,0xffffffff)==0);
    raw=(VkPhysicalDeviceMemoryProperties){.memoryTypeCount=32};
    dm_properties(&raw);
    REQUIRE(dm_memory_index(31) && !dm_memory_index(32));
    VkPhysicalDeviceMemoryProperties2 p={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
    REQUIRE(!TEST(vkGetPhysicalDeviceMemoryProperties,properties,.pMemoryProperties=&p.memoryProperties));
    REQUIRE(p.memoryProperties.memoryTypeCount==7 && p.memoryProperties.memoryHeapCount==2);
    REQUIRE(!TEST(vkGetPhysicalDeviceMemoryProperties2,properties2,.pMemoryProperties=&p));
    REQUIRE(p.memoryProperties.memoryTypeCount==7);
    REQUIRE(!TEST(vkGetPhysicalDeviceMemoryProperties2KHR,properties2,.pMemoryProperties=&p));
    REQUIRE(p.memoryProperties.memoryTypeCount==7 && atomic_load(&dm_memory_bits)==127);
    for (unsigned i=0;i<11;i++) {
        const VkMemoryType t=p.memoryProperties.memoryTypes[i];
        REQUIRE(t.propertyFlags==(i<7?flags[i]:0));
        REQUIRE(t.heapIndex==(i<7?i%2:0));
    }
    VkMemoryRequirements r;
    REQUIRE(!TEST(vkGetImageMemoryRequirements,requirements,.pMemoryRequirements=&r));
    REQUIRE(r.memoryTypeBits==0x2d && r.size==4096 && r.alignment==256);
    VkMemoryRequirements2 r2={.sType=VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2};
    REQUIRE(!TEST(vkGetBufferMemoryRequirements2KHR,requirements2,.pMemoryRequirements=&r2));
    REQUIRE(r2.memoryRequirements.memoryTypeBits==0x2d);

    VkExtensionProperties props[2];
    uint32_t count=0;
    REQUIRE(!TEST(vkEnumerateDeviceExtensionProperties,extensions,.pPropertyCount=&count) && count==2);
    REQUIRE(!TEST(vkEnumerateDeviceExtensionProperties,extensions,.pPropertyCount=&count,.pProperties=props));
    REQUIRE(count==2 && !strcmp(props[1].extensionName,"VK_EXT_external_memory_dma_buf"));
    count=1;
    REQUIRE(TEST(vkEnumerateDeviceExtensionProperties,extensions,.pPropertyCount=&count,.pProperties=props)==VK_INCOMPLETE);
    REQUIRE(count==1 && !strcmp(props[0].extensionName,"VK_KHR_push_descriptor"));
    REQUIRE(TEST(vkEnumerateDeviceExtensionProperties,extensions,.pPropertyCount=&count,.pLayerName="test")==VK_ERROR_LAYER_NOT_PRESENT);
    VkPhysicalDeviceCoherentMemoryFeaturesAMD amd={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COHERENT_MEMORY_FEATURES_AMD};
    VkPhysicalDeviceFeatures2 f={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,.pNext=&amd};
    REQUIRE(!TEST(vkGetPhysicalDeviceFeatures2,features,.pFeatures=&f) && !amd.deviceCoherentMemory);
    VkDeviceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&amd};
    REQUIRE(!TEST(vkCreateDevice,create,.pCreateInfo=&ci) && creates==1);
    amd.deviceCoherentMemory=VK_TRUE;
    REQUIRE(TEST(vkCreateDevice,create,.pCreateInfo=&ci)==VK_ERROR_FEATURE_NOT_PRESENT && creates==1);
    VkMemoryAllocateInfo a={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.memoryTypeIndex=6};
    REQUIRE(!TEST(vkAllocateMemory,allocate,.pAllocateInfo=&a) && allocations==1);
    a.memoryTypeIndex=7;
    REQUIRE(TEST(vkAllocateMemory,allocate,.pAllocateInfo=&a)==VK_ERROR_FEATURE_NOT_PRESENT && allocations==1);
    puts("OK  RADV capability test without a device: 11 types -> 7, indices, heaps, requirements, KHR aliases, limits");
    return 0;
}
#endif
