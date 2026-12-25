"""The speeds, on all four discs.   python tests/speed.py [turns] [hero] [same] [pads] [old OTHER.exe]   (about a minute; needs build/st)
turns: with 敵方回合加速 whose turn it is and how fast it goes, against what the pictures showed; and right after a quick save is loaded.
hero: a hero without HP slows the enemies down only if he takes part in the battle.
same: at 3x, and with quick enemies, the game goes the way it goes at 1x: the same pictures at the same fields, the same people
in the same places with the same HP. (Sound is slower against the game then: where the game waits for it, it may be a little later.)
pads: a tap is one press and one step at 3x too, and a button held counts again after the same time as at 1x.
old: at 1x with the option off the whole machine is, byte for byte, what an earlier program leaves (which needs games/ and lang/ beside it)."""
import hashlib, os, shutil, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
D = open(R + '/build/discs.txt', encoding='utf8').read().strip()
T = tempfile.mkdtemp(prefix='sf3speed').replace('\\', '/')
EXE = R + '/build/native/native.exe'
# the state of a battle, where the disc has its party's table and the count of a held button (1ST.BIN), and keys that make the hero attack
BATTLE = {'1m': (0x06032020, 0x0601FA14, '40:RIGHT@16 80:C 140:C 200:C 270:C 340:C 410:C'), '2m': (0x06033260, 0x06021470, '40:RIGHT@16 80:C 140:C 200:C 270:C 340:C 410:C'),
          'gr': (0x06033BE0, 0x060214B8, '20:RIGHT@80 200:C 300:C 400:C 500:C 700:C 900:C'), 'Ph': (0x060332C0, 0x0602148C, '20:RIGHT@16 60:C 120:C 180:C 250:C 330:C')}
TALK = {'1c': '100:UP@200 400:C 500:C', '2c': ' '.join('%d:C' % i for i in range(100, 690, 60)), '3c': '100:C 200:C 300:C', 'Pw': ' '.join('%d:C' % i for i in range(60, 880, 60))}
at = lambda st: int(open(R + '/build/st/%s.txt' % st).read())
def run(st, tag, n, keys, *opts, exe=EXE, quick='', shots=()):
    a = at(st); g = st[0] if st[0] in '12P' else '3'; o = T + '/%s-%s' % (st, tag); os.makedirs(o); ev = []
    for k in keys.split(): t, k = k.split(':'); k, _, h = k.partition('@'); ev += [(int(t), k), (int(t) + int(h or 6), '')]
    p = subprocess.run([exe, '--game', os.path.dirname(exe) + '/games/sc%sjp.sf3' % g.lower(), '--cue', 'SHINING_FORCE_3_%s.CUE' % g, '--headless', '--out', o, '--clock', '1998-09-23T12:00:00', '--vblanks', str(a + n + 6),
                        '--input', ','.join('%d:%s' % (a + t, k) for t, k in sorted(ev, key=lambda e: e[0])) or '0:', '--save', '-', '--state-in', R + '/build/st/%s.state' % st, '--state-out', o + '/#.state',
                        *(['--shot', ','.join(str(a + t) for t in shots), '--gpu-shots', '1'] if shots else []), *opts],
                       cwd=D, stderr=subprocess.PIPE, stdout=subprocess.DEVNULL, env={**os.environ, 'SF3_FIELDS': o + '/fields.txt', 'SF3_QUICK': ' '.join('%d:%s' % (a + int(t), w) for t, w in (q.split(':') for q in quick.split()))})
    if p.returncode or b'FATAL' in p.stderr: raise SystemExit('%s %s: exit %d\n%s' % (st, tag, p.returncode, p.stderr.decode('utf8', 'replace')[-600:]))
    # by field: pictures made, speed, whose turn
    return o, [(int(x[0]) - a, int(x[1]), int(x[4]), int(x[5])) for x in (l.split() for l in open(o + '/fields.txt')) if len(x) > 6]
def core(f):                                                     # the work memory at 0x06000000 out of a dump
    b = open(f, 'rb').read(); i = 12
    while i < len(b):
        n = b[i]; s = struct.unpack_from('<Q', b, i + 1 + n)[0]
        if b[i + 1:i + 1 + n] == b'core': return b[i + 9 + n + 0x100000:i + 9 + n + 0x200000]
        i += 9 + n + s
def units(m, base):                                              # everybody's place and HP
    return [m[base - 0x8140 * (u >= 0x80) + u * 0xB0 - 0x06000000:][:0xB0] for u in [*range(60), *range(0x80, 0xBC)]]
