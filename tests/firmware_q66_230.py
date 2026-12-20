"""Run .230 LVGL driver, visibility and font path instructions on synthetic RAM."""
import hashlib
import os
from pathlib import Path
import struct
import unittest

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB
from unicorn.arm_const import (UC_CPU_ARM_CORTEX_M33, UC_ARM_REG_LR, UC_ARM_REG_PC,
                               UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R4, UC_ARM_REG_SP)

from test_target_230 import PACK, ROOT, SHA, value

BASE = 0x0c0c0000
STOP = 0x1c700000
DISPLAY, SCREENS, SCREEN, CHILD, AREA = (0x20010000, 0x20011000, 0x20012000, 0x20013000, 0x20014000)


class NativeLVGL230(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        local = ROOT / 'build/firmware-analysis/vela_ap_4.100.230.bin'
        path = os.environ.get('RH_AP_230') or os.environ.get('RESOURCE_HOOK_FIRMWARE')
        if not path:
            path = local if local.is_file() else PACK.parents[1] / 'fwbins' / PACK.name / 'vela_ap.bin'
        cls.ap = Path(path).read_bytes()
        if hashlib.sha256(cls.ap).hexdigest() != SHA:
            raise RuntimeError('expected the exact .230 AP')

    def setUp(self):
        self.cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        self.cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M33)
        for start in (BASE, BASE + 0x20000000):
            self.cpu.mem_map(start, (len(self.ap) + 4095) & ~4095)
            self.cpu.mem_write(start, self.ap)
        self.cpu.mem_map(0x20000000, 0x160000)
        self.cpu.mem_map(STOP, 4096)
        self.cpu.reg_write(UC_ARM_REG_SP, 0x20150000)

    def write(self, address, *words):
        self.cpu.mem_write(address, struct.pack('<' + 'I' * len(words), *words))

    def execute(self, entry, stop=STOP):
        self.cpu.reg_write(UC_ARM_REG_LR, STOP | 1)
        self.cpu.emu_start(entry | 1, stop, count=5000)
        self.assertEqual(self.cpu.reg_read(UC_ARM_REG_PC), stop)
        return self.cpu.reg_read(UC_ARM_REG_R0)

    def test_posix_registration_and_display_node_size(self):
        # Resume after the respective zero-fill calls with the initializer's LVGL root.
        self.cpu.reg_write(UC_ARM_REG_R4, value('RH_FW_UIKIT_SLOT'))
        self.execute(0xc3a958c, 0xc3a9592)
        self.execute(0xc3a9b8e, 0xc3a9ba6)
        for name, expected in [('FR_DISPLAY_LIST', 792), ('POSIX_DRIVER', ord('/')),
                               ('POSIX_CACHE_SIZE', 4096), ('POSIX_OPEN_SLOT', value('RH_FW_POSIX_OPEN'))]:
            self.assertEqual(self.cpu.mem_read(value('RH_FW_' + name), 4), struct.pack('<I', expected))

    def test_posix_open_path_and_fd_zero(self):
        path = b'data/canopus/m.corona/themes/test/icon.bin'
        seen = []

        def opened(cpu, pc, size, context):
            address = cpu.reg_read(UC_ARM_REG_R0)
            seen.append((bytes(cpu.mem_read(address, len(path) + 2)), cpu.reg_read(UC_ARM_REG_R1)))
            cpu.reg_write(UC_ARM_REG_R0, 0)
            cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

        def copy(cpu, pc, size, context):
            dst, src, length = (cpu.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2))
            cpu.mem_write(dst, bytes(cpu.mem_read(src, length)))
            cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

        # The formatter's memcpy thunk calls ROM outside the AP.
        self.cpu.mem_map(0x26b000, 4096)
        self.cpu.hook_add(UC_HOOK_CODE, copy, None, 0x26bea0, 0x26bea0)
        self.cpu.hook_add(UC_HOOK_CODE, opened, None, 0xc342c54, 0xc342c54)
        self.cpu.mem_write(AREA, path + b'\0')
        self.cpu.reg_write(UC_ARM_REG_R0, value('RH_FW_POSIX_DRIVER'))
        self.cpu.reg_write(UC_ARM_REG_R1, AREA)
        self.cpu.reg_write(UC_ARM_REG_R2, 2)
        self.assertEqual(self.execute(value('RH_FW_POSIX_OPEN')), 1)
        self.assertEqual(seen, [(b'/' + path + b'\0', 1)])

    def test_font_resolver_walks_past_nonmatching_family(self):
        manager, first, second = 0x20018000, 0x20019000, 0x2001a000
        day, week = value('RH_CN_FONT_NAME_DAY'), value('RH_CN_FONT_NAME_WEEK')
        self.write(manager + 24, 8, first, second)
        self.write(first, week, 0x2001b000, 0, second)
        self.write(second, day, 0x2001c000, first, 0)
        comparisons = []

        def compare(cpu, pc, size, context):
            def string(reg):
                return bytes(cpu.mem_read(cpu.reg_read(reg), 32)).split(b'\0', 1)[0]
            a, b = string(UC_ARM_REG_R0), string(UC_ARM_REG_R1)
            comparisons.append((a, b))
            cpu.reg_write(UC_ARM_REG_R0, int(a != b))
            cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

        self.cpu.mem_map(0x26c000, 4096)
        self.cpu.hook_add(UC_HOOK_CODE, compare, None, 0x26c094, 0x26c094)
        self.cpu.reg_write(UC_ARM_REG_R0, manager)
        self.cpu.reg_write(UC_ARM_REG_R1, day)
        self.assertEqual(self.execute(value('RH_FW_FONT_RESOLVE_PATH')), 0x2001c000)
        self.assertEqual(comparisons, [(b'MiSans-Medium', b'MiSans-Demibold'),
                                       (b'MiSans-Medium', b'MiSans-Medium')])

    def test_visibility_clips_and_rejects_hidden_or_inactive_objects(self):
        self.write(value('RH_FW_FR_DISPLAY_LIST'), 792, DISPLAY, DISPLAY)
        self.write(value('RH_FW_DISPLAY_SLOT'), DISPLAY)
        self.write(DISPLAY, 212, 520)
        for key, pixels in [('WIDTH', 212), ('HEIGHT', 520)]:
            self.cpu.reg_write(UC_ARM_REG_R0, 0)
            self.assertEqual(self.execute(value('RH_FW_DISPLAY_' + key)), pixels)
        self.write(DISPLAY + 692, SCREENS, SCREEN)
        self.write(DISPLAY + 720, 1)
        self.write(SCREENS, SCREEN)
        self.write(SCREEN + 28, 0, 0, 211, 519)
        self.write(CHILD + 4, SCREEN)
        self.write(CHILD + 28, 10, 20, 220, 320)

        def visible():
            self.write(AREA, 0, 0, 211, 519)
            self.cpu.reg_write(UC_ARM_REG_R0, CHILD)
            self.cpu.reg_write(UC_ARM_REG_R1, AREA)
            return self.execute(value('RH_LB_VISIBLE_AREA'))

        self.assertEqual(visible(), 1)
        # The stock transform at 0xc383e54 expands the far corners by one.
        self.assertEqual(struct.unpack('<4i', self.cpu.mem_read(AREA, 16)), (10, 20, 212, 321))
        for obj in (CHILD, SCREEN):
            self.write(obj + 44, 1)
            self.assertEqual(visible(), 0)
            self.write(obj + 44, 0)
        self.write(DISPLAY + 696, 0)
        self.assertEqual(visible(), 0)
        self.write(DISPLAY + 700, SCREEN)
        self.assertEqual(visible(), 1)
        self.write(CHILD + 28, 212, 0, 420, 519)
        self.assertEqual(visible(), 0)


if __name__ == '__main__':
    unittest.main(verbosity=2)
