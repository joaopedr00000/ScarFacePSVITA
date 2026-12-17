#include "app/app.h"

#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <chrono>
#include <thread>

namespace app {

namespace {
std::filesystem::path g_exe_dir = std::filesystem::path("ux0:data/ScarfaceVita");
}

void SetExeDir(const std::filesystem::path& dir) { g_exe_dir = dir; }

Settings& Get() {
    static Settings s=[] {Settings v;v.width=960;v.height=544;v.fps_cap=30;v.skip_intro=true;v.vsync=true;v.launcher=false;v.custom_textures=false;v.experimental_60fps=false;return v;}();
    return s;
}

void Load() {}
void Save() {}
void LogSettings() {}
void LogSystem() {}
void ApplyDisplay() {}
Mode Desktop() { return {960, 544}; }
Mode Output() { return Desktop(); }
float RenderScale(uint32_t) { return 1.0f; }
bool Widescreen() { return true; }

std::filesystem::path ExeDir() { return g_exe_dir; }

int Instance() {
    static const int n = [] {
        const char* e = std::getenv("INSTANCE");
        return e ? std::atoi(e) : 0;
    }();
    return n;
}

void* Window() { return nullptr; }

bool OpenSplash() { return false; }
void SplashFirstFrame() {}
void CloseSplash() {}
void OpenGameWindow(bool) {}
bool StartHandover() { return false; }
bool HandingOver() { return false; }
void FinishHandover() {}

std::recursive_mutex& UiLock() {
    static std::recursive_mutex m;
    return m;
}

void Pace() {
    using Clock=std::chrono::steady_clock;
    static thread_local auto last=Clock::now();
    auto next=last+std::chrono::microseconds(33333);
    auto now=Clock::now();if(next>now)std::this_thread::sleep_until(next);
    last=Clock::now();
}
void Overlay(double) {}
bool OverlayOpen() { return false; }
void ToggleOverlay() {}

}  // namespace app

namespace cpu_affinity {
void PinGuestMainThreadFromRuntime() {}
void PinRenderThreadFromRuntime() {}
void PinBackgroundThreadFromRuntime(const char*) {}
}  // namespace cpu_affinity
