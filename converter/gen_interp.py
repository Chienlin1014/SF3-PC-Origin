"""Writes the interpreter's tables and instructions from isa.py."""
import re, sys, os
import isa

BR = ['', 'bt', 'bf', 'bt/s', 'bf/s', 'bra', 'bsr', 'braf', 'bsrf', 'jmp', 'jsr', 'rts', 'rte', 'sleep', 'trapa']


def main(out):
    os.makedirs(out, exist_ok=True)
    idx = {id(o): i + 1 for i, o in enumerate(isa.OPS)}
    t = isa.TABLE
    with open(os.path.join(out, 'interp_table.inc'), 'w') as f:
        f.write('enum { B_NONE, %s };\n' % ', '.join('B_' + b.upper().replace('/', '') for b in BR[1:]))
        for name, fn in (('kOpOf', lambda o: idx[id(o)] if o and o.kind != 'b' else 0),
                         ('kBranchOf', lambda o: BR.index(o.name) if o and o.kind == 'b' else 0),
                         ('kCostOf', lambda o: o.cost if o else 1),
                         ('kIsSr', lambda o: int(bool(o) and o.kind == 'sr'))):
            f.write('static const uint8_t %s[65536] = {\n' % name)
            for i in range(0, 65536, 64):
                f.write(','.join(str(fn(o)) for o in t[i:i + 64]) + ',\n')
            f.write('};\n')
    sub = {'RN': 'c.r[w >> 8 & 15]', 'RM': 'c.r[w >> 4 & 15]', 'R0': 'c.r[0]', 'NN': '(w >> 8 & 15)', 'MM': '(w >> 4 & 15)'}
    with open(os.path.join(out, 'interp_ops.inc'), 'w') as f:
        for o in isa.OPS:
            if o.kind == 'b':
                continue
            s = dict(sub)
            bits = o.pat.count('d')
            if bits:
                d = '(w & 0x%X)' % ((1 << bits) - 1)
                s['EA'] = '(pc + 4 + %s * 2)' % d if o.kind == 'pc2' else '((pc & ~3u) + 4 + %s * 4)' % d
                s['D'] = d if o.kind.startswith('pc') else '(%s * %s)' % (d, o.kind)
            s['I'] = '(w & 0xFFu)' if o.kind == 'u' else '(int32_t)(int8_t)w'
            f.write('    case %d: { %s } break;  // %s\n' % (idx[id(o)], re.sub(
                r'\b(RN|RM|R0|NN|MM|EA|D|I)\b', lambda x: s[x.group(1)], o.c), o.name))


if __name__ == '__main__':
    main(sys.argv[1])
