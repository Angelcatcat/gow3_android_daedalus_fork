"""God of War CUSA07408. Patterns by illusion and TL431 (PS-Game-Patch,
GodOfWar-Orbis.xml). Offsets below are guest RVAs for the verified SELF only.
The 540p profile scales the same base-console path as 720p.
"""
import hashlib
from pathlib import Path
import struct
import sys

SHA = '6d9f62874da27d9545b3b215dae82177aae5ec1019d659a3a5de0926a7e548ba'
CALL = bytes.fromhex('e86ef2b300')
SITE = 0x130edd
MODES = {'720p': (1280, 720), '540p': (960, 540)}

def verify(path):
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    if digest != SHA:
        raise ValueError(f'Unsupported eboot SHA-256 {digest}. Expected CUSA07408 01.35')

def plan(fps, resolution, low):
    if fps not in ('30', '60') or resolution not in (*MODES, 'native') or low not in ('0','1'):
        raise ValueError('Invalid GOW 2018 settings')
    if fps == '60':
        yield SITE, CALL, bytes.fromhex('b800000000')
    if resolution in MODES:
        w,h = MODES[resolution]
        for at,a,b in [(0xcec710,(1920,1080)*2,(w,h)*2),
                       (0xe664e,(1080,),(h,)), (0xe6653,(1920,),(w,)),
                       (0xe665d,(1920,),(w,)), (0xe6667,(1080,),(h,)),
                       (0xe6671,(1920,),(w,)), (0xe667b,(1080,),(h,)),
                       (0xe66df,(1920,),(w,))]:
            fmt = '<'+'I'*len(a)
            yield at,struct.pack(fmt,*a),struct.pack(fmt,*b)
    if low == '1':
        yield 0x3111bc,b'\x01',b'\x00'
        yield 0x420e5d,bytes.fromhex('8b0559810702'),bytes.fromhex('b80000803f90')

def verify_link(boot,start):
    boot.seek(8)
    size,entry,ns,nr,nn,flags,*extra,nt = struct.unpack('<12Q',boot.read(96))
    if nt > 16 or nn > 65536 or nr > 1000000 or ns > 1024:
        raise ValueError('Invalid module table')
    boot.seek(104+56*nt)
    nb, = struct.unpack('<Q',boot.read(8))
    if nb > nn or boot.tell()+nb*24+ns*24+nn*128+nr*32 != start:
        raise ValueError('Invalid linked header size')
    bindings = {i:a for i,a,k in struct.iter_unpack('<3Q',boot.read(nb*24)) if k==1}
    boot.seek(ns*24,1)
    names = [n.rstrip(b'\0') for n, in struct.iter_unpack('128s',boot.read(nn*128))]
    # Both guest libraries must use the same pair of heap functions.
    for nid in (b'tIhsqj0qsFE',b'gQX+4GDQjpM'):
        addresses = {bindings.get(names.index(nid+lib)) for lib in (b'#libc',b'#libSceLibcInternal')}
        if len(addresses)!=1 or None in addresses:
            raise ValueError('Inconsistent guest allocator bindings')
    relocs = boot.read(nr*32)
    boot.seek(start+SITE)
    call = boot.read(5)
    if call != CALL:
        raise ValueError('Unexpected flip-rate call')
    plt = SITE+5+struct.unpack('<i',call[1:])[0]
    boot.seek(start+plt)
    op,delta = struct.unpack('<2si',boot.read(6))
    slot = plt+6+delta
    targets = [i for at,k,i,a in struct.iter_unpack('<4Q',relocs) if at==slot and k==1]
    if op != b'\xff\x25' or len(targets)!=1 or names[targets[0]] != b'CBiu4mCE1DA#libSceVideoOut':
        raise ValueError('Expected sceVideoOutSetFlipRate')

def build(game,out,fps,resolution,low):
    target = out/'patches.bin'
    target.unlink(missing_ok=True)
    verify(game/'eboot.bin')
    writes = list(plan(fps,resolution,low))
    data = bytearray(struct.pack('<8sQQ',b'G3PATCH2',0,len(writes)))
    with (out/'boot-linked.bin').open('rb') as boot, (out/'eboot.elf').open('rb') as elf:
        magic,size,entry = struct.unpack('<8sQQ',boot.read(24))
        start = boot.seek(0,2)-size
        if magic != b'G3PROBE5' or entry != 0x19c0 or start <= 0:
            raise ValueError('Wrong linked image')
        verify_link(boot,start)
        for at,old,new in writes:
            for f,offset in ((boot,start),(elf,0x4000)):
                f.seek(offset+at)
                if f.read(len(old)) != old:
                    raise ValueError(f'Original bytes mismatch at RVA {at:#x}')
            data.extend(struct.pack('<QQ',at,len(new))+new)
    tmp = target.with_suffix('.tmp')
    tmp.write_bytes(data)
    tmp.replace(target)
    print(f'GOW2018 CUSA07408 01.35 verified | FPS={fps} resolution={resolution} disable_TAA_sharpness={low} writes={len(writes)}')

if __name__ == '__main__':
    build(Path(sys.argv[1]),Path(sys.argv[2]),*sys.argv[3:])
