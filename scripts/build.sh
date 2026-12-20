#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
[ "$#" -le 1 ] || { printf 'usage: build.sh [target-id]\n' >&2; exit 1; }
TARGET_ID=${1:-xiaomi-band-11-4.100.155}
SDK=${CANOPUS_ROOT:-"$ROOT/../Canopus-Private"}
PROFILE=
case "$TARGET_ID" in
    xiaomi-band-9-pro-3.1.190)
        SDK=${CANOPUS_ROOT:-"$ROOT/../Canopus"}
        PROFILE=n67
        # Xcode supplies clang, while the Rust toolchain can supply ELF lld.
        if [ -z "${LD_LLD:-}" ] && ! command -v ld.lld >/dev/null 2>&1 && command -v rustc >/dev/null 2>&1; then
            rust_lld="$(rustc --print target-libdir)/../bin/gcc-ld/ld.lld"
            if [ -x "$rust_lld" ]; then LD_LLD=$rust_lld; fi
        fi
        ;;
    xiaomi-band-10-3.1.28|xiaomi-band-10-3.1.33) PROFILE=band10 ;;
    xiaomi-band-11-4.100.230) PROFILE=band11-230 ;;
    xiaomi-band-11-4.100.155|xiaomi-band-10-pro-3.101.043|xiaomi-band-11-4.100.179|redmi-watch-6-3.100.043) ;;
    *) printf 'Unsupported Manager target: %s (supported: Band11 .155/.179/.230, Band10 3.1.28/3.1.33, Band10 Pro .043, REDMI Watch 6 .043, Band9 Pro 3.1.190 test)\n' "$TARGET_ID" >&2; exit 1 ;;
esac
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
# Check the selected framework pack against our pinned AP identity before compiling.
MANIFEST="$ROOT/Canopus.toml"
if [ -n "$PROFILE" ]; then
    MANIFEST=$(mktemp "$ROOT/.canopus-$PROFILE.XXXXXX")
    trap 'rm -f -- "$MANIFEST"' EXIT
    trap 'exit 1' HUP INT TERM
fi
python3 - "$ROOT" "$SDK" "$TARGET_ID" "$MANIFEST" <<'PY'
from pathlib import Path
import re
import runpy
import sys
import tomllib
root, sdk, target, manifest = sys.argv[1:]
firmware = runpy.run_path(str(Path(root) / 'scripts/verify-payload.py'))['TARGETS'][target]
pack = Path(sdk) / 'targets' / target
metadata = tomllib.loads((pack / 'target.toml').read_text())
header = (pack / 'generated/canopus_target_config.h').read_text()
identity = re.search(r'^#define CANOPUS_TARGET_ID "([^"]+)"$', header, re.M)
fingerprint = re.search(r'#define CANOPUS_SUP_FIRMWARE_SHA256_BYTES\s+\\\s*\{([^}]+)\}', header)
header_hash = ''.join(re.findall(r'0x([0-9a-fA-F]{2})\b', fingerprint[1])).lower() if fingerprint else None
if (metadata.get('target_id') != target or metadata.get('firmware_sha256') != firmware
        or not identity or identity[1] != target or header_hash != firmware):
    raise SystemExit('Framework target/firmware identity mismatch')
if Path(manifest) != Path(root) / 'Canopus.toml':
    options = runpy.run_path(str(Path(root) / 'scripts/build_options.py'))
    Path(manifest).write_text(options['scoped_manifest'](Path(root), firmware, target))
if target == 'xiaomi-band-11-4.100.179' and metadata.get('revision', 0) < 2:
    raise SystemExit('Resource Hook .179 requires Canopus target pack revision 2 (exact visibility callable)')
if target == 'redmi-watch-6-3.100.043' and metadata.get('revision', 0) < 3:
    raise SystemExit('Resource Hook P65 requires Canopus target pack revision 3 (full feature ABI)')
PY
if [ "$PROFILE" = n67 ]; then
    printf 'N67 static test ABI only. Device behavior is unverified.\n'
    python3 "$ROOT/scripts/generate-manager-assets.py" --lvgl-v8
    HOST_TEST=test-n67.sh
else
    HOST_TEST=test-host.sh
fi
CANOPUS_ROOT="$SDK" CANOPUS_CLI="$CANOPUS_CLI" CC="$CC" sh "$ROOT/scripts/$HOST_TEST"
CANOPUS_ROOT="$SDK" CC="$ROOT/scripts/canopus-cc.py" CLANG="$CLANG" \
    LD="$ROOT/scripts/canopus-ld.sh" LD_LLD="$LD_LLD" \
    "$CANOPUS_CLI" build --manifest "$MANIFEST" --target "$TARGET_ID"
cp "$ROOT/build/$TARGET_ID/corona.elf" "$ROOT/build/resource-hook.elf"
printf 'Built resource-hook.elf for %s. Build verification completed; emulator acceptance is recorded separately.\n' "$TARGET_ID"
printf 'GPU recovery and framework restart safety remain unsupported.\n'
