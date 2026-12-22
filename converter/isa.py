"""SH-2 instruction table: the single source for the converter's C++ and for the fallback interpreter.

Each row is (pattern, mnemonic, kind, C++ statement).  Pattern letters: n, m = registers, d = displacement,
i = immediate.  In the statement  RN RM R0 SP  are registers and  D I  the displacement / immediate already
scaled and sign-extended;  EA  is the address of a PC-relative operand.
kind: ''  plain | 'b' branch (handled by the emitter) | 'sr' changes the interrupt mask
"""

ROWS = [
 # 0xxx
 ('0000nnnn00000010', 'stc sr,rn', '', 'RN = sh2_get_sr(c);'),
 ('0000nnnn00010010', 'stc gbr,rn', '', 'RN = c.gbr;'),
 ('0000nnnn00100010', 'stc vbr,rn', '', 'RN = c.vbr;'),
 ('0000nnnn00000011', 'bsrf', 'b', ''),
 ('0000nnnn00100011', 'braf', 'b', ''),
 ('0000nnnnmmmm0100', 'mov.b rm,@(r0,rn)', '', 'st8(RN + R0, RM);'),
 ('0000nnnnmmmm0101', 'mov.w rm,@(r0,rn)', '', 'st16(RN + R0, RM);'),
 ('0000nnnnmmmm0110', 'mov.l rm,@(r0,rn)', '', 'st32(RN + R0, RM);'),
 ('0000nnnnmmmm0111', 'mul.l', '', 'c.macl = RN * RM;'),
 ('0000000000001000', 'clrt', '', 'c.t = 0;'),
 ('0000000000011000', 'sett', '', 'c.t = 1;'),
 ('0000000000101000', 'clrmac', '', 'c.mach = c.macl = 0;'),
 ('0000000000001001', 'nop', '', ''),
 ('0000000000011001', 'div0u', '', 'c.m = c.q = c.t = 0;'),
 ('0000nnnn00101001', 'movt', '', 'RN = c.t;'),
 ('0000nnnn00001010', 'sts mach,rn', '', 'RN = c.mach;'),
 ('0000nnnn00011010', 'sts macl,rn', '', 'RN = c.macl;'),
 ('0000nnnn00101010', 'sts pr,rn', '', 'RN = c.pr;'),
 ('0000000000001011', 'rts', 'b', ''),
 ('0000000000011011', 'sleep', 'b', ''),
 ('0000000000101011', 'rte', 'b', ''),
 ('0000nnnnmmmm1100', 'mov.b @(r0,rm),rn', '', 'RN = sx8(ld8(RM + R0));'),
 ('0000nnnnmmmm1101', 'mov.w @(r0,rm),rn', '', 'RN = sx16(ld16(RM + R0));'),
 ('0000nnnnmmmm1110', 'mov.l @(r0,rm),rn', '', 'RN = ld32(RM + R0);'),
 ('0000nnnnmmmm1111', 'mac.l', '', 'sh2_mac_l(c, NN, MM);'),
 # 1xxx
 ('0001nnnnmmmmdddd', 'mov.l rm,@(d,rn)', '4', 'st32(RN + D, RM);'),
 # 2xxx
 ('0010nnnnmmmm0000', 'mov.b rm,@rn', '', 'st8(RN, RM);'),
 ('0010nnnnmmmm0001', 'mov.w rm,@rn', '', 'st16(RN, RM);'),
 ('0010nnnnmmmm0010', 'mov.l rm,@rn', '', 'st32(RN, RM);'),
 ('0010nnnnmmmm0100', 'mov.b rm,@-rn', '', '{ uint32_t v = RM, a = RN - 1; st8(a, v); RN = a; }'),
 ('0010nnnnmmmm0101', 'mov.w rm,@-rn', '', '{ uint32_t v = RM, a = RN - 2; st16(a, v); RN = a; }'),
 ('0010nnnnmmmm0110', 'mov.l rm,@-rn', '', '{ uint32_t v = RM, a = RN - 4; st32(a, v); RN = a; }'),
 ('0010nnnnmmmm0111', 'div0s', '', 'c.q = RN >> 31; c.m = RM >> 31; c.t = c.q ^ c.m;'),
 ('0010nnnnmmmm1000', 'tst rm,rn', '', 'c.t = (RN & RM) == 0;'),
 ('0010nnnnmmmm1001', 'and rm,rn', '', 'RN &= RM;'),
 ('0010nnnnmmmm1010', 'xor rm,rn', '', 'RN ^= RM;'),
 ('0010nnnnmmmm1011', 'or rm,rn', '', 'RN |= RM;'),
 ('0010nnnnmmmm1100', 'cmp/str', '', '{ uint32_t x = RN ^ RM; c.t = !(x & 0xFFu) || !(x & 0xFF00u) || !(x & 0xFF0000u) || !(x & 0xFF000000u); }'),
 ('0010nnnnmmmm1101', 'xtrct', '', 'RN = RM << 16 | RN >> 16;'),
 ('0010nnnnmmmm1110', 'mulu.w', '', 'c.macl = (RN & 0xFFFFu) * (RM & 0xFFFFu);'),
 ('0010nnnnmmmm1111', 'muls.w', '', 'c.macl = (uint32_t)((int32_t)(int16_t)RN * (int32_t)(int16_t)RM);'),
 # 3xxx
 ('0011nnnnmmmm0000', 'cmp/eq rm,rn', '', 'c.t = RN == RM;'),
 ('0011nnnnmmmm0010', 'cmp/hs', '', 'c.t = RN >= RM;'),
 ('0011nnnnmmmm0011', 'cmp/ge', '', 'c.t = (int32_t)RN >= (int32_t)RM;'),
 ('0011nnnnmmmm0100', 'div1', '', 'sh2_div1(c, NN, MM);'),
 ('0011nnnnmmmm0101', 'dmulu.l', '', '{ uint64_t p = (uint64_t)RN * RM; c.mach = (uint32_t)(p >> 32); c.macl = (uint32_t)p; }'),
 ('0011nnnnmmmm0110', 'cmp/hi', '', 'c.t = RN > RM;'),
 ('0011nnnnmmmm0111', 'cmp/gt', '', 'c.t = (int32_t)RN > (int32_t)RM;'),
 ('0011nnnnmmmm1000', 'sub', '', 'RN -= RM;'),
 ('0011nnnnmmmm1010', 'subc', '', '{ uint64_t v = (uint64_t)RN - RM - c.t; RN = (uint32_t)v; c.t = (uint32_t)(v >> 32) & 1; }'),
 ('0011nnnnmmmm1011', 'subv', '', '{ int64_t v = (int64_t)(int32_t)RN - (int32_t)RM; RN = (uint32_t)v; c.t = v != (int32_t)v; }'),
 ('0011nnnnmmmm1100', 'add rm,rn', '', 'RN += RM;'),
 ('0011nnnnmmmm1101', 'dmuls.l', '', '{ int64_t p = (int64_t)(int32_t)RN * (int32_t)RM; c.mach = (uint32_t)((uint64_t)p >> 32); c.macl = (uint32_t)p; }'),
 ('0011nnnnmmmm1110', 'addc', '', '{ uint64_t v = (uint64_t)RN + RM + c.t; RN = (uint32_t)v; c.t = (uint32_t)(v >> 32) & 1; }'),
 ('0011nnnnmmmm1111', 'addv', '', '{ int64_t v = (int64_t)(int32_t)RN + (int32_t)RM; RN = (uint32_t)v; c.t = v != (int32_t)v; }'),
 # 4xxx
 ('0100nnnn00000000', 'shll', '', 'c.t = RN >> 31; RN <<= 1;'),
 ('0100nnnn00000001', 'shlr', '', 'c.t = RN & 1; RN >>= 1;'),
 ('0100nnnn00000010', 'sts.l mach,@-rn', '', '{ uint32_t a = RN - 4; st32(a, c.mach); RN = a; }'),
 ('0100nnnn00000011', 'stc.l sr,@-rn', '', '{ uint32_t a = RN - 4; st32(a, sh2_get_sr(c)); RN = a; }'),
 ('0100nnnn00000100', 'rotl', '', 'c.t = RN >> 31; RN = RN << 1 | c.t;'),
 ('0100nnnn00000101', 'rotr', '', 'c.t = RN & 1; RN = RN >> 1 | c.t << 31;'),
 ('0100nnnn00000110', 'lds.l @rn+,mach', '', '{ uint32_t a = RN; RN = a + 4; c.mach = ld32(a); }'),
 ('0100nnnn00000111', 'ldc.l @rn+,sr', 'sr', '{ uint32_t a = RN; RN = a + 4; sh2_set_sr(c, ld32(a)); }'),
 ('0100nnnn00001000', 'shll2', '', 'RN <<= 2;'),
 ('0100nnnn00001001', 'shlr2', '', 'RN >>= 2;'),
 ('0100nnnn00001010', 'lds rn,mach', '', 'c.mach = RN;'),
 ('0100nnnn00001011', 'jsr', 'b', ''),
 ('0100nnnn00001110', 'ldc rn,sr', 'sr', 'sh2_set_sr(c, RN);'),
 ('0100nnnn00010000', 'dt', '', 'RN -= 1; c.t = RN == 0;'),
 ('0100nnnn00010001', 'cmp/pz', '', 'c.t = (int32_t)RN >= 0;'),
 ('0100nnnn00010010', 'sts.l macl,@-rn', '', '{ uint32_t a = RN - 4; st32(a, c.macl); RN = a; }'),
 ('0100nnnn00010011', 'stc.l gbr,@-rn', '', '{ uint32_t a = RN - 4; st32(a, c.gbr); RN = a; }'),
 ('0100nnnn00010101', 'cmp/pl', '', 'c.t = (int32_t)RN > 0;'),
 ('0100nnnn00010110', 'lds.l @rn+,macl', '', '{ uint32_t a = RN; RN = a + 4; c.macl = ld32(a); }'),
 ('0100nnnn00010111', 'ldc.l @rn+,gbr', '', '{ uint32_t a = RN; RN = a + 4; c.gbr = ld32(a); }'),
 ('0100nnnn00011000', 'shll8', '', 'RN <<= 8;'),
 ('0100nnnn00011001', 'shlr8', '', 'RN >>= 8;'),
 ('0100nnnn00011010', 'lds rn,macl', '', 'c.macl = RN;'),
 ('0100nnnn00011011', 'tas.b', '', '{ uint32_t a = RN, v = ld8(a); c.t = v == 0; st8(a, v | 0x80u); }'),
 ('0100nnnn00011110', 'ldc rn,gbr', '', 'c.gbr = RN;'),
 ('0100nnnn00100000', 'shal', '', 'c.t = RN >> 31; RN <<= 1;'),
 ('0100nnnn00100001', 'shar', '', 'c.t = RN & 1; RN = (uint32_t)((int32_t)RN >> 1);'),
 ('0100nnnn00100010', 'sts.l pr,@-rn', '', '{ uint32_t a = RN - 4; st32(a, c.pr); RN = a; }'),
 ('0100nnnn00100011', 'stc.l vbr,@-rn', '', '{ uint32_t a = RN - 4; st32(a, c.vbr); RN = a; }'),
 ('0100nnnn00100100', 'rotcl', '', '{ uint32_t t = RN >> 31; RN = RN << 1 | c.t; c.t = t; }'),
 ('0100nnnn00100101', 'rotcr', '', '{ uint32_t t = RN & 1; RN = RN >> 1 | c.t << 31; c.t = t; }'),
 ('0100nnnn00100110', 'lds.l @rn+,pr', '', '{ uint32_t a = RN; RN = a + 4; c.pr = ld32(a); }'),
 ('0100nnnn00100111', 'ldc.l @rn+,vbr', '', '{ uint32_t a = RN; RN = a + 4; c.vbr = ld32(a); }'),
 ('0100nnnn00101000', 'shll16', '', 'RN <<= 16;'),
 ('0100nnnn00101001', 'shlr16', '', 'RN >>= 16;'),
 ('0100nnnn00101010', 'lds rn,pr', '', 'c.pr = RN;'),
 ('0100nnnn00101011', 'jmp', 'b', ''),
 ('0100nnnn00101110', 'ldc rn,vbr', '', 'c.vbr = RN;'),
 ('0100nnnnmmmm1111', 'mac.w', '', 'sh2_mac_w(c, NN, MM);'),
 # 5xxx - 7xxx
 ('0101nnnnmmmmdddd', 'mov.l @(d,rm),rn', '4', 'RN = ld32(RM + D);'),
 ('0110nnnnmmmm0000', 'mov.b @rm,rn', '', 'RN = sx8(ld8(RM));'),
 ('0110nnnnmmmm0001', 'mov.w @rm,rn', '', 'RN = sx16(ld16(RM));'),
 ('0110nnnnmmmm0010', 'mov.l @rm,rn', '', 'RN = ld32(RM);'),
 ('0110nnnnmmmm0011', 'mov rm,rn', '', 'RN = RM;'),
 ('0110nnnnmmmm0100', 'mov.b @rm+,rn', '', '{ uint32_t v = sx8(ld8(RM)); RM += 1; RN = v; }'),
 ('0110nnnnmmmm0101', 'mov.w @rm+,rn', '', '{ uint32_t v = sx16(ld16(RM)); RM += 2; RN = v; }'),
 ('0110nnnnmmmm0110', 'mov.l @rm+,rn', '', '{ uint32_t v = ld32(RM); RM += 4; RN = v; }'),
 ('0110nnnnmmmm0111', 'not', '', 'RN = ~RM;'),
 ('0110nnnnmmmm1000', 'swap.b', '', '{ uint32_t v = RM; RN = (v & 0xFFFF0000u) | (v & 0xFFu) << 8 | (v >> 8 & 0xFFu); }'),
 ('0110nnnnmmmm1001', 'swap.w', '', '{ uint32_t v = RM; RN = v << 16 | v >> 16; }'),
 ('0110nnnnmmmm1010', 'negc', '', '{ uint64_t v = (uint64_t)0 - RM - c.t; RN = (uint32_t)v; c.t = (uint32_t)(v >> 32) & 1; }'),
 ('0110nnnnmmmm1011', 'neg', '', 'RN = 0u - RM;'),
 ('0110nnnnmmmm1100', 'extu.b', '', 'RN = RM & 0xFFu;'),
 ('0110nnnnmmmm1101', 'extu.w', '', 'RN = RM & 0xFFFFu;'),
 ('0110nnnnmmmm1110', 'exts.b', '', 'RN = sx8(RM);'),
 ('0110nnnnmmmm1111', 'exts.w', '', 'RN = sx16(RM);'),
 ('0111nnnniiiiiiii', 'add #i,rn', '', 'RN += (uint32_t)I;'),
 # 8xxx
 ('10000000mmmmdddd', 'mov.b r0,@(d,rm)', '1', 'st8(RM + D, R0);'),
 ('10000001mmmmdddd', 'mov.w r0,@(d,rm)', '2', 'st16(RM + D, R0);'),
 ('10000100mmmmdddd', 'mov.b @(d,rm),r0', '1', 'R0 = sx8(ld8(RM + D));'),
 ('10000101mmmmdddd', 'mov.w @(d,rm),r0', '2', 'R0 = sx16(ld16(RM + D));'),
 ('10001000iiiiiiii', 'cmp/eq #i,r0', '', 'c.t = R0 == (uint32_t)I;'),
 ('10001001dddddddd', 'bt', 'b', ''),
 ('10001011dddddddd', 'bf', 'b', ''),
 ('10001101dddddddd', 'bt/s', 'b', ''),
 ('10001111dddddddd', 'bf/s', 'b', ''),
 # 9xxx - Bxxx
 ('1001nnnndddddddd', 'mov.w @(d,pc),rn', 'pc2', 'RN = sx16(ld16(EA));'),
 ('1010dddddddddddd', 'bra', 'b', ''),
 ('1011dddddddddddd', 'bsr', 'b', ''),
 # Cxxx
 ('11000000dddddddd', 'mov.b r0,@(d,gbr)', '1', 'st8(c.gbr + D, R0);'),
 ('11000001dddddddd', 'mov.w r0,@(d,gbr)', '2', 'st16(c.gbr + D, R0);'),
 ('11000010dddddddd', 'mov.l r0,@(d,gbr)', '4', 'st32(c.gbr + D, R0);'),
 ('11000011iiiiiiii', 'trapa', 'b', ''),
 ('11000100dddddddd', 'mov.b @(d,gbr),r0', '1', 'R0 = sx8(ld8(c.gbr + D));'),
 ('11000101dddddddd', 'mov.w @(d,gbr),r0', '2', 'R0 = sx16(ld16(c.gbr + D));'),
 ('11000110dddddddd', 'mov.l @(d,gbr),r0', '4', 'R0 = ld32(c.gbr + D);'),
 ('11000111dddddddd', 'mova', 'pc4', 'R0 = EA;'),
 ('11001000iiiiiiii', 'tst #i,r0', 'u', 'c.t = (R0 & I) == 0;'),
 ('11001001iiiiiiii', 'and #i,r0', 'u', 'R0 &= I;'),
 ('11001010iiiiiiii', 'xor #i,r0', 'u', 'R0 ^= I;'),
 ('11001011iiiiiiii', 'or #i,r0', 'u', 'R0 |= I;'),
 ('11001100iiiiiiii', 'tst.b #i,@(r0,gbr)', 'u', 'c.t = (ld8(c.gbr + R0) & I) == 0;'),
 ('11001101iiiiiiii', 'and.b #i,@(r0,gbr)', 'u', '{ uint32_t a = c.gbr + R0; st8(a, ld8(a) & I); }'),
 ('11001110iiiiiiii', 'xor.b #i,@(r0,gbr)', 'u', '{ uint32_t a = c.gbr + R0; st8(a, ld8(a) ^ I); }'),
 ('11001111iiiiiiii', 'or.b #i,@(r0,gbr)', 'u', '{ uint32_t a = c.gbr + R0; st8(a, ld8(a) | I); }'),
 # Dxxx Exxx
 ('1101nnnndddddddd', 'mov.l @(d,pc),rn', 'pc4', 'RN = ld32(EA);'),
 ('1110nnnniiiiiiii', 'mov #i,rn', '', 'RN = (uint32_t)I;'),
]

