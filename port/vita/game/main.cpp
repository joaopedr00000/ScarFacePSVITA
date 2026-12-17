#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/crypto.h"
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>
#include <string>
#include <cstdlib>
extern "C" {unsigned int _newlib_heap_size_user=80u*1024u*1024u;}
static constexpr const char* root="ux0:data/ScarfaceVita";
static constexpr const char* game="ux0:data/ScarfaceVita/game";
namespace gpu {uint64_t HeadlessFrames();}
int main(){
    sceIoMkdir(root,0777);sceIoMkdir("ux0:data/ScarfaceVita/logs",0777);sceIoMkdir("ux0:data/ScarfaceVita/hdd",0777);
    logx::Init("ux0:data/ScarfaceVita/logs","boot-b006");
    LOGR("[boot][renderer=off][segmented=on][fps_target=30][GPU=off][DMR=unknown] Real Scarface XBE boot candidate; no 3D renderer");
    logx::Flush();
    std::ifstream f(std::string(game)+"/default.xbe",std::ios::binary);
    if(!f){LOGE("[boot][file_io=on] Missing %s/default.xbe",game);logx::Flush();return 2;}
    f.seekg(0,std::ios::end);const auto length=f.tellg();f.seekg(0);
    if(length<=0||length>16*1024*1024){LOGE("[boot] invalid XBE size");logx::Flush();return 3;}
    std::vector<uint8_t> xbe(size_t(length),0);
    if(!f.read(reinterpret_cast<char*>(xbe.data()),xbe.size())){LOGE("[boot] XBE read failed");logx::Flush();return 4;}
    f.close();
    input::Init();
    if(app::kGame.init)app::kGame.init();
    if(!kernel::Boot(std::move(xbe),"default.xbe",game,std::string(root)+"/hdd")){LOGE("[boot] original kernel Boot returned false");logx::Flush();return 5;}
    LOGR("[boot][entry_thread=scheduled][renderer=off] kernel Boot returned true; does not prove guest reached entry");
    logx::Flush();
    for(unsigned i=0;i<120;i++){
        sceKernelDelayThread(1000000);
        if(i%5==0){kernel::DumpThreads();logx::Flush();}
    }
    LOGR("[boot][renderer=off] boot observation deadline reached");logx::Flush();
    sceKernelExitProcess(0);return 0;
}
