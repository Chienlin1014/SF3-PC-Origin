"""How strong the enemies are at each of the game's four settings, on all four discs, in an early and a late battle of each: that with
the correction (--tune fix=1) no number of any enemy ever falls from one setting to the next, that the first setting and everything
without the correction are byte for byte what another build of the program makes of them, and that nothing is done twice; about a minute:
python -X utf8 tests/enemies.py [123P] [OLD.exe]        needs the states 1w 2w 3w Pw 1m 2f, build/scn*.txt and build/native; OLD.exe is a path under build/"""
import os, re, subprocess, sys, threading
from concurrent.futures import ThreadPoolExecutor
sys.path[:0] = ['tests']
from ram import ram, off
which = next((a for a in sys.argv[1:] if not a.endswith('.exe')), '123P'); old = next((a for a in sys.argv[1:] if a.endswith('.exe')), None)
FIRST = {'1': ('X1OP101', 'X1OP102', 'X1OP103'), '2': ('X1SNIOKI', 'X1BTL201', 'X1OP201'), '3': ('X1OP301', 'X1BTL301', 'X1HNSNOP'), 'P': ('X1BTLPRE',)}
# the units, the flags, the battles (a line of build/scn*.txt)
D = {'1': (0x06029EE0, 0x0602F3E0, (13, 33)), '2': (0x0602B120, 0x06030620, (11, 35)), '3': (0x0602BAA0, 0x06030FA0, (5, 40)), 'P': (0x0602B180, 0x06030680, (4, 13))}
FIELDS = 500                    # until everybody stands on the map
# a battle that goes on, and for how long; where its program has asked for the first flag to choose what an enemy does (none of the Premium Disc's comes to it so soon)
ON = {'1': ('1m', 1000, '0607693C'), '2': ('2f', 1500, '060770A4'), '3': ((5, 'new'), 3000, '06077088'), 'P': ((4, 'new'), 1500, None)}
SIX = threading.Semaphore(6)
def scenes(k):
    for l in open('build/scn%s.txt' % k, encoding='utf-8'):
        m = re.match(r"(\d+) ([0-9A-F]+) ((?:[0-9A-F]{4} ){8})\['(X1\w+)\.BIN", l)
        if m: yield int(m[1]), int(m[2], 16), m[3].split(), m[4]
def run(k, start, to, fields, writes, exe, fix, keys='MASH:C:47', env={}):
    w = ','.join('%d:%s' % (int(open('build/st/%s.txt' % start).read()) + t, v) for t, v in writes)
    with SIX: p = subprocess.run([sys.executable, '-X', 'utf8', 'tests/play.py', start, to, str(fields), keys, str(fields), '--tune', 'fix=%d' % fix] + (['--write', w] if w else []),
                       env={**os.environ, **env, 'SF3_DISC': k, 'SF3_EXE': exe, 'SF3_GAME': 'build/native/games/sc%sjp.sf3' % k.lower()}, capture_output=True, text=True, encoding='utf-8', errors='replace')
    if 'exit 0' not in p.stdout: raise SystemExit('%s: %s' % (to, p.stdout + p.stderr))
    return to
def enter(k, scene, q, name, exe, fix):         # from the end of the opening dream; whatever would come first is the battle
    w = next(x[2] for x in scenes(k) if x[0] == scene); fl = D[k][1] + 0x23
    wr = [(2, '%08X=%s' % (a + 2 * j, w[j])) for _, a, _, n in scenes(k) if n in FIRST[k] for j in range(7)]
    return run(k, k + 'w', 'en_%s_%d_%s%d' % (k, scene, name, q), FIELDS, wr + [(3, '%08X=%02X' % (fl, ram(k + 'w')[off(fl)] & ~0x30 | q << 4))], exe, fix)
def enemies(k, state):                          # level, HP, MP, own attack, defence and speed, and the three with what is worn
    m = ram(state); r = {}
    for i in range(0x80, 0xBC):
        e = m[off(D[k][0] + i * 0xB0):][:0xB0]
        if e[16] << 8 | e[17]: r[i] = (e[19], e[16] << 8 | e[17], e[18], *e[20:23], *e[133:136])
    return r
def same(k, a, b):                              # both memories without the two flags: how many bytes are not the same
    x, y = bytearray(ram(a)), bytearray(ram(b)); fl = off(D[k][1] + 0x23)
    for m in (x, y): m[fl] &= ~0x30
    return sum(1 for i in range(len(x)) if x[i] != y[i]) if x != y else 0
