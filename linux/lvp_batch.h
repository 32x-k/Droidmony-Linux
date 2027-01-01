// SPDX-License-Identifier: AGPL-3.0-only OR MIT
// Original Linux CPU adapter code. See licenses/Renderer-MIT.txt.
// Included only in the opt-in CPU adapter. The QEMU call copies at most 256 B.
// Delay only vkCmd* records with value semantics. Copy all pointed-to inputs
// that outlive the caller. No retained pointers into a caller's stack.
#include <stdatomic.h>
#define DM_BATCH_OP UINT32_MAX
#define DM_BATCH_MAX 256
typedef struct { uint32_t op, bytes; } Record;
typedef struct { Args_vkCmdSetViewport args; VkViewport viewport; } View;
typedef struct { Args_vkCmdSetScissor args; VkRect2D rect; } Clip;
typedef struct { Args_vkCmdBindVertexBuffers args; VkBuffer buffer; VkDeviceSize offset; } Vertex;
typedef struct { Args_vkCmdClearColorImage args; VkClearColorValue color; VkImageSubresourceRange range; } Clear;
typedef struct { Args_vkCmdPipelineBarrier args; VkImageMemoryBarrier barrier; } Barrier;

// Wire types and sizes shared by the AArch64 and x86_64 halves.
#define DM_TYPED(X) \
    X(vkCmdSetViewport,View) X(vkCmdSetScissor,Clip) X(vkCmdBindVertexBuffers,Vertex) \
    X(vkCmdClearColorImage,Clear) X(vkCmdPipelineBarrier,Barrier)
#define DM_ASSERT(name,type) _Static_assert(sizeof(type)%8==0 && sizeof(type)+16<=DM_BATCH_MAX,#name);
DM_TYPED(DM_ASSERT)
DM_SCALARS(DM_ASSERT)
#undef DM_ASSERT

#ifdef DM_LVP_GUEST
// Vulkan externally synchronizes recording on one command buffer. Different
// buffers can record concurrently. Collisions go directly to the driver.
typedef struct {
    _Atomic uintptr_t owner;
    uint32_t used;
    _Alignas(8) unsigned char bytes[DM_BATCH_MAX];
} Pending;
static Pending pending[256];

static Pending *slot(VkCommandBuffer cb) {
    uintptr_t k=(uintptr_t)cb;
    return &pending[((k>>4)^(k>>12))&255];
}

static void drain(Pending *p) {
    if (p->used) {
        if (call_cpu(DM_BATCH_OP,p->bytes,p->used)!=0) __builtin_trap();
        p->used=0;
    }
}

static void release_commands(VkCommandBuffer cb,int discard) {
    Pending *p=slot(cb);
    if (atomic_load_explicit(&p->owner,memory_order_acquire)!=(uintptr_t)cb) return;
    if (!discard) drain(p);
    p->used=0;
    atomic_store_explicit(&p->owner,0,memory_order_release);
}

static int append_command(VkCommandBuffer cb,uint32_t op,const void *data,uint32_t size) {
    Pending *p=slot(cb);
    uintptr_t owner=atomic_load_explicit(&p->owner,memory_order_acquire);
    if (owner!=(uintptr_t)cb) {
        if (owner || !atomic_compare_exchange_strong(&p->owner,&owner,(uintptr_t)cb)) return 0;
    }
    Record record={op,size};
    if (p->used+sizeof record+size>sizeof p->bytes) drain(p);
    if (!p->used) {
        uint64_t abi=DM_LVP_ABI;
        memcpy(p->bytes,&abi,sizeof abi);
        p->used=sizeof abi;
    }
    memcpy(p->bytes+p->used,&record,sizeof record);
    p->used+=sizeof record;
    memcpy(p->bytes+p->used,data,size);
    p->used+=size;
    return 1;
}

