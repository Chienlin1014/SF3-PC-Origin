"""The blue ground of boxes that slide goes with their frame:  python -X utf8 tests/boxes.py [OLD.exe]
On every disc a box slides into an attack scene and out again, with the CPU at 100 and 300 %, 16:9 and 4:3: in every field the ground
(what the picture loses without normal screen 1) has to fill the frame VDP1 drew (its list in the dump) and be nowhere
else, and only the box's lines may differ from OLD.exe (build/native/base.exe, the version before). Pictures without a slide,
and talk boxes that open and close field by field, have to be OLD.exe's."""
import os, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from PIL import Image
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
D = open(R + '/build/discs.txt', encoding='utf8').read().strip()
NEW, OLD = R + '/build/native/native.exe', sys.argv[1] if len(sys.argv) > 1 else R + '/build/native/base.exe'
T = tempfile.mkdtemp(prefix='sf3box').replace('\\', '/')
ITEM = '40:RIGHT 56: 80:C 86: 140:C 146: 200:C 206: 270:C 276: 340:C 346: 410:C 416:'
HIT = '40:C 46: 100:C 106: 160:RIGHT 166: 200:C 206: 260:C 266: 330:C 336: 400:C 406: 470:C 476:'
MASH = ' '.join('%d:C %d:' % (t, t + 6) for t in range(20, 880, 45))
#         disc, state, keys, the field the box begins to slide in with the CPU at 100 %, at 300 %; it goes out 74 later
SLIDES = [('1', '1m', ITEM, (371, 369)), ('2', '2m', ITEM, (399, 394)), ('2', '2f', '', (235, 227)), ('3', 'gr', MASH, (249, 224)), ('P', 'Ph', HIT, (236, 216))]
#         disc, state, keys, fields, step
SAME = [('1', '1c', MASH, (60, 200), 5), ('1', '1t', MASH, (150, 270), 1), ('1', '1w', '', (60, 60), 1), ('1', '1m', '', (60, 60), 1), ('2', '2t', MASH, (820, 870), 1), ('2', '2f', '', (10, 10), 1), ('2', '2w', '', (60, 60), 1), ('1', '1rm', '20:C 26: 70:RIGHT 110: 120:C 126: 180:UP 200: 210:L 240:', (110, 180), 1),
        ('3', 'h', MASH, (300, 420), 2), ('3', '3t', '', (60, 60), 1), ('3', '3w', '', (60, 60), 1), ('3', '3sea', MASH, (690, 760), 2), ('P', 'Pg', MASH, (150, 270), 3), ('P', 'Pw', '', (60, 60), 1)]
TOP, END = 151, 168                          # lines inside the box that slides
at = lambda st: int(open(R + '/build/st/%s.txt' % st).read())

def run(g, st, keys, fields, name, exe, opts, side=54):
    v = at(st); o = '%s/%s' % (T, name); os.makedirs(o); l = ','.join(str(v + f) for f in fields)
    subprocess.run([exe, '--game', R + '/build/native/games/sc%sjp.sf3' % g.lower(), '--cue', 'SHINING_FORCE_3_%s.CUE' % g, '--headless', '--out', o, '--clock', '1998-09-23T12:00:00', '--vblanks', str(v + fields[-1] + 3),
                    '--input', ','.join('%d:%s' % (v + int(k.split(':')[0]), k.split(':')[1]) for k in keys.split()) or '0:', '--shot', l, '--gpu-shots', '1', '--wide', str(side), '--state-in', R + '/build/st/%s.state' % st, '--save', '-',
                    *opts, *(['--dump', l] if name.endswith('new') else [])], cwd=D, stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL, env=dict(os.environ, SF3_FIELDS=o + '/fields.txt'))
    return o

def picture(o, n):
    with Image.open('%s/gpu-%d.png' % (o, n)) as i: return np.asarray(i.convert('RGB')).astype(int)

