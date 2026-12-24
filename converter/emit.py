"""Turns an analysed program into C++."""
import binascii
from isa import DELAYED, statement, fields
from analyze import ENDS


def function(p, addrs, slots, name, hooks={}, enter={}):
    """One C++ function: every entry in addrs reaches its label through the switch."""
    inset = set(addrs)
    labels, entries = set(), sorted(a for a in addrs if a in p.entries)
    for a in addrs:
        w, op = p.code[a]
        if op.kind == 'b' and op.name in ('bt', 'bf', 'bt/s', 'bf/s', 'bra'):
            t = fields(op, w, a)[4]
            if t in inset:
                labels.add(t)
    labels.update(entries)
    o = ['static void %s(SH2Context& c) {' % name, '    switch (c.pc) {']
    o += ['    case 0x%08Xu: goto L_%08X;' % (a, a) for a in entries]
    o += ['    default: __assume(0);', '    }']
    cost = 0
    prev = None                       # the address after the last statement, None after a jump away

    def spend(extra=0):
        nonlocal cost
        n, cost = cost + extra, 0
        return 'SH2_COST(%d); ' % n if n else ''

    def one(a):
        w, op = p.code[a]
        s = statement(op, w, a)
        if a in hooks:
            s += ' sh2_hook(c, 0x%08Xu);' % hooks[a]
        return s

    def leave(t):                     # out of this function by falling into code that is not here
        o.append('    %sc.pc = 0x%08Xu; return;' % (spend(), t))

    for a in addrs:
        w, op = p.code[a]
        if a in slots and a not in labels:
            continue                  # written with its branch
        if prev is not None and prev != a:
            leave(prev)
        if a in labels:
            if prev is not None and cost:
                o.append('    ' + spend().strip())
            cost = 0
            o.append('L_%08X:' % a)
            if a in enter:
                o.append('    if (sh2_enter(c, 0x%08Xu)) return;' % enter[a])
        name = op.name
        if op.kind != 'b':
            s = one(a)
            if s:
                o.append('    ' + s)
            cost += op.cost
            prev = a + 2
            if op.kind == 'sr':
                o.append('    %sSH2_POLL_AT(0x%08Xu);' % (spend(), a + 2))
            continue
        cost += op.cost
        ea = fields(op, w, a)[4]
        n = w >> 8 & 15
        slot = ''
        if name in DELAYED:
            slot = one(a + 2)
            sc = p.code[a + 2][1].cost
        back = ea is not None and ea <= a

        def goto(t, ind='    '):
            poll = 'SH2_POLL_AT(0x%08Xu); ' % t if t <= a else ''
            return ('%sgoto L_%08X;' % (poll, t)) if t in inset else 'c.pc = 0x%08Xu; %sreturn;' % (
                t, 'if (SH2_UNLIKELY(c.budget < 0)) sh2_poll(c); ' if t <= a else '')
        if name in ('bt', 'bf'):
            pre = spend()
            o.append('    %sif (%sc.t) { %s }' % (pre, '' if name == 'bt' else '!', goto(ea)))
            prev = a + 2
        elif name in ('bt/s', 'bf/s'):
            cost += sc
            pre = spend()
            o.append('    { uint32_t take = %sc.t; %s %sif (take) { %s } }' % ('' if name == 'bt/s' else '!', slot, pre, goto(ea)))
            prev = a + 4
        elif name == 'bra':
            cost += sc
            o.append('    %s %s%s' % (slot, spend(), goto(ea)))
            prev = None
        elif name == 'sleep':
            o.append('    %sc.pc = 0x%08Xu; sh2_sleep(c, 0x%08Xu);' % (spend(), a + 2, a))
            prev = a + 2
        elif name == 'trapa':
            o.append('    %sc.pc = 0x%08Xu; sh2_trapa(c, %d, 0x%08Xu); return;' % (spend(), a + 2, w & 255, a))
            prev = None
        else:
            tgt = {'bsr': '0x%08Xu' % (ea or 0), 'bsrf': '0x%08Xu + c.r[%d]' % (a + 4, n), 'braf': '0x%08Xu + c.r[%d]' % (a + 4, n),
                   'jmp': 'c.r[%d]' % n, 'jsr': 'c.r[%d]' % n, 'rts': 'c.pr', 'rte': 'ld32(c.r[15])'}[name]
            pre = 'uint32_t to = %s; ' % tgt
            if name in ('bsr', 'bsrf', 'jsr'):
                pre += 'c.pr = 0x%08Xu; ' % (a + 4)
            if name == 'rte':
                pre += 'sh2_set_sr(c, ld32(c.r[15] + 4)); c.r[15] += 8; '
            cost += sc
            o.append('    { %s%s %sc.pc = to; if (SH2_UNLIKELY(c.budget < 0)) sh2_poll(c); return; }' % (pre, slot, spend()))
            prev = None
    if prev is not None:
        leave(prev)
    o.append('}')
    return o, entries


