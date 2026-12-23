#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
UPSTREAM="$ROOT/vendor/komi-tube"
PSPDEV_OVERRIDE=${PSPDEV:-}
PROJECT_ROOT="$UPSTREAM"
export PROJECT_ROOT
. "$UPSTREAM/scripts/env.sh"
# The upstream env defaults to its bundled macOS SDK. Permit a system PSPDEV
# installation (for example the official PSPDEV container) to be selected.
if [ -n "$PSPDEV_OVERRIDE" ]; then
  PSPDEV="$PSPDEV_OVERRIDE"
  export PSPDEV
  PATH="$PSPDEV/bin:$PATH"
  export PATH
fi
PYTHON_BIN=${PYTHON:-"$UPSTREAM/.venv/bin/python"}
cd "$UPSTREAM/vendor/tilefinch"
cmake --preset psp -DPython3_EXECUTABLE="$PYTHON_BIN" \
  -DCMAKE_AR="$PSPDEV/bin/psp-ar" -DCMAKE_RANLIB="$PSPDEV/bin/psp-ranlib" \
  -DCMAKE_NM="$PSPDEV/bin/psp-nm" -DCMAKE_STRIP="$PSPDEV/bin/psp-strip" \
  -DCMAKE_LINKER="$PSPDEV/bin/psp-ld" -DCMAKE_OBJDUMP="$PSPDEV/bin/psp-objdump" \
  -DCMAKE_C_FLAGS_MINSIZEREL="-Os -DNDEBUG" \
  -DKOMI_EXTRA_CMAKE="$ROOT/rvideo.cmake"
cmake --build build-preset-psp --target rvideo-prx rvideo-elf -j8
printf '%s\n' '--- rvideo-prx link command ---'
cat build-preset-psp/CMakeFiles/rvideo-prx.dir/link.txt
printf '%s\n' '--- rvideo-elf link command ---'
cat build-preset-psp/CMakeFiles/rvideo-elf.dir/link.txt
echo "RVideo output: $UPSTREAM/vendor/tilefinch/build-preset-psp/rvideo/"
