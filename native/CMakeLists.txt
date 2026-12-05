# Mini Ninjas — Android native build.
#
# Produces libmain.so: the statically recompiled game, the port's glue, and the
# ReXGlue runtime (SDK core, audio, input, Vulkan backend). SDL3 provides the
# window, input and audio device; the Java side is SDL's own SDLActivity.
#
# There is no emulator and no interpreter in this build. Guest PowerPC code was
# translated to AArch64 ahead of time by rexglue codegen; at run time the
# recompiled functions are called directly. The Xbox 360 GPU is likewise
# translated: rexgpu-xenos turns the game's command ring and shader microcode
# into Vulkan calls. That is why the APK runs at native speed on a phone
# instead of emulating an Xbox 360 (see docs/DECISIONS.md, ADR-013).
#
# Two build modes:
#   FULL  — generated/ holds the codegen output for default.xex. The game runs.
#   SMOKE — it does not. A stub PPCImageConfig is compiled instead, so the whole
#           native stack, the Java launcher and the APK packaging are still
#           exercised. The APK starts and explains that game data is missing.
#
# Normally invoked by scripts/build_android_native.sh, which sets up the NDK
# toolchain file and stages the produced .so files for Gradle.

cmake_minimum_required(VERSION 3.25)
project(minininjas_android LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT ANDROID)
  message(FATAL_ERROR "Mini Ninjas: this CMakeLists is for the Android NDK toolchain only")
endif()
if(NOT ANDROID_ABI MATCHES "arm64-v8a")
  message(FATAL_ERROR "Mini Ninjas: arm64-v8a is the only supported ABI (found ${ANDROID_ABI})")
endif()

