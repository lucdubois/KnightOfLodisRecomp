#!/usr/bin/env python3
"""From boot, through Continue and the scenes after the save, to the world
map; saved as the state `worldmap` in each game (the route of
replays/c6.replay, over the rig)."""
import time
from rig import Pair

t = time.time()
with Pair() as p:
    p.run(2500)
    p.press('START', after=94)       # the title's menu, the hand on CONTINUE
    for _ in range(4):               # Continue, from save, the slot, "loaded"
        p.press('A', after=94)
    while min(p.both(lambda g: g.frame())) < 18000:
        p.press('A', after=34)       # the recap's pages and the scenes' text
    p.run(300)
    print("frames:", p.both(lambda g: g.frame()), "in %.0f s" % (time.time() - t))
    print(p.shot('worldmap'))
    p.save('worldmap')
    p.dump('worldmap')
