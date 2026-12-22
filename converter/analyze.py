"""Finds the code in one program image.

Sure code is what can be reached from known entries.  Likely code comes from pointers and from the gaps after
returns; it is kept only when it decodes cleanly to an end without running into data.  Being wrong either way is
safe: code that was missed runs in the interpreter, code that is not code is never entered.
"""
import struct
from isa import TABLE, DELAYED, fields

ENDS = {'bra', 'braf', 'jmp', 'rts', 'rte', 'trapa'}
CALLS = {'bsr', 'bsrf', 'jsr'}
CONDS = {'bt', 'bf', 'bt/s', 'bf/s'}


class Program:
    def __init__(self, name, data, base, seeds=(), patched=()):
        self.patched = set(patched)  # instructions the game itself writes over: left to the interpreter, which runs what is there
        self.name, self.data, self.base = name, data, base
        self.size = len(data) & ~1
        self.end = base + self.size
        self.code = {}               # address -> (word, op) of every instruction taken as code
        self.sure = set()
        self.data_at = set()         # halfword addresses read as constants by sure code
        self.entries = set()         # where control can come in from outside a function
        self.edges = {}              # branch address -> its targets inside the image
        self.calls_out = set()       # call targets outside the image
        self.tables = 0
        self.run(seeds)

    def word(self, a):
        o = a - self.base
        return self.data[o] << 8 | self.data[o + 1]

    def long(self, a):
        return struct.unpack_from('>I', self.data, a - self.base)[0]

    def inside(self, a, n=2):
        return self.base <= a and a + n <= self.end

    # -- one trial: everything reachable from start
    def trace(self, start, strict):
        code, consts, entries, edges, pend, outs = {}, set(), set(), {}, [start], set()
        entries.add(start)
        while pend:
            a = pend.pop()
            known = {}               # register -> constant, along this straight line
            line = []
            while True:
                if a in code or a in self.code:
                    break
                if a in self.patched:
                    entries.update((a + 2, a + 4)); pend += [a + 2, a + 4]
                    break
                if not self.inside(a) or (strict and (a in self.data_at or a in consts)):
                    if strict:
                        return None
                    break
                w = self.word(a)
                op = TABLE[w]
                if op is None or (strict and w == 0):
                    if strict:
                        return None
                    break
                code[a] = (w, op)
                line.append(a)
                n, m, d, i, ea = fields(op, w, a)
                name = op.name
                if op.kind == 'pc4' and name != 'mova' and self.inside(ea, 4):
                    consts.update((ea, ea + 2))
                    known[n] = self.long(ea)
                elif op.kind == 'pc2' and self.inside(ea):
                    consts.add(ea)
                    known[n] = self.word(ea) - ((self.word(ea) & 0x8000) << 1)
                elif name == 'mov #i,rn':
                    known[n] = i
                elif op.kind != 'b' and 'n' in op.pat and op.c.startswith(('RN ', '{')):
                    known.pop(n, None)
                if op.kind != 'b':
                    a += 2
                    continue
                if name == 'sleep':
                    a += 2
                    continue
                targets = []
                if name in ('bt', 'bf', 'bt/s', 'bf/s', 'bra', 'bsr'):
                    targets = [ea]
                elif name in ('jsr', 'jmp') and n in known:
                    targets = [known[n] & 0xFFFFFFFF]
                elif name in ('bsrf', 'braf') and n in known:
                    targets = [(a + 4 + known[n]) & 0xFFFFFFFF]
                elif name == 'braf':
                    targets = self.switch(a, n, line)
                    if targets:
                        self.tables += 1
                        entries.update(targets)
                if name in DELAYED:              # the slot belongs to the branch
                    s = a + 2
                    if not self.inside(s) or TABLE[self.word(s)] is None or TABLE[self.word(s)].kind == 'b':
                        if strict:
                            return None
                        del code[a]              # the interpreter will say what is wrong here
                        break
                    if s not in self.code:
                        code[s] = (self.word(s), TABLE[self.word(s)])
                        so = TABLE[self.word(s)]
                        if so.kind == 'pc4':
                            e = fields(so, self.word(s), s)[4]
                            consts.update((e, e + 2)) if self.inside(e, 4) else None
                local = [t for t in targets if self.inside(t) and not t & 1]
                outs.update(t for t in targets if not self.inside(t))
                edges[a] = local
                pend.extend(local)
                if name in CALLS or name in ('jmp',):
                    entries.update(local)
                if name in CALLS:
                    entries.add(a + 4)
                if name in ENDS:
                    break
                a += 4 if name in DELAYED else 2
        return code, consts, entries, edges, outs

    def switch(self, a, reg, line):
        """The targets of  mova TABLE,r0 / mov.w @(r0,rX),rY / braf rY  (and its byte form)."""
        table = size = None
        for p in reversed(line[-16:-1]):
            w = self.word(p)
            op = TABLE[w]
            n, m, d, i, ea = fields(op, w, p)
            if size is None and op.name.startswith('mov.') and '@(r0' in op.name and op.name.endswith('rn') and n == reg:
                size = {'b': 1, 'w': 2, 'l': 4}[op.name[4]]
            if op.name == 'mova':
                table = ea
                break
        if table is None or size is None:
            return []
        out, t, limit = [], table, self.end
        while t + size <= limit and len(out) < 512:
            raw = self.data[t - self.base:t - self.base + size]
            v = a + 4 + int.from_bytes(raw, 'big', signed=True)
            if v & 1 or not self.inside(v) or abs(v - a) > 0x8000 or TABLE[self.word(v)] is None:
                break
            out.append(v)
            if v > table:
                limit = min(limit, v)
            t += size
        return sorted(set(out))

    def take(self, r, sure):
        code, consts, entries, edges, outs = r
        self.code.update(code)
        if sure:
            self.sure.update(code)
        self.data_at |= consts
        self.entries |= entries
        self.edges.update(edges)
        self.calls_out |= outs

    def run(self, seeds):
        for s in sorted(seeds):
            if self.inside(s) and s not in self.code:
                self.take(self.trace(s, False), True)
            if self.inside(s):
                self.entries.add(s)
        # pointers: constants of sure code first, then any aligned long in what is not code
        for _ in range(4):
            before = len(self.code)
            for o in range(0, self.size - 3, 4):
                a = self.base + o
                if a in self.code or a + 2 in self.code:
                    continue
                v = self.long(a)
                if self.inside(v) and not v & 1:
                    self.likely(v)
            self.gaps()
            if len(self.code) == before:
                break

    def likely(self, v):
        if v in self.code:
            if v in self.sure or v in self.code:
                self.entries.add(v)
            return
        if v in self.data_at:
            return
        r = self.trace(v, True)
        if r and len(r[0]) >= 2 and not any(x in self.data_at for x in r[0]) and not any(x in self.code for x in r[1]):
            self.take(r, False)

    def gaps(self):
        a = self.base
        while a < self.end:
            if a in self.code or a in self.data_at or self.word(a) in (0, 9):
                a += 2
                continue
            r = self.trace(a, True)
            # a function that begins cold saves something or loads a constant and ends in a return
            if r and len(r[0]) >= 4 and not any(x in self.code for x in r[1]) and any(
                    o.name in ('rts', 'bra', 'jmp') for _, o in r[0].values()):
                self.take(r, False)
            a += 2

    # -- functions: code joined by falling through, branches and returns from calls
    def functions(self):
        parent = {a: a for a in self.code}

        def find(x):
            while parent[x] != x:
                parent[x] = parent[parent[x]]
                x = parent[x]
            return x

        def join(x, y):
            if x in parent and y in parent:
                parent[find(x)] = find(y)
        slots = set()
        for a, (w, op) in self.code.items():
            if op.name in DELAYED:
                join(a, a + 2)
                slots.add(a + 2)
        for a, (w, op) in self.code.items():
            if op.kind == 'b':
                if op.name not in ENDS:
                    join(a, a + (4 if op.name in DELAYED else 2))
                if op.name not in CALLS and op.name != 'jmp':
                    for t in self.edges.get(a, ()):
                        join(a, t)
            elif a not in slots:
                join(a, a + 2)
        out = {}
        for a in self.code:
            out.setdefault(find(a), []).append(a)
        return [sorted(v) for v in sorted(out.values(), key=min)], slots
