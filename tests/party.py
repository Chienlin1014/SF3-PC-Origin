"""The party window: the ways in and out, and taking everything back.   python tests/party.py SCENARIO STATE [options]"""
import os, sys, time; sys.path[:0] = ['tests']
from window import *
n, st = sys.argv[1], sys.argv[2]
s = Game(n, st, *sys.argv[3:]); time.sleep(1.5)
def key(v): u.PostMessageW(s.h, 0x100, v, 0); time.sleep(.05); u.PostMessageW(s.h, 0x101, v, 0xC0000000); time.sleep(.08)
def every(): return [s.text(i) for i in (*range(200, 222), *range(360, 364), *range(370, 374), 380, 381, 109, 102)] + [s.cur(i) for i in (*range(300, 306), *range(320, 324), *range(330, 334))]
def there(): time.sleep(.4); s.w = s.find('SF3-PC-OriginParty'); return bool(s.w)
u.PostMessageW(s.h, 0x111, 121, 0); time.sleep(.4)         # the page with the numbers, down to the characters, Enter
for _ in range(11): key(0x28)
key(0x0D); print('from the menu', there()); assert s.w
s.pick(100, 0); a = every(); s.shot('party%s-a.png' % n)
hand = next(i for i in range(4) if s.cur(300).split('（')[1].startswith(s.text(340 + i))); up = []       # the level with the weapon in hand adds to the attack
for l in range(4): s.pick(350 + hand, l); up.append(int(s.text(256)))
print('attack at levels 0 to 3', up); assert up == sorted(set(up)); s.click(107); assert every() == a
def points():
    v = []
    for i in range(len(s.combo(100))): s.pick(100, i); v.append((s.text(201), s.text(203)))
    s.pick(100, 0); return v
p = points(); s.click(113); q = points(); print('99 points', s.text(105), sum(x != y for x, y in zip(p, q)), 'changed'); assert all(y in (x, ('99', x[1])) for x, y in zip(p, q)) and all(x == y for x, y in zip(p, q) if x[1] == '0'); s.click(107); assert points() == p
s.pick(300, len(s.combo(300)) - 1); s.pick(301, 1); s.pick(302, 5); s.pick(322, 3); s.type(202, 500); s.type(360, 250); s.type(214, 50); s.type(102, 999)
if s.item(400): s.type(400, 45)
b = every(); s.tab(1); time.sleep(.2); s.shot('party%s-b.png' % n); s.type(209, 'x'); print('changed', sum(x != y for x, y in zip(a, b)))
s.click(107); print('taken back', every() == a, 'friend', s.text(400) if s.item(400) else None)
s.click(108); print('closed', not there(), '- the menu is there again:', end=' ')
key(0x1B); key(0x1B); print('ok')
u.PostMessageW(s.h, 0x111, 106, 0); time.sleep(.8)         # a full screen
u.PostMessageW(s.h, 0x111, 122, 0); print('over the full screen', there(), 'visible', bool(u.IsWindowVisible(s.w)))
u.PostMessageW(s.w, 0x10, 0, 0); print('closed', not there(), 'the game goes on, enabled', bool(u.IsWindowEnabled(s.h)), 'running', s.p.poll() is None)
u.PostMessageW(s.h, 0x111, 106, 0); time.sleep(.5); u.PostMessageW(s.h, 0x10, 0, 0); print('exit', s.p.wait(10))
