#include "guest_map.h"
#include "gpu/index_bounds.h"
#include <cstdio>
#include <array>
#include <memory>
#include <vector>
#ifdef __vita__
#include <psp2/io/stat.h>
#endif
using scarface::vita::GuestMap;
static bool memory_test() {
    auto map=std::make_unique<GuestMap>();
    std::vector<uint8_t> a(12288),b(4096);
    if(!map->map(0x80000000,a.data(),8192)||!map->map(0xf0000000,a.data(),8192)||
       !map->map(0x80002000,b.data(),4096))return false;
    if(map->map(0x80001000,b.data(),4096)||map->span(0xffffffff,2))return false;
    uint32_t x=0x12345678,y=0;
    if(!map->write(0x80000ffe,&x,4)||!map->read(0xf0000ffe,&y,4)||x!=y)return false;
    if(!map->span(0x80000ffe,4)||map->span(0x80001ffe,4))return false;
    if(!map->write(0x80001ffe,&x,4)||!map->read(0x80001ffe,&y,4)||x!=y)return false;
    if(map->write(0x80002ffe,&x,4)||b[4094]||b[4095])return false;
    if(!map->map(0xfffff000,a.data()+8192,4096)||!map->write(0xfffffffc,&x,4))return false;
    if(!map->unmap(0x80000000,8192)||map->span(0x80000000,1)||!map->span(0xf0000000,1))return false;
    return true;
}
static bool index_test(){
    std::array<uint8_t,2051> data{};
    uint32_t rng=1;
    for(unsigned start=0;start<2;++start){
        auto* p=data.data()+start;
        for(unsigned i=0;i<1025;++i){rng=rng*1664525u+1013904223u;uint16_t v=uint16_t(rng>>8);std::memcpy(p+2*i,&v,2);}
        uint16_t lo=65535,hi=0;
        for(unsigned n=0;n<=1025;++n){
            if(n){uint16_t v;std::memcpy(&v,p+2*(n-1),2);lo=std::min(lo,v);hi=std::max(hi,v);}
            auto r=gpu::ScanIndex16(p,n);
            if(r.first!=lo||r.last!=hi)return false;
        }
    }
    return true;
}
int main(){
#ifdef __vita__
    sceIoMkdir("ux0:data/ScarfaceVita",0777);
    auto* out=std::fopen("ux0:data/ScarfaceVita/runtime-b002.log","w");
    if(!out)return 2;
#else
    auto* out=stdout;
#endif
    bool m=memory_test(),i=index_test();
    std::fprintf(out,"GUEST_MAP=%s\nINDEX_NEON=%s\n",m?"PASS":"FAIL",i?"PASS":"FAIL");
    std::fflush(out);
#ifdef __vita__
    std::fclose(out);
#endif
    return m&&i?0:1;
}
