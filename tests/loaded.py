"""Can one program of a disc be taken for another?   python tests/loaded.py [FOLDER with the .sf3 files]
Many programs load at the same place, and a short one leaves the rest of a longer one before it standing. For every two that
share memory: with the second loaded over the first, the first one's sample must not hold any more, unless all its code there
is the same. What the converter's sample leaves open is closed while the game runs (core.cpp, learn); it is listed."""
import os, struct, sys
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path.insert(0, 'converter')
import disc
D = open('build/discs.txt', encoding='utf8').read().strip()
G = sys.argv[1] if len(sys.argv) > 1 else 'build/native/games'

def programs(path):
    b = open(path, 'rb').read(); at = 20
    def u(n=1):
        nonlocal at
        v = struct.unpack_from('<%dI' % n, b, at); at += 4 * n
        return v if n > 1 else v[0]
    def text(n):
        nonlocal at
        at += n; return b[at - n:at].decode()
    u()
    for _ in range(4): text(u())
    n = u(); at += 8 * n
    for _ in range(u()):
        u(2); nn, base, size, crc, nf, nr, ns, nd = u(8); name = text(nn); at += 8 * nf
        code = [u(2) for _ in range(nr)]; sample = [u(2) for _ in range(ns)]; at += 8 * nd
        yield name, base, size, code, sample

for k in '123P':
    P = list(programs('%s/sc%sjp.sf3' % (G, k.lower()))); d = disc.Disc(D + '/SHINING_FORCE_3_%s.CUE' % k)
    data = {p[0]: d.read('/' + f) for p in P for f in (p[0] + '.BIN', p[0].replace('P1ST', '1ST') + '.BIN') if '/' + f in d.files}
    word = lambda t, o: struct.unpack_from('>H', t, o)[0]
    left = []
    for name, base, size, code, sample in P:
        for other, b2, s2, _, _ in P:
            if other == name or b2 >= base + size or base >= b2 + s2 or not {name, other} <= data.keys(): continue
            t, u, lo = data[name], data[other][:s2], b2 - base
            differs = lambda o: 0 <= o - lo <= len(u) - 2 and word(u, o - lo) != word(t, o)
            if not any(differs(o) for o, _ in sample) and any(differs(o) for a, n in code for o in range(a, a + n, 2)): left.append(name + ' for ' + other)
    here = [x for x in left if len(left) < 9]
    print('disc %s: %d programs, %d pairs open to the converter\'s sample %s' % (k, len(P), len(left), here))
