#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEVICE=""
RUNTIME_DIR="${DEVICE_RUNTIME_DIR:-}"
BUILD_DIR=""
CLEAN=0
SDK_ROOT=""
TOOLCHAIN="${CMAKE_TOOLCHAIN_FILE:-${OE_CMAKE_TOOLCHAIN_FILE:-}}"

usage() {
  printf '%s\n' \
    'Usage: ./build.sh <a1000|c1200|-A1000|-C1200> [--runtime-dir <runtime-dir>] [--build-dir <dir>] [--clean]' \
    'Runtime directory must contain include/bsnn.h and lib(64)/libbsnnrt.so (defaults to ./usr).' \
    'Build output: build-<platform>/stdc -> ../prebuild/stdc-<a1000|c1200>.'
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    -A1000|a1000|A1000) DEVICE=A1000B; PLATFORM_TAG=a1000; shift ;;
    -C1200|c1200|C1200) DEVICE=C1200; PLATFORM_TAG=c1200; shift ;;
    -D|--runtime-dir)
      [[ $# -ge 2 && -n "$2" ]] || { usage >&2; exit 2; }
      RUNTIME_DIR="$2"; shift 2 ;;
    --build-dir)
      [[ $# -ge 2 && -n "$2" ]] || { usage >&2; exit 2; }
      BUILD_DIR="$2"; shift 2 ;;
    --clean) CLEAN=1; shift ;;
    -DDEVICE_RUNTIME_DIR=*) RUNTIME_DIR="${1#*=}"; shift ;;
    -h|--help) usage; exit 0 ;;
    *) printf 'Unsupported option: %s\n' "$1" >&2; usage >&2; exit 2 ;;
  esac
done

[[ -n "$DEVICE" ]] || { usage >&2; exit 2; }
if [[ -n "${BST_SDK_ROOT:-}" ]]; then
  SDK_ROOT="${BST_SDK_ROOT}"
elif [[ "$DEVICE" == "A1000B" ]]; then
  for candidate in /opt/bstos/a1000b-jammy-arm64-sdk /opt/bstos/linux-23 /opt/bstos/*-jammy-arm64-sdk; do
    if [[ -d "$candidate" ]]; then SDK_ROOT="$candidate"; break; fi
  done
  SDK_ROOT="${SDK_ROOT:-/opt/bstos/linux-23}"
else
  for candidate in /opt/bstos/c1200-jammy-arm64-sdk /opt/bstos/linux-25 /opt/bstos/*-jammy-arm64-sdk; do
    if [[ -d "$candidate" ]]; then SDK_ROOT="$candidate"; break; fi
  done
  SDK_ROOT="${SDK_ROOT:-/opt/bstos/linux-25}"
fi
BUILD_DIR="${BUILD_DIR:-${SCRIPT_DIR}/build-${DEVICE}}"
if [[ -z "$RUNTIME_DIR" && -f "${SCRIPT_DIR}/usr/include/bsnn.h" ]]; then
  RUNTIME_DIR="${SCRIPT_DIR}/usr"
fi
if [[ -f "${RUNTIME_DIR}/usr/include/bsnn.h" ]]; then
  RUNTIME_ROOT="${RUNTIME_DIR}/usr"
else
  RUNTIME_ROOT="$RUNTIME_DIR"
fi
[[ -f "${RUNTIME_ROOT}/include/bsnn.h" && ( -f "${RUNTIME_ROOT}/lib/libbsnnrt.so" || -f "${RUNTIME_ROOT}/lib64/libbsnnrt.so" ) ]] || {
  printf 'Runtime directory must contain include/bsnn.h and lib(64)/libbsnnrt.so: %s\n' "$RUNTIME_DIR" >&2; exit 1;
}

ENV_SETUP=""
for candidate in "${SDK_ROOT}/environment-setup-sdk" "${SDK_ROOT}/environment-setup-aarch64-bst-linux"; do
  if [[ -f "$candidate" ]]; then ENV_SETUP="$candidate"; break; fi
done
[[ -n "$ENV_SETUP" ]] || {
  printf 'SDK environment not found under: %s\n' "$SDK_ROOT" >&2; exit 1;
}
printf '[Info] Using SDK: %s\n' "$SDK_ROOT"

set +e
set +u
set +o pipefail
if [[ -f "${SDK_ROOT}/environment-setup-initial" ]]; then
  source "${SDK_ROOT}/environment-setup-initial"
fi
source "$ENV_SETUP"
set -e
set -u
set -o pipefail

if [[ -z "$TOOLCHAIN" ]]; then
  TOOLCHAIN="${CMAKE_TOOLCHAIN_FILE:-${OE_CMAKE_TOOLCHAIN_FILE:-}}"
fi
if [[ -z "$TOOLCHAIN" ]]; then
  for candidate in \
    "${SDK_ROOT}/ToolchainConfig.cmake" \
    "${SDK_ROOT}/sysroots/x86_64-bstsdk-linux/usr/share/cmake/OEToolchainConfig.cmake"; do
    if [[ -f "$candidate" ]]; then TOOLCHAIN="$candidate"; break; fi
  done
fi
[[ -f "$TOOLCHAIN" && -n "${SDKTARGETSYSROOT:-${OECORE_TARGET_SYSROOT:-}}" ]] || {
  printf 'SDK toolchain or target sysroot is unavailable under: %s\n' "$SDK_ROOT" >&2; exit 1;
}
TARGET_SYSROOT="${SDKTARGETSYSROOT:-${OECORE_TARGET_SYSROOT}}"
OPENCV_DIR="${OpenCV_DIR:-}"
if [[ -z "$OPENCV_DIR" ]]; then
  for candidate in \
    "${TARGET_SYSROOT}/usr/share/OpenCV" \
    "${TARGET_SYSROOT}/usr/lib/aarch64-linux-gnu/cmake/opencv4" \
    "${TARGET_SYSROOT}/usr/lib/cmake/opencv4"; do
    if [[ -f "${candidate}/OpenCVConfig.cmake" ]]; then OPENCV_DIR="$candidate"; break; fi
  done
fi
[[ -n "$OPENCV_DIR" ]] || { printf 'OpenCVConfig.cmake not found in SDK sysroot.\n' >&2; exit 1; }

if [[ "$CLEAN" -eq 1 && -d "$BUILD_DIR" ]]; then
  rm -rf "$BUILD_DIR"
fi

cmake -S "$SCRIPT_DIR" -B "$BUILD_DIR" \
  -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
  -DDEVICE="$DEVICE" \
  -DDEVICE_RUNTIME_DIR="$(cd "$RUNTIME_ROOT" && pwd)" \
  -DOpenCV_DIR="$OPENCV_DIR" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" -j"$(nproc 2>/dev/null || echo 4)"
PREBUILD_DIR="${SCRIPT_DIR}/../prebuild"
mkdir -p "$PREBUILD_DIR"
cp -f "${BUILD_DIR}/stdc" "${PREBUILD_DIR}/stdc-${PLATFORM_TAG}"
chmod +x "${PREBUILD_DIR}/stdc-${PLATFORM_TAG}"
printf 'Built: %s/stdc -> %s/stdc-%s\n' "$BUILD_DIR" "$PREBUILD_DIR" "$PLATFORM_TAG"
