# CMake toolchain for cross-compiling NewLeaf to macOS with Zig.
#
# Zig bundles the macOS SDK (headers + .tbd stubs), so a single toolchain file
# produces a real, signed-able .app from Linux or CI. Output is a universal
# binary (arm64 + x86_64) when NL_MACOS_UNIVERSAL is on (default).
#
#   cmake -B build-mac -DCMAKE_TOOLCHAIN_FILE=tools/toolchains/zig-macos.cmake
#
# Note: this requires the Zig distribution that ships the macOS SDK stubs
# (the PyPI `ziglang` wheel does). App Store distribution still needs an Apple
# developer certificate for notarisation.

set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

if(NOT DEFINED ZIG)
  find_program(ZIG zig HINTS "$ENV{ZIG}" /usr/local/bin)
endif()
if(NOT ZIG)
  message(FATAL_ERROR "Set -DZIG=/path/to/zig (or put zig on PATH).")
endif()

option(NL_MACOS_UNIVERSAL "Build a universal (arm64 + x86_64) binary" ON)
set(NL_MACOS_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

get_filename_component(_here "${CMAKE_CURRENT_LIST_FILE}" DIRECTORY)
set(CMAKE_C_COMPILER   "${_here}/zig-cc-darwin.sh"   CACHE FILEPATH "" FORCE)
set(CMAKE_CXX_COMPILER "${_here}/zig-cxx-darwin.sh"  CACHE FILEPATH "" FORCE)
set(CMAKE_AR           "${_here}/zig-ar.sh"          CACHE FILEPATH "" FORCE)
set(CMAKE_RANLIB       "${_here}/zig-ranlib.sh"      CACHE FILEPATH "" FORCE)

set(CMAKE_OSX_DEPLOYMENT_TARGET "${NL_MACOS_DEPLOYMENT_TARGET}")
set(CMAKE_C_COMPILER_WORKS 1)
set(CMAKE_CXX_COMPILER_WORKS 1)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# SDL requires Objective-C ARC on Apple platforms; zig's clang supports it but
# the feature probe cannot compile when cross-building. Pre-seed the answer.
set(COMPILER_SUPPORTS_FOBJC_ARC 1 CACHE INTERNAL "")
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fobjc-arc")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fobjc-arc")

# SDL's thread probe uses check_c_source_compiles, which cannot run in a cross
# build unless try_compile uses static linking. We set CMAKE_TRY_COMPILE_TARGET_TYPE
# below; also pre-seed results so probes that need a link succeed.
set(THREADS_PREFER_PTHREAD_FLAG ON)
set(CMAKE_HAVE_LIBC_PTHREAD 1)
set(CMAKE_THREAD_LIBS_INIT "-lpthread")
set(CMAKE_USE_PTHREADS_INIT 1)
set(CMAKE_HAVE_THREADS_LIBRARY 1)
set(HAVE_PTHREADS 1 CACHE INTERNAL "")
set(HAVE_PTHREADS_SEM 1 CACHE INTERNAL "")

# SDL needs libSystem and a few frameworks; point it at Zig's SDK stubs.
set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
set(SDL_OPENGLES OFF CACHE BOOL "" FORCE)
set(SDL_METAL OFF CACHE BOOL "" FORCE)
set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
set(SDL_JOYSTICK OFF CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
set(SDL_SENSOR OFF CACHE BOOL "" FORCE)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
