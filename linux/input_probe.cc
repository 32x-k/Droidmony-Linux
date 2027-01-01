// Verify each input device down to coordinates and SYN boundaries.
#include "rt.h"
struct Event { i64 sec,usec; u16 type,code; i32 value; };
static_assert(sizeof(Event)==24);
struct Sample { u16 type,code; i32 value; };
[[noreturn]] static void finish(int rc) {
    sc(N_exit_group,rc);
    __builtin_unreachable();
}
static void check(const char *path,const Sample *expected,u64 count) {
    int dev=sc(N_openat,-100,(u64)path,0);
    if (dev<0) finish(75);
    for (u64 i=0;i<count;i++) {
        Event item;
        if (sc(N_read,dev,(u64)&item,sizeof(item))!=sizeof(item)) finish(76);
        if (item.type!=expected[i].type || item.code!=expected[i].code ||
            item.value!=expected[i].value) finish(77+i);
    }
}
extern "C" void _start() {
    int fd=sc(N_openat,-100,(u64)"/dev/input/event0",0);
    if (fd<0) finish(70);
    u32 abs[6];
    if (sc(N_ioctl,fd,0x80184575,(u64)abs)<0 || abs[2]!=1279) finish(71);
    if (sc(N_ioctl,fd,0x80184576,(u64)abs)<0 || abs[2]!=799) finish(72);
    const char ready[]="waiting for input\n";
    sc(N_write,1,(u64)ready,sizeof(ready)-1);
    Event e[12];
    u64 n=0;
    while (n<sizeof(e)) {
        i64 got=sc(N_read,fd,(u64)e+n,sizeof(e)-n);
        if (got<1) finish(73);
        n+=got;
    }
    if (e[0].type!=3 || e[0].code!=0x2f || e[1].code!=0x39 || e[1].value<=0 ||
        e[2].code!=0x35 || e[2].value!=1279 || e[3].code!=0x36 || e[3].value!=799 ||
        e[6].code!=0x14a || e[6].value!=1 || e[7].type!=0 || e[8].code!=0x2f ||
        e[9].value!=-1 || e[10].code!=0x14a || e[10].value!=0 || e[11].type!=0) finish(74);
    static const Sample keyboard[]={{1,15,1},{},{1,15,0},{}};
    static const Sample mouse[]={
        {2,0,-30000},{2,1,-30000},{},
        {2,0,250},{2,1,172},{},
        {2,0,2308},{2,1,-971},{},
        {1,0x110,1},{},{1,0x110,0},{},
        {2,8,-2},{2,11,-240},{2,6,0},{2,12,60},{}
    };
    check("/dev/input/event2",keyboard,sizeof keyboard/sizeof *keyboard);
    check("/dev/input/event3",mouse,sizeof mouse/sizeof *mouse);
    finish(0);
}
