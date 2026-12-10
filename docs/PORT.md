# Native port architecture and gates

## B001: prove ARMv7 feasibility
Upstream generates C++ (64 partitions, XDK 5849, title 5655003F). Its SDK also has a Linux headless harness, with null audio/graphics and a CPU reference renderer. Use the harness as a correctness oracle after supplying original game files and game-specific Linux stubs; it currently uses x86-64 compiler flags.

1. Build the host xbe_recomp and xbe_symbols independently of Win32 renderer/UI.
2. Generate C++ locally with the exact supported XBE SHA-1. Inventory guest functions, symbols, relocations and instruction failures.
3. Audit generated code for x86 intrinsics, MSVC DLL annotations, exception continuations, unaligned access, x87/SSE/MMX behavior and host pointer width. Replace only necessary platform dependencies; static ELF linking on ARMv7 instead of PE DLL import/export.
4. Replace the 4 GiB guest-address reservation model if used. On Vita, use bounded guest memory mappings with checked address translation, including aliases/MMIO and kernel thunk handling. Audit every direct base+guest address before execution. Validate little-endian unaligned accesses, flags and calling convention against host reference.
5. Implement kernel allocation, threads/TLS, events/waits, file paths, time, saves and guest dispatch. Trap/log unimplemented calls rather than return fabricated success.
6. Establish ARM execution and compare state against headless reference; only then test game entry, menus and first mission.

## B002+: original graphics, sound and world
D3D8/Xbox push-buffer state -> neutral render commands -> vitaGL / SceGxm. Reuse legally available state/combiner logic and compare reference frame captures. Translate vertex programs and pixel combiners, fog, depth/stencil, alpha and texture swizzle; preserve original models. No D3D12 or ReShade on Vita. DirectSound mixer -> SceAudioOut; preserve radio, streams and Xbox ADPCM; investigate Bink path and video synchronization. Map Xbox controller states to Vita buttons/touch; preserve contextual controls.

CPU: game/guest thread, render submission worker, streaming/audio workers over three application cores where permitted. Keep ownership and synchronization explicit. Profile individual cores; never assume an extra core is available. Cache streaming resources with measured pressure and frame pacing. No artificial target for free RAM.

Textures: preserve usable DXT1/DXT5; compare PVRTC4 for scenery. Optional Remastered HUD/Tony/weapons texture overrides, target 512x512 when suitable, preserve aspect/alpha/mips. Color grading in native material shaders. No MSAA/FXAA initially. Output 960x544; 30 FPS first, 60 only after physics/timing checks. No performance promise.

## Acceptance
- B001: host tests and actual ARM guest instruction/state parity.
- B002: actual XBE boot and asset reads without fake successful stubs.
- B003: reference-matched rendered frames, menus and audio.
- B004: first mission playable in Vita3K then retail Vita.
- B005: streaming, saves, vehicle traversal, 30-minute session; record frame-time percentiles, core use, RAM/CDRAM high water, stalls and crashes.
- B006: optional visual overrides, after stable original gameplay.
No release until real gameplay verified. No game code or assets in CI artifacts.
