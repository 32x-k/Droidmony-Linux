// Tiny freestanding AArch64 guest. Each failure gets its own exit code.
#include "rt.h"
static void finish(int status) {
    sc(N_exit_group, status);
    __builtin_unreachable();
}
extern "C" void _start() {
    char path[100] = {};
    int proc=sc(N_openat,-100,(u64)"/proc/self/cmdline",0);
    if (proc<0 || sc(N_read,proc,(u64)path,sizeof(path))!=11 ||
        !eq(path,"/bin/probe")) finish(9);
    sc(N_close,proc);
    if (sc(174) != 0) finish(10);
    if (sc(17,(u64)path,sizeof(path)) != 2 || path[0]!='/' || path[1]) finish(11);
    int fd=sc(56,-100,(u64)"/etc/dm-probe",0);
    if (fd<0) finish(12);
    if (sc(63,fd,(u64)path,4)!=4 || path[0]!='d' || path[3]!='!') finish(13);
    sc(N_close,fd);
    if (sc(56,-100,(u64)"/etc/dm-missing",0)!=-ENOENT) finish(14);
    if (sc(146,1234) || sc(174)!=1234) finish(15);
    i64 pid=sc(172);
    // Signal zero only checks identity. The Linux supervisor is outside
    // the guest, whereas the guest parent below must be identifiable.
    if (sc(129,sc(173),0)!=-EPERM) finish(24);
    i64 child=sc(220,17);
    if (child<0) finish(16);
    if (!child) {
        if (sc(172)==pid || sc(173)!=pid || sc(174)!=1234) finish(17);
        if (sc(129,pid,0)!=0) finish(25);
        const char* av[]={"next",nullptr};
        const char* ev[]={"PATH=/bin",nullptr};
        sc(221,(u64)"/bin/next",(u64)av,(u64)ev);
        finish(18);
    }
    int status=0;
    if (sc(260,child,(u64)&status,0,0)!=child) finish(19);
    if (status!=0) finish((status>>8) ? (status>>8) : 20);
    static const char ok[]="guest: paths uid fork exec wait OK\n";
    sc(N_write,1,(u64)ok,sizeof(ok)-1);
    finish(0);
}
