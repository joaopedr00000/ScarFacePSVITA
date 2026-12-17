#include "kernel/kernel.h"
#include "xbe/xbe.h"
#include <fstream>
#include <cstdio>
#ifdef __vita__
#include <psp2/io/stat.h>
#endif
namespace kernel {uint8_t* g_base=nullptr;}
namespace logx {void Write(Level,const char* fmt,...){va_list ap;va_start(ap,fmt);std::vfprintf(stderr,fmt,ap);va_end(ap);std::fputc('\n',stderr);}}
static bool run(){
    if(!mem::Init())return false;
    kernel::g_base=mem::Base();
    if(!mem::ReserveImage(0x10000,0x4d3600))return false;
    kernel::W32(0x10ffe,0x87654321);
    if(kernel::R32(0x10ffe)!=0x87654321)return false;
    uint32_t a=0,n=0x10000;
    if(mem::AllocateVirtual(a,n,mem::kMemReserve|mem::kMemCommit,4)||!mem::IsCommitted(a))return false;
    kernel::W32(a,123);
    uint32_t free_n=0;
    if(mem::FreeVirtual(a,free_n,mem::kMemRelease)||mem::IsCommitted(a))return false;
    n=0x10000;
    if(mem::AllocateVirtual(a,n,mem::kMemReserve|mem::kMemCommit,4)||kernel::R32(a)!=0)return false;
    auto c=mem::AllocContiguous(8192,0,0xffffffff,4096);
    if(!c)return false;
    auto alias=mem::kWriteCombineBase|mem::PhysicalFromVirtual(c);
    kernel::W32(c+4094,0xabcdef12);
    if(kernel::R32(alias+4094)!=0xabcdef12)return false;
    auto sys=mem::AllocSystem(128),stack=mem::AllocStack(0x10000);
    if(!sys||!stack||mem::IsCommitted(stack-0x20000))return false;
    kernel::W64(stack-8,0x0123456789abcdefull);
    if(kernel::R64(stack-8)!=0x0123456789abcdefull)return false;
    mem::FreeStack(stack);
    if(mem::IsCommitted(stack-8))return false;
    if(mem::Commit(0x70000000,4096))return false;
    return true;
}
int main(){
#ifdef __vita__
    sceIoMkdir("ux0:data/ScarfaceVita",0777);
    auto* f=std::fopen("ux0:data/ScarfaceVita/kernel-b005.log","w");
    if(!f)return 2;
#else
    auto* f=stdout;
#endif
    bool ok=run();
    std::fprintf(f,"KERNEL_MEMORY=%s [segmented=on][guest_backing=192MiB][GPU=off][DMR=unknown]\n",ok?"PASS":"FAIL");
    std::fflush(f);
#ifdef __vita__
    std::fclose(f);
#endif
    return ok?0:1;
}
