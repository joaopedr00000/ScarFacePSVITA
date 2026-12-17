#include "core/input.h"
#include <psp2/ctrl.h>
namespace input {
void Init(){sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);}
static uint8_t pressure(uint32_t b,uint32_t flag){return b&flag?255:0;}
static int16_t axis(uint8_t v){return int16_t((int(v)-128)*256);}
Pad Poll(int port){
    Pad p{};if(port)return p; SceCtrlData d{};
    if(sceCtrlPeekBufferPositive(0,&d,1)<=0)return p;
    p.connected=true;const auto b=d.buttons;
    p.buttons=((b&SCE_CTRL_UP)?1:0)|((b&SCE_CTRL_DOWN)?2:0)|((b&SCE_CTRL_LEFT)?4:0)|((b&SCE_CTRL_RIGHT)?8:0)|((b&SCE_CTRL_START)?16:0)|((b&SCE_CTRL_SELECT)?32:0);
    p.analog[0]=pressure(b,SCE_CTRL_CROSS);p.analog[1]=pressure(b,SCE_CTRL_CIRCLE);
    p.analog[2]=pressure(b,SCE_CTRL_SQUARE);p.analog[3]=pressure(b,SCE_CTRL_TRIANGLE);
    p.analog[6]=pressure(b,SCE_CTRL_LTRIGGER);p.analog[7]=pressure(b,SCE_CTRL_RTRIGGER);
    p.lx=axis(d.lx);p.ly=int16_t(-int32_t(axis(d.ly))-1);p.rx=axis(d.rx);p.ry=int16_t(-int32_t(axis(d.ry))-1);
    return p;
}
uint16_t HeldOnAnyController(){auto p=Poll(0);return (p.analog[0]?0x1000:0)|(p.analog[1]?0x2000:0)|(p.analog[2]?0x4000:0)|(p.analog[3]?0x8000:0);}
void Rumble(int,uint16_t,uint16_t){}
}
