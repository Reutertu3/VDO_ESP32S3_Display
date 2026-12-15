#!/bin/sh
# Make the README screenshots from the real dashboard code.
# Requirements: gcc, python3 with Pillow, and LVGL in managed_components/
# (run "idf.py build" one time to download LVGL).
# Usage (from the project folder): tools/screenshots/build.sh
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
LVGL="$ROOT/managed_components/lvgl__lvgl"
OUT="$ROOT/build/screenshots"
mkdir -p "$OUT"

gcc -O1 -w -DCALIB_HOST_TEST -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE \
    -I"$ROOT/tools/screenshots" -I"$ROOT/tools/screenshots/stubs" -I"$LVGL" -I"$ROOT/main" -I"$ROOT/main/ui" \
    "$ROOT/tools/screenshots/screenshot.c" "$ROOT/main/dashboard.c" "$ROOT/main/infomenu.c" "$ROOT/main/calib.c" "$ROOT"/main/ui/*.c \
    $(find "$LVGL/src" -name '*.c') -lm -o "$OUT/screenshot"

"$OUT/screenshot" "$OUT"
python3 - "$OUT" "$ROOT/docs/images" <<'PY'
import sys, glob, os
from PIL import Image
src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)
for f in sorted(glob.glob(os.path.join(src, "*.ppm"))):
    out = os.path.join(dst, os.path.basename(f)[:-4] + ".png")
    Image.open(f).save(out, optimize=True)
    print("Wrote", out)
PY
