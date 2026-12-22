"""Disassembles part of a file:  python converter/dis.py DISC.cue FILE.BIN BASE START END"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from image import Disc
from isa import TABLE, fields
d = Disc(sys.argv[1]).read('/' + sys.argv[2]); base, a, end = (int(x, 16) for x in sys.argv[3:6])
while a < end:
    w = d[a - base] << 8 | d[a - base + 1]; o = TABLE[w]
    if o:
        n, m, x, i, ea = fields(o, w, a); s = o.name.replace('rn', 'r%d' % n).replace('rm', 'r%d' % m).replace('#i', '#%d' % i).replace('(d', '(%d' % x)
        if o.name in ('jsr', 'jmp', 'braf', 'bsrf', 'dt', 'shll', 'shlr'): s += ' r%d' % n
        if ea is not None:
            s += ' -> %08X' % ea
            if o.kind == 'pc4' and base <= ea < base + len(d) - 3: s += ' = %08X' % int.from_bytes(d[ea - base:ea - base + 4], 'big')
            if o.kind == 'pc2' and base <= ea < base + len(d): s += ' = %04X' % int.from_bytes(d[ea - base:ea - base + 2], 'big')
    else: s = '.word'
    print('%08X %04X %s' % (a, w, s)); a += 2
