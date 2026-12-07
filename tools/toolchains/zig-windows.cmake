# CMake toolchain for cross-compiling NewLeaf to Windows x64 with Zig.
#
# Zig bundles clang + the Windows SDK import libraries and the MinGW-equivalent
# runtime, so a single `-DCMAKE_TOOLCHAIN_FILE` produces a native .exe with no
# external toolchain install. Point ZIG at the zig binary:
#
#   cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=tools/toolchains/zig-windows.cmake
#
# The resulting build/NewLeaf.exe is a self-contained 64-bit Windows GUI app.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(NOT DEFINED ZIG)
  find_program(ZIG zig HINTS "$ENV{ZIG}" /usr/local/bin)
endif()
if(NOT ZIG)
  message(FATAL_ERROR "Set -DZIG=/path/to/zig (or put zig on PATH).")
endif()

# CMake needs real compiler binaries; these thin wrappers forward to zig.
get_filename_component(_here "${CMAKE_CURRENT_LIST_FILE}" DIRECTORY)
set(CMAKE_C_COMPILER   "${_here}/zig-cc.sh"   CACHE FILEPATH "" FORCE)
set(CMAKE_CXX_COMPILER "${_here}/zig-cxx.sh"  CACHE FILEPATH "" FORCE)
set(CMAKE_AR           "${_here}/zig-ar.sh"   CACHE FILEPATH "" FORCE)
# The Windows resource compiler wraps zig's rect to emit a proper COFF .obj
# (icon + version + manifest), so the icon is properly embedded in the exe.
set(CMAKE_RC_COMPILER "${_here}/zig-rc.sh" CACHE FILEPATH "" FORCE)
set(CMAKE_RC_OUTPUT_EXTENSION ".obj" CACHE STRING "" FORCE)
set(CMAKE_RANLIB       "${_here}/zig-ranlib.sh" CACHE FILEPATH "" FORCE)

# Flags CMake would otherwise not pass through our wrapper.
set(CMAKE_C_FLAGS_INIT   "-target x86_64-windows-gnu")
set(CMAKE_CXX_FLAGS_INIT "-target x86_64-windows-gnu")

set(CMAKE_C_COMPILER_WORKS 1)
set(CMAKE_CXX_COMPILER_WORKS 1)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# SDL builds fine here, but skip its optional subsystems we don't need.
set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
set(SDL_JOYSTICK OFF CACHE BOOL "" FORCE)
set(SDL_SENSOR OFF CACHE BOOL "" FORCE)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
