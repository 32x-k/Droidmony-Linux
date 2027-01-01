// One-shot guest zlib API. Streams and failed operations belong to the
// public zlib build, including error reporting and partial decompression.
#include <dlfcn.h>
#include <stdint.h>
#include <stddef.h>

typedef unsigned long Length;
typedef unsigned char Byte;
typedef int (*Unpack)(Byte *, Length *, const Byte *, Length *);

static int unpack(Byte *dst, Length *cap, const Byte *src, Length *len)
{
    if (dst && cap && src && len && *cap >= 4096 && *cap <= (16UL << 20) &&
        *len && *len <= (8UL << 20)) {
        register Byte *a0 asm("x0") = dst;
        register Length a1 asm("x1") = *cap;
        register const Byte *a2 asm("x2") = src;
        register Length a3 asm("x3") = *len;
        register uintptr_t nr asm("x8") = 0x444d0107;
        register uintptr_t done asm("x16") = 0;
        asm volatile("svc 0" : "+r"(a0), "+r"(a1), "+r"(a3), "+r"(done)
                     : "r"(a2), "r"(nr) : "memory", "cc");
        if (done == 1) {
            *cap = a1;
            *len = a3;
            return 0;
        }
    }
    static Unpack cached;
    Unpack fn = __atomic_load_n(&cached, __ATOMIC_ACQUIRE);
    if (!fn) {
        void *lib = dlopen("libdm_fallback.z.so", RTLD_NOW | RTLD_LOCAL);
        if (!lib) return -2;
        fn = (Unpack)dlsym(lib, "uncompress2");
        if (!fn) return -2;
        __atomic_store_n(&cached, fn, __ATOMIC_RELEASE);
    }
    return fn(dst, cap, src, len);
}

int uncompress2(Byte *dst, Length *cap, const Byte *src, Length *len)
{
    return unpack(dst, cap, src, len);
}

int uncompress(Byte *dst, Length *cap, const Byte *src, Length len)
{
    return unpack(dst, cap, src, &len);
}

// The pinned zlib exports the size_t variants in the fallback DSO. Keep them
// untouched for small inputs, non-anonymous mappings and unsupported hosts.
extern Length crc32_z(Length, const Byte *, size_t);
extern Length adler32_z(Length, const Byte *, size_t);

static inline int checksum(Length *seed, const Byte *buf, unsigned n, uintptr_t op)
{
    if (!buf || n < 4096 || n > 1048576 || *seed > UINT32_MAX) return 0;
    register Length value asm("x0") = *seed;
    register const Byte *bytes asm("x1") = buf;
    register Length length asm("x2") = n;
    register uintptr_t nr asm("x8") = op;
    register uintptr_t done asm("x16") = 0;
    asm volatile("svc 0" : "+r"(value), "+r"(done)
                 : "r"(bytes), "r"(length), "r"(nr) : "memory", "cc");
    if (done != 1) return 0;
    *seed = value;
    return 1;
}

Length crc32(Length seed, const Byte *buf, unsigned n)
{
    return checksum(&seed, buf, n, 0x444d0108) ? seed : crc32_z(seed, buf, n);
}

Length adler32(Length seed, const Byte *buf, unsigned n)
{
    return checksum(&seed, buf, n, 0x444d0109) ? seed : adler32_z(seed, buf, n);
}
