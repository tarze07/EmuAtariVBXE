#!/usr/bin/env bash
set -euo pipefail

# Build Debian 12 (Bookworm) .deb packages for Raspberry Pi (arm64, armhf) and Desktop Linux (amd64)
# using Docker multiarch cross-compilation at native x86_64 speed.
# Output packages are placed in ./dist/

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST_DIR="${ROOT_DIR}/dist"
mkdir -p "${DIST_DIR}"

# Reuse host-cached Dear ImGui if available, else download on host before entering Docker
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

# Build reusable local Docker cross-builder image (cached across runs!)
BUILDER_IMAGE="emu-atari-vbxe-deb-builder:bookworm"
if ! docker image inspect "${BUILDER_IMAGE}" >/dev/null 2>&1; then
  docker build -t "${BUILDER_IMAGE}" - <<'EOF'
FROM debian:bookworm
ENV DEBIAN_FRONTEND=noninteractive
RUN dpkg --add-architecture arm64 \
 && dpkg --add-architecture armhf \
 && apt-get update -qq \
 && apt-get install -y -qq --no-install-recommends \
      cmake ninja-build pkg-config file dpkg-dev \
      g++ g++-aarch64-linux-gnu g++-arm-linux-gnueabihf \
      libsdl2-dev libsdl2-dev:arm64 libsdl2-dev:armhf \
 && rm -rf /var/lib/apt/lists/*
EOF
fi

docker run --rm \
  -v "${ROOT_DIR}:/src" \
  -v "${IMGUI_DIR}:/imgui:ro" \
  -w /src \
  "${BUILDER_IMAGE}" \
  bash -euc '
    build_target() {
      local arch="$1"
      local toolchain_arg="$2"
      local bdir="/tmp/build-${arch}"
      echo "=== Building Debian 12 (Bookworm) .deb for ${arch} ==="
      cmake -S /src -B "${bdir}" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_TESTING=OFF \
        -DENABLE_DEBUG_UI=ON \
        -DIMGUI_SOURCE_DIR=/imgui \
        -DCMAKE_INSTALL_PREFIX=/usr \
        ${toolchain_arg}
      cmake --build "${bdir}"
      cpack --config "${bdir}/CPackConfig.cmake" -B "/tmp/pkg-${arch}"
      cp "/tmp/pkg-${arch}"/*.deb /src/dist/
    }

    build_target arm64 "-DCMAKE_TOOLCHAIN_FILE=/src/cmake/toolchain-rpi-arm64.cmake"
    build_target armhf "-DCMAKE_TOOLCHAIN_FILE=/src/cmake/toolchain-rpi-armhf.cmake"
    build_target amd64 ""

    # Fix ownership/permissions of generated .deb files when running under non-root host user
    chmod 644 /src/dist/*.deb
    ls -lh /src/dist/*.deb
  '
