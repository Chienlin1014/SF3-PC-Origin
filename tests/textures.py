"""The setting 貼圖 (textures of 3D models and of the ground in perspective: --texture 0 the original's, 1 smooth, 2 redrawn):  python -X utf8 tests/textures.py [OLD.exe]
On every disc an attack scene, a map and a town or menu: 0 gives the same pictures as version 1.9.0 (build/native/native190.exe,
or OLD.exe, or the environment's SF3_OLD), 1 and 2 change them only where the game's own lists have faces of 3D models or the rotation
screen shows, with nothing flat in front, never in a menu (its rotation screen is flat), and two runs agree."""
import os, shutil, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
D = open(R + '/build/discs.txt', encoding='utf8').read().strip()
OLD = sys.argv[1] if len(sys.argv) > 1 else os.environ.get('SF3_OLD', R + '/build/native/native190.exe')
T = tempfile.mkdtemp(prefix='sf3tex').replace('\\', '/')
S = 2                                        # dots of the output for one of the Saturn's
MASH = ' '.join('%d:C %d:' % (t, t + 6) for t in range(5, 200, 40))
STRIKE = '40:RIGHT 56: ' + ' '.join('%d:C %d:' % (t, t + 6) for t in (80, 140, 200, 270, 340, 410))
#        disc, state, keys, field, what
CASES = [('1', '1m', MASH, 210, 'attack'), ('1', '1m', STRIKE, 520, 'attack'), ('1', '1m', '', 60, 'map'), ('1', '1c', '', 60, 'town'), ('1', '1w', '', 60, 'menu'),
         ('2', '2m', MASH, 180, 'attack'), ('2', '2m', STRIKE, 520, 'attack'), ('2', '2f', '', 10, 'map'), ('2', '2c', '', 60, 'town'), ('2', '2w', '', 60, 'menu'),
         ('3', 'gr', STRIKE, 430, 'attack'), ('3', 'gr', '', 60, 'map'), ('3', 'h', '', 60, 'town'), ('3', '3sea', '', 60, 'map'), ('3', '3w', '', 60, 'menu'),
         ('P', 'Ph', MASH, 180, 'attack'), ('P', 'Ph', STRIKE, 430, 'attack'), ('P', 'Pg', '', 60, 'map'), ('P', 'Pw', '', 60, 'menu')]
at = lambda st: int(open(R + '/build/st/%s.txt' % st).read())

