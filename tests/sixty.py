"""Pictures in between, measured.   python -X utf8 tests/sixty.py [scene ...] [--cpu 100|300] [--worst N] [--torn N] [--keep DIRECTORY]
Of three pictures A, B, C of the game's the one halfway from A to C is made and held against B, the real one: the error (mean of
0-255 a colour) beside that of showing A again. That is twice as far as in play. even, ratio: only where it moved on as it had, for
halfway to C cannot be B where something starts, stops or turns dark. --worst: a sheet of the N worst: A, B, ours, its error x4.
torn: dots a picture in between as it is in play (from B to C) whose colour is nowhere near in either, on average and at most;
--torn: a sheet of the N with the most: B, in between, C, those dots."""
import os, sys, subprocess, tempfile, shutil
from concurrent.futures import ThreadPoolExecutor
from PIL import Image, ImageChops, ImageDraw
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
D = open(R + '/build/discs.txt', encoding='utf8').read().strip()
WALK = '10:UP@60 80:RIGHT@60 150:DOWN@60 220:LEFT@60'
STEP = '10:B 40:RIGHT@60 120:UP@60 190:LEFT@60 260:DOWN@60'      # on the map of a battle: out of the menu first
CAST = '40:RIGHT@16 80:C 140:C 200:C 270:C 340:C 410:C'
TURN = '10:L@70 100:R@110 230:RIGHT@60 300:DOWN@60'
# what: the state, how many fields, the keys
SCENES = {'1 walk': ('1m', 330, STEP), '2 walk': ('2d', 300, WALK), '3 walk': ('gr', 330, STEP), 'P walk': ('Ph', 330, STEP), 'P menu': ('Pw', 300, WALK), '1 talk': ('1w', 300, '20:C 120:C 200:C'),
          '1 turn': ('1m', 370, TURN), '2 turn': ('2m', 370, TURN), '3 turn': ('gr', 370, TURN), 'P turn': ('Ph', 370, TURN),
          '1 town': ('1t', 370, TURN), '2 town': ('2t', 370, TURN), '3 town': ('3w', 370, TURN),
          '1 spell': ('1m', 900, CAST), '2 spell': ('2m', 900, CAST), 'P spell': ('Ph', 900, '20:RIGHT@16 60:C 120:C 180:C 250:C 330:C'), '3 spell': ('gr', 900, CAST), '2 breath': ('2f', 700, ''),
          '1 attack': ('1c', 600, '100:UP@200 400:C 500:C'), '2 attack': ('2c', 600, ' '.join('%d:C' % i for i in range(100, 590, 60))), '3 attack': ('3c', 700, '100:C 200:C 300:C'),
          '3 sea': ('3sea', 300, TURN), '3 battle': ('h', 370, TURN)}
OTHER = {'g': '3', 'h': '3'}
def run(name, out, cpu, *more, keep='', far=0):
    st, n, keys = SCENES[name]; N = '3' if st in ('gr', 'h') else st[0]; a = int(open(R + '/build/st/%s.txt' % st).read())
    os.makedirs(out, exist_ok=True)
    ev = sorted((int(t), k) for t, k in (e.split(':') for e in keys.split()))
    keyed = ','.join('%d:%s,%d:' % (a + t, k.split('@')[0], a + t + int((k + '@6').split('@')[1])) for t, k in ev) or '0:'
    env = {**os.environ, 'SF3_SIXTY_TEST': out, 'SF3_SIXTY_KEEP': keep, 'SF3_FIELDS': out + '/fields.txt'}
    p = subprocess.run([R + '/build/native/native.exe', '--game', R + '/build/native/games/sc%sjp.sf3' % N.lower(), '--cue', 'SHINING_FORCE_3_%s.CUE' % N, '--headless', '--out', out, '--wide', '54',
                        '--clock', '1998-09-23T12:00:00', '--vblanks', str(a + (far or n)), '--input', keyed, '--save', '-', '--cpu', str(cpu), '--gpu-shots', '1', '--sixty', '1', '--state-in', R + '/build/st/%s.state' % st, *more],
                       cwd=D, env=env, stderr=subprocess.PIPE, stdout=subprocess.DEVNULL)
    f = out + '/sixty.txt'
    return p.returncode, [dict(zip(('field', 'why', 'ours', 'again', 'matched', 'joined', 'total', 'us', 'step', 'next', 'torn'), l.rstrip('\n').split('|'))) for l in open(f)] if os.path.exists(f) else [], p.stderr.decode('utf8', 'replace')[-200:]
