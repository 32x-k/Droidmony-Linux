// Opaque, unscaled RGBA8/RGBX8 to the viewer's packed RGB8.
// Access the CPU-visible DMA-BUF in whole cache lines. A separate load
// for every 1-2 bytes can serialize the CPU on write-combined mappings.
#pragma once
#include <stdint.h>
#include <string.h>

#if defined(__x86_64__)
#include <smmintrin.h>

// CPU framebuffers are normal cacheable memory. Use unaligned loads
// there, reserving streaming loads for aligned write-combined DMA-BUFs.
#ifdef DM_RADV
__attribute__((target("sse4.1")))
#else
__attribute__((target("ssse3")))
#endif
static inline unsigned dm_pack_rgb(uint8_t *dst,const uint8_t *src,unsigned pixels)
{
    const __m128i order=_mm_setr_epi8(0,1,2,4,5,6,8,9,10,12,13,14,-1,-1,-1,-1);
    unsigned i=0;
    for (;pixels-i>=16;i+=16,src+=64,dst+=48) {
#ifdef DM_RADV
        // MOVNTDQA requires 16-byte alignment. The intrinsic's argument
        // lacks const even though it only reads the mapping.
        __m128i a=_mm_stream_load_si128((__m128i *)(src));
        __m128i b=_mm_stream_load_si128((__m128i *)(src+16));
        __m128i c=_mm_stream_load_si128((__m128i *)(src+32));
        __m128i d=_mm_stream_load_si128((__m128i *)(src+48));
#else
        __m128i a=_mm_loadu_si128((const __m128i *)src);
        __m128i b=_mm_loadu_si128((const __m128i *)(src+16));
        __m128i c=_mm_loadu_si128((const __m128i *)(src+32));
        __m128i d=_mm_loadu_si128((const __m128i *)(src+48));
#endif
        a=_mm_shuffle_epi8(a,order);
        b=_mm_shuffle_epi8(b,order);
        c=_mm_shuffle_epi8(c,order);
        d=_mm_shuffle_epi8(d,order);
        _mm_storeu_si128((__m128i *)dst,_mm_or_si128(a,_mm_slli_si128(b,12)));
        _mm_storeu_si128((__m128i *)(dst+16),_mm_or_si128(_mm_srli_si128(b,4),_mm_slli_si128(c,8)));
        _mm_storeu_si128((__m128i *)(dst+32),_mm_or_si128(_mm_srli_si128(c,8),_mm_slli_si128(d,4)));
    }
    return i;
}
#endif

static inline void dm_rgb_row(uint8_t *dst,const uint8_t *src,unsigned pixels)
{
#ifdef __x86_64__
#ifdef DM_RADV
    if (!((uintptr_t)src&3) && pixels>=16 && __builtin_cpu_supports("sse4.1")) {
        // Alignment may be offset by a crop, even with a page-aligned BO.
        while (((uintptr_t)src&63) && pixels) {
            memcpy(dst,src,3);
            dst+=3; src+=4; pixels--;
        }
#else
    if (pixels>=16 && __builtin_cpu_supports("ssse3")) {
#endif
        unsigned n=dm_pack_rgb(dst,src,pixels);
        dst+=3*n; src+=4*n; pixels-=n;
    }
#endif
    for (unsigned i=0;i<pixels;i++) memcpy(dst+i*3,src+i*4,3);
}
