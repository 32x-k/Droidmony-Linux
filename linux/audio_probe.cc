// AArch64 client exercising the playback ABI, independent of a firmware.
#include "rt.h"
#include "../protocol/disp.h"
static DMsg msg;
static const struct { u16 domain; char path[108]; } endpoint={1,MSHDISP};
[[noreturn]] static void finish(int rc) {
    sc(N_exit_group,rc);
    __builtin_unreachable();
}

static int request(int s,u32 type,u32 stride) {
    msg.type=type; msg.w=48000; msg.h=2; msg.fmt=1; msg.stride=stride; msg.n=960;
    if (sc(N_write,s,(u64)&msg,D_HEAD)!=D_HEAD) finish(82);
    u64 iov[]={(u64)&msg,sizeof(msg)},control[4]={};
    u64 h[]={0,0,(u64)iov,1,(u64)control,sizeof(control),0};
    if (sc(212,s,(u64)h,0)!=D_HEAD || msg.type!=type) finish(83);
    return h[5]>=20 && control[0]==20 && control[1]==0x100000001ul ? (int)control[2] : -1;
}

extern "C" void _start() {
    int s=sc(198,1,5,0);
    if (s<0 || sc(203,s,(u64)&endpoint,2+sizeof(MSHDISP))) finish(81);
    if (request(s,D_MIC,4)>=0 || request(s,D_AUDIO,3)>=0) finish(84);
    int fd=request(s,D_AUDIO,4);
    if (fd<0) finish(85);
    if (msg.size<4096+4*2880 || sc(N_ftruncate,fd,4096)>=0) finish(86);
    auto r=(DRing*)sc(N_mmap,0,msg.size,3,1,fd,0);
    if ((i64)r<0 || r->cap<2880 || r->fill<960 || r->rd || r->wr) finish(87);
    sc(N_close,fd);
    static const char ready[]="waiting for playback\n";
    sc(N_write,1,(u64)ready,sizeof(ready)-1);
    char signal;
    if (sc(N_read,0,(u64)&signal,1)!=1 || signal!='!') finish(88);
    auto data=(u16*)((u64)r+4096);
    for (int i=0;i<960;i++) {
        data[2*i]=i;
        data[2*i+1]=0xffffu-i;
    }
    __atomic_store_n(&r->wr,960,__ATOMIC_RELEASE);
    const u64 timeout[]={0,200000000};
    for (int i=0;i<15;i++) {
        u32 tick=__atomic_load_n(&r->tick,__ATOMIC_ACQUIRE);
        if (__atomic_load_n(&r->rd,__ATOMIC_ACQUIRE)==960) {
            if (!tick || r->dead) finish(89);
            // Leave one period for the final block to reach the pipe.
            const u64 pause[]={0,50000000};
            sc(101,(u64)pause);
            finish(0);
        }
        sc(N_futex,(u64)&r->tick,0,tick,(u64)timeout);
    }
    finish(90);
}
