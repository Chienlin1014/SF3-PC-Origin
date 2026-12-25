"""Controllers that are not there, in the real window: how they are found, what they press, and the settings screen.
    python -X utf8 tests/pads.py            everything, about a minute and a half (or only some of: unit game screen pictures)
pictures: the settings screen in every look, to build/play/pads_*.png
The program reads what the controllers do from a file (SF3_TEST_PADS, runtime/host/pads.cpp). It runs in a folder of its own,
with its own settings.ini. First comes tests/test_input.cpp, which needs no window."""
import os, re, shutil, subprocess, sys, time
sys.path[:0] = ['tests']
import window
from window import *
T = R + '/build/pads'
os.makedirs(T, exist_ok=True)
bad = []
def check(what, ok, more=''):
    for _ in range(20 if callable(ok) else 0):                    # settings.ini is written a moment later
        if ok(): break
        time.sleep(.1)
    if callable(ok): ok = ok()
    print('ok  ' if ok else 'BAD ', what, more); bad.append(what) if not ok else None
def settings(**kw):
    d = {'volume': 0, 'window': 2, 'update_check': 0, 'fullscreen': 0, 'wide': 1, **kw}
    open(T + '/settings.ini', 'w', encoding='utf8').write(''.join('%s=%s\n' % x for x in d.items()))
def ini(): return open(T + '/settings.ini', encoding='utf8').read()

class Run:
    def __init__(s, *more, **conf):
        settings(**conf); s.start(*more)
    def start(s, *more):
        shutil.copy2(R + '/build/native/native.exe', T + '/native.exe')
        os.makedirs(T + '/lang', exist_ok=True)
        for f in os.listdir(R + '/build/native/lang'):
            if not os.path.exists(T + '/lang/' + f): shutil.copy2(R + '/build/native/lang/' + f, T + '/lang/' + f)
        s.f = T + '/pads.txt'; open(s.f, 'w').close(); os.environ['SF3_TEST_PADS'] = s.f
        s.g = Game('3', '3t', *more, exe=T + '/native.exe'); time.sleep(1.2)
    def do(s, *lines, wait=.15):
        with open(s.f, 'ab') as f: f.write(('\n'.join(lines) + '\n').encode('utf8'))
        time.sleep(wait)
    def key(s, vk, wait=.1): u.PostMessageW(s.g.h, 0x100, vk, 0); time.sleep(.05); u.PostMessageW(s.g.h, 0x101, vk, 0xC0000000); time.sleep(wait)
    def page(s): u.PostMessageW(s.g.h, 0x111, ID['ID_KEYS'], 0); time.sleep(.3)
    def cmd(s, name): u.PostMessageW(s.g.h, 0x111, ID[name], 0); time.sleep(.3)
    def shot(s, name): time.sleep(.12); shot(s.g.h, R + '/build/play/pads_%s.png' % name)
    def click(s, x, y, right=False):                        # in client dots
        u.PostMessageW(s.g.h, 0x204 if right else 0x201, 0, int(y) << 16 | int(x)); time.sleep(.15)
    def pressed(s): return [int(x, 16) for x in re.findall(r'test: pad ([0-9A-F]+)', open(R + '/build/pw-3.log', encoding='utf8', errors='replace').read())]
    def close(s): s.g.close()
names = re.findall(r'\bID_\w+', re.search(r'enum \{ (ID_MENU = 100.*?)ID_SPEED = 1000', open('runtime/host/window.cpp', encoding='utf8').read(), re.S)[1])
ID = {n: 100 + i for i, n in enumerate(names)}

PS4, PS5, PRO, SAT = '054C:09CC', '054C:0CE6', '057E:2009', '0079:0011'
def ds4(b=0x08, c=0, d=0, lx=128, ly=128, rx=128, ry=128, l2=0, r2=0): return 'report 1 01 ' + ' '.join('%02X' % v for v in (lx, ly, rx, ry, b, c, d, l2, r2))
def pro(a=0, b=0, hat=8, lx=0x8000, ly=0x8000): return 'report 1 3F %02X %02X %02X ' % (a, b, hat) + ' '.join('%02X %02X' % (v & 255, v >> 8) for v in (lx, ly, 0x8000, 0x8000))
def sat(buttons=0, x=0, y=0, hat=8): return 'state 1 %X %d %s %s' % (buttons, hat, x, y)

