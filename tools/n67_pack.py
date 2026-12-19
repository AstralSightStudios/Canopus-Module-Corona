#!/usr/bin/env python3
"""Build a standalone Band 9 Pro CRPack from a Corona PNG source theme."""
import argparse
from pathlib import Path
import base64
import hashlib
import html
import io
import json
import re
import zipfile

from n67_images import TARGET, LAUNCHER, decode_i8, encode_i8, launcher_images, parse_i8

# Role names follow the source theme schema. Keyed by real EGMI member names.
ROLES = {
    'alarm.rle': 'alarm', 'alipay.rle': 'alipay', 'breathing.rle': 'breath',
    'calendar.rle': 'calendar', 'calendar_icon.bin': 'calendar_background_icon',
    'camera.rle': 'camera', 'card.rle': 'card', 'clock.rle': 'worldclock',
    'compass.rle': 'compass', 'dealt.rle': 'todo', 'findphone.rle': 'findphone',
    'flashlight.rle': 'flashlight', 'heartrate.rle': 'heartrate',
    'interconnect.rle': 'interconnect', 'mihome.rle': 'mijia', 'music.rle': 'music',
    'mute.rle': 'mute', 'oxygen.rle': 'oxygen', 'pressure.rle': 'pressure',
    'schedule.rle': 'calendar_static', 'settings.rle': 'settings', 'sleep.rle': 'sleep',
    'sport.rle': 'sports', 'sport_lesson.rle': 'sports_course',
    'sport_record.rle': 'sports_record', 'sport_status.rle': 'sports_status',
    'stopwatch.rle': 'chronograph', 'timer.rle': 'timer', 'tomato_clock.rle': 'tomato_clock',
    'vitality.rle': 'vitality', 'vitality_scale.rle': 'activities', 'watchfun.rle': 'more',
    'weather.rle': 'weather', 'wechatpay.rle': 'wxpay', 'womenhealth.rle': 'womenhealth',
    'xiaoai.rle': 'aivs',
}


