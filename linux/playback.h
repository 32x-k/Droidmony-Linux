// Playback inside the guest namespace. The only host-facing audio path is
// a nonblocking pipe of little-endian S16 stereo. No sound service sockets.
#pragma once
#include "../protocol/disp.h"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <linux/futex.h>
#include <mutex>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>

namespace playback {
constexpr u32 rate=48000, frames=rate/100;
using Mix=std::array<int32_t,frames*2>;
using Block=std::array<int16_t,frames*2>;
static_assert(std::endian::native==std::endian::little && sizeof(Block)<=4096);

inline int32_t sample(const u8 *p,u32 format) {
    if (format==2) {
        float f;
        memcpy(&f,p,sizeof(f));
        if (!std::isfinite(f)) return 0;
        return std::clamp(int32_t(std::clamp(f,-1.f,1.f)*32768.f),-32768,32767);
    }
    // The two most significant bytes of signed 16/24/32 bit PCM.
    int16_t v;
    memcpy(&v,p+(format==1?0:format==3?1:2),2);
    return v;
}

inline Block limit(const Mix &mix) {
    Block block;
    for (size_t i=0;i<mix.size();i++)
        block[i]=std::clamp(mix[i],-32768,32767);
    return block;
}

class Stream {
    DRing *ring=nullptr;
    size_t length=0;
    // Never use guest-writable cap, fill, rd or hw for addressing.
    u32 capacity=0, inputRate=0, stride=0, right=0, format=0;
    u32 readPos=0, seenSkips=0, phase=0;
    bool started=false;

    void wake() {
        __atomic_add_fetch(&ring->tick,1,__ATOMIC_RELEASE);
        syscall(SYS_futex,&ring->tick,FUTEX_WAKE,1,nullptr,nullptr,0);
    }

    int32_t value(u32 pos,u32 offset) const {
        auto *data=reinterpret_cast<const u8*>(ring)+4096;
        return sample(data+size_t(pos&(capacity-1))*stride+offset,format);
    }
public:
    Stream()=default;
    Stream(const Stream&)=delete;
    Stream& operator=(const Stream&)=delete;
    ~Stream() {
        if (!ring) return;
        __atomic_store_n(&ring->dead,1,__ATOMIC_RELEASE);
        wake();
        munmap(ring,length);
    }

