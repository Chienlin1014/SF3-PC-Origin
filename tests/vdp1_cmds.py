"""vdp1_cmds.py dump-N.bin: VDP1's command list in a dump, one line a command."""
import struct, sys
v = open(sys.argv[1], 'rb').read()[:0x80000]
w = lambda a: struct.unpack_from('>H', v, a & 0x7FFFE)[0]
s = lambda x: (x & 0x1FFF) - (x & 0x1000) * 2
NAME = {0: 'normal', 1: 'scaled', 2: 'distort', 3: 'distort', 4: 'polygon', 5: 'polyline', 6: 'line', 7: 'polyline', 8: 'user', 9: 'system', 10: 'local', 11: 'user'}
a, back, n = 0, None, 0
while n < 5000:
    c = w(a)
    if c & 0x8000: break
    n += 1
    if not c & 0x4000:
        z = w(a + 10)
        print('%05X %-8s ctrl %04X mode %04X col %04X tex %05X %dx%d ' % (a, NAME.get(c & 15, '?'), c, w(a + 4), w(a + 6), w(a + 8) * 8, (z >> 8 & 63) * 8, z & 255),
              ' '.join('%d,%d' % (s(w(a + 12 + i * 4)), s(w(a + 14 + i * 4))) for i in range(4)))
    j, nx = c >> 12 & 3, a + 32
    if j == 1: nx = w(a + 2) * 8
    elif j == 2:
        if back is None: back = a + 32
        nx = w(a + 2) * 8
    elif j == 3 and back is not None: nx, back = back, None
    a = nx & 0x7FFFF
