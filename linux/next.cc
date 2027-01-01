#include "rt.h"
extern "C" void _start() {
    char path[64];
    auto n=sc(N_readlinkat,-100,(u64)"/proc/self/exe",(u64)path,sizeof(path));
    int code=n!=9 || path[5]!='n'?21:sc(174)!=1234?22:0;
    int fd=sc(N_openat,-100,(u64)"/proc/self/cmdline",0);
    if (fd<0 || sc(N_read,fd,(u64)path,sizeof(path))!=5 || !eq(path,"next")) code=23;
    sc(N_exit_group,code);
    __builtin_unreachable();
}
