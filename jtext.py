#!/usr/bin/env python3
"""jtext.py: the Japanese ROM's (ATOJ) text, as far as it is worked out.

Text is 16-bit codes, low byte first. A code under 0xF000 is a glyph: 64 bytes
(8x16, 4bpp, two tiles) at FONT + code * 64. Codes from 0xF000 are controls
(0xF000 ends a text, 0xF100 a line; 0xF701/0xF702 close/open a speaker's
name). Names are fixed records of 8 codes, zero padded, no terminator: name
`id` (the same ids as the USA ROM's 489) is at NAMES + id * 16.

    jtext.py ROM names [first [count]]    the name records, kana as text
    jtext.py ROM text ADDR                the text at ADDR until 0xF000
"""
import struct, sys

FONT = 0x08715A5C
NAMES = 0x0861E4C8
NAME_COUNT = 489

_ROW = ("　、。.・:;?" "「」『』■■"
        "あいうえおかきくけこさしすせそたちつてとなにぬねのはひふへほまみむめもやゆよらりるれろわをん"
        "ぁぃぅぇぉっゃゅょがぎぐげござじずぜぞだぢづでどばびぶべぼぱぴぷぺぽ"
        "アイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワヲン"
        "ァィゥェォッャュョガギグゲゴザジズゼゾダヂヅデドバビブベボパピプペポヴ"
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")
# Codes 0..7 are guesses from use (0 a blank, 2 the comma, 3 the full stop);
# 8 on is read off the font.
CHARS = {i: c for i, c in enumerate(_ROW)}


def show(codes):
    out = ''
    for c in codes:
        if c in CHARS and (c >= 8 or c in (0, 2, 3)):
            out += CHARS[c]
        elif c >= 0xF000:
            out += '{%04X}' % c
        else:
            out += '<%X>' % c
    return out


def name(rom, i):
    o = NAMES - 0x08000000 + i * 16
    codes = list(struct.unpack_from('<8H', rom, o))
    while codes and codes[-1] == 0:
        codes.pop()
    return codes


def text(rom, addr, limit=400):
    o = addr - 0x08000000
    out = []
    while len(out) < limit:
        c = struct.unpack_from('<H', rom, o)[0]
        o += 2
        if c == 0xF000:
            break
        out.append(c)
    return out


if __name__ == '__main__':
    rom = open(sys.argv[1], 'rb').read()
    if sys.argv[2] == 'names':
        first = int(sys.argv[3]) if len(sys.argv) > 3 else 0
        count = int(sys.argv[4]) if len(sys.argv) > 4 else NAME_COUNT - first
        for i in range(first, first + count):
            print("%3d  %s" % (i, show(name(rom, i))))
    elif sys.argv[2] == 'text':
        print(show(text(rom, int(sys.argv[3], 16))))
