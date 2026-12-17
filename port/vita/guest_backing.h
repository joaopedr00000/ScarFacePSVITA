#pragma once
#include "guest_map.h"
#include "kernel/memory.h"
#include <cstdlib>
#include <cstring>
#ifdef __vita__
#include <psp2/kernel/sysmem.h>
#endif
namespace scarface::vita {
#ifdef SCARFACE_B020
constexpr uint32_t kUserBytes=76u<<20, kSystemBytes=8u<<20, kStackBytes=12u<<20;
#else
constexpr uint32_t kUserBytes=96u<<20, kSystemBytes=16u<<20, kStackBytes=16u<<20;
#endif
constexpr uint32_t kGuestBackingBytes=mem::kPhysicalSize+kUserBytes+kSystemBytes+kStackBytes;
struct Arena {
    uint32_t va,size; uint8_t* ptr=nullptr;
#ifdef __vita__
    SceUID uid=-1;
#endif
    bool init(){
#ifdef __vita__
        uid=sceKernelAllocMemBlock("ScarfaceGuest",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,size,nullptr);
        if(uid<0)return false;
        void* p=nullptr;
        if(sceKernelGetMemBlockBase(uid,&p)<0||!p){sceKernelFreeMemBlock(uid);uid=-1;return false;}
        ptr=static_cast<uint8_t*>(p);
#else
        ptr=static_cast<uint8_t*>(std::calloc(1,size));
#endif
        return ptr!=nullptr;
    }
    ~Arena(){
#ifdef __vita__
        if(uid>=0)sceKernelFreeMemBlock(uid);
#else
        std::free(ptr);
#endif
    }
    uint8_t* range(uint32_t start,uint64_t end)const{
        if(!ptr||start<va||end<=start||end>uint64_t(va)+size)return nullptr;
        return ptr+(start-va);
    }
};
class Backing {
    Arena a[4]={{mem::kContiguousBase,mem::kPhysicalSize},{mem::kUserLow,kUserBytes},
        {mem::kSystemBase,kSystemBytes},{mem::kStackBase,kStackBytes}};
    GuestMap map;
public:
    bool init(){
        for(auto& x:a)if(!x.init())return false;
        std::memset(a[0].ptr,0,a[0].size);
        return map.map(mem::kContiguousBase,a[0].ptr,a[0].size)&&
               map.map(mem::kWriteCombineBase,a[0].ptr,a[0].size);
    }
    uint8_t* base(){return map.abi_base();}
    bool commit(uint32_t first,uint64_t end,const std::vector<uint8_t>& committed){
        uint8_t* p=nullptr;
        for(auto& x:a)if((p=x.range(first,end)))break;
        if(!p)return false;
        // Preallocate leaf metadata before publishing any page. Backing never moves.
        if(!map.prepare(first,uint32_t(end-first)))return false;
        for(uint64_t va=first;va<end;va+=4096){
            if(committed[size_t(va>>12)])continue;
            auto* q=p+size_t(va-first);std::memset(q,0,4096);
            if(!map.map(uint32_t(va),q,4096))return false;
        }
        return true;
    }
    void decommit(uint32_t first,uint64_t end,const std::vector<uint8_t>& committed){
        for(uint64_t va=first;va<end;va+=4096)
            if(committed[size_t(va>>12)])map.unmap(uint32_t(va),4096);
    }
};
}
