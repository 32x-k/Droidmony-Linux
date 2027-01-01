// The virtual netlink endpoint lives on a longer AF_UNIX name. Receive
// into runtime-owned storage, translate the full name, then honour the
// guest's capacity. The reported length is the full translated length.
#pragma once
namespace linux_names {
struct Address {
    alignas(8) u8 storage[128]{};
    u32 length=sizeof(storage);

    void publish(u64 dest,u32 *size,bool query,bool self) {
        u32 capacity=*size;
        if (length>sizeof(storage)) length=sizeof(storage);
        if (query && length>=13) unsun((u64)storage,&length);
        net_name((u64)storage,&length,self);
        if (capacity && length) memcpy((void*)dest,storage,capacity<length?capacity:length);
        *size=length;
    }
};

static i64 query(long nr,u64 *x) {
    if (!x[1] || !x[2]) return sc(nr,x[0],x[1],x[2]);
    Address name;
    i64 rc=sc(nr,x[0],(u64)name.storage,(u64)&name.length);
    if (!rc) name.publish(x[1],(u32*)x[2],true,nr==204);
    return rc;
}

static i64 recvfrom(u64 *x) {
    if (!x[4] || !x[5]) return sc(207,x[0],x[1],x[2],x[3],x[4],x[5]);
    Address name;
    i64 rc=sc(207,x[0],x[1],x[2],x[3],(u64)name.storage,(u64)&name.length);
    if (rc>=0) name.publish(x[4],(u32*)x[5],false,false);
    return rc;
}

static i64 recvmsg(u64 *x) {
    struct Header {
        u64 addr;
        u32 length,pad;
        u64 vectors,count,control,controlLen;
        u32 flags,pad2;
    };
    static_assert(sizeof(Header)==56);
    auto *guest=(Header*)x[1];
    if (!guest || !guest->addr) return sc(212,x[0],x[1],x[2]);
    Address name;
    Header temp=*guest;
    temp.addr=(u64)name.storage;
    temp.length=sizeof(name.storage);
    i64 rc=sc(212,x[0],(u64)&temp,x[2]);
    if (rc>=0) {
        name.length=temp.length;
        name.publish(guest->addr,&guest->length,false,false);
        guest->controlLen=temp.controlLen;
        guest->flags=temp.flags;
    }
    return rc;
}
} // namespace linux_names
