"""Exact Band 10 3.1.28 (o66tc) target selection and independent firmware/pack identity checks.

These are static checks, not physical-device or complete firmware emulation.
Missing local firmware/private packs explicitly skip their dependent checks.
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
TARGET = 'xiaomi-band-10-3.1.28'
SDK = Path(os.environ.get('CANOPUS_ROOT', ROOT.parent / 'Canopus-Private'))
PACK = SDK / 'targets' / TARGET
AP_SHA256 = 'fb726472416e99ba11d1c20ce8f0d4f0831a6e9a673d63bb5918e2c3921d8845'
DEFAULT_AP = Path('/Users/lesetong/develop/mifw/analysis-o66tc_v3.1.28/vela_ap.bin')


class Target1028(unittest.TestCase):
    def macros(self, *extra):
        return subprocess.run([os.environ.get('CLANG', 'clang'), '-E', '-dM', '-x', 'c',
                               '-DRH_TARGET_1028=1', *extra, '-I' + str(ROOT / 'include'),
                               str(ROOT / 'include/resource_hook_target.h')],
                              capture_output=True, text=True)

    def test_exact_target_selects_1028_macros(self):
        result = self.macros()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('#define RH_Q66_BACKGROUND 0', result.stdout)
        self.assertIn('#define RH_Q66_CALENDAR 0', result.stdout)
        self.assertIn('#define RH_FR_HAS_VECTOR_LABEL 0', result.stdout)
        self.assertIn('#define RH_FW_FR_FACE_SIZE 24u', result.stdout)
        for other in ('155', '177', '179', '1043', 'P65'):
            with self.subTest(other=other):
                result = self.macros('-DRH_TARGET_' + other + '=1')
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('Select exactly one Resource Hook target', result.stderr)

    def test_build_and_receipt_bind_the_exact_ap(self):
        manifest = tomllib.loads((ROOT / 'Canopus.toml').read_text())
        self.assertIn(TARGET, manifest['targets']['include'])
        verifier = runpy.run_path(str(ROOT / 'scripts/verify-payload.py'))
        compiler = runpy.run_path(str(ROOT / 'scripts/canopus-cc.py'))
        self.assertEqual(verifier['TARGETS'][TARGET], AP_SHA256)
        self.assertEqual(compiler['TARGET_FLAGS'][TARGET], ['-DRH_TARGET_1028=1'])
        if not PACK.is_dir():
            self.skipTest('exact 1028 Canopus target pack is not installed')
        pack = tomllib.loads((PACK / 'target.toml').read_text())
        self.assertEqual(pack['target_id'], TARGET)
        self.assertEqual(pack['firmware_sha256'], AP_SHA256)
        generated = (PACK / 'generated/canopus_target_config.h').read_text()
        self.assertIn('#define CANOPUS_TARGET_ID "' + TARGET + '"', generated)
        fingerprint = re.search(r'#define CANOPUS_SUP_FIRMWARE_SHA256_BYTES\s+\\\s*\{([^}]+)\}', generated)
        self.assertIsNotNone(fingerprint)
        self.assertEqual(''.join(re.findall(r'0x([0-9a-fA-F]{2})\b', fingerprint[1])).lower(), AP_SHA256)

    def test_build_profile_is_scoped_to_the_exact_firmware(self):
        prepare = runpy.run_path(str(ROOT / 'scripts/build_options.py'))['band10_manifest']
        with self.assertRaisesRegex(ValueError, 'firmware mismatch'):
            prepare(ROOT, '0' * 64)
        original = tomllib.loads((ROOT / 'Canopus.toml').read_text())
        selected = tomllib.loads(prepare(ROOT, AP_SHA256))
        constants = selected['build'].pop('allowed_constants')
        self.assertEqual(len(constants), len(set(constants)))
        self.assertIn('0x0c31e6bd', constants)
        self.assertEqual(selected['targets']['include'], [TARGET])
        original['targets']['include'] = [TARGET]
        original['resources'].pop('targets', None)
        self.assertEqual(selected, original)

    def firmware(self):
        override = os.environ.get('RH_AP_1028')
        if os.environ.get('RESOURCE_HOOK_TARGET', TARGET) == TARGET:
            override = override or os.environ.get('RESOURCE_HOOK_FIRMWARE')
        candidate = Path(override) if override else DEFAULT_AP
        if not candidate.is_file():
            self.skipTest('exact 1028 firmware is not installed')
        data = candidate.read_bytes()
        self.assertEqual(hashlib.sha256(data).hexdigest(), AP_SHA256)
        return candidate, data

    def test_native_cache_and_backgrounds(self):
        firmware, _ = self.firmware()
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / 'test_o66_cache'
            subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', '-DRH_TARGET_1028=1',
                            '-DRH_O66_PLATFORM_TEST=1', '-Iinclude', 'tests/test_o66_cache.c',
                            'src/platform.c', 'src/resource_hook.c', '-o', binary], cwd=ROOT, check=True)
            subprocess.run([binary, firmware], check=True)

    def test_every_adapter_constant_has_exact_ap_evidence(self):
        _, data = self.firmware()
        evidence = json.loads((ROOT / 'targets' / TARGET / 'address-map.json').read_text())
        self.assertEqual(evidence['firmware_sha256'], AP_SHA256)
        self.assertEqual(evidence['unresolved'], [])
        result = self.macros()
        self.assertEqual(result.returncode, 0, result.stderr)
        quickapp = subprocess.check_output([os.environ.get('CLANG', 'clang'), '-E', '-dM',
            '-DRH_TARGET_1028=1', '-I' + str(ROOT / 'include'),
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


if __name__ == '__main__':
    unittest.main(verbosity=2)
