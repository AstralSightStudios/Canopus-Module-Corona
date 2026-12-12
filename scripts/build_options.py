"""Shared exact-target build options and resource feature metadata."""

import argparse
import json
from pathlib import Path
import re
import runpy
import shutil
import tomllib

P67_TARGET = 'xiaomi-band-10-pro-3.101.043'
P65_TARGET = 'redmi-watch-6-3.100.043'


def read_toml(path):
    with path.open('rb') as stream:
        return tomllib.load(stream)


def check_build_target(root, sdk, target):
    """Validate a release target or return the selected opt-in preview profile."""
    if not re.fullmatch(r'[a-z0-9][a-z0-9.-]*', target):
        raise ValueError(f'Unsupported target: {target}')
    profile = root / 'targets' / target / 'preview.toml'
    if profile.is_file():
        firmware = read_toml(profile)['firmware_sha256']
        if not re.fullmatch(r'[a-f0-9]{64}', firmware):
            raise ValueError('Invalid preview firmware fingerprint')
    else:
        manifest = read_toml(root / 'Canopus.toml')
        if target not in manifest['targets']['include']:
            raise ValueError(f'Unsupported target: {target}')
        firmware = runpy.run_path(str(root / 'scripts/verify-payload.py'))['TARGETS'][target]
        profile = None
    pack = sdk / 'targets' / target
    metadata = read_toml(pack / 'target.toml')
    header = (pack / 'generated/canopus_target_config.h').read_text(encoding='utf-8')
    identity = re.search(r'^#define CANOPUS_TARGET_ID "([^"]+)"$', header, re.M)
    fingerprint = re.search(r'#define CANOPUS_SUP_FIRMWARE_SHA256_BYTES\s+\\\s*\{([^}]+)\}', header)
    header_hash = ''.join(re.findall(r'0x([0-9a-fA-F]{2})\b', fingerprint[1])).lower() if fingerprint else None
    if (metadata.get('target_id') != target or metadata.get('firmware_sha256') != firmware
            or not identity or identity[1] != target or header_hash != firmware):
        raise ValueError('Framework target/firmware identity mismatch')
    if target == 'xiaomi-band-11-4.100.179' and metadata.get('revision', 0) < 2:
        raise ValueError('Resource Hook .179 requires Canopus target pack revision 2 (exact visibility callable)')
    if target == P65_TARGET and metadata.get('revision', 0) < 3:
        raise ValueError('Resource Hook P65 requires Canopus target pack revision 3 (full feature ABI)')
    return profile


def manifest_toml(manifest):
    """Serialize the string, integer, boolean, array and table values used by this manifest."""
    def scalar(value):
        if isinstance(value, (str, int)):
            return json.dumps(value, ensure_ascii=False)
        if isinstance(value, list):
            return '[' + ', '.join(map(scalar, value)) + ']'
        raise ValueError(f'Unsupported Canopus manifest value: {value!r}')

    def table(values, prefix=()):
        if prefix:
            yield '[' + '.'.join(map(scalar, prefix)) + ']'
        for key, value in values.items():
            if not isinstance(value, dict):
                yield f'{scalar(key)} = {scalar(value)}'
        for key, value in values.items():
            if isinstance(value, dict):
                yield from table(value, (*prefix, key))

    return '\n'.join(table(manifest)) + '\n'


def prepare_preview(root, profile, output):
    options = read_toml(profile)
    manifest = read_toml(root / 'Canopus.toml')
    target = profile.parent.name
    version = options['module']['version']
    version_code = options['module']['version_code']
    name = options['package_name']
    if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', version) or len(version) > 15:
        raise ValueError('Invalid preview version for module descriptor')
    if type(version_code) is not int or not 0 < version_code <= 0xffffffff:
        raise ValueError('Invalid preview version code')
    if not re.fullmatch(r'[a-zA-Z0-9][a-zA-Z0-9._-]*\.canopus', name):
        raise ValueError('Invalid preview package name')

    manifest['module'].update(version=version, version_code=version_code)
    manifest['targets'] = {'include': [target]}
    build = manifest['build']
    build['allowed_constants'] = options['build']['allowed_constants']
    build.setdefault('defines', []).append(f'RH_VERSION="{version}"')
    manifest['resources'] = options['resources']
    output.write_text(manifest_toml(manifest), encoding='utf-8')
    return root / 'dist' / name


def stage_resources(root, project, manifest, targets):
    """Preserve manifest-relative resources in isolated packaging projects."""
    resources = manifest.get('resources', {})
    files = list(resources.get('files', []))
    for target in targets:
        files.extend(resources.get('targets', {}).get(target, []))
    for relative in files:
        destination = Path(project) / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(Path(root) / relative, destination)


def build_options(targets, environ):
    """One complete product per target; only P67 diagnostics is optional."""
    for legacy in ('RH_P67_LIVE_LAUNCHER', 'RH_P67_LIVE_BACKGROUNDS', 'RH_P67_BLUR_NATIVE'):
        if legacy in environ:
            raise ValueError(f'Retired build flag {legacy}; remove it. P67 backgrounds and native blur are now default.')
    diagnostics = environ.get('RH_P67_BLUR_DIAGNOSTICS', '0') == '1'
    if diagnostics and P67_TARGET not in targets:
        raise ValueError('Blur diagnostics requires exact .043 target in the bundle')
    return diagnostics


def target_build_environment(target, environ):
    """Do not leak P67-only diagnostics into another target in a mixed bundle."""
    env = dict(environ)
    if target != P67_TARGET:
        env.pop('RH_P67_BLUR_DIAGNOSTICS', None)
    return env


def background_metadata(targets, diagnostics=False):
    surfaces = ['launcher', 'control_center', 'notifications']
    p67 = P67_TARGET in targets
    if p67 or P65_TARGET in targets:
        surfaces.append('widgets')
    return {
        'background_targets': surfaces,
        'background_blur_mode': ('active_module_owned_snapshot_static_rgb565' if surfaces else 'UNSUPPORTED'),
        'background_blur_device_status': 'NOT_PROBED' if surfaces else 'UNSUPPORTED',
        'background_device_status': 'NOT_PROBED' if surfaces else 'UNSUPPORTED',
        **({'p67_blur_diagnostics': diagnostics} if p67 else {}),
    }


def feature_metadata(targets):
    """Exact-target support; aggregate font support requires every target."""
    features = {
        target: {
            'font_reload': True,
            'native_backgrounds': True,
            'calendar': True,
            'device_status': 'NOT_PROBED',
        }
        for target in targets
    }
    font_reload = all(features[target]['font_reload'] for target in targets)
    return {
        'target_features': features,
        'font_reload': font_reload,
        'font_reload_device_status': ('UNSUPPORTED' if not font_reload else
            'NOT_PROBED' if P65_TARGET in targets or any(target.endswith(('4.100.177', '4.100.179')) for target in targets)
            else 'USER_REPORTED_PASS'),
    }


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('command', choices=('check-target', 'prepare-preview'))
    parser.add_argument('root', type=Path)
    parser.add_argument('source', type=Path, help='Canopus SDK or preview profile')
    parser.add_argument('argument', help='target ID or output manifest')
    args = parser.parse_args()
    try:
        if args.command == 'check-target':
            profile = check_build_target(args.root, args.source, args.argument)
            if profile:
                print(profile)
        else:
            print(prepare_preview(args.root, args.source, Path(args.argument)))
    except (OSError, KeyError, TypeError, ValueError) as error:
        parser.exit(1, f'{error}\n')
