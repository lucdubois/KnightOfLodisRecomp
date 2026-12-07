#!/usr/bin/env python3
"""apply_bps.py ROM PATCH.bps OUT.gba: apply a BPS patch, its three CRCs checked.

For tools/build_code_mods.sh. The game applies patches itself at load
(gbarecomp src/runtime/rom_patch.cpp); this is only the build's copy, and a
BPS patch carries the CRC of the image it makes, so the two cannot differ.
"""
import sys
import zlib

src = open(sys.argv[1], 'rb').read()
p = open(sys.argv[2], 'rb').read()
if p[:4] != b'BPS1':
    sys.exit('%s: not a BPS patch (only BPS is supported here)' % sys.argv[2])
pos = 4


def num():
    global pos
    data, shift = 0, 1
    while True:
        x = p[pos]
        pos += 1
        data += (x & 0x7f) * shift
        if x & 0x80:
            return data
        shift <<= 7
        data += shift


ssize, tsize, msize = num(), num(), num()
pos += msize
out = bytearray(tsize)
op = srel = trel = 0
end = len(p) - 12
while pos < end:
    d = num()
    cmd, ln = d & 3, (d >> 2) + 1
    if cmd == 0:      # SourceRead
        out[op:op + ln] = src[op:op + ln]
        op += ln
    elif cmd == 1:    # TargetRead
        out[op:op + ln] = p[pos:pos + ln]
        pos += ln
        op += ln
    elif cmd == 2:    # SourceCopy
        o = num()
        srel += (-1 if o & 1 else 1) * (o >> 1)
        out[op:op + ln] = src[srel:srel + ln]
        srel += ln
        op += ln
    else:             # TargetCopy
        o = num()
        trel += (-1 if o & 1 else 1) * (o >> 1)
        for _ in range(ln):
            out[op] = out[trel]
            op += 1
            trel += 1
sc, tc, pc = (int.from_bytes(p[end + i:end + i + 4], 'little') for i in (0, 4, 8))
if len(src) != ssize or zlib.crc32(src) != sc:
    sys.exit('%s: made for another ROM (source CRC)' % sys.argv[2])
if zlib.crc32(p[:-4]) != pc:
    sys.exit('%s: damaged (patch CRC)' % sys.argv[2])
if zlib.crc32(bytes(out)) != tc:
    sys.exit('%s: result CRC mismatch' % sys.argv[2])
open(sys.argv[3], 'wb').write(out)
