#!/usr/bin/env bash
set -euo pipefail

# Cross-compile standalone Windows x64 (win64) portable ZIP package from Linux using MinGW-w64.
# Requires: g++-mingw-w64-x86-64, cmake, ninja-build, zip.
# Output: ./dist/emu-atari-vbxe-0.4.0-win64.zip

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build-win64"
DIST_DIR="${ROOT_DIR}/dist"
mkdir -p "${DIST_DIR}"

IMGUI_ARG=""
if [[ -f "${ROOT_DIR}/build/_deps/imgui-src/imgui.cpp" ]]; then
  IMGUI_ARG="-DIMGUI_SOURCE_DIR=${ROOT_DIR}/build/_deps/imgui-src"
fi

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="${ROOT_DIR}/cmake/toolchain-win64-mingw.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF \
  -DENABLE_DEBUG_UI=ON \
  -DFETCH_SDL2=ON \
  ${IMGUI_ARG}

cmake --build "${BUILD_DIR}"
x86_64-w64-mingw32-strip "${BUILD_DIR}/emu_atari_vbxe.exe"
cpack --config "${BUILD_DIR}/CPackConfig.cmake" -B "${BUILD_DIR}/pkg"
cp "${BUILD_DIR}/pkg/"*win64.zip "${DIST_DIR}/"

ls -lh "${DIST_DIR}"/*win64.zip
