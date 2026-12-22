"""Random programs run three ways - the independent interpreter (oracle/), our interpreter, our converted code -
must leave the same registers and memory.   python tests/test_cpu.py BUILD_DIR"""
import os, random, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..', 'converter'), os.path.join(HERE, 'oracle')]
import isa, emit, analyze, native
from saturnrecomp import sh2emu

BASE, RAM, RAMSZ = 0x06010000, 0x06080000, 0x2000
rnd = random.Random(3)
MEM = [o for o in isa.OPS if o.kind not in ('b', 'sr') and ('ld' in o.c or 'st8' in o.c or 'st16' in o.c or 'st32' in o.c or 'mac' in o.name)
       and o.name not in ('lds.l @rn+,pr', 'ldc.l @rn+,gbr', 'ldc.l @rn+,vbr')]      # these come in pairs, below
PAIRS = [('sts.l pr,@-rn', 'lds.l @rn+,pr'), ('stc.l gbr,@-rn', 'ldc.l @rn+,gbr'), ('stc.l vbr,@-rn', 'ldc.l @rn+,vbr'),
         ('sts pr,rn', 'lds rn,pr'), ('stc gbr,rn', 'ldc rn,gbr'), ('stc vbr,rn', 'ldc rn,vbr')]
REG = [o for o in isa.OPS if o.kind not in ('b', 'sr', 'pc2', 'pc4') and o not in MEM and 'gbr' not in o.name and 'vbr' not in o.name and 'pr' not in o.name.split()[-1].split(',')]


def enc(o, n, m, x):
    w = ''
    k = {'n': 4, 'm': 4}
    bits = {'n': format(n, '04b'), 'm': format(m, '04b')}
    cnt = o.pat.count('d') + o.pat.count('i')
    bits['d'] = bits['i'] = format(x & (1 << cnt) - 1, '0%db' % cnt) if cnt else ''
    pos = dict.fromkeys('nmdi', 0)
    for ch in o.pat:
        if ch in '01':
            w += ch
        else:
            w += bits[ch][pos[ch]]
            pos[ch] += 1
    return int(w, 2)


def find(name):
    return next(o for o in isa.OPS if o.name == name)


MOVI, BT, BF, BTS, BFS, BRA, RTS, DT, BSR = map(find, ('mov #i,rn', 'bt', 'bf', 'bt/s', 'bf/s', 'bra', 'rts', 'dt', 'bsr'))


def plain():
    """One harmless instruction (two words when r0 must be set first). r0-r7 hold values, r8-r13 pointers."""
    if rnd.random() < .06:
        a, b = rnd.choice(PAIRS)
        r = rnd.randrange(8, 14) if '@' in a else rnd.randrange(7)
        return [enc(find(a), r, 0, 0), enc(find(b), r, 0, 0)]
    if rnd.random() < .6:
        o = rnd.choice(REG)
        return [enc(o, rnd.randrange(8), rnd.randrange(14), rnd.randrange(256))]
    o = rnd.choice([x for x in MEM if not x.kind.startswith('pc')])
    n, m = rnd.randrange(8, 14), rnd.randrange(8, 14)
    c = o.c
    if o.pat[4] == 'n' and 'm' in o.pat and 'mac' not in o.name:
        if 'RN = ' in c and 'a = RN' not in c and 'st' not in c:
            n = rnd.randrange(8)
        elif 'st' in c:
            m = rnd.randrange(14)
    pre = [enc(MOVI, 0, 0, rnd.randrange(16) * 4)] if 'R0' in c and not c.startswith('R0') else []
    return pre + [enc(o, n, m, rnd.randrange(16) * (4 if 'gbr' in o.name and 'i' not in o.pat else 1))]


def single():
    while True:
        x = plain()
        if len(x) == 1:
            return x[0]


