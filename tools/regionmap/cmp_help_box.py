#!/usr/bin/env python3
"""cmp_help_box.py GAME.png CARD.ppm: the first page (two lines) of a help
card of ours against the game's own help box showing the same text: the best
offset, how many of the card's text pixels the game's box does not have there
(ink by colour), and how many dark pixels only the game has (its frame)."""
import sys
from PIL import Image
INK = {(16, 24, 24): 'k', (41, 24, 198): 'b', (206, 0, 0): 'r', (99, 115, 123): 'g'}
game = Image.open(sys.argv[1]).convert('RGB'); card = Image.open(sys.argv[2]).convert('RGB')
gp, cp = game.load(), card.load()
X0, X1, Y0, Y1 = 12, 236, 10, 42           # the card's first two lines
cink = {(x, y): INK[cp[x, y]] for y in range(Y0, Y1) for x in range(X0, X1) if cp[x, y] in INK}
best = None
for dy in range(8, 34):
    for dx in range(-6, 14):
        wrong = extra = 0
        for y in range(Y0, Y1):
            for x in range(X0, X1):
                gx, gy = x + dx, y + dy
                g = INK.get(gp[gx, gy]) if 0 <= gx < game.width and 0 <= gy < game.height else None
                c = cink.get((x, y))
                if c is not None and g != c: wrong += 1      # our ink, not the game's
                elif c is None and g is not None: extra += 1  # the game's only: its frame, its tab
        if best is None or (wrong, extra) < best[:2]: best = (wrong, extra, dx, dy)
print('%s: card ink %d px; best offset (%d, %d); card pixels the game does not have: %d; '
      'dark pixels only the game has (the frame and HELP tab of its box): %d'
      % (sys.argv[2].split('/')[-2], len(cink), best[2], best[3], best[0], best[1]))
