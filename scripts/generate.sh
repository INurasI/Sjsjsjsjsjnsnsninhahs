#!/usr/bin/env bash
# Runs ReXGlue codegen for Mini Ninjas on a desktop host.
#
# The recompiler is a host program (it reads default.xex and emits C++); it
# cannot run inside the Android build. So this is a separate, one-time step that
# needs a desktop toolchain (Linux/macOS/Windows, clang or MSVC), *not* the NDK.
#
# Input:  game/default.xex (your own Xbox 360 disc, never committed)
# Output: generated/  (sources.cmake, minininjas_init.h, minininjas_*.cpp ...)
#
# Usage:
#   scripts/generate.sh                     # incremental
#   scripts/generate.sh --clean             # wipe generated/ and build/ first
#   REXGLUE_BIN=/path/to/rexglue scripts/generate.sh   # reuse a prebuilt tool
set -euo pipefail

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$repo_root"

XEX_SHA256=2747afb17badc9832ca6fbc8d06ddb309b23205410902180b525a5373c8bdce6
XEX_SIZE=7712768

log() { printf '\033[1m[minininjas]\033[0m %s\n' "$*"; }
die() { printf '\033[1;31m[minininjas] %s\033[0m\n' "$*" >&2; exit 1; }

clean=0
[ "${1:-}" = --clean ] && clean=1

if [ ! -f game/default.xex ]; then
  # A fresh checkout has no game data. If an archive is at hand, import it now
  # instead of failing with a message the user has to act on separately.
  die "game/default.xex is missing.

Import your own copy first:
  scripts/import_game.sh ~/Downloads/Данные.7z.001
  (or put an extracted default.xex + scenes/, movies/, audio/ into game/)

If the archive will not open: docs/IMPORT_GAME.md"
fi
size=$(wc -c < game/default.xex | tr -d ' ')
[ "$size" = "$XEX_SIZE" ] || die "default.xex is $size bytes, expected $XEX_SIZE. Wrong disc or wrong version?"

log "verifying default.xex"
if command -v sha256sum >/dev/null; then
  actual=$(sha256sum game/default.xex | cut -d' ' -f1)
else
  actual=$(shasum -a 256 game/default.xex | cut -d' ' -f1)
fi
[ "$actual" = "$XEX_SHA256" ] || die "default.xex has the wrong hash:
  got      $actual
  expected $XEX_SHA256
This port is compiled for one specific executable revision (Title ID 534307E4)."
log "hash ok"

# ── Third-party sources ──────────────────────────────────────────────────────
if [ ! -f sdk/thirdparty/tomlplusplus/CMakeLists.txt ] && [ ! -d sdk/thirdparty/tomlplusplus ]; then
  log "fetching third-party sources"
  python3 tools/fetch_thirdparty.py
fi

# ── Codegen tool ─────────────────────────────────────────────────────────────
if [ -n "${REXGLUE_BIN:-}" ]; then
  rexglue=$REXGLUE_BIN
  log "using prebuilt rexglue: $rexglue"
else
  tool_build=build/host-codegen
  if [ "$clean" = 1 ]; then
    rm -rf generated "$tool_build"
  fi
  log "building the host rexglue tool (first run compiles the SDK, ~10-20 min)"

  # The code generator is a console program. On a desktop with X11/Wayland and
  # audio development packages it builds against them; on a bare container or a
  # CI runner those packages do not exist. REXGLUE_HOST_TOOLS_ONLY keeps SDL in
  # console mode and makes rexruntime static, so the tool has one allocator
  # instead of two. Two libc++ copies gave 'double free or corruption'.
  # Decide by whether the *build* can work, not by one directory: a default
  # GitHub runner has /usr/include/X11 but no wayland-client or dbus headers,
  # and SDL needs all of them at once. Every header below is required by the
  # desktop path, so any missing one means the headless path is the right one.
  host_tools_only=OFF
  if [ "${REXGLUE_FORCE_HEADLESS:-0}" = 1 ]; then
    host_tools_only=ON
  else
    for header in /usr/include/X11/Xlib-xcb.h /usr/include/wayland-client.h \
                  /usr/include/dbus-1.0/dbus/dbus.h /usr/include/alsa/asoundlib.h; do
      if [ ! -f "$header" ]; then
        host_tools_only=ON
        break
      fi
    done
  fi
  log "host tools only: $host_tools_only"

  cmake -S sdk -B "$tool_build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DREXGLUE_BUILD_TESTS=OFF -DREXGLUE_ENABLE_TRACY=OFF \
        -DREXGLUE_HOST_TOOLS_ONLY="$host_tools_only"
  cmake --build "$tool_build" --target rexglue --parallel "$(getconf _NPROCESSORS_ONLN || echo 4)"
  # The SDK's install rule puts the executable under sdk/out/<platform>/ rather
  # than the build tree, so look there first and only then inside the build dir.
  rexglue=$(find sdk/out "$tool_build" -type f -name 'rexglue' -perm -u+x 2>/dev/null | head -n 1)
  [ -n "$rexglue" ] || die "the rexglue tool was not produced (looked in sdk/out and $tool_build)"
fi

# ── Codegen ──────────────────────────────────────────────────────────────────
# generated/ is ignored by git: it is derived from a file we must not commit.
mkdir -p generated
log "running codegen (this takes a few minutes for a 7.7 MB executable)"
"$rexglue" codegen native/minininjas.toml

[ -f generated/sources.cmake ] || die "codegen produced no sources.cmake"
generated_count=$(grep -c '\.cpp' generated/sources.cmake || true)
log "generated $generated_count translation units in generated/"

# ── Post-processing ──────────────────────────────────────────────────────────
if [ -f native/tools/patch_coroutines.py ]; then
  log "patching coroutine sites"
  python3 native/tools/patch_coroutines.py generated
fi

log "done. Build the APK with: scripts/build_android_native.sh"