if __name__ == '__main__':
    args = sys.argv[1:]; opt = {'--cpu': '300', '--worst': '0', '--torn': '0', '--keep': ''}
    for o in opt:
        if o in args: i = args.index(o); opt[o] = args[i + 1]; del args[i:i + 2]
    want = [s for s in SCENES if not args or s in args or s.split()[0] in args or s.split()[1] in args]
    T = opt['--keep'] or tempfile.mkdtemp(prefix='sf3sixty').replace('\\', '/'); T = os.path.abspath(T).replace('\\', '/')
    bad = []; worst = []
    with ThreadPoolExecutor(6) as e:
        J = {s: e.submit(run, s, T + '/' + s.replace(' ', '-'), opt['--cpu']) for s in want}
        print('%-9s %5s %5s %6s %6s %6s %6s %4s %5s %5s %5s %5s %5s %5s  %s' % ('scene', 'pict.', 'ours', 'error', 'again', 'ratio', 'worse', 'even', 'ratio', 'match', 'us', 'most', 'torn', 'most', 'none because'))
        for s in want:
            code, L, said = J[s].result(); M = [l for l in L if not l['why'] and float(l['again']) >= 0]; why = {}
            for l in L:
                if l['why']: why[l['why']] = why.get(l['why'], 0) + 1
            if code or not L: print(s, 'exit', code, said); bad.append(s); continue
            mean = lambda k: sum(float(l[k]) for l in M) / max(1, len(M)); u = sorted(float(l['us']) for l in M) or [0]
            worse = [l for l in M if float(l['ours']) > float(l['again']) * 1.02 + 0.02]
            E = [l for l in M if float(l['again']) > 0.3 and 0.75 < float(l['next']) / float(l['again']) < 1.33]     # it went on as it did: the fair ones
            fair = sum(float(l['ours']) for l in E) / max(0.001, sum(float(l['again']) for l in E))
            tear = [int(l['torn']) for l in L if int(l['torn']) >= 0] or [0]
            print('%-9s %5d %5d %6.2f %6.2f %6.2f %6d %4d %5.2f %4.0f%% %5.0f %5.0f %5.1f %5d  %s' % (s, len(L), len(M), mean('ours'), mean('again'), mean('ours') / max(0.001, mean('again')), len(worse), len(E), fair, 100 * sum(int(l['matched']) for l in M) / max(1, sum(int(l['total']) for l in M)), sum(u) / len(u), u[-1], sum(tear) / len(tear), max(tear), why))
            if opt['--torn'] != '0': worst += [(int(l['torn']), s, l) for l in L if int(l['torn']) > 0]
            if len(E) >= 10 and fair > (0.95 if s == '1 talk' else 0.8): bad.append(s)
            else: worst += [(float(l['ours']) - 0.4 * float(l['again']), s, l) for l in E]
        n = int(opt['--worst']) or int(opt['--torn'])
        if n:
            pick, had = [], {}
            for w, s, l in sorted(worst, key=lambda w: -w[0]):
                near = [f for f in had.get(s, []) if abs(f - int(l['field'])) < 12]
                if not near and len(had.get(s, [])) < max(1, 2 * n // len(want)): pick.append((s, l)); had.setdefault(s, []).append(int(l['field']))
                if len(pick) == n: break
            K = [e.submit(run, s, T + '/' + s.replace(' ', '-'), opt['--cpu'], keep=','.join(map(str, f)), far=max(f) - int(open(R + '/build/st/%s.txt' % SCENES[s][0]).read()) + 3) for s, f in had.items()]
            for k in K: k.result()
            w, h = 428, 224; sheet = Image.new('RGB', (4 * w, len(pick) * (h + 12))); d = ImageDraw.Draw(sheet)
            for i, (s, l) in enumerate(pick):
                p = [Image.open('%s/%s/%s-%s.png' % (T, s.replace(' ', '-'), l['field'], k)).convert('RGB') for k in ('bhco' if opt['--torn'] != '0' else 'abm')]
                if len(p) < 4: p.append(ImageChops.difference(p[1], p[2]).point(lambda v: min(255, v * 4)))
                for k, q in enumerate(p): sheet.paste(q.crop((0, 0, w, h)), (k * w, i * (h + 12)))
                d.text((2, i * (h + 12) + h), '%s field %s: ours %s, A again %s, found %s + %s of %s, torn %s' % (s, l['field'], l['ours'], l['again'], l['matched'], l['joined'], l['total'], l['torn']), fill=(255, 255, 0))
            os.makedirs(R + '/build/play', exist_ok=True); sheet.save(R + '/build/play/sixty.png'); print('build/play/sixty.png')
    if not opt['--keep']: shutil.rmtree(T, ignore_errors=True)
    print('failed:', bad); sys.exit(bool(bad))
