#!/usr/bin/env python3
"""Generate lossless LVGL image resources from the existing Manager PNGs.

Uses only Python's standard library. The pinned sources are noninterlaced RGBA8
PNG files. Each image becomes a standalone ``.bin`` shipped as a ``.canopus``
package resource. By default the v9 files go to ``build/manager-resources/``.
For Band 9 Pro, --lvgl-v8 writes just the launcher icon to
``build/manager-resources-v8/logo.bin``. The semantic UI needs no images.
At install the package extractor drops resources into the module data root,
so the module reads them by name and never carries image bytes inside the ELF.

The corresponding ``src/generated/manager_assets*.inc`` table holds only the
file names and byte lengths used at runtime to check each extracted resource.

Run --check in CI to verify pixels and generated-file drift.
"""
import argparse
from pathlib import Path
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parents[1]
RESOURCE_DIR = ROOT / 'build/manager-resources'
OUTPUT = ROOT / 'src/generated/manager_assets.inc'
V8_RESOURCE_DIR = ROOT / 'build/manager-resources-v8'
V8_OUTPUT = ROOT / 'src/generated/manager_assets_v8.inc'
V8_HEADER = struct.Struct('<I')
HEADER = struct.Struct('<BBHHHHH')
LOGO = ('logo', 'logo.png')
ASSETS = [
    ('status-running', 'images/status-running.png'),
    ('status-config-error', 'images/status-config-error.png'),
    ('status-unresponsive', 'images/status-unresponsive.png'),
    ('reload', 'images/reload.png'),
    ('reload-wide', 'images/reload-wide.png'),
    ('del', 'images/del.png'),
    ('del-wide', 'images/del-wide.png'),
    ('none', 'images/none.png'),
    ('check', 'images/true.png'),
    ('uncheck', 'images/false.png'),
    LOGO,
]
V8_ASSETS = [LOGO]


def paeth(a, b, c):
    p = a + b - c
    distances = (abs(p - a), abs(p - b), abs(p - c))
    return (a, b, c)[distances.index(min(distances))]


