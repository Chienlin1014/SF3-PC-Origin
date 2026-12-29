"""The menu inside the game, in the real window: how it looks at every size, and that every setting in it does what it says.
    python -X utf8 tests/menu.py            everything, about a minute (or only some of: pictures pad keys mouse)
pictures: a sheet per size and language to build/play/menu-*.png, and every text measured: none may be cut, squeezed or lie on another
pad: the page of one of the party, which only a controller opens, and the short messages
keys, mouse: every setting reached and changed, read back from settings.ini; and Esc leads out of everything
The program writes what it has drawn where to a file (SF3_TEST_MENU, runtime/host/menu.cpp). It runs in a folder of its own."""
import os, re, shutil, sys, time
sys.path[:0] = ['tests']
from window import *
T = R + '/build/menu'; os.makedirs(T + '/lang', exist_ok=True)
for f in ['native.exe'] + ['lang/' + f for f in os.listdir(R + '/build/native/lang')]:
    if f == 'native.exe' or not os.path.exists(T + '/' + f): shutil.copy2(R + '/build/native/' + f, T + '/' + f)
OUT = os.environ['SF3_TEST_MENU'] = T + '/menu.txt'
src = open('runtime/host/window.cpp', encoding='utf8').read()
ID = {n: 100 + i for i, n in enumerate(re.findall(r'\bID_\w+', re.search(r'enum \{ (ID_MENU = 100.*?)ID_SPEED = 1000', src, re.S)[1]))}
LEFT, UP, RIGHT, DOWN, ENTER, ESC, Q, E = 37, 38, 39, 40, 13, 27, 81, 69
GAME_, PICTURE, SOUND, LANG, TUNE, KEYS, UNIT = range(7)
ROW, PICK, LESS, MORE, SLIDE, TAB, BACK = range(7)
bad = []
def check(what, ok, more=''):
    if not ok: bad.append(what)
    print('ok  ' if ok else 'BAD ', what, more, flush=True)
    return ok
class Menu:
    def __init__(s, n='1', state='1m', **conf):
        d = {'volume': 0, 'window': 3, 'update_check': 0, 'fullscreen': 0, 'wide': 1, 'lang': 1, 'ui': 0, **conf}
        open(T + '/settings.ini', 'w', encoding='utf8').write(''.join('%s=%s\n' % x for x in d.items()))
        if os.path.exists(OUT): os.remove(OUT)
        s.g = Game(n, state, exe=T + '/native.exe'); s.h = s.g.h; time.sleep(1.2)
    def cmd(s, i, w=.3): u.PostMessageW(s.h, 0x111, ID[i] if isinstance(i, str) else i, 0); time.sleep(w)
    def key(s, *keys, w=.05):
        for k in keys: u.PostMessageW(s.h, 0x100, k, 0); u.PostMessageW(s.h, 0x101, k, 0xC0000000); time.sleep(w)
    def mouse(s, m, x, y, w=.05): u.PostMessageW(s.h, m, 1 if m != 0x202 else 0, int(y) << 16 | int(x) & 0xFFFF); time.sleep(w)
    def click(s, r, at=.5): x, y = r[0] + (r[2] - r[0]) * at, (r[1] + r[3]) / 2; s.mouse(0x201, x, y); s.mouse(0x202, x, y)
    def look(s, want=None):                                     # what is drawn now; want: wait for that
        for _ in range(40):
            try: l = [x.split('\t') for x in open(OUT, encoding='utf8').read().split('\n') if x]
            except OSError: time.sleep(.03); continue
            if l and l[-1][0] == 'menu':
                s.texts = [(tuple(map(float, x[1:5])), float(x[5]), float(x[6]), x[7]) for x in l if x[0] == 'text']
                s.hits = [(tuple(map(float, x[1:5])), *map(int, x[5:8])) for x in l if x[0] == 'hit']
                s.view = [float(v) for x in l if x[0] == 'view' for v in x[1:]]
                s.page, s.sel, s.w, s.high = map(int, l[-1][1:5])
                if want is None or want(): return True
            time.sleep(.03)
        return False
    def tab(s, t):
        s.look(); at = TUNE if s.page == UNIT else s.page
        if s.page == KEYS: s.key(ESC); s.look(lambda: s.page != KEYS); at = s.page
        for _ in range(abs(t - at)): s.key(E if t > at else Q)
        return s.look(lambda: s.page == t) and (time.sleep(.2), s.look())[1]
    def rows(s): return list(dict.fromkeys(h[1] for h in s.hits if h[2] == ROW))
    def hit(s, i, part, n=0): return next((h[0] for h in s.hits if h[1] == i and h[2] == part and h[3] == n), None)
    def ini(s): return dict(l.split('=', 1) for l in open(T + '/settings.ini', encoding='utf8').read().split('\n') if '=' in l)
    def shot(s, name):
        f = T + '/shot.png'; shot(s.h, f); r = W.RECT(); c = W.RECT(); p = W.POINT(0, 0)
        u.GetWindowRect(s.h, C.byref(r)); u.GetClientRect(s.h, C.byref(c)); u.ClientToScreen(s.h, C.byref(p))
        i = Image.open(f).crop((p.x - r.left, p.y - r.top, p.x - r.left + c.right, p.y - r.top + c.bottom)); i.load()
        if name: i.save(R + '/build/play/' + name)
        return i

