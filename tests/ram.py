"""The game's work memory out of a state:  python tests/ram.py STATE [ADDRESS[+LENGTH] ...]   (ram(STATE) for scripts)
2 MB: 0x00200000-0x002FFFFF first, then 0x06000000-0x060FFFFF."""
import os, struct, sys
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def ram(n):
    b = open('%s/build/st/%s.state' % (R, n), 'rb').read(); at = 12
    while at < len(b):
        k = b[at]; nm = b[at + 1:at + 1 + k]; sz = struct.unpack_from('<Q', b, at + 1 + k)[0]
        if nm == b'core': return b[at + 9 + k:at + 9 + k + 0x200000]
        at += 9 + k + sz
def off(a): return a - 0x06000000 + 0x100000 if a >= 0x06000000 else a - 0x200000
def adr(o): return o + 0x200000 if o < 0x100000 else o - 0x100000 + 0x06000000
if __name__ == '__main__':
    m = ram(sys.argv[1])
    for x in sys.argv[2:]:
        a, _, n = x.partition('+'); a = int(a, 16); n = int(n or '40', 16)
        for i in range(0, n, 16): print('%08X' % (a + i), m[off(a) + i:off(a) + min(n, i + 16)].hex(' ', 2))
