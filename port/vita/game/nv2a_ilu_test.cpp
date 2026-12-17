#include "nv2a_ilu.h"
#include "nv2a_combiner.h"
#include "gxm_chunks.h"
#include "../../../sdk/runtime/core/vita_profile.h"
#include <cmath>
#include <cstdio>
using scarface::nv2a::Ilu;
using scarface::nv2a::Vec;
static bool near(float a,float b){return std::abs(a-b)<=1e-5f*std::max(1.f,std::abs(b));}
int main(){
    unsigned failures=0;
    auto check=[&](bool ok,const char* name){if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",name);}};
    const Vec a{2.f,3.f,4.f,5.f};
    check(Ilu(1,a)==a,"MOV");
    check(Ilu(2,a)==Vec{.5f,.5f,.5f,.5f},"RCP");
    check(Ilu(3,Vec{0.f,0.f,0.f,0.f})[0]==0x1p64f,"RCC zero clamp");
    check(Ilu(3,Vec{-0.f,0.f,0.f,0.f})[0]==-0x1p64f,"RCC negative zero clamp");
    check(Ilu(3,Vec{0x1p100f,0.f,0.f,0.f})[0]==0x1p-64f,"RCC lower clamp");
    check(Ilu(4,Vec{-4.f,0.f,0.f,0.f})[0]==.5f,"RSQ abs");
    check(std::isinf(Ilu(4,Vec{})[0]),"RSQ zero");
    const Vec e=Ilu(5,Vec{2.5f,0.f,0.f,0.f});
    check(e[0]==4.f&&e[1]==.5f&&near(e[2],std::sqrt(32.f))&&e[3]==1.f,"EXP lanes");
    const Vec l=Ilu(6,Vec{-6.f,0.f,0.f,0.f});
    check(l[0]==2.f&&l[1]==1.5f&&near(l[2],std::log2(6.f))&&l[3]==1.f,"LOG lanes");
    const Vec zero=Ilu(6,Vec{});
    check(std::isinf(zero[0])&&zero[0]<0&&zero[1]==1.f&&std::isinf(zero[2])&&zero[3]==1.f,"LOG zero");
    const Vec lit=Ilu(7,Vec{.5f,.25f,0.f,2.f});
    check(lit[0]==1.f&&lit[1]==.5f&&near(lit[2],.0625f)&&lit[3]==1.f,"LIT non-scalar");
    check(Ilu(7,Vec{-1.f,1.f,0.f,8.f})==Vec{1.f,0.f,0.f,1.f},"LIT negative diffuse");
    scarface::nv2a::CombinerRegs regs{};
    regs[12]={.2f,.3f,.25f,.8f}; regs[4]={.5f,.6f,.75f,1.f};
    scarface::nv2a::CombinerStagePair(regs,0x04200000u,0x000000c0u,0x0c200000u,0x000000c0u,false);
    check(near(regs[12][2],.75f)&&near(regs[12][3],.25f),"combiner parallel RGB/alpha");
    regs={}; regs[4]={0,0,1,1}; regs[5]={0,0,.25f,1};
    scarface::nv2a::CombinerStagePair(regs,0x04200000u,0x000800c0u,0x05200420u,0x00004d00u,true);
    check(near(regs[12][3],1.f)&&near(regs[13][3],.25f),"combiner old mux selector");
    using namespace scarface::gxm;
    check(!FitsScene(0,20)&&!FitsScene(4,20)&&!FitsScene(kMaxIndices+3,20),"GXM invalid mesh sizes");
    check(FitsScene(3075,20)&&FitsScene(kMaxIndices,20)&&!FitsScene(kMaxIndices,32),"GXM bounded pool");
    size_t covered=0,calls=0;
    Chunks(kMaxIndices,[&](size_t at,size_t n){check(at==covered&&n%3==0&&n<=kChunkIndices,"GXM contiguous triangles");covered+=n;++calls;});
    check(covered==kMaxIndices&&calls==64,"GXM full mesh chunk coverage");
    scarface::profile::FrameWindow timing;
    check(timing.Stats().samples==0,"empty frame window");
    for(unsigned i=1;i<=120;++i)timing.Add(i);
    auto stats=timing.Stats();
    check(stats.samples==120&&stats.mean==60&&stats.p95==114&&stats.p99==119&&stats.max==120,"frame percentile nearest rank");
    timing.Add(1000);stats=timing.Stats();
    check(stats.samples==120&&stats.max==1000&&stats.p99==120,"frame window overwrite");
    check(scarface::profile::ValidStackFree(0,2048)&&scarface::profile::ValidStackFree(2048,2048)&&!scarface::profile::ValidStackFree(-1,2048)&&!scarface::profile::ValidStackFree(2049,2048),"stack sample range");
    scarface::profile::IoCounters io;io.Record(512,500,12,3);io.Record(4096,4096,80,4);
    check(io.reads==2&&io.bytes==4596&&io.small==1&&io.read_us==92&&io.lock_us==7,"io counter accounting");
    if(!failures)std::puts("NV2A ILU reference checks PASS");
    return failures?1:0;
}
