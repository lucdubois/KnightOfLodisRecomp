#!/usr/bin/env python3
"""carry_functions.py: build A's function list carried over to build B.

    carry_functions.py A.gba B.gba A_functions.txt B_dispatch_table.cpp
                       [--out proposals.toml]

Every function entry A's recompile knows (its finder's walk plus every seed
its game.toml gathered) is placed in B through the map and looked up in B's
dispatch table:

    entry    B has a function entry there
    inside   B has the address as a resume point inside another function
    missing  B has no code there: its finder did not reach it

The missing ones are what B would otherwise find one at a time as misses
while someone plays. --out writes them as [[extra_func]] PROPOSALS for a
person to review (never merged by this tool): only those the map places
exactly and whose first 16 bytes, normalised, are the same in both builds.
"""
import os, sys, re, argparse, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import region_map as R

ap = argparse.ArgumentParser()
ap.add_argument('a'); ap.add_argument('b'); ap.add_argument('funcs'); ap.add_argument('dispatch')
ap.add_argument('--out')
args = ap.parse_args()

A, B = R.Rom(args.a), R.Rom(args.b)
entries = {}
for line in open(args.funcs):
    p = line.split()
    if len(p) == 2:
        entries[int(p[0], 16)] = int(p[1])
funcs = set(a & ~1 for a in entries)
m = R.Map(A, B, funcs)
m.build(log=lambda *x: None)
m.finish()

b_entry, b_resume = set(), set()
for mm in re.finditer(r'\{0x([0-9A-F]{8})u, ([01])u, ([01])u,', open(args.dispatch).read()):
    (b_resume if mm.group(3) == '1' else b_entry).add(int(mm.group(1), 16))

tally = collections.Counter()
missing = []
for a in sorted(entries):
    if (a >> 24) != 8:
        continue
    kind, b, note = m.lookup(a)
    if b is None:
        tally[('unplaced', '')] += 1
        continue
    b &= ~1
    where = 'entry' if b in b_entry else 'inside' if b in b_resume else 'missing'
    tally[(where, kind)] += 1
    if where == 'missing':
        oa, ob = a - R.ROM_BASE, b - R.ROM_BASE
        same = A.norm[oa:oa + 16] == B.norm[ob:ob + 16]
        missing.append((a, b, entries[a], kind, same))
for (where, kind), n in sorted(tally.items()):
    print("%-9s %-8s %6d" % (where, kind, n))
ok = [x for x in missing if x[3] == 'exact' and x[4]]
print("missing in B: %d; placed exactly with the same first 16 bytes: %d" % (len(missing), len(ok)))
if args.out:
    with open(args.out, 'w') as f:
        f.write("# PROPOSALS from regionmap/carry_functions.py: function entries build A\n"
                "# knows and build B's finder did not reach. For review; not merged.\n\n")
        for a, b, thumb, kind, same in ok:
            f.write('[[extra_func]]\naddr = 0x%08X\nmode = "%s"\nnote = "carried from A 0x%08X (%s, same first 16 bytes)"\n\n' % (
                b, 'thumb' if thumb else 'arm', a, kind))
