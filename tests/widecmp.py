"""The wide picture against the original one:  python tests/widecmp.py STATE[:FIELDS[:SCRIPT]] ... [-e EVERY]
Plays each STATE with and without --wide 54; the middle of the wide picture must be the original picture. Prints the
pictures whose middle differs, how many game frames were drawn in each run, and the most drawing commands a frame had."""
import glob, os, re, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from PIL import Image, ImageChops
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
a = sys.argv[1:]; ev = '10'
if '-e' in a: k = a.index('-e'); ev = a[k + 1]; del a[k:k + 2]
def go(j):
    i, w = j; st, n, script = (a[i].split(':', 2) + ['', ''])[:3]; name = 'wc_%d_%d' % (i, w)
    subprocess.run([sys.executable, '-X', 'utf8', 'tests/play.py', st, name, n or '60', script.replace(',', ' '), ev, '--wide', str(w)], capture_output=True)
    return sorted(glob.glob('build/play/%s/gpu-*.png' % name))
jobs = [(i, w) for i in range(len(a)) for w in (0, 54)]
with ThreadPoolExecutor(8) as p: res = dict(zip(jobs, p.map(go, jobs)))
for i, s in enumerate(a):
    bad = []; seen = [0, 0]
    for f, g in zip(res[i, 0], res[i, 54]):
        x, y = Image.open(f).convert('RGB'), Image.open(g).convert('RGB')
        d = ImageChops.difference(x, y.crop((54, 0, 54 + x.width, x.height)))
        if d.getbbox(): bad.append((int(re.findall(r'\d+', os.path.basename(f))[0]), sum(1 for v in d.convert('L').tobytes() if v), d.getbbox()))
    for k, w in enumerate((0, 54)):
        ims = [open(f, 'rb').read() for f in res[i, w]]; seen[k] = 1 + sum(p != q for p, q in zip(ims, ims[1:]))
    print('%-10s %3d pictures, %3d with another middle; changes %d / %d %s' % (s[:10], len(res[i, 0]), len(bad), *seen, bad[:4]))
