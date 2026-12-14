#!/usr/bin/env python3
"""battle_list_evidence.py: where the Japanese game keeps the four fields of
the battle's work block that the weapon and spell lists are read from
(kol_unit_data.cpp battle_list_row), found in the two games' memory at the
same three moments: the command menu (b_cmd), the ARMS list (b_arms) and the
TALENT list (b_talent). The block is [0x0202B26C] in the USA game."""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rig import Pair

STATES = ('b_cmd', 'b_arms', 'b_talent')
SIZE = 0x2400
blocks = {}
with Pair() as p:
    for st in STATES:
        p.both(lambda g: g.load(st)); p.run(20)
        be, bj = p.e.u32(0x0202B26C), p.j.u32(0x0202BC9C)
        blocks[st] = (be, p.e.read(be, SIZE), bj, p.j.read(bj, SIZE))
        print('%s: USA block %08X, Japan block %08X' % (st, be, bj))

U = {st: blocks[st][1] for st in STATES}
J = {st: blocks[st][3] for st in STATES}


def u16(b, o): return struct.unpack_from('<H', b, o)[0]
def u32(b, o): return struct.unpack_from('<I', b, o)[0]


# 1. the mode byte: USA +0x2047
want = tuple(U[st][0x2047] for st in STATES)
print('\nmode byte, USA +0x2047 =', want)
print('  Japan offsets with the same three values:',
      ' '.join('%04X' % o for o in range(0x1E00, 0x2200) if tuple(J[st][o] for st in STATES) == want))

# 2. the acting record: USA +0x203C
want = tuple(u32(U[st], 0x203C) for st in STATES)
print('\nacting record, USA +0x203C =', ['%08X' % v for v in want])
cands = [o for o in range(0x1E00, 0x2200, 4) if all(0x02000000 <= u32(J[st], o) < 0x02040000 for st in STATES)
         and len(set(u32(J[st], o) for st in STATES)) == 1]
print('  Japan u32 fields holding one EWRAM pointer at all three:',
      ' '.join('%04X=%08X' % (o, u32(J['b_cmd'], o)) for o in cands))

# 3. the list: USA +0x1E94 (16 bytes)
for st in ('b_arms', 'b_talent'):
    print('\nlist at %s, USA +0x1E94 = %s' % (st, U[st][0x1E94:0x1EA4].hex(' ')))
lst = {st: U[st][0x1E94:0x1E9C] for st in ('b_arms', 'b_talent')}
print('  Japan offsets holding the same 8 bytes at both moments:',
      ' '.join('%04X' % o for o in range(0x1C00, 0x2200) if all(J[st][o:o + 8] == lst[st] for st in lst)))

# 4. the window object: USA +0x206C (title u16 +0x0E, row u16 +0x16 and +0x1A)
for st in ('b_arms', 'b_talent'):
    print('\nwindow object at %s, USA +0x206C = %s' % (st, U[st][0x206C:0x206C + 0x24].hex(' ')))
print('  Japan offsets X where u16 X+0x0E is the same title at both moments and X+0x16, X+0x1A are 0:',
      ' '.join('%04X' % o for o in range(0x1E00, 0x2200, 2)
               if all(u16(J[st], o + 0x0E) == u16(U[st], 0x206C + 0x0E) and u16(J[st], o + 0x16) == 0
                      and u16(J[st], o + 0x1A) == 0 for st in ('b_arms', 'b_talent'))))
print('  Japan offsets X where the object\'s first 0x24 bytes are the USA ones at both moments:',
      ' '.join('%04X' % o for o in range(0x1E00, 0x2200, 2)
               if all(J[st][o:o + 0x24] == U[st][0x206C:0x206C + 0x24] for st in ('b_arms', 'b_talent'))))
