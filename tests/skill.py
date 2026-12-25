"""Weapon skill at 1x, 2x and 3x (--tune skill=N), on all four discs: what an action and a blow struck back give, what gives nothing (a miss,
no slot for the weapon, to stay, to drink unhurt, to put something on), the levels at 70, 150 and 250 with the arts they teach, the game's
own limits, and 1x against another build of the program; about a minute:
python -X utf8 tests/skill.py [123P] [OLD.exe]        needs the states 1m 2m gr Ph and build/native; OLD.exe is a path under build/"""
import os, subprocess, sys, threading
from concurrent.futures import ThreadPoolExecutor
sys.path[:0] = ['tests']
from ram import ram, off
which = next((a for a in sys.argv[1:] if not a.endswith('.exe')), '123P'); old = next((a for a in sys.argv[1:] if a.endswith('.exe')), None)
# the state, the party's and the enemies' units, who attacks first, with which slot and whom, the class before and after a promotion, fields until that
# is over, the field at which the blow is chosen but not yet worked out; then who strikes back, with which slot, the field before the enemy
# comes, whether the game gives points for it, and what is written so that it happens
def often(a, v, until): return ['%d:%08X=%s' % (t, a, v) for t in range(3, until, 500)]
D = {'1': ('1m', 0x06032020, 0x06029EE0, 0x00, 0, 0x84, 0x00, 0x20, 600, 56, 0x00, 0, 800, False, lambda p, e: []),
     '2': ('2m', 0x06033260, 0x0602B120, 0x14, 1, 0x84, 0x00, 0x20, 600, 75, 0x14, 1, 1380, True, lambda p, e: []),
     '3': ('gr', 0x06033BE0, 0x0602BAA0, 0x1F, 0, 0x81, 0x14, 0x34, 800, 75, 0x1F, 0, 4000, True, lambda p, e: [w for i in range(60) for w in often(p + i * 0xB0 + 130, '00C8', 4000)]),
     'P': ('Ph', 0x060332C0, 0x0602B180, 0x01, 0, 0x80, 0x01, 0x21, 900, 75, 0x07, 2, 1420, True,         # their first is to come with a sword, not with his arts
           lambda p, e: ['3:%08X=0000' % (e + 0x80 * 0xB0 + o) for o in (*range(36, 44, 2), *range(56, 68, 2))] + ['3:%08X=0008' % (e + 0x80 * 0xB0 + 44)]
           + ['1000:%08X=0190' % (p + u * 0xB0 + o) for u in (0, 1, 7) for o in (16, 130)])}
SOON, AFTER = 200, 600          # the points are given as soon as an action is worked out, before it is shown (a level and the HP come when it has been); how long the enemy's blow is watched
RING = 0xC4                     # anyone may wear it
SIX = threading.Semaphore(6)    # so many runs at a time
def run(k, name, times, fields, writes=(), keys='MASH:C:47', exe='native/native.exe', tune=True, start=None):
    s = start.result() if start else D[k][0]; at = int(open('build/st/%s.txt' % s).read()); to = 'skill_%s_%s' % (k, name)
    w = ','.join('%d:%s' % (at + int(t), v) for t, v in (x.split(':') for x in writes))
    with SIX: p = subprocess.run([sys.executable, '-X', 'utf8', 'tests/play.py', s, to, str(fields), keys, str(fields)] + (['--tune', 'skill=%d' % times] if tune else []) + (['--write', w] if w else []),
                       env={**os.environ, 'SF3_DISC': k, 'SF3_EXE': exe, 'SF3_GAME': 'build/native/games/sc%sjp.sf3' % k.lower()}, capture_output=True, text=True, encoding='utf-8', errors='replace')
    if 'exit 0' not in p.stdout: raise SystemExit('%s %s: %s' % (k, name, p.stdout + p.stderr))
    return to
