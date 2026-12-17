#pragma once
#include "../../../port/vita/guest_map.h"
#include <cstdlib>
#include <cstdio>
namespace scarface::guest {
inline vita::GuestMap& Map(uint8_t* base) {return *reinterpret_cast<vita::GuestMap*>(base);}
[[noreturn]] inline void Fault(uint32_t va,size_t n) {
    std::fprintf(stderr,"guest memory fault: %08x + %zu\n",unsigned(va),n);
    std::abort();
}
inline uint8_t* Span(uint8_t* base,uint32_t va,size_t n) {
    auto* p=Map(base).span(va,n); if(!p)Fault(va,n);return p;
}
template<class T> inline T Load(uint8_t* base,uint32_t va) {
    T v{};if(!Map(base).read(va,&v,sizeof v))Fault(va,sizeof v);return v;
}
template<class T> inline void Store(uint8_t* base,uint32_t va,T v) {
    if(!Map(base).write(va,&v,sizeof v))Fault(va,sizeof v);
}
template<class T> struct Ref {
    uint8_t* base;uint32_t va;
    operator T() const {return Load<T>(base,va);}
    Ref& operator=(T v){Store<T>(base,va,v);return *this;}
    Ref& operator=(const Ref& v){return *this=T(v);}
};
inline void RepMovs(X86Context& c,uint8_t* base,uint32_t w) {
    if(w!=1&&w!=2&&w!=4)Fault(c.esi,w);
    const uint64_t len=uint64_t(c.ecx)*w;
    if(!c.df&&len&&len<=SIZE_MAX) {
        auto* s=Map(base).span(c.esi,size_t(len));auto* d=Map(base).span(c.edi,size_t(len));
        // Compare translated pointers, not guest VAs: physical aliases can overlap.
        if(s&&d&&(uintptr_t(d)<=uintptr_t(s)||uintptr_t(d)-uintptr_t(s)>=len)) {
            std::memmove(d,s,size_t(len));c.esi+=uint32_t(len);c.edi+=uint32_t(len);c.ecx=0;return;
        }
    }
    while(c.ecx) {
        uint32_t v=0;
        if(!Map(base).read(c.esi,&v,w))Fault(c.esi,w);
        if(!Map(base).write(c.edi,&v,w))Fault(c.edi,w);
        const uint32_t delta=c.df?0u-w:w;c.esi+=delta;c.edi+=delta;--c.ecx;
    }
}
inline void RepStos(X86Context& c,uint8_t* base,uint32_t w) {
    if(w!=1&&w!=2&&w!=4)Fault(c.edi,w);
    while(c.ecx) {
        if(!Map(base).write(c.edi,&c.eax,w))Fault(c.edi,w);
        c.edi+=c.df?0u-w:w;--c.ecx;
    }
}
}
