"""Pictures of many scenes at once, wide:  python tests/wide.py OUT DOTS STATE[:FIELDS[:SCRIPT]] ... [-- run options]
Each STATE (build/st) plays on for FIELDS (60) and its last picture goes on the sheet build/play/OUT.png; SCRIPT is
play.py's, with commas for spaces. DOTS are shown more at each side (54 makes 16:9)."""
import glob, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from PIL import Image, ImageDraw
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
a = sys.argv[1:]; more = []
if '--' in a: k = a.index('--'); more = a[k + 1:]; a = a[:k]
out, dots, jobs = a[0], a[1], a[2:]
def go(j):
    st, n, script = (j[1].split(':', 2) + ['', ''])[:3]; n = n or '60'; name = 'wd_%s_%d' % (out, j[0])
    r = subprocess.run([sys.executable, '-X', 'utf8', 'tests/play.py', st, name, n, script.replace(',', ' '), n, '--wide', dots] + more, capture_output=True, text=True, encoding='utf-8')
    f = glob.glob('build/play/%s/gpu-*.png' % name)
    return st, r.stdout.strip().replace('\n', ' | '), f and f[0]
with ThreadPoolExecutor(8) as p: res = list(p.map(go, enumerate(jobs)))
c = 3; w = 320 + 2 * int(dots)
o = Image.new('RGB', (c * (w + 4), (len(res) + c - 1) // c * 254)); d = ImageDraw.Draw(o)
for i, (st, log, f) in enumerate(res):
    x, y = i % c * (w + 4), i // c * 254
    if 'exit 0' not in log or log.count('|') > 0: print(st, log)
    if f: o.paste(Image.open(f).convert('RGB'), (x, y + 12)); d.text((x + 2, y), '%d %s' % (i, st), fill='yellow')
o.save('build/play/%s.png' % out)
