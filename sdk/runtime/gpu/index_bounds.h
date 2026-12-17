#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif
namespace gpu {
struct IndexBounds { uint32_t first, last; };
// Input may be byte-aligned. Only read complete groups; no speculative tail loads.
inline IndexBounds ScanIndex16(const uint8_t* bytes, uint32_t count) {
    uint16_t lo=65535, hi=0;
    uint32_t i=0;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    if(count>=32) {
        uint16x8_t mn=vdupq_n_u16(65535), mx=vdupq_n_u16(0);
        for(;count-i>=8;i+=8) {
            const uint16x8_t v=vreinterpretq_u16_u8(vld1q_u8(bytes+size_t(i)*2));
            mn=vminq_u16(mn,v); mx=vmaxq_u16(mx,v);
        }
        uint16x4_t a=vmin_u16(vget_low_u16(mn),vget_high_u16(mn));
        uint16x4_t b=vmax_u16(vget_low_u16(mx),vget_high_u16(mx));
        a=vpmin_u16(a,a); a=vpmin_u16(a,a);
        b=vpmax_u16(b,b); b=vpmax_u16(b,b);
        lo=vget_lane_u16(a,0); hi=vget_lane_u16(b,0);
    }
#endif
    for(;i<count;++i) {
        uint16_t v; std::memcpy(&v,bytes+size_t(i)*2,2);
        if(v<lo)lo=v;
        if(v>hi)hi=v;
    }
    return {lo,hi};
}
}
