#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
namespace scarface::profile {
struct FrameStats {
 uint64_t mean=0,p95=0,p99=0,max=0;
 size_t samples=0;
};
class FrameWindow {
 std::array<uint64_t,120> values{};
 size_t used=0,next=0;
public:
 void Add(uint64_t dt){values[next]=dt;next=(next+1)%values.size();used=std::min(used+1,values.size());}
 FrameStats Stats()const{
  if(!used)return {};
  auto copy=values;std::sort(copy.begin(),copy.begin()+used);
  uint64_t sum=0;for(size_t i=0;i<used;++i)sum+=copy[i];
  return {sum/used,copy[(used*95+99)/100-1],copy[(used*99+99)/100-1],copy[used-1],used};
 }
};
inline bool ValidStackFree(int64_t free,int64_t capacity){return capacity>0&&free>=0&&free<=capacity;}
struct IoCounters {
 std::atomic<uint64_t> reads{0},bytes{0},small{0},read_us{0},lock_us{0};
 void Record(uint32_t requested,uint32_t transferred,uint64_t elapsed,uint64_t waiting){
  reads.fetch_add(1,std::memory_order_relaxed);bytes.fetch_add(transferred,std::memory_order_relaxed);
  if(requested<4096)small.fetch_add(1,std::memory_order_relaxed);
  read_us.fetch_add(elapsed,std::memory_order_relaxed);lock_us.fetch_add(waiting,std::memory_order_relaxed);
 }
};
inline IoCounters io;
}
