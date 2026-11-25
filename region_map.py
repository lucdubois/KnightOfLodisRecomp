#!/usr/bin/env python3
"""region_map.py: map the addresses of one build of a GBA game onto another
build of the same game (another region, another revision).

    region_map.py A.gba B.gba [--funcs A_functions.txt] [--out B.map]
                  [--report B.changes] [--query addresses.txt ...] [--verbose]

How (no disassembler, no function list needed):

 1. Both ROMs are normalised: what a relinked build changes without changing
    the code is masked out. That is every word that is a pointer (into ROM,
    EWRAM or IWRAM), and the offset bits of every Thumb BL pair and ARM B/BL.
 2. 16-byte pieces that occur once in each normalised ROM are anchors; each
    is grown both ways while the normalised bytes agree. Long ones are
    trusted; a short one is kept only where a trusted one nearby moved by
    about as much (a short piece can agree with the wrong place by chance).
    The result is a list of strong segments: A[a0, a0+n) is B[b0, b0+n).
 3. Inside a strong segment the masked words pair up one for one. A pointer
    pair in a literal pool says "A's address X is B's address Y": that maps
    the RAM variables and the data tables. A BL pair says "A's function F is
    B's function G", even where the two bodies differ.
 4. A pair into ROM outside every segment seeds a new segment there (tables
    and functions that had no anchor of their own); repeated until nothing
    is new.
 5. What is left between two neighbouring segments is a stretch that
    changed. Its instructions are lined up without their immediates; the
    runs that agree become weak segments, and the instructions and pool
    constants that differ in place are the changes report: the structure
    offsets and sizes that differ between the builds.

The map answers a query address as:
    exact    in a strong segment, or an address the pairs voted for
    aligned  in a stretch that changed, lined up by its instructions
    table    paired only by its place in a pointer table (unverified)
    checked, guess, heap   from the overrides file (--overrides), by hand
    derived  no vote of its own; its nearest voted neighbours on both sides
             moved by the same amount (a field of a mapped structure)
    near     as derived, from the lower neighbour only (the object that
             starts there, if its layout is the same)
    none     unmapped: for a person to place
"""
import sys, struct, re, bisect, collections, argparse, difflib

ROM_BASE = 0x08000000
K = 16            # anchor length, bytes
STEP = 8          # A is indexed every STEP bytes
TRUST = 64        # a grown anchor this long is trusted by itself
SLACK = 0x1000    # a short one: a trusted neighbour moved within this of it,
REACH = 0x8000    # no further than this away
GAP_LIMIT = 8192  # the longest changed stretch lined up


def is_ptr(w, rom_size):
    t = w >> 24
    if t == 8:
        return (w & 0x00FFFFFF) < rom_size
    if t == 2:
        return w < 0x02040000
    if t == 3:
        return w < 0x03008000
    return False


_BL = re.compile(rb'(?=[\x00-\xff][\xf0-\xf7][\x00-\xff][\xf8-\xff])', re.S)
_LDR_PC = re.compile(rb'(?=[\x00-\xff][\x48-\x4f])', re.S)


class Rom:
    def __init__(self, path):
        self.raw = raw = open(path, 'rb').read()
        self.size = size = len(raw)
        n = bytearray(raw)
        self.ptr_offs = []          # offsets of pointer words (4-aligned)
        self.bl_offs = []           # offsets of Thumb BL pairs (2-aligned)
        # Thumb BL pairs: keep the class, drop the offset.
        for m in _BL.finditer(raw):
            o = m.start()
            if o & 1:
                continue
            n[o] = 0x00
            n[o + 1] = 0xF0
            n[o + 2] = 0x00
            n[o + 3] = 0xF8
            self.bl_offs.append(o)
        # Pointer words and ARM B/BL: keep the top byte.
        o = 0
        for (w,) in struct.iter_unpack('<I', raw):
            t = w >> 24
            if t in (2, 3, 8):
                if is_ptr(w, size):
                    n[o] = n[o + 1] = n[o + 2] = 0xAA
                    self.ptr_offs.append(o)
            elif t in (0xEA, 0xEB):
                n[o] = n[o + 1] = n[o + 2] = 0xBB
            o += 4
        self.norm = bytes(n)
        # Words a Thumb `ldr rX, [pc, #imm]` reads: the literal pools. A pointer
        # there is one the code loads; a pointer-like word elsewhere may be art.
        lit = set()
        for m in _LDR_PC.finditer(raw):
            p = m.start()
            if p & 1:
                continue
            lit.add(((p + 4) & ~3) + raw[p] * 4)
        self.lit = lit

    def word(self, o):
        return struct.unpack_from('<I', self.raw, o)[0]

    def half(self, o):
        return struct.unpack_from('<H', self.raw, o)[0]

    def bl_target(self, o):
        h1, h2 = struct.unpack_from('<HH', self.raw, o)
        off = ((h1 & 0x7FF) << 12) | ((h2 & 0x7FF) << 1)
        if off & 0x400000:
            off -= 0x800000
        return ROM_BASE + o + 4 + off


