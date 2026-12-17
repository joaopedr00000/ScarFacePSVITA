# Scarface Vita — ARM32 bring-up
This fork is based on VadimVF2312/scarface-nx. Existing Switch, Android and Windows targets remain intact. No gameplay or playable Vita VPK is claimed.

B001 ports the cooperative fiber context to AAPCS32: r4-r11, SP/LR, FPSCR, d8-d15, 16-byte initial stack alignment. Vita stacks initially use 1 MiB of aligned heap (no guard page), not the 8 MiB used by other targets. This is a provisional budget, not a measured safe stack depth. The existing nested exception/switch self-test is run via ARM Linux/QEMU, with a separate VitaSDK diagnostic package. Do not use this diagnostic as a gameplay build.

Next required work: replace direct base+VA guest access across the SDK and generated code, implement alias-safe segmented guest memory, port Xbox kernel services and audio/input/files, add sceGxm backend, and validate against the original retail XBE (SHA-1 9367786d1b3bc9b35208a29a7ddca29487af0f5d). No generated game code or assets in public CI. Target 960x544/30 FPS initially, actual performance unmeasured.

Reference: Arm AAPCS32 https://github.com/ARM-software/abi-aa/blob/main/aapcs32/aapcs32.rst and VitaSDK https://vitasdk.org/.

## B002 cross-project lessons
- TrueCrimeNYC-Vita: 4 KiB guest pages, logical alias mapping, checked spans. New sparse two-level GuestMap and cross-page copy tests; not yet connected to generated instructions or kernel allocator.
- Futurama-The-Game-Vita: reduce index bounds with NEON, preserve byte-aligned input, exact tails, scalar oracle. Shared vertex assembler now uses the tested scan on ARM.
- Halo CE / Xita: NV2A combiner and vertex program translation, ahead-of-time shader capture/pack, native GPU path, per-function comparison, separate host/physical timing. Study https://github.com/BirchWoodGod/halo-ce-vita and https://github.com/Xita-Project/xita; no GPL source copied or linked. Halo 2 remains experimental, not evidence of a working hardware port.
- Scarface NX/LittleRecomp: retain title hooks and SD streaming, async cache writes. Replace 4 GB VA and Vulkan; no direct port of Switch 16 MiB thread stacks.
- B001 passed QEMU ARM32 and VitaSDK compilation; B002 tests the new infrastructure, not game execution.

## B003 — generated instruction memory ABI
Opt-in SCARFACE_SEGMENTED_GUEST routes scalar loads/stores, XMM copies and REP string instructions through GuestMap. Scalar access uses memcpy and supports scattered pages. Atomic pointers and x87 80-bit pointers still need contiguous backing; unaligned atomics, kernel allocator and raw host pointer sites are not migrated. No full game build until those paths are audited. The original Switch/Windows/Android path remains the default.
CI builds an asset-free Linux xbe_recomp tool. Run port/vita/prepare_private.py locally with a legal XBE and --recompiler /path/to/xbe_recomp. The user-supplied variant has matching title/entry/thunk and section digests but a different whole-file hash; --allow-variant is an experimental opt-in, not a declaration of hook compatibility. Do not commit original or generated files.