def pictures():
    """Every look of the screen; those of other sizes and in Japanese from programs started one after another"""
    r = Run(window=3)
    r.do('plug 1 %s 10 usb USB Gamepad' % SAT, sat(), wait=.4); r.shot('note')
    r.page(); r.shot('saturn_usb')
    r.do(sat(4, -1)); r.shot('saturn_usb_pressed'); r.do(sat())
    r.key(0x72); r.cmd('ID_GUIDE'); r.shot('guided')
    r.do(sat(0, 0, -1)); r.do(sat()); r.do(sat(0, 0, 1)); r.do(sat()); r.do(sat(8), wait=1.4); r.shot('guided_hold'); r.do(sat()); r.key(0x1B)
    r.do('unplug 1', 'plug 1 %s 14 usb x' % PS4, ds4(), wait=.3); r.do(ds4(lx=200, ly=60)); r.shot('playstation'); r.do(ds4())
    r.do('unplug 1', 'plug 1 %s 14 bt x' % PRO, pro(), wait=.3); r.do(pro(0, 0, 4)); r.do(pro()); time.sleep(2.5); r.shot('switch')
    r.do('unplug 1', wait=2.6); r.key(0x51); r.shot('xbox_not_connected'); r.key(0x51); r.shot('keyboard'); r.close()
    r = Run(window=1); r.do('plug 1 %s 14 usb x' % PS5, 'report 1 01 80 80 80 80 00 00 00 08', wait=.3); r.page(); r.shot('smallest'); r.close()
    r = Run(window=2, wide=0, ui=1); r.do('plug 1 %s 14 usb x' % PS5, 'report 1 01 80 80 80 80 00 00 00 08', wait=2.8); r.page(); r.shot('japanese_4x3'); r.cmd('ID_GUIDE'); r.shot('japanese_4x3_guided'); r.key(0x1B); r.close()
    r = Run(window=3, ui=1); r.do('plug 1 %s 10 usb USB Gamepad' % SAT, 'plug 2 %s 14 bt x' % PRO, 'plug 3 %s 14 bt x' % PS5, sat(), wait=.3); r.page(); r.shot('japanese'); r.close()
def unit():
    """tests/test_input.cpp, compiled in a folder of its own"""
    sys.path.insert(0, R); import build
    o = T + '/unit'; os.makedirs(o, exist_ok=True)
    env = {k: v for k, v in os.environ.items() if k.upper() != 'NODEFAULTCURRENTDIRECTORYINEXEPATH'}
    inc = ' '.join('/I' + d for d in ('runtime/include', 'runtime/core', 'runtime/host', *(('third_party/saturn-recomp/runtime/src/') + d for d in ('machine', 'video', 'sound', 'host'))))
    p = subprocess.run('call "%s" >nul 2>nul & cl /nologo /utf-8 /MT /std:c++20 /EHsc /O1 /W1 /wd4244 /wd4267 /wd4305 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DSF3_NATIVE /FIcompat.h %s /Fo%s/ /Fe%s/test_input.exe tests/test_input.cpp runtime/host/input.cpp runtime/host/config.cpp runtime/host/ui.cpp /link user32.lib xinput.lib hid.lib cfgmgr32.lib'
                       % (build.VARS[0], inc, o, o), shell=True, env=env, cwd=R, capture_output=True)
    if p.returncode: print((p.stdout + p.stderr).decode('mbcs', 'replace')[-1500:])
    q = subprocess.run([o + '/test_input.exe'], capture_output=True) if not p.returncode else p
    check('test_input', q.returncode == 0, q.stdout.decode('mbcs', 'replace').strip()[-1500:])

