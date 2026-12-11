#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
SDK=${CANOPUS_ROOT:-"$ROOT/../Canopus-Private"}
[ "$#" -le 1 ] || { printf 'usage: build.sh [target-id]\n' >&2; exit 1; }
TARGET_ID=${1:-xiaomi-band-11-4.100.155}
MANIFEST="$ROOT/Canopus.toml"
case "$TARGET_ID" in
    xiaomi-band-10-3.1.28) ;;
    xiaomi-band-11-4.100.155|xiaomi-band-10-pro-3.101.043|xiaomi-band-11-4.100.179|redmi-watch-6-3.100.043) ;;
    *) printf 'Unsupported target: %s\n' "$TARGET_ID" >&2; exit 1 ;;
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
python3 - "$ROOT" "$SDK" "$TARGET_ID" <<'PY'
from pathlib import Path
import re
import runpy
import sys
import tomllib
root, sdk, target = sys.argv[1:]
if target == 'xiaomi-band-10-3.1.28':
    firmware = 'fb726472416e99ba11d1c20ce8f0d4f0831a6e9a673d63bb5918e2c3921d8845'
else:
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
if target == 'xiaomi-band-11-4.100.179' and metadata.get('revision', 0) < 2:
    raise SystemExit('Resource Hook .179 requires Canopus target pack revision 2 (exact visibility callable)')
if target == 'redmi-watch-6-3.100.043' and metadata.get('revision', 0) < 3:
    raise SystemExit('Resource Hook P65 requires Canopus target pack revision 3 (full feature ABI)')
PY
CANOPUS_ROOT="$SDK" CANOPUS_CLI="$CANOPUS_CLI" CC="$CC" sh "$ROOT/scripts/test-host.sh"
if [ "$TARGET_ID" = xiaomi-band-10-3.1.28 ]; then
    # Keep the opt-in preview out of default builds, receipts and packages.
    MANIFEST=$(mktemp "$ROOT/.canopus-o66.XXXXXX")
    trap 'rm -f -- "$MANIFEST"' EXIT
    trap 'exit 1' HUP INT TERM
    python3 - "$ROOT/Canopus.toml" "$MANIFEST" "$TARGET_ID" <<'PY'
from pathlib import Path
import json
import re
import sys
import tomllib
source, out, target = sys.argv[1:]
manifest = Path(source)
constants = tomllib.loads((manifest.parent / 'targets' / target /
                           'preview-constants.toml').read_text())['allowed_constants']
text, count = re.subn(r'(?ms)^\[targets\][^\n]*\n.*?(?=^\[|\Z)',
    '[targets]\ninclude = ["' + target + '"]\n', manifest.read_text())
if count != 1:
    raise SystemExit('Expected one [targets] table')
text, count = re.subn(r'^\[build\]$', '[build]\nallowed_constants = ' + json.dumps(constants),
    text, flags=re.M)
if count != 1:
    raise SystemExit('Expected one [build] table')
text = re.sub(r'^version = ".*"$', 'version = "0.3.6"', text, flags=re.M)
text = re.sub(r'^version_code = \d+$', 'version_code = 9', text, flags=re.M)
# The compact UI needs only Corona's original launcher icon.
text = re.sub(r'(?ms)^\[resources\][^\n]*\n.*?(?=^\[|\Z)',
    '[resources]\nfiles = ["build/manager-resources/logo.bin"]\n', text)
Path(out).write_text(text)
PY
    python3 "$ROOT/scripts/generate-manager-assets.py"
fi
CANOPUS_ROOT="$SDK" CC="$ROOT/scripts/canopus-cc.py" CLANG="$CLANG" \
    LD="$ROOT/scripts/canopus-ld.sh" LD_LLD="$LD_LLD" \
    "$CANOPUS_CLI" build --manifest "$MANIFEST" --target "$TARGET_ID"
if [ "$TARGET_ID" = xiaomi-band-10-3.1.28 ]; then
    OUT="$ROOT/dist/corona-band10-3.1.28-manager-test.canopus"
    CANOPUS_ROOT="$SDK" "$CANOPUS_CLI" package --manifest "$MANIFEST" --output "$OUT"
    "$CANOPUS_CLI" package verify "$OUT"
    printf 'Local test package: %s (physical device NOT_PROBED)\n' "$OUT"
    exit 0
fi
cp "$ROOT/build/$TARGET_ID/corona.elf" "$ROOT/build/resource-hook.elf"
printf 'Built resource-hook.elf for %s. Build verification completed; emulator acceptance is recorded separately.\n' "$TARGET_ID"
printf 'GPU recovery and framework restart safety remain unsupported.\n'
