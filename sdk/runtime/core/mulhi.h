#pragma once
#include <cstdint>
namespace wide_math {
inline uint64_t MulHigh(uint64_t a,uint64_t b) {
    const uint64_t a0=uint32_t(a),a1=a>>32,b0=uint32_t(b),b1=b>>32;
    const uint64_t p0=a0*b0,p1=a1*b0,p2=a0*b1;
    const uint64_t carry=(p0>>32)+uint32_t(p1)+uint32_t(p2);
    return a1*b1+(p1>>32)+(p2>>32)+(carry>>32);
}
}
