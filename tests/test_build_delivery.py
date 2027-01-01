"""Canonical delivery orchestration with mocked compilation and package subprocesses.

Package input selection and output layout are checked here. Archive encoding is
covered separately by the real CLI integration check.
"""
import contextlib
import importlib.util
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import tomllib
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
BAND139 = 'xiaomi-band-11-4.100.139'
BAND155 = 'xiaomi-band-11-4.100.155'
BAND177 = 'xiaomi-band-11-4.100.177'
BAND179 = 'xiaomi-band-11-4.100.179'
BAND230 = 'xiaomi-band-11-4.100.230'
P67 = 'xiaomi-band-10-pro-3.101.043'
P65 = 'redmi-watch-6-3.100.043'
BAND1028 = 'xiaomi-band-10-3.1.28'
N67 = 'xiaomi-band-9-pro-3.1.190'
N67_LOGO = 'build/manager-resources-v8/logo.bin'
N67_AP = '3e264bc267431ec71843cc7c2e4acd928b9280ea39ee1cd888636adcebabf82f'
# Package name tracks the module manifest so a version bump never desyncs this test.
PACKAGE = 'corona-%s.canopus' % tomllib.loads((ROOT / 'Canopus.toml').read_text())['module']['version']


class CanonicalDelivery(unittest.TestCase):
    def setUp(self):
        spec = importlib.util.spec_from_file_location('canonical_delivery', ROOT / 'scripts/build-delivery.py')
        self.builder = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.builder)
        self.temporary = tempfile.TemporaryDirectory(prefix='rh-canonical-delivery-')
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name) / 'module'
        self.root.mkdir()
        for name in ('src', 'include', 'scripts', 'tests', 'tools', 'docs', 'examples', 'targets'):
            (self.root / name).mkdir()
        (self.root / 'Canopus.toml').write_text((ROOT / 'Canopus.toml').read_text())
        for name in ('README.md', '.gitignore', 'LICENSE', 'docs/INSTALL.md', 'docs/FONT_RELOAD.md'):
            (self.root / name).write_text('orchestration fixture\n')
        self.png_input = self.root / 'assets/manager/images/status-running.png'
        self.png_input.parent.mkdir(parents=True)
        self.png_input.write_bytes(b'opaque PNG source fixture')
        manifest = tomllib.loads((self.root / 'Canopus.toml').read_text())
        target_resources = [relative for values in manifest['resources'].get('targets', {}).values() for relative in values]
        for relative in [*manifest['resources']['files'], *target_resources, N67_LOGO]:
            resource = self.root / relative
            resource.parent.mkdir(parents=True, exist_ok=True)
            resource.write_bytes(b'LVGL fixture: ' + relative.encode())
        for target in (BAND139, BAND155, BAND177, BAND179, BAND230, P67, P65, BAND1028, N67):
            directory = self.root / 'targets' / target
            directory.mkdir()
            (directory / 'evidence.md').write_text('not device evidence\n')
        (self.root / 'targets' / N67 / 'README.md').write_text('N67 only\n')
        self.output = self.root / 'delivery'
        self.commands = []
        self.packaged_targets = []
        self.packaged_artifacts = {}
        self.which_calls = []

    @staticmethod
    def artifact(target):
        return ('opaque fresh ELF marker: ' + target).encode()

    def fake_run(self, command, **kwargs):
        command = [str(argument) for argument in command]
        self.commands.append((command, kwargs.get('env', {})))
        if any(Path(argument).name == 'build-install-payload.sh' for argument in command):
            target, destination = command[-2], Path(command[-1])
            destination.mkdir(parents=True)
            (destination / 'resource-hook.elf').write_bytes(self.artifact(target))
            (destination / 'receipt.bin').write_bytes(b'opaque CMI2 marker')
            staged = self.root / 'build' / target / 'corona.elf'
            staged.parent.mkdir(parents=True, exist_ok=True)
            staged.write_bytes(self.artifact(target))
        elif 'package' in command and '--manifest' in command:
            manifest_path = Path(command[command.index('--manifest') + 1])
            manifest = tomllib.loads(manifest_path.read_text())
            self.assertEqual(manifest['module']['id'], 'corona')
            # Compare against the real manifest so a deliberate version bump does
            # not fail the packaging path; the check is that the staged manifest
            # was not rewritten, not that the version is a fixed constant.
            source_manifest = tomllib.loads(
                (Path(__file__).resolve().parents[1] / 'Canopus.toml').read_text())
            self.assertEqual(manifest['module']['version'],
                             source_manifest['module']['version'])
            self.assertEqual(manifest['module']['version_code'],
                             source_manifest['module']['version_code'])
            self.packaged_targets = manifest['targets']['include']
            self.packaged_resources = manifest['resources']
            for relative in manifest['resources']['files']:
                self.assertEqual((manifest_path.parent / relative).read_bytes(),
                                 (self.root / relative).read_bytes())
            for target in self.packaged_targets:
                for relative in manifest['resources'].get('targets', {}).get(target, []):
                    self.assertEqual((manifest_path.parent / relative).read_bytes(),
                                     (self.root / relative).read_bytes())
            for target in self.packaged_targets:
                artifact = manifest_path.parent / 'build' / target / 'corona.elf'
                self.packaged_artifacts[target] = artifact.read_bytes()
                self.assertEqual(artifact.read_bytes(), self.artifact(target))
            package = Path(command[command.index('--output') + 1])
            package.write_text(json.dumps({'mock_package_targets': self.packaged_targets}))
        return subprocess.CompletedProcess(command, 0, stdout='', stderr='')

    def fake_which(self, executable):
        self.which_calls.append(str(executable))
        if 'lua' in str(executable) or 'missing-firmware-python' in str(executable):
            return None
        return str(executable)

    def invoke(self, *arguments, firmware_python='/missing-firmware-python'):
        env = {'CANOPUS_ROOT': str(self.root / 'framework'),
               'CANOPUS_CLI': '/mock/canopus', 'CANOPUS_TEST_LUA': '/missing-lua',
               'FIRMWARE_PYTHON': firmware_python}
        with mock.patch.object(self.builder, 'ROOT', self.root), \
             mock.patch.dict(os.environ, env, clear=True), \
             mock.patch.object(sys, 'argv', ['build-delivery.py', str(self.output), *arguments]), \
             mock.patch.object(self.builder.subprocess, 'run', side_effect=self.fake_run), \
             mock.patch.object(self.builder.shutil, 'which', side_effect=self.fake_which), \
             contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            self.builder.main()

    def native_commands(self):
        return [(command, env) for command, env in self.commands
                if any(Path(argument).name.startswith('firmware_') or
                       Path(argument).name in ('test_calendar_native.py', 'test_p65_calendar_native.py',
                                               'test_p65_blur.py') for argument in command)]

    def test_default_is_155_canopus_without_lua_or_watchface(self):
        self.invoke()
        self.assertEqual(self.packaged_targets, [BAND155])
        self.assertTrue((self.output / PACKAGE).is_file())
        self.assertEqual((self.output / 'source' / self.png_input.relative_to(self.root)).read_bytes(),
                         self.png_input.read_bytes())
        self.assertFalse((self.output / 'watchface').exists())
        self.assertFalse(self.native_commands())
        self.assertFalse(any('lua' in executable for executable in self.which_calls))
        for command, _ in self.commands:
            self.assertFalse(any('watchface' in argument or 'installer_prod' in argument
                                 for argument in command), command)
        metadata = json.loads((self.output / 'validation.json').read_text())
        self.assertEqual(metadata['targets'], [BAND155])
        self.assertEqual(metadata['native_firmware_suites'], {})
        self.assertIn('--firmware-tests', metadata['native_firmware_suites_not_run'][BAND155])
        self.assertEqual(metadata['delivery_format'], 'canopus')
        self.assertEqual(metadata['package'], PACKAGE)
        self.assertEqual(metadata['transport'], 'wearpacket-l2-cpc2')
        self.assertNotIn('native_install_targets', metadata)
        self.assertIn('  %s\n' % PACKAGE, (self.output / 'SHA256SUMS').read_text())
        self.assertTrue(any(command[1:3] == ['package', 'verify'] and
                            Path(command[-1]).name == PACKAGE
                            for command, _ in self.commands))

    def test_aggregate_contains_all_selected_fresh_targets_without_transport_gate(self):
        selected = [BAND139, BAND155, BAND177, BAND179, BAND230, P67, P65, BAND1028]
        arguments = [argument for target in selected for argument in ('--target', target)]
        self.invoke(*arguments)
        self.assertEqual(self.packaged_targets, selected)
        self.assertEqual(self.packaged_artifacts,
                         {target: self.artifact(target) for target in selected})
        self.assertTrue((self.output / PACKAGE).is_file())
        metadata = json.loads((self.output / 'validation.json').read_text())
        self.assertEqual(metadata['targets'], selected)
        self.assertFalse(self.native_commands())

    def test_unselected_stale_artifact_is_excluded(self):
        stale = self.root / 'build' / BAND139 / 'corona.elf'
        stale.parent.mkdir(parents=True)
        stale.write_bytes(b'stale unrelated artifact')
        self.invoke('--target', BAND155, '--target', BAND177)
        self.assertEqual(self.packaged_targets, [BAND155, BAND177])
        self.assertNotIn(BAND139, self.packaged_artifacts)

    def test_firmware_checks_require_explicit_flag_and_dependencies(self):
        with self.assertRaises(SystemExit) as failure:
            self.invoke('--firmware-tests')
        self.assertEqual(failure.exception.code, 2)
        self.assertFalse(self.commands)
        self.assertFalse(self.output.exists())

    def test_explicit_177_records_missing_harness_without_a_transport_gate(self):
        self.invoke('--target', BAND177, '--firmware-tests')
        self.assertEqual(self.packaged_targets, [BAND177])
        self.assertFalse(self.native_commands())
        metadata = json.loads((self.output / 'validation.json').read_text())
        self.assertEqual(metadata['native_firmware_suites'], {})
        self.assertIn('No exact-target firmware harness', metadata['native_firmware_suites_not_run'][BAND177])

    def test_explicit_179_preserves_unprobed_status_and_selects_only_calendar(self):
        self.invoke('--target', BAND179, '--firmware-tests', firmware_python='/mock/firmware-python')
        self.assertEqual(self.packaged_targets, [BAND179])
        native = self.native_commands()
        self.assertEqual([Path(command[1]).name for command, _ in native], ['test_calendar_native.py'])
        self.assertEqual(native[0][1]['RH_CALENDAR_TARGET'], '179')
        metadata = json.loads((self.output / 'validation.json').read_text())
        self.assertEqual(metadata['firmware_sha256'][BAND179],
                         '307adabe0ff61c77be73d045a8260e279cddd131c7a535a2678eb34199278a2b')
        self.assertEqual(metadata['font_reload_device_status'], 'NOT_PROBED')
        self.assertEqual(metadata['native_firmware_suites'][BAND179], ['test_calendar_native'])
        self.assertEqual(metadata['cross_target_suites'], [])

    def test_calendar_bundles_select_their_own_firmware(self):
        self.invoke('--target', BAND179, '--target', BAND230, '--firmware-tests',
                    firmware_python='/mock/firmware-python')
        calendar, calendar230, quickapp, lvgl = self.native_commands()
        self.assertEqual(calendar[1]['RH_CALENDAR_TARGET'], '179')
        self.assertEqual(calendar230[1]['RH_CALENDAR_TARGET'], '230')
        self.assertEqual(quickapp[1]['RH_QUICKAPP_TARGET'], '230')
        self.assertEqual(lvgl[1]['RESOURCE_HOOK_TARGET'], BAND230)
        metadata = json.loads((self.output / 'validation.json').read_text())
        self.assertEqual(metadata['native_firmware_suites'][BAND230],
                         ['test_calendar_native', 'firmware_quickapp_icon', 'firmware_q66_230'])
        self.assertEqual(metadata['font_reload_device_status'], 'NOT_PROBED')

    def test_p65_selects_exact_harness_and_enables_all_features_by_default(self):
        self.invoke('--target', P65, '--firmware-tests', firmware_python='/mock/firmware-python')
        self.assertEqual(self.packaged_targets, [P65])
        native = self.native_commands()
        self.assertEqual([Path(command[1]).name for command, _ in native], ['firmware_p65.py', 'firmware_p65_features.py', 'firmware_p65_font.py', 'test_p65_calendar_native.py', 'test_p65_blur.py'])
        self.assertEqual(native[0][1]['RESOURCE_HOOK_TARGET'], P65)
        metadata = json.loads((self.output / 'validation.json').read_text())
        self.assertEqual(metadata['firmware_sha256'][P65],
                         'a19b601477569765103eaf468b937bd8026b4d68ffa5c896bde222a79e475858')
        self.assertEqual(metadata['native_firmware_suites'][P65], ['firmware_p65', 'firmware_p65_features', 'firmware_p65_font', 'test_p65_calendar_native', 'test_p65_blur'])
        self.assertEqual(metadata['cross_target_suites'], [])
        self.assertTrue(metadata['font_reload'])
        self.assertEqual(metadata['font_reload_device_status'], 'NOT_PROBED')
        self.assertEqual(metadata['background_targets'], ['launcher', 'control_center', 'notifications', 'widgets'])
        self.assertEqual(metadata['background_blur_mode'], 'active_module_owned_snapshot_static_rgb565')
        self.assertEqual(metadata['target_features'][P65], {
            'font_reload': True, 'native_backgrounds': True,
            'calendar': True, 'device_status': 'NOT_PROBED',
        })

    def test_p65_target_resource_is_staged_without_leaking_to_other_targets(self):
        self.invoke('--target', P65)
        self.assertEqual(self.packaged_resources['targets'][P65],
                         ['build/manager-resources/logo-rw6.bin'])
        self.output = self.root / 'delivery-band155'
        self.invoke('--target', BAND155)
        self.assertNotIn(P65, self.packaged_resources.get('targets', {}))

    def test_band10_delivery_includes_widgets(self):
        self.invoke('--target', BAND1028)
        metadata = json.loads((self.output / 'validation.json').read_text())
        self.assertEqual(self.packaged_targets, [BAND1028])
        self.assertEqual(metadata['background_targets'], ['launcher', 'control_center', 'notifications', 'widgets'])
        self.assertEqual(metadata['font_reload_device_status'], 'NOT_PROBED')

    def test_n67_isolates_resources_and_firmware_suite(self):
        self.invoke('--target', N67, '--firmware-tests', firmware_python='/mock/firmware-python')
        self.assertEqual(self.packaged_targets, [N67])
        self.assertEqual(self.packaged_resources, {'files': [N67_LOGO]})
        self.assertEqual([Path(command[1]).name for command, _ in self.native_commands()],
                         ['firmware_n67.py'])
        metadata = json.loads((self.output / 'validation.json').read_text())
        self.assertEqual(metadata['firmware_sha256'], {N67: N67_AP})
        self.assertEqual(metadata['native_firmware_suites'], {N67: ['firmware_n67']})
        self.assertEqual(metadata['cross_target_suites'], [])
        self.assertFalse(metadata['font_reload'])
        self.assertEqual(metadata['font_reload_device_status'], 'UNSUPPORTED')
        self.assertEqual(metadata['background_targets'], [])
        self.assertEqual(metadata['background_blur_mode'], 'UNSUPPORTED')
        self.assertEqual(metadata['background_device_status'], 'UNSUPPORTED')
        self.assertEqual(metadata['physical_device'], 'NOT_PROBED')
        self.assertEqual(metadata['target_features'][N67], {
            'static_test_abi': True, 'image_path_redirect': True, 'semantic_manager': True,
            'manager_icon': True, 'font_reload': False, 'calendar': True,
            'calendar_mode': 'themed_text_or_stock_v8', 'custom_calendar_layout': True,
            'native_backgrounds': False, 'active_cache_refresh': True,
            'cache_scope': 'mapped_v8_file_images', 'forced_redraw': False,
            'quickapp_icons': False, 'device_status': 'NOT_PROBED',
        })
        self.assertEqual((self.output / 'INSTALL.md').read_text(), 'N67 only\n')
        self.assertFalse((self.output / 'FONT_RELOAD.md').exists())
        self.assertIn('Static test build only', (self.output / 'README.md').read_text())

    def test_n67_refuses_mixed_bundles_before_compilation(self):
        with self.assertRaises(SystemExit):
            self.invoke('--target', BAND155, '--target', N67)
        self.assertFalse(self.commands)
        self.assertFalse(self.output.exists())

    def test_n67_scopes_constants_and_keeps_v9_default(self):
        options = self.builder.OPTIONS
        profile = self.root / 'targets' / N67 / 'build.toml'
        profile.write_text(f'firmware_sha256 = "{N67_AP}"\nallowed_constants = ["0x12345678"]\n')
        with self.assertRaisesRegex(ValueError, 'firmware mismatch'):
            options['scoped_manifest'](self.root, '0' * 64, N67)
        isolated = tomllib.loads(options['scoped_manifest'](self.root, N67_AP, N67))
        original = tomllib.loads((self.root / 'Canopus.toml').read_text())
        self.assertIn(N67, original['targets']['exclude'])
        self.assertEqual(isolated['targets'], {'include': [N67]})
        self.assertEqual(isolated['build']['allowed_constants'], ['0x12345678'])
        self.assertEqual(isolated['build']['sources'], original['build']['sources'])
        self.assertEqual(isolated['resources'], {'files': [N67_LOGO]})
        normal = tomllib.loads(options['selected_manifest'](self.root, [BAND155]))
        self.assertEqual(normal['resources']['files'], original['resources']['files'])
        self.assertEqual(normal['resources'].get('targets', {}), {})
        self.assertNotIn('allowed_constants', normal['build'])

    def test_mixed_p65_bundle_keeps_legacy_support_per_target(self):
        self.invoke('--target', BAND155, '--target', P65)
        metadata = json.loads((self.output / 'validation.json').read_text())
        self.assertTrue(metadata['font_reload'])
        self.assertEqual(metadata['font_reload_device_status'], 'NOT_PROBED')
        self.assertEqual(metadata['target_features'][P65]['device_status'], 'NOT_PROBED')
        self.assertNotIn('USER_REPORTED_PASS', json.dumps(metadata['target_features'][P65]))
        self.assertTrue(metadata['target_features'][BAND155]['font_reload'])
        self.assertTrue(metadata['target_features'][P65]['font_reload'])
        self.assertEqual(metadata['background_targets'], ['launcher', 'control_center', 'notifications', 'widgets'])

    def test_explicit_firmware_checks_run_exact_target_suites(self):
        self.invoke('--target', BAND155, '--firmware-tests', firmware_python='/mock/firmware-python')
        native = self.native_commands()
        names = {Path(command[1]).stem for command, _ in native}
        expected = {name for name, _ in self.builder.firmware_test_commands(BAND155, '/mock/firmware-python')}
        self.assertTrue(expected <= names)
        for command, env in native:
            self.assertEqual(command[0], '/mock/firmware-python')
            self.assertEqual(env['RESOURCE_HOOK_TARGET'], BAND155)
        metadata = json.loads((self.output / 'validation.json').read_text())
        self.assertEqual(set(metadata['native_firmware_suites'][BAND155]), expected)


if __name__ == '__main__':
    unittest.main(verbosity=2)
