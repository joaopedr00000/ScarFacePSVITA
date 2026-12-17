#include "core/input.h"
#include "core/log.h"
#include "app/app.h"
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <mutex>
namespace input {
namespace {
std::mutex lock;
Pad current{};
uint32_t previous=0, pending=0;
uint64_t cross_at=0,start_at=0;
uint32_t reads=0, presses=0, delivered=0, errors=0;
uint8_t pressure(uint32_t b,uint32_t flag){return b&flag?255:0;}
int16_t axis(uint8_t v){return int16_t((int(v)-128)*256);}
Pad Map(const SceCtrlData& d){
    Pad p{};p.connected=true;const auto b=d.buttons;
    p.buttons=((b&SCE_CTRL_UP)?1:0)|((b&SCE_CTRL_DOWN)?2:0)|((b&SCE_CTRL_LEFT)?4:0)|((b&SCE_CTRL_RIGHT)?8:0)|((b&SCE_CTRL_START)?16:0)|((b&SCE_CTRL_SELECT)?32:0)|((b&SCE_CTRL_L3)?64:0)|((b&SCE_CTRL_R3)?128:0);
    p.analog[0]=pressure(b,SCE_CTRL_CROSS);p.analog[1]=pressure(b,SCE_CTRL_CIRCLE);
    p.analog[2]=pressure(b,SCE_CTRL_SQUARE);p.analog[3]=pressure(b,SCE_CTRL_TRIANGLE);
    p.analog[6]=pressure(b,SCE_CTRL_LTRIGGER);p.analog[7]=pressure(b,SCE_CTRL_RTRIGGER);
    p.lx=axis(d.lx);p.ly=int16_t(-int32_t(axis(d.ly))-1);p.rx=axis(d.rx);p.ry=int16_t(-int32_t(axis(d.ry))-1);
    return p;
}
}
void SampleVita(){
    std::lock_guard<std::mutex> guard(lock);
    SceCtrlData d{};int rc=sceCtrlPeekBufferPositive(0,&d,1);
    if(rc<=0){if(++errors<=3)LOGR("[input_native] read failed rc=%08X",unsigned(rc));return;}
    ++reads;uint32_t b=d.buttons;uint32_t edges=b&~previous;uint64_t now=sceKernelGetProcessTimeWide();
    if(edges&SCE_CTRL_CROSS){pending|=SCE_CTRL_CROSS;cross_at=now;++presses;}
    if(edges&SCE_CTRL_START){pending|=SCE_CTRL_START;start_at=now;++presses;}
    if((b^previous)&(SCE_CTRL_CROSS|SCE_CTRL_START))LOGR("[input_native] buttons=%08X cross=%u start=%u edges=%08X",b,unsigned(bool(b&SCE_CTRL_CROSS)),unsigned(bool(b&SCE_CTRL_START)),edges);
    previous=b;current=Map(d);
}
void Init(){int rc=sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);LOGR("[input_native] sampling_mode rc=%08X",unsigned(rc));SampleVita();}
Pad Poll(int port){if(port)return {};std::lock_guard<std::mutex> guard(lock);return current;}
Pad ConsumeVita(int port){
    if(port)return {};SampleVita();Pad p;
    {std::lock_guard<std::mutex> guard(lock);p=current;const uint64_t now=sceKernelGetProcessTimeWide();
    // Preserve real short presses when the guest's next poll is delayed. Never replay presses older than 1.5s.
    const uint32_t recent=((pending&SCE_CTRL_CROSS)&&now-cross_at<=1500000?SCE_CTRL_CROSS:0)|((pending&SCE_CTRL_START)&&now-start_at<=1500000?SCE_CTRL_START:0);
    if(recent&SCE_CTRL_CROSS)p.analog[0]=255;if(recent&SCE_CTRL_START)p.buttons|=16;
    if(recent){++delivered;LOGR("[input_native] consumed_edges=%08X",recent);}pending=0;}
    if(app::kGame.pad)app::kGame.pad(port,p);return p;
}
void ReportVita(){std::lock_guard<std::mutex> guard(lock);LOGR("[input_native] reads=%u press_edges=%u consumed=%u errors=%u current=%08X",reads,presses,delivered,errors,previous);}
uint16_t HeldOnAnyController(){auto p=Poll(0);return (p.analog[0]?0x1000:0)|(p.analog[1]?0x2000:0)|(p.analog[2]?0x4000:0)|(p.analog[3]?0x8000:0);}
void Rumble(int,uint16_t,uint16_t){}
}