def measure(m, where):
    """No text outside of the picture, squeezed by much, too small to read, or on top of another"""
    wrong = []; T_ = m.texts; v = m.view
    for a, (r, px, squeeze, t) in enumerate(T_):
        if r[0] < 0 or r[2] > m.w + 1 or r[1] < 0 or r[3] > m.high + 1: wrong.append('outside: ' + t)
        if squeeze < .85: wrong.append('squeezed %.2f: %s' % (squeeze, t))
        if px < 9: wrong.append('%.1f dots high: %s' % (px, t))
        for q, _, _, o in T_[a + 1:]:
            if min(r[2], q[2]) - max(r[0], q[0]) > .5 and min(r[3], q[3]) - max(r[1], q[1]) > .5:
                hidden = v[4] > 0 and any(max(y[1], v[1] - 1) >= min(y[3], v[3] + 1) or y[1] < v[1] - 1 or y[3] > v[3] + 1 for y in (r, q))      # one of them scrolled out of view
                if not hidden: wrong.append('%s lies on %s' % (t, o))
    for r, i, part, n in m.hits:                                # a choice's word stays inside of its field
        if part != PICK: continue
        for q, _, _, t in T_:
            if r[0] < (q[0] + q[2]) / 2 < r[2] and r[1] < (q[1] + q[3]) / 2 < r[3] and (q[0] < r[0] or q[2] > r[2]): wrong.append('wider than its field: ' + t)
    if wrong: bad.append(where)
    print('BAD ' if wrong else 'ok  ', where, '; '.join(dict.fromkeys(wrong))[:900])