def look(k, state, who, at, n=1): u = off((D[k][1] if who < 60 else D[k][2]) + who * 0xB0) + at; return int.from_bytes(ram(state)[u:u + n], 'big')
def unit(k, state, who, slot):          # level, points, the slot's arts, all arts
    u = off(D[k][1] + who * 0xB0); b = ram(state)[u:u + 0xB0]; s = 98 + slot * 4
    return b[s + 1], b[s + 2] << 8 | b[s + 3], b[56 + slot * 3:59 + slot * 3].hex(), b[56:68].hex()
def total(k, state): return sum(look(k, state, D[k][3], 100 + 4 * i, 2) for i in range(4))
def everyone(k, state): b = ram(state); return [b[off(D[k][1] + w * 0xB0) + 98:off(D[k][1] + w * 0xB0) + 114] for w in range(60)]
def begin(k, go):                       # up to the enemy's blow once; from there on at each rate
    p, e, before, more = D[k][1], D[k][2], D[k][12], D[k][14]; strike = [w for i in range(60) for w in often(p + i * 0xB0 + 171, '64', before)] + more(p, e)
    go('first', 1, before, strike, tune=False)          # without --tune it is 1x, and byte for byte what the other build makes of it
    if old: go('ofirst', 1, before, strike, exe=old, tune=False)
    return sorted({'3:' + w.split(':')[1] for w in strike})
def disc(k, go, job, again):
    s, p, e, who, slot, foe, low, high, short, chosen, back, bslot, before, gives, more = D[k]; u = p + who * 0xB0
    def put(points, level, cls): return ['3:%08X=00' % (u + 149), '3:%08X=%02X' % (u + 120, cls), '3:%08X=%02X' % (u + 99 + slot * 4, level), '3:%08X=%04X' % (u + 100 + slot * 4, points)] + ['3:%08X=00' % (u + 56 + slot * 3 + i) for i in range(level, 3)]
    for t in (1, 2, 3): go('back%d' % t, t, AFTER, again, tune=t > 1, start=job['first'])
    if old: go('oback', 1, AFTER, again, exe=old, tune=False, start=job['ofirst'])
    for t in (1, 2, 3): go('gain%d' % t, t, SOON, put(20, 0, high))
    for t in (1, 3):
        for l, begins in enumerate((70, 150, 250)): go('level%d_%d' % (l + 1, t), t, short, put(begins - 1, l, high))
        go('low%d' % t, t, short, put(149, 1, low)); go('high%d' % t, t, SOON, put(998, 3, high)); go('early%d' % t, t, short, put(67, 0, high))
    go('full3', 3, SOON, put(1000, 3, high))
    go('miss', 3, short, ['3:%08X=0303' % (u + 0x9F)], keys='MASH:C:%d' % (47 if k in '12' else 41))         # as good as blind
    go('bare', 3, short, ['%d:%08X=0000' % (chosen, u + 44)]); go('other', 3, short, ['%d:%08X=5A' % (chosen, u + 98 + 4 * i) for i in range(4)])
    go('computer', 3, short, ['%d:%08X=01' % (chosen, u + 0x97)])
    if k == '3':                        # by the menu: to stay, to drink (hurt and not), to put on a ring
        go('stay', 3, 170, keys='10:A 60:DOWN@16 110:C')
        for name, hp in (('drink', 20), ('sip', 36)): go(name, 3, short, ['3:%08X=%04X' % (u + 130, hp)], keys='10:A 60:RIGHT@16 100:C 150:C 210:C 290:C 370:C')
        go('ring', 3, 470, ['3:%08X=%04X' % (u + 48, RING)], keys='10:A 60:RIGHT@16 110:C 160:RIGHT@16 210:C 260:RIGHT@16 310:C 370:UP@16 420:C')
