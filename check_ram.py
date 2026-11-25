#!/usr/bin/env python3
"""check_ram.py: the RAM map against the two games' memory at the same moment.

    check_ram.py A.gba B.gba A_dump_dir B_dump_dir [--funcs F] [--query FILE]

The dump directories are two runs of run.sh stopped at the same frame with
the same inputs (ewram.bin, iwram.bin). Two independent readings:

 1. Votes: for every RAM address the ROMs' literal pools paired, the word at
    A's address against the word at B's. Equal, or both pointers that the
    map takes to each other, confirms the pair. Different does not refute it
    by itself (a counter, a text buffer), so those are listed, not judged.

 2. Images: the two dumps lined up like the ROMs (pointers masked, pieces
    that occur once in each as anchors, grown while they agree). Each
    segment says "A's RAM [x, x+n) is B's [y, y+n)" from the contents
    alone. Where a segment covers a voted address, the two must give the
    same shift; where they do not, one of them is wrong.

--query FILE: each address of the file answered by the ROM map and, where
an image segment covers it, by the images too.
"""
import os, sys, struct, argparse, bisect, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import region_map as R

EW, IW = 0x02000000, 0x03000000
ZEROS = bytes(32)


def load(d):
    return {EW: open(os.path.join(d, 'ewram.bin'), 'rb').read(),
            IW: open(os.path.join(d, 'iwram.bin'), 'rb').read()}


def rd32(mem, a):
    base = a & 0xFF000000
    o = a - base
    m = mem.get(base)
    if m is None or o + 4 > len(m):
        return None
    return struct.unpack_from('<I', m, o)[0]


def is_ptr(w):
    t = w >> 24
    return (t == 2 and w < 0x02040000) or (t == 3 and w < 0x03008000) or (t == 8 and w < 0x08800000)


def normalise(b):
    n = bytearray(b)
    o = 0
    for (w,) in struct.iter_unpack('<I', b):
        if is_ptr(w):
            n[o] = n[o + 1] = n[o + 2] = 0xAA
        o += 4
    return bytes(n)


