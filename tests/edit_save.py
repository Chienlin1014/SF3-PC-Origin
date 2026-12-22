"""The numbers page from end to end, in the real window: changes every number of the first of the party and the gold, saves in
the church, and loads that save from power-on.   python tests/edit_save.py   (needs build/st/h.state: a church, about to record)"""
import ctypes, ctypes.wintypes as w, glob, os, shutil, subprocess, sys, time
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(R); sys.path[:0] = ['tests']
from ram import ram, off
D = R + '/build/play/editwin'; CUE = open(R + '/build/discs.txt', encoding='utf8').read().strip() + '/SHINING_FORCE_3_3.CUE'
shutil.rmtree(D, ignore_errors=True); os.makedirs(D + '/saves'); shutil.copy('build/sc3jp/sc3jp.exe', D); shutil.copytree('build/sc3jp/lang', D + '/lang')
shutil.copy('build/play/sv0.bup', D + '/saves/GS-9203.bup')
u = ctypes.windll.user32
p = subprocess.Popen([D + '/sc3jp.exe', '--cue', CUE, '--state-in', R + '/build/st/h.state'], stderr=open(D + '/err.txt', 'w'))
time.sleep(4); found = []
@ctypes.WINFUNCTYPE(ctypes.c_bool, w.HWND, w.LPARAM)
def cb(h, _):
    q = w.DWORD(); u.GetWindowThreadProcessId(h, ctypes.byref(q)); b = ctypes.create_unicode_buffer(64); u.GetClassNameW(h, b, 64)
    if q.value == p.pid and b.value == 'SF3-PC-Origin': found.append(h)
    return True
u.EnumWindows(cb, 0); h = found[0]
def key(v, n=1, hold=.05):
    for _ in range(n): u.PostMessageW(h, 0x100, v, 0); time.sleep(hold); u.PostMessageW(h, 0x101, v, 0xC0000000); time.sleep(.06)
def cmd(i): u.PostMessageW(h, 0x111, i, 0); time.sleep(.4)
UP, DN, L, RT, OK = 0x26, 0x28, 0x25, 0x27, 0x0D
cmd(118); key(DN, 7); key(RT, 3)                      # gold +300
key(DN); key(OK)
for i in range(11): key(DN); key(RT, 1 if i == 9 else 2)   # each of the eleven: +2, movement +1
time.sleep(.2); cmd(101); key(0x1B, 3); time.sleep(.5)
t = time.time()
for at in (20, 200, 400, 600, 800, 1000): time.sleep(max(0, at / 60 - (time.time() - t))); key(0x43, hold=.1)
time.sleep(6); cmd(101); time.sleep(1); u.PostMessageW(h, 0x10, 0, 0); print('exit', p.wait(15))
m = ram('h'); d = open(D + '/saves/GS-9203.bup', 'rb').read()[-24360:]
F = dict(level=(19, 1), exp=(149, 1), hpmax=(16, 2), hp=(130, 2), mpmax=(18, 1), mp=(132, 1), atk=(20, 1), df=(21, 1), spd=(22, 1), move=(23, 1), luck=(24, 1), wornatk=(133, 1), wornmove=(136, 1))
army = lambda i: m[off(0x06030FA0) + i // 2] >> (i % 2 * 4) & 7
who = next(i for a in (3, 2, 1) for i in range(60) if army(i) == a)
def units(b, at): return {k: int.from_bytes(b[at + who * 176 + o:][:n], 'big') for k, (o, n) in F.items()}
a, b = units(m, off(0x06033BE0)), units(d, 13800); gold = lambda b, at: int.from_bytes(b[at:at + 4], 'big')
print('unit', who, 'in the save:', {k: (a[k], b[k]) for k in F}, 'gold', gold(m, off(0x06030C5C)), gold(d, 40))
shutil.copy(D + '/saves/GS-9203.bup', 'build/play/edit.bup')
subprocess.run([sys.executable, '-X', 'utf8', 'tests/play.py', '-', 'editld', '4200', '900:START 1500:START 1800:START 2100:START MASH:C:90', '350', '--save', R + '/build/play/edit.bup'], capture_output=True)
c = units(ram('editld'), off(0x06033BE0)); print('loaded again:', 'the same' if c == b else c, 'gold', gold(ram('editld'), off(0x06030C5C)))
print('backups', [x[len(D):] for x in glob.glob(D + '/saves/backup/*/*')])
