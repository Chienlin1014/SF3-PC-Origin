"""Reads a --dump file: the registers in words, the memories as pictures.  python tests/vdpdump.py dump-N.bin"""
import sys, numpy as np
from PIL import Image
b = open(sys.argv[1], 'rb').read(); base = sys.argv[1][:-4]
v1, fb, r1, v2, cr, r2 = b[:0x80000], b[0x80000:0xC0000], b[0xC0000:0xC0020], b[0xC0020:0x140020], b[0x140020:0x141020], b[0x141020:0x141220]
R = lambda o: r2[o] << 8 | r2[o + 1]
print('VDP1', ' '.join('%02X%02X' % (r1[i], r1[i + 1]) for i in range(0, 0x18, 2)))
for o in range(0, 0x120, 16): print('%03X' % o, ' '.join('%04X' % R(o + i) for i in range(0, 16, 2)))
a = np.frombuffer(fb, '>u2').reshape(256, 512).astype(int)
print('sprite framebuffer: %d dots used, values' % (a != 0).sum(), [hex(x) for x in np.unique(a[a != 0])[:12]], '...')
rgb = lambda a: np.stack([(a & 31) << 3, (a >> 5 & 31) << 3, (a >> 10 & 31) << 3], -1).astype('uint8')
Image.fromarray(rgb(a)).save(base + '-fb.png')
c = np.frombuffer(cr, '>u2').astype(int); Image.fromarray(rgb(c.reshape(32, 64))).resize((512, 256), 0).save(base + '-cram.png')
print('VDP2 VRAM used by 16 KB blocks:', ''.join('#' if any(v2[i:i + 0x4000]) else '.' for i in range(0, 0x80000, 0x4000)))
print('CRAM used by 256-byte blocks:', ''.join('#' if any(cr[i:i + 256]) else '.' for i in range(0, 4096, 256)))
