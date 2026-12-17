#pragma once
#include "gpu/state.h"
#include "gpu/vertex.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>
namespace scarface::capture {
// Private diagnostic stream: little-endian words, never package captures with the VPK.
inline void Draw(const gpu::State& s,const gpu::Assembled& a,uint64_t frame,uint64_t draw){
    if(!s.vs || s.vs->program.empty() || s.vs->program.size()>544 || s.vs->decl.size()>1024)return;
    static std::set<std::vector<uint32_t>> seen;
    if(seen.size()>=128)return;
    std::vector<uint32_t> key={uint32_t(a.regs),uint32_t(a.pretransformed),s.vs->program_type,uint32_t(s.vs->program.size()),uint32_t(s.vs->decl.size()),uint32_t(bool(s.ps))};
    // Include compile-time pipeline variants, not dynamic uniform values.
    key.push_back(s.rs[gpu::kRsPsTextureModes]);
    key.push_back(s.rs[gpu::kRsTwoSidedLighting]);
    key.push_back(s.simple[gpu::kMAlphaTestEnable/4]);
    key.push_back(s.simple[gpu::kMAlphaFunc/4]);
    for(unsigned i=0;i<4;++i){key.push_back(s.textures[i]!=0);key.push_back(s.tss[i][gpu::kTssAlphaKill]);}
    key.insert(key.end(),s.vs->program.begin(),s.vs->program.end());
    key.insert(key.end(),s.vs->decl.begin(),s.vs->decl.end());
    if(s.ps)key.insert(key.end(),s.ps->def,s.ps->def+60);
    if(seen.find(key)!=seen.end())return;
    char path[192];std::snprintf(path,sizeof path,"ux0:data/ScarfaceVita/logs/b029-shader-%03u.bin",unsigned(seen.size()));
    FILE* f=std::fopen(path,"wb");if(!f)return;
    bool ok=true;auto put=[&](const void* p,size_t n){if(n&&std::fwrite(p,1,n,f)!=n)ok=false;};
    const uint32_t h[]={0x53435631,1,uint32_t(frame),uint32_t(draw),s.vs_handle,s.ps?s.ps->handle:0,a.regs,uint32_t(a.pretransformed),s.vs->program_type,uint32_t(s.vs->program.size()),uint32_t(s.vs->decl.size()),uint32_t(bool(s.ps)),s.rt.header,s.zs.header,s.viewport.x,s.viewport.y,s.viewport.w,s.viewport.h,a.vertex_count,uint32_t(a.indices.size())};
    put(h,sizeof h);put(s.vs->program.data(),s.vs->program.size()*4);put(s.vs->decl.data(),s.vs->decl.size()*4);
    if(s.ps)put(s.ps->def,sizeof s.ps->def);
    put(s.vsc.data(),sizeof s.vsc);put(s.psc.data(),sizeof s.psc);put(s.simple.data(),sizeof s.simple);put(s.rs.data(),sizeof s.rs);put(s.tss.data(),sizeof s.tss);put(s.textures.data(),sizeof s.textures);put(s.palettes.data(),sizeof s.palettes);
    put(&s.viewport.min_z,4);put(&s.viewport.max_z,4);put(&s.zscale,4);
    const size_t n=std::min<size_t>(a.vertices.size(),size_t(__builtin_popcount(unsigned(a.regs)))*4*8);
    uint32_t n32=uint32_t(n);put(&n32,4);put(a.vertices.data(),n*4);
    if(std::fclose(f)!=0)ok=false;
    if(ok)seen.insert(std::move(key));else std::remove(path);
}
}
