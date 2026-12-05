#!/usr/bin/env bash
# Builds the Android native libraries and packages the APK.
#
# Requirements: JDK 17+, Android SDK with build-tools 35+, NDK 27.2.12479018
# (or set ANDROID_NDK_HOME), CMake 3.25+ in the SDK, Ninja, python3, git.
#
# Two modes, chosen automatically:
#   FULL  — generated/ holds codegen output for default.xex.
#   SMOKE — it does not. The APK builds and starts, but cannot run the game.
#           This is what CI builds, and it is the normal first build after a
#           clone (game data is never committed).
#
# Usage:
#   scripts/build_android_native.sh                # assembleRelease
#   scripts/build_android_native.sh --debug        # assembleDebug
#   scripts/build_android_native.sh --native-only  # stop before Gradle
#
# Environment:
#   ANDROID_HOME / ANDROID_SDK_ROOT   SDK location
#   ANDROID_NDK_HOME                  NDK location (else $ANDROID_HOME/ndk/<ver>)
#   MINININJAS_CCACHE=1               use ccache if available
#   MINININJAS_JOBS                   parallel jobs (default: nproc)
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$repo_root"

variant=release
native_only=0
for arg in "$@"; do
  case "$arg" in
    --debug) variant=debug ;;
    --release) variant=release ;;
    --native-only) native_only=1 ;;
    -h|--help) sed -n '2,26p' "$0"; exit 0 ;;
    *) echo "unknown option: $arg" >&2; exit 2 ;;
  esac
done

log() { printf '\033[1m[minininjas]\033[0m %s\n' "$*"; }
die() { printf '\033[1;31m[minininjas] %s\033[0m\n' "$*" >&2; exit 1; }

# ── Toolchain ────────────────────────────────────────────────────────────────
if [ -z "${ANDROID_HOME:-}" ] && [ -d "$HOME/Android/Sdk" ]; then
  ANDROID_HOME="$HOME/Android/Sdk"
fi
if [ -z "${ANDROID_SDK_ROOT:-}" ] && [ -n "${ANDROID_HOME:-}" ]; then
  ANDROID_SDK_ROOT="$ANDROID_HOME"
fi
[ -n "${ANDROID_SDK_ROOT:-}" ] || die "ANDROID_HOME is not set"
export ANDROID_HOME="$ANDROID_SDK_ROOT"

ndk_version=27.2.12479018
if [ -z "${ANDROID_NDK_HOME:-}" ]; then
  for candidate in "$ANDROID_SDK_ROOT/ndk/$ndk_version" "$ANDROID_SDK_ROOT/ndk-bundle"; do
    [ -d "$candidate" ] && ANDROID_NDK_HOME="$candidate" && break
  done
fi
[ -n "${ANDROID_NDK_HOME:-}" ] && [ -d "$ANDROID_NDK_HOME" ] \
  || die "NDK $ndk_version not found. Install it with: sdkmanager 'ndk;$ndk_version'"

command -v cmake >/dev/null || die "cmake is not on PATH"

# The GitHub runner has 4 cores and 16 GB, and the SDK's 823 translation units
# include some very heavy Vulkan/graphics files. Four parallel clang processes
# can exceed that: the log ended mid-compile with no error line at all, which is
# what a killed process looks like. Two is still fast and leaves headroom.
default_jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)
if [ "$default_jobs" -gt 2 ]; then
  default_jobs=2
fi
jobs=${MINININJAS_JOBS:-$default_jobs}

# ── Third-party sources ──────────────────────────────────────────────────────
# sdk/thirdparty is not committed (ADR-012): 19 992 files of FFmpeg, SDL3,
# Vulkan-Headers, glslang and friends. The script is idempotent, so this is a
# no-op after the first run.
if [ ! -f sdk/thirdparty/sdl3/CMakeLists.txt ] || [ ! -d sdk/thirdparty/FFmpeg ]; then
  log "fetching third-party sources (first run: ~1 GB, several minutes)"
  python3 tools/fetch_thirdparty.py
fi

# ── Game data ────────────────────────────────────────────────────────────────
mode=SMOKE
if [ -f generated/sources.cmake ] && [ -f generated/minininjas_init.h ]; then
  mode=FULL
fi
log "build mode: $mode"
if [ "$mode" = SMOKE ]; then
  log "no generated/ output: the APK will build and start but cannot run the game"
  log "put your own default.xex in game/ and run scripts/generate.sh to fix that"
fi

# ── Native build ─────────────────────────────────────────────────────────────
build_type=Release
[ "$variant" = debug ] && build_type=Debug

build_dir="build/android-arm64-$variant"
cmake_args=(
  -S android/app/src/main/cpp
  -B "$build_dir"
  -G Ninja
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake"
  -DANDROID_ABI=arm64-v8a
  -DANDROID_PLATFORM=android-26
  -DANDROID_STL=c++_shared
  -DCMAKE_BUILD_TYPE="$build_type"
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
)
if [ "${MINININJAS_CCACHE:-0}" = 1 ] && command -v ccache >/dev/null; then
  cmake_args+=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
