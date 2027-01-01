"""Shared exact-target build options and resource feature metadata."""

import json
from pathlib import Path
import re
import shutil
import tomllib

P67_TARGET = 'xiaomi-band-10-pro-3.101.043'
P65_TARGET = 'redmi-watch-6-3.100.043'
N67_TARGET = 'xiaomi-band-9-pro-3.1.190'
N67_LOGO = 'build/manager-resources-v8/logo.bin'
BAND10_TARGETS = ('xiaomi-band-10-3.1.28', 'xiaomi-band-10-3.1.33')
SCOPED_TARGETS = (*BAND10_TARGETS, N67_TARGET, 'xiaomi-band-11-4.100.230')


def n67_only(targets):
    if N67_TARGET not in targets:
        return False
    if len(targets) != 1:
        raise ValueError('N67 requires a separate LVGL v8 test package')
    return True


def selected_manifest(root, targets):
    """Use the same target and resource selection for build and both packages."""
    source = (root / 'Canopus.toml').read_text()
    original = tomllib.loads(source)
    isolated = n67_only(targets)
    for target in targets:
        if target in SCOPED_TARGETS and target not in original['targets']['include']:
            raise ValueError(f'{target} is missing from the module manifest')
    target_table = '[targets]\ninclude = ' + json.dumps(targets) + '\n'
    if isolated:
        # A multi-target manifest may carry target-only resources. They must
        # not survive into an isolated N67 package (which ships only its v8 icon).
        source = re.sub(r'(?ms)^\[resources\.targets\]\n.*?(?=^\[|\Z)', '', source)
        source = re.sub(r'(?ms)^\[resources\]\n.*?(?=^\[|\Z)',
                        '[resources]\nfiles = ' + json.dumps([N67_LOGO]) + '\n', source)
    elif 'exclude' in original['targets']:
        target_table += 'exclude = ' + json.dumps(original['targets']['exclude']) + '\n'
    source = re.sub(r'(?ms)^\[targets\]\n.*?(?=^\[|\Z)', target_table, source)
    if not isolated:
        target_resources = original.get('resources', {}).get('targets', {})
        if target_resources:
            source = re.sub(r'(?ms)^\[resources\.targets\]\n.*?(?=^\[|\Z)', '', source)
            kept = [(target, target_resources[target]) for target in targets if target in target_resources]
            if kept:
                source = source.rstrip() + '\n\n[resources.targets]\n' + ''.join(
                    f'{json.dumps(target)} = {json.dumps(files)}\n' for target, files in kept)
    selected = tomllib.loads(source)
    if selected['targets']['include'] != list(targets):
        raise ValueError('Cannot isolate requested targets')
    if isolated and selected['resources'] != {'files': [N67_LOGO]}:
        raise ValueError('N67 requires the LVGL v8 logo only')
    return source


def band10_manifest(root, firmware, target='xiaomi-band-10-3.1.28'):
    if target not in BAND10_TARGETS:
        raise ValueError(f'Not a Band 10 exact target: {target}')
    return scoped_manifest(root, firmware, target)


def scoped_manifest(root, firmware, target):
    if target not in SCOPED_TARGETS:
        raise ValueError(f'No scoped build profile for {target}')
    profile = tomllib.loads((root / 'targets' / target / 'build.toml').read_text())
    if profile['firmware_sha256'] != firmware:
        raise ValueError(f'{target} build profile firmware mismatch')
    constants = profile['allowed_constants']
    if not constants or not all(re.fullmatch(r'0x[0-9a-f]{8}', value) for value in constants):
        raise ValueError(f'Invalid {target} firmware constant')
    source = selected_manifest(root, [target])
    source = source.replace('[build]\n', '[build]\nallowed_constants = ' + json.dumps(constants) + '\n', 1)
    manifest = tomllib.loads(source)
    if manifest['build']['allowed_constants'] != constants:
        raise ValueError(f'Cannot isolate {target} build profile')
    return source


def stage_resources(root, project, manifest, targets):
    """Preserve manifest-relative resources in isolated packaging projects."""
    resources = manifest.get('resources', {})
    if n67_only(targets) and resources != {'files': [N67_LOGO]}:
        raise ValueError('N67 requires its isolated LVGL v8 resource manifest')
    files = list(resources.get('files', []))
    for target in targets:
        files.extend(resources.get('targets', {}).get(target, []))
    for relative in files:
        destination = Path(project) / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(Path(root) / relative, destination)


def stage_i18n(root, project, module_id, targets):
    """Keep the generated catalog and target stamps together in isolated projects."""
    if not (root / 'i18n').is_dir():
        return
    shutil.copytree(root / 'i18n', project / 'i18n')
    (project / 'build/i18n').mkdir(parents=True, exist_ok=True)
    shutil.copyfile(root / 'build/i18n/i18n.bin', project / 'build/i18n/i18n.bin')
    for target in targets:
        relative = Path('build') / target / f'{module_id}.i18n'
        if (root / relative).is_file():
            shutil.copyfile(root / relative, project / relative)


def build_options(targets, environ):
    """One complete product per target; only P67 diagnostics is optional."""
    n67_only(targets)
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
    surfaces = [] if n67_only(targets) else ['launcher', 'control_center', 'notifications']
    p67 = P67_TARGET in targets
    if p67 or P65_TARGET in targets or any(t in targets for t in BAND10_TARGETS):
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
    if n67_only(targets):
        features[N67_TARGET].update(
            static_test_abi=True, image_path_redirect=True, semantic_manager=True,
            manager_icon=True, font_reload=False, native_backgrounds=False,
            calendar=True, calendar_mode='themed_text_or_stock_v8',
            custom_calendar_layout=True, quickapp_icons=False, active_cache_refresh=True,
            cache_scope='mapped_v8_file_images', forced_redraw=False,
        )
    font_reload = all(features[target]['font_reload'] for target in targets)
    return {
        'target_features': features,
        'font_reload': font_reload,
        'font_reload_device_status': ('UNSUPPORTED' if not font_reload else
            'NOT_PROBED' if P65_TARGET in targets or any(target.endswith(('4.100.177', '4.100.179', '4.100.230', '3.1.28', '3.1.33')) for target in targets)
            else 'USER_REPORTED_PASS'),
    }
