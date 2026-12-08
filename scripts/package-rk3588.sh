#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build/rk3588-release}"
OUT="${OUT:-$ROOT/package/multi-camera-detect}"
ZOO="${RKNN_MODEL_ZOO:-/home/lps/rknn-deploy/src/rknn_model_zoo-1.6.0}"
MODEL="${RKNN_MODEL:-$ZOO/examples/yolov5/model/yolov5n.rknn}"

test -x "$BUILD_DIR/multi_camera_detect" || {
    echo "请先执行build-rk3588.sh" >&2
    exit 1
}

rm -rf "$OUT"
mkdir -p "$OUT/lib" "$OUT/model" "$OUT/config"
cp "$BUILD_DIR/multi_camera_detect" "$OUT/"
cp "$MODEL" "$OUT/model/yolov5n.rknn"
cp "$ZOO/examples/yolov5/model/coco_80_labels_list.txt" "$OUT/model/"
cp "$ZOO/3rdparty/rknpu2/Linux/aarch64/librknnrt.so" "$OUT/lib/"
cp "$ZOO/3rdparty/librga/Linux/aarch64/librga.so" "$OUT/lib/"
cp "$ROOT/config/app.ini" "$OUT/config/"

cat >"$OUT/run.sh" <<'EOF'
#!/usr/bin/env bash
cd "$(dirname "$0")"
export LD_LIBRARY_PATH="$PWD/lib:${LD_LIBRARY_PATH:-}"
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-eglfs}"
exec ./multi_camera_detect config/app.ini
EOF
chmod +x "$OUT/run.sh" "$OUT/multi_camera_detect"

tar -C "$(dirname "$OUT")" \
    -czf "$ROOT/package/multi-camera-detect-rk3588.tar.gz" \
    "$(basename "$OUT")"
echo "已生成: $ROOT/package/multi-camera-detect-rk3588.tar.gz"

