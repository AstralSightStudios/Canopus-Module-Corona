#!/usr/bin/env python3
"""Build and exercise the complete device transfer path through SDK adapters."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--n67', type=Path, help='exercise a 9 Pro launcher pack')
parser.add_argument('--export-mappings', type=Path, help='save Manager output for the ARM runner')
args = parser.parse_args()
SDK = Path(os.environ.get("CANOPUS_ROOT", ROOT.parent / "Canopus-Private"))
BINARY = ROOT / ("build/test_corona_runtime_n67" if args.n67 else "build/test_corona_runtime")
BINARY.parent.mkdir(exist_ok=True)
subprocess.run([
    os.environ.get("CC", "cc"), "-std=c11", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Werror",
    "-fsanitize=address,undefined", "-g", f"-I{ROOT / 'include'}", f"-I{SDK / 'sdk/c'}",
    *(["-DRH_TARGET_N67=1", "-DRH_NATIVE_MANAGER=1"] if args.n67 else []),
    str(ROOT / "src/corona_connect.c"), str(ROOT / "src/corona_archive.c"),
    str(ROOT / "src/corona_runtime.c"), str(ROOT / "src/manager_data.c"),
    str(ROOT / "src/manager_config_store.c"),
    str(ROOT / "tests/test_corona_runtime.c"), "-o", str(BINARY),
], check=True)
manifest = {
    "format": "canopus-resource-pack", "formatVersion": 1,
    "themeId": "integration", "name": "Integration theme", "version": "1.0",
    "mappings": [{"source": "/resource/integration.bin", "destination": "images/icon.bin"}],
}
with tempfile.TemporaryDirectory(prefix="corona-runtime-") as work:
    work = Path(work)
    archive = work / "input.crpack"
    with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED) as package:
        package.writestr("corona.json", json.dumps(manifest))
        package.writestr("images/icon.bin", bytes(range(256)) * 32)
    # A directory listed out of local order defeats streaming; the runtime must
    # discard that staging and install through full extraction instead.
    data = archive.read_bytes()
    end = data.rfind(b"PK\x05\x06")
    cd = struct.unpack_from("<I", data, end + 16)[0]
    records, at = [], cd
    while data[at:at+4] == b"PK\x01\x02":
        n = 46 + sum(struct.unpack_from("<HHH", data, at + 28))
        records.append(data[at:at+n])
        at += n
    reordered = work / "reordered.crpack"
    reordered.write_bytes(data[:cd] + b"".join(reversed(records)) + data[end:])
    modes = ("normal",) if args.n67 else ("normal", "recovery", "cancel", "legacy", "rmdir-failure", "fallback")
    if args.n67:
        archive = args.n67.resolve()
        with zipfile.ZipFile(archive) as pack:
            manifest = json.loads(pack.read("corona.json"))
            assert manifest['targets'] == ['xiaomi-band-9-pro-3.1.190']
    for mode in modes:
        package = reordered if mode == "fallback" else archive
        sandbox = work / mode
        sandbox.mkdir()
        abandoned = sandbox / "staging/abandoned/nested"
        abandoned.mkdir(parents=True)
        (abandoned / "old.bin").write_bytes(b"abandoned upload")
        subprocess.run([
            str(BINARY), str(sandbox), str(package),
            hashlib.sha256(package.read_bytes()).hexdigest(), mode,
            *([manifest["themeId"]] if args.n67 else []),
        ], check=True)
        if args.n67:
            generated = sandbox / 'active/901'
            rows = (generated / 'mappings.tsv').read_text().splitlines()
            mappings = dict(row.split('\t') for row in rows if row and not row.startswith('#'))
            assert len(mappings) == len(manifest['mappings'])
            layout = (generated / 'calendar.cfg').read_text(encoding='utf-8')
            if 'calendar' in manifest:
                expected = 'version=1\nmonth\tnone\ttop_left\t0\t0\t0\tnative\t0\n'
                for role in ('day', 'weekday'):
                    item = manifest['calendar'][role]
                    values = item.get('context', [])
                    expected += (f"{role}\ttext\tcenter\t{item['x']}\t{item['y']}\t{item['size']}\t"
                                 f"{item['color'][1:].upper()}\t{len(values)}\n")
                    expected += ''.join(s + '\n' for s in values)
                assert layout == expected, layout
            else:
                assert layout == 'version=1\n'
            assert (generated / 'backgrounds.cfg').read_text().count('=system\n') == 4
            with zipfile.ZipFile(archive) as pack:
                for rule in manifest['mappings']:
                    actual = (sandbox / mappings[rule['source']]).resolve()
                    assert actual.is_relative_to((sandbox / 'themes' / manifest['themeId']).resolve())
                    assert actual.read_bytes() == pack.read(rule['destination'])
            print(f"All {len(mappings)} N67 mapping destinations match the CRPack byte for byte.")
            if args.export_mappings:
                args.export_mappings.write_bytes((generated / 'mappings.tsv').read_bytes())
                args.export_mappings.with_suffix('.calendar.cfg').write_text(layout, encoding='utf-8')
