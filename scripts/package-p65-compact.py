"""Build an exact-target P65 package. Losslessly encode UI images like stock LVGL v9."""
import json
import os
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tarfile
import tempfile
import tomllib
from build_options import selected_manifest

ROOT=Path(__file__).resolve().parents[1]
TARGET='redmi-watch-6-3.100.043'


def encode(image):
    magic,cf,flags,w,h,stride,_=struct.unpack_from('<BB5H',image)
    unit={10:1,16:4}[cf]
    assert magic==25 and not flags and stride==w*unit
    assert len(image)==12+stride*h+(1024 if cf==10 else 0)
    raw=image[12:]+bytes(unit)  # stock 043 includes one spare unit
    pixels=[raw[i:i+unit] for i in range(0,len(raw),unit)]
    out=bytearray()
    i=0
    while i<len(pixels):
        j=i+1
        while j<min(i+127,len(pixels)) and pixels[j]==pixels[i]:
            j+=1
        if j-i>=2:
            out.append(j-i)
            out.extend(pixels[i])
        else:
            while j<min(i+127,len(pixels)) and (j+1==len(pixels) or pixels[j]!=pixels[j+1]):
                j+=1
            out.append(128+j-i)
            out.extend(raw[i*unit:j*unit])
        i=j
    compressed=image[:2]+b'\x08\0'+image[4:12]+struct.pack('<III',1,len(out),len(raw))+out
    return compressed if len(compressed)<len(image) else image


def check(blob,original):
    if blob==original:
        return
    unit={10:1,16:4}[blob[1]]
    method,n,size=struct.unpack_from('<III',blob,12)
    assert method==1 and n==len(blob)-24 and size==len(original)-12+unit
    assert blob[:2]+bytes(2)+blob[4:12]==original[:12] and blob[2:4]==b'\x08\0'
    data=bytearray();pos=24
    while pos<len(blob):
        code=blob[pos];pos+=1
        count=code&127
        assert count
        step=unit*count if code&128 else unit
        data.extend(blob[pos:pos+step]*(1 if code&128 else count))
        pos+=step
    assert pos==len(blob) and data==original[12:]+bytes(unit)


def main(output):
    os.chdir(ROOT)
    cli=os.environ.get('CANOPUS_CLI','canopus')
    subprocess.run([sys.executable,'scripts/generate-manager-assets.py','--rw6'],check=True)
    manifest=selected_manifest(ROOT,[TARGET]); config=tomllib.loads(manifest)
    compact=ROOT/'build/p65-compact';compact.mkdir(parents=True,exist_ok=True)
    records=[];files=[];originals={}
    # 432px P65 uses wide buttons and the target-specific 117px launcher icon.
    for path in config['resources']['files']:
        src=Path(path);name=src.name
        if name in ('logo.bin','reload.bin','del.bin'):
            records.append('    {"'+name+'", 0u},')
            continue
        originals[name]=src.read_bytes()
        packed=encode(originals[name]);check(packed,originals[name])
        (compact/name).write_bytes(packed)
        files.append('build/p65-compact/'+name)
        records.append('    {"'+name+'", '+str(len(packed))+'u},')
    (compact/'manager_assets_compact.inc').write_text('static const struct asset_record asset_records[RH_MANAGER_ASSET_COUNT] = {\n'+'\n'.join(records)+'\n};\n')
    manifest=manifest.replace('include_dirs = ["include"]','include_dirs = ["include", "build/p65-compact"]\ndefines = ["RH_P65_COMPACT=1"]')
    manifest=manifest.split('[resources]')[0]+'[resources]\nfiles = '+json.dumps(files)+'\n[resources.targets]\n"'+TARGET+'" = ["build/manager-resources/logo-rw6.bin"]\n'
    env=dict(os.environ,CC=str(ROOT/'scripts/canopus-cc.py'),LD=str(ROOT/'scripts/canopus-ld.sh'))
    with tempfile.NamedTemporaryFile(mode='w',dir=ROOT,prefix='.compact-',suffix='.toml') as tmp:
        tmp.write(manifest);tmp.flush()
        subprocess.run([cli,'package','--build','--manifest',tmp.name,'--output',output],env=env,check=True)
    subprocess.run([cli,'package','verify',output],check=True)
    with tarfile.open(output) as archive:
        for name,image in originals.items():
            check(archive.extractfile('resources/common/'+name).read(),image)
        assert archive.extractfile('resources/'+TARGET+'/logo-rw6.bin').read()==Path('build/manager-resources/logo-rw6.bin').read_bytes()
        print('Verified',len(originals),'pixel-exact UI resources and original RW6 logo')


if __name__=='__main__':
    main(Path(sys.argv[1]).resolve())