def read_png(path):
    data = path.read_bytes()
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError(f'{path}: not PNG')
    cursor, compressed, dimensions = 8, bytearray(), None
    while cursor < len(data):
        length, = struct.unpack_from('>I', data, cursor)
        kind = data[cursor + 4:cursor + 8]
        body = data[cursor + 8:cursor + 8 + length]
        expected, = struct.unpack_from('>I', data, cursor + 8 + length)
        if zlib.crc32(kind + body) != expected:
            raise ValueError(f'{path}: PNG CRC mismatch')
        if kind == b'IHDR':
            width, height, depth, color, method, filtering, interlace = struct.unpack('>IIBBBBB', body)
            if (depth, color, method, filtering, interlace) != (8, 6, 0, 0, 0):
                raise ValueError(f'{path}: expected noninterlaced RGBA8')
            dimensions = width, height
        elif kind == b'IDAT':
            compressed.extend(body)
        elif kind == b'IEND':
            break
        cursor += length + 12
    if dimensions is None:
        raise ValueError(f'{path}: missing PNG header')
    width, height = dimensions
    stride = width * 4
    raw = zlib.decompress(compressed)
    if len(raw) != height * (stride + 1):
        raise ValueError(f'{path}: invalid PNG scanline length')
    rows, prior = bytearray(), bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        filter_kind = raw[start]
        row = bytearray(raw[start + 1:start + 1 + stride])
        if filter_kind > 4:
            raise ValueError(f'{path}: unknown PNG filter')
        for i in range(stride):
            a = row[i - 4] if i >= 4 else 0
            b = prior[i]
            c = prior[i - 4] if i >= 4 else 0
            prediction = (0, a, b, (a + b) // 2, paeth(a, b, c))[filter_kind]
            row[i] = (row[i] + prediction) & 255
        rows.extend(row)
        prior = row
    return width, height, bytes(rows)


def bgra_pixels(rgba):
    bgra = bytearray(rgba)
    bgra[0::4], bgra[2::4] = rgba[2::4], rgba[0::4]
    return bgra


def to_lvgl(width, height, rgba, *, lvgl_v8=False):
    if lvgl_v8:
        # N67 uses LV_IMG_CF_TRUE_COLOR_ALPHA with 32-bit colour. The v8
        # header packs two 11-bit dimensions and has no stride field.
        if not (0 < width < 2048 and 0 < height < 2048):
            raise ValueError('invalid LVGL v8 dimensions')
        return V8_HEADER.pack(5 | (width << 10) | (height << 21)) + bgra_pixels(rgba)
    colors = list(dict.fromkeys(zip(rgba[0::4], rgba[1::4], rgba[2::4], rgba[3::4])))
    if len(colors) <= 256:
        lookup = {color: index for index, color in enumerate(colors)}
        palette = b''.join(bytes((b, g, r, a)) for r, g, b, a in colors).ljust(1024, b'\0')
        indices = bytes(lookup[pixel] for pixel in zip(rgba[0::4], rgba[1::4], rgba[2::4], rgba[3::4]))
        return HEADER.pack(0x19, 0x0a, 0, width, height, width, 0) + palette + indices
    return HEADER.pack(0x19, 0x10, 0, width, height, width * 4, 0) + bgra_pixels(rgba)


def v9_pixels(image, width, height):
    magic, color, flags, w, h, stride, reserved = HEADER.unpack_from(image)
    if (magic, flags, w, h, reserved) != (0x19, 0, width, height, 0):
        raise ValueError('incorrect LVGL v9 header')
    if color == 0x0a:
        if stride != width or len(image) != 1036 + width * height:
            raise ValueError('incorrect I8 image size')
        pixels = b''.join(image[12 + index * 4:16 + index * 4] for index in image[1036:])
    elif color == 0x10:
        if stride != width * 4 or len(image) != 12 + width * height * 4:
            raise ValueError('incorrect ARGB8888 image size')
        pixels = image[12:]
    else:
        raise ValueError('unexpected LVGL color format')
    return pixels


def verify_image(image, width, height, rgba, *, lvgl_v8=False):
    if lvgl_v8:
        if len(image) != V8_HEADER.size + width * height * 4:
            raise ValueError('incorrect LVGL v8 image size')
        header, = V8_HEADER.unpack_from(image)
        if (header & 0x3ff, (header >> 10) & 0x7ff, header >> 21) != (5, width, height):
            raise ValueError('incorrect LVGL v8 header')
        pixels = image[V8_HEADER.size:]
    else:
        pixels = v9_pixels(image, width, height)
    if pixels[0::4] != rgba[2::4] or pixels[1::4] != rgba[1::4] or pixels[2::4] != rgba[0::4] or pixels[3::4] != rgba[3::4]:
        raise ValueError('pixel or alpha mismatch')


def build_resources(*, lvgl_v8=False):
    """Return {filename: image_bytes} and the .inc metadata text."""
    records, files, raw_total = [], {}, 0
    for name, source in V8_ASSETS if lvgl_v8 else ASSETS:
        path = ROOT / 'assets/manager' / source
        width, height, rgba = read_png(path)
        image = to_lvgl(width, height, rgba, lvgl_v8=lvgl_v8)
        verify_image(image, width, height, rgba, lvgl_v8=lvgl_v8)
        filename = f'{name}.bin'
        files[filename] = image
        records.append(f'    {{"{filename}", {len(image)}u}},')
        raw_total += len(image)
    option = ' --lvgl-v8' if lvgl_v8 else ''
    lines = [f'/* Generated by scripts/generate-manager-assets.py{option}; do not edit. */']
    count = '' if lvgl_v8 else 'RH_MANAGER_ASSET_COUNT'
    lines.extend([f'static const struct asset_record asset_records[{count}] = {{', *records, '};', ''])
    return files, '\n'.join(lines), raw_total


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--lvgl-v8', action='store_true', help='generate Band 9 Pro CF5 launcher icon')
    parser.add_argument('--rw6', action='store_true', help='also generate the P65 117px launcher icon (Pillow)')
    args = parser.parse_args()
    if args.rw6 and args.lvgl_v8:
        parser.error('--rw6 requires LVGL v9')
    resource_dir, output = (V8_RESOURCE_DIR, V8_OUTPUT) if args.lvgl_v8 else (RESOURCE_DIR, OUTPUT)
    files, content, raw_total = build_resources(lvgl_v8=args.lvgl_v8)
    if args.rw6:
        from PIL import Image
        with Image.open(ROOT / 'assets/manager/logo.png') as src:
            icon = src.convert('RGBA').resize((111, 111), Image.Resampling.LANCZOS)
        canvas = Image.new('RGBA', (117, 117))
        canvas.paste(icon, (3, 3))
        if canvas.getchannel('A').point(lambda a: 255 if a >= 128 else 0).getbbox() != (3, 3, 114, 114):
            raise ValueError('P65 launcher silhouette must match the Manager icon')
        image = to_lvgl(117, 117, canvas.tobytes())
        verify_image(image, 117, 117, canvas.tobytes())
        files['logo-rw6.bin'] = image
        raw_total += len(image)
    if args.check:
        bad = [] if output.exists() and output.read_text() == content else [output]
        for filename, image in files.items():
            target = resource_dir / filename
            if not target.exists() or target.read_bytes() != image:
                bad.append(target)
        if bad:
            command = Path(__file__).name + (' --lvgl-v8' if args.lvgl_v8 else '')
            for path in bad:
                print(f'{path.relative_to(ROOT)} is stale; run {command}', file=sys.stderr)
            return 1
    else:
        resource_dir.mkdir(parents=True, exist_ok=True)
        for filename, image in files.items():
            (resource_dir / filename).write_bytes(image)
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(content)
    noun = 'resource' if len(files) == 1 else 'resources'
    print(f'{len(files)} {noun} verified: {raw_total:,} image bytes as .canopus package resources')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
