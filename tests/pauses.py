"""The pauses, and the disc in memory.   python tests/pauses.py [same] [pauses]
same: a scene plays to the same end whether the disc is read from its file, from memory, with memory short from the start or
short after 60 MB. pauses: how long the picture stands still (12 fields and more), with the CPU at the Saturn's pace and quicker."""
import os, sys, subprocess, hashlib, tempfile, shutil
from concurrent.futures import ThreadPoolExecutor
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
D = open(R + '/build/discs.txt', encoding='utf8').read().strip()
T = tempfile.mkdtemp(prefix='sf3pause').replace('\\', '/')
CAST = '40:RIGHT@16 80:C 140:C 200:C 270:C 340:C 410:C'
SCENES = {'2f': (700, ''), '1m': (900, CAST), '2m': (900, CAST), 'Ph': (900, '20:RIGHT@16 60:C 120:C 180:C 250:C 330:C'), '3c': (900, '100:C 200:C 300:C'), 'Pw': (1300, ' '.join('%d:C' % i for i in range(60, 1250, 60))), '2c': (700, ' '.join('%d:C' % i for i in range(100, 690, 60))), '1c': (900, '100:UP@200 400:C 500:C')}
def run(st, tag, cpu=100, **env):
    n, keys = SCENES[st]; a = int(open(R + '/build/st/%s.txt' % st).read()); o = T + '/%s-%s' % (st, tag); os.makedirs(o)
    ev = ','.join('%d:%s,%d:' % (a + int(t), k.split('@')[0], a + int(t) + int((k + '@6').split('@')[1])) for t, k in (e.split(':') for e in keys.split())) or '0:'
    p = subprocess.run([R + '/build/native/native.exe', '--game', R + '/build/native/games/sc%sjp.sf3' % st[0].lower(), '--cue', 'SHINING_FORCE_3_%s.CUE' % st[0], '--headless', '--out', o, '--wide', '54',
                        '--clock', '1998-09-23T12:00:00', '--vblanks', str(a + n), '--input', ev, '--save', '-', '--cpu', str(cpu), '--state-in', R + '/build/st/%s.state' % st, '--state-out', o + '/end.state'],
                       cwd=D, stderr=subprocess.PIPE, stdout=subprocess.DEVNULL, env={**os.environ, 'SF3_QUICK': '%d:D' % (a + n - 5), 'SF3_FIELDS': o + '/fields.txt', **env})
    said = [l for l in p.stderr.decode('utf8', 'replace').splitlines() if 'the disc:' in l or 'FATAL' in l]
    L = [l.split() for l in open(o + '/fields.txt').read().splitlines()][1:]; name = [x[3] for x in L]; L = [tuple(map(int, x[:3])) for x in L]; still = []; s = 0
    loads = []; gone = None
    for i in range(1, len(L)):
        if name[i] == '-' != name[i - 1]: gone = i
        elif name[i] != '-' and gone: loads.append(i - gone); gone = None
    for i in range(1, len(L)):
        if L[i][1] != L[i - 1][1]:
            if i - s >= 12: still.append((L[s][0] - a, i - s))
            s = i
    if len(L) - s >= 12: still.append((L[s][0] - a, len(L) - s))
    f = o + '/end.state'
    return p.returncode, hashlib.md5(open(f, 'rb').read()).hexdigest() if os.path.exists(f) else None, still, sum(x[2] for x in L) / len(L) / 1000, max(x[2] for x in L) / 1000, L[-1][1] - L[0][1], said, loads
bad = []; want = sys.argv[1:] or ['same', 'pauses']
with ThreadPoolExecutor(4) as e:
    if 'same' in want:
        kinds = {'file': {}, 'memory': {'SF3_KEEP_DISC': '1'}, 'short': {'SF3_KEEP_DISC': '1', 'SF3_FREE_MB': '900,900,0'}, 'later': {'SF3_KEEP_DISC': '1', 'SF3_FREE_MB': '9000,300,60'}}
        J = {(s, k): e.submit(run, s, k, 100, **v) for s in ('2m', 'Ph', '3c') for k, v in kinds.items()}
        for (s, k), r in J.items():
            r = r.result(); ok = r[0] == 0 and r[1] and r[1] == J[s, 'file'].result()[1]; print(s, k, 'ok' if ok else 'DIFFERENT', r[6]); bad += [] if ok else [(s, k)]
    if 'pauses' in want:
        J = {(s, c): e.submit(run, s, 'cpu%d' % c, c) for s in SCENES for c in (100, 300)}
        for (s, c), r in J.items():
            r = r.result(); print(s, c, 'exit', r[0], 'pictures', r[5], 'still', r[2], '= %.2f s' % (sum(x[1] for x in r[2]) / 60), '| scenes loaded in', r[7], 'fields | us %.1f ms, most %.1f' % (r[3], r[4])); bad += [] if r[0] == 0 else [(s, c)]
shutil.rmtree(T, ignore_errors=True); print('failed:', bad); sys.exit(bool(bad))
