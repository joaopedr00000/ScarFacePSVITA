# Private B006 boot candidate
This target links the actual lifted original Xbox title, HLE kernel, D3D8 state handling, game hooks, Vita pad and PCM audio. Renderer is the upstream headless backend, so no graphics or gameplay is claimed. Not a release. No ISO/assets/generated code in GitHub. Copy the extracted original files to ux0:data/ScarfaceVita/game/. Logs: ux0:data/ScarfaceVita/logs/boot-b006*.log. Use only the XBE matching the private generated code. CMake: cmake -S port/vita/game -B build/vita-game -DGEN_DIR=/private/generated -DGUEST_OBJECT=/private/scarface-guest-arm32.o . For production rebuild optimized game objects with the VitaSDK compiler; the O0 object has about 84 MiB text and is not a performance build.
Renderer remains an explicit blocker (vkvita candidate). DMR/CapUnlocker not configured here; audio hardware media H.264/AAC not integrated. 80 MiB newlib heap is provisional, on top of 192 MiB guest arenas. No memory fit or boot claim until tested.

## Local packaging result
B006 private local build completed with VitaSDK GCC 15.2 after correcting unsupported __int128 operations (1,000,000 deterministic host comparisons against 128-bit arithmetic passed) and optional pthread naming. Link the 65 original objects separately using -DGUEST_OBJECT=/private/objects; the single 94 MiB relocatable ELF exceeds ARM branch range. The linker generated the executable and vita-elf-create/vita-make-fself generated the SELF; the uncompressed SELF was packed with param.sfo and ZIP integrity checked. Linker enum-width warnings remain for mixed Clang/GCC objects; no runtime ABI compatibility assumed. This package is an actual game boot candidate with headless GPU, not a playable game. The tested input XBE hash is 0e1cedf2ec17bae03741fde479479d866ba72b22. Do not use a different XBE with the private object files. No generated game code or private VPK committed or released. No Vita3K boot or physical measurement established.

## B020 experimental source update

The private build now selects the B019 hybrid screen-space renderer with
libvita2d. It requires the original locally generated ARM objects, image
headers and the XBE with SHA-1 0e1cedf2ec17bae03741fde479479d866ba72b22.
Public Actions builds probes only. Full 3D rendering remains incomplete.
For comparison use boot-b020.log, fps_x100 (divide by 100), cumulative
flat_rects, skipped draws and deltas of total_submit_readback_us.
Host test: g++ -std=c++17 port/vita/rect_test.cpp -o /tmp/rect && /tmp/rect
