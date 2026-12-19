#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
SDK=${CANOPUS_ROOT:-"$ROOT/../Canopus"}
CC=${CC:-cc}
export CANOPUS_ROOT="$SDK"
cd "$ROOT"
mkdir -p build
"$CC" -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
    -DRH_NATIVE_MANAGER=1 -DRH_TARGET_N67=1 -DCANOPUS_HOST=1 -DRH_N67_PLATFORM_TEST=1 \
    -Iinclude -I"$SDK/sdk/c" -I"$SDK/runtime/hook" \
    src/module.c src/platform_fs.c src/platform_memory.c src/resource_hook.c src/config.c \
    src/launcher_background.c src/manager_config_store.c src/quickapp_icon.c src/font_reload.c \
    src/calendar_config.c src/calendar_icon.c "$SDK/runtime/hook/canopus_hook.c" \
    "$SDK/runtime/control/canopus_control.c" tests/n67_services.c tests/test_n67.c -o build/test_n67
build/test_n67
python3 tests/test_n67_images.py
sh scripts/test-manager-config-store.sh
sh scripts/test-manager-assets.sh
sh scripts/test-manager-data.sh
sh scripts/test-manager-ui.sh
sh scripts/test-corona-connect.sh
sh scripts/test-corona-archive.sh
python3 scripts/test-corona-runtime.py
if [ -n "${N67_CRPACK:-}" ]; then
    python3 scripts/test-corona-runtime.py --n67 "$N67_CRPACK" --export-mappings build/n67-mappings.tsv
fi
python3 tests/test_manager_stack.py
python3 tests/test_build_delivery.py
python3 tests/test_delivery.py FirmwareSelection
