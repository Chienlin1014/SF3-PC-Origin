"""The quick save (F1, F2).   python tests/quick.py [STATE ...]
From each state of build/st the game is saved, plays on, goes back and plays on again: everything the machine holds must be
the same at the same field, and so must the pictures. Then the save is loaded into another scene of the same disc."""
import os, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from PIL import Image, ImageChops
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
D = open(R + '/build/discs.txt', encoding='utf8').read().strip()
T = tempfile.mkdtemp(prefix='sf3quick').replace('\\', '/')
at = lambda st: int(open(R + '/build/st/%s.txt' % st).read())
def run(st, name, quick, last, shots=(), keys=''):
    n = st[0]; v = at(st); o = T + '/' + name; os.makedirs(o, exist_ok=True)
    g = {'P': 'P', 'K': '1', 'L': '2'}.get(n, n)
    p = subprocess.run([R + '/build/native/native.exe', '--game', R + '/build/native/games/sc%sjp.sf3' % g.lower(), '--cue', 'SHINING_FORCE_3_%s.CUE' % g, '--headless', '--out', o,
                        '--clock', '1998-09-23T12:00:00', '--vblanks', str(last), '--input', keys or '0:', '--gpu-shots', '3', '--shot', ','.join(map(str, shots)) or '0',
                        '--state-in', R + '/build/st/%s.state' % st, '--state-out', o + '/#.state', '--save', T + '/%s/own.bup' % st],
                       cwd=D, stderr=subprocess.PIPE, stdout=subprocess.DEVNULL, env={**os.environ, 'SF3_QUICK': quick})
    return o, p.stderr.decode('utf8', 'replace')
def parts(f):
    b = open(f, 'rb').read(); i = 12; r = {}
    while i < len(b):
        n = b[i]; name = b[i + 1:i + 1 + n].decode(); i += 1 + n; s = int.from_bytes(b[i:i + 8], 'little'); i += 8; r[name] = b[i:i + s]; i += s
    return r
def one(st):
    v = at(st); s = v + 60; shots = [s + k for k in (2, 6, 12, 299)]
    os.makedirs(T + '/' + st)
    a, la = run(st, st + '-a', '%d:S %d:D' % (s, s + 300), s + 310, shots)
    b, lb = run(st, st + '-b', '%d:S %d:D %d:L %d:D' % (s, s + 300, s + 400, s + 300), s + 420, shots)
    said = [l for l in lb.splitlines() if 'quick' in l or 'FATAL' in l or 'STALL' in l]
    try: x, y, z = parts(a + '/0.state'), parts(b + '/0.state'), parts(b + '/1.state')
    except OSError: return st, 'NO DUMP', said
    diff = [k for k in x if x[k] != y[k]], [k for k in x if y[k] != z[k]]
    pics = []
    for k in shots:
        p, q = (Image.open(o + '/gpu-%d.png' % k).convert('RGB') for o in (a, b)); d = ImageChops.difference(p, q)
        pics.append(sum(1 for t in d.convert('L').tobytes() if t))
    return st, 'ok' if diff == ([], []) else diff, 'dots that differ', pics, *([] if diff == ([], []) and not any('FATAL' in l for l in said) else said)
if __name__ == '__main__':
    todo = sys.argv[1:] or [f[:-4] for f in sorted(os.listdir(R + '/build/st')) if f.endswith('.txt') and f[0] in '123P']
    with ThreadPoolExecutor(3) as e:
        for r in e.map(one, todo): print(*r, flush=True)
    print(T)
