#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build/rk3588-release}"
QMAKE="${QMAKE:-/home/lps/buildroot/output/rockchip_rk3588/host/bin/qmake}"
GCC_PREFIX="${GCC_PREFIX:-/home/lps/RK3588-SDK/source/prebuilts/gcc/linux-x86/aarch64/gcc-arm-10.3-2021.07-x86_64-aarch64-none-linux-gnu/bin/aarch64-none-linux-gnu}"
export RKNN_MODEL_ZOO="${RKNN_MODEL_ZOO:-/home/lps/rknn-deploy/src/rknn_model_zoo-1.6.0}"

test -x "$QMAKE" || { echo "qmake不存在: $QMAKE" >&2; exit 1; }
test -x "${GCC_PREFIX}-g++" || { echo "交叉编译器不存在" >&2; exit 1; }
test -f "$RKNN_MODEL_ZOO/examples/yolov5/cpp/rknpu2/yolov5.cc" || {
    echo "RKNN Model Zoo不存在: $RKNN_MODEL_ZOO" >&2
    exit 1
}

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"
"$QMAKE" "$ROOT/MultiCameraDetect.pro" \
    QMAKE_CC="${GCC_PREFIX}-gcc" \
    QMAKE_CXX="${GCC_PREFIX}-g++" \
    QMAKE_LINK="${GCC_PREFIX}-g++" \
    QMAKE_AR="${GCC_PREFIX}-ar cqs" \
    QMAKE_STRIP="${GCC_PREFIX}-strip"
make -j"$(nproc)"
file "$BUILD_DIR/multi_camera_detect"

