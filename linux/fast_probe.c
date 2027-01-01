#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <sys/mman.h>
#include <unistd.h>
typedef unsigned long Len;
extern int uncompress(void *, Len *, const void *, Len);
extern int uncompress2(void *, Len *, const void *, Len *);
extern int compress2(void *, Len *, const void *, Len, int);
extern const char *zlibVersion(void);
extern Len crc32(Len, const unsigned char *, unsigned);
extern Len adler32(Len, const unsigned char *, unsigned);
#define CHECK(x) do { if (!(x)) {printf("FAIL line %d\n", __LINE__); return 1;} } while(0)
enum { MAX = 4194304 };
static long stamp(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) _exit(5);
    return ts.tv_sec * 1000000000L + ts.tv_nsec;
}
int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    unsigned char *buf = mmap(NULL, 4UL*(MAX+4096), PROT_READ|PROT_WRITE,
                              MAP_ANONYMOUS|MAP_PRIVATE, -1, 0);
    CHECK(buf != MAP_FAILED);
    unsigned char *a = buf+32, *b = a+MAX+4096, *c = b+MAX+4096, *z = c+MAX+4096;
    for (unsigned i=0; i<MAX+128; ++i) a[i] = (i*31u + (i>>10)) & 255;
    const size_t sizes[] = {0,1,15,16,32,96,97,128,129,159,160,511,512,513,
                            4095,4096,4097,16384,65536,MAX,MAX+1};
    unsigned cases=0;
    for (unsigned j=0; j<sizeof sizes / sizeof *sizes; ++j) {
        size_t n=sizes[j];
        for (int d=0; d<4; ++d) {
            unsigned char *x=b+d, *y=a+7-d;
            x[-1]=5; x[n]=6;
            CHECK(memset(x,0x1ab,n)==x);
            for (size_t i=0;i<n;++i) CHECK(x[i]==0xab);
            CHECK(x[-1]==5 && x[n]==6);
            CHECK(memcpy(x,y,n)==x);
            for (size_t i=0;i<n;++i) CHECK(x[i]==y[i]);
            CHECK(x[-1]==5 && x[n]==6 && memcmp(x,y,n)==0);
            if (n) {
                for (size_t k=0;k<3;++k) {
                    size_t i=k==0?0:k==1?n/2:n-1;
                    x[i]^=128;
                    int result=memcmp(x,y,n);
                    CHECK((result>0 && x[i]>y[i]) || (result<0 && x[i]<y[i]));
                    printf("cmp %zu %d %zu %d\n",n,d,k,result);
                    x[i]^=128;
                }
            }
            CHECK(memmove(x+3,x,n)==x+3);
            for (size_t i=0;i<n;++i) CHECK(x[i+3]==y[i]);
            CHECK(memmove(x,x+3,n)==x);
            CHECK(!memcmp(x,y,n));
            ++cases;
        }
    }
    printf("memory %u\n",cases);
    CHECK(zlibVersion()!=NULL);
    for (int op=0;op<2;++op) {
        Len (*fn)(Len,const unsigned char *,unsigned)=op ? adler32 : crc32;
        Len seed=fn(0,NULL,0);
        CHECK(seed==(Len)op);
        const unsigned lens[]={0,1,4095,4096,4097,16384,1048576,1048577};
        for (unsigned j=0;j<sizeof lens/sizeof *lens;++j) {
            unsigned bytes=lens[j];
            Len value=fn(seed,a+3,bytes);
            Len first=fn(seed,a+3,bytes/2);
            CHECK(fn(first,a+3+bytes/2,bytes-bytes/2)==value);
            printf("check %d %u %lu %lu\n",op,bytes,value,fn(0x12345678,a,bytes));
        }
    }
    Len n=1048576, packed=MAX;
    CHECK(compress2(z,&packed,a,n,3)==0 && packed<MAX-8);
    Len sz=n+4, used=packed+7;
    CHECK(uncompress2(b,&sz,z,&used)==0 && sz==n && used==packed && !memcmp(a,b,n));
    sz=n;
    CHECK(uncompress(c,&sz,z,packed)==0 && sz==n && !memcmp(a,c,n));
    for (unsigned mode=0;mode<4;++mode) {
        sz=mode==0?300:mode==1?n/2:n;
        used=mode==2?packed-1:packed;
        if (mode==3) z[0]^=0x80;
        int rc=uncompress2(b,&sz,z,&used);
        CHECK(rc!=0 && sz<=n && used<=packed);
        printf("error %u %d %lu %lu\n",mode,rc,sz,used);
        if (mode==3) z[0]^=0x80;
    }
    printf("zlib %lu %lu\n",n,packed);
    const size_t blocks[]={64,4096,16384,1048576};
    for (unsigned k=0;k<4;++k) {
        size_t bytes=blocks[k];
        for(int op=0;op<=6;++op) {
            size_t reps = op == 3 ? 65536 : MAX/bytes;
            if(op>=4 && bytes!=n) continue;
            memcpy(b,a,bytes);
            if(op==3)b[0]^=128;
            int sum=0;
            Len actual=0;
            long t=stamp();
            for (size_t i=0;i<reps;++i) {
                switch(op) {
                case 0: memcpy(b,a,bytes); break;
                case 1: memset(b,44,bytes); break;
                case 2: case 3: sum |= memcmp(b,a,bytes); break;
                case 4: sz=n; sum |= uncompress(b,&sz,z,packed); break;
                case 5: actual=crc32(actual,a,bytes); break;
                case 6: actual=adler32(actual,a,bytes); break;
                }
            }
            t=stamp()-t;
            if(op>=5) printf("chain %d %lu\n",op,actual);
            CHECK(t>0 && (op==3 ? sum!=0 : sum==0));
            if(op==1) {
                for (size_t i=0;i<bytes;++i) CHECK(b[i]==44);
            } else if(op!=3) CHECK(!memcmp(a,b,bytes));
            printf("TIME %d %zu %zu %ld\n",op,bytes,reps,t);
        }
    }
    puts("COMPLETE");
    return 0;
}
