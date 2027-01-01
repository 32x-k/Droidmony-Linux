// Headless software display for the existing Droidmony seqpacket ABI.
// All descriptors and output files live inside the launcher's sandbox.
#include "../protocol/disp.h"
#include "playback.h"
#include "rgba.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <sys/un.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>
#ifdef DM_RADV
#include "amdgpu_buffer.h"
#endif

namespace {
constexpr int width=1280, height=800, dpi=160, hz=60;
constexpr u64 maxImage=256ull<<20;
constexpr size_t maxBuffers=1024;
constexpr const char *arena="/box/run/arena";
using Byte=unsigned char;
struct Buffer {
    Byte* addr;
    DMsg info;
    int owner;
#ifdef DM_RADV
    int dma;
#endif
};
std::unordered_map<u64,Buffer> buffers;
std::vector<Byte> rgb(width*height*3), pending(rgb.size()), saved(rgb.size());
bool dirty=false;
bool snapshots=true;
int composer=-1;
playback::Player sound;
bool playbackEnabled=false;
u64 frames=0, dropped=0, lastSaved=0, changes=0, lastStats=0, lastChange=0;

// The live viewer reads with pread and verifies the sequence number at
// both ends. Never map a guest-controlled file into the desktop viewer.
// Keep a slower PPM snapshot for tools that only need the last picture.
struct Live {
    u64 pulse,sequence,visible,lost;
    Byte pixels[width*height*3];
};
static_assert(offsetof(Live,pixels)==32);
Live *live=nullptr;
int liveFd=-1;

void startLive() {
    int fd=open("/box/run/frame.live",O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return;
    if (!ftruncate(fd,sizeof(Live))) {
        void *ptr=mmap(nullptr,sizeof(Live),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        if (ptr!=MAP_FAILED) {
            live=static_cast<Live*>(ptr);
            liveFd=fd;
            return;
        }
    }
    close(fd);
}

u64 now() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000000000ul+t.tv_nsec;
}

bool sendMsg(int s,const DMsg& msg,int fd=-1) {
    iovec iov{const_cast<DMsg*>(&msg),D_HEAD};
    msghdr h{};
    h.msg_iov=&iov;
    h.msg_iovlen=1;
    alignas(cmsghdr) char buf[CMSG_SPACE(sizeof(int))]={};
    if (fd>=0) {
        h.msg_control=buf;
        h.msg_controllen=sizeof(buf);
        auto *c=CMSG_FIRSTHDR(&h);
        c->cmsg_level=SOL_SOCKET;
        c->cmsg_type=SCM_RIGHTS;
        c->cmsg_len=CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(c),&fd,sizeof(fd));
    }
    ssize_t sent;
    do {sent=sendmsg(s,&h,MSG_NOSIGNAL|MSG_DONTWAIT);} while(sent<0 && errno==EINTR);
    return sent==D_HEAD;
}

bool allocate(int s,const DMsg& m) {
    const bool screen=m.type==D_ALLOC;
    if (!m.size || m.size>maxImage || (screen &&
        (m.w<=0 || m.h<=0 || m.w>16384 || m.h>16384 ||
         m.stride<u64(m.w)*d_bpp(m.fmt) || u64(m.stride)*m.h>m.size ||
         buffers.size()>=maxBuffers))) return sendMsg(s,m);
    u64 len=screen?((m.size+4095)&~4095ul)+D_META:m.size;
#ifdef DM_RADV
    int fd=dm_bo_alloc(len);
#else
    int fd=memfd_create("droidmony-display",MFD_CLOEXEC|MFD_ALLOW_SEALING);
#endif
    if (fd<0) return sendMsg(s,m);
    struct stat st{};
#ifdef DM_RADV
    bool ok=!fstat(fd,&st);
#else
    bool ok=!ftruncate(fd,len) && !fstat(fd,&st) &&
            fcntl(fd,F_ADD_SEALS,F_SEAL_SHRINK|F_SEAL_GROW|F_SEAL_SEAL)==0;
#endif
    if (ok && screen) {
        auto data=static_cast<Byte*>(mmap(nullptr,m.size,PROT_READ,MAP_SHARED,fd,0));
        ok=data!=MAP_FAILED;
        if (ok) {
            ok=buffers.emplace(st.st_ino,Buffer{data,m,s
#ifdef DM_RADV
                ,fd
#endif
            }).second;
            if (!ok) munmap(data,m.size);
        }
    }
    bool sent=sendMsg(s,m,ok?fd:-1);
#ifdef DM_RADV
    if (!ok || !screen)
#endif
        close(fd);
    return sent;
}

void forget(u64 id) {
    auto it=buffers.find(id);
    if (it!=buffers.end()) {
        munmap(it->second.addr,it->second.info.size);
#ifdef DM_RADV
        close(it->second.dma);
#endif
        buffers.erase(it);
    }
}

void decode(const Byte *p,u32 fmt,Byte *q) {
    if (fmt==3) {
        unsigned v=p[0]|(unsigned(p[1])<<8);
        q[0]=(v>>11)*255/31; q[1]=((v>>5)&63)*255/63; q[2]=(v&31)*255/31; q[3]=255;
    } else if (fmt==34) {
        u32 v; memcpy(&v,p,4);
        for (int i=0;i<3;i++) q[i]=Byte(v>>(10*i+2));
        q[3]=(v>>30)*85;
    } else if (fmt==39) {
        for (int i=0;i<4;i++) {
            _Float16 v;
            memcpy(&v,p+2*i,2);
            float f=float(v);
            q[i]=std::isfinite(f)?Byte(255*std::clamp(f,0.f,1.f)):0;
        }
    } else {
        memcpy(q,p,4);
        if (fmt==11) q[3]=255;
    }
}

bool paint(const DLayer& l) {
    auto it=buffers.find(l.ino);
    const bool solid=l.flags&1;
    if (!solid && it==buffers.end()) return false;
    auto [x,y,w,h]=l.dst;
    auto [cx,cy,cw,ch]=l.crop;
    if (w<=0 || h<=0 || !std::isfinite(l.alpha)) return false;
    const Buffer *b=solid?nullptr:&it->second;
    if (b && (cx<0 || cy<0 || cw<=0 || ch<=0 ||
        (long)cx+cw>b->info.w || (long)cy+ch>b->info.h || !d_android(b->info.fmt))) return false;
    int right=std::min<long>(width,(long)x+w), bottom=std::min<long>(height,(long)y+h);
    unsigned opacity=std::lround(255*std::clamp(l.alpha,0.f,1.f));
    unsigned turn=(l.flags>>2)&3;
    if (b && !turn && (l.flags&2) && opacity==255 && cw==w && ch==h &&
        (b->info.fmt==11 || b->info.fmt==12) && x>=0 && y>=0 &&
        right==long(x)+w && bottom==long(y)+h) {
        for (int j=0;j<h;j++) {
            const Byte *src=b->addr+u64(j+cy)*b->info.stride+u64(cx)*4;
            Byte *dst=&rgb[((y+j)*width+x)*3];
            dm_rgb_row(dst,src,(unsigned)w);
        }
        return true;
    }
    for (int j=std::max(y,0);j<bottom;j++) {
        for (int i=std::max(x,0);i<right;i++) {
            Byte q[4];
            if (solid) memcpy(q,&l.color,4);
            else {
                long u=long(i)-x,v=long(j)-y;
                int sx,sy;
                switch(turn) {
                    case 1: sx=v*cw/h; sy=ch-1-u*ch/w; break;
                    case 2: sx=cw-1-u*cw/w; sy=ch-1-v*ch/h; break;
                    case 3: sx=cw-1-v*cw/h; sy=u*ch/w; break;
                    default: sx=u*cw/w; sy=v*ch/h;
                }
                auto p=b->addr+u64(sy+cy)*b->info.stride+u64(sx+cx)*d_bpp(b->info.fmt);
                decode(p,b->info.fmt,q);
            }
            Byte *dst=&rgb[(j*width+i)*3];
            const unsigned a=((l.flags&2)?255:q[3])*opacity/255;
            for (int c=0;c<3;c++) {
                unsigned src=q[c]*(solid?a:opacity);
                dst[c]=std::min(255u,(src+dst[c]*(255-a)+127)/255);
            }
        }
    }
    return true;
}

bool save() {
    int fd=open("/box/run/frame.new",O_CREAT|O_WRONLY|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);
    if (fd<0) return false;
    FILE* f=fdopen(fd,"wb");
    if (!f) { close(fd); return false; }
    bool ok=fprintf(f,"P6\n%d %d\n255\n",width,height)>0 &&
            fwrite(pending.data(),1,pending.size(),f)==pending.size();
    return !fclose(f) && ok && !rename("/box/run/frame.new","/box/run/frame.ppm");
}

void flushFrame() {
    // A static desktop can stop submitting immediately after the first burst.
    // Always publish its last complete frame, even if no more SHOWs arrive.
    if (!dirty || (now()-lastSaved<1000000000 && now()-lastChange<100000000)) return;
    dirty=false;
    if (lastSaved && pending==saved) return;
    if (snapshots && !save()) { perror("frame write"); return; }
    pending.swap(saved);
    lastSaved=now();
    changes++;
}

bool frame(int s,const DMsg& m,const std::vector<int>& fds) {
    if (!m.n || m.n>D_MAXL || composer!=s) return false;
    bool ok=true;
    // A full, opaque bottom layer overwrites every channel. Failed paints
    // are not published, and the next frame checks coverage afresh.
    const DLayer &bottom=m.l[0];
    if (!(bottom.flags&2) || bottom.alpha!=1.f ||
        bottom.dst[0] || bottom.dst[1] || bottom.dst[2]!=width || bottom.dst[3]!=height)
        std::fill(rgb.begin(),rgb.end(),0);
    for (unsigned i=0;i<m.n;i++) {
        auto& l=m.l[i];
        if (l.fence>=0) {
            if ((size_t)l.fence>=fds.size()) return false;
            pollfd p{fds[l.fence],POLLIN,0};
            if (poll(&p,1,250)<=0 || !(p.revents&POLLIN)) { ok=false; break; }
        }
#ifdef DM_RADV
        auto it=buffers.find(l.ino);
        int dma=(!(l.flags&1) && it!=buffers.end()) ? it->second.dma : -1;
        if (dma>=0 && dm_bo_sync(dma,DMA_BUF_SYNC_START|DMA_BUF_SYNC_READ)) { ok=false; break; }
        bool painted=paint(l);
        if (dma>=0 && dm_bo_sync(dma,DMA_BUF_SYNC_END|DMA_BUF_SYNC_READ)) painted=false;
        if (!painted) { ok=false; break; }
#else
        if (!paint(l)) { ok=false; break; }
#endif
    }
    DMsg ack{};
    ack.type=D_DONE;
    ack.seq=m.seq;
    if (!sendMsg(s,ack)) return false;
    if (ok) {
        frames++;
        u64 stamp=now();
        if (live) {
            // As in native/screen.cc, count successful presents, including
            // identical ones. The viewer's own repaint rate is independent.
            u64 pulse=((stamp/1000)<<20)|(frames&0xfffff);
            __atomic_store_n(&live->pulse,pulse,__ATOMIC_RELEASE);
            __atomic_store_n(&live->lost,dropped,__ATOMIC_RELEASE);
        }
        const auto &previous=dirty?pending:saved;
        if (frames==1 || rgb!=previous) {
            if (live) {
                __atomic_add_fetch(&live->sequence,1,__ATOMIC_ACQ_REL);
                memcpy(live->pixels,rgb.data(),rgb.size());
                if (!live->visible && std::any_of(rgb.begin(),rgb.end(),[](Byte c){return c!=0;}))
                    live->visible=1;
                __atomic_add_fetch(&live->sequence,1,__ATOMIC_RELEASE);
                // MAP_SHARED pixel writes alone do not trigger inotify.
                // Notify only after the sequence is even. A viewer without
                // file notifications still polls the same frame format.
                if (!snapshots) (void)futimens(liveFd,nullptr);
            }
            lastChange=stamp;
            pending.swap(rgb);
            dirty=true;
        }
        flushFrame();
    } else dropped++;
    if (frames+dropped<=3 || now()-lastStats>=5000000000ul) {
        lastStats=now();
        fprintf(stderr,"scanout: frames=%lu dropped=%lu changes=%lu layers=%u buffers=%zu\n",
                frames,dropped,changes,m.n,buffers.size());
    }
    return true;
}

bool handle(int s) {
    DMsg msg{};
    iovec iov{&msg,sizeof(msg)};
    alignas(cmsghdr) char buf[CMSG_SPACE(sizeof(int)*(D_MAXL+1))]={};
    msghdr h{};
    h.msg_iov=&iov; h.msg_iovlen=1; h.msg_control=buf; h.msg_controllen=sizeof(buf);
    ssize_t n=recvmsg(s,&h,MSG_CMSG_CLOEXEC);
    std::vector<int> fds;
    for (auto *c=n>0?CMSG_FIRSTHDR(&h):nullptr;c;c=CMSG_NXTHDR(&h,c)) {
        if (c->cmsg_level!=SOL_SOCKET || c->cmsg_type!=SCM_RIGHTS) continue;
        auto *f=reinterpret_cast<int*>(CMSG_DATA(c));
        fds.insert(fds.end(),f,f+(c->cmsg_len-CMSG_LEN(0))/sizeof(int));
    }
    bool ok=false;
    if (n>=ssize_t(D_HEAD) && !(h.msg_flags&(MSG_TRUNC|MSG_CTRUNC))) {
        switch(msg.type) {
            case D_AUDIO: case D_MIC: {
                int fd=-1;
                msg.size=0;
                if (playbackEnabled && msg.type==D_AUDIO && fds.empty() && n==D_HEAD)
                    fd=sound.add(s,msg);
                ok=sendMsg(s,msg,fd);
                if (fd>=0) {
                    fprintf(stderr,"playback: %d Hz %d channels format=%u\n",msg.w,msg.h,msg.fmt);
                    close(fd);
                }
                break;
            }
            case D_PLAIN: case D_ALLOC: ok=allocate(s,msg); break;
            case D_FREE: forget(msg.seq); ok=true; break;
            case D_DISPLAY:
                msg.type=D_HELLO; msg.n=1;
                msg.w=width; msg.h=height; msg.hz=hz; msg.dpi=dpi;
                ok=sendMsg(s,msg);
                if (ok) { composer=s; fprintf(stderr,"scanout: connected %dx%d @ %d\n",width,height,hz); }
                break;
            case D_SHOW:
                if (msg.n<=D_MAXL && n==ssize_t(D_HEAD+msg.n*sizeof(DLayer))) ok=frame(s,msg,fds);
                break;
            case D_LIGHT: case D_POWER:
                if (msg.type==D_POWER) {
                    int power=open("/box/run/panel-power",O_WRONLY|O_CREAT|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
                    if (power>=0) {
                        char state=msg.n?'0':'1';
                        (void)write(power,&state,1);
                        close(power);
                    }
                }
                fprintf(stderr,"scanout: %s=%u\n",msg.type==D_POWER?"power":"backlight",msg.n);
                ok=true; break;
            default: break;
        }
    }
    for (int fd:fds) close(fd);
    return ok;
}

int listen_socket() {
    int f=open(arena,O_RDONLY|O_CLOEXEC);
    u64 magic=0;
    if (f<0 || read(f,&magic,8)!=8 || !magic) return -1;
    close(f);
    sockaddr_un a{};
    a.sun_family=AF_UNIX;
    snprintf(a.sun_path+1,sizeof(a.sun_path)-1,"m%08x%s",u32(magic>>32),MSHDISP);
    int fd=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
    if (fd<0 || bind(fd,(sockaddr*)&a,offsetof(sockaddr_un,sun_path)+1+strlen(a.sun_path+1)) || listen(fd,128)) return -1;
    return fd;
}
} // namespace

int main() {
#ifdef DM_RADV
    if (dm_bo_open()) { fprintf(stderr,"scanout: iGPU allocation unavailable\n"); return 1; }
#endif
    playbackEnabled=getenv("DM_AUDIO")!=nullptr;
    snapshots=getenv("DM_TRANSIENT_SCREEN")==nullptr;
    int listener=listen_socket();
    if (listener<0) {perror("display listener"); return 1;}
    startLive();
    int clock=timerfd_create(CLOCK_MONOTONIC,TFD_CLOEXEC);
    itimerspec ts{{0,1000000000/hz},{0,1000000000/hz}};
    if (clock<0 || timerfd_settime(clock,0,&ts,nullptr)) return 1;
    std::vector<pollfd> clients={{listener,POLLIN,0},{clock,POLLIN,0}};
    fprintf(stderr,"scanout: ready\n");
    if (write(STDOUT_FILENO,"R",1)!=1) return 1;
    close(STDOUT_FILENO);
    for (;;) {
        if (poll(clients.data(),clients.size(),-1)<0) {
            if (errno==EINTR) continue;
            return 1;
        }
        for (size_t i=clients.size();i-->2;) {
            auto c=clients[i];
            if (!c.revents || ((c.revents&POLLIN) && handle(c.fd))) continue;
            if (c.fd==composer) composer=-1;
            if (playbackEnabled) sound.remove(c.fd);
            for(auto it=buffers.begin();it!=buffers.end();) {
                if (it->second.owner==c.fd) forget((it++)->first); else ++it;
            }
            close(c.fd);
            clients.erase(clients.begin()+i);
        }
        if (clients[1].revents) {
            u64 tick;
            if (read(clock,&tick,8)!=8) return 1;
            flushFrame();
            if (composer>=0) {
                DMsg m{};
                m.type=D_VSYNC;
                m.seq=now();
                sendMsg(composer,m);
            }
        }
        if (clients[0].revents) {
            int fd=accept4(listener,nullptr,nullptr,SOCK_CLOEXEC);
            if (fd>=0 && clients.size()<512) clients.push_back({fd,POLLIN,0});
            else if (fd>=0) close(fd);
        }
    }
}
