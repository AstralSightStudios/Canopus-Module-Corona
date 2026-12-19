#!/usr/bin/env python3
"""Run the exact Corona ELF with the 3.1.190 LVGL v8 filesystem in Unicorn.

The module, Canopus pointer service, LVGL image LRU, decoder dispatcher,
filesystem and mapped S: callbacks execute as Thumb code. File storage,
libc, allocation, diagnostics and the final image surface are modelled.
"""
import datetime
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE
from unicorn.arm_const import (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2,
                               UC_ARM_REG_R3, UC_ARM_REG_PC, UC_ARM_REG_LR, UC_ARM_REG_SP)

ROOT = Path(__file__).resolve().parents[1]
SDK = Path(os.environ.get('CANOPUS_ROOT', ROOT.parent / 'Canopus'))
sys.path.insert(0, str(ROOT / 'tools'))
from n67_images import TARGET, AP_SHA256, checked, LAUNCHER, parse_i8, MAGIC, pack_rle, launcher_images

XIP = 0x0c080000
STACK, EXIT = 0x201f0000, 0x201ff000
PATH, OBJ, BUF, COUNT = 0x20110000, 0x20111000, 0x20112000, 0x20140000
REGS = (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)
DATA = '/data/canopus/m.corona/'
CACHE_API, LRU = 0x200bf37c, 0x200c0460


def firmware():
    override = os.environ.get('RESOURCE_HOOK_FIRMWARE')
    if not override:
        sys.path.insert(0, str(SDK / 'scripts'))
        from fwlocate import locate
        override = locate(TARGET)
    if not override:
        raise FileNotFoundError('Set RESOURCE_HOOK_FIRMWARE to the 3.1.190 vela_ap.bin')
    return checked(override, AP_SHA256)


def link_runner(work):
    payload = os.environ.get('RESOURCE_HOOK_PAYLOAD')
    module = Path(payload) / 'resource-hook.elf' if payload else ROOT / 'build' / TARGET / 'corona.elf'
    cc = os.environ.get('CLANG', 'clang')
    ld = os.environ.get('LD_LLD') or shutil.which('ld.lld')
    if not ld:
        base = subprocess.check_output(['rustc', '--print', 'target-libdir'], text=True).strip()
        ld = str(Path(base).parent / 'bin/gcc-ld/ld.lld')
    inputs = [module]
    for file in (ROOT / 'tests/n67_services.c', ROOT / 'tests/n67_decoder.c',
                 SDK / 'runtime/hook/canopus_hook.c'):
        out = work / (file.stem + '.o')
        subprocess.run([cc, '--target=arm-none-eabi', '-mcpu=cortex-m33', '-mthumb',
                        '-mfloat-abi=soft', '-ffreestanding', '-fno-builtin', '-Os',
                        '-DRH_NATIVE_MANAGER=1', '-DRH_TARGET_N67=1', '-I'+str(ROOT/'include'),
                        '-I'+str(SDK/'sdk/c'), '-I'+str(SDK/'runtime/hook'),
                        '-c', file, '-o', out], check=True)
        inputs.append(out)
    out = work / 'runner.elf'
    subprocess.run([ld, '-Ttext=0x10000000', '-e', 'fixture_activate', *inputs, '-o', out], check=True)
    return out


def symbol(name):
    table = SDK / 'targets' / TARGET / 'symbols'
    record = json.loads((table / f'{TARGET}.nuttx.{name}.json').read_text())
    assert record['provenance']['firmware_sha256'] == AP_SHA256
    return int(record['entry_address'], 0)


