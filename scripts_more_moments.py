#!/usr/bin/env python3
"""More moments for ram_evidence.py, from the states of scripts_to_battle.py:
Organize and the shop from the world map, the end of a turn in the battle."""
from rig import Pair, sheet

shots = []


def moment(p, tag, wait=40):
    p.run(wait)
    p.dump(tag)
    shots.append(p.shot(tag))


with Pair(load='worldmap') as p:
    p.run(30)
    p.press('R', after=50)
    p.press('A', after=120); moment(p, 'w_organize')          # Organize: the roster
    p.press('A', after=90); moment(p, 'w_org_unit')           # a unit's menu
    p.press('A', after=90); moment(p, 'w_org_unit2')
    p.both(lambda g: g.load('worldmap')); p.run(30)
    p.press('R', after=50); p.press('RIGHT', after=30); p.press('RIGHT', after=30)
    p.press('A', after=150); moment(p, 'w_shop')              # Shop
    p.press('A', after=120); moment(p, 'w_shop2')
    p.press('A', after=120); moment(p, 'w_shop3')
    p.both(lambda g: g.load('worldmap')); p.run(30)
    p.press('R', after=50)
    for _ in range(3):
        p.press('RIGHT', after=30)
    p.press('A', after=120); moment(p, 'w_system')            # System
    p.both(lambda g: g.load('battle0')); p.run(20)
    p.press('LEFT', after=20); p.press('LEFT', after=20); p.press('UP', after=20)
    p.press('R', after=60); p.press('A', after=60)            # End of Turn
    p.press('UP', after=30); p.press('A', after=60)           # Yes
    moment(p, 'b_turn_b', 200)
    moment(p, 'b_turn_b2', 300)
print(sheet('more_moments', shots, cols=3))
