"""Compare the compiled edge masks with the P65 .043 OTA (not redistributed)."""
import ctypes
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]


class Status(unittest.TestCase):
    def test_matte_preserves_ink(self):
        ota = Path(os.getenv('CANOPUS_RW6_043_OTA', 'missing-ota'))
        if not ota.is_file():
            self.skipTest('Set CANOPUS_RW6_043_OTA for status image checks')
        with ota.open('rb') as f:
            self.assertEqual(hashlib.file_digest(f,'sha256').hexdigest(),
                '662aa7db5dd7ec98c4b7da0f7bec3066478ff45563c57b4cf3f16a2558cbc987')
        with zipfile.ZipFile(ota) as archive:
            data = archive.read('vela_resource.bin')
        with tempfile.TemporaryDirectory() as tmp:
            lib = Path(tmp) / 'spans.so'
            subprocess.run([os.getenv('CC','cc'),'-x','c','-','-shared','-fPIC','-o',lib],
                cwd=ROOT,check=True,text=True,input='''#include <stdint.h>
#define P65_BG_U32(a) 0u
#define P65_BG_U8(a) 0u
#define RH_FW_IMAGE_OBJECT_CLASS 1u
#define RH_FW_IMAGE_SOURCE_TYPE_OFFSET 92u
struct p65_bg_surface {uint32_t root;} p65_bg_surfaces[4];
#include "src/p65_status.inc"
void span(int k,int y,int*l,int*r){p65_status_span(k,y,l,r);}
''')
            span = ctypes.CDLL(str(lib)).span
            span.restype = None
            for kind, offset in [(1,196700672),(2,196698624),(3,197362176),
                                 (4,197356032),(5,183462912),(6,196700672),(6,196698624)]:
                with self.subTest(kind=kind,offset=offset):
                    w,h = struct.unpack_from('<HH',data,offset+4)
                    raw = data[offset+12:offset+12+1024+w*h]
                    if data[offset+2]:
                        pos = offset+24
                        end = pos+struct.unpack_from('<I',data,offset+16)[0]
                        raw = bytearray()
                        while pos<end:
                            v = data[pos]; pos+=1; n=v&127
                            raw += data[pos:pos+n] if v&128 else data[pos:pos+1]*n
                            pos += n if v&128 else 1
                    covered=0
                    for y in range(h):
                        left,right=ctypes.c_int(),ctypes.c_int()
                        span(kind,y,ctypes.byref(left),ctypes.byref(right))
                        for x in range(w):
                            if left.value<=x<=right.value: continue
                            c=4*raw[1024+y*w+x]
                            self.assertEqual(raw[c:c+4],b'\0\0\0\xff',(x,y))
                            if kind==5:
                                # All four sub-pixel samples of the generated replacement.
                                for u in (4*x+1-192,4*x+3-192):
                                    for v in (4*y+1-184,4*y+3-184):
                                        self.assertFalse(u*u*38*38+v*v*44*44<=44*44*38*38*16
                                            or (u>=-88 and 112<=v<=184 and 2*v+u<=280),(x,y))
                            covered+=1
                    self.assertGreater(covered,w*h//3)
