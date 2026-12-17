#include "audio/audio.h"
#include "core/log.h"
#include <psp2/audioout.h>
#include <algorithm>
#include <cmath>
#include <thread>
#include <vector>
namespace audio {
void StartOutput(std::function<void(float*,uint32_t)> render){
    std::thread([render=std::move(render)]{
        constexpr unsigned n=512;
        const int port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN,n,kRate,SCE_AUDIO_OUT_MODE_STEREO);
        if(port<0){LOGE("[audio=off][boot] sceAudioOutOpenPort failed %08x",port);return;}
        std::vector<float> mix(n*2);std::vector<int16_t> pcm(n*2);
        LOGI("[audio=on][software_mix=on][hardware_media=off] PCM output started");
        for(;;){
            render(mix.data(),n);
            for(unsigned i=0;i<n*2;i++){float v=std::isfinite(mix[i])?mix[i]:0;pcm[i]=int16_t(std::clamp(v,-1.f,1.f)*32767.f);}
            if(sceAudioOutOutput(port,pcm.data())<0)break;
        }
        sceAudioOutReleasePort(port);
    }).detach();
}
}
