// Deterministic CPU-only stream tests. No playback service or recorded data.
#include "playback.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace playback;

[[noreturn]] static void fail(const char *what,int line) {
    std::fprintf(stderr,"playback_test.cc line %d failed: %s\n",line,what);
    std::exit(1);
}
#define CHECK(x) do { if (!(x)) fail(#x,__LINE__); } while (0)

struct Fixture {
    Stream stream;
    DMsg msg{};
    DRing *ring;
    u8 *samples;

    Fixture(int hz,int channels,int fmt,int bytes) {
        msg.type=D_AUDIO; msg.w=hz; msg.h=channels; msg.n=hz/50;
        msg.fmt=fmt; msg.stride=bytes*channels;
        int fd=stream.open(msg);
        CHECK(fd>=0);
        ring=(DRing*)mmap(nullptr,msg.size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        close(fd);
        CHECK(ring!=MAP_FAILED);
        CHECK(msg.size==4096+ring->cap*msg.stride && ring->fill==msg.n*3);
        CHECK(ring->cap>=ring->fill && std::has_single_bit(ring->cap));
        samples=(u8*)ring+4096;
    }
    ~Fixture() { munmap(ring,msg.size); }
};

int main() {
    for (int invalid=0;invalid<8;invalid++) {
        Stream s;
        DMsg m{};
        m.type=D_AUDIO; m.w=48000; m.h=2; m.n=960; m.fmt=1; m.stride=4;
        switch(invalid) {
            case 0: m.w=0; break;
            case 1: m.w=384000; m.n=7680; break;
            case 2: m.h=0; break;
            case 3: m.h=9; m.stride=18; break;
            case 4: m.fmt=0; break;
            case 5: m.stride=8; break;
            case 6: m.type=D_MIC; break;
            case 7: m.n=0; break;
        }
        CHECK(s.open(m)<0);
    }
    // Input mono at 24 kHz. The midpoint between each pair should be
    // interpolated, including across the two output blocks.
    {
        Fixture q(24000,1,1,2);
        auto *p=(int16_t*)q.samples;
        for (int i=0;i<=480;i++) p[i]=i*2;
        q.ring->wr=481;
        for (int block=0;block<2;block++) {
            Mix a{};
            CHECK(q.stream.mix(a));
            for (int i=0;i<480;i++)
                CHECK(a[2*i]==block*480+i && a[2*i+1]==a[2*i]);
        }
        CHECK(q.ring->rd==480 && q.ring->tick==2);
        q.ring->last=1;
        Mix a{};
        CHECK(q.stream.mix(a) && q.ring->rd==481);
        CHECK(a[0]==960 && a[2]==960 && a[4]==0);
    }
    // Check 100 blocks with non-integer conversion, including ring wraps.
    for (int hz:{8000,11025,22050,44100,48000,88200,96000,192000}) {
        Fixture q(hz,2,1,2);
        auto *p=(int16_t*)q.samples;
        for (u32 i=0;i<q.ring->cap;i++) { p[2*i]=314; p[2*i+1]=-159; }
        for (int block=1;block<=100;block++) {
            q.ring->wr=q.ring->rd+q.ring->fill;
            Mix a{};
            CHECK(q.stream.mix(a));
            for (u32 i=0;i<frames;i++) CHECK(a[2*i]==314 && a[2*i+1]==-159);
            CHECK(q.ring->rd==u32(block*hz/100));
        }
    }
    {
        Fixture a(48000,2,2,4),b(48000,2,3,3),c(48000,4,4,4);
        float fp[]={.75f,-.75f,1.5f,-1.5f,std::numeric_limits<float>::quiet_NaN(),
                    std::numeric_limits<float>::infinity()};
        memcpy(a.samples,fp,sizeof(fp));
        u8 packed[]={0x00,0x00,0x60, 0xff,0x00,0xa0};
        memcpy(b.samples,packed,sizeof(packed));
        int32_t words[]={0,0,1,2, 0,0,1,2, 0x1234ffff,-0x12340000,3,4};
        memcpy(c.samples,words,sizeof(words));
        a.ring->wr=b.ring->wr=c.ring->wr=960;
        Mix m{};
        CHECK(a.stream.mix(m) && b.stream.mix(m) && c.stream.mix(m));
        auto result=limit(m);
        CHECK(m[0]==49152 && m[1]==-49152 && result[0]==32767 && result[1]==-32768);
        CHECK(result[2]==32767 && result[3]==-32768);
        CHECK(result[4]==0x1234 && result[5]==-0x1234);
    }
    {
        Fixture q(48000,2,1,2);
        q.ring->wr=960;
        q.ring->skip=960; q.ring->skips++;
        Mix m{};
        CHECK(!q.stream.mix(m) && q.ring->rd==960 && q.ring->tick==1);
        // The mapping and capacity always come from the server.
        q.ring->cap=0; q.ring->fill=~0u; q.ring->rd=~0u;
        q.ring->wr+=960;
        CHECK(q.stream.mix(m) && q.ring->rd==1440);
        q.ring->wr=0;
        CHECK(!q.stream.mix(m) && q.ring->dead==1);
    }
    puts("OK  PCM formats, mixing, resampling at 8 rates, wrap, drain and invalid rings");
}
