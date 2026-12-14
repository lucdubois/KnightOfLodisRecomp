#!/usr/bin/env python3
"""bare_offsets.py <KoL src dir>

EWRAM read by a bare offset (ew[0x29D40], ew + 0x1AA0, "constexpr ... =
0x2D90Cu; // EWRAM offset") escapes wrap_source.py, which wraps only whole
8-digit addresses: in the Japanese build such a read is the USA game's
offset, so it reads whatever lies there (the map number at 0x29D40 read
65535 on map 98; the scenes' full palette was not found, so the flames did
not fade: 2026-11-26).

Lists every such offset in the source with whether src/kol_region_atoj.inc
maps the address (0x02000000 + offset), so each can be written through
kol::usa() instead: usa(0x0202D90Cu) - 0x02000000u. One not in the table
needs its Japanese address found first (a memory check), and an override
line in out/atoj_overrides.map.
"""
import glob
import os
import re
import sys

src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '..', 'KnightOfLodisRecomp', 'src')
table = {}
for line in open(os.path.join(src, 'kol_region_atoj.inc')):
    m = re.search(r'\{0x([0-9A-F]{8})u, 0x([0-9A-F]{8})u\},\s*//\s*(.*)', line)
    if m:
        table[int(m.group(1), 16)] = (int(m.group(2), 16), m.group(3))

# ew[0x...], ew + 0x..., and a read call's offset: rd32(ew.data(), 0x26CA8u)
# (the form the composed map's pointer was missed in, 2026-11-26).
use = re.compile(r'\b(ew|e|ewram)\s*(\[|\+)\s*0x([0-9A-Fa-f]{3,5})u?\b'
                 r'|\brd(?:8|16|32)\s*\([^;]*?(?:ew|ewram)\w*[^;,]*,\s*0x([0-9A-Fa-f]{4,5})u?\b'
                 r'|\br(?:8|16|32)\s*\(\s*0x([0-9A-Fa-f]{4,5})u?\s*\)')   # a local r32(0x2A238) (2026-11-26)
const = re.compile(r'constexpr[^=;]*=\s*0x([0-9A-Fa-f]{4,5})u?\s*;[^\n]*(EWRAM|ewram|\bew\b)', re.I)
named = re.compile(r'\b(k\w+)\s*=\s*0x([0-9A-Fa-f]{4,5})u?\s*[;,]')   # also one of several in a statement (kBattleRecs = 0x1420u, kRecStride = ...)
uses = {}
paths = [p for p in sorted(glob.glob(os.path.join(src, '*.cpp')) + glob.glob(os.path.join(src, '*.h')))
         if not os.path.basename(p).startswith('kol_region_atoj')]
text = {p: open(p, errors='replace').read() for p in paths}
for path in paths:
    name = os.path.basename(path)
    for n, line in enumerate(text[path].splitlines(), 1):
        code = line.split('//')[0]
        for m in use.finditer(code):
            off = int(m.group(3) or m.group(4) or m.group(5), 16)
            if 0x100 <= off < 0x40000:
                uses.setdefault(off, set()).add(f'{name}:{n}')
        for m in const.finditer(line):
            uses.setdefault(int(m.group(1), 16), set()).add(f'{name}:{n} (constant)')
# A named constant holding an offset, used to index EWRAM anywhere.
for path in paths:
    for m in named.finditer(text[path]):
        cname, off = m.group(1), int(m.group(2), 16)
        if not 0x1000 <= off < 0x40000:
            continue
        idx = re.compile(r'\b(ew|ewram|e)\w*\s*(\[|\+)\s*' + cname + r'\b|\brd(?:8|16|32)\s*\([^;]*?,\s*' + cname + r'\b')
        if any(idx.search(t) for t in text.values()):
            line = text[path].count('\n', 0, m.start()) + 1
            uses.setdefault(off, set()).add(f'{os.path.basename(path)}:{line} ({cname})')

for off in sorted(uses):
    a = 0x02000000 + off
    t = table.get(a)
    where = ', '.join(sorted(uses[off]))
    print(f'{a:08X} -> ' + (f'{t[0]:08X} ({t[1]})' if t else 'NOT IN TABLE') + f'   {where}')
print(f'{len(uses)} offsets')