    // The descriptor belongs to the caller. Drop the mapping on disconnect.
    int open(DMsg &m) {
        if (ring || m.type!=D_AUDIO || m.w<8000 || m.w>192000 ||
            m.h<1 || m.h>8 || m.fmt<1 || m.fmt>4 || m.n!=u32(m.w)/50)
            return -1;
        const u32 bytes=m.fmt==1?2:m.fmt==3?3:4;
        if (m.stride!=u32(m.h)*bytes) return -1;
        inputRate=m.w; format=m.fmt; stride=m.stride; right=m.h==1?0:bytes;
        capacity=std::bit_ceil(4*m.n);
        length=4096+capacity*stride;
        int fd=memfd_create("droidmony-playback",MFD_CLOEXEC|MFD_ALLOW_SEALING);
        if (fd<0) return -1;
        void *mapping=MAP_FAILED;
        if (!ftruncate(fd,length) &&
            fcntl(fd,F_ADD_SEALS,F_SEAL_SHRINK|F_SEAL_GROW|F_SEAL_SEAL)==0)
            mapping=mmap(nullptr,length,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        if (mapping==MAP_FAILED) { close(fd); return -1; }
        ring=static_cast<DRing*>(mapping);
        ring->cap=capacity;
        ring->fill=m.n*3;
        m.size=length;
        return fd;
    }

    // One 10 ms quantum. Resample using an integer phase accumulator so
    // that non-integral ratios and the 32-bit wire counters do not drift.
    bool mix(Mix &out) {
        const u32 skips=__atomic_load_n(&ring->skips,__ATOMIC_ACQUIRE);
        const u32 skip=__atomic_load_n(&ring->skip,__ATOMIC_RELAXED);
        const bool last=__atomic_load_n(&ring->last,__ATOMIC_ACQUIRE);
        const u32 end=__atomic_load_n(&ring->wr,__ATOMIC_ACQUIRE);
        const u32 before=readPos;
        if (end-readPos>capacity) {
            __atomic_store_n(&ring->dead,1,__ATOMIC_RELEASE);
            wake();
            return false;
        }
        if (seenSkips!=skips) {
            seenSkips=skips;
            if (skip-readPos<=end-readPos) readPos=skip;
            phase=0;
            started=false;
        }
        u32 count=0;
        if (!started && (end-readPos>=inputRate/50 || (last && end!=readPos))) started=true;
        while (started && count<frames) {
            const u32 available=end-readPos;
            if (!available) { started=false; phase=0; break; }
            const u32 advance=(phase+inputRate)/rate;
            if (!last && (available<advance || (phase && available==1))) break;
            for (u32 side=0;side<2;side++) {
                const u32 offset=side*right;
                int32_t v=value(readPos,offset);
                if (phase && available>1) {
                    int32_t next=value(readPos+1,offset);
                    v+=int64_t(next-v)*phase/rate;
                }
                out[count*2+side]+=v;
            }
            ++count;
            phase=(phase+inputRate)%rate;
            readPos+=std::min(advance,available);
        }
        if (last && readPos==end) { phase=0; started=false; }
        if (before!=readPos) {
            __atomic_store_n(&ring->rd,readPos,__ATOMIC_RELEASE);
            wake();
        }
        return count!=0;
    }
};

class Player {
    std::mutex guard;
    std::condition_variable cv;
    std::unordered_map<int,Stream> streams;
    std::thread worker;
    bool quitting=false;
    int pipe=-1;

    void output(const Block &block) {
        if (pipe<0) {
            int fd=::open("/box/run/audio.pcm",O_WRONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
            if (fd<0) return;
            struct stat st{};
            if (fstat(fd,&st) || !S_ISFIFO(st.st_mode)) { close(fd); return; }
            pipe=fd;
        }
        // A missing or slow reader must never stall the guest's audio clock.
        ssize_t n=write(pipe,block.data(),sizeof(block));
        if (n<0 && errno!=EAGAIN && errno!=EINTR) { close(pipe); pipe=-1; }
    }

    void pump() {
        sigset_t blocked;
        sigemptyset(&blocked);
        sigaddset(&blocked,SIGPIPE);
        pthread_sigmask(SIG_BLOCK,&blocked,nullptr);
        using Clock=std::chrono::steady_clock;
        constexpr auto period=std::chrono::milliseconds(10);
        std::unique_lock lock(guard);
        while (!quitting) {
            cv.wait(lock,[this]{return quitting || !streams.empty();});
            auto next=Clock::now();
            while (!quitting && !streams.empty()) {
                Mix samples{};
                bool active=false;
                for (auto &item:streams) active|=item.second.mix(samples);
                lock.unlock();
                if (active) output(limit(samples));
                lock.lock();
                next+=period;
                if (next<Clock::now()-period) next=Clock::now()+period;
                cv.wait_until(lock,next,[this]{return quitting || streams.empty();});
            }
            if (pipe>=0) { close(pipe); pipe=-1; }
        }
    }
public:
    ~Player() {
        if (!worker.joinable()) return;
        { std::lock_guard lock(guard); quitting=true; }
        cv.notify_one();
        worker.join();
    }
    int add(int socket,DMsg &m) {
        std::lock_guard lock(guard);
        if (streams.size()>=16 || streams.contains(socket)) return -1;
        int fd=streams[socket].open(m);
        if (fd<0) { streams.erase(socket); return -1; }
        if (!worker.joinable()) worker=std::thread(&Player::pump,this);
        cv.notify_one();
        return fd;
    }
    void remove(int socket) {
        std::lock_guard lock(guard);
        if (streams.erase(socket)) cv.notify_one();
    }
};
} // namespace playback