class Runner:
    def __init__(self, ap, binary):
        self.uc = uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        for addr in (XIP, XIP+0x20000000):
            uc.mem_map(addr, (len(ap)+4095) & ~4095)
            uc.mem_write(addr, ap)
        uc.mem_map(0x20000000, 0x200000)
        uc.mem_map(0x3d000000, 0x100000)
        uc.mem_map(0x10000000, 0x100000)
        with binary.open('rb') as stream:
            elf = ELFFile(stream)
            for seg in elf.iter_segments():
                if seg['p_type'] == 'PT_LOAD' and seg['p_vaddr'] >= 0x10000000:
                    uc.mem_write(seg['p_vaddr'], seg.data())
            self.syms = {s.name: s['st_value'] for s in elf.get_section_by_name('.symtab').iter_symbols()}
        # AP callback vectors, with header and list layout observed on a stock
        # Mirage n67cn boot. The SRAM nodes themselves belong to this runner.
        self.posix = self.u32(0x0c23e47c)
        p = struct.unpack('<6I', uc.mem_read(0x0c23e4c0, 24))
        self.archive, first, registry, *rest = struct.unpack('<8I', uc.mem_read(0x0c36d2b0, 32))
        s = (first, *rest)
        self.words(self.posix, 0x1000002f, 0, *p)
        self.words(self.archive, ord('S'), 0, *s)
        self.words(registry, 4, 0x3d001000, 0x3d001010)
        self.words(0x3d001000, self.archive, 0, 0x3d001010)
        self.words(0x3d001010, self.posix, 0x3d001000, 0)
        # AP initializer for lv_img_cache_lru. 44-byte entries, 128 slots.
        uc.mem_write(CACHE_API, bytes(uc.mem_read(0x0c4be67c, 12)))
        self.words(LRU, 44, 0, 0, 128 << 16, 0xd00000)
        self.old = (p, s)
        self.disk = {}
        self.files = {}
        self.next_fd = 3
        self.fallback = 0
        self.stock = {}
        # libc formatting and descriptor I/O sit below the real LVGL driver.
        for name in ('open', 'read', 'lseek', 'close', 'errno_location'):
            self.stub(symbol(name), getattr(self, 'sys_'+name))
        self.stub(0x0c0e8350, self.format_path)
        self.stub(0x0c0f1170, lambda *_: 0x20141000)
        self.stub(0x0c2597ec, lambda *_: 0)
        self.stub(first, self.original_archive)
        self.stub(0x0c0e6740, self.zero)

    def u32(self, addr):
        if isinstance(addr, str):
            addr = self.syms[addr]
        return struct.unpack('<I', self.uc.mem_read(addr, 4))[0]

    def words(self, addr, *values):
        self.uc.mem_write(addr, struct.pack('<'+'I'*len(values), *values))

    def string(self, ptr):
        return bytes(self.uc.mem_read(ptr, 256)).split(b'\0')[0].decode()

    def call(self, name, *args):
        addr = self.syms[name] if isinstance(name, str) else name
        uc = self.uc
        for reg, value in zip(REGS, args):
            uc.reg_write(reg, value)
        uc.reg_write(UC_ARM_REG_SP, STACK)
        if args[4:]:
            self.words(STACK, *args[4:])
        uc.reg_write(UC_ARM_REG_LR, EXIT | 1)
        try:
            uc.emu_start(addr | 1, EXIT, count=3000000)
        except Exception as exc:
            raise RuntimeError(f'ARM {name} PC={uc.reg_read(UC_ARM_REG_PC):#x} '
                               f'LR={uc.reg_read(UC_ARM_REG_LR):#x}') from exc
        assert uc.reg_read(UC_ARM_REG_PC) == EXIT, f'ARM instruction budget exceeded for {name}'
        return uc.reg_read(UC_ARM_REG_R0)

    def stub(self, addr, func):
        def callback(uc, address, size, cookie):
            result = func(*(uc.reg_read(r) for r in REGS))
            uc.reg_write(UC_ARM_REG_R0, result & 0xffffffff)
            uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))
        addr &= ~1
        self.uc.hook_add(UC_HOOK_CODE, callback, begin=addr, end=addr)

    def zero(self, ptr, size, *_):
        assert ((ptr == 0x20141000 and size == 16) or
                (STACK-4096 <= ptr < STACK and size in (40, 44)))
        self.uc.mem_write(ptr, bytes(size))
        return ptr

    def format_path(self, out, limit, fmt, name):
        pattern = self.string(fmt)
        assert pattern in ('/%s', '%s', '%d')
        value = (pattern % (name if pattern == '%d' else self.string(name))).encode()
        assert len(value) < limit
        self.uc.mem_write(out, value+b'\0')
        return len(value)

    def sys_open(self, addr, flags, *_):
        assert flags == 1
        path = self.string(addr)
        if path not in self.disk:
            return -1
        fd = self.next_fd
        self.next_fd += 1
        self.files[fd] = [self.disk[path], 0]
        return fd

    def sys_read(self, fd, buf, length, _):
        data, offset = self.files[fd]
        read = data[offset:offset+length]
        self.uc.mem_write(buf, read)
        self.files[fd][1] += len(read)
        return len(read)

    def sys_lseek(self, fd, _, lo, hi):
        origin = self.u32(self.uc.reg_read(UC_ARM_REG_SP))
        data, offset = self.files[fd]
        delta = (hi << 32) | lo
        if delta >= 1 << 63:
            delta -= 1 << 64
        pos = (0, offset, len(data))[origin] + delta
        self.uc.reg_write(UC_ARM_REG_R1, 0 if pos >= 0 else 0xffffffff)
        self.files[fd][1] = pos
        return pos

    def sys_close(self, fd, *_):
        del self.files[fd]
        return 0

    def sys_errno_location(self, *_):
        self.words(0x20142000, 2)
        return 0x20142000

    def original_archive(self, driver, name, mode, _):
        assert driver == self.archive and self.string(name).startswith('/')
        self.fallback += 1
        if self.stock:
            self.archive_bytes = self.stock[self.string(name)]
            self.words(0x200d0e48+0x14, len(self.archive_bytes), 0, 0x3d008000)
        return 0x3d008000

    def config(self, text):
        data = text.encode()
        assert len(data) <= 32768
        self.uc.mem_write(self.syms['fixture_config'], data + b'\0')

    def check_stock(self):
        # A 15-byte archive member on the first shared FILE stream. Exercise
        # the original N67 read/tell callbacks before module activation.
        handle = 0x3d008000
        self.words(0x200d0e48+0x14, 15, 0, handle)
        self.stub(0x0c0e9f18, lambda buf, unit, count, stream: min(count, 3))
        assert self.invoke(self.archive, 5, handle, COUNT) == 0 and self.u32(COUNT) == 15
        assert self.invoke(self.archive, 2, handle, BUF, 5, COUNT) == 12 and self.u32(COUNT) == 15
        assert self.invoke(self.archive, 2, handle, BUF, 3, COUNT) == 0 and self.u32(COUNT) == 3
        assert self.invoke(self.archive, 5, handle, COUNT) == 0 and self.u32(COUNT) == 15

    def start(self):
        self.call('canopus_hook_engine_init')
        self.call('rh_module_entry', self.syms['fixture_context'])
        assert self.u32('fixture_registered') == 1
        assert self.call('rh_platform_driver_valid') == 1
        assert self.call('fixture_activate', 0) == 0
        assert self.u32('fixture_calls') == 6
        assert self.call('rh_platform_driver_valid') == 1

    def open(self, name):
        self.uc.mem_write(PATH, name.encode()+b'\0')
        self.uc.mem_write(OBJ, bytes(32))
        assert self.call(0x0c2598ac, OBJ, PATH, 2) == 0
        assert self.u32(OBJ+4) == (self.archive if name.startswith('S:') else self.posix)
        return self.u32(OBJ)

    def invoke(self, driver, method, handle, *args):
        return self.call(self.u32(driver+8+4*method), driver, handle, *args)

    def check_file(self, name, data):
        driver = self.archive if name.startswith('S:') else self.posix
        handle = self.open(name)
        assert handle and handle != 0x3d008000, name
        assert self.invoke(driver, 5, handle, COUNT) == 0
        assert self.u32(COUNT) == (len(data) if driver == self.archive else 0)
        assert self.invoke(driver, 2, handle, BUF, len(data), COUNT) == 0
        assert self.u32(COUNT) == len(data) and self.uc.mem_read(BUF, len(data)) == data
        if driver == self.archive:
            self.words(COUNT, 1234)
            assert self.invoke(driver, 2, handle, BUF, 1, COUNT) == 12
            assert self.u32(COUNT) == 1234
        assert self.invoke(driver, 4, handle, 4, 0) == 0
        assert self.invoke(driver, 2, handle, BUF, 4, COUNT) == 0
        assert self.uc.mem_read(BUF, 4) == data[4:8]
        assert self.invoke(driver, 1, handle) == 0
        assert not self.files