DELAYED = {'bsrf', 'braf', 'rts', 'rte', 'jsr', 'jmp', 'bt/s', 'bf/s', 'bra', 'bsr'}


class Op:
    __slots__ = ('name', 'kind', 'c', 'pat', 'cost')

    def __init__(self, pat, name, kind, c):
        self.pat, self.name, self.kind, self.c = pat, name, kind, c
        # a rough SH7604 cycle cost: 1, +1 for each memory access or multiply, branches 2
        self.cost = 2 if kind == 'b' else 1 + ('ld8' in c or 'ld16' in c or 'ld32' in c) + ('st8' in c or 'st16' in c or 'st32' in c) \
            + ('mul' in name) + 2 * ('mac.' in name)


OPS = [Op(*r) for r in ROWS]
TABLE = [None] * 65536
for _o in OPS:
    _fix = int(''.join(ch if ch in '01' else '0' for ch in _o.pat), 2)
    _free = [15 - i for i, ch in enumerate(_o.pat) if ch not in '01']
    for _v in range(1 << len(_free)):
        _w = _fix
        for _k, _b in enumerate(_free):
            if _v >> _k & 1:
                _w |= 1 << _b
        assert TABLE[_w] is None, (_o.name, TABLE[_w].name)
        TABLE[_w] = _o


