"""Host-only tests for the Band 9 Pro archive reader and LVGL v8 image codec."""
from pathlib import Path
import json
import os
import random
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from n67_images import (MAGIC, launcher_images, pack_rle, parse_i8, records,
                        resource_id, unpack_rle)
from n67_pack import calendar_layout


class Images(unittest.TestCase):
    def test_theme_calendar(self):
        days = ['周' + d for d in '一二三四五六日']
        spec = dict(type='text', align='center', x=0)
        source = dict(month={'type':'none'},
                      day=dict(spec, y=11, size=42, color='#1c2630'),
                      weekday=dict(spec, y=-26, size=20, color='#00B7FF', context=days))
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder).resolve()
            self.assertIsNone(calendar_layout(root, 112))
            def convert():
                (root / 'calendar.json').write_text(json.dumps(source))
                return calendar_layout(root, 112)
            layout = convert()
            self.assertEqual(layout['day'], dict(spec, y=9, size=32, color='#1C2630'))
            self.assertEqual(layout['weekday'], dict(spec, y=-23, size=16, color='#00B7FF',
                                                     context=days))
            days[4] = 'Fri'
            self.assertEqual(convert()['weekday']['context'][4], 'Fri')
            for invalid in ('', 'a\nb', 'a'*64):
                days[4] = invalid
                with self.assertRaises(ValueError):
                    convert()
            days.pop()
            with self.assertRaises(ValueError):
                convert()

    def test_archive(self):
        self.assertEqual(resource_id('launcher'), 0xa34b7b72)
        self.assertEqual(resource_id('heartrate.rle'), 0x5c54a551)
        header = struct.pack('<4sIII', b'EGMI', resource_id('launcher'), 1, 0)
        entry = struct.pack('<III', 7, 28, 4)
        good = header + entry + b'DATA'
        self.assertEqual(records(good, 'launcher'), {7: b'DATA'})
        with self.assertRaises(ValueError):
            records(good, 'settings')
        for blob in (good[:-1], good[:20], header + bytes(12), b'BAD!' + good[4:]):
            with self.assertRaises(ValueError):
                records(blob, 'launcher')

    def test_rle(self):
        self.assertEqual(unpack_rle(b'\x03a\x82bc', 5), b'aaabc')
        rng = random.Random(67)
        for n in (1, 2, 3, 126, 127, 128, 253, 254, 255, 10240):
            for raw in (bytes(n), rng.randbytes(n), (b'foo\0'*n)[:n]):
                self.assertEqual(unpack_rle(pack_rle(raw), len(raw)), raw)
        for blob in (b'\x00a', b'\x80', b'\x83ab', b'\x04a', b'\x03', b'\x02a'):
            with self.assertRaises(ValueError):
                unpack_rle(blob, 3)

    def test_images(self):
        data = bytes(1024) + bytes(range(6))
        header = struct.pack('<I', 10 | 3<<10 | 2<<21)
        raw = header + data
        compressed = header + struct.pack('<II', MAGIC, len(data)<<4 | 1) + pack_rle(data)
        for binary, rle in ((raw, False), (compressed, True)):
            self.assertEqual(parse_i8(binary, rle), (3, 2, data))
            for invalid in (binary[:-1], binary+b'x', b'\x19'+binary[1:], b'', binary[:4]):
                with self.assertRaises(ValueError):
                    parse_i8(invalid, rle)
            with self.assertRaises(ValueError):
                parse_i8(binary, not rle)

    @unittest.skipUnless(os.getenv('N67_LAUNCHER') and os.getenv('RESOURCE_HOOK_FIRMWARE'),
                         'optional stock launcher.res and exact AP')
    def test_mirage_launcher(self):
        table = launcher_images(os.environ['RESOURCE_HOOK_FIRMWARE'], os.environ['N67_LAUNCHER'])
        self.assertEqual(len(table), 46)
        icons = [name for name, data in table.items()
                 if parse_i8(data, name.endswith('.rle'))[:2] == (96, 96)]
        self.assertEqual(len(icons), 36)
        self.assertEqual([name for name in icons if name.endswith('.bin')], ['calendar_icon.bin'])


if __name__ == '__main__':
    unittest.main()