class ImageCache:
    """Run lv_img_cache_lru and lv_img_decoder_{open,close} from the AP."""
    def __init__(self, r, stock):
        self.r = r
        r.stock = stock
        self.open = r.u32(CACHE_API)
        self.next = 0x3d040000
        self.blocks = {}
        self.surfaces = {}
        self.closed = []
        decoder, close = 0x3d035000, 0x201ae001
        r.words(0x200bf2e4, 20, decoder, decoder)
        r.words(decoder, r.syms['fixture_decoder_info'], r.syms['fixture_decoder_open'],
                0, close, 0, 0, 0)
        r.stub(close, self.close)
        r.stub(0x0c2578e8, self.allocate)
        r.stub(0x0c258498, self.free)
        r.stub(0x0c0e9f18, self.fread)
        r.stub(0x0c4b4888, lambda s, *_: len(r.string(s)))
        r.stub(0x0c4b4c78, lambda a, b, *_: int(r.string(a) != r.string(b)))
        r.stub(0x0c0e69b4, self.copy_string)
        r.stub(0x0c23a740, self.copy)

    def allocate(self, size, *_):
        ptr = self.next
        assert 0 < size < 512
        self.next += (size+7) & ~7
        assert self.next < 0x3d100000
        self.blocks[ptr] = size
        return ptr

    def free(self, ptr, *_):
        self.r.uc.mem_write(ptr, b'\xdd' * self.blocks.pop(ptr))
        return 0

    def fread(self, buf, unit, count, stream):
        assert stream == 0x3d008000 and unit == 1
        data = self.r.archive_bytes[:count]
        self.r.uc.mem_write(buf, data)
        return len(data)

    def copy_string(self, dst, src, *_):
        value = self.r.string(src).encode()+b'\0'
        assert self.blocks[dst] == len(value)
        self.r.uc.mem_write(dst, value)
        return dst

    def copy(self, dst, src, size, _):
        assert self.blocks[dst] == 52 and size == 44
        self.r.uc.mem_write(dst, bytes(self.r.uc.mem_read(src, size)))
        return dst

    def close(self, decoder, entry, *_):
        assert self.r.u32(entry) == decoder
        self.closed.append(self.r.string(self.r.u32(entry+4)))
        del self.surfaces[self.r.u32(entry+24)]
        return 0

    def read(self, path, *, hit=False, color=0):
        r = self.r
        src = 'S:' + path
        r.uc.mem_write(PATH, src.encode()+b'\0')
        before = r.u32('fixture_surface')
        entry = r.call(self.open, PATH, color, 0, 0)
        assert entry and r.string(r.u32(entry+4)) == src, src
        token = r.u32(entry+24)
        if hit:
            assert before == r.u32('fixture_surface') and token in self.surfaces, src
        else:
            assert token == before+1 == r.u32('fixture_surface'), src
            self.surfaces[token] = bytes(r.uc.mem_read(r.syms['fixture_encoded'],
                                                       r.u32('fixture_length')))
        assert not r.files
        assert r.u32(LRU+12) & 0xffff == len(self.surfaces)
        return self.surfaces[token]


