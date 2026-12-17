cmake_minimum_required(VERSION 3.16)
if(NOT DEFINED ENV{VITASDK})
  message(FATAL_ERROR "Set VITASDK")
endif()
set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE FILEPATH "")
project(scarface_vita_fiber_probe LANGUAGES C CXX ASM)
include("$ENV{VITASDK}/share/vita.cmake")
set(SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/runtime")
add_executable(fiber_probe fiber_probe.cpp "${SDK}/cpu/fibers.cpp" "${SDK}/cpu/fiber_switch_arm32.S")
target_include_directories(fiber_probe PRIVATE "${SDK}")
target_compile_features(fiber_probe PRIVATE cxx_std_17)
target_compile_options(fiber_probe PRIVATE -O2 -mcpu=cortex-a9 -mfpu=neon)
target_link_libraries(fiber_probe PRIVATE SceIofilemgr_stub SceKernelThreadMgr_stub SceProcessmgr_stub)
vita_create_self(eboot.bin fiber_probe)
vita_create_vpk(ScarfaceVita-FiberProbe.vpk SCFVIT001 eboot.bin VERSION 01.00 NAME "Scarface Vita Fiber Probe")

add_executable(runtime_probe runtime_probe.cpp)
target_include_directories(runtime_probe PRIVATE "${SDK}")
target_compile_features(runtime_probe PRIVATE cxx_std_17)
target_compile_options(runtime_probe PRIVATE -O2 -mcpu=cortex-a9 -mfpu=neon)
target_link_libraries(runtime_probe PRIVATE SceIofilemgr_stub SceKernelThreadMgr_stub SceProcessmgr_stub)
vita_create_self(runtime-eboot.bin runtime_probe)
vita_create_vpk(ScarfaceVita-RuntimeProbe.vpk SCFVIT002 runtime-eboot.bin VERSION 01.00 NAME "Scarface Vita Runtime Probe")

add_executable(guest_abi_probe guest_abi_probe.cpp "${SDK}/cpu/guest_access.cpp")
target_include_directories(guest_abi_probe PRIVATE "${SDK}")
target_compile_features(guest_abi_probe PRIVATE cxx_std_17)
target_compile_definitions(guest_abi_probe PRIVATE SCARFACE_SEGMENTED_GUEST)
target_compile_options(guest_abi_probe PRIVATE -O2 -mcpu=cortex-a9 -mfpu=neon)
target_link_libraries(guest_abi_probe PRIVATE SceIofilemgr_stub SceKernelThreadMgr_stub SceProcessmgr_stub)
vita_create_self(guest-abi-eboot.bin guest_abi_probe)
vita_create_vpk(ScarfaceVita-GuestAbiProbe.vpk SCFVIT003 guest-abi-eboot.bin VERSION 01.00 NAME "Scarface Vita Guest ABI Probe")

add_executable(kernel_probe kernel_probe.cpp "${SDK}/kernel/memory.cpp" "${SDK}/cpu/guest_access.cpp")
target_include_directories(kernel_probe PRIVATE "${SDK}")
target_compile_features(kernel_probe PRIVATE cxx_std_17)
target_compile_definitions(kernel_probe PRIVATE SCARFACE_SEGMENTED_GUEST)
target_compile_options(kernel_probe PRIVATE -O2 -mcpu=cortex-a9 -mfpu=neon)
target_link_libraries(kernel_probe PRIVATE SceIofilemgr_stub SceKernelThreadMgr_stub SceProcessmgr_stub SceSysmem_stub)
vita_create_self(kernel-eboot.bin kernel_probe)
vita_create_vpk(ScarfaceVita-KernelProbe.vpk SCFVIT005 kernel-eboot.bin VERSION 01.00 NAME "Scarface Vita Kernel Probe")

# Compile the real graphics translation units on CI, without private XBE data.
# This is a compile-only gate, not a game link or a gameplay test.
add_library(renderer_compile_gate OBJECT
  game/reference_backend.cpp
  "${SDK}/kernel/threads.cpp"
  "${SDK}/kernel/files.cpp"
  "${SDK}/gpu/vertex.cpp"
  "${SDK}/gpu/texture.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/../android/vk_tex_neon.cpp")
target_include_directories(renderer_compile_gate PRIVATE "${SDK}" "${CMAKE_CURRENT_SOURCE_DIR}/../../src")
target_compile_features(renderer_compile_gate PRIVATE cxx_std_20)
target_compile_definitions(renderer_compile_gate PRIVATE SCARFACE_SEGMENTED_GUEST XBE_RAW_VERTICES=0 SCARFACE_CAPTURE_SHADERS=1)
target_compile_options(renderer_compile_gate PRIVATE -O2 -marm -mcpu=cortex-a9 -mfpu=neon -fno-strict-aliasing -fexceptions)
