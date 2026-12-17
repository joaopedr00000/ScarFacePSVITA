#include "nv2a_ilu.h"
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
    if(!failures)std::puts("NV2A ILU reference checks PASS");
    return failures?1:0;
}
