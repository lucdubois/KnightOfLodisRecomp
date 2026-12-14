#!/usr/bin/env python3
"""ram_evidence.py: every RAM address of a list, placed by the ROM map and
tested against the two games' memory at several moments.

    ram_evidence.py A.gba B.gba --funcs F --query addrs.txt --out checked.map
                    TAG [TAG ...]

Each TAG is a moment both games were dumped at (atoe/runs/TAG and
atoj/runs/TAG, from rig.py's dump or run.sh). At each moment the two memory
images are lined up by contents (check_ram.py); an address gets an image
answer there only where it is strong: a segment of 32 bytes or more that
covers the address and has live (non-zero) bytes around it.

    confirmed   the map's answer, and the images agree at one moment or more
    corrected   the images agree with each other at every moment that has
                one, and not with the map: the images' answer is taken
    conflict    the images give different answers at different moments
    tracks      no image, but the word at the address takes several values
                over the moments and the word at the map's B address
                follows it (equal, or pointers the map pairs)
    same        no image; the word is the same non-zero value in both games
                at every moment (weak: a constant proves little)
    region      no image at the address, but the memory lined up on both
                sides of it moved by the map's amount
    region?     as region, but by another amount than the map's: one of the
                two is wrong (the map's answer is kept; look at it)
    unverified  nothing to test with: the map's answer stands untested

The ROM map's own kinds (exact, derived, near, table) say how much an
untested answer is worth; see region_map.py.
"""
import os, sys, argparse, bisect, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import region_map as R
import check_ram as C

HERE = os.path.dirname(os.path.abspath(__file__))


class Images:
    def __init__(self, tag):
        self.tag = tag
        self.a = C.load(os.path.join(HERE, 'atoe', 'runs', tag))
        self.b = C.load(os.path.join(HERE, 'atoj', 'runs', tag))
        self.segs = {base: C.image_segments(self.a[base], self.b[base]) for base in (C.EW, C.IW)}
        self.starts = {base: [s[0] for s in segs] for base, segs in self.segs.items()}

    def answer(self, addr):
        """(B address, segment length) where the images are strong at addr, else None."""
        base = addr & 0xFF000000
        if base not in self.segs:
            return None
        o = addr - base
        i = bisect.bisect_right(self.starts[base], o) - 1
        if i < 0:
            return None
        a0, b0, n = self.segs[base][i]
        if n < 32 or not (a0 <= o and o + 4 <= a0 + n):
            return None
        lo, hi = max(a0, o - 8), min(a0 + n, o + 24)
        live = sum(1 for x in self.a[base][lo:hi] if x)
        if live < 6:
            return None
        return base + o - a0 + b0, n


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a')
    ap.add_argument('b')
    ap.add_argument('--funcs')
    ap.add_argument('--query', required=True)
    ap.add_argument('--out')
    ap.add_argument('tags', nargs='+')
    args = ap.parse_args()

    A, B = R.Rom(args.a), R.Rom(args.b)
    funcs = set(x & ~1 for x in R.read_addresses(args.funcs)) if args.funcs else None
    m = R.Map(A, B, funcs)
    m.build(log=lambda *x: None)
    m.finish()
    moments = [Images(t) for t in args.tags]
    # Every long segment of every moment: (A start, A end, shift), by region.
    # Around an address no image covers, the neighbours on both sides say how
    # that part of memory moved, if they agree.
    around = {C.EW: set(), C.IW: set()}
    for im in moments:
        for base, segs in im.segs.items():
            for a0, b0, n in segs:
                if n >= 64:
                    around[base].add((a0, a0 + n, b0 - a0))
    around = {base: sorted(v) for base, v in around.items()}

    def region_shift(addr):
        base = addr & 0xFF000000
        o = addr - base
        below = [(o - e, d) for s_, e, d in around.get(base, ()) if e <= o and o - e <= 0x2000]
        above = [(s_ - o, d) for s_, e, d in around.get(base, ()) if s_ > o and s_ - o <= 0x2000]
        if not below or not above:
            return None
        nb = min(below)[0]
        na = min(above)[0]
        db = set(d for dist, d in below if dist <= nb + 0x100)
        da = set(d for dist, d in above if dist <= na + 0x100)
        if len(db) == 1 and db == da:
            return db.pop()
        return None

    rows = []
    tally = collections.Counter()
    for a in sorted(set(R.read_addresses(args.query))):
        if (a >> 24) not in (2, 3):
            continue
        kind, b, note = m.lookup(a)
        seen_note = ''
        seen = collections.Counter()
        longest = {}
        for im in moments:
            r = im.answer(a)
            if r:
                seen[r[0]] += 1
                longest[r[0]] = max(longest.get(r[0], 0), r[1])
        if not seen:
            status, final = 'unverified', b
            # No image, but the variable itself can be watched: the word at A's
            # address against the word at the map's B address, moment by moment.
            if b is not None:
                va = [C.rd32(im.a, a) for im in moments]
                vb = [C.rd32(im.b, b) for im in moments]
                if None not in va and None not in vb:
                    def alike(x, y, im):
                        if x == y:
                            return True
                        if not (C.is_ptr(x) and C.is_ptr(y)):
                            return False
                        if m.lookup(x)[1] == y:
                            return True
                        # A pointer into the heap: the map cannot place it, but
                        # the images can say where what it points at is.
                        r = im.answer(x)
                        return r is not None and r[0] == y
                    pairs = list(zip(va, vb, moments))
                    if all(alike(x, y, im) for x, y, im in pairs):
                        distinct = len(set(va))
                        if distinct >= 2:
                            status = 'tracks'
                            seen_note = 'the word takes %d values over the moments, B follows' % distinct
                        elif va[0] != 0:
                            status = 'same'
                            seen_note = 'the word is %08X at every moment in both' % va[0]
                    else:
                        k = sum(1 for x, y, im in pairs if alike(x, y, im))
                        seen_note = 'the words agree at %d of %d moments' % (k, len(va))
            if status == 'unverified':
                d = region_shift(a)
                if d is not None and b is not None:
                    if a + d == b:
                        status = 'region'
                        seen_note = 'memory on both sides moved %+X too' % d
                    else:
                        status = 'region?'
                        seen_note = (seen_note + '; ' if seen_note else '') + \
                            'memory on both sides moved %+X: that gives %08X' % (d, a + d)
        elif len(seen) > 1:
            status, final = 'conflict', b
        else:
            (ib, n), = seen.items()
            status, final = ('confirmed', b) if ib == b else ('corrected', ib)
        tally[(status, kind)] += 1
        ev = ', '.join('%08X x%d (%d bytes)' % (ib, n, longest[ib]) for ib, n in seen.most_common())
        ev = ev or seen_note
        rows.append((a, final, status, kind, b, ev, note))

    for (status, kind), n in sorted(tally.items()):
        print("%-11s %-8s %3d" % (status, kind, n))
    print()
    for a, final, status, kind, b, ev, note in rows:
        if status in ('corrected', 'conflict', 'region?'):
            print("%08X  %-10s map %s (%s)  images %s" % (
                a, status, '%08X' % b if b else '--------', kind, ev))
    if args.out:
        with open(args.out, 'w') as f:
            f.write("# ram_evidence.py: moments %s\n" % ' '.join(args.tags))
            f.write("# <A address> <B address> <status> <the map's kind> | images | the map's note\n")
            for a, final, status, kind, b, ev, note in rows:
                f.write("%08X %s %-10s %-7s | %s | %s\n" % (
                    a, '%08X' % final if final else '--------', status, kind, ev, note))


if __name__ == '__main__':
    main()
