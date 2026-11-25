#!/usr/bin/env python3
"""jhelp.py: the HELP, NAVI and message texts of the two ROMs side by side.

    jhelp.py USA.gba JP.gba check             ids line up? (numbers, figures, names)
    jhelp.py USA.gba JP.gba show BANK first [count]   BANK: help | navi | msg
    jhelp.py USA.gba JP.gba png BANK id [id...] --out X.png   Japanese entries drawn

A USA bank: u16 offsets from the bank, an entry is two header bytes then one
byte a character until 0xFF. A Japanese bank is an "m7" bank (jtext.py); an
entry's header is the offset of each of its lines, and the bank's record says
how many pages (two lines each) and lines it has.
"""
import re, struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import jtext

BANKS = {            # USA bank(s), Japanese bank
    'help': ((0x0874B6DC, 0x0875976C), 0x08737B78),
    'navi': ((0x0875D99A,), 0x08751A74),
    'msg': ((0x0875C8DE,), 0x08750144),
}


def u16(r, a): return struct.unpack_from('<H', r, a - 0x08000000)[0]
def u32(r, a): return struct.unpack_from('<I', r, a - 0x08000000)[0]


def usa_entry(U, bank, i):
    banks = BANKS[bank][0]
    b, idx = (banks[0], i) if (len(banks) == 1 or i <= 0x1FF) else (banks[1], i - 0x200)
    a = b + u16(U, b + 2 * idx) + 2
    out = []
    while len(out) < 1500:
        c = U[a - 0x08000000]; a += 1
        if c == 0xFF: break
        out.append(c)
    return out


def usa_show(bs):
    s = ''; i = 0
    while i < len(bs):
        b = bs[i]; i += 1
        if b < 0x1A: s += chr(65 + b)
        elif b < 0x34: s += chr(97 + b - 0x1A)
        elif b < 0x3E: s += chr(48 + b - 0x34)
        elif b == 0x89: s += ' '
        elif b == 0x88: s += '|'
        elif b == 0x8E: s += '#'
        elif b in (0x80, 0x81, 0x87): s += '{%02X:%02X}' % (b, bs[i]); i += 1
        elif 0x3E <= b < 0x3E + 18: s += "!?.,:&_%'()<>+-*/="[b - 0x3E]
        else: s += '{%02X}' % b
    return s


def jp_count(J, bank):
    B = BANKS[bank][1] - 0x08000000
    assert J[B:B + 2] == b'm7'
    return struct.unpack_from('<H', J, B + 2)[0]


def jp_entry(J, bank, i):
    B = BANKS[bank][1] - 0x08000000
    off, a, b, c = struct.unpack_from('<IHHI', J, B + 4 + i * 12)
    p = B + off
    hs = struct.unpack_from('<H', J, p)[0]
    q = p + hs; codes = []
    while len(codes) < 1500:
        w = struct.unpack_from('<H', J, q)[0]; q += 2
        if w == 0xF000: break
        codes.append(w)
    return codes, (a, b, c)


def jp_marks(codes):
    s = ''
    for c in codes:
        if 0xAF <= c <= 0xB8: s += chr(48 + c - 0xAF)
        elif (c & 0xFF00) == 0xF400: s += '{80:%02X}' % (c & 0xFF)
        elif (c & 0xFF00) == 0xFE00: s += '{87:%02X}' % (c & 0xFF)
        else: s += ' '
    return s


def glyph(J, code):
    o = jtext.FONT - 0x08000000 + code * 64
    px = [[0] * 8 for _ in range(16)]
    for y in range(16):
        for x in range(8):
            b = J[o + y * 4 + x // 2]
            px[y][x] = (b >> 4) if (x & 1) else (b & 0xF)
    return px


def draw(J, entries, path, scale=3):
    from PIL import Image, ImageDraw
    rows = []
    for label, codes in entries:
        line = []
        lines = [line]
        for c in codes:
            if c == 0xF100:
                line = []; lines.append(line)
            elif c < 0xF000:
                line.append(c)
            else:
                line.append(-c)
        rows.append((label, lines))
    h = sum(18 * len(l) + 6 for _, l in rows) + 4
    w = 60 + 8 * 40
    im = Image.new('RGB', (w, h), (16, 16, 40))
    d = ImageDraw.Draw(im)
    y = 2
    for label, lines in rows:
        d.text((2, y + 2), label, fill=(255, 220, 90))
        for line in lines:
            x = 60
            for c in line:
                if c < 0:
                    d.rectangle([x, y + 2, x + 7, y + 13], outline=(255, 90, 90))
                    d.text((x + 1, y + 2), '%X' % ((-c) & 0xF), fill=(255, 90, 90))
                else:
                    g = glyph(J, c)
                    for yy in range(16):
                        for xx in range(8):
                            if g[yy][xx]:
                                v = 255 if g[yy][xx] == 1 else 150
                                im.putpixel((x + xx, y + yy), (v, v, v))
                x += 8
                if x > w - 8: break
            y += 18
        y += 6
    im = im.resize((w * scale, h * scale), Image.NEAREST)
    im.save(path)


if __name__ == '__main__':
    U = open(sys.argv[1], 'rb').read()
    J = open(sys.argv[2], 'rb').read()
    cmd = sys.argv[3]
    if cmd == 'check':
        for bank in BANKS:
            n = jp_count(J, bank)
            same = 0; bad = []
            for i in range(n):
                us = usa_show(usa_entry(U, bank, i))
                js = jp_marks(jp_entry(J, bank, i)[0])
                marks = lambda s: sorted(re.findall(r'\{8[07]:..\}', s))
                nums = lambda s: sorted(re.findall(r'\d+', re.sub(r'\{[^}]*\}', ' ', s)))
                if marks(us) == marks(js) and nums(us) == nums(js): same += 1
                else: bad.append(i)
            print('%s: %d entries in Japan; numbers, figures and names agree in %d' % (bank, n, same))
            print('   differ:', ' '.join('%X' % b for b in bad[:60]), '...' if len(bad) > 60 else '')
    elif cmd == 'show':
        bank = sys.argv[4]; first = int(sys.argv[5], 0)
        count = int(sys.argv[6], 0) if len(sys.argv) > 6 else 1
        for i in range(first, first + count):
            codes, (a, b, c) = jp_entry(J, bank, i)
            print('%03X U: %s' % (i, usa_show(usa_entry(U, bank, i))))
            print('    J: (%04X %04X %X) %s' % (a, b, c, jtext.show(codes)))
    elif cmd == 'png':
        bank = sys.argv[4]
        out = sys.argv[sys.argv.index('--out') + 1]
        ids = [int(x, 0) for x in sys.argv[5:sys.argv.index('--out')]]
        draw(J, [('%03X' % i, jp_entry(J, bank, i)[0]) for i in ids], out)
