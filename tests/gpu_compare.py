"""Our renderer's pictures against the software renderer's:  python tests/gpu_compare.py RUN_DIR  -> compare.png"""
import glob, os, sys
import numpy as np
from PIL import Image
d = sys.argv[1]; rows = []
for f in sorted(glob.glob(d + '/gpu-*.png'), key=lambda f: int(os.path.basename(f)[4:-4])):
    n = os.path.basename(f)[4:-4]
    g = np.asarray(Image.open(f).convert('RGB')).astype(int); s = np.asarray(Image.open(d + '/shot-%s.png' % n).convert('RGB')).astype(int)
    if g.shape[1] != s.shape[1]: print(n, 'size', g.shape, s.shape); continue
    top = (s.shape[0] - g.shape[0]) // 2; s = s[top:top + g.shape[0]]
    e = np.abs(g - s).max(2)
    print('%6s  %dx%d  differ by more than 8: %6.2f%%   any: %6.2f%%' % (n, g.shape[1], g.shape[0], (e > 8).mean() * 100, (e > 0).mean() * 100))
    rows.append(np.concatenate([s, g, np.stack([np.minimum(e * 4, 255)] * 3, 2)], 1).astype('uint8'))
w = max(r.shape[1] for r in rows)
cols = 2
im = [Image.fromarray(r) for r in rows]; h = max(i.height for i in im)
sheet = Image.new('RGB', (w * cols, h * -(-len(im) // cols)))
for i, m in enumerate(im): sheet.paste(m, (i % cols * w, i // cols * h))
sheet.save(d + '/compare.png')