fi

log "configuring ($build_type, arm64-v8a, API 26)"
cmake "${cmake_args[@]}"

log "building with $jobs jobs"
# If the build dies without printing an error, the process was almost certainly
# killed (the OOM killer says nothing useful through ninja). Record what the
# machine looked like, so the log itself tells the two cases apart.
log "memory: $(free -m 2>/dev/null | awk '/^Mem:/{print $2" MB total, "$7" MB available"}')"
build_status=0
set +e
cmake --build "$build_dir" --parallel "$jobs"
build_status=$?
set -e
if [ "$build_status" -ne 0 ]; then
  log "native build FAILED with status $build_status"
  log "memory after failure: $(free -m 2>/dev/null | awk '/^Mem:/{print $2" MB total, "$7" MB available"}')"
  dmesg 2>/dev/null | grep -i "killed process" | tail -3 || true
  exit "$build_status"
fi

# ── Package ──────────────────────────────────────────────────────────────────
if [ "$native_only" = 1 ]; then
  log "native build finished: $build_dir"
  exit 0
fi

[ -x android/gradlew ] || die "android/gradlew is missing"

# AGP packages whatever CMake writes into its own jniLibs directory; we build
# out of tree, so stage the .so files where Gradle looks for them.
jni_dir=android/app/src/main/jniLibs/arm64-v8a
rm -rf "$jni_dir"
mkdir -p "$jni_dir"
shopt -s nullglob
staged=0
# Our own targets are written into the build tree, but the SDK's are not:
# sdk/CMakeLists.txt redirects CMAKE_LIBRARY_OUTPUT_DIRECTORY to
# sdk/out/<platform> from inside its own scope, so SDL3 lands there and not in
# build/. Scanning only the build tree packaged libmain.so and the GPU plugin
# and silently dropped libSDL3.so, which is why the APK verify step complained
# about a library that had in fact been built.
for so in "$build_dir"/*/*.so "$build_dir"/*/*/*.so \
          sdk/out/*/*.so sdk/out/*/*/*.so; do
  cp -f "$so" "$jni_dir/"
  staged=$((staged + 1))
done
shopt -u nullglob
[ "$staged" -gt 0 ] || die "no .so files were produced in $build_dir"
log "staged $staged native libraries in $jni_dir"

# CMake does not build the C++ runtime: with -DANDROID_STL=c++_shared the NDK
# supplies it, and it has to be packaged next to the libraries that link it.
# Nothing in the project copied it, so the APK was missing libc++_shared.so
# and would have failed to start on a device.
# The sysroot path differs between NDK releases (the aarch64-linux-android
# triple moved), so search for the file rather than hardcoding where it lives.
cxx_shared=$(find "$ANDROID_NDK_HOME" -name libc++_shared.so -path "*aarch64*" 2>/dev/null | head -n 1)
[ -n "$cxx_shared" ] || cxx_shared=$(find "$ANDROID_NDK_HOME" -name libc++_shared.so 2>/dev/null | head -n 1)
[ -n "$cxx_shared" ] || die "libc++_shared.so not found anywhere in $ANDROID_NDK_HOME"
cp -f "$cxx_shared" "$jni_dir/"
log "staged $(basename "$cxx_shared") from the NDK"

log "packaging (assemble${variant^})"
# Gradle downloads its plugins and dependencies while it configures the
# project, so a runner whose network stumbles fails the whole build with
# "Could not resolve all artifacts for configuration ':classpath'" - a fault
# of the network, not of the project. The native libraries are already built
# at this point, so retrying Gradle is cheap; failing the run would throw
# away an hour of compilation.
gradle_attempt=0
while : ; do
  gradle_attempt=$((gradle_attempt + 1))
  if (cd android && ./gradlew --no-daemon "assemble${variant^}"); then
    break
  fi
  if [ "$gradle_attempt" -ge 3 ]; then
    die "Gradle packaging failed after $gradle_attempt attempts"
  fi
  log "Gradle packaging failed (attempt $gradle_attempt) - retrying in 30s"
  sleep 30
done

# AGP names the file app-<variant>.apk when a signing config applies and
# app-<variant>-unsigned.apk when none does. Both are useful (an unsigned APK
# can be signed and installed by hand), so accept either instead of demanding
# the signed name.
apk=$(find "android/app/build/outputs/apk/$variant" -name '*.apk' -type f 2>/dev/null | head -n 1)
[ -n "$apk" ] || die "APK was not produced under android/app/build/outputs/apk/$variant"
case "$apk" in
  *unsigned.apk)
    log "APK is UNSIGNED (no signing config): $repo_root/$apk"
    log "install with: apksigner sign --ks <your.jks> $apk"
    ;;
  *)
    log "APK: $repo_root/$apk"
    ;;
esac
