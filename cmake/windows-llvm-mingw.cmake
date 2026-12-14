# Host tools (including glslc and Ninja) run on macOS. Only target libraries
# and headers should come from the Windows toolchain and SDL distribution.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES FROG_LLVM_MINGW)
if(NOT FROG_LLVM_MINGW)
  message(FATAL_ERROR "Use tools/windows.py to configure the Windows toolchain")
endif()
set(triple x86_64-w64-mingw32)
set(bin "${FROG_LLVM_MINGW}/bin")
set(CMAKE_C_COMPILER "${bin}/${triple}-clang")
set(CMAKE_CXX_COMPILER "${bin}/${triple}-clang++")
set(CMAKE_RC_COMPILER "${bin}/${triple}-windres")
set(CMAKE_FIND_ROOT_PATH "${FROG_LLVM_MINGW}/${triple}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
# Statically link the LLVM runtime. The release directory only needs SDL3.dll
# and a Vulkan 1.3 driver on a current x64 Windows system.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static -Wl,--no-insert-timestamp")
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
