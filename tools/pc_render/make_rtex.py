#!/usr/bin/env python3
"""Convert local Robin WebP textures to the RTEX file format consumed by draw_gl.
Usage: python make_rtex.py <assets_dir>  (assets_dir has robin.pack, look.side, textures/*.webp)

Important calibration: Robin_Face_D must be vertically flipped relative to the other maps.
Without the flip the eyes render as white/yellow empty sockets and the cheeks show stray blush islands.
"""
import sys, struct, pathlib
import numpy as np
from PIL import Image

def main():
    root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.').resolve()
    d = (root / 'robin.pack').read_bytes()
    toc = {}
    for i in range(29):
        off = 64 + i * 48
        nm = d[off:off + 16].split(b'\0')[0].decode()
        toc[nm] = struct.unpack_from('<QQIIII', d, off + 16)
    ss = toc['strings'][0]
    def s(off):
        e = d.find(b'\0', ss + off)
        return d[ss + off:e].decode('utf-8', 'replace')
    o, sz, c, st, *_ = toc['textures']
    out = root / 'textures'
    for i in range(c):
        name, file, w, h, ch, fl, by = struct.unpack_from('<6IQ', d, o + i * st)
        nm = s(name)
        fn = out / (nm + '.webp')
        im = Image.open(fn).convert('RGBA')
        assert im.size == (w, h), (nm, im.size, w, h)
        arr = np.array(im)  # top-down default
        if nm == 'Robin_Face_D':
            arr = arr[::-1].copy()  # face UVs/atlas orientation is opposite (phone-verified)
        hp = struct.pack('<4s5I', b'RTEX', 1, w, h, 4, fl) + b'\0' * 8
        (out / (nm + '.rtex')).write_bytes(hp + arr.tobytes())
        print(nm, w, h, fl)
    print('done', c, 'textures')

if __name__ == '__main__':
    main()