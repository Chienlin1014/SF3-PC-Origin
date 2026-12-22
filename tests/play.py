"""Plays on from a state and shows what happened:
    python tests/play.py FROM TO FIELDS "20:C 60:UP@90 ..." [EVERY] [run options...]
FROM and TO are names in build/st (FROM - : power-on), times are fields after FROM, @ how long a key is held (6).
MASH:KEY:STEP presses KEY every STEP fields all the way. Pictures (our renderer) every EVERY fields go to build/play/TO.png."""
import os, re, subprocess, sys, glob
from PIL import Image, ImageDraw
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
D = open(R + '/build/discs.txt', encoding='utf8').read().strip()     # the folder with the four .CUE files
N = os.environ.get('SF3_DISC', '3')          # the scenario
src, dst, n, script = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
rest = sys.argv[5:]
every = int(rest.pop(0)) if rest and rest[0].isdigit() else max(1, n // 12)
st = R + '/build/st/%s.state'
at = 0 if src == '-' else int(open(R + '/build/st/%s.txt' % src).read())
ev = []
for s in script.split():
    if s.startswith('MASH:'):
        _, k, step = s.split(':'); step = int(step)
        for t in range(5, n - 10, step): ev += [(t, k), (t + min(6, step // 2), '')]
    else:
        t, k = s.split(':'); k, _, h = k.partition('@'); ev += [(int(t), k), (int(t) + int(h or 6), '')]
ev.sort(key=lambda e: e[0])
out = R + '/build/play/' + dst
os.makedirs(out, exist_ok=True); os.makedirs(R + '/build/st', exist_ok=True)
for f in glob.glob(out + '/*.png'): os.remove(f)
shots = [at + t for t in range(every, n + 1, every)]
cmd = [R + '/build/' + os.environ.get('SF3_EXE', 'sc%sjp/sc%sjp.exe' % (N, N)), '--cue', 'SHINING_FORCE_3_%s.CUE' % N, '--headless', '--out', out, '--clock', '1998-09-23T12:00:00',
       '--vblanks', str(at + n + 3), '--input', ','.join('%d:%s' % (at + t, k) for t, k in ev) or '0:', '--shot', ','.join(map(str, shots)),
       '--gpu-shots', '1', '--state-at', str(at + n), '--state-out', st % dst]
if os.environ.get('SF3_GAME'): cmd[1:1] = ['--game', R + '/' + os.environ['SF3_GAME']]
if src != '-': cmd += ['--state-in', st % src]
if '--save' not in rest: cmd += ['--save', '-']
p = subprocess.run(cmd + rest, cwd=D, stderr=subprocess.PIPE, stdout=subprocess.DEVNULL)
log = p.stderr.decode('utf-8', 'replace'); open(out + '/log.txt', 'w', encoding='utf-8').write(log)
for l in log.splitlines():
    if re.search(r'FATAL|not emul|BUP|cannot|STALL|unknown|state: no', l): print(l[:220])
m = re.search(r'state: VBlank (\d+) to', log)
if m: open(R + '/build/st/%s.txt' % dst, 'w').write(m[1])
print('exit', p.returncode, 'state', m[1] if m else None)
ims = [(s, out + '/gpu-%d.png' % s) for s in shots if os.path.exists(out + '/gpu-%d.png' % s)]
if ims:
    c = 5; w, h = 320, 240
    sheet = Image.new('RGB', (c * w, (len(ims) + c - 1) // c * (h + 12)))
    d = ImageDraw.Draw(sheet)
    for i, (s, f) in enumerate(ims):
        x, y = i % c * w, i // c * (h + 12)
        sheet.paste(Image.open(f).convert('RGB').resize((w, h)), (x, y)); d.text((x + 2, y + h), '+%d' % (s - at), fill=(255, 255, 0))
    sheet.save(R + '/build/play/%s.png' % dst)
