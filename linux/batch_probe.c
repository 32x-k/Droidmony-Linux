// Unit test the generated stubs and native dispatcher with a recording driver.
// Compile once per side, without opening any graphics device.
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "dm_vk.h"
uint64_t dm_icd_dispatch_v1(uint32_t,const void *,uint32_t);
void install_driver(void);
unsigned observed(void);
#ifdef TEST_GUEST
#include "packets.h"
static unsigned calls;
static uint64_t call_cpu(uintptr_t op,const void *args,size_t n) {
    ++calls;
    assert(n<=256);
    return dm_icd_dispatch_v1(op,args,n);
}
#define DM_LVP_GUEST
#include "lvp_batch.h"
#include "stubs.h"
int main(void) {
    install_driver();
    VkCommandBuffer a=(VkCommandBuffer)0x1000, b=(VkCommandBuffer)0x2030;
    assert(slot(a)==slot(b));
    VkRect2D clip={{3,4},{5,6}};
    dm_vkCmdSetScissor(a,0,1,&clip);
    clip.offset.x=90;
    dm_vkCmdDraw(a,3,1,0,0);
    assert(!calls && !observed());
    dm_vkCmdDraw(b,3,1,0,0);
    assert(calls==1 && observed()==1);
    Pending *p=slot(a);
    unsigned char copy[256];
    memcpy(copy,p->bytes,p->used);
    copy[0]^=1;
    assert(dm_icd_dispatch_v1(DM_BATCH_OP,copy,p->used)!=0);
    assert(dm_icd_dispatch_v1(DM_BATCH_OP,p->bytes,p->used-1)!=0);
    assert(observed()==1);
    assert(dm_vkEndCommandBuffer(a)==VK_SUCCESS);
    assert(calls==3 && observed()==4);
    dm_vkCmdDraw(a,3,1,0,0);
    assert(dm_vkResetCommandBuffer(a,0)==VK_SUCCESS);
    assert(calls==4 && observed()==5);
    for (int i=0;i<100;++i) dm_vkCmdDraw(a,3,1,0,0);
    VkRect2D rects[2]={clip,clip};
    dm_vkCmdSetScissor(a,0,2,rects);
    assert(observed()==106 && calls<25);
    assert(dm_vkEndCommandBuffer(a)==VK_SUCCESS && observed()==107);
    return 0;
}
#else
#include "lvp.c"
static unsigned received;
unsigned observed(void) { return received; }
static void draw(VkCommandBuffer cb,uint32_t vertices,uint32_t instances,uint32_t first,uint32_t instance) {
    assert(cb && vertices==3 && instances==1 && !first && !instance);
    ++received;
}
static void scissor(VkCommandBuffer cb,uint32_t first,uint32_t count,const VkRect2D *r) {
    assert(cb && !first);
    if (count==1) assert(received==1 && r->offset.x==3);
    else assert(count==2 && received==105 && r[1].offset.x==90);
    ++received;
}
static VkResult end(VkCommandBuffer cb) {
    assert(cb);
    ++received;
    return VK_SUCCESS;
}
static VkResult reset(VkCommandBuffer cb,VkCommandBufferResetFlags flags) {
    assert(!flags);
    return end(cb);
}
void install_driver(void) {
    functions[OP_vkCmdDraw]=(PFN_vkVoidFunction)draw;
    functions[OP_vkCmdSetScissor]=(PFN_vkVoidFunction)scissor;
    functions[OP_vkEndCommandBuffer]=(PFN_vkVoidFunction)end;
    functions[OP_vkResetCommandBuffer]=(PFN_vkVoidFunction)reset;
}
#endif