def common_fwd(A, a, B, b):
    lim = min(len(A) - a, len(B) - b)
    n = 0
    step = 64
    while n < lim:
        s = min(step, lim - n)
        if A[a + n:a + n + s] == B[b + n:b + n + s]:
            n += s
            step = min(step * 2, 1 << 16)
            continue
        lo, hi = 0, s
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if A[a + n:a + n + mid] == B[b + n:b + n + mid]:
                lo = mid
            else:
                hi = mid
        return n + lo
    return n


def common_back(A, a, B, b):
    """Length of the common run ending just before A[a], B[b]."""
    lim = min(a, b)
    n = 0
    step = 64
    while n < lim:
        s = min(step, lim - n)
        if A[a - n - s:a - n] == B[b - n - s:b - n]:
            n += s
            step = min(step * 2, 1 << 16)
            continue
        lo, hi = 0, s
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if A[a - n - mid:a - n] == B[b - n - mid:b - n]:
                lo = mid
            else:
                hi = mid
        return n + lo
    return n


def fuzzy(h):
    """A Thumb halfword without its immediate: what stays when code around it
    grew or shrank (branch and pool offsets) or a constant changed."""
    t = h >> 11
    if t in (0b00100, 0b00101, 0b00110, 0b00111, 0b01001):
        return h & 0xFF00                      # mov/cmp/add/sub #imm8, ldr [pc]
    if t in (0b01100, 0b01101, 0b01110, 0b01111, 0b10000, 0b10001, 0, 1, 2):
        return h & 0xF83F                      # [rb, #imm5], shifts by imm5
    if t in (0b10010, 0b10011, 0b10100, 0b10101):
        return h & 0xFF00                      # [sp, #imm8], add rd, pc/sp
    if (h >> 12) == 0xD and ((h >> 8) & 0xF) < 0xE:
        return h & 0xFF00                      # bcc
    if t == 0b11100:
        return 0xE000                          # b
    if (h >> 8) == 0xB0:
        return h & 0xFF80                      # add/sub sp
    if t == 0b00011 and (h & 0x0400):
        return h & 0xFE3F                      # add/sub #imm3
    return h


def describe(h):
    """(what, immediate) of a Thumb instruction with one, else None."""
    t = h >> 11
    if t == 0b00100: return ('mov r,#', h & 0xFF)
    if t == 0b00101: return ('cmp r,#', h & 0xFF)
    if t == 0b00110: return ('add r,#', h & 0xFF)
    if t == 0b00111: return ('sub r,#', h & 0xFF)
    if t == 0b01100: return ('str [r,#]', ((h >> 6) & 31) * 4)
    if t == 0b01101: return ('ldr [r,#]', ((h >> 6) & 31) * 4)
    if t == 0b01110: return ('strb [r,#]', (h >> 6) & 31)
    if t == 0b01111: return ('ldrb [r,#]', (h >> 6) & 31)
    if t == 0b10000: return ('strh [r,#]', ((h >> 6) & 31) * 2)
    if t == 0b10001: return ('ldrh [r,#]', ((h >> 6) & 31) * 2)
    if t == 0b00011 and (h & 0x0400): return ('add/sub r,r,#', (h >> 6) & 7)
    return None


def trivial(key):
    return key.count(key[0]) >= K - 2 or len(set(key)) <= 3