def image_segments(a, b, K=16, minimum=24):
    """Segments (a0, b0, n) of two RAM images, by contents."""
    na, nb = normalise(a), normalise(b)
    idx = {}
    for i in range(0, len(na) - K, 4):
        key = na[i:i + K]
        if len(set(key)) <= 4:
            continue
        idx[key] = -1 if key in idx else i
    hits = {}
    for j in range(0, len(nb) - K, 4):
        key = nb[j:j + K]
        i = idx.get(key)
        if i is None or i < 0:
            continue
        hits[key] = -1 if key in hits else j
    anchors = sorted((idx[k], j) for k, j in hits.items() if j >= 0)
    segs = []
    end, delta = -1, None
    for i, j in anchors:
        if i < end and j - i == delta:
            continue
        back = R.common_back(na, i, nb, j)
        fwd = R.common_fwd(na, i, nb, j)
        a0, b0, n = i - back, j - back, back + fwd
        # Empty memory agrees with empty memory at any shift: a segment stops
        # at a run of zeros and does not carry its shift across it.
        z = na.find(ZEROS, i, a0 + n)
        if z >= 0:
            n = z - a0
        z = na.rfind(ZEROS, a0, i)
        if z >= 0:
            cut = z + len(ZEROS) - a0
            a0, b0, n = a0 + cut, b0 + cut, n - cut
        if n >= minimum:
            segs.append((a0, b0, n))
        end, delta = a0 + n, b0 - a0
    return segs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a')
    ap.add_argument('b')
    ap.add_argument('adir')
    ap.add_argument('bdir')
    ap.add_argument('--funcs')
    ap.add_argument('--query')
    ap.add_argument('--verbose', action='store_true')
    args = ap.parse_args()

    A, B = R.Rom(args.a), R.Rom(args.b)
    funcs = set(x & ~1 for x in R.read_addresses(args.funcs)) if args.funcs else None
    m = R.Map(A, B, funcs)
    m.build(log=lambda *x: None)
    m.finish()
    ma, mb = load(args.adir), load(args.bdir)

    # 1. The voted pairs.
    kinds = collections.Counter()
    differ = []
    for wa in sorted(k for k in m.best if (k >> 24) in (2, 3)):
        wb, n, total = m.best[wa]
        va, vb = rd32(ma, wa), rd32(mb, wb)
        if va is None or vb is None:
            kinds['outside the dumps'] += 1
        elif va == vb:
            kinds['both zero' if va == 0 else 'equal'] += 1
        elif is_ptr(va) and is_ptr(vb) and m.lookup(va)[1] == vb:
            kinds['pointers the map pairs'] += 1
        elif is_ptr(va) and is_ptr(vb) and (va >> 24) == (vb >> 24):
            kinds['pointers, not paired'] += 1
            differ.append((wa, wb, va, vb, n, total))
        else:
            kinds['different'] += 1
            differ.append((wa, wb, va, vb, n, total))
    print("1. voted RAM pairs, the word at each:", dict(kinds))
    if args.verbose:
        for wa, wb, va, vb, n, total in differ:
            print("   %08X -> %08X  (%d/%d)  %08X | %08X" % (wa, wb, n, total, va, vb))

    # 2. The images.
    print("2. images lined up by contents:")
    all_segs = {}
    for base, name in ((EW, 'EWRAM'), (IW, 'IWRAM')):
        segs = image_segments(ma[base], mb[base])
        all_segs[base] = segs
        used = sum(1 for x in ma[base] if x)
        cov = sum(s[2] for s in segs)
        shifts = collections.Counter()
        for a0, b0, n in segs:
            shifts[b0 - a0] += n
        print("   %s: %d segments, %d bytes (the image has %d non-zero bytes); by shift: %s" % (
            name, len(segs), cov, used,
            ', '.join('%+X: %d' % (d, n) for d, n in shifts.most_common(6))))
    agree = clash = 0
    clashes = []
    starts = {base: [s[0] for s in segs] for base, segs in all_segs.items()}

    def by_image(addr):
        base = addr & 0xFF000000
        segs = all_segs.get(base)
        if not segs:
            return None
        o = addr - base
        i = bisect.bisect_right(starts[base], o) - 1
        if i >= 0:
            a0, b0, n = segs[i]
            if o < a0 + n:
                return base + o - a0 + b0
        return None

    for wa in sorted(k for k in m.best if (k >> 24) in (2, 3)):
        wb = m.best[wa][0]
        im = by_image(wa)
        if im is None:
            continue
        if im == wb:
            agree += 1
        else:
            clash += 1
            clashes.append((wa, wb, im, m.best[wa][1], m.best[wa][2]))
    print("   voted addresses inside an image segment: %d agree, %d clash" % (agree, clash))
    for wa, wb, im, n, total in clashes[:40]:
        print("   CLASH %08X: votes %08X (%d/%d), images %08X" % (wa, wb, n, total, im))

    if args.query:
        print("3. %s:" % os.path.basename(args.query))
        tally = collections.Counter()
        for a in sorted(set(R.read_addresses(args.query))):
            if (a >> 24) not in (2, 3):
                continue
            kind, b, note = m.lookup(a)
            im = by_image(a)
            if im is None:
                verdict = 'no image'
            elif b == im:
                verdict = 'images agree'
            else:
                verdict = 'IMAGES SAY %08X' % im
            tally[(kind, verdict.split(' ')[0] if verdict.startswith('IMAGES') else verdict)] += 1
            if args.verbose or verdict.startswith('IMAGES'):
                print("   %08X  %-7s %s  %s" % (a, kind, '%08X' % b if b else '--------', verdict))
        for (kind, verdict), n in sorted(tally.items()):
            print("   %-8s %-14s %d" % (kind, verdict, n))


if __name__ == '__main__':
    main()
