# B002: original Xbox path via Xita (experimental)

Pinned Xita revision 896d6512b6d8c11279de927284e23f86d674bd2d (GPLv3). Its generic x86-to-C lifter, Xbox runtime, kernel and NV2A research are relevant; Halo 2 shares XDK 5849 but its hooks, assets, and addresses are title-specific. Do not copy those addresses or claim that Halo 2 support establishes Scarface support. Keep the existing TGP-based host recompiler as independent reference; its generated C++ is ABI-incompatible with Xita's C runtime.

## Local preparation (Linux/WSL)
```sh
python3 tools/bootstrap.py
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r tools/requirements-xita.txt
python tools/prepare_xita.py /path/to/extracted/xbox/scarface --inspect-only
python tools/prepare_xita.py /path/to/extracted/xbox/scarface
```
The second invocation requires the same known retail XBE SHA-1 as the existing Windows reference. It derives the actual SHA-256, manifest and image bounds locally. It uses generic discovery only, no Halo hooks and no unverified HLE ABI overrides. The generated C and image stay in ignored generated/xita/scarface_5849/. No game files in public CI or repository.

## Next gates
1. Inspect recomp_report.json and compare function discovery with the known Scarface symbol config; audit unsupported instructions, switch tables, thunk imports and calling conventions. Add roots only after confirming code addresses, do not pass arbitrary functions as main.
2. Create a separate title adapter with reviewed HLE signatures, kernel startup and Vita file/audio/graphics callbacks. Validate memory mappings and original entry execution against a reference.
3. Link actual generated title code with the GPL-compatible runtime and preserve applicable license/notices. Do not run Xita's Halo Makefile as if it builds Scarface; upstream public export itself lacks some game-derived build inputs.
4. Vita3K smoke test, then physical Vita gameplay, only then optimization. No VPK yet.
