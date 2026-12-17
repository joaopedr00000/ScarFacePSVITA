#include "cpu/x86_context.h"
#include "cpu/guest_access.h"
#include "../../../port/vita/guest_map.h"
#include <cstdio>
#include <cstdlib>
namespace scarface::guest {
static vita::GuestMap& Map(uint8_t* base) {return *static_cast<vita::GuestMap*>(GetView(base).owner);}
[[noreturn]] void Fault(uint32_t va,size_t n){
    std::fprintf(stderr,"guest memory fault: %08x + %zu\n",unsigned(va),n);std::abort();
}
uint8_t* SlowSpan(uint8_t* base,uint32_t va,size_t n){return Map(base).span(va,n);}
bool SlowRead(uint8_t* base,uint32_t va,void* dst,size_t n){return Map(base).read(va,dst,n);}
bool SlowWrite(uint8_t* base,uint32_t va,const void* src,size_t n){return Map(base).write(va,src,n);}
}
