#!/usr/bin/env python3
"""From the state `worldmap` (scripts_to_worldmap.py) into a Training battle,
in both games: the states prep, prep_place, start_menu and battle0, then the
moments ram_evidence.py reads (each dumped under atoe/runs and atoj/runs).

World map: R opens the menu (Organize, Training, Shop, System). Training:
A picks a unit, A places it, A takes its facing; R > Create Team B; the same
for one unit of Team B (DOWN first: a unit can be on one team only);
R > Start Game; "Start battle?" starts on No, so UP then A."""
from rig import Pair, sheet

shots = []


def moment(p, tag):
    p.run(40)
    p.dump(tag)
    shots.append(p.shot(tag))


with Pair(load='worldmap') as p:
    p.run(30)
    p.press('R', after=50)
    p.press('RIGHT', after=30)
    p.press('A', after=90)                       # Training: Team A's roster
    p.save('prep'); p.dump('prep')
    for _ in range(3):
        p.press('A', after=90)                   # pick, place, facing
    p.save('prep_place'); p.dump('prep_place')
    p.press('R', after=60)
    p.press('A', after=120)                      # Create Team B
    p.press('DOWN', after=30)
    for _ in range(3):
        p.press('A', after=90)
    p.press('R', after=60)
    p.save('start_menu')
    p.press('A', after=120)                      # Start Game
    p.press('UP', after=30)
    p.press('A', after=60)                       # Yes
    p.run(1640)
    p.save('battle0'); p.dump('battle0')

    p.run(20)
    p.press('A', after=60); moment(p, 'b_menu')
    p.press('A', after=60); moment(p, 'b_move')
    p.press('RIGHT', after=20); p.press('RIGHT', after=20); moment(p, 'b_move2')
    for key, tag in (('B', 'b_status'), ('SELECT', 'b_select'), ('START', 'b_start'), ('L', 'b_l')):
        p.both(lambda g: g.load('battle0')); p.run(20)
        p.press(key, after=80); moment(p, tag)
    p.both(lambda g: g.load('battle0')); p.run(20)
    p.press('LEFT', after=20); p.press('LEFT', after=20); p.press('UP', after=20); moment(p, 'b_cursor')
    p.press('R', after=60); moment(p, 'b_rmenu')
    p.press('A', after=60); moment(p, 'b_rmenu_a')
print(sheet('battle_moments', shots, cols=3))