def fields(op, w, pc):
    """(n, m, D, I, EA or branch target) of the word w at pc."""
    p = op.pat
    n = w >> 8 & 15 if p[4] == 'n' else 0
    m = w >> 4 & 15 if p[8] == 'm' else 0
    d = i = 0
    ea = None
    k = op.kind
    if 'd' in p:
        bits = p.count('d')
        d = w & (1 << bits) - 1
        if k == 'b':
            if d >> (bits - 1):
                d -= 1 << bits
            ea = (pc + 4 + d * 2) & 0xFFFFFFFF
        elif k == 'pc2':
            ea = pc + 4 + d * 2
        elif k == 'pc4':
            ea = (pc & ~3) + 4 + d * 4
        else:
            d *= int(k)
    if 'i' in p:
        i = w & 0xFF
        if k not in ('u', 'b') and i & 0x80:
            i -= 256
    return n, m, d, i, ea


def statement(op, w, pc):
    """The C++ for one non-branch instruction."""
    import re
    n, m, d, i, ea = fields(op, w, pc)
    sub = {'RN': 'c.r[%d]' % n, 'RM': 'c.r[%d]' % m, 'R0': 'c.r[0]', 'NN': str(n), 'MM': str(m), 'D': '%du' % d,
           'I': ('%du' % i) if op.kind == 'u' else str(i), 'EA': '0x%08Xu' % ea if ea is not None else ''}
    return re.sub(r'\b(RN|RM|R0|NN|MM|EA|D|I)\b', lambda x: sub[x.group(1)], op.c)
