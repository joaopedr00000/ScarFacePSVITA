#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace scarface {
struct Bounds {
 int l,t,r,b;
 template<class V,class I> bool measure(const V& v,const I& indices){
    l=t=8193;r=b=-8193;
    for(auto i:indices){
        if(i>=v.size())return false;
        const auto& p=v[i];
        l=std::min(l,int(std::floor(p.x)));t=std::min(t,int(std::floor(p.y)));
        r=std::max(r,int(std::ceil(p.x)));b=std::max(b,int(std::ceil(p.y)));
    }
    return l<r&&t<b;
 }
 // Two triangles must share a diagonal, not an outer edge.
 template<class V,class I> bool rectangle(const V& v,const I& indices) const{
    if(indices.size()!=6)return false;
    unsigned masks[2]={};
    for(unsigned k=0;k<6;k++){
        const auto& p=v[indices[k]];
        if((p.x!=l&&p.x!=r)||(p.y!=t&&p.y!=b))return false;
        unsigned bit=1u<<((p.x==r)+2*(p.y==b));
        if(masks[k/3]&bit)return false;
        masks[k/3]|=bit;
    }
    unsigned shared=masks[0]&masks[1];
    return shared==6||shared==9;
 }
 void clip(int width,int height,int pad){
    l=std::max(0,l-pad);t=std::max(0,t-pad);
    r=std::min(width,r+pad);b=std::min(height,b+pad);
 }
};
}
