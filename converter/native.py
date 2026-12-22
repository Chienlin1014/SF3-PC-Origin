"""Turns an analysed program straight into x64 machine code, so a player's computer needs no compiler.

It says the same as emit.py does in C++, statement by statement; tests/test_native.py holds both to the interpreter.
The registers of the SH-2 stay in SH2Context. While converted code runs (runtime/core/native.cpp enters it):
  rbx  the SH2Context        rsi, rdi  the two RAMs      r12  the table of the runtime's functions
  r13  where a branch goes, while the instruction in its slot runs
Everything is relative inside a program, so the code runs wherever it is put."""
import binascii, struct
from isa import OPS, DELAYED, fields
import emit

T, S, Q, M, IMASK, GBR, VBR, MACH, MACL, PR, PC, BUDGET = range(64, 112, 4)
# the runtime's functions, by their place in the table (native.cpp has the same order); 0 and 1 are the two RAMs
READ, WRITE, POLL, SLEEP, TRAPA, HOOK, ENTER, DIV1, MACW, MACL_, GETSR, SETSR = range(2, 14)
STUBS = ('ld8', 'ld16', 'ld32', 'st8', 'st16', 'st32', 'poll', 'exit_poll', 'exit')
u32 = struct.Struct('<I').pack
i32 = struct.Struct('<i').pack


def ld(r, o): return bytes((0x8B, 0x43 | r << 3, o))                 # mov r, [rbx+o]    r: 0 eax, 1 ecx, 2 edx
def st(r, o): return bytes((0x89, 0x43 | r << 3, o))
def sti(o, v): return bytes((0xC7, 0x43, o)) + u32(v & 0xFFFFFFFF)
def imm(r, v): return bytes((0xB8 | r,)) + u32(v & 0xFFFFFFFF)
def rt(i): return bytes((0x41, 0xFF, 0x54, 0x24, i * 8))              # call [r12+8*i]
def alu(k, o, v):                                                     # add or - - and sub xor cmp  [rbx+o], v
    return bytes((0x83, 0x43 | k << 3, o, v & 255)) if -128 <= v < 128 else bytes((0x81, 0x43 | k << 3, o)) + u32(v & 0xFFFFFFFF)
def set_t(cc): return bytes((0x0F, 0x90 | cc, 0xC1, 0x89, 0x4B, T))   # setcc cl ; mov [t], ecx (ecx was 0)


ZERO = b'\x33\xC9'                                                    # xor ecx, ecx
CARRY_IN = bytes((0x0F, 0xBA, 0x63, T, 0))                            # bt [t], 0
SIGN = {1: b'\x0F\xBE\xC0', 2: b'\x98', 4: b''}                       # al, ax -> eax
CTX = b'\x48\x8B\xCB'                                                 # mov rcx, rbx
ADD, OR, AND, SUB, XOR, CMP = 0, 1, 4, 5, 6, 7


def stubs():
    """(code, {name: offset}, [(begin, end)] of the parts that call the runtime with 28h more on the stack)"""
    out, at, deep = bytearray(), {}, []

    def slow(body):
        a = len(out)
        out.extend(b'\x48\x83\xEC\x28' + body + b'\x48\x83\xC4\x28\xC3')
        deep.append((a, len(out)))
    for size in (1, 2, 4):
        for store in (0, 1):
            at[('st' if store else 'ld') + str(size * 8)] = len(out)
            if store:
                # edx in the machine's order
                swap = {1: b'\x44\x8B\xC2', 2: b'\x44\x8B\xC2\x66\x41\xC1\xC0\x08', 4: b'\x44\x8B\xC2\x41\x0F\xC8'}[size]      # r8d
                move = {1: b'\x44\x88\x04', 2: b'\x66\x44\x89\x04', 4: b'\x44\x89\x04'}[size]
                done = b'\xC3'
            else:
                swap = b''
                move = {1: b'\x0F\xB6\x04', 2: b'\x0F\xB7\x04', 4: b'\x8B\x04'}[size]
                done = {1: b'\xC3', 2: b'\x66\xC1\xC0\x08\xC3', 4: b'\x0F\xC8\xC3'}[size]

            def ram(sib):
                return b'\x81\xE1' + u32(0xFFFFF) + swap + move + sib + done
            high, low = ram(b'\x0E'), ram(b'\x0F')                    # [rsi+rcx], [rdi+rcx]
            code = b'\x8B\xC1\x25' + u32(0xDFF00000) + b'\x3D' + u32(0x06000000) + bytes((0x75, len(high))) + high
            code += b'\x3D' + u32(0x00200000) + bytes((0x75, len(low))) + low
            out.extend(code)
            # READ(address, size), WRITE(address, value, size)
            slow((b'\x41\xB8' if store else b'\xBA') + u32(size) + rt(WRITE if store else READ))
    at['poll'] = len(out)
    slow(CTX + rt(POLL))
    at['exit_poll'] = len(out)                                        # the budget may be spent; then back to the dispatcher
    out.extend(alu(CMP, BUDGET, 0) + bytes((0x7D, 3 + 5)) + CTX + rt(POLL))
    at['exit'] = len(out)
    out.extend(b'\x48\x83\xC4\x20\x41\x5D\x41\x5C\x5F\x5E\x5B\xC3')
    return bytes(out), at, deep


