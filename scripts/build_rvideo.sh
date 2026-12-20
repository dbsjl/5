#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
UPSTREAM="$ROOT/vendor/komi-tube"
PROJECT_ROOT="$UPSTREAM"
export PROJECT_ROOT
. "$UPSTREAM/scripts/env.sh"
cd "$UPSTREAM"
cmake --preset psp -DPython3_EXECUTABLE="$UPSTREAM/.venv/bin/python" \
  -DCMAKE_AR="$PSPDEV/bin/psp-ar" -DCMAKE_RANLIB="$PSPDEV/bin/psp-ranlib" \
  -DCMAKE_NM="$PSPDEV/bin/psp-nm" -DCMAKE_STRIP="$PSPDEV/bin/psp-strip" \
  -DCMAKE_LINKER="$PSPDEV/bin/psp-ld" -DCMAKE_OBJDUMP="$PSPDEV/bin/psp-objdump" \
  -DCMAKE_C_FLAGS_MINSIZEREL="-Os -DNDEBUG" \
  -DKOMI_EXTRA_CMAKE="$ROOT/rvideo.cmake"
cmake --build build-preset-psp --target rvideo-prx rvideo-elf -j8
echo "RVideo output: $UPSTREAM/build-preset-psp/rvideo/"