def check(k, job):
    s, p, e, who, slot, foe, low, high, short, chosen, back, bslot, before, gives, more = D[k]; bad = []
    r = {n: j.result() for n, j in job.items()}; g = lambda n: unit(k, r[n], who, slot)
    def say(ok, *what): print(k, *what, '' if ok else '   NOT OK'); ok or bad.append(what)
    n = g('gain1')[1] - 20
    say(n > 0 and all(g('gain%d' % t)[1] == 20 + n * t for t in (1, 2, 3)), 'an attack gives', [g('gain%d' % t)[1] - 20 for t in (1, 2, 3)])
    was = unit(k, r['first'], back, bslot)[1]; b = [unit(k, r['back%d' % t], back, bslot)[1] - was for t in (1, 2, 3)]; exp = [look(k, r[x], back, 149) for x in ('first', 'back3')]
    say((b[0] > 0 if gives else exp[0] != exp[1]) and b == [b[0], b[0] * 2, b[0] * 3], 'a blow struck back gives', b, *(() if gives else ('and experience, from', exp[0], 'to', exp[1])))
    for l, begins in enumerate((70, 150, 250)):
        v = [g('level%d_%d' % (l + 1, t)) for t in (1, 3)]
        n = v[0][1] - begins + 1                    # the higher the level the harder the blow, so each case has its own
        say(n > 0 and all(x[0] == l + 1 and x[1] == begins - 1 + n * t for x, t in zip(v, (1, 3))) and len({x[3] for x in v}) == 1, 'level', l + 1, '1x and 3x', 'points', [x[1] for x in v], 'arts', *sorted({x[2] for x in v}))
    v = [g('early1'), g('early3')]; n = v[0][1] - 67; to = [67 + n, 67 + 3 * n]
    say([x[:2] for x in v] == [(int(t >= 70), t) for t in to] and (to[1] < 70 or v[1][2] == g('level1_1')[2]), 'from 67, 1x and 3x', [x[:3] for x in v])
    say(all(g('low%d' % t)[:2] == (2, 150) for t in (1, 3)), 'before a promotion from 149, 1x and 3x', [g('low%d' % t)[1] for t in (1, 3)])
    n = g('high1')[1] - 998
    say(n > 0 and all(g('high%d' % t)[:2] == (3, max(998 + n, min(998 + n * t, 1000))) for t in (1, 3)), 'after it from 998, 1x and 3x', [g('high%d' % t)[1] for t in (1, 3)])
    say(g('full3')[:2] == (3, 1000), 'from 1000, 3x', g('full3')[1])
    was = total(k, s); hit = lambda n: look(k, r[n], foe, 130, 2) < look(k, s, foe, 130, 2); t = {n: total(k, r[n]) - was for n in ('miss', 'bare', 'other', 'computer')}
    say(t['miss'] == 0 and not hit('miss'), 'a miss, 3x', t['miss'])
    say(hit('bare') and (t['bare'] > 0 and t['bare'] % 3 == 0 if k in '3P' else t['bare'] == 0), 'with bare hands, 3x', t['bare'])
    say(hit('other') and t['other'] == 0, 'with a weapon there is no slot for, 3x', t['other'])
    say(hit('computer') and (t['computer'] > 0 and t['computer'] % 3 == 0 if k in '3P' else t['computer'] == 0), 'played by the computer, 3x', t['computer'])
    if k == '3':
        say(total(k, r['drink']) - was == 3 and look(k, r['drink'], who, 130, 2) > 20, 'healed by a drink, 3x', total(k, r['drink']) - was)
        say(look(k, r['ring'], who, 46, 2) == RING and all(everyone(k, r[x]) == everyone(k, s) for x in ('stay', 'sip', 'ring')), 'to stay, to drink with nothing to heal, to put on a ring: no points for anyone')
    if old: say(all(open('build/st/%s.state' % r[a], 'rb').read() == open('build/st/%s.state' % r[b], 'rb').read() for a, b in (('first', 'ofirst'), ('back1', 'oback'))), 'at 1x the whole state is the same as with', old)
    return not bad
with ThreadPoolExecutor(200) as pool:
    jobs = {k: {} for k in which}
    def goes(k): return lambda name, times, fields, writes=(), **o: jobs[k].__setitem__(name, pool.submit(run, k, name, times, fields, writes, **o))
    long = {k: begin(k, goes(k)) for k in sorted(which, key='3P21'.index)}          # the longest first
    for k in which: disc(k, goes(k), jobs[k], long[k])
    ok = all([check(k, jobs[k]) for k in which])
print('ok' if ok else 'NOT OK'); sys.exit(not ok)
