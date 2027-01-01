// A freestanding guest, with distinct allocator and composer connections.
// Exercise actual guest socket name translation and descriptor transport.
#include "rt.h"
#include "../protocol/disp.h"

static DMsg msg, answer;
static const struct { u16 domain; char path[108]; } endpoint={1,MSHDISP};

[[noreturn]] static void finish(int rc) {
    sc(N_exit_group,rc);
    __builtin_unreachable();
}

static int connect_display() {
    int s=sc(198,1,5,0);
    if (s<0 || sc(203,s,(u64)&endpoint,2+sizeof(MSHDISP))) finish(50);
    return s;
}

static void send(int fd, u32 type) {
    msg.type=type;
    i64 n=D_HEAD+msg.n*sizeof(DLayer);
    if (sc(N_write,fd,(u64)&msg,n)!=n) finish(51);
}

static int receive(int fd,u32 type) {
    for (int i=0;i<120;i++) {
        u64 iov[]={(u64)&answer,sizeof(answer)},control[4]={};
        u64 h[]={0,0,(u64)iov,1,(u64)control,sizeof(control),0};
        if (sc(212,fd,(u64)h,0)!=D_HEAD) finish(52);
        if (answer.type==type)
            return h[5]>=20 && control[0]==20 && control[1]==0x100000001ul ? (int)control[2] : -1;
        if (answer.type!=D_VSYNC) finish(53);
    }
    finish(54);
}

extern "C" void _start() {
    int alloc=connect_display(), display=connect_display();
    send(display,D_DISPLAY);
    receive(display,D_HELLO);
    if (answer.w!=1280 || answer.h!=800 || answer.hz!=60) finish(55);
    msg.w=msg.h=2;
    msg.fmt=12;
    msg.stride=16;
    msg.usage=1<<10;
    msg.size=31; // one byte too short, must not get a file
    send(alloc,D_ALLOC);
    if (receive(alloc,D_ALLOC)>=0) finish(56);
    msg.size=32;
    send(alloc,D_ALLOC);
    int fd=receive(alloc,D_ALLOC);
    if (fd<0) finish(57);
    u64 st[16];
    if (sc(N_fstat,fd,(u64)st) || st[6]!=4096+D_META) finish(58);
    i64 addr=sc(N_mmap,0,32,3,1,fd,0);
    if (addr<0) finish(59);
    u32 *p=(u32*)addr;
    p[0]=0xff0000ff; p[1]=0xff00ff00;
    p[4]=0xffff0000; p[5]=0xffffffff;
    msg.seq=41; msg.n=1;
    DLayer& l=msg.l[0];
    l.ino=st[1]; l.flags=2; l.fmt=12; l.fence=-1;
    l.dst[2]=1280; l.dst[3]=800; l.crop[2]=2; l.crop[3]=2;
    l.alpha=1.f;
    // A short burst followed by silence must still publish its final frame.
    l.flags=1; l.color=0xff202020;
    send(display,D_SHOW);
    receive(display,D_DONE);
    if (answer.seq!=41) finish(61);
    l.flags=2; msg.seq=42;
    send(display,D_SHOW);
    receive(display,D_DONE);
    if (answer.seq!=42) finish(60);
    for(int i=0;i<12;i++) receive(display,D_VSYNC);
    msg.seq=l.ino; msg.n=0;
    send(alloc,D_FREE);
    static const char ok[]="guest: display allocation, scanout, acknowledgement and vsync OK\n";
    sc(N_write,1,(u64)ok,sizeof(ok)-1);
    finish(0);
}
