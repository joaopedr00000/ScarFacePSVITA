# Scarface Vita — ARM32 bring-up
This fork is based on VadimVF2312/scarface-nx. Existing Switch, Android and Windows targets remain intact. No gameplay or playable Vita VPK is claimed.

B001 ports the cooperative fiber context to AAPCS32: r4-r11, SP/LR, FPSCR, d8-d15, 16-byte initial stack alignment. Vita stacks initially use 1 MiB of aligned heap (no guard page), not the 8 MiB used by other targets. This is a provisional budget, not a measured safe stack depth. The existing nested exception/switch self-test is run via ARM Linux/QEMU, with a separate VitaSDK diagnostic package. Do not use this diagnostic as a gameplay build.

Next required work: replace direct base+VA guest access across the SDK and generated code, implement alias-safe segmented guest memory, port Xbox kernel services and audio/input/files, add sceGxm backend, and validate against the original retail XBE (SHA-1 9367786d1b3bc9b35208a29a7ddca29487af0f5d). No generated game code or assets in public CI. Target 960x544/30 FPS initially, actual performance unmeasured.

Reference: Arm AAPCS32 https://github.com/ARM-software/abi-aa/blob/main/aapcs32/aapcs32.rst and VitaSDK https://vitasdk.org/.
