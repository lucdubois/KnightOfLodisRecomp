#!/usr/bin/env python3
"""The states the text and action checks start from, in both plain games, as
they were made on 2026-11-25 (each step was run from an interactive snippet;
this file is those steps in one place). From `worldmap`, `prep` and `battle0`
(scripts_to_worldmap.py, scripts_to_battle.py).

    b_move      the move choice               b_cmd     the command menu
    b_arms      the ARMS list                 b_talent  the TALENT list
    b_status    the battle's status window
    org         Organize's grid               org_status  a unit's window there
    worldmap_navi   the world map with Options > Navigation ON (it is OFF in
                    the USA save, so no NAVI box or card shows otherwise)
    prep2, battle2, b2_status   a Training battle with two units a side: its
                    setup, its start, the status window

Japan only, made by hand before (hire a unit named あいう in the shop):
`hired`, `org_hired`; from it `org17_name`, `org21_name` (the help cursor on a
unit's name) and `org17_help` (the help box open on Hard Leather):
    probe_jp.py org_hired x.png --save org17_name UP:20 A:40 SELECT DOWN:12
    probe_jp.py org_hired x.png --save org21_name A:40 SELECT DOWN:12
    probe_jp.py org_hired x.png --save org17_help UP:20 A:40 SELECT DOWN:12 x7 A:40
"""
from rig import Pair


def keys(p, *seq):
    for k, after in seq:
        p.press(k, after=after)


with Pair(load='battle0') as p:
    p.run(30)
    keys(p, ('A', 60), ('A', 60)); p.save('b_move')          # (the first A is the move choice)
    p.both(lambda g: g.load('battle0')); p.run(30)
    keys(p, ('A', 60), ('DOWN', 30), ('A', 60)); p.save('b_cmd')
    keys(p, ('A', 60)); p.save('b_arms')
    p.both(lambda g: g.load('b_cmd')); p.run(20)
    keys(p, ('RIGHT', 30), ('A', 60)); p.save('b_talent')
    p.both(lambda g: g.load('battle0')); p.run(20)
    keys(p, ('B', 80)); p.save('b_status')

    p.both(lambda g: g.load('worldmap')); p.run(30)
    keys(p, ('R', 50), ('A', 120)); p.save('org')
    keys(p, ('A', 80)); p.save('org_status')

    # Options: R, System (the fourth icon), Option (its fourth), Navigation
    # (the fourth row): A opens its choice, UP is ON, A takes it.
    p.both(lambda g: g.load('worldmap')); p.run(30)
    keys(p, ('R', 50), ('RIGHT', 30), ('RIGHT', 30), ('RIGHT', 30), ('A', 80),
         ('RIGHT', 30), ('RIGHT', 30), ('RIGHT', 30), ('A', 90),
         ('DOWN', 20), ('DOWN', 20), ('DOWN', 20), ('A', 40), ('UP', 30), ('A', 40),
         ('B', 70), ('B', 70), ('B', 70))
    p.save('worldmap_navi')

    # Two units on Team A, one on Team B, start.
    p.both(lambda g: g.load('prep')); p.run(30)
    keys(p, ('A', 90), ('A', 90), ('A', 90), ('RIGHT', 30), ('A', 90), ('RIGHT', 30), ('A', 90), ('A', 90))
    p.save('prep2')
    keys(p, ('R', 60), ('A', 120), ('DOWN', 30), ('A', 90), ('A', 90), ('A', 90),
         ('R', 60), ('A', 120), ('UP', 30), ('A', 60))
    p.run(1640); p.save('battle2')
    p.run(20); keys(p, ('B', 80)); p.save('b2_status')
