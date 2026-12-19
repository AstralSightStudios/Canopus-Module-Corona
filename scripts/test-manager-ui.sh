#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
SDK=${CANOPUS_ROOT:-"$ROOT/../Canopus-Private"}
CC=${CC:-cc}
mkdir -p "$ROOT/build"
for variant in production probe n67 n67-probe; do
    case "$variant" in
        production) define= ;;
        probe) define=-DRH_MANAGER_UI_TEST=1 ;;
        n67) define=-DRH_TARGET_N67=1 ;;
        n67-probe) define="-DRH_TARGET_N67=1 -DRH_MANAGER_UI_TEST=1" ;;
    esac
    "$CC" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined $define \
        -I"$ROOT/include" -I"$SDK/sdk/c" \
        "$ROOT/src/manager_ui.c" "$SDK/runtime/ui/canopus_ui.c" \
        "$ROOT/tests/test_manager_ui.c" -o "$ROOT/build/test_manager_ui_$variant"
    "$ROOT/build/test_manager_ui_$variant" --semantic
    case "$variant" in n67*) continue ;; esac
    "$ROOT/build/test_manager_ui_$variant"
    "$ROOT/build/test_manager_ui_$variant" --wide
    "$ROOT/build/test_manager_ui_$variant" --p65
done
