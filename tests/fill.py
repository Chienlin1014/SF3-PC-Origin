"""Attack scenes without their black bars (the setting 攻擊畫面填滿):  python tests/fill.py [OTHER.exe]
In attack scenes of the four discs --fill 1 leaves no black line, and the band the original shows stays (but for
a dot here and there in the textures of polygons that cross its edge); battle maps, towns and ships do not change at all. Off, all of it is what OTHER.exe (one from before) draws."""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from PIL import Image
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
D = open(R + '/build/discs.txt', encoding='utf8').read().strip()
HERB = '40:RIGHT@16 80:C 140:C 200:C 270:C 340:C 410:C'
# disc, state, keys, fields after it, the band's first line in an attack scene (0: not one), the CPU's percent
JOBS = [('1', '1m', HERB, range(400, 720, 40), 24, 300), ('2', '2m', HERB, range(400, 680, 40), 36, 300), ('2', '2f', '', range(220, 420, 40), 36, 100),
        ('P', 'Ph', '20:RIGHT@16 60:C 120:C 180:C 250:C 330:C', range(360, 680, 40), 44, 300), ('3', 'gr', '10:A 60:RIGHT@16 100:C 150:C 210:C 290:C 370:C', range(410, 730, 40), 44, 300),
        ('1', '1m', '', range(20, 80, 20), 0, 300), ('2', '2m', '', range(20, 80, 20), 0, 100), ('3', 'h', '', range(20, 80, 20), 0, 300), ('P', 'Ph', '', range(20, 80, 20), 0, 300),
        ('1', '1t', '', range(20, 80, 20), 0, 300), ('2', '2t', '', range(20, 80, 20), 0, 300), ('3', '3t', '', range(20, 80, 20), 0, 300), ('3', '3sea', '', range(20, 80, 20), 0, 300)]
def run(i, tag, exe, more):
    disc, st, keys, shots, _, cpu = JOBS[i]
    at = int(open(R + '/build/st/%s.txt' % st).read()); out = R + '/build/play/fill_%d_%s' % (i, tag); os.makedirs(out, exist_ok=True)
    ev = []
    for s in keys.split():
        t, k = s.split(':'); k, _, h = k.partition('@'); ev += ['%d:%s' % (at + int(t), k), '%d:' % (at + int(t) + int(h or 6))]
    files = [out + '/gpu-%d.png' % (at + n) for n in shots]
    for f in files:
        if os.path.exists(f): os.remove(f)
    p = subprocess.run([exe, '--game', R + '/build/native/games/sc%sjp.sf3' % disc.lower(), '--cue', 'SHINING_FORCE_3_%s.CUE' % disc, '--headless', '--out', out, '--clock', '1998-09-23T12:00:00', '--save', '-',
                        '--state-in', R + '/build/st/%s.state' % st, '--vblanks', str(at + shots[-1] + 3), '--input', ','.join(ev) or '0:', '--shot', ','.join(str(at + n) for n in shots),
                        '--gpu-shots', '2', '--wide', '54', '--cpu', str(cpu), *more], cwd=D, stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
    if p.returncode: sys.exit('%s %s: exit %d' % (st, tag, p.returncode))
    return [np.asarray(Image.open(f).convert('RGB')).astype(int) for f in files]
new = R + '/build/native/native.exe'; old = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else None
with ThreadPoolExecutor(6) as p:
    want = [(i, t, e, m) for i in range(len(JOBS)) for t, e, m in [('off', new, ['--fill', '0']), ('on', new, ['--fill', '1'])] + ([('old', old, [])] if old else [])]
    got = dict(zip([(i, t) for i, t, _, _ in want], p.map(lambda a: run(*a), want)))
bad = 0
for i, (disc, st, _, shots, top, _) in enumerate(JOBS):
    off, on, said, lit = got[i, 'off'], got[i, 'on'], [], 0
    if old: said += ['+%d: off is not as before' % n for n, a, b in zip(shots, off, got[i, 'old']) if (a != b).any()]
    for n, a, b in zip(shots, off, on):
        if not top:
            if (a != b).any(): said.append('+%d: changed' % n)
            continue
        t = top * 2; u = 480 - t
        if a[:t, :200].max() > 0 or a[t:u].max(axis=(1, 2)).mean() < 60: continue      # not there yet, or fading
        lit += 1
        moved = (a[t:u] != b[t:u]).any(axis=2).mean()      # a polygon across the band's edge is cut in another way now, and its texture's dots fall a little differently
        if moved > 0.015: said.append('+%d: %.1f %% of the band itself changed' % (n, moved * 100))
        black = int((b.max(axis=(1, 2)) < 16).sum())
        if black: said.append('+%d: %d black lines' % (n, black))
    if top and lit < 3: said.append('only %d pictures of an attack scene' % lit)
    bad += bool(said)
    print(disc, st, 'attack scene, %d pictures' % lit if top else 'elsewhere', '; '.join(said) or 'ok')
print('fill: ' + ('%d of %d wrong' % (bad, len(JOBS)) if bad else 'ok')); sys.exit(bad > 0)
