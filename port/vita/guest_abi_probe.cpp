#include "cpu/x86_ops.h"
#include "guest_map.h"
#include <vector>
#include <cstdio>
#ifdef __vita__
#include <psp2/io/stat.h>
#endif
static bool run() {
    scarface::vita::GuestMap map;
    std::vector<uint8_t> a(8192),b(4096);
    if(!map.map(0x80000000,a.data(),4096)||!map.map(0xf0000000,a.data(),4096)||
       !map.map(0x80001000,b.data(),4096))return false;
    auto* base=map.abi_base();
    X86_MEM64(0x80000ffd)=0x1122334455667788ull;
    if(uint64_t(X86_MEM64(0x80000ffd))!=0x1122334455667788ull)return false;
    X86_MEM32(0x80000003)=0xfedcba98u;
    X86_MEM32(0x80000007)=X86_MEM32(0xf0000003);
    if(uint32_t(X86_MEM32(0xf0000007))!=0xfedcba98u)return false;
    X86Xmm x{};x.q[0]=0x0123456789abcdefull;x.q[1]=0xfedcba9876543210ull;
    X86_STORE_XMM(0x80000ff9,x);
    auto y=X86_LOAD_XMM(0x80000ff9);
    if(std::memcmp(&x,&y,16))return false;
    X86Context c{};
    a[0]=7;a[1]=1;a[2]=2;a[3]=3;a[4]=4;
    c.esi=0x80000000;c.edi=0xf0000001;c.ecx=4;
    x86_rep_movs(c,base,1);
    for(int i=0;i<5;i++)if(a[i]!=7)return false;
    c.edi=0x80000fff;c.ecx=2;c.eax=0xabcd;
    x86_rep_stos(c,base,2);
    if(a[4095]!=0xcd||b[0]!=0xab||b[1]!=0xcd||b[2]!=0xab)return false;
    c.df=1;c.esi=0x80000004;c.edi=0xf0000003;c.ecx=3;
    a[4]=9;x86_rep_movs(c,base,1);
    return a[1]==9&&a[2]==9&&a[3]==9&&c.ecx==0;
}
int main() {
#ifdef __vita__
    sceIoMkdir("ux0:data/ScarfaceVita",0777);
    auto* out=std::fopen("ux0:data/ScarfaceVita/guest-abi-b003.log","w");
    if(!out)return 2;
#else
    auto* out=stdout;
#endif
    bool ok=run();std::fprintf(out,"GUEST_ABI=%s\n",ok?"PASS":"FAIL");std::fflush(out);
#ifdef __vita__
    std::fclose(out);
#endif
    return ok?0:1;
}
