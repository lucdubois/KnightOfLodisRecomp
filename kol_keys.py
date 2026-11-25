#!/usr/bin/env python3
"""kol_keys.py <atoe|atoj> STATE TAG [VAR=value ...] KEY[:after] ... : the
FULL build of a region, headless, from a state, with the keys pressed one
after the other (6 frames held, `after` frames released, 30 by default; `-:N`
only waits). The second screen's sheet is dumped at each change into
out/kol_keys/<region>_<TAG>/ (KOL_SHEET_DUMP) with the run's log and its last
picture (frame.png).

The keys go in as a runtime input replay, which counts the PPU's own frames:
a state carries its frame number, so the plain build is asked for it first
(over TCP), once per state (kept in out/state_frames.txt)."""
import os, subprocess, sys, shutil
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from rig import Game, KEYS, keyinput

region, state, tag = sys.argv[1:4]
rest = sys.argv[4:]
is_env = lambda a: '=' in a and a.split('=')[0].replace('_', '').isalnum() and a.split('=')[0].isupper()
env = dict(a.split('=', 1) for a in rest if is_env(a))
keys = [a for a in rest if not is_env(a)]


def state_frame():
    memo = os.path.join(HERE, 'out', 'state_frames.txt')
    key = '%s/%s' % (region, state)
    path = os.path.join(HERE, region, 'states', state + '.state')
    stamp = str(int(os.path.getmtime(path)))
    if os.path.exists(memo):
        for line in open(memo):
            k, s, f = line.split()
            if k == key and s == stamp: return int(f)
    g = Game(region)
    try:
        g.load(state); f = g.frame()
    finally:
        g.close()
    open(memo, 'a').write('%s %s %d\n' % (key, stamp, f))
    return f


f = state_frame() + 40
lines = []
for k in keys:
    name, _, after = k.partition(':')
    after = int(after or 30)
    if name != '-':
        lines.append('%d,0x%03X' % (f, keyinput(name))); f += 6
        lines.append('%d,0x3FF' % f)
    f += after
total = f - state_frame() + 20
out = os.path.join(HERE, 'out', 'kol_keys', '%s_%s' % (region, tag))
shutil.rmtree(out, ignore_errors=True); os.makedirs(out)
replay = os.path.join(out, 'keys.replay')
open(replay, 'w').write('\n'.join(lines or ['0,0x3FF']) + '\n')
e = dict(os.environ, KOL_UNIT_DUMP='1', KOL_SHEET_DUMP=os.path.join(out, 'sheet_%04d.ppm'),
         GBARECOMP_INPUT_REPLAY=replay, **env)
subprocess.run([os.path.join(HERE, 'run_kol.sh'), region, out, '--load-state',
                os.path.join(HERE, region, 'states', state + '.state'), '--frames', str(total)], env=e, check=False)
print(out, sorted(x for x in os.listdir(out) if x.endswith('.ppm')))
