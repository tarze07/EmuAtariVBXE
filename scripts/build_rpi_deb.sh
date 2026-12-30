#!/usr/bin/env bash
set -euo pipefail

# Build Debian 12 (Bookworm) .deb packages for Raspberry Pi (arm64, armhf) and Desktop Linux (amd64)
# using isolated per-architecture Docker builds (avoids multiarch -dev version conflicts).
# Usage: ./scripts/build_rpi_deb.sh [arm64|armhf|amd64|all]

TARGET_ARG="${1:-all}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST_DIR="${ROOT_DIR}/dist"
mkdir -p "${DIST_DIR}"

IMGUI_DIR=""
if [[ -f "${ROOT_DIR}/build/_deps/imgui-src/imgui.cpp" ]]; then
  IMGUI_DIR="${ROOT_DIR}/build/_deps/imgui-src"
else
  IMGUI_DIR="/tmp/emu-atari-vbxe-imgui-1.91.5"
  if [[ ! -f "${IMGUI_DIR}/imgui.cpp" ]]; then
    mkdir -p "${IMGUI_DIR}"
    curl -fSL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.5.tar.gz \
      | tar -xz -C "${IMGUI_DIR}" --strip-components=1
  fi
fi

build_arch() {
  local arch="$1"
  local extra_arch_cmd=""
  local pkgs=""
  local toolchain_arg=""

  case "${arch}" in
    arm64)
      extra_arch_cmd="dpkg --add-architecture arm64"
      pkgs="g++-aarch64-linux-gnu libsdl2-dev:arm64"
      toolchain_arg="-DCMAKE_TOOLCHAIN_FILE=/src/cmake/toolchain-rpi-arm64.cmake"
      ;;
    armhf)
      extra_arch_cmd="dpkg --add-architecture armhf"
      pkgs="g++-arm-linux-gnueabihf libsdl2-dev:armhf"
      toolchain_arg="-DCMAKE_TOOLCHAIN_FILE=/src/cmake/toolchain-rpi-armhf.cmake"
      ;;
    amd64)
      extra_arch_cmd="true"
      pkgs="g++ libsdl2-dev"
      toolchain_arg=""
      ;;
    *)
      echo "Unknown architecture: ${arch} (expected arm64, armhf, amd64, or all)" >&2
      exit 1
      ;;
  esac

  echo "=== Building Debian 12 (Bookworm) .deb for ${arch} ==="
  docker run --rm \
    -v "${ROOT_DIR}:/src" \
    -v "${IMGUI_DIR}:/imgui:ro" \
    -w /src \
    debian:bookworm \
    bash -euc "
      export DEBIAN_FRONTEND=noninteractive
      ${extra_arch_cmd}
      apt-get update -qq
      apt-get install -y -qq --no-install-recommends \
        cmake ninja-build pkg-config file dpkg-dev ${pkgs}
      cmake -S /src -B /tmp/build-${arch} -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_TESTING=OFF \
        -DENABLE_DEBUG_UI=ON \
        -DIMGUI_SOURCE_DIR=/imgui \
        -DCMAKE_INSTALL_PREFIX=/usr \
        ${toolchain_arg}
      cmake --build /tmp/build-${arch}
      cpack --config /tmp/build-${arch}/CPackConfig.cmake -B /tmp/pkg-${arch}
      cp /tmp/pkg-${arch}/*.deb /src/dist/
      chmod 644 /src/dist/*.deb
    "
}

if [[ "${TARGET_ARG}" == "all" ]]; then
  build_arch arm64
  build_arch armhf
  build_arch amd64
else
  build_arch "${TARGET_ARG}"
fi

ls -lh "${DIST_DIR}"/*.deb