def main():
    bad = []
    def say(ok, *what): print(*what, '' if ok else '   NOT OK'); ok or bad.append(what)
    builds = [('new', 'native/native.exe', 1), ('off', 'native/native.exe', 0)] + ([('old', old, 1)] if old else [])
    with ThreadPoolExecutor(16) as pool:
        job = {(k, s, n, q): pool.submit(enter, k, s, q, n, e, f) for k in which for s in D[k][2] for q in range(4) for n, e, f in builds}
        def go_on(k, q, n, fix):                # the same battle with the setting written into it, from a state as a quick load does
            start, fields, _ = ON[k]; start = start if isinstance(start, str) else job[k, start[0], 'new', q if fix else 3 - q].result(); fl = D[k][1] + 0x23
            return start, run(k, start, 'en_%s_on_%s%d' % (k, n, q), fields, [(3, '%08X=%02X' % (fl, ram(start)[off(fl)] & ~0x30 | q << 4))], 'native/native.exe', fix, env={'SF3_CALLS': os.path.abspath('build/play/calls_%s_%s%d.txt' % (k, n, q))})
        on = {(k, n, q): pool.submit(go_on, k, q, n, f) for k in which for q in (1, 2) for n, f in (('new', 1), ('off', 0))}
        r = {x: j.result() for x, j in job.items()}; later = {x: j.result() for x, j in on.items()}
    NAMES = ('level', 'HP', 'MP', 'attack', 'defence', 'speed', 'attack with weapon', 'defence with it', 'speed with it')
    for k in which:
        for s in D[k][2]:
            name = next(x[3] for x in scenes(k) if x[0] == s); e = {(n, q): enemies(k, r[k, s, n, q]) for n, _, _ in builds for q in range(4)}
            print('\n%s %s: %d enemies; level, HP, MP, attack, defence, speed, the last three with the weapon' % (k, name, len(e['new', 0])))
            for u in list(e['new', 0])[:3]:
                for n in ('off', 'new'): print('   %02X %s' % (u, {'off': 'original ', 'new': 'corrected'}[n]), *['%3d %4d %3d %3d %3d %3d %3d %3d %3d |' % e[n, q][u] for q in range(4)])
            falls = [(u, NAMES[i], q) for u in e['new', 0] for i in range(9) for q in range(3) if e['new', q + 1][u][i] < e['new', q][u][i]]
            say(e['new', 0] and all(e['new', q].keys() == e['new', 0].keys() for q in range(4)) and not falls, 'nothing falls from one setting to the next', falls[:3])
            say(len({tuple(sorted((u, v[3], v[4]) for u, v in e['new', q].items())) for q in range(4)}) == 4, 'the four are four different strengths')
            want = lambda v, q: (v[3] + (v[3] >> 2 if q == 1 else v[3] >> 1 if q else 0), v[4] + (v[4] >> 2 if q == 2 else v[4] >> 1 if q == 3 else 0))
            say(all(e['new', q][u][3:5] == want(e['new', 0][u], q) for u in e['new', 0] for q in range(4)), 'attack +25% / +50% and defence +25% / both +50%')
            say(all(same(k, r[k, s, 'new', q], r[k, s, 'off', q]) == 0 for q in (0, 3)), 'standard and the last one are as without the correction, all of the memory')
            say(all(same(k, r[k, s, 'new', q], r[k, s, 'off', 3 - q]) == 0 for q in (1, 2)), 'the second and the third have changed places, all of the memory')
            if old: say(all(same(k, r[k, s, 'old', q], r[k, s, 'off', q]) == 0 for q in range(4)), 'without the correction all four are as in', old)
        print()
        for q in (1, 2):
            (start, a), (_, b) = later[k, 'new', q], later[k, 'off', 3 - q]; was, now = enemies(k, start), enemies(k, a); asked = [0, 0]
            for i, n in enumerate(('new%d' % q, 'off%d' % (3 - q))):
                for l in open('build/play/calls_%s_%s.txt' % (k, n)): asked[i] += int(l.split()[2]) if l.split()[1] == ON[k][2] and l.split()[0] in ('0602A090', '06028890') else 0
            say(was and now and all(now[u][3:6] == was[u][3:6] for u in now if u in was), k, 'going on', ON[k][1], 'fields from a state: nothing is done twice,', len(now), 'enemies')
            say(same(k, a, b) == 0 and (asked[0] == asked[1] > 0 or not ON[k][2]), '  and it is the same battle as with the other of the two uncorrected, all of the memory; what an enemy does was chosen by the setting', *asked, 'times')
    print('\n' + ('ALL OK' if not bad else 'NOT OK: %d' % len(bad)))
    raise SystemExit(bool(bad))
if __name__ == '__main__': main()
