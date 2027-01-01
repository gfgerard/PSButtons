# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 gfgerard and the PSButtons contributors
# Additional permissions under GNU GPL version 3 section 7: see COPYING.md

"""Minimal reader for unencrypted pak v8/v9 (legacy index). list | extract <regex> <outdir>"""
import sys, struct, os, re, zlib
def fstr(b, o):
    n = struct.unpack_from('<i', b, o)[0]; o += 4
    if n < 0:
        s = b[o:o-2*n].decode('utf-16le')[:-1]; return s, o-2*n
    return b[o:o+n-1].decode('latin1'), o+n
def index(p):
    sz = os.path.getsize(p)
    f = open(p, 'rb'); f.seek(sz-512); t = f.read(512)
    i = t.rfind(struct.pack('<I', 0x5A6F12E1))
    ver, off, isz = struct.unpack_from('<Iqq', t, i+4)
    comp = [t[i+45+k*32:i+45+(k+1)*32].split(b'\0')[0].decode() for k in range(5)]
    f.seek(off); b = f.read(isz)
    mount, o = fstr(b, 0)
    n = struct.unpack_from('<i', b, o)[0]; o += 4
    out = []
    for _ in range(n):
        name, o = fstr(b, o)
        eoff, esz, usz, cm = struct.unpack_from('<qqqI', b, o); o += 28 + 20
        blocks = []
        if cm:
            nb = struct.unpack_from('<I', b, o)[0]; o += 4
            for k in range(nb):
                blocks.append(struct.unpack_from('<qq', b, o)); o += 16
        flags, bs = struct.unpack_from('<BI', b, o); o += 5
        out.append((mount+name, eoff, esz, usz, comp[cm-1] if cm else None, blocks, flags))
    return f, out
def hdrsize(e):
    return 53 + (4 + 16*len(e[5]) if e[4] else 0)
if __name__ == '__main__':
    cmd, p = sys.argv[1], sys.argv[2]
    f, es = index(p)
    if cmd == 'list':
        for e in es: print(e[0], e[3], e[4] or '-', 'ENC' if e[6] & 1 else '')
    else:
        rx = re.compile(sys.argv[3], re.I); od = sys.argv[4]
        for e in es:
            if not rx.search(e[0]): continue
            if e[6] & 1: print('encrypted, skip', e[0]); continue
            if e[4]:
                data = b''
                for s, en in e[5]:
                    f.seek(e[1] + s); data += zlib.decompress(f.read(en - s))
            else:
                f.seek(e[1] + hdrsize(e)); data = f.read(e[2])
            dst = os.path.join(od, e[0].replace('../', '').lstrip('/'))
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            open(dst, 'wb').write(data)
            print('wrote', dst, len(data))