B = dict(UP=0x1000, DOWN=0x2000, LEFT=0x4000, RIGHT=0x8000, START=0x0800, A=0x0400, C=0x0200, B=0x0100, R=0x0080, X=0x0040, Y=0x0020, Z=0x0010, L=0x0008)
def game():
    r = Run()
    def tap(what, *lines, want):
        n = len(r.pressed()); r.do(lines[0], wait=.12); r.do(*lines[1:], wait=.12); got = r.pressed()[n:]
        check(what, got[:1] == [want] and got[-1:] == [0], ' '.join('%04X' % g for g in got))
    r.do('plug 1 %s 10 usb USB Gamepad' % SAT, sat(), wait=.6)
    check('a new pad is noted in settings.ini, once', ini().count('controller=0079:0011;') == 1)
    tap('unknown pad: button 3 is C', sat(4), sat(), want=B['C']); tap('its X axis', sat(0, -1), sat(), want=B['LEFT']); tap('its hat, diagonal', sat(0, hat=1), sat(), want=B['UP'] | B['RIGHT'])
    r.do(sat(2)); r.do('unplug 1', wait=.2); check('pulled out while a button is held: let go', r.pressed()[-1] == 0)
    r.do('plug 1 %s 10 usb USB Gamepad' % SAT, sat(), wait=.3); tap('plugged in again', sat(1), sat(), want=B['A'])
    r.do('plug 2 %s 14 usb x' % PS4, 'plug 3 %s 14 bt x' % PRO, wait=.3)
    rep = lambda n, l: l.replace('report 1', 'report %d' % n)
    r.do(rep(2, ds4()), rep(3, pro()))
    tap('PlayStation cross is C', rep(2, ds4(0x28)), rep(2, ds4()), want=B['C']); tap('Switch B is C', rep(3, pro(1)), rep(3, pro()), want=B['C']); tap('Switch A is B', rep(3, pro(2)), rep(3, pro()), want=B['B'])
    tap('three at once', sat(1), sat(), want=B['A'])
    # another program's window in front changes nothing for a pad: the program never asks which window is in front
    r.do(sat(0x200)); r.do(sat()); n = len(r.pressed()); r.do(sat(0, 0, 1)); r.do(sat()); r.do(sat(8)); r.do(sat()); r.do(sat(2)); r.do(sat()); check('button 10 opens the menu, the game hears nothing', len(r.pressed()) == n)
    # the guided setup: F3, thirteen buttons in another order, the last two skipped by holding
    r.cmd('ID_KEYS'); r.cmd('ID_GUIDE')
    order = [sat(0, 0, -1), sat(0, 0, 1), sat(0, -1), sat(0, 1)] + [sat(1 << b) for b in (3, 2, 1, 0, 6, 5, 4, 7, 9)]
    for l in order: r.do(l, wait=.06); r.do(sat(), wait=.06)
    for _ in range(2): r.do(sat(1), wait=1.2); r.do(sat(), wait=.1)
    r.do('unplug 1', wait=.2); r.do('plug 1 %s 10 usb USB Gamepad' % SAT, sat(), wait=.2); r.key(0x1B); 
    check('guided setup is stored', lambda: all(w in ini() for w in (';a=3,-1;b=2,-1;c=1,-1;x=0,-1;', ';start=9,-1;', ';up=42,')))
    r.close()
    r.start(); r.do('plug 1 %s 10 usb USB Gamepad' % SAT, sat(), wait=.4)
    n = len(r.pressed()); r.do(sat(2)); r.do(sat()); check('after a new start: button 2 is C now', r.pressed()[n:][:1] == [B['C']]); r.close()
def screen():
    """The settings screen by controller alone, then by mouse alone"""
    r = Run(window=2)
    r.do('plug 1 %s 10 usb USB Gamepad' % SAT, sat(), wait=.4)
    line = lambda: next((l for l in ini().splitlines() if l.startswith('controller=0079:0011')), '')
    press = lambda b: (r.do(sat(1 << b - 1), wait=.09), r.do(sat(), wait=.09))
    way = lambda x, y, n=1: [(r.do(sat(0, x, y), wait=.09), r.do(sat(), wait=.09)) for _ in range(n)]
    press(10); way(0, -1, 2); press(3)                           # the menu, its last row but one
    way(0, 1, 6); press(3); press(6)                             # C: button 6, which Z had
    way(1, 0); way(0, 1, 2); press(6); r.do(sat(0, hat=2)); r.do(sat())     # Y, second place: the hat to the right, confirmed with the new C
    press(2); press(2)                                           # out of the page, out of the menu
    check('by controller: C on button 6, Z without', lambda: ';c=5,-1;' in line() and ';z=-1,-1;' in line(), line()[:150]); check('by controller: Y on the hat, which leaves its direction', ';y=4,35;' in line() and ';right=-1,41;' in line())
    k = 480 / 360
    r.page(); r.click(482 * k, 318 * k); r.click(469 * k, 180 * k, True); r.click(269 * k, 318 * k); r.click(269 * k, 318 * k); r.click(580 * k, 318 * k); r.key(0x1B)
    check('by mouse: defaults, then C cleared', lambda: ';c=-1,-1;' in line() and ';y=4,-1;' in line(), line()[:150]); check('by mouse: dead zone', 'deadzone=40\n' in ini())
    r.page(); r.click(469 * k, 180 * k); r.do(sat(0x20)); r.do(sat()); r.key(0x1B); r.key(0x1B); check('by mouse and controller: C on button 6', lambda: ';c=5,-1;' in line())
    r.do('unplug 1', wait=.2); r.page(); r.click(469 * k, 180 * k); r.key(0x4B); r.key(0x1B); r.key(0x1B); check('keyboard: K is C', lambda: 'key.c=75,32\n' in ini(), re.search('key.c=.*', ini())[0])
    n = len(r.pressed()); r.key(0x4B, .2); check('and works in the game', r.pressed()[n:][:1] == [B['C']]); r.close()
if __name__ == '__main__':
    what = sys.argv[1:] or ['unit', 'game', 'screen', 'pictures']
    import threading
    t = threading.Thread(target=unit)                       # beside the window, which mostly waits
    if 'unit' in what: t.start()
    for w in what: globals()[w]() if w != 'unit' else None
    if 'unit' in what: t.join()
    print('NOT OK: %s' % ', '.join(bad) if bad else 'all right'); sys.exit(bool(bad))
