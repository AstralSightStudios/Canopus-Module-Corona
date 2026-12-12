#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
SDK=${CANOPUS_ROOT:-"$ROOT/../Canopus-Private"}
[ "$#" -le 1 ] || { printf 'usage: build.sh [target-id]\n' >&2; exit 1; }
TARGET_ID=${1:-xiaomi-band-11-4.100.155}
MANIFEST="$ROOT/Canopus.toml"
# One complete product per exact target. Refuse stale product selectors,
# including explicit zero, rather than silently changing their old semantics.
for legacy in RH_P67_LIVE_LAUNCHER RH_P67_LIVE_BACKGROUNDS RH_P67_BLUR_NATIVE; do
    eval 'value=${'"$legacy"'+set}'
    [ -z "$value" ] || { printf 'Retired build flag %s; remove it. P67 backgrounds and native blur are now default.\n' "$legacy" >&2; exit 1; }
done
if [ "${RH_P67_BLUR_DIAGNOSTICS:-0}" = 1 ]; then
    [ "$TARGET_ID" = xiaomi-band-10-pro-3.101.043 ] || { printf 'Blur diagnostics requires exact .043 target.\n' >&2; exit 1; }
fi
CC=${CC:-cc}
CLANG=${CLANG:-clang}
LD_LLD=${LD_LLD:-ld.lld}
if [ -z "${CANOPUS_CLI:-}" ] && [ ! -x "$SDK/target/debug/canopus" ] && \
    [ -x "$ROOT/build/canopus-cli/debug/canopus" ]; then
    CANOPUS_CLI="$ROOT/build/canopus-cli/debug/canopus"
fi
CANOPUS_CLI=${CANOPUS_CLI:-"$SDK/target/debug/canopus"}
for tool in "$CC" "$CLANG" "$LD_LLD"; do
    command -v "$tool" >/dev/null 2>&1 || { printf 'Missing tool: %s\n' "$tool" >&2; exit 1; }
done
[ -f "$SDK/sdk/c/canopus_abi.h" ] || { printf 'Set CANOPUS_ROOT to the Canopus checkout.\n' >&2; exit 1; }
[ -x "$CANOPUS_CLI" ] || { printf 'Build the Canopus CLI first: cargo build -p canopus-cli (in Canopus).\n' >&2; exit 1; }
OPTIONS="$ROOT/scripts/build_options.py"
PREVIEW=$(python3 "$OPTIONS" check-target "$ROOT" "$SDK" "$TARGET_ID")
CANOPUS_ROOT="$SDK" CANOPUS_CLI="$CANOPUS_CLI" CC="$CC" sh "$ROOT/scripts/test-host.sh"
if [ -n "$PREVIEW" ]; then
    # Canopus resolves sources and resources relative to the manifest.
    MANIFEST=$(mktemp "$ROOT/.canopus-preview.XXXXXX")
    trap 'rm -f -- "$MANIFEST"' EXIT
    trap 'exit 1' HUP INT TERM
    OUT=$(python3 "$OPTIONS" prepare-preview "$ROOT" "$PREVIEW" "$MANIFEST")
fi
CANOPUS_ROOT="$SDK" CC="$ROOT/scripts/canopus-cc.py" CLANG="$CLANG" \
    LD="$ROOT/scripts/canopus-ld.sh" LD_LLD="$LD_LLD" \
    "$CANOPUS_CLI" build --manifest "$MANIFEST" --target "$TARGET_ID"
if [ -n "$PREVIEW" ]; then
    CANOPUS_ROOT="$SDK" "$CANOPUS_CLI" package --manifest "$MANIFEST" --output "$OUT"
    "$CANOPUS_CLI" package verify "$OUT"
    printf 'Local test package: %s (physical device NOT_PROBED)\n' "$OUT"
    exit 0
fi
cp "$ROOT/build/$TARGET_ID/corona.elf" "$ROOT/build/resource-hook.elf"
printf 'Built resource-hook.elf for %s. Build verification completed; emulator acceptance is recorded separately.\n' "$TARGET_ID"
printf 'GPU recovery and framework restart safety remain unsupported.\n'
