"""Band 11 q66ys 4.100.230 target, pack and exact AP regression checks."""
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import struct
import subprocess
import tomllib
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
TARGET = 'xiaomi-band-11-4.100.230'
SHA = '44388c5afac1381767abd2c5e72605cb78b3697d9a812233d8f89369953c5f7c'
PACK = Path(os.environ.get('CANOPUS_ROOT', ROOT.parent / 'Canopus-Private')) / 'targets' / TARGET
OTA = ROOT.parent.parent / 'mifw/miwear.watch.q66ys_v4.100.230_full_8935222e.bin'
EVIDENCE = json.loads((ROOT / 'targets' / TARGET / 'address-map.json').read_text())
MACROS = EVIDENCE['macros']


def value(name):
    return int(MACROS[name]['value'], 0)


class Target230(unittest.TestCase):
    def test_exact_profile_and_receipt(self):
        options = runpy.run_path(str(ROOT / 'scripts/build_options.py'))
        self.assertEqual(runpy.run_path(str(ROOT / 'scripts/verify-payload.py'))['TARGETS'][TARGET], SHA)
        self.assertEqual(runpy.run_path(str(ROOT / 'scripts/canopus-cc.py'))['TARGET_FLAGS'][TARGET],
                         ['-DRH_TARGET_230=1'])
        self.assertEqual(EVIDENCE['target_id'], TARGET)
        self.assertEqual(EVIDENCE['firmware_sha256'], SHA)
        self.assertEqual(EVIDENCE['unresolved'], [])
        with self.assertRaisesRegex(ValueError, 'firmware mismatch'):
            options['scoped_manifest'](ROOT, '0' * 64, TARGET)
        selected = tomllib.loads(options['scoped_manifest'](ROOT, SHA, TARGET))
        self.assertEqual(selected['targets']['include'], [TARGET])
        self.assertEqual(selected['build'].pop('allowed_constants'), ['0x0c383eed'])
        self.assertEqual(selected, tomllib.loads(options['selected_manifest'](ROOT, [TARGET])))
        self.assertEqual(options['feature_metadata']([TARGET])['font_reload_device_status'], 'NOT_PROBED')

    def test_adapter_selection_and_constants(self):
        command = [os.environ.get('CLANG', 'clang'), '-E', '-dM', '-I' + str(ROOT / 'include'),
                   '-DRH_TARGET_230=1', str(ROOT / 'src/quickapp_icon.c')]
        macros = subprocess.check_output(command, text=True)
        for feature in ('RH_Q66_BACKGROUND', 'RH_Q66_CALENDAR', 'RH_HAS_FONT_RELOAD', 'RH_HAS_QUICKAPP_ICONS'):
            self.assertIn(f'#define {feature} 1', macros)
        active = dict(re.findall(r'^#define ((?:RH_(?:FW|LB|CN|CALENDAR)|QA)_\w+)(?:\(\))? (.*)$', macros, re.M))
        self.assertEqual(set(active), set(MACROS))
        for name, actual in active.items():
            with self.subTest(name=name):
                if re.fullmatch(r'(0x[\da-f]+|\d+)u?', actual):
                    self.assertEqual(int(actual.rstrip('u'), 0), value(name))
                else:
                    self.assertEqual(actual, MACROS[name]['value'])
        for other in ('155', '177', '179', '1043', '1028', '1033', 'P65', 'N67'):
            result = subprocess.run([*command, f'-DRH_TARGET_{other}=1'], capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0, other)
            self.assertIn('Select exactly one Resource Hook target', result.stderr)

    @unittest.skipUnless(PACK.is_dir(), 'local .230 pack unavailable')
    def test_framework_identities(self):
        pack = tomllib.loads((PACK / 'target.toml').read_text())
        self.assertEqual((pack['target_id'], pack['firmware_sha256']), (TARGET, SHA))
        for name, record in MACROS.items():
            symbol = record.get('symbol') or record.get('entry_symbol')
            if not symbol:
                continue
            with self.subTest(name=name):
                entry = json.loads((PACK / 'symbols' / (symbol + '.json')).read_text())
                self.assertEqual(entry['provenance']['firmware_sha256'], SHA)
                if name == 'RH_LB_VISIBLE_AREA':
                    self.assertEqual(value(name), int(entry['entry_address'], 16) | 1)
                else:
                    field = 'callable_address' if value(name) & 1 else 'entry_address'
                    self.assertEqual(value(name), int(entry[field], 16))

    def test_exact_ap_and_native_layout(self):
        override = os.environ.get('RH_AP_230')
        if os.environ.get('RESOURCE_HOOK_TARGET', TARGET) == TARGET:
            override = override or os.environ.get('RESOURCE_HOOK_FIRMWARE')
        local = ROOT / 'build/firmware-analysis/vela_ap_4.100.230.bin'
        if override:
            data = Path(override).read_bytes()
        elif OTA.is_file():
            with zipfile.ZipFile(OTA) as archive:
                self.assertEqual(archive.namelist().count('vela_ap.bin'), 1)
                data = archive.read('vela_ap.bin')
        elif local.is_file():
            data = local.read_bytes()
        else:
            self.skipTest('set RH_AP_230 to the exact vela_ap.bin')
        self.assertEqual(len(data), EVIDENCE['ap_size'])
        self.assertEqual(hashlib.sha256(data).hexdigest(), SHA)

        def read(address, size):
            base = 0x2c0c0000 if address >= 0x2c0c0000 else 0x0c0c0000
            offset = address - base
            self.assertTrue(0 <= offset <= len(data) - size)
            return data[offset:offset + size]

        def word(address):
            return int.from_bytes(read(address, 4), 'little')

        for name, record in MACROS.items():
            with self.subTest(name=name):
                for witness in record.get('witnesses', []):
                    expected = bytes.fromhex(witness['bytes'])
                    self.assertEqual(read(int(witness['address'], 16), len(expected)), expected)
                if name.startswith('RH_CN_RECEIPT_'):
                    entry = name.replace('RECEIPT_', '').removesuffix('_NEXT')
                    self.assertEqual(word(value(entry) + 4 * name.endswith('_NEXT')), value(name))

        load, start, end = struct.unpack_from('<III', data, 0x70)
        self.assertTrue(start <= value('QA_SERVICE_SLOT') < end)
        self.assertEqual(word(load + value('QA_SERVICE_SLOT') - start), value('QA_SERVICE'))
        self.assertEqual(word(value('QA_SERVICE') + 12), value('QA_LOOKUP'))
        self.assertEqual(word(0xc6ac02c) + 20, value('QA_REGISTRY_SLOT'))
        self.assertEqual(word(0xc39c410), value('RH_LB_DRAW_BUF_HANDLERS'))
        self.assertEqual(word(value('RH_LB_NOTIFY_LIST_CLASS')), value('RH_LB_BASE_CLASS'))
        self.assertEqual(word(0xc4925e8), value('RH_CN_FONT_FALLBACK'))
        self.assertEqual(word(0xc3a9ccc), value('RH_FW_POSIX_OPEN'))
        self.assertEqual(word(0xc3a9cc8), value('RH_FW_POSIX_DRIVER'))
        for key, offset in [('DISPLAY_SLOT', 24), ('IMAGE_CACHE_SLOT', 296), ('HEADER_CACHE_SLOT', 300),
                            ('POSIX_DRIVER', 464), ('POSIX_CACHE_SIZE', 468), ('POSIX_OPEN_SLOT', 476)]:
            self.assertEqual(word(0xc3a982c) + offset, value('RH_FW_' + key))

        # Replacing only the two BLs to the identical +44 getter must yield the .155 body.
        body = bytearray(read(value('RH_LB_VISIBLE_AREA') & ~1, 222))
        self.assertEqual(read(0xc909124, 10).hex(), '80b500af00b1c06a80bd')
        self.assertEqual((body[40:44].hex(), body[128:132].hex()), ('85f106f1', '85f1daf0'))
        body[40:44], body[128:132] = bytes.fromhex('85f14ef4'), bytes.fromhex('85f122f4')
        self.assertEqual(hashlib.sha256(body).hexdigest(),
                         '777a7b3c9ddfebae7446dedd5b83a31e755ada189f7008d226e2282d97d33fde')


if __name__ == '__main__':
    unittest.main(verbosity=2)
