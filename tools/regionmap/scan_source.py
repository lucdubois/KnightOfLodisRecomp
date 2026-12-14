#!/usr/bin/env python3
"""scan_source.py SRC_DIR: the game addresses in a C++ source tree's CODE (not
its comments or strings): every 8-digit hex literal that starts 0x02, 0x03 or
0x08. Prints the counts, and with --list each one with its line."""
import os, re, sys

LIT = re.compile(r'\b0[xX](0[238][0-9A-Fa-f]{6})([uU]?[lL]{0,2})\b')
TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|R"(\w*)\(.*?\)\1"', re.S)


def code_only(text):
    """The text with comments and strings blanked (same length, same lines)."""
    def blank(m):
        return re.sub(r'[^\n]', ' ', m.group(0))
    return TOKEN.sub(blank, text)


def scan(path):
    text = open(path, encoding='utf-8', errors='replace').read()
    code = code_only(text)
    out = []
    for m in LIT.finditer(code):
        line = code.count('\n', 0, m.start()) + 1
        out.append((line, int(m.group(1), 16), m.start(), m.end()))
    return text, out


if __name__ == '__main__':
    src = sys.argv[1]
    total = 0
    uniq = set()
    per = []
    for root, _, files in os.walk(src):
        for f in sorted(files):
            if not f.endswith(('.cpp', '.h', '.inc', '.mm')):
                continue
            p = os.path.join(root, f)
            text, hits = scan(p)
            if hits:
                per.append((len(hits), p, text, hits))
                total += len(hits)
                uniq.update(h[1] for h in hits)
    print("files %d, literals in code %d, distinct %d" % (len(per), total, len(uniq)))
    for n, p, text, hits in sorted(per, reverse=True)[:60]:
        print("%5d %s" % (n, os.path.relpath(p, src)))
        if '--list' in sys.argv:
            lines = text.split('\n')
            for line, v, s, e in hits:
                print("        %5d: %s" % (line, lines[line - 1].strip()[:110]))
