#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/crypto.h"
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/appmgr.h>
#include <psp2/sysmodule.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>
#include <string>
#include <cstdlib>
extern "C" {unsigned int _newlib_heap_size_user=48u*1024u*1024u;}
static constexpr const char* root="ux0:data/ScarfaceVita";
static constexpr const char* game="ux0:data/ScarfaceVita/game";
namespace gpu {uint64_t HeadlessFrames();}
static void MemorySnapshot(const char* stage){
    SceKernelFreeMemorySizeInfo m{};m.size=sizeof m;
    int rc=sceKernelGetFreeMemorySize(&m);
    LOGR("[memory][stage=%s] rc=%08X user=%u cdram=%u phycont=%u",stage,unsigned(rc),unsigned(m.size_user),unsigned(m.size_cdram),unsigned(m.size_phycont));
}
extern "C" int sceAppMgrGrowMemory(SceSize size,int killMiniApps);
static void RequestDmr(){
    SceKernelFreeMemorySizeInfo before{},after{};before.size=sizeof before;after.size=sizeof after;
    const int qb=sceKernelGetFreeMemorySize(&before);
    const int rc=sceAppMgrGrowMemory(16u<<20,0);
    const int qa=sceKernelGetFreeMemorySize(&after);
    const int delta=(qb>=0&&qa>=0)?int(after.size_user)-int(before.size_user):0;
    LOGR("[DMR] request=16MiB killMiniApps=0 rc=%08X before=%u after=%u gain=%d query_before=%08X query_after=%08X",unsigned(rc),unsigned(before.size_user),unsigned(after.size_user),delta,unsigned(qb),unsigned(qa));
    if(rc>=0&&delta>0)LOGR("[DMR] additional MAIN memory observed; exact total budget not measured");
    else LOGR("[DMR] growth not confirmed; continue with existing expanded memory budget");
}
namespace fibers {bool RunSelfTest();}
static bool CheckGameFiles(){
 struct Required {const char* name;uint64_t size;};static const Required files[]={
    {"cement.rcf", 502140416ull},
    {"char_snd1.rcf", 212494023ull},
    {"char_snd2.rcf", 216631196ull},
    {"char_snd3.rcf", 217794034ull},
    {"char_snd4.rcf", 221084957ull},
    {"default.xbe", 4718592ull},
    {"img/dspimage.bin", 23528ull},
    {"movies.rcf", 331972712ull},
    {"saveimage.xbx", 4096ull},
    {"sound1.rcf", 51776416ull},
    {"sound10.rcf", 51430112ull},
    {"sound11.rcf", 50024619ull},
    {"sound12.rcf", 48927384ull},
    {"sound13.rcf", 51442416ull},
    {"sound14.rcf", 51475000ull},
    {"sound15.rcf", 51534132ull},
    {"sound16.rcf", 50968624ull},
    {"sound17.rcf", 53995196ull},
    {"sound18.rcf", 53789544ull},
    {"sound19.rcf", 47314176ull},
    {"sound2.rcf", 49885696ull},
    {"sound20.rcf", 48185176ull},
    {"sound21.rcf", 53665855ull},
    {"sound22.rcf", 54173512ull},
    {"sound23.rcf", 53232592ull},
    {"sound24.rcf", 49212888ull},
    {"sound25.rcf", 48905192ull},
    {"sound26.rcf", 58515480ull},
    {"sound27.rcf", 51237040ull},
    {"sound28.rcf", 58346776ull},
    {"sound29.rcf", 51613104ull},
    {"sound3.rcf", 45878680ull},
    {"sound30.rcf", 49874784ull},
    {"sound31.rcf", 51712983ull},
    {"sound32.rcf", 58237088ull},
    {"sound4.rcf", 52938720ull},
    {"sound5.rcf", 53503424ull},
    {"sound6.rcf", 51685376ull},
    {"sound7.rcf", 45544787ull},
    {"sound8.rcf", 52852893ull},
    {"sound9.rcf", 50723995ull},
    {"titleimage.xbx", 10240ull},
 };unsigned ok=0;uint64_t bytes=0;for(const auto& e:files){std::string path=std::string(game)+"/"+e.name;SceIoStat st{};int rc=sceIoGetstat(path.c_str(),&st);if(rc<0||uint64_t(st.st_size)!=e.size){LOGE("[game_data] missing or size mismatch %s rc=%08X",e.name,unsigned(rc));continue;}SceUID fd=sceIoOpen(path.c_str(),SCE_O_RDONLY,0);if(fd<0){LOGE("[game_data] open failed %s",e.name);continue;}unsigned char first=0,last=0;bool read=sceIoRead(fd,&first,1)==1&&sceIoLseek(fd,e.size-1,SCE_SEEK_SET)>=0&&sceIoRead(fd,&last,1)==1;sceIoClose(fd);if(!read){LOGE("[game_data] endpoint read failed %s",e.name);continue;}++ok;bytes+=e.size;}
 LOGR("[game_data] files=%u/%u bytes=%llu size_and_endpoint_read_only=1 streamed_on_demand=1",ok,unsigned(sizeof files/sizeof files[0]),(unsigned long long)bytes);return ok==sizeof files/sizeof files[0];
}
// Low-level startup diagnostics, independent of the C++ logger.
static void BootTrace(const char* stage){
    sceIoMkdir("ux0:data/ScarfaceVita",0777);
    sceIoMkdir("ux0:data/ScarfaceVita/logs",0777);
    SceUID fd=sceIoOpen("ux0:data/ScarfaceVita/logs/boot-b031-stages.txt",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0777);
    if(fd>=0){size_t n=0;while(stage[n])++n;sceIoWrite(fd,stage,n);sceIoWrite(fd,"\n",1);sceIoClose(fd);}
}
__attribute__((constructor(101))) static void EarlyBootTrace(){BootTrace("B031: early constructor");}
int main(){
    BootTrace("B031: main entry");
    sceIoMkdir(root,0777);sceIoMkdir("ux0:data/ScarfaceVita/logs",0777);sceIoMkdir("ux0:data/ScarfaceVita/hdd",0777);
    BootTrace("before logger");
    logx::Init("ux0:data/ScarfaceVita/logs","boot-b031");
    BootTrace("logger initialized");
    LOGR("[boot][renderer=hybrid_gxm][segmented=on][fps_target=30][GPU=conditional][DMR=unknown] Real Scarface XBE boot candidate; partitions 6,7,61 O1; multicore rows; full disc preflight; role-aware native stacks; expanded RAM + optional DMR; 160 MiB guest arenas; native GXM raster for compatible passes; CPU fallback; native controller sampling + short press buffering; skip publisher logo playlist via original completion");
    BootTrace("DMR disabled; memory query");
    MemorySnapshot("before_preflight");
    BootTrace("before game file preflight");
    if(!CheckGameFiles()){logx::Flush();return 9;}
    logx::Flush();
    BootTrace("preflight passed; opening XBE");
    std::ifstream f(std::string(game)+"/default.xbe",std::ios::binary);
    if(!f){LOGE("[boot][file_io=on] Missing %s/default.xbe",game);logx::Flush();return 2;}
    f.seekg(0,std::ios::end);const auto length=f.tellg();f.seekg(0);
    if(length<=0||length>16*1024*1024){LOGE("[boot] invalid XBE size");logx::Flush();return 3;}
    std::vector<uint8_t> xbe(size_t(length),0);
    if(!f.read(reinterpret_cast<char*>(xbe.data()),xbe.size())){LOGE("[boot] XBE read failed");logx::Flush();return 4;}
    f.close();
    BootTrace("XBE read; computing hash");
    alignas(8) uint8_t sha[116]{}, digest[20]{};
    crypto::ShaInit(sha);crypto::ShaUpdate(sha,xbe.data(),xbe.size());crypto::ShaFinal(sha,digest);
    char hex[41]{};for(unsigned i=0;i<20;i++)std::snprintf(hex+i*2,3,"%02x",unsigned(digest[i]));
    LOGR("[boot] XBE SHA1 %s",hex);
    if(std::strcmp(hex,SCARFACE_XBE_SHA1)){LOGE("[boot] XBE differs from the private recompiled image");logx::Flush();return 6;}
    SceKernelFreeMemorySizeInfo freeinfo{};freeinfo.size=sizeof freeinfo;
    int rc=sceKernelGetFreeMemorySize(&freeinfo);
    LOGR("[RAM][VMEM] free query status=%08X user=%u cdram=%u phycont=%u",unsigned(rc),unsigned(freeinfo.size_user),unsigned(freeinfo.size_cdram),unsigned(freeinfo.size_phycont));
    BootTrace("XBE verified; before fiber module");
    int fiber_rc=sceSysmoduleLoadModule(SCE_SYSMODULE_FIBER);
    LOGR("[fiber=native] module load rc=%08X",unsigned(fiber_rc));
    if(fiber_rc<0){
#ifdef SCARFACE_VIRTUAL_DIAGNOSTICS
        LOGW("[virtual-only] missing native fiber module: attempting HLE; self-test remains required");
#else
        BootTrace("fiber module load failed");LOGE("[fiber] module load failed");logx::Flush();return 8;
#endif
    }
    BootTrace("before fiber selftest");
    if(!fibers::RunSelfTest()){LOGE("[fiber=native] selftest FAIL");logx::Flush();return 8;}
    LOGR("[fiber=native][file_io=on] selftest PASS");
    BootTrace("fiber selftest passed; input init");
    input::Init();
    BootTrace("before game init");
    if(app::kGame.init)app::kGame.init();
    BootTrace("before guest kernel boot");
    if(!kernel::Boot(std::move(xbe),"default.xbe",game,std::string(root)+"/hdd")){LOGE("[boot] original kernel Boot returned false");logx::Flush();return 5;}
    BootTrace("guest kernel boot returned");
    LOGR("[boot][entry_thread=scheduled][renderer=hybrid_gxm] kernel Boot returned true; does not prove guest reached entry");
    logx::Flush();
    uint64_t next_report=0;
    for(;;){
        input::SampleVita();
        uint64_t now=sceKernelGetProcessTimeWide();
        if(now>=next_report){next_report=now+5000000;input::ReportVita();MemorySnapshot("heartbeat");kernel::DumpThreads();logx::Flush();}
        sceKernelDelayThread(8000);
    }
    LOGR("[boot][renderer=hybrid_gxm] boot observation deadline reached");logx::Flush();
    sceKernelExitProcess(0);return 0;
}
