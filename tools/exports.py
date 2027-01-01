# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 gfgerard and the PSButtons contributors
# Additional permissions under GNU GPL version 3 section 7: see COPYING.md

"""Print the export table (ordinal, name or '-') of a PE DLL. Used to generate the proxy's export list."""
import struct, sys

def exports(path):
    data = open(path, 'rb').read()
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    nsec = struct.unpack_from('<H', data, pe + 6)[0]
    optsz = struct.unpack_from('<H', data, pe + 20)[0]
    opt = pe + 24
    secs = []
    for i in range(nsec):
        o = opt + optsz + i * 40
        vsz, va, rawsz, rawp = struct.unpack_from('<IIII', data, o + 8)
        secs.append((va, max(vsz, rawsz), rawp))
    def off(rva):
        for va, sz, rp in secs:
            if va <= rva < va + sz:
                return rva - va + rp
        raise ValueError(hex(rva))
    exp_rva = struct.unpack_from('<I', data, opt + 112)[0]
    e = off(exp_rva)
    base, nfunc, nnames, afunc, anames, aords = struct.unpack_from('<IIIIII', data, e + 16)
    names = {}
    for i in range(nnames):
        nrva = struct.unpack_from('<I', data, off(anames) + 4 * i)[0]
        idx = struct.unpack_from('<H', data, off(aords) + 2 * i)[0]
        n = data[off(nrva):].split(b'\0')[0].decode()
        names[idx] = n
    out = []
    for i in range(nfunc):
        if struct.unpack_from('<I', data, off(afunc) + 4 * i)[0]:
            out.append((base + i, names.get(i)))
    return out

if __name__ == '__main__':
    for ordinal, name in exports(sys.argv[1]):
        print(ordinal, name or '-')