def body(at, earlier):
    """Blocks with forward branches, loops, calls to earlier functions, constants, computed jumps, rte."""
    w, pool = [], []                     # pool: (index of the load, value or ('at', index))
    def load(reg, v):                    # mov.l @(d,pc),reg from the pool behind the function
        pool.append((len(w), reg, v))
        w.append(0)
    w.append(enc(find('sts.l pr,@-rn'), 15, 0, 0))
    for _ in range(rnd.randrange(3, 9)):
        for _ in range(rnd.randrange(1, 7)):
            w += plain()
        k = rnd.random()
        over = [x for _ in range(rnd.randrange(1, 5)) for x in plain()]
        if k < .35:                      # forward, over a few instructions
            o = rnd.choice((BT, BF, BTS, BFS, BRA))
            if o in (BT, BF):
                w += [enc(o, 0, 0, len(over) - 1)] + over
            else:
                w += [enc(o, 0, 0, len(over)), single()] + over
        elif k < .5:                     # a loop on r7 (nothing inside touches it)
            inner = []
            while len(inner) < 4:
                x = plain()
                if all(isa.TABLE[y].pat[4] != 'n' or y >> 8 & 15 != 7 for y in x):
                    inner += x
            w += [enc(MOVI, 7, 0, rnd.randrange(1, 9))] + inner + [enc(DT, 7, 0, 0)]
            w += [enc(BF, 0, 0, -(len(inner) + 1) - 2)]
        elif k < .6:                     # constants
            load(rnd.randrange(8), rnd.getrandbits(32))
        elif k < .7 and earlier:         # calls
            t = rnd.choice(earlier[-6:])
            how = rnd.randrange(3)
            if how == 0:
                w += [enc(BSR, 0, 0, (t - (at + 2 * len(w)) - 4) // 2), single()]
            elif how == 1:
                load(6, t)
                w += [enc(find('jsr'), 6, 0, 0), single()]
            else:
                load(6, (t - (at + 2 * len(w) + 2) - 4) & 0xFFFFFFFF)
                w += [enc(find('bsrf'), 6, 0, 0), single()]
        elif k < .8:                     # jmp / braf to a known place
            if rnd.random() < .5:
                load(6, ('at', len(w) + 3 + len(over)))
                w += [enc(find('jmp'), 6, 0, 0), single()] + over
            else:
                w += [enc(MOVI, 6, 0, 2 * len(over)), enc(find('braf'), 6, 0, 0), single()] + over
        elif k < .88:                    # rte to the next block, and the status register through a register
            w += [enc(find('stc.l sr,@-rn'), 15, 0, 0)]
            load(6, ('at', len(w) + 4 + len(over)))
            w += [enc(find('mov.l rm,@-rn'), 15, 6, 0), enc(find('rte'), 0, 0, 0), single()] + over
        elif k < .94:
            w += [enc(find('stc sr,rn'), 6, 0, 0), enc(find('ldc rn,sr'), 6, 0, 0)]
            w += [enc(find('stc.l sr,@-rn'), 15, 0, 0), enc(find('ldc.l @rn+,sr'), 15, 0, 0)]
        else:                            # mova and a word constant from the pool
            pool.append((len(w), 'a', rnd.getrandbits(32))); w.append(0)
            pool.append((len(w), 'w%d' % rnd.randrange(8), rnd.getrandbits(32))); w.append(0)
    w += [enc(find('lds.l @rn+,pr'), 15, 0, 0), enc(RTS, 0, 0, 0), single()]
    if (at + 2 * len(w)) & 3:
        w.append(9)
    for i, reg, v in pool:
        if isinstance(v, tuple):
            v = at + 2 * v[1]
        pc, x = at + 2 * i, at + 2 * len(w)
        if reg == 'a':
            w[i] = enc(find('mova'), 0, 0, (x - (pc & ~3) - 4) // 4)
        elif isinstance(reg, str):
            w[i] = enc(find('mov.w @(d,pc),rn'), int(reg[1:]), 0, (x - pc - 4) // 2)
        else:
            w[i] = enc(find('mov.l @(d,pc),rn'), reg, 0, (x - (pc & ~3) - 4) // 4)
        assert x - pc < 510, 'function too long for its pool'
        w += [v >> 16, v & 0xFFFF]
    return w


def main(out):
    os.makedirs(out, exist_ok=True)
    words, starts = [], []
    for _ in range(400):
        starts.append(BASE + 2 * len(words))
        while True:
            try:
                f = body(starts[-1], starts[:-1])
                break
            except AssertionError:
                pass
        words += f
    data = b''.join(struct.pack('>H', x) for x in words)
    p = analyze.Program('TEST', data, BASE, starts)
    missing = [s for s in starts if s not in p.code]
    parts, table, ne, nf = emit.module(p, [])
    for i, t in enumerate(parts):
        open(os.path.join(out, 'test_%d.cpp' % i), 'w').write(t)
    open(os.path.join(out, 'test_tab.cpp'), 'w').write(
        table + 'static const SH2Module* const list[] = {&mod_TEST};\nconst SH2Module* const* g_sh2_modules = list;\nint g_sh2_nmodules = 1;\n')
    open(os.path.join(out, 'test.sf3'), 'wb').write(native.pack({'scenario': 3, 'product': '', 'version': '', 'title': '', 'id': 'test'}, [native.module(p, [])[:2]]))
    cases = []
    skipped = 0
    used = set()
    for s in starts:
        for _ in range(12):
            mem = sh2emu.Memory()
            mem.add(BASE, len(data), data)
            ram0 = bytes(rnd.randrange(256) for _ in range(RAMSZ))
            ram = mem.add(RAM, RAMSZ, ram0)
            cpu = sh2emu.CPU(mem)
            regs = [rnd.choice((rnd.getrandbits(32), rnd.randrange(256), 0, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF)) for _ in range(8)]
            regs += [RAM + 0x800 + 4 * rnd.randrange(0x400) for _ in range(6)] + [0x1234, RAM + 0x1FF0]
            st = [rnd.randrange(2) for _ in range(4)] + [rnd.getrandbits(32), rnd.getrandbits(32), RAM + 0x1000]
            cpu.r = list(regs)
            cpu.t, cpu.s, cpu.q, cpu.m, cpu.mach, cpu.macl, cpu.gbr = st
            cpu.imask = 0
            try:
                cpu.call(s, max_steps=100000)
            except sh2emu.MemoryError_:
                skipped += 1
                continue
            for a in cpu._decoded:
                used.add(isa.TABLE[mem.read(a, 2)].name)
            end = cpu.r + [cpu.t, cpu.s, cpu.q, cpu.m, cpu.mach, cpu.macl, cpu.gbr]
            cases.append(struct.pack('<I16I7I', s, *regs, *st) + ram0 + struct.pack('<23I', *[x & 0xFFFFFFFF for x in end]) + bytes(ram))
    with open(os.path.join(out, 'cases.bin'), 'wb') as f:
        f.write(struct.pack('<III', len(data), len(cases), RAMSZ) + data + b''.join(cases))
    print('test program: %d functions, %d instructions, %d not found; %d cases (%d left the test memory); %d of %d plain instructions covered' % (
        len(starts), len(words), len(missing), len(cases), skipped, len(used), len(isa.OPS)))
    print('not covered:', sorted({o.name for o in isa.OPS} - used))


main(sys.argv[1])
