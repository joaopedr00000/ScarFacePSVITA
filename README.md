# ScarFacePSVITA

Native PS Vita port research for **Scarface: The World Is Yours (2006)**. Preserve the original Xbox game, campaign and assets; no remake or full Xbox emulator.

**Current milestone: B001 preparation, not playable.** No VPK or gameplay is claimed. The Windows x64 upstream recomp is not yet an ARMv7 runtime.

## Setup (Linux development host)
Requirements: Python 3.11+, Git, CMake 3.25+, Ninja, Clang, a VitaSDK installation with VITASDK set for future target work.
```sh
python3 tools/bootstrap.py
cmake -S tools/recompiler -B build/recompiler -G Ninja -DCMAKE_CXX_COMPILER=clang++
cmake --build build/recompiler
python3 tools/prepare_game.py /path/to/extracted/xbox/game
python3 -m unittest discover -s tests -v
```
The host recompiler build is experimental and unverified on this project. The preparation command requires the exact known Xbox executable and produces local C++ files, not a Vita binary.

`python3 tools/bootstrap.py --reference` also retrieves the PC decompilation for comparison only. `python3 tools/bootstrap.py --vita-gl` retrieves vitaGL sources; installation is separate.

See [architecture](docs/PORT.md), [upstream licenses and sources](docs/UPSTREAM.md), and [dependency lock](dependencies.json). No copyrighted game files, generated game code, original artwork or remaster content should be committed. Users supply their legally acquired game. The first milestone is actual ARM guest execution, not a standalone demo or a placeholder menu.

## Primary experimental path: Xita
The original Xbox revision is now the target of a separate Xita discovery pipeline. See [Xita integration and local commands](docs/XITA.md). The existing C++ recompiler remains a reference path; neither is a playable Vita build yet.

## SAPE performance infrastructure (B003)
Independent priority worker pool and optional CPU3 hardware probe. See [lab instructions](docs/SAPE.md). No game gameplay yet.
