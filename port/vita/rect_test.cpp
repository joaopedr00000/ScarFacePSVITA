#include "game/rect.h"
#include <array>
#include <cassert>
int main(){
    struct V{float x,y;};
    std::array<V,4> v{{{-1,0},{10,0},{10,8},{-1,8}}};
    std::array<unsigned,6> i{0,1,2,0,2,3};
    scarface::Bounds b;
    assert(b.measure(v,i)&&b.rectangle(v,i));
    b.clip(8,12,1);
    assert(b.l==0&&b.t==0&&b.r==8&&b.b==9);
    i={0,1,2,0,1,3};
    assert(b.measure(v,i)&&!b.rectangle(v,i));
    i[5]=4;
    assert(!b.measure(v,i));
}