class Map:
    def __init__(self, A, B, funcs=None):
        self.A, self.B = A, B
        self.funcs = funcs                    # A's function entries (bit 0 clear) or None
        self.segs = []                        # (a0, b0, n), sorted by a0, disjoint in A
        self.starts = []
        self.weak = set()                     # segment starts that came from lining a gap up
        self.ptr_votes = collections.defaultdict(collections.Counter)   # literal pools
        self.tab_votes = collections.defaultdict(collections.Counter)   # pointer tables, contents agree
        self.tab_weak = collections.defaultdict(collections.Counter)    # pointer tables, by place only
        self.fn_votes = collections.defaultdict(collections.Counter)    # BL pairs
        self.changes = []                     # (A offset, B offset): differs in place
        self.overrides = {}                   # A address -> (B address, kind, why): by hand
        self.changed_at = {}
        self._voted = set()

    # -- segments ---------------------------------------------------------
    def anchors(self):
        A, B = self.A.norm, self.B.norm
        idx = {}
        for a in range(0, len(A) - K, STEP):
            key = A[a:a + K]
            if trivial(key):
                continue
            idx[key] = -1 if key in idx else a
        hits = {}
        for b in range(0, len(B) - K, 2):
            key = B[b:b + K]
            a = idx.get(key)
            if a is None or a < 0:
                continue
            hits[key] = -1 if key in hits else b
        out = [(idx[k], b) for k, b in hits.items() if b >= 0]
        out.sort()
        return out

    def grow(self, a, b):
        A, B = self.A.norm, self.B.norm
        back = common_back(A, a, B, b)
        fwd = common_fwd(A, a, B, b)
        a0, b0, n = a - back, b - back, back + fwd
        # Every delta is even (Thumb): an odd end is a byte that agreed by chance.
        if a0 & 1:
            a0, b0, n = a0 + 1, b0 + 1, n - 1
        return a0, b0, n & ~1

    def add_segment(self, a0, b0, n, minimum=8, weak=False):
        """Insert, keeping A-side ranges disjoint (the longer one wins an overlap)."""
        if n < minimum:
            return False
        i = bisect.bisect_right(self.starts, a0) - 1
        if i >= 0:
            pa, pb, pn = self.segs[i]
            if pa + pn > a0:
                if pa + pn >= a0 + n or (pb - pa != b0 - a0 and pn >= n):
                    return False
                cut = pa + pn - a0
                a0, b0, n = a0 + cut, b0 + cut, n - cut
        j = bisect.bisect_left(self.starts, a0)
        while j < len(self.segs) and self.segs[j][0] < a0 + n:
            na, nb, nn = self.segs[j]
            if nb - na == b0 - a0 or nn >= n:
                n = na - a0
                break
            # The new one is longer: the old one keeps what sticks out after it.
            end = a0 + n
            was_weak = na in self.weak
            self.weak.discard(na)
            del self.segs[j]
            del self.starts[j]
            if na + nn > end:
                cut = end - na
                self.segs.insert(j, (na + cut, nb + cut, nn - cut))
                self.starts.insert(j, na + cut)
                if was_weak:
                    self.weak.add(na + cut)
                break
        if n < minimum:
            return False
        j = bisect.bisect_left(self.starts, a0)
        self.segs.insert(j, (a0, b0, n))
        self.starts.insert(j, a0)
        if weak:
            self.weak.add(a0)
        else:
            self.weak.discard(a0)
        return True

    def seg_of(self, a):
        i = bisect.bisect_right(self.starts, a) - 1
        if i >= 0:
            a0, b0, n = self.segs[i]
            if a < a0 + n:
                return self.segs[i]
        return None

    def rom_exact(self, off):
        s = self.seg_of(off)
        return None if s is None else off - s[0] + s[1]

    # -- votes ------------------------------------------------------------
    def vote(self):
        """Pair the masked words of every strong segment not counted yet.
        Returns the new ROM pointer pairs."""
        A, B = self.A, self.B
        new_rom = []
        for a0, b0, n in self.segs:
            d = b0 - a0
            if d & 3 or a0 in self.weak:
                continue
            i = bisect.bisect_left(A.ptr_offs, a0)
            while i < len(A.ptr_offs) and A.ptr_offs[i] + 4 <= a0 + n:
                o = A.ptr_offs[i]
                i += 1
                if o in self._voted:
                    continue
                self._voted.add(o)
                wa, wb = A.word(o), B.word(o + d)
                if (wa >> 24) != (wb >> 24) or not is_ptr(wb, B.size):
                    continue
                if o in A.lit and (o + d) in B.lit:
                    self.ptr_votes[wa][wb] += 1
                elif wa != wb:
                    # In a table: a word that changed between the builds and is a
                    # pointer in both is a relocated pointer (art does not change).
                    # But a table is all masked words: one with an entry more in B
                    # still lines up, every later pair wrong. So a table pair counts
                    # only when what the two point at agrees.
                    oa, ob = (wa - ROM_BASE) & ~1, (wb - ROM_BASE) & ~1
                    if (wa >> 24) == 8 and common_fwd(A.norm, oa, B.norm, ob) >= 12:
                        self.tab_votes[wa][wb] += 1
                    else:
                        self.tab_weak[wa][wb] += 1
                        continue
                else:
                    continue
                if (wa >> 24) == 8:
                    new_rom.append((wa, wb))
            i = bisect.bisect_left(A.bl_offs, a0)
            while i < len(A.bl_offs) and A.bl_offs[i] + 4 <= a0 + n:
                o = A.bl_offs[i]
                i += 1
                if (o | 1) in self._voted:
                    continue
                self._voted.add(o | 1)
                ta = A.bl_target(o)
                if self.funcs is not None and ta not in self.funcs:
                    continue
                tb = B.bl_target(o + d)
                if not (ROM_BASE <= tb < ROM_BASE + B.size):
                    continue
                self.fn_votes[ta][tb] += 1
        return new_rom

    def build(self, log=print):
        anchors = self.anchors()
        cands = []
        end, delta = -1, None
        for a, b in anchors:
            if a < end and b - a == delta:
                continue
            a0, b0, n = self.grow(a, b)
            cands.append((a0, b0, n))
            end, delta = a0 + n, b0 - a0
        trusted = sorted(c for c in cands if c[2] >= TRUST)
        tstarts = [c[0] for c in trusted]
        kept = dropped = 0
        for c in sorted(trusted, key=lambda c: -c[2]):
            self.add_segment(*c)
        for a0, b0, n in cands:
            if n >= TRUST:
                continue
            i = bisect.bisect_right(tstarts, a0)
            ok = False
            for j in (i - 1, i):
                if 0 <= j < len(trusted):
                    ta, tb, tn = trusted[j]
                    near = min(abs(ta - a0), abs(ta + tn - a0)) <= REACH
                    if near and abs((tb - ta) - (b0 - a0)) <= SLACK:
                        ok = True
            if ok and self.add_segment(a0, b0, n):
                kept += 1
            else:
                dropped += 1
        log("anchors: %d; grown: %d trusted, %d short kept, %d short dropped" % (
            len(anchors), len(trusted), kept, dropped))
        rnd = 0
        while True:
            rnd += 1
            added = 0
            for wa, wb in self.vote():
                oa, ob = (wa - ROM_BASE) & ~1, (wb - ROM_BASE) & ~1
                if self.seg_of(oa) is not None:
                    continue
                n = common_fwd(self.A.norm, oa, self.B.norm, ob) & ~1
                if n >= 16 and self.add_segment(oa, ob, n):
                    added += 1
            # Functions the callers agree on, whose bodies had no anchor.
            for ta, c in list(self.fn_votes.items()):
                oa = ta - ROM_BASE
                if self.seg_of(oa) is not None:
                    continue
                (tb, n1), = c.most_common(1)
                if n1 * 4 < sum(c.values()) * 3:
                    continue
                ob = tb - ROM_BASE
                n = common_fwd(self.A.norm, oa, self.B.norm, ob) & ~1
                if n >= 16 and self.add_segment(oa, ob, n):
                    added += 1
            log("round %d: %d segments added (%d, %d bytes)" % (
                rnd, added, len(self.segs), sum(s[2] for s in self.segs)))
            if not added:
                break
        self.drop_outvoted(log)
        n = self.align_gaps()
        log("gaps lined up: %d weak segments, %d halfwords differ in place" % (n, len(self.changes)))

    def strong_vote(self, addr):
        """The B address the BL pairs or the literal pools agree on, or None."""
        for votes in (self.fn_votes, self.ptr_votes):
            c = votes.get(addr)
            if c:
                (wb, n), = c.most_common(1)
                total = sum(c.values())
                if n >= 2 and n * 4 >= total * 3:
                    return wb, n, total
        return None

    def drop_outvoted(self, log):
        """A short segment that puts a function where its callers do not."""
        drop = []
        for ta in self.fn_votes:
            v = self.strong_vote(ta)
            if not v:
                continue
            s = self.seg_of(ta - ROM_BASE)
            if s is None or s[2] >= TRUST * 2:
                continue
            if ta - ROM_BASE - s[0] + s[1] != v[0] - ROM_BASE:
                drop.append(s)
        for s in set(drop):
            i = bisect.bisect_left(self.starts, s[0])
            if i < len(self.segs) and self.segs[i] == s:
                del self.segs[i]
                del self.starts[i]
        log("segments dropped, outvoted by callers: %d" % len(set(drop)))

    def align_gaps(self):
        """The stretch that changed between two neighbouring segments that are
        neighbours in B too: its halfwords lined up (in place when both sides
        are as long, by instructions without their immediates otherwise)."""
        A, B = self.A, self.B
        new = []
        for (pa, pb, pn), (na, nb, nn) in zip(self.segs, self.segs[1:]):
            a_lo, a_hi, b_lo, b_hi = pa + pn, na, pb + pn, nb
            ga, gb = a_hi - a_lo, b_hi - b_lo
            if ga <= 0 or gb <= 0 or ga > GAP_LIMIT or gb > GAP_LIMIT:
                continue
            if (a_lo | b_lo | ga | gb) & 1:
                continue
            ha = struct.unpack('<%dH' % (ga // 2), A.norm[a_lo:a_hi])
            hb = struct.unpack('<%dH' % (gb // 2), B.norm[b_lo:b_hi])
            if ga == gb:
                ops = [('equal', 0, len(ha), 0, len(hb))]
            else:
                fa = [fuzzy(h) for h in ha]
                fb = [fuzzy(h) for h in hb]
                ops = difflib.SequenceMatcher(None, fa, fb, autojunk=False).get_opcodes()
            for tag, i1, i2, j1, j2 in ops:
                if tag != 'equal' or (ga != gb and i2 - i1 < 4):
                    continue
                run = 0
                for k in range(i2 - i1 + 1):
                    if k < i2 - i1 and ha[i1 + k] == hb[j1 + k]:
                        run += 1
                        continue
                    if run:
                        new.append((a_lo + (i1 + k - run) * 2, b_lo + (j1 + k - run) * 2, run * 2))
                        run = 0
                    if k < i2 - i1:
                        self.changes.append((a_lo + (i1 + k) * 2, b_lo + (j1 + k) * 2))
        added = 0
        for a0, b0, n in new:
            if self.add_segment(a0, b0, n, minimum=2, weak=True):
                added += 1
        self.changed_at = dict(self.changes)
        return added

    # -- queries ----------------------------------------------------------
    def finish(self):
        self.best = {}
        self.disputed = {}
        for votes in (self.tab_votes, self.ptr_votes, self.fn_votes):
            for wa, c in votes.items():
                (wb, n), = c.most_common(1)
                total = sum(c.values())
                self.best[wa] = (wb, n, total)
                if n * 4 < total * 3:
                    self.disputed[wa] = dict(c)
        self.by_place = {}
        for wa, c in self.tab_weak.items():
            (wb, n), = c.most_common(1)
            self.by_place[wa] = (wb, n, sum(c.values()))
        self.ram_keys = sorted(k for k in self.best if (k >> 24) in (2, 3))

    def load_overrides(self, path):
        """Lines `<A address> <B address> <kind>  # why`: corrections by hand.
        (`ctl ...` lines are structure offsets, make_ctl_table.py's.)"""
        for line in open(path):
            body, _, why = line.partition('#')
            p = body.split()
            if len(p) >= 3 and p[0] != 'ctl':
                self.overrides[int(p[0], 16)] = (int(p[1], 16), p[2], why.strip())

    def lookup(self, addr):
        """(kind, mapped address or None, note)."""
        o = self.overrides.get(addr)
        if o is not None:
            return (o[1], o[0], 'by hand: ' + o[2])
        t = addr >> 24
        if t == 8:
            off = addr - ROM_BASE
            even = off & ~1
            sv = self.strong_vote(addr & ~1) or self.strong_vote(addr | 1)
            seg = self.seg_of(even)
            if sv and (seg is None or seg[0] in self.weak or seg[2] < TRUST * 2):
                return ('exact', (sv[0] & ~1) | (off & 1), 'voted %d/%d' % (sv[1], sv[2]))
            if seg is not None:
                m = ROM_BASE + even - seg[0] + seg[1] + (off & 1)
                kind = 'aligned' if seg[0] in self.weak else 'exact'
                if sv and (sv[0] & ~1) != (m & ~1):
                    return (kind, m, 'DISPUTED: callers say %08X (%d/%d)' % (sv[0], sv[1], sv[2]))
                return (kind, m, 'segment')
            c = self.changed_at.get(even)
            if c is not None:
                return ('aligned', ROM_BASE + c + (off & 1), 'the instruction there differs')
            v = self.best.get(addr) or self.best.get(addr & ~1) or self.best.get(addr | 1)
            if v:
                return ('exact', (v[0] & ~1) | (addr & 1), 'voted %d/%d' % (v[1], v[2]))
            v = self.by_place.get(addr) or self.by_place.get(addr & ~1) or self.by_place.get(addr | 1)
            if v:
                return ('table', (v[0] & ~1) | (addr & 1),
                        'by its place in a pointer table %d/%d; the contents differ' % (v[1], v[2]))
            i = bisect.bisect_right(self.starts, off) - 1
            if 0 <= i < len(self.segs) - 1:
                pa, pb, pn = self.segs[i]
                na, nb, nn = self.segs[i + 1]
                if pb - pa == nb - na:
                    return ('derived', addr + (pb - pa),
                            'gap of %d bytes between segments that moved alike' % (na - pa - pn))
                return ('none', None, 'in a changed stretch %08X..%08X; B has %08X..%08X there' % (
                    ROM_BASE + pa + pn, ROM_BASE + na, ROM_BASE + pb + pn, ROM_BASE + nb))
            return ('none', None, '')
        if t in (2, 3):
            v = self.best.get(addr)
            if v:
                return ('exact', v[0], 'voted %d/%d' % (v[1], v[2]))
            i = bisect.bisect_right(self.ram_keys, addr)
            lo = self.ram_keys[i - 1] if i > 0 else None
            hi = self.ram_keys[i] if i < len(self.ram_keys) else None
            dlo = self.best[lo][0] - lo if lo is not None and (lo >> 24) == t else None
            dhi = self.best[hi][0] - hi if hi is not None and (hi >> 24) == t else None
            if dlo is not None and dlo == dhi:
                return ('derived', addr + dlo, 'between %08X and %08X, both %+X' % (lo, hi, dlo))
            v = self.by_place.get(addr)
            if v:
                return ('table', v[0], 'by its place in a pointer table %d/%d' % (v[1], v[2]))
            if dlo is not None:
                return ('near', addr + dlo, '%08X+0x%X (%+X); next %s' % (
                    lo, addr - lo, dlo, 'none' if dhi is None else '%08X %+X' % (hi, dhi)))
            return ('none', None, '')
        return ('exact', addr, 'not a game address')


def changes_report(m, f):
    """What differs in place inside code that otherwise lines up: the
    constants of the two builds (structure offsets and sizes above all)."""
    A, B = m.A, m.B
    pool = collections.Counter()
    imm = collections.Counter()
    seen = set()
    where = {}
    for oa, ob in m.changes:
        wa_o, wb_o = oa & ~3, ob & ~3
        if wa_o in A.lit and wb_o in B.lit:
            if wa_o in seen:
                continue
            seen.add(wa_o)
            k = (A.word(wa_o), B.word(wb_o))
            pool[k] += 1
            where.setdefault(k, ROM_BASE + wa_o)
            continue
        ha, hb = A.half(oa), B.half(ob)
        da, db = describe(ha), describe(hb)
        if da and db and da[0] == db[0] and fuzzy(ha) == fuzzy(hb):
            k = (da[0], da[1], db[1])
            imm[k] += 1
            where.setdefault(k, ROM_BASE + oa)
    f.write("# Literal-pool constants that differ (A value, B value, times, first at)\n")
    for (a, b), n in sorted(pool.items(), key=lambda x: (-x[1], x[0])):
        f.write("pool %08X %08X %d %08X\n" % (a, b, n, where[(a, b)]))
    f.write("# Instruction immediates that differ (what, A, B, times, first at)\n")
    for (w, a, b), n in sorted(imm.items(), key=lambda x: (-x[1], x[0])):
        f.write("imm  %-14s 0x%X 0x%X %d %08X\n" % (w, a, b, n, where[(w, a, b)]))
    return pool, imm


def read_addresses(path):
    out = []
    for line in open(path):
        m = re.match(r'\s*(0x[0-9A-Fa-f]+)', line)
        if m:
            out.append(int(m.group(1), 16))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a')
    ap.add_argument('b')
    ap.add_argument('--funcs')
    ap.add_argument('--out')
    ap.add_argument('--report')
    ap.add_argument('--query', action='append', default=[])
    ap.add_argument('--verbose', action='store_true')
    ap.add_argument('--overrides')
    args = ap.parse_args()

    A, B = Rom(args.a), Rom(args.b)
    funcs = None
    if args.funcs:
        funcs = set(a & ~1 for a in read_addresses(args.funcs))
    m = Map(A, B, funcs)
    if args.overrides:
        m.load_overrides(args.overrides)
    m.build()
    m.finish()

    used = len(A.raw.rstrip(b'\xff').rstrip(b'\x00'))
    strong = sum(s[2] for s in m.segs if s[0] not in m.weak)
    weak = sum(s[2] for s in m.segs if s[0] in m.weak)
    print("ROM bytes mapped: %d strong + %d lined up, of %d used (%.1f%%)" % (
        strong, weak, used, 100.0 * (strong + weak) / used))
    ram = [k for k in m.best if (k >> 24) in (2, 3)]
    print("RAM addresses voted: %d (%d disputed)" % (len(ram), sum(1 for k in ram if k in m.disputed)))
    if funcs:
        romf = [f for f in funcs if (f >> 24) == 8]
        kinds = collections.Counter(m.lookup(f)[0] for f in romf)
        print("A's functions:", dict(kinds))
        ok = bad = 0
        for ta, c in m.fn_votes.items():
            kind, b, note = m.lookup(ta)
            if b is None:
                continue
            for tb, n in c.items():
                if tb == b:
                    ok += n
                else:
                    bad += n
        print("BL pairs agreeing with the map: %d, disagreeing: %d" % (ok, bad))

    for q in args.query:
        addrs = sorted(set(read_addresses(q)))
        kinds = collections.Counter()
        rows = []
        for a in addrs:
            kind, b, note = m.lookup(a)
            kinds[kind] += 1
            rows.append((a, kind, b, note))
        print("%s: %d addresses: %s" % (q.rsplit('/', 1)[-1], len(addrs), dict(kinds)))
        if args.verbose:
            for a, kind, b, note in rows:
                if kind not in ('exact', 'checked') or 'DISPUTED' in note:
                    print("   %08X  %-7s %s  %s" % (a, kind, '%08X' % b if b else '--------', note))

    if args.report:
        with open(args.report, 'w') as f:
            pool, imm = changes_report(m, f)
        print("constants that differ: %d pool values (%d places), %d immediates (%d places)" % (
            len(pool), sum(pool.values()), len(imm), sum(imm.values())))

    if args.out:
        with open(args.out, 'w') as f:
            f.write("# region_map.py %s -> %s\n" % (args.a, args.b))
            f.write("# seg <A offset> <B offset> <bytes> <s strong | w lined up>\n")
            for a0, b0, n in m.segs:
                f.write("seg %06X %06X %X %s\n" % (a0, b0, n, 'w' if a0 in m.weak else 's'))
            f.write("# ptr <A address> <B address> <votes for it> <votes in all>\n")
            for k in sorted(m.best):
                wb, n, total = m.best[k]
                f.write("ptr %08X %08X %d %d\n" % (k, wb, n, total))


if __name__ == '__main__':
    main()
