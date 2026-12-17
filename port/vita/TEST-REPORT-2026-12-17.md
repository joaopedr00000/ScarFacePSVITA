# Private ARM32 and Vita3K test report — 2026-12-17 UTC

Local tests used the B004 generated-instruction ABI headers and the private, user-supplied XBE (hash 0e1cedf2ec17bae03741fde479479d866ba72b22). Clang target armv7a-none-eabi, Cortex-A9, NEON, hard-float, O0, freestanding headers. Results:
- 64/64 generated C++ partitions plus mapping (65/65) passed ARM32 syntax and object compilation.
- ld.lld -r -m armelf passed: combined relocatable ELF32 ARM EABI5 hard-float, approximately 94 MiB unoptimized. Contains sub_00234AD5 (entry point). 45 external references remain (12 game runtime/guest helpers plus 33 toolchain/C++/math symbols). No final Vita executable or gameplay validated.
- B005 VitaSDK diagnostics and ARM Linux/QEMU tests passed (run 49965291060). The private object compilation does not test B005 kernel integration in game.
- Vita3K smoke workflow run 49966195356: four probes built, official AppImage SHA-256 matched the public release. All four launches blocked by the emulator's first-run firmware/welcome dialog; screenshot evidence reviewed. No guest log. This is not a game crash.
- Run 49966814628: build passed, official firmware HTTPS download failed certificate hostname verification. No insecure TLS fallback; no guest execution on that run.
- Run 49967167851: direct SDL HLE retest. Consult its actual logs before claiming success.
- No game assets, generated code, Sony firmware, or private objects in repository or CI artifacts. No game VPK, FPS/VMEM/RAM measurement, intro, menu, campaign, collision, audio or physical Vita validation.
