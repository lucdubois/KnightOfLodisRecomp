#!/usr/bin/env python3
"""cmp_shots.py BASE_DIR NEW_DIR [--mask-x N]: the two sets of pictures
(.ppm), file by file: identical, or how many pixels differ. --mask-x N
ignores columns under N (the menu's bobbing hand)."""
import os, sys
a, b = sys.argv[1], sys.argv[2]
mask = int(sys.argv[sys.argv.index('--mask-x') + 1]) if '--mask-x' in sys.argv else 0


def ppm(path):
    d = open(path, 'rb').read()
    parts = d.split(maxsplit=4)
    w, h = int(parts[1]), int(parts[2])
    return w, h, parts[4][-w * h * 3:]


names = sorted(f for f in os.listdir(a) if f.endswith('.ppm'))
same = 0
for f in names:
    pb = os.path.join(b, f)
    if not os.path.exists(pb):
        print('MISSING', f); continue
    da, db = open(os.path.join(a, f), 'rb').read(), open(pb, 'rb').read()
    if da == db:
        same += 1; continue
    wa, ha, xa = ppm(os.path.join(a, f)); wb, hb, xb = ppm(pb)
    if (wa, ha) != (wb, hb):
        print('SIZE', f, (wa, ha), (wb, hb)); continue
    n = sum(1 for i in range(wa * ha) if i % wa >= mask and xa[i * 3:i * 3 + 3] != xb[i * 3:i * 3 + 3])
    if n == 0: same += 1
    else: print('DIFF', f, n, 'pixels')
extra = sorted(set(f for f in os.listdir(b) if f.endswith('.ppm')) - set(names))
print('%d of %d identical%s' % (same, len(names), ('; extra in new: ' + ' '.join(extra)) if extra else ''))
