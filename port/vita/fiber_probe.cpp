// Only the isolated cooperative fiber self-test; not an Xbox runtime.
#include "cpu/x86_ops.h"
#include "core/log.h"
#include <cstdio>
#include <cstdlib>
#ifdef __vita__
#include <psp2/io/stat.h>
#endif
namespace fibers { bool RunSelfTest(); }
namespace dispatch { X86Func* Find(uint32_t) { std::abort(); } }
namespace logx { void Write(Level, const char*, ...) {} }
[[noreturn]] void x86_trap(X86Context&, uint32_t, const char*) { std::abort(); }
int main() {
#ifdef __vita__
    sceIoMkdir("ux0:data/ScarfaceVita",0777);
    FILE* f = std::fopen("ux0:data/ScarfaceVita/fiber-b001.log","w");
    if (!f) return 2;
#else
    FILE* f = stdout;
#endif
    std::fprintf(f,"ARM32 cooperative fiber self-test only\n"); std::fflush(f);
    bool ok = fibers::RunSelfTest();
    std::fprintf(f,"FIBER=%s\n",ok?"PASS":"FAIL"); std::fflush(f);
#ifdef __vita__
    std::fclose(f);
#endif
    return ok?0:1;
}
