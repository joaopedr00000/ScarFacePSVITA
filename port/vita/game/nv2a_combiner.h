#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace scarface::nv2a {
using CombinerVec=std::array<float,4>;
using CombinerRegs=std::array<CombinerVec,16>;
 inline float InputMap(float x,unsigned m){switch(m){case 0:return std::max(x,0.f);case 0x20:return 1-std::clamp(x,0.f,1.f);case 0x40:return 2*std::max(x,0.f)-1;case 0x60:return 1-2*std::max(x,0.f);case 0x80:return std::max(x,0.f)-.5f;case 0xa0:return .5f-std::max(x,0.f);case 0xc0:return x;default:return -x;}}
 inline float OutputMap(float x,unsigned m){switch(m){case 8:x-=.5f;break;case 16:x*=2;break;case 24:x=(x-.5f)*2;break;case 32:x*=4;break;case 48:x*=.5f;break;}return std::clamp(x,-1.f,1.f);}

inline void CombinerStagePair(CombinerRegs& r,uint32_t rgb_in,uint32_t rgb_out,uint32_t a_in,uint32_t a_out,bool mux_msb){
 const CombinerRegs before=r;
 auto in=[&](unsigned token,int j,bool alpha){const int c=alpha?((token&16)?3:2):((token&16)?3:j);return InputMap(before[token&15][c],token&0xe0);};
  auto stage=[&](uint32_t inputs,uint32_t output,bool alpha){unsigned fl=output>>12;CombinerVec ab{},cd{},sum{};int a=alpha?3:0,b=alpha?4:3;for(int j=a;j<b;++j){ab[j]=in(inputs>>24,j,alpha)*in(inputs>>16,j,alpha);cd[j]=in(inputs>>8,j,alpha)*in(inputs,j,alpha);}if(!alpha){if(fl&2)ab.fill(ab[0]+ab[1]+ab[2]);if(fl&1)cd.fill(cd[0]+cd[1]+cd[2]);}bool choose=mux_msb?before[12][3]>=.5f:(unsigned(std::round(std::clamp(before[12][3],0.f,1.f)*255))&1);for(int j=a;j<b;++j){sum[j]=OutputMap((fl&4)?(choose?cd[j]:ab[j]):ab[j]+cd[j],fl&0x38);ab[j]=OutputMap(ab[j],fl&0x38);cd[j]=OutputMap(cd[j],fl&0x38);}auto put=[&](unsigned dest,const CombinerVec& v,bool blue){if(dest!=4&&dest!=5&&(dest<8||dest>13))return;for(int j=a;j<b;++j)r[dest][j]=v[j];if(!alpha&&blue)r[dest][3]=v[2];};put((output>>4)&15,ab,fl&0x80);put(output&15,cd,fl&0x40);put((output>>8)&15,sum,false);};
 stage(rgb_in,rgb_out,false);stage(a_in,a_out,true);
}
}
