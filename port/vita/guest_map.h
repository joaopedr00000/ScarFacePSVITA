#pragma once
#include <cstdint>
#include <cstddef>
#include <memory>
#include <new>
#include <cstring>
#include <algorithm>
#include <vector>
#include "../../sdk/runtime/cpu/guest_abi_view.h"
namespace scarface::vita {
// 4GB logical addresses without reserving 4GB of host VA.
// Writers are serialized by the allocator; page pointers are published atomically.
// Callers must keep allocations alive while accessing them; backing remains stable.
// Two levels: 4 KiB root on ARM32; one 4 KiB leaf per populated 4 MiB guest window.
class GuestMap {
    static constexpr uint32_t page=4096, slots=1024;
    struct Leaf { uint8_t* p[slots]{}; };
    std::unique_ptr<Leaf> root[slots];
    guest::View view;
    static bool range(uint32_t va,uint32_t bytes) {
        return bytes && !(va&(page-1)) && !(bytes&(page-1)) &&
            uint64_t(va)+bytes<=0x100000000ull;
    }
    uint8_t* at(uint32_t va) const {
        auto* leaf=__atomic_load_n(&view.leaves[va>>22],__ATOMIC_ACQUIRE);
        return leaf?__atomic_load_n(&leaf[(va>>12)&1023],__ATOMIC_ACQUIRE):nullptr;
    }
public:
    GuestMap(){view.owner=this;}
    GuestMap(const GuestMap&)=delete;
    GuestMap& operator=(const GuestMap&)=delete;
    uint8_t* abi_base(){return reinterpret_cast<uint8_t*>(&view);}
    bool prepare(uint32_t va,uint32_t bytes){
        if(!range(va,bytes))return false;
        const uint32_t last=uint32_t(uint64_t(va)+bytes-1)>>22;
        for(uint32_t i=va>>22;i<=last;++i){
            auto& leaf=root[i];
            if(!leaf){leaf.reset(new(std::nothrow) Leaf);if(!leaf)return false;__atomic_store_n(&view.leaves[i],&leaf->p[0],__ATOMIC_RELEASE);}
        }
        return true;
    }
    bool map(uint32_t va,uint8_t* data,uint32_t bytes) {
        if(!data||!prepare(va,bytes))return false;
        for(uint64_t off=0;off<bytes;off+=page) {
            const auto a=uint32_t(uint64_t(va)+off);
            if(at(a))return false;

        }
        for(uint64_t off=0;off<bytes;off+=page) {
            const auto a=uint32_t(uint64_t(va)+off);
            __atomic_store_n(&root[a>>22]->p[(a>>12)&1023],data+size_t(off),__ATOMIC_RELEASE);
        }
        return true;
    }
    bool unmap(uint32_t va,uint32_t bytes) {
        if(!range(va,bytes))return false;
        for(uint64_t off=0;off<bytes;off+=page)if(!at(uint32_t(uint64_t(va)+off)))return false;
        for(uint64_t off=0;off<bytes;off+=page) {
            auto a=uint32_t(uint64_t(va)+off);
            __atomic_store_n(&root[a>>22]->p[(a>>12)&1023],static_cast<uint8_t*>(nullptr),__ATOMIC_RELEASE);
        }
        return true;
    }
    uint8_t* span(uint32_t va,size_t n) const {
        if(!n||n-1>UINT32_MAX-va)return nullptr;
        auto* p=at(va);
        if(!p)return nullptr;
        const uint32_t offset=va&(page-1);
        if(n<=page-offset)return p+offset;
        const uint32_t last=uint32_t(uint64_t(va)+n-1)&~(page-1);
        uint64_t first=va&~(page-1);
        for(uint64_t a=first+page;a<=last;a+=page) {
            auto* q=at(uint32_t(a));
            auto delta=uintptr_t(a-first);
            if(!q||delta>UINTPTR_MAX-reinterpret_cast<uintptr_t>(p)||
               reinterpret_cast<uintptr_t>(q)!=reinterpret_cast<uintptr_t>(p)+delta)return nullptr;
        }
        return p+offset;
    }
    // Explicit cross-page copy for noncontiguous host backing. Validate all pages first.
    bool read(uint32_t va,void* dst,size_t n)const {return transfer(va,dst,n,false);}
    bool write(uint32_t va,const void* src,size_t n)const {return transfer(va,const_cast<void*>(src),n,true);}
private:
    bool transfer(uint32_t va,void* data,size_t n,bool write)const {
        if(!n)return true;
        if(!data||n-1>UINT32_MAX-va)return false;
        if(auto* p=span(va,n)){if(write)std::memmove(p,data,n);else std::memmove(data,p,n);return true;}
        // Caller buffer must not alias guest storage on scattered copies.
        for(size_t off=0;off<n;) {
            uint32_t a=va+uint32_t(off);
            if(!at(a))return false;
            off+=std::min(n-off,size_t(page-(a&(page-1))));
        }
        for(size_t off=0;off<n;) {
            uint32_t a=va+uint32_t(off), in=a&(page-1);
            size_t len=std::min(n-off,size_t(page-in));
            auto* p=at(a)+in; auto* q=static_cast<uint8_t*>(data)+off;
            if(write)std::memcpy(p,q,len);else std::memcpy(q,p,len);
            off+=len;
        }
        return true;
    }
};
}
