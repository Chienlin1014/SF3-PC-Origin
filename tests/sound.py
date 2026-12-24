"""The sound of loud spells and quiet scenes, an earlier program against this one.   python tests/sound.py OLD.exe [all 123P]
What passed full scale was cut flat, which crackles; now it must not be, and there
must be no click that was not there before. Calm parts differ too: samples played backwards are joined rightly now, and a
voice that is cut off dies away in a millisecond."""
import os, subprocess, sys, tempfile, wave
from concurrent.futures import ThreadPoolExecutor
import numpy as np
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/'); D = open(R + '/build/discs.txt', encoding='utf8').read().strip()
T = tempfile.mkdtemp(prefix='sf3sound').replace('\\', '/'); OLD = sys.argv[1]; NEW = R + '/build/native/native.exe'
K = {'1': ('1m', 0x0602BA9A, 0x06032020, 0), '2': ('2m', 0x0602D5D6, 0x06033260, 20), '3': ('gr', 0x0602DCCA, 0x06033BE0, 31), 'P': ('Ph', 0x0602DD7A, 0x060332C0, 1)}
at = lambda st: int(open(R + '/build/st/%s.txt' % st).read())
def record(exe, name, k, st, n, keys='', write=''):
    a = at(st); f = T + '/' + name + '.wav'
    ev = ','.join('%d:%s,%d:' % (a + int(t), x.split('@')[0], a + int(t) + int((x + '@6').split('@')[1])) for t, x in (e.split(':') for e in keys.split()))
    p = subprocess.run([exe, '--game', R + '/build/native/games/sc%sjp.sf3' % k.lower(), '--cue', 'SHINING_FORCE_3_%s.CUE' % k, '--headless', '--out', T, '--clock', '1998-09-23T12:00:00', '--vblanks', str(a + n),
                        '--input', ev or '0:', '--save', '-', '--state-in', R + '/build/st/%s.state' % st, '--wav', f, *(['--write', write] if write else [])], cwd=D, capture_output=True)
    x = np.frombuffer(wave.open(f).readframes(1 << 28), '<i2').reshape(-1, 2) / 32768; os.remove(f)
    return x, p.returncode
def flat(x, top): return int((np.abs(x).max(1) >= top).sum())           # samples at the very top
def spell(k, s, l):
    st, tab, tb, who = K[k]; a = at(st) + 1
    keys = {'3': '10:A 60:RIGHT@16 100:C 150:C 210:C 290:C 370:C', 'P': '20:RIGHT@16 60:C 120:C 180:C 250:C 330:C'}.get(k, '40:RIGHT@16 80:C 140:C 200:C 270:C 340:C 410:C')
    return k, st, 1300, keys, '%d:%08X=0055,%d:%08X=%02X%02X' % (a, tb + 176 * who + 48, a, tab + 6 * 24, s, l)
def one(j):
    name, a = j
    (x, cx), (y, cy) = record(OLD, name + 'o', *a), record(NEW, name + 'n', *a)
    y = y[220:]; n = min(len(x), len(y)); x, y = x[:n], y[:n]             # the limiter looks 5 ms ahead
    w = 4410; q = [(x[i:i + w], y[i:i + w]) for i in range(0, n - w, w)]
    calm = [np.abs(b - c).max() for i, (b, c) in enumerate(q) if all(np.abs(x[max(0, w * (i - 10)):w * (i + 2)]).max(1) < .8)]
    def d(z):                                                              # jumps far beyond what is usual around them: clicks
        c = np.abs(np.diff(z, 2, axis=0)).max(1); k = c[:len(c) // 50 * 50].reshape(-1, 50).max(1); u = np.median(np.lib.stride_tricks.sliding_window_view(k, 21), 1); k = k[10:-10]
        return [(i + 10, k[i]) for i in np.where((k > .05) & (k > 5 * u))[0]], c[:len(c) // 50 * 50].reshape(-1, 50).max(1)
    (co, ko), (cn, kn) = d(x), d(y)
    fresh = [round(i * 50 / 44100, 2) for i, v in cn if v > 1.3 * ko[max(0, i - 4):i + 5].max()]       # sharper than anything there before
    return name, 'cut before %6d now %d' % (flat(x, 27646 / 32768), flat(y, .9999)), 'loudest %.2f -> %.2f' % (np.abs(x).max(), np.abs(y).max()), 'clicks %d -> %d, new ones at %s' % (len(co), len(cn), fresh), \
        'calm parts differ by %.1f of 32768 at most' % (max(calm) * 32768) if calm else '', 'exit', cx, cy
if __name__ == '__main__':
    L = [('%s-%d-%d' % (k, s, l), spell(k, s, l)) for k, s, l in ([(k, s, l) for k in sys.argv[3] for s in range(1, 25) for l in (1, 2, 3, 4)] if 'all' in sys.argv else
         [('1', 6, 1), ('1', 3, 3), ('1', 1, 1), ('2', 6, 1), ('2', 3, 4), ('3', 6, 1), ('3', 16, 2), ('P', 6, 2), ('P', 9, 1)])]
    if 'all' not in sys.argv: L += [(s, (s[0], s, 1200)) for s in ('1c', '1t', '2f', '2d', '3t', '3w', 'Pw')]
    with ThreadPoolExecutor(3 if "all" in sys.argv else 5) as e:
        for r in e.map(one, L): print(*r, flush=True)
