#pragma once
#include <algorithm>
#include <cstddef>
namespace scarface::gxm {
constexpr size_t kScenePoolBytes=4u*1024u*1024u;
constexpr size_t kChunkIndices=3072; // triangle-aligned and within libvita2d linear index buffer
constexpr size_t kMaxIndices=3u*65535u;
inline bool FitsScene(size_t n,size_t stride){
 return n&&n%3==0&&n<=kMaxIndices&&stride&&n<=(kScenePoolBytes-4096)/stride;
}
inline size_t Chunk(size_t left){return std::min(left,kChunkIndices);}
template<class F> void Chunks(size_t n,F&& f){
 for(size_t at=0;at<n;){const size_t count=Chunk(n-at);f(at,count);at+=count;}
}
}