def exercise(r):
    icon = struct.pack('<I', 5 | 2<<10 | 2<<21) + bytes(range(16))
    data = bytes(1024) + b'\0\1\0\1'
    rle = struct.pack('<III', 10 | 2<<10 | 2<<21, MAGIC, len(data)<<4 | 1) + pack_rle(data)
    r.disk[DATA+'themes/test/a.bin'] = icon
    r.disk[DATA+'themes/test/alarm.rle'] = rle
    r.config('S:'+LAUNCHER+'\tthemes/test/\n')
    r.check_stock()
    r.start()
    assert r.call('fixture_refresh') == 0
    r.check_file('S:'+LAUNCHER+'alarm.rle', rle)
    r.check_file('S:'+LAUNCHER+'a.bin', icon)
    r.check_file(LAUNCHER+'a.bin', icon)
    assert r.open('S:'+LAUNCHER+'missing.rle') == 0x3d008000
    assert not r.files
    print('PASS Cortex-M33 module activation, LVGL 8 POSIX + S: opens, read/seek/tell/close and fallback')
    return {LAUNCHER+'alarm.rle': rle}, 'S:'+LAUNCHER+'\tthemes/test/\n'


def check_cache(r, mapped, config):
    # The old launcher had decoded 26 stock images before activation. Six
    # cold keys were opened after activation and four were not yet on screen.
    first = ('vitality_scale', 'sport', 'sport_record', 'sport_lesson', 'sport_status', 'heartrate')
    cold = [LAUNCHER+n+'.rle' for n in first if LAUNCHER+n+'.rle' in mapped]
    later = {LAUNCHER+n for n in ('calendar.rle', 'calendar_icon.bin', 'schedule.rle', 'womenhealth.rle')}
    warm = [name for name in mapped if name not in cold and name not in later]
    if not warm:
        warm, cold = [next(iter(mapped))], []
    images = (launcher_images(os.environ['RESOURCE_HOOK_FIRMWARE'], os.environ['N67_LAUNCHER'])
              if os.environ.get('N67_LAUNCHER') and os.environ.get('RESOURCE_HOOK_FIRMWARE') else {})
    sample = struct.pack('<I', 5 | 1<<10 | 1<<21) + b'\x80\x80\x80\xff'
    stock = {name: images.get(name.split('/')[-1], sample) for name in mapped}
    other = '/system/image/other/keep.bin'
    stock[other] = sample
    cache = ImageCache(r, stock)
    assert cache.read(other) == sample
    for name in warm:
        assert cache.read(name) == stock[name]
    r.config(config)
    r.start()
    assert not cache.closed
    for name in cold:
        assert cache.read(name) == mapped[name]
    for name in warm:
        assert cache.read(name, hit=True) == stock[name]
    print(f'PASS before UI timer: {len(cold)} theme reads and {len(warm)} stale stock cache hits')
    assert r.call('fixture_refresh') == 0
    assert sorted(cache.closed) == sorted('S:'+k for k in warm+cold)
    assert cache.read(other, hit=True) == sample
    for name, payload in mapped.items():
        assert cache.read(name) == payload and cache.read(name, hit=True) == payload
    print(f'PASS after UI timer: {len(mapped)}/{len(mapped)} theme files cached and unrelated image retained')

    # An explicit reload at an unchanged path must evict all colour variants
    # of the same key. Native decoder close frees the src during this call.
    key = warm[0]
    assert cache.read(key, color=0xffffff) == mapped[key]
    cache.closed.clear()
    assert r.call('fixture_reload', 2) == 0
    assert sorted(cache.closed) == sorted(['S:'+k for k in mapped] + ['S:'+key])
    assert cache.read(key) == mapped[key]
    r.config('# system defaults\n')
    assert r.call('fixture_reload', 3) == 0
    for name in mapped:
        assert cache.read(name) == stock[name]
    r.config(config)
    assert r.call('fixture_reload', 4) == 0
    for name in mapped:
        assert cache.read(name) == mapped[name]
    assert cache.read(other, hit=True) == sample and not r.files
    assert len(cache.blocks) == 2 * (len(mapped)+1)
    print('PASS native LRU insert, hit, same-map reload, duplicate keys, restore and reapply')

    # Place the mapped keys behind a long unrelated prefix. Re-resolving
    # every earlier key after each removal would exceed the ARM step limit.
    keep = [other]
    while len(cache.surfaces) < 128:
        name = f'/system/image/app_{len(keep)}/unrelated.bin'
        stock[name] = sample
        assert cache.read(name) == sample
        keep.append(name)
    cache.closed.clear()
    assert r.call('fixture_reload', 5) == 0
    assert sorted(cache.closed) == sorted('S:'+k for k in mapped)
    assert len(cache.blocks) == 2 * len(keep)
    for name in keep:
        assert cache.read(name, hit=True) == sample
    print(f'PASS full 128-entry LRU: {len(mapped)} mapped evictions, {len(keep)} unrelated hits')


