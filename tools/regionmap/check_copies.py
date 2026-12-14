#!/usr/bin/env python3
"""check_copies.py ROM game.toml iwram.bin: every [[code_copy]] of the config
against an IWRAM dump of a run (GBARECOMP_IWRAM_DUMP). A copy that is not
where the config says is searched for in the whole dump."""
import sys, re
rom = open(sys.argv[1], 'rb').read()
toml = open(sys.argv[2]).read()
iw = open(sys.argv[3], 'rb').read()
for m in re.finditer(r'^\[\[code_copy\]\]\n((?:[^\[\n].*\n|#.*\n)+)', toml, re.M):
    blk = m.group(1)
    d = {k: int(re.search(r'^%s\s*=\s*(0x[0-9A-Fa-f]+)' % k, blk, re.M).group(1), 16)
         for k in ('runtime_start', 'source_start', 'size')}
    name = re.search(r'name\s*=\s*"([^"]+)"', blk).group(1)
    src = rom[d['source_start'] - 0x08000000:][:d['size']]
    at = d['runtime_start'] - 0x03000000
    got = iw[at:at + d['size']]
    same = sum(1 for x, y in zip(src, got) if x == y)
    line = "%-20s %08X <- %08X size %X: %d/%d bytes" % (
        name, d['runtime_start'], d['source_start'], d['size'], same, d['size'])
    if same != d['size']:
        if not any(got):
            line += "  (all zero there: not copied yet?)"
        # Look for the copy elsewhere, by a piece from its middle.
        probe = src[len(src) // 2:len(src) // 2 + 32]
        i = iw.find(probe)
        if i >= 0:
            line += "  FOUND at %08X" % (0x03000000 + i - len(src) // 2)
    print(line)
