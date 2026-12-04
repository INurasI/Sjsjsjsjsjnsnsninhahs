# Entry point for Gradle's externalNativeBuild.
#
# Everything real lives in native/CMakeLists.txt; this file only pins the cache
# variables that must be set before the SDK's own CMakeLists run, and adjusts
# target names to what SDLActivity looks up from Java.

cmake_minimum_required(VERSION 3.22.1)
project(minininjas_android_jni LANGUAGES C CXX)

# Gradle drives the build; ccache keeps incremental CI runs cheap.
find_program(MINININJAS_CCACHE ccache)
if(MINININJAS_CCACHE)
    set(CMAKE_C_COMPILER_LAUNCHER "${MINININJAS_CCACHE}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${MINININJAS_CCACHE}")
endif()

get_filename_component(MINININJAS_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../.." ABSOLUTE)

set(MINININJAS_SDK "${MINININJAS_REPO_ROOT}/sdk")
if(NOT EXISTS "${MINININJAS_SDK}/thirdparty/sdl3/CMakeLists.txt")
    message(FATAL_ERROR
        "SDL3 is missing from ${MINININJAS_SDK}/thirdparty.\n"
        "Third-party sources are not committed (ADR-012). Run:\n"
        "  python3 tools/fetch_thirdparty.py")
endif()

set(REXGLUE_BUILD_CONFIG "Release")

add_subdirectory("${MINININJAS_REPO_ROOT}/native" "${CMAKE_CURRENT_BINARY_DIR}/native")

# SDLActivity calls System.loadLibrary("SDL3") in every build variant, but
# CMake appends a per-config postfix ("rd" for RelWithDebInfo) to shared
# library names. Pin it so Java always finds the file.
if(TARGET SDL3-shared)
    set_target_properties(SDL3-shared PROPERTIES
        OUTPUT_NAME "SDL3"
        DEBUG_POSTFIX ""
        RELEASE_POSTFIX ""
        RELWITHDEBINFO_POSTFIX ""
        MINSIZEREL_POSTFIX ""
    )
endif()

# The GPU plugin is loaded with dlopen("librexgpu-xenos.so") from the app's
# nativeLibraryDir (see system/gpu_plugin_loader.cpp). AGP packages shared
# libraries that are part of the build, but the plugin must be a dependency of
# something reachable or CMake may skip it in a partial build.
if(TARGET rexgpu-xenos AND TARGET main)
    add_dependencies(main rexgpu-xenos)
endif()

# The plugins libadrenotools opens by name from nativeLibraryDir. They are
# plain shared libraries with no consumers, so list them explicitly.
foreach(_adreno_hook main_hook file_redirect_hook gsl_alloc_hook hook_impl)
    if(TARGET ${_adreno_hook} AND TARGET main)
        add_dependencies(main ${_adreno_hook})
    endif()
endforeach()

# Android 15 devices use 16 KiB pages; every library we ship must say so.
foreach(_target main rexgpu-xenos rexruntime)
    if(TARGET ${_target})
        target_link_options(${_target} PRIVATE "-Wl,-z,max-page-size=16384")
    endif()
endforeach()