class Asm:
    def __init__(self):
        head, self.at, self.deep = stubs()
        self.o = bytearray(head)
        self.lab, self.fix = {}, []

    def __call__(self, *b):
        for x in b:
            self.o += x

    def call(self, name):
        self.o += b'\xE8' + i32(self.at[name] - len(self.o) - 5)

    def jump(self, name):                  # to a stub
        self.o += b'\xE9' + i32(self.at[name] - len(self.o) - 5)

    def to(self, op, label):               # a jump whose place is filled in at the end of the function
        self.o += op + b'\0\0\0\0'
        self.fix.append((len(self.o), label))

    def label(self, name):
        self.lab[name] = len(self.o)

    def close(self):
        for at, label in self.fix:
            self.o[at - 4:at] = i32(self.lab[label] - at)
        self.fix = []


JMP = b'\xE9'
def jcc(cc): return bytes((0x0F, 0x80 | cc))
B, AE, E, NE, A_, L_, GE, G = 2, 3, 4, 5, 7, 12, 13, 15


# ---- the instructions: name -> function(asm, n, m, d, i, ea), n and m as offsets of the registers -----------------
def size(name): return {'b': 1, 'w': 2, 'l': 4}[name[4]]


def plain_ops():
    t = {}

    def op(name, f):
        t[name] = f
    copy = lambda src, dst: lambda a, n, m, d, i, ea: a(ld(0, n if src is None else src), st(0, n if dst is None else dst))
    for k, o in (('gbr', GBR), ('vbr', VBR)):
        op('stc %s,rn' % k, copy(o, None)); op('ldc rn,' + k, copy(None, o))
    for k, o in (('mach', MACH), ('macl', MACL), ('pr', PR)):
        op('sts %s,rn' % k, copy(o, None)); op('lds rn,' + k, copy(None, o))
    op('movt', copy(T, None))
    op('mov rm,rn', lambda a, n, m, d, i, ea: a(ld(0, m), st(0, n)))
    op('mov #i,rn', lambda a, n, m, d, i, ea: a(sti(n, i)))
    op('mova', lambda a, n, m, d, i, ea: a(sti(0, ea)))
    op('nop', lambda a, *x: None)
    op('clrt', lambda a, *x: a(sti(T, 0)))
    op('sett', lambda a, *x: a(sti(T, 1)))
    op('clrmac', lambda a, *x: a(sti(MACH, 0), sti(MACL, 0)))
    op('div0u', lambda a, *x: a(sti(M, 0), sti(Q, 0), sti(T, 0)))
    op('div0s', lambda a, n, m, d, i, ea: a(ld(0, n), b'\xC1\xE8\x1F', ld(1, m), b'\xC1\xE9\x1F', st(0, Q), st(1, M), b'\x33\xC1', st(0, T)))
    for name, k in (('add rm,rn', 0x01), ('sub', 0x29), ('and rm,rn', 0x21), ('xor rm,rn', 0x31), ('or rm,rn', 0x09)):
        op(name, lambda a, n, m, d, i, ea, k=k: a(ld(0, m), bytes((k, 0x43, n))))
    op('add #i,rn', lambda a, n, m, d, i, ea: a(alu(ADD, n, i)))
    for name, k in (('and #i,r0', AND), ('xor #i,r0', XOR), ('or #i,r0', OR)):
        op(name, lambda a, n, m, d, i, ea, k=k: a(alu(k, 0, i)))
    op('tst #i,r0', lambda a, n, m, d, i, ea: a(ZERO, b'\xF7\x43\x00' + u32(i), set_t(E)))
    op('tst rm,rn', lambda a, n, m, d, i, ea: a(ZERO, ld(0, m), bytes((0x85, 0x43, n)), set_t(E)))
    for name, cc in (('cmp/eq rm,rn', E), ('cmp/hs', AE), ('cmp/ge', GE), ('cmp/hi', A_), ('cmp/gt', G)):
        op(name, lambda a, n, m, d, i, ea, cc=cc: a(ZERO, ld(0, n), bytes((0x3B, 0x43, m)), set_t(cc)))
    op('cmp/eq #i,r0', lambda a, n, m, d, i, ea: a(ZERO, alu(CMP, 0, i), set_t(E)))
    op('cmp/pz', lambda a, n, m, d, i, ea: a(ZERO, alu(CMP, n, 0), set_t(GE)))
    op('cmp/pl', lambda a, n, m, d, i, ea: a(ZERO, alu(CMP, n, 0), set_t(G)))
    op('cmp/str', lambda a, n, m, d, i, ea: a(ld(0, n), bytes((0x33, 0x43, m)), b'\x8D\x90' + i32(-0x01010101), b'\xF7\xD0\x23\xD0', ZERO,
                                              b'\xF7\xC2' + u32(0x80808080), set_t(NE)))
    op('dt', lambda a, n, m, d, i, ea: a(ZERO, alu(SUB, n, 1), set_t(E)))
    op('xtrct', lambda a, n, m, d, i, ea: a(ld(0, n), ld(1, m), b'\x0F\xAC\xC8\x10', st(0, n)))
    op('mul.l', lambda a, n, m, d, i, ea: a(ld(0, n), bytes((0x0F, 0xAF, 0x43, m)), st(0, MACL)))
    for name, k in (('mulu.w', 0xB7), ('muls.w', 0xBF)):
        op(name, lambda a, n, m, d, i, ea, k=k: a(bytes((0x0F, k, 0x43, n, 0x0F, k, 0x4B, m, 0x0F, 0xAF, 0xC1)), st(0, MACL)))
    for name, k in (('dmulu.l', 0x63), ('dmuls.l', 0x6B)):
        op(name, lambda a, n, m, d, i, ea, k=k: a(ld(0, n), bytes((0xF7, k, m)), st(2, MACH), st(0, MACL)))
    for name, k in (('addc', 0x11), ('subc', 0x19)):
        op(name, lambda a, n, m, d, i, ea, k=k: a(ZERO, ld(0, m), CARRY_IN, bytes((k, 0x43, n)), set_t(B)))
    for name, k in (('addv', 0x01), ('subv', 0x29)):
        op(name, lambda a, n, m, d, i, ea, k=k: a(ZERO, ld(0, m), bytes((k, 0x43, n)), set_t(0)))
    op('negc', lambda a, n, m, d, i, ea: a(ZERO, imm(0, 0), CARRY_IN, bytes((0x1B, 0x43, m)), set_t(B), st(0, n)))
    op('neg', lambda a, n, m, d, i, ea: a(ld(0, m), b'\xF7\xD8', st(0, n)))
    op('not', lambda a, n, m, d, i, ea: a(ld(0, m), b'\xF7\xD0', st(0, n)))
    for name, k in (('shll', 4), ('shal', 4), ('shlr', 5), ('shar', 7), ('rotl', 0), ('rotr', 1)):
        op(name, lambda a, n, m, d, i, ea, k=k: a(ZERO, bytes((0xD1, 0x43 | k << 3, n)), set_t(B)))
    for name, k in (('rotcl', 2), ('rotcr', 3)):
        op(name, lambda a, n, m, d, i, ea, k=k: a(ZERO, CARRY_IN, bytes((0xD1, 0x43 | k << 3, n)), set_t(B)))
    for c in (2, 8, 16):
        op('shll%d' % c, lambda a, n, m, d, i, ea, c=c: a(bytes((0xC1, 0x63, n, c))))
        op('shlr%d' % c, lambda a, n, m, d, i, ea, c=c: a(bytes((0xC1, 0x6B, n, c))))
    for name, k in (('extu.b', 0xB6), ('extu.w', 0xB7), ('exts.b', 0xBE), ('exts.w', 0xBF)):
        op(name, lambda a, n, m, d, i, ea, k=k: a(bytes((0x0F, k, 0x43, m)), st(0, n)))
    op('swap.b', lambda a, n, m, d, i, ea: a(ld(0, m), b'\x86\xE0', st(0, n)))
    op('swap.w', lambda a, n, m, d, i, ea: a(ld(0, m), b'\xC1\xC0\x10', st(0, n)))
    for name, f in (('div1', DIV1), ('mac.w', MACW), ('mac.l', MACL_)):
        op(name, lambda a, n, m, d, i, ea, f=f: a(CTX, imm(2, n // 4), b'\x41\xB8' + u32(m // 4), rt(f)))
    op('stc sr,rn', lambda a, n, m, d, i, ea: a(CTX, rt(GETSR), st(0, n)))
    op('ldc rn,sr', lambda a, n, m, d, i, ea: a(CTX, ld(2, n), rt(SETSR)))

    # memory: the address goes in ecx, a value to store in edx; a value read comes in eax
    def load(name, address, to=None, after=None):
        z = size(name)

        def f(a, n, m, d, i, ea):
            address(a, n, m, d)
            a.call('ld%d' % (z * 8))
            a(SIGN[z])
            if after: after(a, n, m, z)
            a(st(0, n if to is None else to))
        op(name, f)

    def store(name, address, value=None):
        z = size(name)

        def f(a, n, m, d, i, ea):
            address(a, n, m, d)
            a(ld(2, m if value is None else value))
            a.call('st%d' % (z * 8))
        op(name, f)
    plus = lambda r, o: bytes((0x03, 0x43 | r << 3, o))
    disp = lambda d: (bytes((0x83, 0xC1, d)) if d < 128 else b'\x81\xC1' + u32(d)) if d else b''
    for s in 'bwl':
        store('mov.%s rm,@(r0,rn)' % s, lambda a, n, m, d: a(ld(1, n), plus(1, 0)))
        load('mov.%s @(r0,rm),rn' % s, lambda a, n, m, d: a(ld(1, m), plus(1, 0)))
        store('mov.%s rm,@rn' % s, lambda a, n, m, d: a(ld(1, n)))
        load('mov.%s @rm,rn' % s, lambda a, n, m, d: a(ld(1, m)))
        load('mov.%s @rm+,rn' % s, lambda a, n, m, d: a(ld(1, m)), after=lambda a, n, m, z: a(alu(ADD, m, z)))
        store('mov.%s r0,@(d,gbr)' % s, lambda a, n, m, d: a(ld(1, GBR), disp(d)), 0)
        load('mov.%s @(d,gbr),r0' % s, lambda a, n, m, d: a(ld(1, GBR), disp(d)), 0)

        def push(a, n, m, d, i, ea, z={'b': 1, 'w': 2, 'l': 4}[s]):
            a(ld(1, n), bytes((0x83, 0xE9, z)), ld(2, m))
            a.call('st%d' % (z * 8))
            a(alu(SUB, n, z))
        op('mov.%s rm,@-rn' % s, push)
    for s in 'bw':
        store('mov.%s r0,@(d,rm)' % s, lambda a, n, m, d: a(ld(1, m), disp(d)), 0)
        load('mov.%s @(d,rm),r0' % s, lambda a, n, m, d: a(ld(1, m), disp(d)), 0)
    store('mov.l rm,@(d,rn)', lambda a, n, m, d: a(ld(1, n), disp(d)))
    load('mov.l @(d,rm),rn', lambda a, n, m, d: a(ld(1, m), disp(d)))

    def const(a, n, ea, z):
        w = ea & 0xDFF00000
        if w in (0x06000000, 0x00200000):
            r = 0x86 if w == 0x06000000 else 0x87
            a((b'\x8B' if z == 4 else b'\x0F\xB7') + bytes((r,)) + u32(ea & 0xFFFFF), b'\x0F\xC8' if z == 4 else b'\x66\xC1\xC0\x08')
        else:
            a(imm(1, ea)); a.call('ld%d' % (z * 8))
        a(SIGN[z], st(0, n))
    op('mov.w @(d,pc),rn', lambda a, n, m, d, i, ea: const(a, n, ea, 2))
    op('mov.l @(d,pc),rn', lambda a, n, m, d, i, ea: const(a, n, ea, 4))
    for name, r in (('mach', MACH), ('macl', MACL), ('pr', PR), ('gbr', GBR), ('vbr', VBR), ('sr', None)):
        s, l = ('sts.l', 'lds.l') if name in ('mach', 'macl', 'pr') else ('stc.l', 'ldc.l')

        def down(a, n, m, d, i, ea, r=r):
            if r is None: a(CTX, rt(GETSR), b'\x8B\xD0')
            else: a(ld(2, r))
            a(ld(1, n), b'\x83\xE9\x04')
            a.call('st32')
            a(alu(SUB, n, 4))

        def up(a, n, m, d, i, ea, r=r):
            a(ld(1, n), alu(ADD, n, 4))
            a.call('ld32')
            a(st(0, r) if r is not None else CTX + b'\x8B\xD0' + rt(SETSR))
        op('%s %s,@-rn' % (s, name), down)
        op('%s @rn+,%s' % (l, name), up)

    def tas(a, n, m, d, i, ea):
        a(ld(1, n)); a.call('ld8')
        a(ZERO, b'\x85\xC0', set_t(E), b'\x8B\xD0\x81\xCA\x80\0\0\0', ld(1, n))
        a.call('st8')
    op('tas.b', tas)

    def gbr_r0(a): a(ld(1, GBR), plus(1, 0))
    def tst_b(a, n, m, d, i, ea):
        gbr_r0(a); a.call('ld8'); a(ZERO, b'\xA9' + u32(i), set_t(E))
    op('tst.b #i,@(r0,gbr)', tst_b)
    for name, k in (('and', 0x25), ('xor', 0x35), ('or', 0x0D)):
        def rmw(a, n, m, d, i, ea, k=k):
            gbr_r0(a); a.call('ld8'); a(bytes((k,)) + u32(i), b'\x8B\xD0'); gbr_r0(a); a.call('st8')
        op(name + '.b #i,@(r0,gbr)', rmw)
    return t


PLAIN = plain_ops()
assert {o.name for o in OPS if o.kind != 'b'} == set(PLAIN), {o.name for o in OPS if o.kind != 'b'} ^ set(PLAIN)


def function(a, p, addrs, slots, hooks, enter):
    """The same walk as emit.function; the entries are labels control comes to directly."""
    inset, labels = set(addrs), set()
    entries = [x for x in addrs if x in p.entries]
    for x in addrs:
        w, op = p.code[x]
        if op.kind == 'b' and op.name in ('bt', 'bf', 'bt/s', 'bf/s', 'bra'):
            t = fields(op, w, x)[4]
            if t in inset:
                labels.add(t)
    labels.update(entries)
    cost, prev = 0, None
    late = []                              # polls on the way back in a loop, away from the straight line

    def spend():
        nonlocal cost
        if cost: a(alu(SUB, BUDGET, cost))
        cost = 0

    def one(x):
        w, op = p.code[x]
        n, m, d, i, ea = fields(op, w, x)
        PLAIN[op.name](a, n * 4, m * 4, d, i, ea)
        if x in hooks:
            a(CTX, imm(2, hooks[x]), rt(HOOK))

    def leave(t):
        spend()
        a(sti(PC, t)); a.jump('exit')

    def poll_at(t, then=None):             # the budget is spent: c.pc = t, then the machine's turn
        a(alu(CMP, BUDGET, 0))
        name = ('p', len(late), addrs[0])
        a.to(jcc(L_), name)
        back = ('q', len(late), addrs[0])
        a.label(back)
        late.append((name, t, then or back))

    def goto(x, t, cond=None):             # cond: the jump for "taken", or None for always
        """Taken: to t, by way of the machine when it goes back and the budget is spent."""
        if t in inset and t > x:
            a.to(JMP if cond is None else jcc(cond), t)
            return
        skip = None
        if cond is not None:
            skip = ('s', x)
            a.to(jcc(cond ^ 1), skip)
        if t in inset:
            poll_at(t, t)
            a.to(JMP, t)
        else:
            a(sti(PC, t)); a.jump('exit_poll' if t <= x else 'exit')
        if skip: a.label(skip)
    for x in addrs:
        w, op = p.code[x]
        if x in slots and x not in labels:
            continue
        if prev is not None and prev != x:
            leave(prev)
        if x in labels:
            if prev is not None: spend()
            cost = 0
            a.label(x)
            if x in enter:
                a(CTX, imm(2, enter[x]), rt(ENTER), b'\x84\xC0', b'\x74\x05')
                a.jump('exit')
        name = op.name
        cost += op.cost
        if op.kind != 'b':
            one(x)
            prev = x + 2
            if op.kind == 'sr':
                spend()
                poll_at(x + 2)
            continue
        n, ea = (w >> 8 & 15) * 4, fields(op, w, x)[4]
        if name in DELAYED: sc = p.code[x + 2][1].cost
        if name in ('bt', 'bf'):
            spend()
            a(alu(CMP, T, 0))
            goto(x, ea, NE if name == 'bt' else E)
            prev = x + 2
        elif name in ('bt/s', 'bf/s'):
            cost += sc
            a(b'\x44\x8B\x6B', bytes((T,)))                # mov r13d, [t]
            one(x + 2)
            spend()
            a(b'\x45\x85\xED')                             # test r13d, r13d
            goto(x, ea, NE if name == 'bt/s' else E)
            prev = x + 4
        elif name == 'bra':
            cost += sc
            one(x + 2)
            spend()
            goto(x, ea)
            prev = None
        elif name == 'sleep':
            spend()
            a(sti(PC, x + 2), CTX, imm(2, x), rt(SLEEP))
            prev = x + 2
        elif name == 'trapa':
            spend()
            a(sti(PC, x + 2), CTX, imm(2, w & 255), b'\x41\xB8' + u32(x), rt(TRAPA))
            a.jump('exit')
            prev = None
        else:
            fixed = None
            if name == 'bsr': fixed = ea
            elif name in ('bsrf', 'braf'): a(ld(0, n), b'\x05' + u32(x + 4), b'\x44\x8B\xE8')
            elif name in ('jmp', 'jsr'): a(b'\x44\x8B\x6B', bytes((n,)))
            elif name == 'rts': a(b'\x44\x8B\x6B', bytes((PR,)))
            elif name == 'rte':
                a(ld(1, 60)); a.call('ld32'); a(b'\x44\x8B\xE8')
                a(ld(1, 60), b'\x83\xC1\x04'); a.call('ld32')
                a(CTX, b'\x8B\xD0', rt(SETSR), alu(ADD, 60, 8))
            if name in ('bsr', 'bsrf', 'jsr'): a(sti(PR, x + 4))
            cost += sc
            one(x + 2)
            spend()
            a(sti(PC, fixed) if fixed is not None else b'\x44\x89\x6B' + bytes((PC,)))
            a.jump('exit_poll')
            prev = None
    if prev is not None:
        leave(prev)
    for name, t, then in late:
        a.label(name)
        a(sti(PC, t)); a.call('poll'); a.to(JMP, then)
    a.close()
    return entries


def module(p, others, hooks={}, enter={}):
    """One program as the runtime reads it (native.cpp), but for the place of its code, and the code."""
    fns, slots = p.functions()
    a, table = Asm(), []
    assert set(enter) <= p.entries, (p.name, sorted(set(enter) - p.entries))
    for f in fns:
        if any(x in p.entries for x in f):
            table += [(x, a.lab[x]) for x in function(a, p, f, slots, hooks, enter)]
    rs, crc = emit.ranges(p), 0
    for off, n in rs:
        crc = binascii.crc32(p.data[off:off + n], crc)
    table.sort()
    sig = [(o, p.word(p.base + o)) for o in emit.signature(p, others)]
    name = p.name.encode()
    head = struct.pack('<8I', len(name), p.base, p.size, crc & 0xFFFFFFFF, len(table), len(rs), len(sig), len(a.deep)) + name
    for l in (table, rs, sig, a.deep):
        head += b''.join(struct.pack('<2I', *x) for x in l)
    return head, bytes(a.o), len(table), len(fns)


def pack(game, mods):
    """The file the runtime loads. mods: [(head, code)]"""
    s = lambda t: struct.pack('<I', len(t.encode())) + t.encode()
    mem = game.get('memory', [])
    mem = [(int(a, 16), int(b, 16)) for a, b in (mem.items() if isinstance(mem, dict) else zip(mem, mem))]
    out = [struct.pack('<I', game['scenario'])] + [s(game[k]) for k in ('product', 'version', 'title', 'id')]
    out += [struct.pack('<I', len(mem))] + [struct.pack('<2I', *m) for m in mem] + [struct.pack('<I', len(mods))]
    code = bytearray()
    for head, c in mods:
        code += b'\xCC' * (-len(code) % 16)
        out.append(struct.pack('<2I', len(code), len(c)) + head)
        code += c
    body = b''.join(out)
    body = struct.pack('<2I', len(body), len(code)) + body + bytes(code)
    return b'SF3NAT01' + struct.pack('<I', binascii.crc32(body)) + body
