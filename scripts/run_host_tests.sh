#!/usr/bin/env bash
# Builds and runs the host tests of the port's platform-independent logic.
#
# The tests need a C++ compiler and CMake. They do not need the NDK, the
# Android SDK, the game data or a device.
#
# Usage: scripts/run_host_tests.sh [build directory]

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${1:-${root}/build/host-tests}"

cmake -S "${root}/native/tests" -B "${build}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${build}" --parallel
ctest --test-dir "${build}" --output-on-failure

# The disc image reader is a script, so it is tested by running it.
python3 "${root}/scripts/tests/test_inspect_xdvdfs.py"