static int record_command(VkCommandBuffer cb,uint32_t op,const void *data) {
    switch (op) {
#define SCALAR(name,type) case OP_##name: return append_command(cb,op,data,sizeof(type));
    DM_SCALARS(SCALAR)
#undef SCALAR
    case OP_vkCmdSetViewport: {
        const Args_vkCmdSetViewport *a=data;
        if (a->viewportCount!=1) break;
        View v={*a,*a->pViewports};
        v.args.pViewports=NULL;
        return append_command(cb,op,&v,sizeof v);
    }
    case OP_vkCmdSetScissor: {
        const Args_vkCmdSetScissor *a=data;
        if (a->scissorCount!=1) break;
        Clip v={*a,*a->pScissors};
        v.args.pScissors=NULL;
        return append_command(cb,op,&v,sizeof v);
    }
    case OP_vkCmdBindVertexBuffers: {
        const Args_vkCmdBindVertexBuffers *a=data;
        if (a->bindingCount!=1) break;
        Vertex v={*a,*a->pBuffers,*a->pOffsets};
        v.args.pBuffers=NULL;
        v.args.pOffsets=NULL;
        return append_command(cb,op,&v,sizeof v);
    }
    case OP_vkCmdClearColorImage: {
        const Args_vkCmdClearColorImage *a=data;
        if (a->rangeCount!=1) break;
        Clear v={*a,*a->pColor,*a->pRanges};
        v.args.pColor=NULL;
        v.args.pRanges=NULL;
        return append_command(cb,op,&v,sizeof v);
    }
    case OP_vkCmdPipelineBarrier: {
        const Args_vkCmdPipelineBarrier *a=data;
        if (a->memoryBarrierCount || a->bufferMemoryBarrierCount || a->imageMemoryBarrierCount!=1 ||
            a->pImageMemoryBarriers->pNext) break;
        Barrier v={*a,*a->pImageMemoryBarriers};
        v.args.pMemoryBarriers=NULL;
        v.args.pBufferMemoryBarriers=NULL;
        v.args.pImageMemoryBarriers=NULL;
        return append_command(cb,op,&v,sizeof v);
    }
    }
    release_commands(cb,0);
    return 0;
}
#else
// Check the entire packet before making any driver call. Never interpret
// an arbitrary opcode as another batch or a non-recording API.
static int replay(const unsigned char *data,uint32_t size,int execute) {
    if (size<sizeof(uint64_t)+sizeof(Record) || size>DM_BATCH_MAX) return 0;
    uint64_t abi;
    memcpy(&abi,data,sizeof abi);
    if (abi!=DM_LVP_ABI) return 0;
    VkCommandBuffer cb=NULL;
    unsigned count=0;
    for (uint32_t off=sizeof abi;off<size;) {
        Record h;
        if (size-off<sizeof h) return 0;
        memcpy(&h,data+off,sizeof h);
        off+=sizeof h;
        if (size-off<h.bytes || h.bytes<sizeof cb || h.op>=sizeof(names)/sizeof(names[0]) ||
            !functions[h.op]) return 0;
        VkCommandBuffer current;
        memcpy(&current,data+off,sizeof current);
        if (!current || (cb && current!=cb)) return 0;
        cb=current;
        switch (h.op) {
#define SCALAR(name,type) case OP_##name: { \
            type a; if (sizeof a!=h.bytes) return 0; memcpy(&a,data+off,sizeof a); \
            if (execute) dm_icd_dispatch_v1(h.op,&a,sizeof a); break; }
        DM_SCALARS(SCALAR)
#undef SCALAR
#define LOAD(name,type) case OP_##name: { type v; if (sizeof v!=h.bytes) return 0; memcpy(&v,data+off,sizeof v);
#define RUN if (execute) dm_icd_dispatch_v1(h.op,&v.args,sizeof v.args); break; }
        LOAD(vkCmdSetViewport,View)
            if (v.args.viewportCount!=1) return 0;
            v.args.pViewports=&v.viewport;
        RUN
        LOAD(vkCmdSetScissor,Clip)
            if (v.args.scissorCount!=1) return 0;
            v.args.pScissors=&v.rect;
        RUN
        LOAD(vkCmdBindVertexBuffers,Vertex)
            if (v.args.bindingCount!=1) return 0;
            v.args.pBuffers=&v.buffer;
            v.args.pOffsets=&v.offset;
        RUN
        LOAD(vkCmdClearColorImage,Clear)
            if (v.args.rangeCount!=1) return 0;
            v.args.pColor=&v.color;
            v.args.pRanges=&v.range;
        RUN
        LOAD(vkCmdPipelineBarrier,Barrier)
            if (v.args.memoryBarrierCount || v.args.bufferMemoryBarrierCount ||
                v.args.imageMemoryBarrierCount!=1 || v.barrier.pNext) return 0;
            v.args.pMemoryBarriers=NULL;
            v.args.pBufferMemoryBarriers=NULL;
            v.args.pImageMemoryBarriers=&v.barrier;
        RUN
#undef RUN
#undef LOAD
        default: return 0;
        }
        ++count;
        off+=h.bytes;
    }
    return count;
}
#endif
