#!/usr/bin/env python3
"""apply_ips.py ROM PATCH.ips OUT.gba: apply an IPS patch (records, RLE, the
truncation extension); records may extend the output.

For tools/build_code_mods.sh, as apply_bps.py is for BPS. The game applies
patches itself at load (gbarecomp src/runtime/rom_patch.cpp) by the same
rules.
"""
import sys

src = bytearray(open(sys.argv[1], 'rb').read())
p = open(sys.argv[2], 'rb').read()
if p[:5] != b'PATCH':
    sys.exit('%s: not an IPS patch' % sys.argv[2])
i = 5
while True:
    if p[i:i + 3] == b'EOF':
        i += 3
        break
    off = int.from_bytes(p[i:i + 3], 'big')
    size = int.from_bytes(p[i + 3:i + 5], 'big')
    i += 5
    if size == 0:   # RLE
        size = int.from_bytes(p[i:i + 2], 'big')
        data = bytes([p[i + 2]]) * size
        i += 3
    else:
        data = p[i:i + size]
        i += size
    if off + size > len(src):
        src.extend(b'\0' * (off + size - len(src)))
    src[off:off + size] = data
if i + 3 == len(p):   # truncation
    src = src[:int.from_bytes(p[i:i + 3], 'big')]
open(sys.argv[3], 'wb').write(src)