# ─────────────────────────────────────────────────────────────────────────────
# Paths
# ─────────────────────────────────────────────────────────────────────────────
get_filename_component(MINININJAS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(MINININJAS_SDK "${MINININJAS_ROOT}/sdk")
set(MINININJAS_GENERATED "${MINININJAS_ROOT}/generated" CACHE PATH
    "Directory with the codegen output (sources.cmake, minininjas_init.h)")

if(NOT EXISTS "${MINININJAS_SDK}/include/rex/platform.h")
  message(FATAL_ERROR "ReXGlue SDK is missing at ${MINININJAS_SDK}")
endif()
if(NOT EXISTS "${MINININJAS_SDK}/thirdparty/sdl3/CMakeLists.txt")
  message(FATAL_ERROR
    "SDL3 is missing from ${MINININJAS_SDK}/thirdparty.\n"
    "Third-party sources are not committed (ADR-012). Run:\n"
    "  python3 tools/fetch_thirdparty.py")
endif()

# ─────────────────────────────────────────────────────────────────────────────
# Build mode
# ─────────────────────────────────────────────────────────────────────────────
if(EXISTS "${MINININJAS_GENERATED}/sources.cmake" AND
   EXISTS "${MINININJAS_GENERATED}/minininjas_init.h")
  set(MINININJAS_FULL_BUILD ON)
  set(MINININJAS_MODE "FULL (game playable)")
else()
  set(MINININJAS_FULL_BUILD OFF)
  set(MINININJAS_MODE "SMOKE (no game data)")
endif()
if(MINININJAS_FULL_BUILD)
  message(STATUS "Mini Ninjas: FULL build, generated code in ${MINININJAS_GENERATED}")
else()
  message(WARNING
    "Mini Ninjas: SMOKE build - no codegen output in ${MINININJAS_GENERATED}.\n"
    "The APK will start and show the launcher, but it cannot run the game.\n"
    "Put your own default.xex in game/ and run scripts/generate.sh to fix that.")
endif()

# ─────────────────────────────────────────────────────────────────────────────
# SDK
# ─────────────────────────────────────────────────────────────────────────────
# Vulkan only, no profilers: a phone is not the place for Tracy or perf
# counters, and both cost binary size and frame time.
set(REXGLUE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(REXGLUE_ENABLE_TRACY OFF CACHE BOOL "" FORCE)
set(REXGLUE_ENABLE_PERF_COUNTERS OFF CACHE BOOL "" FORCE)
set(REXGLUE_USE_VULKAN ON CACHE BOOL "" FORCE)
set(REXGLUE_USE_D3D12 OFF CACHE BOOL "" FORCE)
set(REXGLUE_BUILD_XENOS ON CACHE BOOL "" FORCE)
# The translated game is compiled without debug tables: they are tens of
# megabytes and a phone has no debugger attached.
set(REXGLUE_RECOMP_DEBUG_INFO "none" CACHE STRING "" FORCE)
# Pin the stamped version so the APK does not depend on the SDK's git state.
set(REXGLUE_VERSION_OVERRIDE "0.10.0-dev.android" CACHE STRING "" FORCE)

add_subdirectory("${MINININJAS_SDK}" "${CMAKE_BINARY_DIR}/rexglue-sdk")

# ─────────────────────────────────────────────────────────────────────────────
# Game code (generated, or a stub when there is none)
# ─────────────────────────────────────────────────────────────────────────────
set(MINININJAS_GUEST_TABLES)
set(GENERATED_SOURCES)
if(MINININJAS_FULL_BUILD)
  include("${MINININJAS_GENERATED}/sources.cmake")
  if(NOT GENERATED_SOURCES)
    message(FATAL_ERROR "Generated source list is empty in ${MINININJAS_GENERATED}")
  endif()
  # The init and registration tables are huge and run exactly once. Keep them
  # out of the precompiled header and out of LTO, as the Switch build does.
  set(MINININJAS_GUEST_TABLES
      "${MINININJAS_GENERATED}/minininjas_init.cpp"
      "${MINININJAS_GENERATED}/minininjas_register.cpp")
  list(REMOVE_ITEM GENERATED_SOURCES ${MINININJAS_GUEST_TABLES})
  set(MINININJAS_INCLUDE_GENERATED "${MINININJAS_GENERATED}")
  set(MINININJAS_PCH "${MINININJAS_GENERATED}/minininjas_pch.h")
else()
  # Smoke build: stand in for the two headers the port includes, so the SDK,
  # SDL3, the Vulkan backend and the launcher are all still compiled and
  # packaged. The image maps no guest functions: entering guest code fails
  # loudly instead of silently doing nothing.
  set(MINININJAS_STUB_DIR "${CMAKE_BINARY_DIR}/smoke")
  file(MAKE_DIRECTORY "${MINININJAS_STUB_DIR}")
  file(WRITE "${MINININJAS_STUB_DIR}/minininjas_init.h"
"// Mini Ninjas SMOKE build - generated by CMake, do not edit.
// Replaces the codegen header when no default.xex is available.
#pragma once

#include <rex/image_info.h>
#include <rex/ppc/context.h>

extern const rex::PPCImageInfo PPCImageConfig;
extern PPCFuncMapping PPCFuncMappings[];
")
  file(WRITE "${MINININJAS_STUB_DIR}/minininjas_init_stub.cpp"
"// Mini Ninjas SMOKE build - generated by CMake, do not edit.
//
// The header below must come first. A namespace-scope const object has internal
// linkage unless the name was declared extern beforehand, so without this
// include PPCImageConfig became a private _ZL14PPCImageConfig and the link
// failed with
//   ld.lld: error: undefined symbol: PPCImageConfig
// The generated minininjas_init.cpp includes its own header for the same
// reason, and that is also the only way the two builds stay identical.
#include \"minininjas_init.h\"

PPCFuncMapping PPCFuncMappings[] = {{0, nullptr}};

const rex::PPCImageInfo PPCImageConfig = {
    /*code_base=*/0x82000000,
    /*code_size=*/0x01000000,
    /*image_base=*/0x82000000,
    /*image_size=*/0x02000000,
    /*func_mappings=*/PPCFuncMappings,
};
")
  set(GENERATED_SOURCES "${MINININJAS_STUB_DIR}/minininjas_init_stub.cpp")
  set(MINININJAS_INCLUDE_GENERATED "${MINININJAS_STUB_DIR}")
endif()

# ─────────────────────────────────────────────────────────────────────────────
# The port
# ─────────────────────────────────────────────────────────────────────────────
# These four are platform code, not game code: the touch pad, the FPS counter
# and the frame-clock hook work identically in a smoke build, where they are the
# only way to tell the app is actually running frames. They do not include the
# generated PCH, which is why they can live outside the full-build block.
set(MINININJAS_PORT_SOURCES
    src/main.cpp
    src/minininjas_frame_clock.cpp
    src/minininjas_frame_limiter.cpp
    src/minininjas_gamepad.cpp
    src/minininjas_performance_hint.cpp
    src/minininjas_fps_counter.cpp
    src/minininjas_full_frame.cpp
    src/minininjas_gpu.cpp
    src/minininjas_profiles.cpp
    src/minininjas_settings.cpp)
if(MINININJAS_FULL_BUILD)
  # Handwritten replacements for hot generated functions plus the coroutine
  # bridge. They exist only to override codegen output, so a smoke build has
  # nothing for them to replace (and no minininjas_pch.h to include).
  list(APPEND MINININJAS_PORT_SOURCES
      src/minininjas_coroutines.cpp
      src/minininjas_native.cpp
      src/minininjas_worker_barrier.cpp)
endif()

# SDLActivity loads libmain.so and resolves SDL_main inside it, so the app is
# always a shared library on Android.
add_library(main SHARED
    ${MINININJAS_PORT_SOURCES}
    ${MINININJAS_GUEST_TABLES}
    ${GENERATED_SOURCES}
)

target_include_directories(main PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${MINININJAS_INCLUDE_GENERATED}"
)

target_compile_definitions(main PRIVATE REX_ANDROID_APP_ID="minininjas")
if(MINININJAS_FULL_BUILD)
  # Read by minininjas::android::FullBuild(), which the launcher queries to
  # decide between "Play" and an explanation.
  target_compile_definitions(main PRIVATE MINININJAS_FULL_BUILD=1)
endif()

# rexglue_configure_target adds SDL's SDL_main (windowed_app_main_sdl.cpp) and
# rex_app.cpp, sets REXGLUE_BUILD_CONFIG, and stages the GPU plugin next to the
# target. Without it the library has no entry point for SDLActivity to call.
rexglue_configure_target(main GPU_PLUGINS xenos)

# Only rex::runtime: it already contains rexcore / rexfilesystem / rexui /
# rexaudio / rexinput as OBJECT libraries (sdk/src/kernel/CMakeLists.txt).
# Linking rexui again would put a second copy of every UI object in the APK and
# fail the link on duplicate symbols. Its Android dependency (libandroid.so)
# comes through with it.
target_link_libraries(main PRIVATE rex::runtime)

# EGL and OpenGL ES, for the port's own GPU query (minininjas_gpu.cpp asks the
# driver what it is). rexui links them too, but PRIVATE, and PRIVATE does not
# travel: without these two the link fails with
#   ld.lld: error: undefined symbol: eglGetDisplay
# Both are system libraries that every Android device provides, so nothing has
# to be packaged for them.
target_link_libraries(main PRIVATE EGL GLESv3)

# rexruntime links rexui PRIVATE, so rexui's own dependencies do not propagate
# their include directories. Two of those are needed just to parse headers:
#   rex/ui/style.h        -> <imgui.h>          (also used directly by the FPS counter)
#   rex/ui/renderdoc_api.h -> <renderdoc_app.h>
# Both fail the same way:
#   sdk/include/rex/ui/style.h:18:10: fatal error: 'imgui.h' file not found
# Listing them explicitly states the dependency instead of discovering it one
# failed CI run at a time.
foreach(_rex_header_dep imgui renderdoc)
  if(TARGET ${_rex_header_dep})
    target_link_libraries(main PRIVATE ${_rex_header_dep})
  endif()
endforeach()

# Android 15+ runs on 16 KiB pages: every loadable segment has to be aligned so
# the loader does not refuse the library.
target_link_options(main PRIVATE "-Wl,-z,max-page-size=16384")

if(MINININJAS_FULL_BUILD)
  rexglue_apply_target_settings(main)

  # Guest code must not be reassociated: several generated functions rely on
  # the exact FP evaluation order of the original PowerPC code, and the
  # handwritten VMX replacements assume the same contract.
  target_compile_options(main PRIVATE -ffp-contract=off -fno-strict-aliasing)
  set_source_files_properties(${MINININJAS_GUEST_TABLES} PROPERTIES
      COMPILE_OPTIONS "-O1;-g0" SKIP_PRECOMPILE_HEADERS ON)
  set_source_files_properties(src/minininjas_native.cpp PROPERTIES
      COMPILE_OPTIONS "-fno-strict-aliasing;-ffp-contract=off")

  target_precompile_headers(main PRIVATE "${MINININJAS_PCH}")

  # ThinLTO over ~200 translated translation units and the port: the game is
  # one big hot loop, and cross-TU inlining is worth the link time.
  include(CheckIPOSupported)
  check_ipo_supported(RESULT MINININJAS_IPO_OK OUTPUT MINININJAS_IPO_ERR LANGUAGES C CXX)
  if(MINININJAS_IPO_OK)
    set_target_properties(main PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    target_link_options(main PRIVATE "-Wl,--gc-sections" "-Wl,--icf=safe")
  else()
    message(WARNING "Mini Ninjas: LTO unavailable (${MINININJAS_IPO_ERR}); building without it")
  endif()
endif()

set_target_properties(main PROPERTIES
    OUTPUT_NAME "main"
    # SDLActivity reaches Java_org_libsdl_app_SDLActivity_* and SDL_main
    # through this library; hiding C++ symbols would take the JNI entry points
    # with them.
    CXX_VISIBILITY_PRESET default
    VISIBILITY_INLINES_HIDDEN FALSE
)

message(STATUS "===========================================")
message(STATUS "Mini Ninjas Android")
message(STATUS "  Mode:     ${MINININJAS_MODE}")
message(STATUS "  ABI:      ${ANDROID_ABI}")
message(STATUS "  Platform: ${ANDROID_PLATFORM}")
message(STATUS "  SDK:      ${MINININJAS_SDK}")
message(STATUS "===========================================")
