"""Read N67 EGMI image archives and encode the launcher’s LVGL 8 indexed images."""
from pathlib import Path
import hashlib
import re
import struct

TARGET = 'xiaomi-band-9-pro-3.1.190'
AP_SHA256 = '3e264bc267431ec71843cc7c2e4acd928b9280ea39ee1cd888636adcebabf82f'
LAUNCHER_SHA256 = 'b4f7ecbba60bcea271cf06c6cb9050dfe1cc953eff7b6cd1ca1a44069841307d'
LAUNCHER = '/system/image/launcher/'
MAGIC = 0x5aa521e0


def checked(path, expected):
    data = Path(path).read_bytes()
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError(f'{path} does not match {TARGET}')
    return data


def resource_id(name):
    """The EGMI directory index is a 32-bit polynomial over filename bytes."""
    value = 0
    for byte in name.encode('utf-8'):
        value = (value * 1313 + byte) & 0xffffffff
    return value


def records(blob, group):
    if len(blob) < 16 or blob[:4] != b'EGMI':
        raise ValueError('Invalid image archive')
    key, count = struct.unpack_from('<II', blob, 4)
    start = 16 + 12 * count
    if key != resource_id(group) or start > len(blob):
        raise ValueError('Wrong resource group or truncated index')
    result = {}
    for index in range(count):
        key, offset, size = struct.unpack_from('<III', blob, 16 + 12 * index)
        if key in result or offset < start or size < 4 or offset + size > len(blob):
            raise ValueError(f'Invalid resource index entry {index}')
        result[key] = blob[offset:offset + size]
    return result


def launcher_images(ap_path, launcher_path):
    ap = checked(ap_path, AP_SHA256)
    table = records(checked(launcher_path, LAUNCHER_SHA256), 'launcher')
    names = set(re.findall(rb'S:/system/image/launcher/([A-Za-z0-9_]+\.(?:bin|rle))\x00', ap))
    return {n.decode(): table[resource_id(n.decode())] for n in sorted(names)
            if resource_id(n.decode()) in table}


def unpack_rle(encoded, size):
    out = bytearray()
    pos = 0
    while pos < len(encoded):
        op = encoded[pos]
        count = op & 127
        pos += 1
        used = count if op & 128 else 1
        if not count or pos + used > len(encoded) or len(out) + count > size:
            raise ValueError('Invalid or truncated RLE run')
        if op & 128:
            out.extend(encoded[pos:pos+count])
        else:
            out.extend([encoded[pos]] * count)
        pos += used
    if len(out) != size:
        raise ValueError('Truncated RLE image')
    return bytes(out)


def pack_rle(data):
    out = bytearray()
    pos = 0
    while pos < len(data):
        end = pos + 1
        while end < min(pos + 127, len(data)) and data[end] == data[pos]:
            end += 1
        if end - pos >= 3:
            out.extend((end-pos, data[pos]))
        else:
            while end < min(pos + 127, len(data)):
                if end + 2 < len(data) and data[end] == data[end+1] == data[end+2]:
                    break
                end += 1
            out.append(128 | (end-pos))
            out.extend(data[pos:end])
        pos = end
    return bytes(out)


def parse_i8(data, rle):
    if len(data) < (12 if rle else 4):
        raise ValueError('Truncated header')
    header, = struct.unpack_from('<I', data)
    w, h = (header >> 10) & 2047, header >> 21
    if header & 1023 != 10 or not w or not h:
        raise ValueError('Expected LVGL 8 indexed 8-bit image')
    size = 1024 + w*h
    if rle:
        magic, layout = struct.unpack_from('<II', data, 4)
        if magic != MAGIC or layout != (size << 4) | 1:
            raise ValueError('Unexpected RLE layout')
        body = unpack_rle(data[12:], size)
    else:
        body = data[4:]
    if len(body) != size:
        raise ValueError('Wrong image length')
    return w, h, body


def decode_i8(data, rle):
    from PIL import Image
    w, h, body = parse_i8(data, rle)
    pixels = b''.join(body[4*i:4*i+4] for i in body[1024:])
    return Image.frombytes('RGBA', (w, h), pixels, 'raw', 'BGRA')


def encode_i8(image, rle):
    from PIL import Image
    w, h = image.size
    if not 0 < w < 2048 or not 0 < h < 2048:
        raise ValueError('Invalid LVGL 8 image size')
    rgba = image.convert('RGBA')
    if rgba.getcolors(256) is None:
        rgba = rgba.quantize(colors=256, method=Image.Quantize.FASTOCTREE,
                             dither=Image.Dither.NONE).convert('RGBA')
    pixels = list(rgba.getdata())
    lookup = {pixel: i for i, pixel in enumerate(dict.fromkeys(pixels))}
    palette = b''.join(bytes((b, g, r, a)) for r, g, b, a in lookup).ljust(1024, b'\0')
    body = palette + bytes(lookup[pixel] for pixel in pixels)
    header = struct.pack('<I', 10 | (w << 10) | (h << 21))
    if rle:
        header += struct.pack('<II', MAGIC, (len(body) << 4) | 1)
        body = pack_rle(body)
    data = header + body
    if decode_i8(data, rle).tobytes() != rgba.tobytes():
        raise ValueError('Pixel or alpha mismatch after encoding')
    return data
