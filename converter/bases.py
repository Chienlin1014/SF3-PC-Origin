"""Where a disc's programs are loaded:  python converter/bases.py DISC.cue [games/known.json]
A program calls its own routines by absolute address; the right base is the one where the most of these land on a routine's start."""
import json, os, struct, sys, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from image import Disc

def targets(b):
    """The absolute addresses a program calls: a literal loaded into the register of a jsr or jmp close behind."""
    t = collections.Counter(); n = len(b) & ~1
    w = struct.unpack('>%dH' % (n // 2), b[:n])
    for i, x in enumerate(w):
        if x >> 12 != 0xD: continue
        at = (i * 2 & ~3) + 4 + (x & 255) * 4
        if at + 4 > n: continue
        r = x >> 8 & 15
        if any(y in (0x400B | r << 8, 0x402B | r << 8) for y in w[i + 1:i + 8]): t[struct.unpack_from('>I', b, at)[0]] += 1
    return t

def starts(b):
    """Offsets that look like a routine: a push of a register or of pr right behind the end of another one."""
    w = struct.unpack('>%dH' % (len(b) // 2), b[:len(b) & ~1]); s = set()
    for i, x in enumerate(w):
        if x & 0xFF0F == 0x2F06 and x >> 4 & 15 >= 8 or x == 0x4F22:
            if i == 0 or not (w[i - 1] & 0xFF0F == 0x2F06): s.add(i * 2)
    return s

def base_of(b, hint=None):
    t = [a for a in targets(b) if 0x06004000 <= a < 0x06100000 or 0x00200000 <= a < 0x00300000]
    s = starts(b); votes = collections.Counter()
    for a in t:
        for o in s:
            if not (a - o) & 0xFF: votes[a - o] += 1
    best = votes.most_common(3)
    return best, len(t)

if __name__ == '__main__':
    d = Disc(sys.argv[1]); g = json.load(open(sys.argv[2] if len(sys.argv) > 2 else 'games/sc3jp.json'))
    names = {n[1:]: n for n in d.files}
    for f in sorted(set(g['programs']) | {n for n in names if n.startswith('X0') and n.endswith('.BIN')}):
        if f not in names: continue
        b, n = base_of(d.read(names[f])); k = g['programs'].get(f, '-')
        print('%-9s known %8s  %s of %d calls%s' % (f, k, ' '.join('%08X:%d' % x for x in b), n, '' if k == '-' or b and '%08X' % b[0][0] == k else '   <--'))