def check_calendar(r, files, config, layout=None):
    """Drive the stock launcher, new-day callback and app 69 publication.

    Clock, localization, LVGL object primitives and GPU are test doubles.
    Stock code chooses the date strings, composes the icon, finds its owner
    and dispatches the update. The snapshot fixture uses the real file LRU.
    """
    key = LAUNCHER+'calendar_icon.bin'
    slot, item, widget = 0x200cb67c, 0x3d030000, 0x3d031000
    new_day, event, category = 0x0c2a4638, 0x20147000, 0x2c673054
    assert r.string(r.u32(category)) == 'event_new_day'
    if key in files:
        theme = files[key]
    else:
        theme = struct.pack('<I', 10 | 96<<10 | 96<<21) + bytes(1024) + b'\x02'*9216
        config = key+'\tthemes/test/calendar_icon.bin\n'
        r.disk[DATA+'themes/test/calendar_icon.bin'] = theme
    if os.environ.get('N67_LAUNCHER') and os.environ.get('RESOURCE_HOOK_FIRMWARE'):
        stock = launcher_images(os.environ['RESOURCE_HOOK_FIRMWARE'],
                                os.environ['N67_LAUNCHER'])['calendar_icon.bin']
    else:
        stock = theme[:4] + bytes(1024) + b'\x01'*9216
    cache = ImageCache(r, {key: stock})
    date = datetime.date(2027 if layout else 2026, 12, 31)
    days = ('Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday', 'Sunday')
    root, image, weekday, number = (0x3d032000 + 256*i for i in range(4))
    labels, owners, deleted, releases, repaint = {}, [], [], [], []
    fonts, sizes, colors, positions = {}, {}, {}, {}
    if layout:
        fields = layout.splitlines()
        day, week = (next(s for s in fields if s.startswith(key+'\t')).split('\t')
                     for key in ('day','weekday'))
        contexts = fields[-7:]
        day_strings = fields[fields.index('\t'.join(day))+1:][:int(day[7])]
        assert day[5] == '32' and week[5] == '16' and week[7] == '7'
        assert date.weekday() == 4 and len(contexts) == 7
    r.words(0x200a3938, 24, item, item)
    r.words(item, 69, 0, 0, 0, widget, 0, 0, 0)
    r.words(event, 0, category, 0, 0, 0, 0, event+32)

    def localtime(src, dst, *_):
        r.words(dst, 0, 0, 12, date.day, date.month-1, date.year-1900, date.isoweekday()%7)
        return dst

    def translate(name, *_):
        assert r.string(name) == days[date.weekday()]+'.calendar'
        # Use the three-character stock translation from the reported UI.
        text = '星期'+'一二三四五六日'[date.weekday()]
        r.uc.mem_write(0x20145000, text.encode()+b'\0')
        return 0x20145000

    def set_src(uc, address, size, user):
        obj, src = (uc.reg_read(reg) for reg in REGS[:2])
        if obj == image:
            assert r.string(src) == 'S:'+key
            r.words(r.syms['fixture_calendar_src'], src)
            r.words(image+36, src)
            uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))
        else:
            # Run the AP's lv_img_set_src for RAM publications. In particular
            # the harness must not manufacture the widget field we read back.
            assert obj == widget and (layout or src == r.u32(slot)) and src
            assert src not in releases
            owners.append(src)

    def header(src, dst, *_):
        assert src == owners[-1] and r.u32(src) == (5 | 96<<10 | 96<<21)
        r.words(dst, r.u32(src))
        return 1

    def invalidate(obj, *_):
        if not 0x0c2617d8 <= r.uc.reg_read(UC_ARM_REG_LR) <= 0x0c261960:
            assert obj == widget and r.u32(widget+36) == owners[-1]
            repaint.append(obj)
        return 0

    def set_label(obj, text, *_):
        assert obj in (weekday, number)
        labels[obj] = r.string(text)
        return 0

    def snapshot(uc, address, size, user):
        assert uc.reg_read(UC_ARM_REG_R0) == image
        if layout and positions[weekday][0] == 9:
            assert labels == {weekday:contexts[date.weekday()],
                              number:day_strings[date.day-1] if day_strings else str(date.day)}, labels
            for obj, spec in ((weekday, week), (number, day)):
                assert positions[obj] == (9, int(spec[3]) & 0xffffffff, int(spec[4]) & 0xffffffff)
                assert sizes[obj] == int(spec[5]) and colors[obj] == 0xff000000 | int(spec[6], 16)
        else:
            assert labels == {weekday:'星期'+'一二三四五六日'[date.weekday()], number:str(date.day)}
        uc.reg_write(UC_ARM_REG_PC, r.syms['fixture_snapshot'])

    def create_font(family, size, style, _):
        assert not style and size in (16, 32) and size not in fonts.values()
        assert r.string(family) == ('MiSans-Medium' if size == 32 else 'MiSans-Demibold')
        ptr = 0x3d038000 + 16 * size
        fonts[ptr] = size
        return ptr

    def style(obj, font, *_):
        sizes[obj] = fonts.get(font, 0)
        return 0

    def align(obj, mode, x, y):
        positions[obj] = (mode, x, y)
        return 0

    r.stub(0x0c0eb0e8, lambda *_: 0)
    r.stub(0x0c0bb094, lambda clk, out, *_: r.words(out, 1797680000, 0, 0) or 0)
    r.stub(0x0c0f12d4, localtime)
    r.stub(0x0c0e45e0, translate)
    r.stub(0x0c23f09c, lambda *_: root)
    r.stub(0x0c25eba0, lambda *_: image)
    r.uc.hook_add(UC_HOOK_CODE, set_src, begin=0x0c2617d8, end=0x0c2617d8)
    r.stub(0x0c244020, header)
    r.stub(0x0c23b0da, lambda *_: 0)
    r.stub(0x0c23e980, lambda *_: 0)
    objects = iter([weekday, number] * 128)
    r.stub(0x0c25ebbc, lambda *_: next(objects))
    r.stub(0x0c263e08, set_label)
    r.stub(0x0c2665f0, create_font)
    r.stub(0x0c24305a, style)
    r.stub(0x0c23afe2, align)
    r.stub(0x0c24303a, lambda obj, value, *_: colors.update({obj:value}) or 0)
    for addr in (0x0c23af58, 0x0c24308a, 0x0c373b20):
        r.stub(addr, lambda *_: 0)
    r.stub(0x0c268ad0, lambda p, *_: releases.append(p) or 0)
    r.stub(0x0c242784, lambda p, *_: deleted.append(p) or 0)
    r.stub(0x0c23b38a, invalidate)
    r.uc.hook_add(UC_HOOK_CODE, snapshot, begin=0x0c43b6f4, end=0x0c43b6f4)

    def published(expected, count):
        assert r.u32('fixture_calendar_count') == count and r.u32(slot)
        assert owners[-1] == r.u32(slot) and repaint[-1] == widget
        assert len(owners) == len(repaint) == count
        assert not r.files
        assert r.u32('fixture_calendar_token') == r.u32('fixture_surface')
        assert bytes(r.uc.mem_read(r.syms['fixture_encoded'], r.u32('fixture_length'))) == expected
        assert deleted[-1] == root and r.u32(LRU+12) & 0xffff == 1
        cache.surfaces[r.u32('fixture_calendar_token')] = expected

    # First render before module startup. With an existing snapshot the
    # 50-ms UI callback must rebuild immediately using the installed theme.
    r.call(new_day, event)
    published(stock, 1)
    r.config(config)
    if layout:
        def configure(text):
            r.uc.mem_write(r.syms['fixture_calendar'], text.encode()+b'\0')

        def themed():
            assert owners[-1] == r.u32(widget+36) != r.u32(slot)
            assert owners[-1] not in releases and r.u32(slot) not in releases
            assert labels[weekday] == contexts[date.weekday()] and repaint[-1] == widget
            assert not r.files and len(fonts) == 2
            assert len(set(releases)) == len(releases) == r.u32('fixture_calendar_count') - 2
            assert bytes(r.uc.mem_read(r.syms['fixture_encoded'], r.u32('fixture_length'))) == theme
            cache.surfaces[r.u32('fixture_calendar_token')] = theme

        configure(layout)
        r.start()
        assert r.call('fixture_refresh') == 0
        themed()
        first = owners[-1]
        print(f"PASS themed calendar: {labels[weekday]} {labels[number]}, "
              f"MiSans {sizes[weekday]}/{sizes[number]} px, offsets "
              f"{week[4]}/{day[4]}, #{week[6]}/#{day[6]}")
        for _ in range(3):
            assert r.call('fixture_watch') == 0
        assert owners == [r.u32(slot), first] and not releases
        # If the native event wins, it owns and replaces only its stock
        # descriptor. The watch callback restores the theme on the next tick.
        date = datetime.date(2028,1,1)
        r.call(new_day, event)
        assert owners[-1] == r.u32(slot) and releases == owners[:1]
        assert r.call('fixture_watch') == 0 and first in releases
        themed()
        # Cover every date width, weekday, Sunday mapping and a leap day.
        for date in [datetime.date(2028,1,d) for d in range(2,32)] + [datetime.date(2028,2,29)]:
            assert r.call('fixture_watch') == 0
            themed()
        # Later native update on the same date must reuse our last surface.
        previous, count = owners[-1], r.u32('fixture_calendar_count')
        r.call(new_day, event)
        assert r.call('fixture_watch') == 0 and owners[-1] == previous
        assert r.u32('fixture_calendar_count') == count+1
        # A hidden, disabled or foreign owner must never be overwritten.
        r.words(item+16, 0)
        r.words(widget+36, r.u32(slot))
        date = datetime.date(2028,3,1)
        assert r.call('fixture_watch') == 0
        r.words(item+16, widget, 1)
        assert r.call('fixture_watch') == 0
        r.words(item+20, 0)
        r.words(widget+36, 0x3d038800)
        assert r.call('fixture_watch') == 0 and r.u32(widget+36) == 0x3d038800
        assert r.u32('fixture_calendar_count') == count+1
        r.words(widget+36, r.u32(slot))
        assert r.call('fixture_watch') == 0
        themed()
        previous = owners[-1]
        # Invalid font role rejects a revision atomically. A GPU failure
        # retains the existing publication; retry succeeds on a later tick.
        configure(layout.replace('\t32\t', '\t42\t'))
        assert r.call('fixture_reload', 1) == (-2157 & 0xffffffff)
        assert owners[-1] == previous and previous not in releases
        configure(layout)
        r.words(r.syms['fixture_calendar_fail'], 1)
        assert r.call('fixture_reload', 2) == (-2156 & 0xffffffff)
        assert owners[-1] == previous and previous not in releases
        r.words(r.syms['fixture_calendar_fail'], 0)
        assert r.call('fixture_watch') == 0
        themed()
        assert owners[-1] != previous and previous in releases
        configure('version=1\n')
        r.config(key+'\t@system\n')
        assert r.call('fixture_reload', 3) == 0
        assert r.u32(widget+36) == r.u32(slot) == owners[-1]
        assert len(set(releases)) == len(releases) == r.u32('fixture_calendar_count')-1
        assert r.call('fixture_watch') == 0 and not r.call('rh_calendar_pending')
        assert bytes(r.uc.mem_read(r.syms['fixture_encoded'], r.u32('fixture_length'))) == stock
        print('PASS themed dates 1–31, 7 weekdays, leap day, both midnight event orders, '
              'hidden launcher, invalid layout, retry, font reuse and stock restore')
        return
    r.start()
    assert r.call('fixture_refresh') == 0
    published(theme, 2)
    assert cache.closed == ['S:'+key] and releases == owners[:1]
    for count, date in enumerate((datetime.date(2027,1,1), datetime.date(2028,2,29),
                                  datetime.date(2028,3,1), datetime.date(2028,3,5)), 3):
        labels.clear()
        r.call(new_day, event)
        published(theme, count)
    assert len(cache.closed) == 1 and releases == owners[:-1]
    assert r.call('fixture_reload', 1) == 0
    published(theme, 7)
    r.config(key+'\t@system\n')
    assert r.call('fixture_reload', 2) == 0
    published(stock, 8)
    assert r.call('fixture_reload', 3) == 0
    published(stock, 8)
    r.config(config)
    assert r.call('fixture_reload', 4) == 0
    published(theme, 9)
    assert releases == owners[:-1] and len(deleted) == 9

    # A closed launcher has no bound image widget. The firmware must still
    # update its owned snapshot without writing to a deleted UI object.
    r.words(item+16, 0)
    date = datetime.date(2028,3,6)
    labels.clear()
    r.call(new_day, event)
    assert r.u32(slot) != owners[-1] and r.u32('fixture_calendar_count') == 10
    assert len(owners) == len(repaint) == 9 and releases == owners
    # On allocation failure report the failure and allow an explicit retry.
    r.words(r.syms['fixture_calendar_fail'], 1)
    assert r.call('fixture_reload', 5) == (-2156 & 0xffffffff)
    assert not r.u32(slot) and not r.files
    r.words(r.syms['fixture_calendar_fail'], 0)
    assert r.call('fixture_reload', 6) == 0
    assert r.u32(slot) and r.u32('fixture_calendar_count') == 11
    assert len(owners) == len(repaint) == 9 and len(deleted) == 12
    assert bytes(r.uc.mem_read(r.syms['fixture_encoded'], r.u32('fixture_length'))) == theme
    print('PASS launcher calendar: mapped 96x96 base, app 69, native new-day events, '
          'year rollover, leap day, weekday, same-map refresh, stock restore, hidden launcher and retry')


