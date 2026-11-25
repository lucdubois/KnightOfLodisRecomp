#!/usr/bin/env python3
"""probe_jp.py STATE OUT.png KEY[:after] ... : the Japanese plain game from a
state, one picture after each key (a contact sheet). `-` waits 30 frames.
    --game atoe for the USA game, --save NAME to keep the final state."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rig import Game
from PIL import Image
args = sys.argv[1:]
game = 'atoj'; save = None
if '--game' in args:
    i = args.index('--game'); game = args[i + 1]; del args[i:i + 2]
if '--save' in args:
    i = args.index('--save'); save = args[i + 1]; del args[i:i + 2]
state, out, keys = args[0], args[1], args[2:]
g = Game(game)
try:
    g.load(state)
    g.run(30)
    shots = [('start', g.shot())]
    for k in keys:
        name, _, after = k.partition(':')
        if name == '-':
            g.run(int(after or 30))
        else:
            g.press(name, 6, int(after or 30))
        shots.append((k, g.shot()))
    if save:
        g.save(save)
finally:
    g.close()
cols = min(4, len(shots)); rows = (len(shots) + cols - 1) // cols
S = 2
sheet = Image.new('RGB', (cols * (240 * S + 4), rows * (160 * S + 4)), (40, 40, 40))
for i, (k, im) in enumerate(shots):
    sheet.paste(im.resize((240 * S, 160 * S), Image.NEAREST), ((i % cols) * (240 * S + 4), (i // cols) * (160 * S + 4)))
sheet.save(out)
print(out, [k for k, _ in shots])
