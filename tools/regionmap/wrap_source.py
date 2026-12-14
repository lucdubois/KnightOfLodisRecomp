#!/usr/bin/env python3
"""wrap_source.py SRC_DIR [--dry]: wrap every game address in a C++ source
tree's code in usa(): 0x02029D40u becomes usa(0x02029D40u) (kol::usa outside
namespace kol), and each file touched includes kol_region.h. Comments and
strings are left alone. Run again, it changes nothing: an address inside
usa(), usa_only() or japan_only() is marked already, and kol_region.h and the
tables generated for it are not read.

Not wrapped (kol_region.h says why): the hardware's bounds and the sanity
bounds near them, the sound library's pointer, the project's own scratch RAM,
and what only looks like an address.
"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scan_source as S

KEEP = {
    0x02000000: 'EWRAM start', 0x02040000: 'EWRAM end',
    0x03000000: 'IWRAM start', 0x03008000: 'IWRAM end',
    0x08000000: 'ROM start', 0x08800000: 'ROM end (8 MiB)',
    0x0203FB00: 'a sanity bound', 0x0203FF00: 'a sanity bound',
    0x0203FF98: 'a sanity bound', 0x0203FFF0: 'a sanity bound',
    0x03007000: 'the stack area', 0x03007FF0: "the sound library's pointer",
    0x0203F000: 'our scratch RAM', 0x0203F600: 'our scratch RAM', 0x0203FE00: 'our scratch RAM / a bound',
}
KEEP_IN = {('kol_shaders.cpp', 0x02014B50): "a zip's central directory signature"}

MARKED = re.compile(r'\b(usa|usa_only|japan_only)\(\s*$')
NS = re.compile(r'\bnamespace\s+(\w+)?\s*\{|\{|\}')


def kol_ranges(code):
    """[start, end) spans of the code that are inside `namespace kol { }`."""
    spans, stack = [], []
    for m in NS.finditer(code):
        t = m.group(0)
        if t == '}':
            if stack:
                name, at = stack.pop()
                if name == 'kol':
                    spans.append((at, m.start()))
        else:
            stack.append((m.group(1) if t != '{' else None, m.end()))
    return spans


def main():
    src = sys.argv[1]
    dry = '--dry' in sys.argv
    wrapped = kept = already = 0
    files = 0
    for f in sorted(os.listdir(src)):
        # (kol_region*: the header and the tables generated for it.)
        if not f.endswith(('.cpp', '.h', '.inc', '.mm')) or f.startswith('kol_region'):
            continue
        path = os.path.join(src, f)
        text, hits = S.scan(path)
        if not hits:
            continue
        code = S.code_only(text)
        spans = kol_ranges(code)
        # An .inc is a table pulled in from inside namespace kol.
        in_kol = (lambda pos: True) if f.endswith('.inc') else \
            (lambda pos: any(a <= pos < b for a, b in spans))
        out, last, n = [], 0, 0
        for line, v, s, e in hits:
            if v in KEEP or (f, v) in KEEP_IN:
                kept += 1
                continue
            # Marked already: usa(), or one region's own (usa_only, japan_only).
            if MARKED.search(code[max(0, s - 16):s]):
                already += 1
                continue
            out.append(text[last:s])
            out.append(('usa(' if in_kol(s) else 'kol::usa(') + text[s:e] + ')')
            last = e
            n += 1
        if not n:
            continue
        out.append(text[last:])
        new = ''.join(out)
        if not f.endswith('.inc') and '#include "kol_region.h"' not in new:
            # After the file's last #include of its opening block.
            incs = list(re.finditer(r'^#include [^\n]*\n', new, re.M))
            if incs:
                # The first run of includes: stop at the first gap of code.
                at = incs[0].end()
                for a, b in zip(incs, incs[1:]):
                    if new[a.end():b.start()].strip():
                        break
                    at = b.end()
                new = new[:at] + '#include "kol_region.h"\n' + new[at:]
            else:
                m = re.search(r'^#pragma once\n', new, re.M)
                at = m.end() if m else 0
                new = new[:at] + '\n#include "kol_region.h"\n' + new[at:]
        wrapped += n
        files += 1
        if not dry:
            open(path, 'w', encoding='utf-8').write(new)
    print("wrapped %d in %d files; kept as written %d; already wrapped %d" % (wrapped, files, kept, already))


if __name__ == '__main__':
    main()
