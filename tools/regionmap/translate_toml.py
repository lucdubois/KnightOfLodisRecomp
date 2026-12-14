#!/usr/bin/env python3
"""translate_toml.py: a gbarecomp game.toml for build A, rewritten for build B
through region_map's map.

    translate_toml.py A.gba B.gba --funcs A_functions.txt --in game.toml
                      --out game_b.toml [--id NAME] [--name "Title"] [--extra B_extra.toml]

Every address value (addr, source_addr, runtime_start, source_start, start,
end) is looked up. Comments are kept as they are: the addresses in them are
build A's. Each entry that is not exact carries a `# map:` line saying how its
address was placed; an entry with an address the map cannot place, or placed
only by a kind named in --drop (unverified ones: a wrong function entry is the
worst thing a config can hold), is commented out whole, and so is an entry
holding a `# usa-only` comment line (the game's code keeps it to build A, e.g.
the USA keyboard's name typing). The checks at the end are printed, not fixed:

  - bytes: the first bytes at a ROM address, normalised, are not the same in
    both builds (a function that changed where it starts);
  - twice: two entries of A landed on one address of B.

--extra appends a hand-written file of entries for B alone (B's addresses,
reviewed like any config entry: what A's file cannot carry over, such as
functions B's finder does not reach), unchanged, at the end.
"""
import os, sys, re, hashlib, argparse, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import region_map as R

KEYS = ('addr', 'source_addr', 'runtime_start', 'source_start', 'start', 'end')
LINE = re.compile(r'^(\s*)(%s)(\s*=\s*)(0x[0-9A-Fa-f]+)(.*)$' % '|'.join(KEYS))
USA_ONLY = re.compile(r'^\s*#\s*usa-only\b')   # inside an entry: left out of B's file

HEAD = re.compile(r'^\s*\[\[?([a-z_]+)\]?\]')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a')
    ap.add_argument('b')
    ap.add_argument('--funcs')
    ap.add_argument('--in', dest='src', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--id')
    ap.add_argument('--name')
    ap.add_argument('--drop', default='table',
                    help='kinds whose entries are left out, comma separated (default: table)')
    ap.add_argument('--extra', action='append', default=[],
                    help="a hand-written file of B's own reviewed entries, appended as it is "
                         "(B's addresses; may be given more than once)")
    args = ap.parse_args()
    drop = set(k for k in args.drop.split(',') if k)

    A, B = R.Rom(args.a), R.Rom(args.b)
    funcs = set(a & ~1 for a in R.read_addresses(args.funcs)) if args.funcs else None
    m = R.Map(A, B, funcs)
    m.build(log=lambda *a: None)
    m.finish()

    lines = open(args.src).read().split('\n')
    # Entries: a header line and what follows it up to the next header. The
    # comment block right above a header belongs to the entry after it, but
    # stays where it is either way.
    out = []
    kinds = collections.Counter()
    by_section = collections.Counter()
    landed = collections.defaultdict(list)
    flags = []
    i = 0
    section = None
    block = []          # the current entry's lines, translated
    block_bad = None

    def flush():
        nonlocal block, block_bad
        if block_bad == 'usa-only':
            out.append("# USA ONLY: entry left out (a `# usa-only` line in A's entry)")
            out.extend('# ' + l if l.strip() else l for l in block)
        elif block_bad:
            out.append("# UNMAPPED (%s): entry left out" % block_bad)
            out.extend('# ' + l if l.strip() else l for l in block)
        else:
            out.extend(block)
        block, block_bad = [], None

    for line in lines:
        h = HEAD.match(line)
        if h:
            flush()
            section = h.group(1)
            block.append(line)
            continue
        if section == 'identity':
            if re.match(r'\s*sha1\s*=', line):
                line = 'sha1 = "%s"' % hashlib.sha1(B.raw).hexdigest()
            elif re.match(r'\s*md5\s*=', line):
                line = 'md5  = "%s"' % hashlib.md5(B.raw).hexdigest()
            block.append(line)
            continue
        if section == 'program':
            if args.id and re.match(r'\s*id\s*=', line):
                line = 'id           = "%s"' % args.id
            elif args.name and re.match(r'\s*name\s*=', line):
                line = 'name         = "%s"' % args.name
            block.append(line)
            continue
        if section is not None and USA_ONLY.match(line):
            block_bad = 'usa-only'      # the game's code keeps this one to the USA build
            block.append(line)
            continue
        mm = LINE.match(line)
        if not mm or section is None:
            block.append(line)
            continue
        ind, key, eq, val, rest = mm.groups()
        a = int(val, 16)
        kind, b, note = m.lookup(a)
        kinds[kind] += 1
        by_section[(section, kind)] += 1
        if b is None or kind in drop:
            block_bad = '%s 0x%08X is %s: %s' % (key, a, kind, note or 'no mapping')
            block.append(line)
            continue
        block.append('%s%s%s0x%08X%s' % (ind, key, eq, b, rest))
        if kind != 'exact' or 'DISPUTED' in note:
            block.append('%s# map: %s 0x%08X is %s (%s)' % (ind, key, a, kind, note))
        landed[(section, key, b)].append(a)
        if (a >> 24) == 8 and key != 'end':
            oa, ob = (a - R.ROM_BASE) & ~1, (b - R.ROM_BASE) & ~1
            if A.norm[oa:oa + 12] != B.norm[ob:ob + 12]:
                flags.append('bytes  [%s] %s 0x%08X -> 0x%08X (%s): %s | %s' % (
                    section, key, a, b, kind, A.raw[oa:oa + 12].hex(), B.raw[ob:ob + 12].hex()))
    flush()

    for (section, key, b), src in sorted(landed.items()):
        if len(src) > 1 and key in ('addr', 'runtime_start'):
            flags.append('twice  [%s] %s 0x%08X <- %s' % (
                section, key, b, ', '.join('0x%08X' % a for a in src)))

    head = [
        "# GENERATED by regionmap/translate_toml.py from build A's game.toml:",
        "#   A %s" % hashlib.sha1(A.raw).hexdigest(),
        "#   B %s" % hashlib.sha1(B.raw).hexdigest(),
        "# Address VALUES are B's. Addresses in the comments are still A's.",
        "# Do not edit by hand: fix the map or A's file and translate again.",
        "",
    ]
    tail = []
    for path in args.extra:
        tail += ['', '# ---- appended as it is from %s (B\'s own reviewed entries, B\'s addresses):'
                 % os.path.basename(path), '']
        tail += open(path).read().rstrip('\n').split('\n')
    open(args.out, 'w').write('\n'.join(head + out + tail) + ('\n' if tail else ''))

    print("addresses:", dict(kinds))
    for (section, kind), n in sorted(by_section.items()):
        if kind != 'exact':
            print("   %-30s %-8s %d" % (section, kind, n))
    print("flags: %d" % len(flags))
    for f in flags:
        print("  ", f)


if __name__ == '__main__':
    main()
