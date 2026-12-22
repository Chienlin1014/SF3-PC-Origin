"""Where another disc has what is known on scenario 3's:
    python -X utf8 converter/match.py sc3jp.CUE games/sc3jp.json OTHER.CUE games/other.json [-w]
Places in programs are found by the instructions around them (without the distances in them), places in memory by the
instructions that name them. -w writes them to the other game's file, as "scenario 3's address": "its own"."""
import collections, json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from image import Disc
import convert

def norm(b):
    w = np.frombuffer(b[:len(b) & ~1], '>u2').astype(np.uint32); k = w >> 12; h = w >> 8
    w = np.where((k == 0xD) | (k == 9), w & 0xFF00, w); w = np.where((k == 0xA) | (k == 0xB), w & 0xF000, w)
    return np.where((h == 0x89) | (h == 0x8B) | (h == 0x8D) | (h == 0x8F) | (h == 0xC7), w & 0xFF00, w)

class Prog:
    def __init__(self, n, b, base): self.n, self.b, self.base, self.w = n, b, base, norm(b)
    def lit(self, a):                       # the constant an instruction loads
        o = a - self.base; x = self.b[o] << 8 | self.b[o + 1]
        if x >> 12 == 0xD: e = (o & ~3) + 4 + (x & 255) * 4; return int.from_bytes(self.b[e:e + 4], 'big') if e + 4 <= len(self.b) else None
    def refs(self, v):
        w = np.frombuffer(self.b[:len(self.b) & ~1], '>u2'); out = []
        for i in np.nonzero(w >> 12 == 0xD)[0]:
            if self.lit(self.base + int(i) * 2) == v: out.append(self.base + int(i) * 2)
        return out

def find(p, q, a, r=24):
    """[(score, address)]: the places in q most like the r instructions on each side of a in p, near ones count more."""
    i = (a - p.base) // 2; n = len(q.w); s = np.zeros(n)
    for d in range(-r, r + 1):
        if not 0 <= i + d < len(p.w): continue
        k = 1 / (1 + abs(d) / 8); lo, hi = max(0, -d), min(n, n - d)
        s[lo:hi] += k * (q.w[lo + d:hi + d] == p.w[i + d])
    o = np.argsort(-s)[:2]; top = sum(1 / (1 + abs(d) / 8) for d in range(-r, r + 1))
    return [(s[j] / top, q.base + int(j) * 2) for j in o]

def main(cue3, j3, cue, j, *opt):
    g3, g = json.load(open(j3, encoding='utf-8')), json.load(open(j, encoding='utf-8'))
    P = {n: Prog(n, b, a) for n, b, a in convert.programs(g3, Disc(cue3))}; Q = {n: Prog(n, b, a) for n, b, a in convert.programs(g, Disc(cue))}
    for kind in ('enter', 'hooks'):
        out = {}
        for n, l in g3[kind].items():
            for x in l:
                a = int(x, 16)
                if n not in Q: print(kind, n, x, 'no such program'); continue
                (s, to), (s2, to2) = find(P[n], Q[n], a); w = lambda p, y: p.b[y - p.base] << 8 | p.b[y - p.base + 1]
                sure = s > .7 and s - s2 > .1 and w(P[n], a) >> 12 == w(Q[n], to) >> 12
                print('%-5s %-5s %s -> %08X  %.2f (next %.2f)%s' % (kind, n, x, to, s, s2, '' if sure else '   ???'))
                if sure: out.setdefault(n, {})[x] = '%08X' % to
        g[kind] = out
    g['memory'] = {}
    for x in g3['memory']:
        v = int(x, 16); votes = collections.Counter()
        for n, p in P.items():
            if n in Q and not n.startswith('X1'):
                for a in p.refs(v):
                    (s, to), (s2, _) = find(p, Q[n], a)
                    if s > .7 and (l := Q[n].lit(to)) is not None: votes[l] += 1
        print('memory %s -> %s' % (x, ' '.join('%08X:%d' % c for c in votes.most_common(3))))
        if votes: g['memory'][x] = '%08X' % votes.most_common(1)[0][0]
    if '-w' in opt: json.dump(g, open(j, 'w', encoding='utf-8'), indent=1)

if __name__ == '__main__': main(*sys.argv[1:])