def said(rows):                                                  # 0 81* 82* : unit 0 as ever, then 81 and 82 faster
    r = []
    for t, _, s, w in rows:
        if t > 4 and w >= 0 and (not r or r[-1][0] != w): r.append([w, 0, 0])
        if t > 4 and w >= 0: r[-1][1 + (s > 100)] += 1
    return ' '.join('%X%s' % (w, '*' if b > a else '') for w, a, b in r)

# checked by eye, with the names on the status window (white the player's, green who fights for them, red the foes); 3B is played by the computer
TURNS = {'1m': '0 81* 82* 83* 84* 80*', '2m': '14 83* 8E* 87* 88* 80* 91* 81* 82* 89* 8D* 84*', 'gr': '1F 81* 80* 2A', 'Ph': '1 7 1F E 6 1E 26 3B 81* 80*'}
def turns(st, e):
    base, _, keys = BATTLE[st]; bad = []; n = 1900
    if st == 'Ph': n = 2300; keys += ''.join(' %d:C' % t for t in range(900, n, 60))      # the party comes first there
    jobs = [e.submit(run, st, 'turns', n, keys, '--enemy-speed', '300', quick='30:S %d:D' % (n - 400)), e.submit(run, st, 'both', 1200, keys, '--speed', '150', '--enemy-speed', '200')]
    o, rows = jobs[0].result(); got = said(rows)
    if got != TURNS.get(st): bad.append('turns')
    # what the game has in its memory, read here on its own: enemies are those of sides 1 to 5, the others never go faster
    m = core(o + '/%d.state' % (len([f for f in os.listdir(o) if f.endswith('.state')]) - 1)); side = lambda u: m[base - 0x8140 * (u >= 0x80) + u * 0xB0 + 0x97 - 0x06000000]
    if any(s > 100 and w >= 0 and not 1 <= side(w) <= 5 and rows[i - 1][3] == w for i, (t, _, s, w) in enumerate(rows) if i): bad.append('a friend is hurried')
    both = {s for t, _, s, w in jobs[1].result()[1] if t > 30}
    if both - {100, 150, 200}: bad.append('speeds %s' % both)
    # an enemy's turn, and then a save from the hero's own
    foe = next(t for i, (t, _, s, w) in enumerate(rows) if s == 300 and t > 60 and rows[min(i + 30, len(rows) - 1)][2] == 300) + 20
    o2, r2 = run(st, 'load', foe + 60, keys, '--enemy-speed', '300', quick='30:S %d:L' % foe)
    k = next((i for i in range(1, len(r2)) if r2[i][0] < r2[i - 1][0]), None)
    if k is None or r2[k - 1][2] != 300 or any(x[2] != 100 for x in r2[k + 1:]): bad.append('after loading: %s' % (r2[k - 1:k + 6] if k else 'no load'))
    return 'turns %s %s | %s' % (st, 'ok' if not bad else 'WRONG ' + str(bad), got)
def hero(who):                                                   # 81 is on its way when he loses his HP; the game ends the battle as lost when its turn is over
    st = 'gr'; base, _, keys = BATTLE[st]; t0 = 345; here = who in (7, 31)
    o, rows = run(st, 'hero%d' % who, 1300, keys, '--enemy-speed', '300', '--write', '%d:%08X=0000' % (at(st) + t0, base + who * 0xB0 + 0x82))
    s = [s for t, _, s, w in rows if t > t0 + 3 and w == 0x81]; left = max(t for t, _, _, w in rows if w == 0x81)
    ok = len(s) > 60 and set(s) == {100 if here else 300} and all(w < 0 for t, _, _, w in rows if t > left)
    return 'hero %d %s | %s: %d fields of the turn at %s' % (who, 'ok' if ok else 'WRONG', 'fights' if here else 'away', len(s), sorted(set(s)))
