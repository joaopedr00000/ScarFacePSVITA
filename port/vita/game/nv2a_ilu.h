#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <limits>

namespace scarface::nv2a {
using Vec = std::array<float,4>;
inline float MagnitudeClamp(float v) {
    return std::copysign(std::clamp(std::abs(v), 0x1p-64f, 0x1p64f), v);
}
// Mirrors the original runtime's GPU shader generator, including non-scalar EXP/LOG/LIT outputs.
inline Vec Ilu(unsigned op, const Vec& c) {
    const float x=c[0], inf=std::numeric_limits<float>::infinity();
    float v=0;
    switch(op) {
        case 1: return c;
        case 2: v=1.f/x; break;
        case 3: v=MagnitudeClamp(1.f/x); break;
        case 4: v=x==0.f?inf:1.f/std::sqrt(std::abs(x)); break;
        case 5: { const float whole=std::floor(x); return {std::exp2(whole),x-whole,std::exp2(x),1.f}; }
        case 6: {
            if(x==0.f) return {-inf,1.f,-inf,1.f};
            const float a=std::abs(x), l=std::log2(a), e=std::floor(l);
            return {e,a/std::exp2(e),l,1.f};
        }
        case 7: {
            constexpr float cap=127.99609375f;
            const float diffuse=std::max(x,0.f), y=std::max(c[1],0.f), exponent=std::clamp(c[3],-cap,cap);
            const float spec=diffuse>0.f?std::exp2(exponent*std::log2(y)):0.f;
            return {1.f,diffuse,spec,1.f};
        }
        default: return {};
    }
    return {v,v,v,v};
}
}
