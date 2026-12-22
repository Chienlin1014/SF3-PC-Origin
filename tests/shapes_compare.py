"""shapes_compare.py DIR_EMULATED DIR_OURS OUT.png [N ...]: the same fields with the emulation's sprite framebuffer and with our own, and their difference."""
import glob, os, re, sys
import numpy as np
from PIL import Image
a, b, out = sys.argv[1:4]
want = [int(x) for x in sys.argv[4:]] or sorted(int(re.search(r'gpu-(\d+)', f)[1]) for f in glob.glob(a + '/gpu-*.png'))
rows = []
for n in want:
    p, q = [np.asarray(Image.open(f'{d}/gpu-{n}.png').convert('RGB')).astype(int) for d in (a, b)]
    d = np.abs(p - q).max(2)
    print('%6d  differ by more than 8: %6.2f%%' % (n, 100 * (d > 8).mean()))
    rows.append(np.hstack([p, q, np.repeat(np.minimum(d * 4, 255)[..., None], 3, 2)]))
w = max(r.shape[1] for r in rows)
Image.fromarray(np.vstack([np.pad(r, ((0, 0), (0, w - r.shape[1]), (0, 0))) for r in rows]).astype(np.uint8)).save(out)