def check_pack(r, path):
    published = os.environ.get('N67_MAPPINGS')
    text = Path(published).read_text() if published else ''
    mappings = dict(line.split('\t') for line in text.splitlines() if line and not line.startswith('#'))
    with zipfile.ZipFile(path) as z:
        manifest = json.loads(z.read('corona.json'))
        assert manifest['targets'] == [TARGET]
        files = {}
        lines = []
        for row in manifest['mappings']:
            key = row['source']
            assert key.startswith(LAUNCHER) and key not in files
            files[key] = z.read(row['destination'])
            dest = mappings[key] if published else 'themes/' + manifest['themeId'] + '/1/' + row['destination']
            assert dest.startswith('themes/'+manifest['themeId']+'/') and dest.endswith('/'+row['destination'])
            r.disk[DATA+dest] = files[key]
            lines.append(key+'\t'+dest+'\n')
    assert files
    if published:
        assert set(files) == set(mappings)
    config = text if published else ''.join(lines)
    r.config(config)
    assert r.call('fixture_reload', 1) == 0
    for key, data in files.items():
        r.check_file('S:'+key, data)
        assert parse_i8(data, key.endswith('.rle'))[:2] == (96, 96)
    print(f'PASS ARM read, seek and close of {len(files)} mapped launcher images from {Path(path).name}')
    if published:
        print('PASS ARM module loaded exact mappings.tsv published by the native Manager test')
    return files, config


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='n67-arm-') as tmp:
        ap, elf = firmware(), link_runner(Path(tmp))
        runner = Runner(ap, elf)
        files, config = exercise(runner)
        if os.environ.get('N67_CRPACK'):
            files, config = check_pack(runner, os.environ['N67_CRPACK'])
        cache_runner = Runner(ap, elf)
        cache_runner.disk = runner.disk.copy()
        check_cache(cache_runner, files, config)
        calendar_runner = Runner(ap, elf)
        calendar_runner.disk = runner.disk.copy()
        check_calendar(calendar_runner, files, config)
        layout_path = os.environ.get('N67_MAPPINGS')
        layout = Path(layout_path).with_suffix('.calendar.cfg').read_text() if layout_path else ''
        if not layout or layout == 'version=1\n':
            layout = ('version=1\nday\ttext\tcenter\t0\t9\t32\t1C2630\t0\n'
                      'weekday\ttext\tcenter\t0\t-23\t16\t00B7FF\t7\n周一\n周二\n周三\n周四\n周五\n周六\n周日\n')
        themed_runner = Runner(ap, elf)
        themed_runner.disk = runner.disk.copy()
        check_calendar(themed_runner, files, config, layout)