def calendar_layout(theme_dir, side):
    """Fit a centred text calendar to the 96 px launcher and its two font slots."""
    path = theme_dir / 'calendar.json'
    if not path.exists():
        return None
    if not path.resolve().is_relative_to(theme_dir):
        raise ValueError('Invalid calendar path')
    raw = json.loads(path.read_text(encoding='utf-8'))
    if not isinstance(raw, dict) or set(raw) - {'month', 'day', 'weekday'}:
        raise ValueError('Invalid calendar configuration')
    if raw.get('month', {'type': 'none'}) != {'type': 'none'}:
        raise ValueError('N67 calendars support day and weekday only')
    layout = {'month': {'type': 'none'}}
    for role, size in (('day', 32), ('weekday', 16)):
        item = raw.get(role, {})
        if (not isinstance(item, dict) or item.get('type') != 'text' or item.get('align') != 'center'
                or not isinstance(item.get('color'), str)
                or not re.fullmatch(r'#[0-9a-fA-F]{6}', item['color'])):
            raise ValueError(f'Expected centred, coloured text for {role}')
        # Floor the vertical offset to keep the cap height off the divider.
        coords = (item.get('x', 0), item.get('y', 0))
        if any(type(v) is not int or abs(v) * 2 > side for v in coords):
            raise ValueError(f'Invalid calendar coordinates for {role}')
        x, y = (v * 96 // side for v in coords)
        layout[role] = dict(type='text', align='center', x=x, y=y, size=size,
                            color=item['color'].upper())
        context = item.get('context')
        if role == 'weekday' or context is not None:
            if (not isinstance(context, list) or len(context) != (7 if role == 'weekday' else 31)
                    or any(not isinstance(s, str) or not s or not s.isprintable()
                           or len(s.encode('utf-8')) > 63 for s in context)):
                raise ValueError(f'Invalid calendar context for {role}')
            layout[role]['context'] = context
    return layout


def build(theme_dir, ap, launcher, theme_id, version=None, version_code=None):
    from PIL import Image
    if not re.fullmatch('[a-z0-9_-]{1,64}', theme_id):
        raise ValueError('Invalid theme ID')
    theme_dir = theme_dir.resolve()
    source = json.loads((theme_dir / 'theme.json').read_text(encoding='utf-8'))
    stock = launcher_images(ap, launcher)
    images = {}
    rows = []
    calendar = None
    for member, role in ROLES.items():
        if role not in source['icons']:
            continue
        path = (theme_dir / source['icons'][role]).resolve()
        if not path.is_relative_to(theme_dir) or path.suffix.lower() != '.png':
            raise ValueError(f'Invalid PNG path for {role}')
        rle = member.endswith('.rle')
        w, h, _ = parse_i8(stock[member], rle)
        if (w, h) != (96, 96):
            raise ValueError(f'Unexpected launcher dimensions for {member}')
        with Image.open(path, formats=['PNG']) as icon:
            if icon.width != icon.height:
                raise ValueError(f'Expected square icon for {role}')
            if role == 'calendar_background_icon':
                calendar = calendar_layout(theme_dir, icon.width)
            image = icon.convert('RGBA').resize((w,h), Image.Resampling.LANCZOS)
        destination = 'launcher/' + member
        images[destination] = encode_i8(image, rle)
        rows.append({'source': LAUNCHER + member, 'destination': destination})
    if not images:
        raise ValueError('No compatible PNG roles in this theme')
    manifest = {
        'format': 'canopus-resource-pack', 'formatVersion': 1,
        'themeId': theme_id, 'name': source['name'] + ' · 9 Pro',
        'targets': [TARGET], 'version': version or source['version'],
        'versionCode': source['versionCode'] if version_code is None else version_code,
        'description': f'小米手环 9 Pro 国行 3.1.190 启动器测试包，含 {len(images)} 个图标资源。',
        'mappings': rows,
    }
    if calendar:
        manifest['calendar'] = calendar
        manifest['description'] += '动态日历使用主题的星期和日期样式，需 Corona 0.3.10 或更高版本。'
    if source.get('author'):
        manifest['author'] = source['author']
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w') as archive:
        def add(name, content):
            info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            info.external_attr = 0o100644 << 16
            archive.writestr(info, content, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
        add('corona.json', json.dumps(manifest, ensure_ascii=False, indent=2).encode('utf-8'))
        for name, content in images.items():
            add(name, content)
    return buf.getvalue()


def verify(data):
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        manifest = json.loads(archive.read('corona.json'))
        paths = set()
        for row in manifest['mappings']:
            name = row['destination']
            member = Path(name).name
            if (member not in ROLES or row['source'] != LAUNCHER + member
                    or name != 'launcher/' + member or name in paths):
                raise ValueError(f'Invalid launcher mapping for {name}')
            paths.add(name)
            image = decode_i8(archive.read(name), member.endswith('.rle'))
            if image.size != (96, 96) or not image.getbbox():
                raise ValueError(f'Unexpected decoded image for {name}')
        if (not paths or manifest['targets'] != [TARGET] or len(paths)+1 != len(archive.namelist())
                or paths | {'corona.json'} != set(archive.namelist())):
            raise ValueError('Incorrect target or extra files in pack')
    return manifest


def preview(data, manifest):
    rows = []
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        for row in manifest['mappings']:
            name = row['destination']
            buf = io.BytesIO()
            decode_i8(archive.read(name), name.endswith('.rle')).save(buf, format='PNG')
            url = base64.b64encode(buf.getvalue()).decode('ascii')
            label = html.escape(Path(name).name)
            rows.append(f'<figure><img src="data:image/png;base64,{url}" width="96" height="96" '
                        f'alt="{label}"><figcaption>{label}</figcaption></figure>')
    title = html.escape(manifest['name'])
    return f"""<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>{title}</title>
<style>body{{max-width:930px;margin:4vh auto;padding:20px;background:#0a0e13;color:#eff6ff;
font:16px system-ui}}h1{{margin:0;font-size:26px}}p{{color:#9db4c8;line-height:1.7}}
main{{display:grid;grid-template-columns:repeat(auto-fit,minmax(142px,1fr));gap:8px}}
figure{{margin:0;background:#000;border-radius:12px;text-align:center;padding:13px 0}}
figcaption{{font:12px monospace;color:#b2c5d2;margin-top:6px;overflow-wrap:anywhere}}</style>
<h1>{title}</h1><p>国行 3.1.190 · {len(rows)} 个 96 × 96 图标资源<br>
以下图片由成品 CRPack 解码。万年历底图上的星期和日期在运行时绘制。</p>
<main>{''.join(rows)}</main></html>"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('theme', type=Path, help='source directory with theme.json and PNG files')
    parser.add_argument('--ap', type=Path, required=True)
    parser.add_argument('--launcher', type=Path, required=True)
    parser.add_argument('--theme-id', required=True, help='use a separate ID for your N67 build')
    parser.add_argument('--version', help='override the source version for a target-specific release')
    parser.add_argument('--version-code', type=int, help='target-specific package version code')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--preview', type=Path)
    args = parser.parse_args()
    if args.version_code is not None and not 1 <= args.version_code <= 2147483647:
        parser.error('version code must be a positive 32-bit signed integer')
    data = build(args.theme, args.ap, args.launcher, args.theme_id, args.version, args.version_code)
    manifest = verify(data)
    for path in (args.output, args.preview):
        if path and path.exists():
            raise FileExistsError(path)
    with args.output.open('xb') as stream:
        stream.write(data)
    if args.preview:
        with args.preview.open('x', encoding='utf-8') as stream:
            stream.write(preview(data, manifest))
    print(f"{len(manifest['mappings'])} images, {len(data)} bytes, SHA-256 {hashlib.sha256(data).hexdigest()}")


if __name__ == '__main__':
    main()