def ranges(p):
    """The bytes that must be in memory for the converted code to stand for them."""
    out = []
    for a in sorted(p.code):
        if out and out[-1][0] + out[-1][1] == a - p.base:
            out[-1][1] += 2
        else:
            out.append([a - p.base, 2])
    return out


def signature(p, others):
    """Offsets of a few instructions that together differ from every other program loaded at the same place."""
    addrs = sorted(p.sure) or sorted(p.code)
    pick = {addrs[i * (len(addrs) - 1) // 11] - p.base for i in range(12)}
    for q in others:
        # Past q's end nothing tells them apart: what was there before q was loaded stays, and that may be p.
        def same(o):
            return not q.inside(p.base + o) or q.word(p.base + o) == p.word(p.base + o)
        if all(same(o) for o in pick):
            for a in addrs + sorted(p.code):
                if not same(a - p.base):
                    pick.add(a - p.base)
                    break
    return sorted(pick)


def module(p, others, hooks={}, enter={}, split=6000):
    """[(file text)], the last holding the module's tables."""
    fns, slots = p.functions()
    head = '// generated from the player\'s disc: do not distribute\n#include "saturn/sh2.h"\n'
    if hooks:
        head += 'void sh2_hook(SH2Context&, uint32_t);\n'
    if enter:
        head += 'bool sh2_enter(SH2Context&, uint32_t);\n'
        assert set(enter) <= p.entries, (p.name, sorted(set(enter) - p.entries))
    parts, cur, count, table, decl = [], [], 0, [], []
    for f in fns:
        if not any(a in p.entries for a in f):
            continue
        name = '%s_%08X' % (p.name, f[0])
        lines, entries = function(p, f, slots, name, hooks, enter)
        cur += [l.replace('static void', 'void', 1) if i == 0 else l for i, l in enumerate(lines)]
        decl.append('void %s(SH2Context&);' % name)
        table += [(a, name) for a in entries]
        count += len(f)
        if count > split:
            parts.append(head + '\n'.join(cur) + '\n')
            cur, count = [], 0
    if cur:
        parts.append(head + '\n'.join(cur) + '\n')
    rs = ranges(p)
    crc = 0
    for off, n in rs:
        crc = binascii.crc32(p.data[off:off + n], crc)
    table.sort()
    sig = signature(p, others)
    t = [head] + decl
    t.append('static const SH2FuncEntry funcs[] = {')
    t += ['    {0x%08Xu, %s},' % e for e in table] + ['};']
    t.append('static const SH2Range code[] = {%s};' % ', '.join('{%d, %d}' % tuple(r) for r in rs))
    t.append('static const SH2Sig sigs[] = {%s};' % ', '.join('{%d, 0x%04X}' % (o, p.word(p.base + o)) for o in sig))
    t.append('extern const SH2Module mod_%s = {"%s", 0x%08Xu, %du, 0x%08Xu, funcs, %du, nullptr, nullptr, true, code, %du, sigs, %du};' % (
        p.name, p.name, p.base, p.size, crc & 0xFFFFFFFF, len(table), len(rs), len(sig)))
    return parts, '\n'.join(t) + '\n', len(table), len(fns)
