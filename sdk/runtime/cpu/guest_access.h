#pragma once
#include "guest_abi_view.h"
#include <cstring>
namespace scarface::guest {
inline View& GetView(uint8_t* base) { return *reinterpret_cast<View*>(base); }
[[noreturn]] void Fault(uint32_t va,size_t n);
uint8_t* SlowSpan(uint8_t* base,uint32_t va,size_t n);
bool SlowRead(uint8_t* base,uint32_t va,void* dst,size_t n);
bool SlowWrite(uint8_t* base,uint32_t va,const void* src,size_t n);
inline uint8_t* PageSpan(uint8_t* base,uint32_t va,size_t n) {
    const uint32_t offset=va&4095u;
    if(!n||n>4096u-offset)return nullptr;
    auto* leaf=__atomic_load_n(&GetView(base).leaves[va>>22],__ATOMIC_ACQUIRE);
    if(!leaf)return nullptr;
    auto* page=__atomic_load_n(&leaf[(va>>12)&1023],__ATOMIC_ACQUIRE);
    return page?page+offset:nullptr;
}
inline uint8_t* TrySpan(uint8_t* base,uint32_t va,size_t n) {
    if(auto* p=PageSpan(base,va,n))return p;
    return SlowSpan(base,va,n);
}
inline uint8_t* Span(uint8_t* base,uint32_t va,size_t n) {
    auto* p=TrySpan(base,va,n);if(!p)Fault(va,n);return p;
}
inline bool Read(uint8_t* base,uint32_t va,void* dst,size_t n) {
    if(auto* p=PageSpan(base,va,n)){std::memcpy(dst,p,n);return true;}
    return SlowRead(base,va,dst,n);
}
inline bool Write(uint8_t* base,uint32_t va,const void* src,size_t n) {
    if(auto* p=PageSpan(base,va,n)){std::memcpy(p,src,n);return true;}
    return SlowWrite(base,va,src,n);
}
template<class T> inline T Load(uint8_t* base,uint32_t va) {
    T v{};if(!Read(base,va,&v,sizeof v))Fault(va,sizeof v);return v;
}
template<class T> inline void Store(uint8_t* base,uint32_t va,T v) {
    if(!Write(base,va,&v,sizeof v))Fault(va,sizeof v);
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
    if(!c.df&&len&&len<=__SIZE_MAX__) {
        auto* s=TrySpan(base,c.esi,size_t(len));auto* d=TrySpan(base,c.edi,size_t(len));
        if(s&&d&&(uintptr_t(d)<=uintptr_t(s)||uintptr_t(d)-uintptr_t(s)>=len)) {
            std::memmove(d,s,size_t(len));c.esi+=uint32_t(len);c.edi+=uint32_t(len);c.ecx=0;return;
        }
    }
    while(c.ecx) {
        uint32_t v=0;
        if(!Read(base,c.esi,&v,w))Fault(c.esi,w);
        if(!Write(base,c.edi,&v,w))Fault(c.edi,w);
        const uint32_t delta=c.df?0u-w:w;c.esi+=delta;c.edi+=delta;--c.ecx;
    }
}
inline void RepStos(X86Context& c,uint8_t* base,uint32_t w) {
    if(w!=1&&w!=2&&w!=4)Fault(c.edi,w);
    if(!c.df&&w==1&&c.ecx) {
        if(auto* p=TrySpan(base,c.edi,c.ecx)){
            std::memset(p,uint8_t(c.eax),c.ecx);c.edi+=c.ecx;c.ecx=0;return;
        }
    }
    while(c.ecx) {
        if(!Write(base,c.edi,&c.eax,w))Fault(c.edi,w);
        c.edi+=c.df?0u-w:w;--c.ecx;
    }
}
}
