#!/bin/sh
set -eu

backend="vendor/komi-tube/vendor/tilefinch/src/media_backend_psp_swdec.c"
hls="vendor/komi-tube/vendor/tilefinch/src/psp_media_hls.c"

python3 - "$backend" "$hls" <<'PY'
from pathlib import Path
import sys

backend = Path(sys.argv[1])
hls = Path(sys.argv[2])

def replace_once(path, old, new):
    source = path.read_text()
    count = source.count(old)
    if count != 1:
        raise SystemExit(f"{path}: expected exactly one occurrence of {old!r}, found {count}")
    path.write_text(source.replace(old, new, 1))

replace_once(backend, "#define SWDEC_MAX_WIDTH 432u", "#define SWDEC_MAX_WIDTH 640u")
replace_once(backend, "#define SWDEC_MAX_HEIGHT 240u", "#define SWDEC_MAX_HEIGHT 360u")
replace_once(
    backend,
    '"software H.264 is limited to 432x240"',
    '"software H.264 is limited to 640x360"',
)
replace_once(
    hls,
    "playlist, 432u, 240u, 240u,",
    "playlist, 640u, 360u, 360u,",
)
replace_once(
    hls,
    '"HLS master has no compatible 240p AVC "',
    '"HLS master has no compatible 360p AVC "',
)
print("PSP H.264 admission and HLS selection raised to 640x360.")
PY
