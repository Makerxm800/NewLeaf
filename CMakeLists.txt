cmake_minimum_required(VERSION 3.16)

# CMP0091: CMAKE_MSVC_RUNTIME_LIBRARY selects the CRT per target. It must be
# NEW before project()/targets or MSVC silently falls back to the DLL CRT.
if(POLICY CMP0091)
  cmake_policy(SET CMP0091 NEW)
endif()

project(NewLeaf VERSION 1.1.0 LANGUAGES C CXX)

# Ship a single self-contained exe on Windows: link the MSVC runtime
# statically (/MT, /MTd for Debug) into NewLeaf, the vendored SDL2 and the
# test/harness tools. The v1.0.0 x64 build used the DLL CRT, so it refused
# to start ("VCRUNTIME140.dll was not found") on machines without the VC++
# redistributable. This variable is read when each target is created, so it
# is set before add_subdirectory(third_party/sdl2) below.
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------------------
# SDL2 (vendored) — built statically so the shipped binary has no runtime deps
# beyond the OS frameworks.
# ---------------------------------------------------------------------------
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
set(SDL2_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
# SDL's CMake probes for <stdint.h> with the host compiler. Cross builds (e.g.
# zig targeting Windows) can produce a config that omits those defines, so we
# patch any missing C99 header requirements into the generated config below.
# Threads: on cross builds (zig -> macOS) TryCompile cannot run, so CMake's
# probe reports "no threads". Pre-seed the result; SDL requires it.
set(THREADS_PREFER_PTHREAD_FLAG ON)
set(CMAKE_THREAD_LIBS_INIT "-lpthread")
set(CMAKE_USE_PTHREADS_INIT 1)
set(CMAKE_HAVE_THREADS_LIBRARY 1)
set(Threads_FOUND TRUE)

add_subdirectory(third_party/sdl2 EXCLUDE_FROM_ALL)

# SDL generates its public config header at configure time. For cross builds
# (zig targeting Windows) the generated file can omit C99 header probes, and for
# some generators the copy into include/SDL2 happens at build time. Normalise
# whichever copy exists right now, and keep a patched master that a build step
# re-applies if SDL regenerates its copy.
set(NL_SDL_PATCHED_CONFIG "${CMAKE_BINARY_DIR}/generated/SDL_config_patched.h")
function(nl_normalise_sdl_config src dst)
  if(NOT EXISTS "${src}")
    return()
  endif()
  file(READ "${src}" cfg)
  foreach(pair
      "HAVE_STDINT_H;1" "HAVE_STDDEF_H;1" "HAVE_STRING_H;1" "HAVE_STDIO_H;1"
      "HAVE_STDLIB_H;1" "HAVE_MATH_H;1" "HAVE_CTYPE_H;1" "HAVE_LIMITS_H;1"
      "HAVE_SIGNAL_H;1" "HAVE_MEMORY_H;1" "HAVE_STDARG_H;1")
    list(GET pair 0 name)
    string(REPLACE "/* #undef ${name} */" "/* NewLeaf */ #define ${name} 1" cfg "${cfg}")
  endforeach()
  # Optional: disable GPU render backends that need framework headers a
  # cross-compile SDK may not ship (NewLeaf renders in software).
  foreach(name IN LISTS NL_SDL_DISABLE_BACKENDS)
    string(REPLACE "#define ${name} 1" "/* NewLeaf */ /* #undef ${name} */" cfg "${cfg}")
    string(REPLACE "#define ${name}	1" "/* NewLeaf */ /* #undef ${name} */" cfg "${cfg}")
  endforeach()
  file(WRITE "${dst}" "${cfg}")
endfunction()

file(GLOB_RECURSE _nl_sdl_configs
  "${CMAKE_BINARY_DIR}/third_party/sdl2/include-config-*/SDL2/SDL_config.h"
  "${CMAKE_BINARY_DIR}/third_party/sdl2/include/SDL2/SDL_config.h")
foreach(_cfg IN LISTS _nl_sdl_configs)
  nl_normalise_sdl_config("${_cfg}" "${_cfg}")
  message(STATUS "NewLeaf: normalised ${_cfg}")
endforeach()
file(GLOB _nl_sdl_cfg_dirs "${CMAKE_BINARY_DIR}/third_party/sdl2/include-config-*/SDL2")
list(LENGTH _nl_sdl_cfg_dirs _nl_dir_count)
if(_nl_dir_count GREATER 0)
  list(GET _nl_sdl_cfg_dirs 0 _nl_sdl_cfg_dir)
  nl_normalise_sdl_config("${_nl_sdl_cfg_dir}/SDL_config.h" "${NL_SDL_PATCHED_CONFIG}")
endif()

# Re-apply right before compiling SDL's objects (the header may be regenerated).
add_custom_target(nl_sdl_config_sync
  COMMAND ${CMAKE_COMMAND}
    -DSRC=${NL_SDL_PATCHED_CONFIG}
    -DDST_DIR=${CMAKE_BINARY_DIR}/third_party/sdl2/include/SDL2
    -P "${CMAKE_SOURCE_DIR}/cmake/SyncSdlConfig.cmake"
  COMMENT "Syncing patched SDL_config.h")
add_dependencies(SDL2-static nl_sdl_config_sync)

# ---------------------------------------------------------------------------
# Assets: fonts are compiled into the executable so the app is a single file.
# ---------------------------------------------------------------------------
set(NL_FONT_DIR "${CMAKE_SOURCE_DIR}/assets/fonts")
function(nl_embed_font var file)
  file(READ "${NL_FONT_DIR}/${file}" hex HEX)
  string(LENGTH "${hex}" hexlen)
  math(EXPR bytelen "${hexlen} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  set(${var} "static const unsigned char ${var}_data[] = {${bytes}};" PARENT_SCOPE)
  set(${var}_size ${bytelen} PARENT_SCOPE)
endfunction()

nl_embed_font(kFontRegular Inter-Regular.ttf)
nl_embed_font(kFontMedium Inter-Medium.ttf)
nl_embed_font(kFontSemiBold Inter-SemiBold.ttf)
nl_embed_font(kFontBold Inter-Bold.ttf)

configure_file(src/app/EmbeddedFonts.h.in "${CMAKE_BINARY_DIR}/generated/EmbeddedFonts.h" @ONLY)

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------
if(WIN32)
  # Icon, version metadata and the DPI manifest are compiled into the exe by the
  # CMake RC language. Native MSVC uses its own rc.exe; the Zig toolchain points
  # CMAKE_RC_COMPILER at a wrapper that makes zig's rc emit a COFF .obj.
  enable_language(RC)
  list(APPEND NL_PLATFORM_SOURCES assets/windows/NewLeaf.rc)
endif()

set(NL_SOURCES
  src/main.cpp
  src/core/Log.cpp
  src/gfx/Canvas.cpp
  src/gfx/Font.cpp
  src/ui/Theme.cpp
  src/ui/Icons.cpp
  src/ui/AppIcons.cpp
  src/ui/Widgets.cpp
  src/ui/Chrome.cpp
  src/ui/Views.cpp
  src/ui/App.cpp
  src/app/Model.cpp
  src/app/UpdateEngine.cpp
  src/app/Managers.cpp
  src/app/DemoCatalog.cpp
  src/platform/Platform.cpp
  src/platform/Net.cpp
)

add_executable(NewLeaf ${NL_SOURCES} ${NL_PLATFORM_SOURCES})

target_include_directories(NewLeaf PRIVATE
  src
  "${CMAKE_BINARY_DIR}/generated"
  third_party
)

target_compile_definitions(NewLeaf PRIVATE NL_VERSION="${PROJECT_VERSION}")

if(WIN32)
  # We use a plain main(); point the Windows subsystem entry at the CRT's
  # console-less startup so no WinMain is required.
  # _WIN32_WINNT: WinHTTP's WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY needs 0x0603;
  # MinGW headers default to an older target and guard it out.
  target_compile_definitions(NewLeaf PRIVATE SDL_MAIN_HANDLED WINVER=0x0603 _WIN32_WINNT=0x0603)
  if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
    # The .rc already embeds our manifest (resource 1, type 24); stop the
    # MSVC linker generating its own, which collides: CVTRES duplicate
    # MANIFEST resource, then LNK1123. (lld-link doesn't generate one,
    # which is why the clang x64 build never hit this.)
    target_link_options(NewLeaf PRIVATE /ENTRY:mainCRTStartup /MANIFEST:NO)
  else()
    # GUI subsystem: no console window. We keep our own main(), so point the
    # entry point at the CRT startup that calls it. Static libgcc/libstdc++
    # so MinGW/Zig builds don't need libgcc_s_*/libstdc++-6 DLLs at startup.
    target_link_options(NewLeaf PRIVATE -Wl,--subsystem,windows -Wl,--entry,mainCRTStartup
                        -static-libgcc -static-libstdc++)
  endif()
endif()

if(MSVC)
  target_compile_options(NewLeaf PRIVATE /W3 /utf-8 /permissive-)
else()
  target_compile_options(NewLeaf PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

target_link_libraries(NewLeaf PRIVATE SDL2::SDL2-static)

if(WIN32)
  # Networking + shell integration for the update engine.
  target_link_libraries(NewLeaf PRIVATE winhttp shell32 advapi32 ole32)
  if(MINGW)
    target_link_libraries(NewLeaf PRIVATE mingw32)
  endif()
endif()

# ---------------------------------------------------------------------------
# Platform packaging
# ---------------------------------------------------------------------------
if(WIN32)
  # Consolidate the executable + a version resource.
  set_target_properties(NewLeaf PROPERTIES WIN32_EXECUTABLE ON)
elseif(APPLE)
  set_target_properties(NewLeaf PROPERTIES
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_BUNDLE_NAME "NewLeaf"
    MACOSX_BUNDLE_GUI_IDENTIFIER "app.newleaf.updater"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_ICON_FILE "newleaf.icns"
  )
  set(NL_MAC_BUNDLE_RES "${CMAKE_BINARY_DIR}/NewLeaf.app/Contents/Resources")
  add_custom_command(TARGET NewLeaf POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${NL_MAC_BUNDLE_RES}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_SOURCE_DIR}/assets/macos/newleaf.icns" "${NL_MAC_BUNDLE_RES}/newleaf.icns"
    COMMENT "Copying macOS app icon")
  set_source_files_properties("${CMAKE_SOURCE_DIR}/assets/macos/newleaf.icns" PROPERTIES
    MACOSX_PACKAGE_LOCATION "Resources")
  target_sources(NewLeaf PRIVATE "${CMAKE_SOURCE_DIR}/assets/macos/newleaf.icns")
endif()

# Bundling is only meaningful for APPLE; on other platforms install the plain executable.
if(APPLE)
  install(TARGETS NewLeaf BUNDLE DESTINATION .)
else()
  install(TARGETS NewLeaf RUNTIME DESTINATION .)
endif()

# ---------------------------------------------------------------------------
# Offline UI harness: renders every screen to PNG without a display server.
# Used for design review and visual regression checks in CI.
# ---------------------------------------------------------------------------
option(NL_BUILD_HARNESS "Build the offline PNG rendering harness" ON)
if(NL_BUILD_HARNESS)
  add_executable(newleaf_harness
    tools/harness.cpp
    src/gfx/Canvas.cpp
    src/gfx/Font.cpp
    src/ui/Theme.cpp
    src/ui/Icons.cpp
  src/ui/AppIcons.cpp
    src/ui/Widgets.cpp
    src/ui/Chrome.cpp
    src/ui/Views.cpp
    src/ui/App.cpp
    src/app/Model.cpp
    src/app/UpdateEngine.cpp
  src/app/Managers.cpp
    src/app/DemoCatalog.cpp
    src/platform/Platform.cpp
    src/platform/Net.cpp
    src/core/Log.cpp
  )
  target_include_directories(newleaf_harness PRIVATE src "${CMAKE_BINARY_DIR}/generated" third_party)
  target_compile_definitions(newleaf_harness PRIVATE NL_VERSION="${PROJECT_VERSION}")
  target_link_libraries(newleaf_harness PRIVATE SDL2::SDL2-static)
  if(WIN32)
    target_compile_definitions(newleaf_harness PRIVATE WINVER=0x0603 _WIN32_WINNT=0x0603)
    target_link_libraries(newleaf_harness PRIVATE winhttp shell32 advapi32 ole32)
  endif()
endif()

# App icon generator (run manually or in CI): renders assets/icon-1024.png with
# the in-app vector logo so the branding is always consistent.
if(NL_BUILD_HARNESS)
  add_executable(nl_make_icon tools/make_icon.cpp src/gfx/Canvas.cpp src/gfx/Font.cpp
    src/ui/Icons.cpp src/ui/AppIcons.cpp src/ui/Theme.cpp src/ui/Widgets.cpp
    src/app/Model.cpp src/platform/Platform.cpp src/platform/Net.cpp src/core/Log.cpp)
  target_link_libraries(nl_make_icon PRIVATE SDL2::SDL2-static)
  if(WIN32)
    target_compile_definitions(nl_make_icon PRIVATE WINVER=0x0603 _WIN32_WINNT=0x0603)
    target_link_libraries(nl_make_icon PRIVATE winhttp shell32 advapi32 ole32)
  endif()
  target_include_directories(nl_make_icon PRIVATE src "${CMAKE_BINARY_DIR}/generated" third_party)
  target_compile_definitions(nl_make_icon PRIVATE NL_VERSION="${PROJECT_VERSION}")
endif()

# Headless interaction test: drives the real UI with simulated clicks.
option(NL_BUILD_TESTS "Build the headless UI interaction test" ON)
if(NL_BUILD_TESTS)
  add_executable(nl_ui_test tools/ui_test.cpp
    src/gfx/Canvas.cpp src/gfx/Font.cpp src/ui/Theme.cpp src/ui/Icons.cpp
  src/ui/AppIcons.cpp
    src/ui/Widgets.cpp src/ui/Chrome.cpp src/ui/Views.cpp src/ui/App.cpp
    src/app/Model.cpp src/app/DemoCatalog.cpp src/app/UpdateEngine.cpp src/app/Managers.cpp
    src/platform/Platform.cpp src/platform/Net.cpp src/core/Log.cpp)
  target_include_directories(nl_ui_test PRIVATE src "${CMAKE_BINARY_DIR}/generated" third_party)
  target_compile_definitions(nl_ui_test PRIVATE NL_VERSION="${PROJECT_VERSION}")
  target_link_libraries(nl_ui_test PRIVATE SDL2::SDL2-static)
  # The test only exercises the local update UI; link WinHTTP on Windows like
  # the app does (Platform.cpp calls it when self-updating).
  if(WIN32)
    target_compile_definitions(nl_ui_test PRIVATE WINVER=0x0603 _WIN32_WINNT=0x0603)
    target_link_libraries(nl_ui_test PRIVATE winhttp shell32 advapi32 ole32)
  endif()
  enable_testing()
  add_test(NAME ui_interaction COMMAND nl_ui_test)
endif()
