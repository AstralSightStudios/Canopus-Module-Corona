#!/bin/sh
# Portable, offline resource generation and production resolver regression suite.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
SDK=${CANOPUS_ROOT:-"$ROOT/../Canopus-Private"}
CC=${CC:-cc}
mkdir -p "$ROOT/build"
for variant in v9 v8; do
    option= define= suffix=
    if [ "$variant" = v8 ]; then
        option=--lvgl-v8 define=-DRH_TARGET_N67=1 suffix=-v8
    else
        option=--rw6
    fi
    python3 "$ROOT/scripts/generate-manager-assets.py" $option
    python3 "$ROOT/scripts/generate-manager-assets.py" $option --check
    "$CC" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
        $define -I"$ROOT/include" -I"$SDK/sdk/c" \
        "$ROOT/src/manager_assets.c" "$ROOT/tests/test_manager_assets.c" \
        -o "$ROOT/build/test_manager_assets$suffix"
done
python3 - "$ROOT" <<'PY'
import runpy
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(sys.argv[1])
generator = runpy.run_path(str(root / 'scripts/generate-manager-assets.py'))
for v8 in (False, True):
    suffix = '-v8' if v8 else ''
    res_dir = root / f'build/manager-resources{suffix}'
    files, _, _ = generator['build_resources'](lvgl_v8=v8)
    if v8:
        # The N67 launcher decodes CF5, width and height from one LE word.
        assert set(files) == {'logo.bin'}
        assert files['logo.bin'][:4] == struct.pack('<I', 5 | (96 << 10) | (96 << 21))
    else:
        p65 = (res_dir / 'logo-rw6.bin').read_bytes()
        assert len(p65) == 12 + 117 * 117 * 4
        assert p65[:12] == struct.pack('<BBHHHHH', 0x19, 0x10, 0, 117, 117, 117 * 4, 0)

    for name, source in generator['V8_ASSETS' if v8 else 'ASSETS']:
        width, height, rgba = generator['read_png'](root / 'assets/manager' / source)
        image = (res_dir / f'{name}.bin').read_bytes()
        assert image == files[f'{name}.bin'], name
        generator['verify_image'](image, width, height, rgba, lvgl_v8=v8)

    # Fresh data root per fault; the C harness mutates one resource itself.
    for fault in range(6):
        with tempfile.TemporaryDirectory(prefix='corona-assets-') as directory:
            dest = Path(directory)
            for filename, image in files.items():
                (dest / filename).write_bytes(image)
            subprocess.run([str(root / f'build/test_manager_assets{suffix}'), directory, str(fault)], check=True)

print('LVGL v8 and v9 resources match source PNG pixels; twelve resolution/fault runs passed')
PY