SIZES = [(1, 0), (1, 1), (2, 0), (3, 1), (0, 1)]                # times 240 lines, wide; 0: full screen
def pictures(only=None):
    m = Menu(); m.cmd('ID_MENU')
    for n, wide in SIZES:
        if only and (n, wide) not in only: continue
        m.cmd('ID_WIDE' if wide else 'ID_NARROW', .1); m.cmd(2000 + n if n else 'ID_FULL', .6)
        for ja in (0, 1):
            m.cmd('ID_UI_JAPANESE' if ja else 'ID_UI_CHINESE', .1); shots = []; m.tab(GAME_); m.cmd('ID_MENU', .1); m.cmd('ID_MENU', .4)
            for t in range(TUNE + 1):
                m.tab(t); name = '%dx%d %s tab %d' % (m.w, m.high, 'ja' if ja else 'zh', t); measure(m, name); shots.append(m.shot(None))
                if m.view[4] > 0:                               # the rest of it
                    m.key(UP); m.look(); time.sleep(.1); m.look(); measure(m, name + ' below'); shots.append(m.shot(None)); m.key(DOWN)
            w, h = shots[0].size; cols = 3 if n != 1 else 4; k = min(1, 2400 / cols / w)
            shots = [i.resize((int(w * k), int(h * k)), Image.LANCZOS) for i in shots]; w, h = shots[0].size
            s = Image.new('RGB', (cols * (w + 8), (len(shots) + cols - 1) // cols * (h + 8)), (90, 90, 90))
            for i, p in enumerate(shots): s.paste(p, (i % cols * (w + 8), i // cols * (h + 8)))
            s.save(R + '/build/play/menu-%dx%d-%s.png' % (m.w, m.high, 'ja' if ja else 'zh'))
    m.cmd('ID_UI_CHINESE', .1)
    if not n: m.cmd('ID_FULL')
    m.g.close()

def ds4(b=0x08, c=0): return 'report 1 01 80 80 80 80 %02X %02X 00 00 00' % (b, c)
def pad():
    f = os.environ['SF3_TEST_PADS'] = T + '/pads.txt'; open(f, 'w').close()
    def do(*l, w=.08):
        for x in l:
            with open(f, 'ab') as o: o.write((x + '\n').encode())
            time.sleep(w)
    tap = lambda b=8, c=0: do(ds4(b, c), ds4())
    m = Menu('1', '1t'); m.shot('menu-note.png'); do('plug 1 054C:09CC 14 usb x', ds4(), w=.4); m.shot('menu-note-pad.png')
    m.cmd('ID_MENU'); m.look()
    for want in (PICTURE, SOUND, LANG, TUNE): tap(8, 2); check('R1: tab %d' % want, m.look(lambda: m.page == want))
    tap(8, 1); check('L1: back one', m.look(lambda: m.page == LANG)); tap(8, 2); m.look(lambda: m.page == TUNE)
    for _ in range(20):
        if m.sel == NAME['T_UNITS']: break
        tap(4); m.look()
    tap(0x28); check('cross on the units: their page', m.look(lambda: m.page == UNIT)); time.sleep(.3)
    for size, wide in ((3, 1), (2, 0), (1, 0)):
        m.cmd('ID_WIDE' if wide else 'ID_NARROW', .1); m.cmd(2000 + size, .4)
        for ja in (0, 1):
            m.cmd('ID_UI_JAPANESE' if ja else 'ID_UI_CHINESE', .3); m.look(); n = '%dx%d-%s' % (m.w, m.high, 'ja' if ja else 'zh'); measure(m, 'one of the party ' + n); m.shot('menu-unit-%s.png' % n)
    m.cmd('ID_UI_CHINESE'); m.cmd('ID_WIDE', .1); m.cmd(2003, .4); m.look()
    tap(4); m.look(); level = m.texts[:]; tap(2); time.sleep(.2); m.look(); check('right: a level more', m.texts != level)
    tap(0x48); check('circle: back to the numbers', m.look(lambda: m.page == TUNE and m.sel == NAME['T_UNITS']))
    m.shot('menu-pad.png'); t = os.path.getmtime(T + '/settings.ini') if os.path.exists(T + '/settings.ini') else 0
    tap(0x48); time.sleep(.3); check('circle: out of the menu', os.path.getmtime(T + '/settings.ini') > t)
    m.g.close(); del os.environ['SF3_TEST_PADS']

cpp = open('runtime/host/menu.cpp', encoding='utf8').read()
NAME = {n: i for i, n in enumerate(re.findall(r'M_\w+', re.search(r'enum Row \{(.*?)M_ROWS', cpp, re.S)[1]))}
NAME.update({n: 100 + i for i, n in enumerate(re.findall(r'T_\w+', re.search(r'enum TuneRow \{(.*?)T_ROWS', open('runtime/host/tune_menu.h', encoding='utf8').read())[1]))})
def said(m, i):                                                 # what the control of a row shows
    r = m.hit(i, ROW); return [t for q, _, _, t in m.texts if r[1] < (q[1] + q[3]) / 2 < r[3] and q[0] >= r[0] and q[2] <= r[2]]
def tuned(m): return dict(x.split('=') for x in m.ini()['tune'].split(','))
def shut(m):                                                   # the settings are written when the menu closes
    f = T + '/settings.ini'; os.replace(f, f + '.was'); m.key(ESC)
    for _ in range(60):
        if os.path.exists(f) and os.path.getsize(f): time.sleep(.1); return True
        time.sleep(.03)
    os.replace(f + '.was', f); return False
def compare(m, how, want):
    i = {**m.ini(), **tuned(m)}
    for k, v in want.items(): check('%s: %s' % (how, k), i.get(k) == str(v), '' if i.get(k) == str(v) else 'is %s, not %s' % (i.get(k), v))

def keys():
    m = Menu(tune='exp=100,gold=100,friends=1,skill=1,keep=0,growth=0,fix=1,blood=0'); m.cmd('ID_MENU'); m.look()
    check('opens on going on', m.page == GAME_ and m.sel == NAME['M_BACK'])
    m.key(ENTER); time.sleep(.2); u.PostMessageW(m.h, 0x100, ESC, 0); time.sleep(.12); u.PostMessageW(m.h, 0x101, ESC, 0xC0000000); time.sleep(.3)      # the key as in the game: held for a moment
    if not check('enter: goes on; esc: opens again', os.path.exists(T + '/settings.ini') and (m.key(E), m.look(lambda: m.page == PICTURE))[1]): m.g.close(); return
    def to(i):
        for _ in range(20):
            if m.sel == NAME[i]: return True
            n = m.sel; m.key(DOWN); m.look(lambda: m.sel != n)
        raise SystemExit('NOT OK: not reached by keys: ' + i)
    def press(tab, *what):
        m.tab(tab)
        for i, k in what: to(i); m.key(*(k if isinstance(k, tuple) else (k,)))
        m.look()
    press(PICTURE, ('M_WINDOW', LEFT), ('M_WIDE', LEFT), ('M_WATER', ENTER), ('M_FILL', RIGHT), ('M_DETAIL', (RIGHT, RIGHT)), ('M_TEXTURE', RIGHT), ('M_SIXTY', RIGHT), ('M_FILTER', LEFT))
    press(SOUND, ('M_SPEED_ON', ENTER), ('M_SPEED', RIGHT), ('M_ENEMY', (RIGHT, RIGHT)), ('M_SMOOTH', LEFT), ('M_VOLUME', (RIGHT, RIGHT)))
    time.sleep(.15); m.look(); check('keys: the volume', '10%' in said(m, NAME['M_VOLUME']), said(m, NAME['M_VOLUME'])); m.key(LEFT, LEFT)
    press(LANG, ('M_LANG', LEFT), ('M_FONT', RIGHT), ('M_BOLD', ENTER), ('M_UI', RIGHT))
    press(TUNE, ('T_EXP', RIGHT), ('T_GOLD', (RIGHT, RIGHT)), ('T_FRIENDS', RIGHT), ('T_SKILL', (ENTER, ENTER)), ('T_KEEP', ENTER), ('T_GROWTH', ENTER), ('T_CURSE', ENTER), ('T_FIX', ENTER), ('T_ENEMIES', RIGHT))
    time.sleep(.15); m.look(); check('keys: the enemies', m.hit(NAME['T_ENEMIES'], PICK, 1) is not None)
    to('T_MONEY'); a = said(m, NAME['T_MONEY']); m.key(RIGHT); time.sleep(.15); m.look(); check('keys: the money', said(m, NAME['T_MONEY']) != a, '%s %s' % (a, said(m, NAME['T_MONEY'])))
    check('esc: out of the menu', shut(m))
    compare(m, 'keys', dict(window=2, wide=0, water=0, fill=1, detail=2, texture=1, sixty=1, filter=0, speed_on=1, speed=175, enemy_speed=200, smooth=0, lang=0, font='MingLiU', bold=1, ui=1, exp=150, gold=200, friends=2, skill=3, keep=1, growth=1, uncurse=1, fix=0))
    m.cmd('ID_MENU'); m.tab(TUNE); to('T_RESET'); m.key(ENTER); m.cmd('ID_KEYS'); m.look(lambda: m.page == KEYS); check('the key page from the menu bar', m.page == KEYS); m.key(ESC); check('esc: back to the tab before', m.look(lambda: m.page == TUNE))
    m.key(E); check('E goes on to the keys', m.look(lambda: m.page == KEYS)); m.key(ESC); m.look(lambda: m.page == TUNE); check('esc: out', shut(m)); compare(m, 'back to the original', dict(exp=100, gold=100, friends=1, skill=1, keep=0, growth=0, fix=1))
    m.cmd('ID_TUNE'); check('the numbers from the menu bar', m.look(lambda: m.page == TUNE)); check('esc: out', shut(m)); m.g.close()

def mouse():
    m = Menu(tune='exp=100,gold=100,friends=1,skill=1,keep=0,growth=0,fix=1,blood=0'); m.cmd('ID_MENU'); m.look(); time.sleep(.2); m.look()
    r = m.hit(NAME['M_KEYS'], ROW); m.mouse(0x200, r[0] + 20, r[1] + 20); check('the mouse chooses what is below it', m.look(lambda: m.sel == NAME['M_KEYS']))
    m.key(UP); m.look(lambda: m.sel == NAME['M_FULL']); m.mouse(0x200, r[0] + 20, r[1] + 20, .2); m.look(); check('at rest it does not', m.sel == NAME['M_FULL'])
    m.click(m.hit(NAME['M_FULL'], ROW)); check('full screen', m.look(lambda: m.w > 1290 or m.high > 800), '%dx%d' % (m.w, m.high)); time.sleep(.4); m.look(); m.click(m.hit(NAME['M_FULL'], ROW)); time.sleep(.4); check('and back', m.look(lambda: m.w == 1280), '%dx%d' % (m.w, m.high))
    def on(tab, *what):
        m.look(); m.click(m.hit(-1, TAB, tab)); m.look(lambda: m.page == tab); time.sleep(.2); m.look()
        for i, part, n in what:
            m.look(); h = m.hit(NAME[i], part, n)
            if h: m.click(h)
            else: check('reached by the mouse: ' + i, False)
            time.sleep(.05)
        time.sleep(.1); m.look()
    on(PICTURE, ('M_WATER', ROW, 0), ('M_FILL', ROW, 0), ('M_DETAIL', MORE, 0), ('M_TEXTURE', PICK, 2), ('M_SIXTY', PICK, 1), ('M_FILTER', PICK, 0), ('M_WIDE', PICK, 0)); time.sleep(.4); m.look(); m.click(m.hit(NAME['M_WINDOW'], MORE)); time.sleep(.4); m.look()
    check('the panel fits the new size', m.high > 900, '%dx%d' % (m.w, m.high))
    on(SOUND, ('M_SPEED_ON', ROW, 0), ('M_SPEED', LESS, 0), ('M_ENEMY', PICK, 3), ('M_SMOOTH', ROW, 0))
    v = m.hit(NAME['M_VOLUME'], SLIDE); y = (v[1] + v[3]) / 2; m.mouse(0x201, v[0] + 3, y); m.mouse(0x200, v[0] + (v[2] - v[0]) * .6, y + 60, .2); m.look(); check('the volume is dragged', '60%' in said(m, NAME['M_VOLUME']), said(m, NAME['M_VOLUME']))
    m.mouse(0x200, v[0] - 30, y, .15); m.mouse(0x202, v[0] - 30, y); m.mouse(0x200, v[2], y, .2); m.look(); check('and let go', '0%' in said(m, NAME['M_VOLUME']))
    on(LANG, ('M_LANG', PICK, 0), ('M_FONT', MORE, 0), ('M_BOLD', ROW, 0), ('M_UI', PICK, 1))
    on(TUNE); hidden = m.view[4] > 0
    on(TUNE, ('T_EXP', MORE, 0), ('T_GOLD', PICK, 3), ('T_FRIENDS', PICK, 2), ('T_SKILL', PICK, 1))
    if hidden:
        r = m.hit(NAME['T_EXP'], ROW); u.PostMessageW(m.h, 0x20A, -1200 << 16, 0); time.sleep(.2); m.look(); check('the wheel scrolls', m.hit(NAME['T_EXP'], ROW) != r)
    for i in ('T_KEEP', 'T_GROWTH', 'T_CURSE', 'T_FIX'): m.click(m.hit(NAME[i], ROW)); time.sleep(.05); m.look()
    u.PostMessageW(m.h, 0x20A, 1200 << 16, 0); time.sleep(.2); m.look(); h = m.hit(NAME['T_MONEY'], MORE); a = said(m, NAME['T_MONEY'])
    m.mouse(0x201, (h[0] + h[2]) / 2, (h[1] + h[3]) / 2, 1); m.mouse(0x202, 0, 0, .2); m.look(); check('an arrow held goes on', int(said(m, NAME['T_MONEY'])[-1]) > int(a[-1]) + 300, '%s %s' % (a, said(m, NAME['T_MONEY'])))
    on(GAME_); check('esc: out of the menu', shut(m))
    compare(m, 'mouse', dict(window=4, wide=0, water=0, fill=1, detail=1, texture=2, sixty=1, filter=0, speed_on=1, speed=140, enemy_speed=300, smooth=0, lang=0, font='MingLiU', bold=1, ui=1, exp=150, gold=300, friends=3, skill=2, keep=1, growth=1, uncurse=1, fix=0))
    m.g.close()

if __name__ == '__main__':
    what = sys.argv[1:] or ['pictures', 'pad', 'keys', 'mouse']
    for w in what: globals()[w]()
    print('NOT OK: %s' % ', '.join(bad) if bad else 'all right'); sys.exit(bool(bad))