def frame_of(o, n):
    """Where the list in VDP1's memory at this field's end, the next to be drawn, has the sliding box's frame: first and last column of its inside."""
    with open('%s/dump-%d.bin' % (o, n), 'rb') as f: m = f.read(0x80000)
    w = lambda a: m[a] << 8 | m[a + 1]
    s = lambda a: ((w(a) & 0x1FFF) ^ 0x1000) - 0x1000
    a, back, local, bars = 0, None, (0, 0), []
    for _ in range(5000):
        c = w(a)
        if c & 0x8000: break
        if not c & 0x4000:
            if c & 15 == 10: local = s(a + 12), s(a + 14)
            elif c & 15 == 2 and w(a + 6) == 0x20E0 and w(a + 10) == 0x0108: bars.append((s(a + 12) + local[0], s(a + 14) + local[1], s(a + 20) + local[0], s(a + 22) + local[1]))
        j, nx = c >> 12 & 3, a + 32
        if j == 1: nx = w(a + 2) * 8
        elif j == 2:
            if back is None: back = a + 32
            nx = w(a + 2) * 8
        elif j == 3 and back is not None: nx, back = back, None
        a = nx & 0x7FFFF
    for p, q in zip(bars, bars[1:]):         # the bars to the left and right of it
        if (p[1], p[3], q[1], q[3]) == (TOP, END) * 2 and p[2] < q[0]: return p[2], q[0]
    return None

def slide(case, cpu, side):
    g, st, keys, a = case; a = a[cpu > 100]; v = at(st); fields = [*range(a - 8, a + 18), *range(a + 70, a + 90)]
    new, bare, old, oldbare = (run(g, st, keys, fields, '%s-%d-%d-%s' % (st, cpu, side, n), e, ['--cpu', str(cpu), *(['--gpu-hide', '2'] if 'bare' in n else [])], side) for n, e in (('new', NEW), ('bare', NEW), ('old', OLD), ('oldbare', OLD)))
    change = {int(l.split()[0]): int(l.split()[1]) for l in open(new + '/fields.txt')}
    bad, lists, seen, places, before = [], [], 0, set(), 0
    for f in fields[1:]:
        k = v + f
        if f - 1 not in fields: lists = []; continue
        if change[k] != change[k - 1]: lists = (lists + [frame_of(new, k - 1)])[-2:]   # drawn from now on, shown from the next change
        if len(lists) < 2: continue
        fr = lists[0]; p, q = picture(new, k), picture(old, k)
        def apart(p, b):
            """How the ground and the frame disagree."""
            ground = np.flatnonzero((p != b).any(2)[TOP + 2:END - 1].sum(0) > 2) - side
            lo, hi = (max(fr[0] - 1, -side), min(fr[1] + 1, 319 + side)) if fr else (0, -1)
            if lo > hi: return 'ground %d-%d without a frame' % (ground.min(), ground.max()) if len(ground) else ''
            if not len(ground): return 'frame %d-%d without ground' % fr if hi - lo > 8 else ''
            return '' if lo <= ground.min() <= lo + 8 and hi - 8 <= ground.max() <= hi else 'ground %d-%d, frame %d-%d' % (ground.min(), ground.max(), *fr)      # what is black already does not change
        said = apart(p, picture(bare, k)); seen += 1; places.add(fr); before += bool(apart(q, picture(oldbare, k)))
        if said: bad.append('%d: %s' % (f, said))
        d = np.flatnonzero((p != q).any(2).any(1))
        if len(d) and (d[0] < TOP - 1 or d[-1] > END + 1): bad.append('%d: lines %d-%d are not the old ones' % (f, d[0], d[-1]))
    if len(places) < 4: bad.append('no slide seen')
    if not before: bad.append('the old version was not wrong: is anything measured?')
    return '%d fields, frame at %d places, apart before in %d  ' % (seen, len(places), before) + ('NOT OK (%d): ' % len(bad) + '; '.join(bad[:4]) if bad else 'ok')

def same(case):
    g, st, keys, (a, b), step = case; v = at(st); fields = range(a, b + 1, step)
    new, old = (run(g, st, keys, fields, 's-%s-%d-%s' % (st, a, n), e, []) for n, e in (('n', NEW), ('o', OLD)))
    bad = [f for f in fields if not np.array_equal(picture(new, v + f), picture(old, v + f))]
    return '%d pictures  ' % len(fields) + ('NOT OK: other than before in fields %s' % bad[:12] if bad else 'ok')

if __name__ == '__main__':
    try:
        with ThreadPoolExecutor(6) as e:
            jobs = [('%s %-4s slide, CPU %d %%, %s' % (*c[:2], n, '16:9' if w else '4:3'), e.submit(slide, c, n, w)) for c in SLIDES for n, w in ((100, 54), (300, 54), (300, 0))] + [('%s %-4s as before' % c[:2], e.submit(same, c)) for c in SAME]
            said = [(n, j.result()) for n, j in jobs]
    finally: shutil.rmtree(T, ignore_errors=True)
    for n, s in said: print(n.ljust(30), s)
    sys.exit(any(not s.endswith('ok') for _, s in said))
