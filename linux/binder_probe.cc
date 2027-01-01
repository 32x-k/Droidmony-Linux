// Guest-side Binder ABI test, no host binder driver or Android system needed.
#include "rt.h"

struct Buffer {
    u64 write_size, written, write_data, read_size, received, read_data;
};
struct Tx {
    u64 target, cookie;
    u32 code, flags, pid, uid;
    u64 size, offsets_size, data, offsets;
};
struct __attribute__((packed)) Packet { u32 op; Tx tx; };
static_assert(sizeof(Packet)==68 && sizeof(Buffer)==48);
#ifdef DM_TEST_FILES
struct FileObject { u32 type,flags; u64 fd,cookie; };
struct Payload { u64 value; FileObject files[DM_TEST_FILES]; };
static Payload payload;
static u64 offsets[DM_TEST_FILES];
#endif

[[noreturn]] static void done(int status) {
    sc(N_exit_group, status);
    __builtin_unreachable();
}

static long open_channel() {
    long fd=sc(N_openat,-100,(u64)"/dev/binder",2);
    if (fd<0) done(30);
    int version=0;
    if (sc(N_ioctl,fd,0xc0046209,(u64)&version) || version!=8) done(31);
    if (sc(N_mmap,0,1048576,1,2,fd,0)<0) done(32);
    return fd;
}

static u64 exchange(long fd, void* data, long size, u32 expected) {
    u32 out[128];
    for (int i=0;i<8;i++) {
        Buffer io={(u64)size,0,(u64)data,expected?sizeof(out):0,0,(u64)out};
        if (sc(N_ioctl,fd,0xc0306201,(u64)&io) || io.written!=io.write_size) done(33);
        if (!expected) return 0;
        size=0;
        for (u64 offset=0;offset+4<=io.received;) {
            u32 op=out[offset/4];
            if (op==expected) {
                auto msg=(Packet*)((u8*)out+offset);
                if (offset+sizeof(Packet)>io.received) done(34);
#ifdef DM_TEST_FILES
                if (expected==0x80407202) {
                    if (msg->tx.size!=sizeof(Payload) || msg->tx.offsets_size!=sizeof(offsets)) done(42);
                    auto parcel=(Payload*)msg->tx.data;
                    for (int i=0;i<DM_TEST_FILES;i++) {
                        auto &o=parcel->files[i];
                        int v=-1;
                        if (o.type!=0x66642a85 || o.cookie ||
                            sc(N_pread,o.fd,(u64)&v,4,0)!=4 || v!=i || sc(N_close,o.fd)) done(43);
                    }
                    return parcel->value;
                }
#endif
                if (msg->tx.size!=8) done(34);
                return *(u64*)msg->tx.data;
            }
            if (op==0x7205 || op==0x7211) done(35);
            offset+=4+((op>>16)&0x3fff);
        }
    }
    done(36);
}

extern "C" void _start() {
    long fd=open_channel();
    int zero=0;
    // A graphics driver can use a 'b' ioctl with the same number as
    // BINDER_SET_MAX_THREADS. It must never modify Binder's thread pool.
    long image=sc(N_memfd,(u64)"dm-test-image",1);
    if (image<0) done(46);
    if (sc(N_ioctl,image,0x40046205,(u64)&zero)>=0) done(47);
    sc(N_close,image);
    if (sc(N_ioctl,fd,0x40046207,(u64)&zero)) done(37);
    long pid=sc(220,17);
    if (pid<0) done(38);
    u64 value=0x12345678;
    if (!pid) {
#ifdef DM_FORK_BINDER
        // The child cannot consume messages from the parent's Binder pool.
        int version=0;
        if (sc(N_ioctl,fd,0xc0046209,(u64)&version)>=0 || version) done(45);
#endif
        sc(N_close,fd);
        long client=open_channel();
        Packet req={0x40406300,{0,0,17,0,0,0,8,0,(u64)&value,0}};
#ifdef DM_TEST_FILES
        payload.value=value;
        for (int i=0; i<DM_TEST_FILES; i++) {
            long f=sc(N_memfd,(u64)"dm-binder-test",1);
            if (f<0 || sc(N_write,f,(u64)&i,4)!=4) done(44);
            payload.files[i]={0x66642a85,0,(u64)f,0};
            offsets[i]=(u64)&payload.files[i]-(u64)&payload;
        }
        req.tx.data=(u64)&payload;
        req.tx.offsets=(u64)&offsets;
        req.tx.size=sizeof(payload);
        req.tx.offsets_size=sizeof(offsets);
#endif
        u64 res=exchange(client,&req,sizeof(req),0x80407203);
        done(res==value+1 ? 0 : 39);
    }
    u32 enter=0x630c;
    u64 incoming=exchange(fd,&enter,sizeof(enter),0x80407202);
    if (incoming!=value) done(40);
    incoming++;
    Packet reply={0x40406301,{0,0,0,0,0,0,8,0,(u64)&incoming,0}};
    exchange(fd,&reply,sizeof(reply),0);
    int status=0;
    if (sc(260,pid,(u64)&status,0,0)!=pid || status) done(41);
#ifdef DM_TEST_FILES
    static const char ok[]="guest: Binder descriptor order and contents OK\n";
#else
    static const char ok[]="guest: Binder request and reply OK\n";
#endif
    sc(N_write,1,(u64)ok,sizeof(ok)-1);
    done(0);
}
