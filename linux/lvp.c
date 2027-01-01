// SPDX-License-Identifier: AGPL-3.0-only OR MIT
// Original Linux rendering adapter code. See licenses/Renderer-MIT.txt.
// Mesa ICD for trusted images only. Both halves run in one private LP64
// process. The launcher selects one prelinked adapter (Lavapipe or opt-in
// RADV), never a native plugin chosen by the guest. No generic FFI.
#ifdef DM_CAPS_FIXTURE
#define VK_NO_PROTOTYPES 1
#include <vulkan/vulkan.h>
#else
#include "dm_vk.h"
#endif
#include <string.h>
#include "packets.h"

_Static_assert(sizeof(void*)==8 && sizeof(long)==8, "LP64 required");
typedef struct {
    uint64_t abi;
    uintptr_t object;
    uint32_t index, scope;
} Query;
enum { INSTANCE, PHYSICAL, DEVICE };
#define API __attribute__((visibility("default")))
API PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance instance,const char *name);
API PFN_vkVoidFunction vk_icdGetPhysicalDeviceProcAddr(VkInstance instance,const char *name);

#ifdef DM_LVP_GUEST
static inline uint64_t call_cpu(uintptr_t index,const void *payload,size_t bytes) {
    register uintptr_t a0 asm("x0")=index;
    register const void *a1 asm("x1")=payload;
    register size_t a2 asm("x2")=bytes;
    register uintptr_t number asm("x8")=0x444d0102;
    asm volatile("svc 0":"+r"(a0):"r"(a1),"r"(a2),"r"(number):"memory","cc");
    return a0;
}
#ifdef DM_BATCH
#include "lvp_batch.h"
#endif
#include "stubs.h"
static const struct {
    const char *name;
    PFN_vkVoidFunction entry;
} table[]={
#define ITEM(n) {#n,(PFN_vkVoidFunction)dm_##n},
#include "commands.inc"
#undef ITEM
};

static PFN_vkVoidFunction resolve_device(VkDevice device,const char *name);
static PFN_vkVoidFunction resolve(uintptr_t object,uint32_t scope,const char *name) {
    if (!name) return NULL;
    if (!strcmp(name,"vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)resolve_device;
    if (!strcmp(name,"vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)vk_icdGetInstanceProcAddr;
    unsigned low=0, high=sizeof(table)/sizeof(table[0]);
    while (low<high) {
        unsigned i=low+(high-low)/2;
        int cmp=strcmp(name,table[i].name);
        if (cmp<0) high=i;
        else if (cmp>0) low=i+1;
        else {
            Query req={DM_LVP_ABI,object,i+1,scope};
            return call_cpu(0,&req,sizeof req)==1 ? table[i].entry : NULL;
        }
    }
    return NULL;
}
static PFN_vkVoidFunction resolve_device(VkDevice device,const char *name) {
    return resolve((uintptr_t)device,DEVICE,name);
}
API PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance instance,const char *name) {
    return resolve((uintptr_t)instance,INSTANCE,name);
}
API PFN_vkVoidFunction vk_icdGetPhysicalDeviceProcAddr(VkInstance instance,const char *name) {
    return resolve((uintptr_t)instance,PHYSICAL,name);
}
#else
#include <stdatomic.h>
#include <unistd.h>
#ifdef DM_RADV
#define DM_GENERATED_ABI
#include "radv_caps.h"
#endif
// No system Vulkan loader. Each adapter links exactly one Mesa ICD.
static const char *const names[]={
    NULL,
#define ITEM(n) #n,
#include "commands.inc"
#undef ITEM
};
static _Atomic(PFN_vkVoidFunction) functions[sizeof(names)/sizeof(names[0])];
static _Atomic(PFN_vkGetDeviceProcAddr) device_resolver;

static void remember_device_resolver(VkInstance instance) {
    PFN_vkGetDeviceProcAddr resolve=(PFN_vkGetDeviceProcAddr)vk_icdGetInstanceProcAddr(instance,"vkGetDeviceProcAddr");
    if (resolve && !atomic_exchange(&device_resolver,resolve)) {
#ifdef DM_RADV
        static const char marker[]="Droidmony: native RADV iGPU renderer initialized\n";
#else
        static const char marker[]="Droidmony: native x86_64 CPU renderer initialized\n";
#endif
        (void)write(STDERR_FILENO,marker,sizeof marker-1);
    }
}
static int safe_features(const VkDeviceCreateInfo *info) {
    const VkBaseInStructure *item=info->pNext;
    for (unsigned n=0;item;n++,item=item->pNext)
        if (n>=128 || item->sType==VK_STRUCTURE_TYPE_DEVICE_DEVICE_MEMORY_REPORT_CREATE_INFO_EXT)
            return 0;
    return 1;
}

static uint64_t query(const Query *q) {
    if (q->abi!=DM_LVP_ABI || !q->index || q->index>=sizeof(names)/sizeof(names[0])) return 0;
    const char *name=names[q->index];
    PFN_vkVoidFunction fn=NULL;
    switch (q->scope) {
    case INSTANCE:
        fn=vk_icdGetInstanceProcAddr((VkInstance)q->object,name);
        break;
    case PHYSICAL:
        fn=vk_icdGetPhysicalDeviceProcAddr((VkInstance)q->object,name);
        break;
    case DEVICE: {
        PFN_vkGetDeviceProcAddr resolve=device_resolver;
        if (resolve && q->object) fn=resolve((VkDevice)q->object,name);
        break;
    }
    default:
        break;
    }
    if (!fn) return 0;
    functions[q->index]=fn;
    return 1;
}

#ifdef DM_BATCH
#include <fcntl.h>
#include <stdio.h>
API uint64_t dm_icd_dispatch_v1(uint32_t,const void *,uint32_t);
#include "lvp_batch.h"
#endif
API uint64_t dm_icd_dispatch_v1(uint32_t op,const void *packet,uint32_t size) {
#ifdef DM_BATCH
    if (op==DM_BATCH_OP) {
        int count=replay(packet,size,0);
        if (!count || replay(packet,size,1)!=count) return VK_ERROR_UNKNOWN;
        // Sparse per-process evidence without recording command contents.
        static _Atomic uint64_t stats;
        uint64_t delta=((uint64_t)count<<32)+1;
        uint64_t total=atomic_fetch_add_explicit(&stats,delta,memory_order_relaxed)+delta;
        uint32_t calls=(uint32_t)total;
        if (calls==1 || calls==64 || calls==1024 || calls==16384) {
            char line[100];
            int n=snprintf(line,sizeof line,"%d %u %u\n",getpid(),calls,(uint32_t)(total>>32));
            int fd=open("/box/run/batch.log",O_APPEND|O_CREAT|O_WRONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
            if (fd>=0) {
                (void)write(fd,line,n);
                close(fd);
            }
        }
        return 0;
    }
#endif
    if (!op) return size==sizeof(Query) ? query(packet) : 0;
    if (op>=sizeof(names)/sizeof(names[0])) return VK_ERROR_EXTENSION_NOT_PRESENT;
    PFN_vkVoidFunction fn=functions[op];
    if (!fn) return VK_ERROR_EXTENSION_NOT_PRESENT;
    switch (op) {
#include "calls.inc"
    default:
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }
}
#endif