def same(st, e):
    base, _, keys = BATTLE.get(st, (0, 0, TALK.get(st))); n = 890; shots = (200, 420, 640, 860); bad = []
    kinds = {'1x': (), '3x': ('--speed', '300')} | ({'foes': ('--enemy-speed', '300')} if base else {})
    J = {k: e.submit(run, st, k, n, keys, *v, quick='%d:D' % n, shots=shots) for k, v in kinds.items()}; J = {k: v.result() for k, v in J.items()}
    a = at(st); pics = {k: [open(o + '/gpu-%d.png' % (a + t), 'rb').read() for t in shots] for k, (o, _) in J.items()}; mem = {k: core(o + '/0.state') for k, (o, _) in J.items()}
    note = ''; starts = lambda rows: [(rows[i][3], rows[i][0]) for i in range(1, len(rows)) if rows[i][3] != rows[i - 1][3]]
    for k in list(kinds)[1:]:
        x, y = J['1x'][1], J[k][1]; part = next((p[0] for p, q in zip(x, y) if p[1] != q[1]), n + 9); off = max(abs(p[1] - q[1]) for p, q in zip(x, y)); s, t = starts(x), starts(y)
        if off: note += ' | %s: from +%d on up to %d of the game\'s pictures apart' % (k, part, off)
        if off > 3 or [w for w, _ in s] != [w for w, _ in t] or any(abs(p[1] - q[1]) > 8 for p, q in zip(s, t)): bad.append(k + ' course')
        if any(p != q for t, p, q in zip(shots, pics[k], pics['1x']) if t < part): bad.append(k + ' pictures')
        if base and units(mem[k], base) != units(mem['1x'], base): bad.append(k + ' people')
    return 'same %s %s' % (st, 'ok' if not bad else 'DIFFERENT ' + str(bad)) + note
def pads(st, e):
    base, count, _ = BATTLE[st]; bad = []; n = 170
    def presses(tag, hold, speed):
        f = T + '/%s-%s.txt' % (st, tag)                         # each change of the word with the presses the game counts, the repeated ones too
        o, rows = run(st, 'pad' + tag, n, '20:DOWN@%d' % hold, '--speed', str(speed), '--progress', f, '--progress-keep', '%08X:2' % (count - 4)); real = {}; t = 0
        for k, _, s, _ in rows: t += 100 / s; real[k] = t        # in sixtieths of a second
        L = [l.split() for l in open(f)]; r = [real[int(v) - at(st)] for v, w in L if int(w, 16)]
        return [round(x - r[0]) for x in r]
    J = {(h, s): e.submit(presses, '%d-%d' % (h, s), h, s) for h, s in ((7, 100), (5, 300), (7, 300), (14, 300), (140, 100), (140, 300))}; J = {k: v.result() for k, v in J.items()}
    if any(J[k] != [0] for k in J if k[0] < 100): bad.append('taps')
    a, b = J[140, 100], J[140, 300]
    if not (len(b) > 2 and abs(a[1] - b[1]) <= 6 and abs((a[2] - a[1]) - (b[2] - b[1])) <= 5): bad.append('held')
    return 'pads %s %s | held: counts again after %d sixtieths and then %d, at 3x %d and %d %s' % (st, 'ok' if not bad else 'WRONG ' + str(bad), a[1], a[2] - a[1], b[1] if len(b) > 1 else -1, b[2] - b[1] if len(b) > 2 else -1, '' if not bad else J)
def old(st, e, exe):
    keys = BATTLE[st][2] if st in BATTLE else TALK[st]
    J = [e.submit(run, st, k, 890, keys, exe=x, quick='400:D 890:D', shots=(300, 600, 860)) for k, x in (('new', EXE), ('old', exe))]
    h = [[hashlib.md5(open(o + '/' + f, 'rb').read()).hexdigest() for f in sorted(os.listdir(o)) if f.endswith(('.state', '.png'))] for o, _ in (j.result() for j in J)]
    return 'old %s %s' % (st, 'ok' if h[0] == h[1] and len(h[0]) >= 5 else 'DIFFERENT')
if __name__ == '__main__':
    want = sys.argv[1:]; exe = os.path.abspath(want.pop()).replace('\\', '/') if 'old' in want else ''; want = want or ['turns', 'hero', 'same', 'pads']; out = []
    with ThreadPoolExecutor(4) as e, ThreadPoolExecutor(30) as w:
        J = [w.submit(turns, s, e) for s in BATTLE if 'turns' in want] + [e.submit(hero, h) for h in (0, 20, 7, 31) if 'hero' in want] + [w.submit(same, s, e) for s in [*BATTLE, *TALK] if 'same' in want] + [w.submit(pads, s, e) for s in BATTLE if 'pads' in want] + [w.submit(old, s, e, exe) for s in [*BATTLE, *TALK] if 'old' in want]
        for j in J: out.append(j.result()); print(out[-1], flush=True)
    shutil.rmtree(T, ignore_errors=True); bad = [l for l in out if l.split()[2] != 'ok']; print('failed: %d' % len(bad)); sys.exit(bool(bad))
