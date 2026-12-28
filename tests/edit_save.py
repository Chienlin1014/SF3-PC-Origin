"""The party window from end to end, in the player's program: changes everything of the first of the party, saves in the church,
and loads that save from power-on.   python tests/edit_save.py   (needs build/st/h.state: a church, about to record)"""
import glob, os, shutil, sys, subprocess, time
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/'); os.chdir(R); sys.path[:0] = ['tests']
from ram import ram, off
from window import Game, u, D as DISCS
D = R + '/build/play/editwin'
shutil.rmtree(D, ignore_errors=True); os.makedirs(D + '/saves'); shutil.copy('build/native/native.exe', D); shutil.copytree('build/native/lang', D + '/lang')
shutil.copy('build/play/sv0.bup', D + '/saves/SF3.bup')
s = Game('3', 'h', exe=D + '/native.exe', save=None); time.sleep(1.5)
def key(v, hold=.1): u.PostMessageW(s.h, 0x100, v, 0); time.sleep(hold); u.PostMessageW(s.h, 0x101, v, 0xC0000000); time.sleep(.06)
assert s.party(122); s.pick(100, 0)
for i in range(22): s.type(200 + i, int(s.text(200 + i)) + (0 if i in (3, 5) else 1))
s.click(106); s.type(102, 54321)
s.pick(300, len(s.combo(300)) - 1); s.pick(301, 1); s.pick(302, '天使之羽'); s.pick(303, '祕銀'); s.click(312, 1)
s.pick(320, '治療'); s.pick(330, 3); s.pick(321, '火焰'); s.pick(331, 1); s.pick(300, '鋼鐵長劍'); s.pick(323, '支援'); s.pick(333, 1); s.type(360, 160); s.pick(351, 3)       # the fourth spell of one's own choice
n = 0
while s.item(400 + n): s.type(400 + n, 45 - n); n += 1
print(s.cur(100), [s.cur(300 + i) for i in range(6)], [s.cur(320 + i) for i in range(4)], [s.text(370 + i) for i in range(4)], 'friends', n)
s.click(108); time.sleep(.5)
t = time.time()
for at in (20, 200, 400, 600, 800, 1000): time.sleep(max(0, at / 60 - (time.time() - t))); key(0x43)
time.sleep(6); assert s.party(122)                    # the same window again, for what the game has now
now = [s.text(i) for i in (*range(200, 222), *range(360, 364), *range(370, 374), *range(400, 400 + n), 102)] + [s.cur(i) for i in (*range(300, 306), *range(320, 324), *range(330, 334))]
s.click(108); time.sleep(.5); u.PostMessageW(s.h, 0x10, 0, 0); print('exit', s.p.wait(15))
shutil.copy(D + '/saves/SF3.bup', 'build/play/edit.bup')
subprocess.run([sys.executable, '-X', 'utf8', 'tests/play.py', '-', 'editld', '4200', '900:START 1500:START 1800:START 2100:START MASH:C:90', '350', '--save', R + '/build/play/edit.bup'], capture_output=True)
s = Game('3', 'editld'); time.sleep(1.5); assert s.party(122); s.pick(100, 0)
then = [s.text(i) for i in (*range(200, 222), *range(360, 364), *range(370, 374), *range(400, 400 + n), 102)] + [s.cur(i) for i in (*range(300, 306), *range(320, 324), *range(330, 334))]
print('loaded again:', 'the same, %d values' % len(now) if now == then else [(i, a, b) for i, (a, b) in enumerate(zip(now, then)) if a != b])
print('backups', [x[len(D):] for x in glob.glob(D + '/saves/backup/*/*')])
