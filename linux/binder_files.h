// Linux defaults to ten queued datagrams per socket in a fresh network
// namespace. Binder publishes a transaction only after all its files have
// been sent. Sending them one by one can block both sides indefinitely.
// Keep each descriptor paired with its original cookie across SCM_RIGHTS
// batches, including when another thread receives a later transaction first.
static constexpr unsigned fileBatch=253;  // Linux SCM_MAX_FD
struct Rights {
    u64 len;
    int level,type;
    int fds[fileBatch];
};
static_assert(sizeof(Rights)==1032);

static bool fd_batch(Proc *to, u8 *data, const u64 *offsets, u64 total) {
    Sun2 addr;
    int n=sname(to->pid,0,addr), sock=sock_of(nullptr,0);
    if (sock<0) return false;
    u64 ids[fileBatch];
    Rights rights;
    rights.level=rights.type=1;
    unsigned count=0;
    for (u64 i=0;i<total;i++) {
        Obj *obj=(Obj*)(data+offsets[i]);
        if (obj->type==T_FD) {
            ids[count]=obj->cookie;
            rights.fds[count++]=(int)obj->h;
        }
        if (count && (count==fileBatch || i+1==total)) {
            u64 bytes=count*8, iov[2]={(u64)ids,bytes};
            rights.len=16+count*4;
            Msgh m={(u64)&addr,(u32)n,0,(u64)iov,1,(u64)&rights,(rights.len+7)&~7ul,0,0};
            i64 rc;
            do rc=sc(211,sock,(u64)&m,0x40); while(rc==-EINTR);
            if (rc!=(i64)bytes) {
                say("msh binder: %d files to %d failed: %d\n",(u64)count,(u64)to->pid,rc);
                return false;
            }
            count=0;
        }
    }
    return true;
}

static int fd_take(u64 id) {
    Local *l=loc();
    lock(l->fl);
    for (auto &entry:l->in) if (entry.id==id) {
        entry.id=0;
        int fd=entry.fd;
        unlock(l->fl);
        return fd;
    }
    int got=-1;
    while (got<0) {
        u64 ids[fileBatch],iov[2]={(u64)ids,sizeof(ids)};
        Rights rights;
        rights.len=0;
        Msgh m={0,0,0,(u64)iov,1,(u64)&rights,sizeof(rights),0,0};
        i64 rc=sc(212,l->sock,(u64)&m,0x40000040);
        if (rc==-EINTR) continue;
        if (rc<=0 || m.cl<20 || rights.len<20 || rights.len>sizeof(rights) ||
            rights.level!=1 || rights.type!=1) break;
        unsigned count=(rights.len-16)/4;
        if (count>fileBatch) count=fileBatch;
        if (rc!=(i64)count*8 || m.fl&(8|32)) {
            for(unsigned i=0;i<count;i++) sc(N_close,rights.fds[i]);
            break;
        }
        unsigned slot=0;
        for(unsigned i=0;i<count;i++) {
            if (ids[i]==id && got<0) { got=rights.fds[i]; continue; }
            while(slot<1024 && l->in[slot].id) slot++;
            if (slot<1024) l->in[slot++]={ids[i],rights.fds[i]};
            else {
                sc(N_close,rights.fds[i]);
                say("msh binder: incoming file table full\n");
            }
        }
    }
    unlock(l->fl);
    return got;
}