def run(case, name, exe, opts):
    g, st, keys, f, _ = case; v = at(st); o = '%s/%s-%d-%s' % (T, st, f, name); os.makedirs(o)
    subprocess.run([exe, '--game', R + '/build/native/games/sc%sjp.sf3' % g.lower(), '--cue', 'SHINING_FORCE_3_%s.CUE' % g, '--headless', '--out', o, '--clock', '1998-09-23T12:00:00', '--vblanks', str(v + f + 3),
                    '--input', ','.join('%d:%s' % (v + int(k.split(':')[0]), k.split(':')[1]) for k in keys.split()) or '0:', '--shot', str(v + f), '--gpu-shots', str(S), '--state-in', R + '/build/st/%s.state' % st, '--save', '-', *opts],
                   cwd=D, stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
    p = o + '/gpu-%d.png' % (v + f)
    return np.asarray(Image.open(p).convert('RGB')).astype(int) if os.path.exists(p) else None

def commands(v):
    w = lambda a: struct.unpack_from('>H', v, a & 0x7FFFE)[0]
    s = lambda x: (x & 0x1FFF) - (x & 0x1000) * 2
    a, back, local = 0, None, (0, 0)
    for _ in range(5000):
        c = w(a)
        if c & 0x8000: break
        if not c & 0x4000:
            p = [(s(w(a + 12 + i * 4)), s(w(a + 14 + i * 4))) for i in range(4)]
            if c & 15 == 10: local = p[0]
            z = w(a + 10)
            yield c >> 4 & 3, c & 15, w(a + 4), w(a + 6), w(a + 8) * 8, (z >> 8 & 63) * 8, z & 255, [(x + local[0], y + local[1]) for x, y in p]
        j, nx = c >> 12 & 3, a + 32
        if j == 1: nx = w(a + 2) * 8
        elif j == 2:
            if back is None: back = a + 32
            nx = w(a + 2) * 8
        elif j == 3 and back is not None: nx, back = back, None
        a = nx & 0x7FFFF

def places(v, h, w):
    """Where a list has faces of models, and where the front is a dot of something flat that lets nothing through."""
    solid = np.zeros((h, w), bool); flat = np.zeros((h, w), bool)
    for flip, op, mode, colour, tex, cw, ch, p in commands(v):
        if op > 7: continue
        (ax, ay), (bx, by), (cx, cy), (dx, dy) = p
        rgb = mode >> 3 & 7 == 5
        upright = op in (2, 3) and ax == dx and bx == cx and ay == by and cy == dy
        model = op in (2, 3) and rgb and (mode & 0x1004 or not upright) or op == 4 and mode & 4 and colour & 0x8000
        if model or not (upright and bx - ax == cw - 1 and cy - ay == ch - 1 and not flip and not mode & 0x8507 and mode >> 3 & 7 in (0, 1, 4, 5)):
            im = Image.new('1', (w, h)); q = [((x + .5) * S, (y + .5) * S) for x, y in (p if op > 1 else p[:2])]
            if op > 1:
                ImageDraw.Draw(im).polygon(q, fill=1)
                ImageDraw.Draw(im).line(q + q[:2], fill=1, width=S * 3)     # half a dot over at each edge
                for x, y in q: ImageDraw.Draw(im).rectangle((x - S * 1.5, y - S * 1.5, x + S * 1.5, y + S * 1.5), fill=1)
            im = np.asarray(im)
            flat &= ~im
            if model: solid |= im
            continue
        n = cw * ch; f = mode >> 3 & 7
        if tex + n * 2 > 0x80000: continue
        if f < 2: t = np.frombuffer(v, np.uint8, n // 2, tex); t = np.stack([t >> 4, t & 15], 1).ravel(); end = 15
        elif f == 4: t = np.frombuffer(v, np.uint8, n, tex); end = 255
        else: t = np.frombuffer(v, '>u2', n, tex); end = 0x7FFF
        t = t.reshape(ch, cw); dots = (t != 0) | bool(mode & 0x40)
        if not mode & 0x80: dots &= (t != end) & ((t == end).cumsum(1) < 2)     # the second end code ends a row
        dots = dots.repeat(S, 0).repeat(S, 1)
        x, y = ax * S, ay * S; x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + cw * S, w), min(y + ch * S, h)
        if x0 < x1 and y0 < y1: flat[y0:y1, x0:x1] |= dots[y0 - y:y1 - y, x0 - x:x1 - x]
    return solid, flat

def check(case, r):
    g, st, keys, f, what = case; v = at(st); a, n0, n1, n2, again, bare = r; bad = []
    if any(x is None for x in r[1:]): return 'NO PICTURE'
    if a is None: bad.append('no picture of the old version')
    elif not np.array_equal(a, n0): bad.append('0 is not the old picture: %d dots' % (a != n0).any(2).sum())
    if not np.array_equal(n2, again): bad.append('two runs differ')
    h, w = n0.shape[:2]; solid = np.zeros((h, w), bool); flat = np.ones((h, w), bool)
    for k in range(f - 5, f + 1):            # the list on show is one of the last
        s, l = places(open('%s/%s-%d-0/dump-%d.bin' % (T, st, f, v + k), 'rb').read()[:0x80000], h, w)
        solid |= s; flat &= l
    # where the rotation screen shows: the picture without it differs there, or a few dots off (black on black)
    turned = np.asarray(Image.fromarray(((bare != n0).any(2) * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(8 * S + 1))) > 0
    solid |= turned; through = (bare != n0).any(2); flat &= ~(np.asarray(Image.fromarray((through * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(2 * S + 1))) > 0)     # a flat dot half transparent, or a shadow, shows the ground
    said = ['ground %4.1f%%' % (100 * through.mean())]
    for n, p in ((1, n1), (2, n2)):
        d = (p != n0).any(2); said.append('%d changes %4.1f%%' % (n, 100 * d.mean()))
        if (d & ~solid).any(): bad.append('%d changes %d dots where no model or ground is' % (n, (d & ~solid).sum()))
        if (d & flat).any(): bad.append('%d changes %d dots of flat pictures' % (n, (d & flat).sum()))
        if what == 'attack' and d.mean() < 0.05: bad.append('%d changes nothing' % n)
        if what == 'menu' and d.any(): bad.append('%d changes a menu' % n)
    return '%s; flat %4.1f%%  %s' % (', '.join(said), 100 * flat.mean(), 'NOT OK: ' + '; '.join(bad) if bad else 'ok')

if __name__ == '__main__':
    new = R + '/build/native/native.exe'
    try:
        with ThreadPoolExecutor(6) as e:
            jobs = [[e.submit(run, c, 'old', OLD, [])] + [e.submit(run, c, n, new, ['--texture', n[0], *(['--dump', ','.join(str(at(c[1]) + k) for k in range(c[3] - 5, c[3] + 1))] if n == '0' else [])]) for n in ('0', '1', '2', '2b')] + [e.submit(run, c, 'bare', new, ['--gpu-hide', '30'])] for c in CASES]
            said = [check(c, [x.result() for x in j]) for c, j in zip(CASES, jobs)]
    finally: shutil.rmtree(T, ignore_errors=True)
    for c, s in zip(CASES, said): print(c[0], '%-3s %-6s' % (c[1], c[4]), s)
    sys.exit(any(not s.endswith('ok') for s in said))
