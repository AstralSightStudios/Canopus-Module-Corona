"""Exact Band 10 3.1.33 (o66tc) target selection and firmware identity checks.

These are static checks, not physical-device or complete firmware emulation.
Every macro value is re-verified against the pinned image bytes, so a wrong or
stale address cannot pass. Missing local firmware/private packs explicitly skip
their dependent checks.
"""
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import subprocess
import tempfile
import tomllib
import unittest

ROOT = Path(__file__).resolve().parents[1]
TARGET = 'xiaomi-band-10-3.1.33'
SDK = Path(os.environ.get('CANOPUS_ROOT', ROOT.parent / 'Canopus-Private'))
PACK = SDK / 'targets' / TARGET
AP_SHA256 = 'f8d5e314c6297e43d24078c5dc1f3b7205612d9a49f8d29d2ec45a2f959b9df7'
AP_SIZE = 7522928
# The vendor download is a ZIP of partition images; vela_ap.bin is the AP.
DEFAULT_PACKAGE = Path('/Users/lesetong/develop/mifw/'
                       'miwear.watch.o66tc_v3.1.33_full_1426746f.bin')
DEFAULT_AP = Path('/tmp/o6633/vela_ap_3133.bin')


class Target1033(unittest.TestCase):
    def macros(self, *extra):
        return subprocess.run([os.environ.get('CLANG', 'clang'), '-E', '-dM', '-x', 'c',
                               '-DRH_TARGET_1033=1', *extra, '-I' + str(ROOT / 'include'),
                               str(ROOT / 'include/resource_hook_target.h')],
                              capture_output=True, text=True)

    def test_exact_target_selects_1033_macros(self):
        result = self.macros()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('#define RH_Q66_BACKGROUND 0', result.stdout)
        self.assertIn('#define RH_Q66_CALENDAR 0', result.stdout)
        self.assertIn('#define RH_FR_HAS_VECTOR_LABEL 0', result.stdout)
        self.assertIn('#define RH_FW_FR_FACE_SIZE 24u', result.stdout)
        self.assertIn('#define RH_TARGET_ID_O66 "xiaomi-band-10-3.1.33"', result.stdout)
        for other in ('155', '177', '179', '1043', '1028', 'P65'):
            with self.subTest(other=other):
                result = self.macros('-DRH_TARGET_' + other + '=1')
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('Select exactly one Resource Hook target', result.stderr)

    def test_band10_family_shares_one_adapter(self):
        """3.1.28 and 3.1.33 must not both claim the o66 branch."""
        for target, flag in (('1028', 'RH_TARGET_1028'), ('1033', 'RH_TARGET_1033')):
            with self.subTest(target=target):
                result = self.macros()
                self.assertEqual(result.returncode, 0, result.stderr)
                result = subprocess.run(
                    [os.environ.get('CLANG', 'clang'), '-E', '-dM', '-x', 'c',
                     f'-DRH_TARGET_{target}=1', '-I' + str(ROOT / 'include'),
                     str(ROOT / 'include/resource_hook_target.h')],
                    capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn('#define RH_TARGET_O66 1', result.stdout)
                self.assertIn(f'#define RH_TARGET_ID_O66 "xiaomi-band-10-3.1.{target[-2:]}"',
                              result.stdout)

    def test_build_and_receipt_bind_the_exact_ap(self):
        manifest = tomllib.loads((ROOT / 'Canopus.toml').read_text())
        self.assertIn(TARGET, manifest['targets']['include'])
        verifier = runpy.run_path(str(ROOT / 'scripts/verify-payload.py'))
        compiler = runpy.run_path(str(ROOT / 'scripts/canopus-cc.py'))
        options = runpy.run_path(str(ROOT / 'scripts/build_options.py'))
        self.assertEqual(verifier['TARGETS'][TARGET], AP_SHA256)
        self.assertEqual(compiler['TARGET_FLAGS'][TARGET], ['-DRH_TARGET_1033=1'])
        self.assertIn(TARGET, options['BAND10_TARGETS'])

    def test_build_profile_is_scoped_to_the_exact_firmware(self):
        prepare = runpy.run_path(str(ROOT / 'scripts/build_options.py'))['band10_manifest']
        with self.assertRaisesRegex(ValueError, 'firmware mismatch'):
            prepare(ROOT, '0' * 64, TARGET)
        with self.assertRaisesRegex(ValueError, 'Not a Band 10 exact target'):
            prepare(ROOT, AP_SHA256, 'xiaomi-band-11-4.100.155')
        original = tomllib.loads((ROOT / 'Canopus.toml').read_text())
        selected = tomllib.loads(prepare(ROOT, AP_SHA256, TARGET))
        constants = selected['build'].pop('allowed_constants')
        self.assertEqual(len(constants), len(set(constants)))
        self.assertIn('0x0c26cbc0', constants)
        self.assertEqual(selected['targets']['include'], [TARGET])
        original['targets']['include'] = [TARGET]
        original['resources'].pop('targets', None)
        self.assertEqual(selected, original)

    def firmware(self):
        override = os.environ.get('RH_AP_1033')
        if os.environ.get('RESOURCE_HOOK_TARGET', TARGET) == TARGET:
            override = override or os.environ.get('RESOURCE_HOOK_FIRMWARE')
        candidate = Path(override) if override else DEFAULT_AP
        if not candidate.is_file():
            if not DEFAULT_PACKAGE.is_file():
                self.skipTest('exact 1033 firmware is not installed')
            import zipfile
            with zipfile.ZipFile(DEFAULT_PACKAGE) as archive:
                data = archive.read('vela_ap.bin')
        else:
            data = candidate.read_bytes()
        self.assertEqual(hashlib.sha256(data).hexdigest(), AP_SHA256)
        self.assertEqual(len(data), AP_SIZE)
        return candidate, data

    def test_native_callables_are_thumb_pointers(self):
        macros = self.macros()
        self.assertEqual(macros.returncode, 0, macros.stderr)
        # Both headers use direct XIP literals for functions and separate
        # bounds for flash. Guard tables and byte witnesses use raw addresses.
        functions = {name: int(value, 16) for name, value in re.findall(
            r'^#define (RH_(?:CN|FW|LB)_\w+) (0x0c[0-9a-fA-F]{6})u$', macros.stdout, re.M)
            if name not in ('RH_FW_QA_FLASH_START', 'RH_FW_QA_FLASH_END')}
        self.assertIn('RH_FW_POSIX_OPEN', functions)
        self.assertEqual([name for name, value in functions.items() if not value & 1], [])

    def test_quickapp_lookup_matches_service_table(self):
        _, data = self.firmware()
        macros = dict(re.findall(r'^#define (RH_FW_QA_\w+) (0x[0-9a-fA-F]+)u$',
                                 self.macros().stdout, re.M))
        offset = int(macros['RH_FW_QA_SERVICE'], 16) - 0x2c0a0000 + 12
        self.assertEqual(int.from_bytes(data[offset:offset + 4], 'little'),
                         int(macros['RH_FW_QA_LOOKUP'], 16))

    def test_native_cache_and_backgrounds(self):
        _, data = self.firmware()
        with tempfile.TemporaryDirectory() as tmp:
            firmware = Path(tmp) / 'vela_ap.bin'
            firmware.write_bytes(data)
            binary = Path(tmp) / 'test_o66_cache'
            subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', '-DRH_TARGET_1033=1',
                            '-DRH_O66_PLATFORM_TEST=1', '-Iinclude', 'tests/test_o66_cache.c',
                            'src/platform.c', 'src/resource_hook.c', '-o', binary],
                           cwd=ROOT, check=True)
            subprocess.run([binary, firmware], check=True)

    def test_every_adapter_constant_has_exact_ap_evidence(self):
        _, data = self.firmware()
        evidence = json.loads((ROOT / 'targets' / TARGET / 'address-map.json').read_text())
        self.assertEqual(evidence['firmware_sha256'], AP_SHA256)
        self.assertEqual(evidence['unresolved'], [])
        result = self.macros()
        self.assertEqual(result.returncode, 0, result.stderr)
        quickapp = subprocess.check_output([os.environ.get('CLANG', 'clang'), '-E', '-dM',
            '-DRH_TARGET_1033=1', '-I' + str(ROOT / 'include'),
            str(ROOT / 'src/quickapp_icon.c')], text=True)
        constants = dict(re.findall(r'^#define (\w+)(?:\([^)]*\))? (.*)$',
                                    result.stdout + quickapp, re.M))
        selected = {name for name in constants if re.match(r'(?:RH_(?:FW_|LB_|CN_|CALENDAR_)|QA_)', name)}
        self.assertEqual(selected, set(evidence['macros']))
        def expand(text, depth=0):
            """Follow alias macros so a target-agnostic name still resolves."""
            if depth > 8 or text not in constants:
                return text
            return expand(constants[text], depth + 1)

        for name, record in evidence['macros'].items():
            with self.subTest(macro=name):
                actual = expand(constants[name])
                expected = expand(record['value'])
                if re.fullmatch(r'(0x[0-9a-fA-F]+|[0-9]+)[uUlL]*', actual):
                    self.assertEqual(int(actual.rstrip('uUlL'), 0), int(expected.rstrip('uUlL'), 0))
                else:
                    self.assertEqual(actual, expected)
                for witness in record.get('witnesses', []):
                    address = int(witness['address'], 16)
                    expected = bytes.fromhex(witness['bytes'])
                    base = 0x2c0a0000 if address >= 0x2c000000 else 0x0c0a0000
                    offset = address - base
                    self.assertGreaterEqual(offset, 0)
                    self.assertEqual(witness.get('size', len(expected)), len(expected))
                    self.assertEqual(data[offset:offset + len(expected)], expected)
                    if 'sha256' in witness:
                        self.assertEqual(hashlib.sha256(expected).hexdigest(), witness['sha256'])

    def test_only_verified_functions_share_addresses_with_3_1_28(self):
        """The clock routines have identical entry points on both exact APs."""
        old = json.loads((ROOT / 'targets' / 'xiaomi-band-10-3.1.28' /
                          'address-map.json').read_text())
        new = json.loads((ROOT / 'targets' / TARGET / 'address-map.json').read_text())
        self.assertEqual(set(old['macros']), set(new['macros']))
        shared = [name for name, record in new['macros'].items()
                  if record['value'] == old['macros'][name]['value']]
        # Paths, capability flags, aliases and layout offsets are not
        # addresses, so they are expected to survive a firmware bump.
        stable = re.compile(
            r'^(?:RH_CALENDAR_|QA_APP_ROOT|QA_FLASH_|QA_(?:PACKAGE|ICON)_OFFSET|RH_FW_QA_|'
            r'RH_FR_HAS_VECTOR_LABEL|RH_LB_(?:STYLE_SET|MEMORY_BARRIER|'
            r'FR_DRAW_SLOT)|'
            r'RH_CN_RECEIPT_|RH_FW_(?:CACHE_LIST_|DISPLAY_EVENT_LIST|DISPLAY_NODE_SIZE|'
            r'IMAGE_[WH]_OFFSET|IMAGE_SOURCE_TYPE_OFFSET|SPEC_CHILD_COUNT_OFFSET|'
            r'UIKIT_MANAGER_OFFSET|MANAGER_PATH_LIST_HEAD_OFFSET|POSIX_EXPECT_CACHE_SIZE|'
            r'FR_FACE_SIZE))')
        unchanged = {name for name in shared if not stable.match(name)}
        self.assertEqual(unchanged, {'RH_CN_CLOCK', 'RH_CN_LOCALTIME'})
        for name in unchanged:
            record = new['macros'][name]
            self.assertEqual(record['evidence'], 'unique-body')
            self.assertEqual(int(record['value'].rstrip('u'), 16),
                             int(record['witnesses'][0]['address'], 16) | 1)

    def test_structural_offsets_match_3_1_28(self):
        """Layout offsets are re-derived, not copied, so they need their own check."""
        old = json.loads((ROOT / 'targets' / 'xiaomi-band-10-3.1.28' /
                          'address-map.json').read_text())
        new = json.loads((ROOT / 'targets' / TARGET / 'address-map.json').read_text())
        for name in ('RH_FW_CACHE_LIST_SIZE_OFFSET', 'RH_FW_CACHE_LIST_HEAD_OFFSET',
                     'RH_FW_DISPLAY_EVENT_LIST_OFFSET', 'RH_FW_DISPLAY_NODE_SIZE',
                     'RH_FW_FR_FACE_SIZE', 'RH_FW_IMAGE_W_OFFSET', 'RH_FW_IMAGE_H_OFFSET',
                     'RH_FW_IMAGE_SOURCE_TYPE_OFFSET', 'RH_FW_UIKIT_MANAGER_OFFSET',
                     'RH_FW_MANAGER_PATH_LIST_HEAD_OFFSET', 'RH_FW_POSIX_EXPECT_CACHE_SIZE',
                     'QA_PACKAGE_OFFSET', 'QA_ICON_OFFSET'):
            with self.subTest(macro=name):
                self.assertEqual(new['macros'][name]['value'], old['macros'][name]['value'])
                self.assertEqual(new['macros'][name]['evidence'],
                                 'structure-offset-verified')

    def test_lvgl_slot_cluster_keeps_relative_layout(self):
        """The LVGL/POSIX global cluster is one structure; verify it as a whole."""
        new = json.loads((ROOT / 'targets' / TARGET / 'address-map.json').read_text())
        old = json.loads((ROOT / 'targets' / 'xiaomi-band-10-3.1.28' /
                          'address-map.json').read_text())

        def number(text):
            return int(re.fullmatch(r'(0x[0-9a-fA-F]+|[0-9]+)[uUlL]*', text).group(1), 16)

        cluster = ['RH_FW_FR_INITIALIZED_SLOT', 'RH_FW_FR_DISPLAY_LIST', 'RH_FW_DISPLAY_SLOT',
                   'RH_FW_FR_STYLE_ENABLED_SLOT', 'RH_LB_DRAW_BUF_HANDLERS',
                   'RH_FW_IMAGE_CACHE_SLOT', 'RH_FW_HEADER_CACHE_SLOT', 'RH_FW_FR_DRAW_SLOT',
                   'RH_FW_POSIX_DRIVER', 'RH_FW_POSIX_CACHE_SIZE', 'RH_FW_POSIX_OPEN_SLOT',
                   'RH_FW_FR_CONTEXT_SLOT', 'RH_FW_UIKIT_SLOT']
        base_old = number(old['macros']['RH_FW_DISPLAY_SLOT']['value'])
        base_new = number(new['macros']['RH_FW_DISPLAY_SLOT']['value'])
        for name in cluster:
            with self.subTest(macro=name):
                self.assertEqual(number(new['macros'][name]['value']) - base_new,
                                 number(old['macros'][name]['value']) - base_old)

    def test_receipt_words_still_guard_the_calendar(self):
        """The calendar adapter compares these words before touching native state."""
        _, data = self.firmware()
        new = json.loads((ROOT / 'targets' / TARGET / 'address-map.json').read_text())
        for name, record in new['macros'].items():
            if not name.startswith('RH_CN_RECEIPT_'):
                continue
            with self.subTest(macro=name):
                function = new['macros'][{
                    'RH_CN_RECEIPT_CLOCK': 'RH_CN_CLOCK',
                    'RH_CN_RECEIPT_LOCALTIME': 'RH_CN_LOCALTIME',
                    'RH_CN_RECEIPT_GENERATE': 'RH_CN_GENERATE',
                    'RH_CN_RECEIPT_FONT_CREATE': 'RH_CN_FONT_CREATE',
                    'RH_CN_RECEIPT_FONT_DESTROY': 'RH_CN_FONT_DESTROY',
                    'RH_CN_RECEIPT_GPU_FINISH': 'RH_CN_GPU_FINISH',
                    'RH_CN_RECEIPT_SNAPSHOT': 'RH_CN_SNAPSHOT',
                    'RH_CN_RECEIPT_GENERATE_NEXT': 'RH_CN_GENERATE',
                }[name]]
                entry = int(re.fullmatch(r'0x([0-9a-fA-F]+)u',
                                         function['value']).group(1), 16) & ~1
                offset = entry - 0x0c0a0000
                if name == 'RH_CN_RECEIPT_GENERATE_NEXT':
                    offset += 4
                word = int.from_bytes(data[offset:offset + 4], 'little')
                self.assertEqual(word, int(record['value'].rstrip('u'), 16))


if __name__ == '__main__':
    unittest.main(verbosity=2)
