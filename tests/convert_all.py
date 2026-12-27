"""全部轉換… in the player's first window:  python -X utf8 tests/convert_all.py [CASE ...]
The real program in folders of its own (build/ja/p/all_*), driven by messages, three at a time. Needs dist/SF3-PC-Origin (tools/package.py) for
the converter's Python. Real drives are not used: folders stand for them (SF3_TEST_DRIVES). Pictures: build/ja/all_*.png."""
import concurrent.futures as F, filecmp, re, shutil, sys, threading, traceback; sys.path[:0] = ['tests']
from window import *
P = R + '/build/ja/p/all_'; ID = ['sc1jp', 'sc2jp', 'sc3jp', 'scpjp']; CUE = [D + '/SHINING_FORCE_3_%s.CUE' % c for c in '123P']
YES, NO, OK, CANCEL = 6, 7, 1, 2; USED = set()
u.IsWindow.restype = C.c_int
def write(p, b):
    os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(b if isinstance(b, bytes) else b.encode())
def cue(p, bin, mode='MODE1/2352'): write(p, 'FILE "%s" BINARY\n  TRACK 01 %s\n    INDEX 01 00:00:00\n' % (bin, mode)); return p
def short(d, k):                                        # a disc that is known and cannot be read to the end
    write(d + '/short%d.bin' % k, open(CUE[k][:-3] + 'BIN', 'rb').read(2352 * 200)); return cue(d + '/short%d.cue' % k, 'short%d.bin' % k)
def foreign(d): write(d + '/foreign.bin', b'SEGA SEGASATURN '.ljust(32) + b'T-12345G  V1.000'.ljust(4000)); return cue(d + '/foreign.cue', 'foreign.bin', 'MODE1/2048')
def pythons(d):                                         # those still running from this folder
    o = subprocess.run(['powershell', '-NoProfile', '-Command', '[Console]::OutputEncoding=[Text.Encoding]::UTF8;(Get-Process python -ErrorAction SilentlyContinue).Path'], capture_output=True).stdout.decode()
    return sum(os.path.normcase(l.strip()).startswith(os.path.normcase(os.path.abspath(d)) + os.sep) for l in o.splitlines())
class All(Game):
    def __init__(s, name, ui=0, discs={}, fresh=True):
        USED.add(name); s.d = P + name; s.name = name; s.ui = ui
        if fresh:
            shutil.rmtree(s.d, ignore_errors=True); os.makedirs(s.d + '/lang'); shutil.copytree(R + '/dist/SF3-PC-Origin/converter', s.d + '/converter')
            for f in os.listdir(s.d + '/converter'):
                if f.endswith('.py'): shutil.copy2(R + '/converter/' + f, s.d + '/converter/' + f)
            os.makedirs(s.d + '/games')
            for f in ID + ['portraits']: shutil.copy2(R + '/games/%s.json' % f, s.d + '/games')
            shutil.copy2(R + '/build/native/native.exe', s.d + '/SF3-PC-Origin.exe')
            write(s.d + '/settings.ini', 'volume=0\nupdate_check=0\nui=%d\nlang=%d\n' % (ui, not ui) + ''.join('disc%d=%s\n' % (k + 1, CUE[k]) for k in discs))
            for k, b in discs.items(): write(s.sf3(k), b)
    def start(s, all=None, **env):
        if all: env['SF3_LAUNCHER_ALL'] = '|'.join(all)
        s.p = subprocess.Popen([s.d + '/SF3-PC-Origin.exe'], cwd=s.d, env={**os.environ, 'SF3_UPDATE_URL': 'http://127.0.0.1:9/', **env})
        import atexit; atexit.register(s.p.kill)
        s.h = s.until(lambda: s.find('SF3-PC-OriginLauncher'), 20); s.seen = [-1]; threading.Thread(target=s.watch, daemon=True).start(); return s
    def watch(s):                                       # the bar: every value it had while it was to be seen
        b = u.FindWindowExW(s.h, None, 'msctls_progress32', None)
        while s.p.poll() is None:
            v = u.SendMessageW(b, 0x408, 0, 0) if u.IsWindowVisible(b) else -1
            if not s.seen or s.seen[-1] != v: s.seen.append(v)
            time.sleep(.03)
    def forward(s): v = [x for x in s.seen if x >= 0]; return v == sorted(v) and len(v) > 1
    def until(s, f, t=150):
        for _ in range(t * 20):
            r = f()
            if r: return r
            time.sleep(.05)
        raise TimeoutError(s.name)
    def busy(s): return bool(u.IsWindowVisible(u.GetDlgItem(s.h, 300)))
    def sf3(s, k): return s.d + '/games/%s.sf3' % ID[k]
    def has(s, k): return os.path.exists(s.sf3(k))
    def command(s, i): u.PostMessageW(s.h, 0x111, i, 0)
    def box(s, t=150):                                  # the next message: its text
        s.m = s.until(lambda: s.find('#32770'), t); time.sleep(.25); b = C.create_unicode_buffer(3000); u.SendMessageW(u.GetDlgItem(s.m, 0xFFFF), 0xD, 3000, C.addressof(b)); return b.value
    def answer(s, i):                                   # a lone OK has the number of cancel
        m = s.m; u.PostMessageW(m, 0x111, i if u.GetDlgItem(m, i) else CANCEL, 0); s.until(lambda: not u.IsWindow(m), 10)
    def idle(s): s.until(lambda: not s.busy()); time.sleep(.2); assert not s.find('#32770'), 'a message nobody expected: ' + s.box()
    def shot(s, name): time.sleep(.3); shot(s.h, R + '/build/ja/all_%s.png' % name)
    def settings(s): return dict(re.findall(r'^disc(\d)=(.*?)\r?$', open(s.d + '/settings.ini', encoding='utf-8').read(), re.M))
    def halves(s): return [f for x in ('games', 'discs') if os.path.isdir(s.d + '/' + x) for f in os.listdir(s.d + '/' + x) if f.endswith('.new')]
    def end(s):
        if s.p.poll() is None: u.PostMessageW(s.h, 0x10, 0, 0)
        s.p.wait(10); assert not s.halves(), s.halves()
ONE = {}                                                # disc 1 as each case converted it: all the same in the end
def one(s): ONE[s.name] = open(s.sf3(0), 'rb').read()
def single():                                           # as before, without any of this
    s = All('single'); s.start(SF3_LAUNCHER_CUE=CUE[0]); s.until(s.busy, 10); s.idle(); s.shot('zh_single'); one(s)
    d = s.d + '/in'; short(d, 1); short(d, 2)               # the menu, and the dialog with two files chosen: both cannot be converted
    s.command(305); m = s.until(lambda: s.find('#32768'), 10); time.sleep(.3); shot(m, R + '/build/ja/all_zh_menu.png'); u.PostMessageW(s.h, 0x1F, 0, 0); s.until(lambda: not u.IsWindowVisible(m), 10)
    s.command(306); m = s.until(lambda: s.find('#32770'), 10); time.sleep(1); b = C.create_unicode_buffer('"%s" "%s"' % tuple(os.path.abspath('%s/short%d.cue' % (d, k)) for k in (2, 1)))
    u.SendMessageW(u.GetDlgItem(m, 1148), 0xC, 0, C.addressof(b)); u.PostMessageW(m, 0x111, 1, 0); s.until(lambda: not u.IsWindow(m), 15)
    t = s.box(); s.answer(OK); s.idle(); assert '第二部' in t and '第三部' in t and '第一部' not in t, t; s.end(); return 'and the dialog: ' + t.split('\n')[0]
def four():                                         # all of them, in the wrong order; the same as converted one by one
    s = All('four'); s.start(); s.shot('zh_idle'); s.end()
    s.start([CUE[k] for k in (3, 1, 2, 0)]); s.until(lambda: s.has(0) and not s.has(3)); s.shot('zh_run'); t = [time.time()]
    order = [s.until(lambda: s.has(k)) and (s.has(k) and not any(s.has(j) for j in range(k + 1, 4))) for k in range(4)]; s.idle(); s.shot('zh_done')
    assert all(order), order; assert s.settings() == {str(k + 1): CUE[k] for k in range(4)}, s.settings(); assert s.forward() and max(s.seen) == 100, s.seen; s.end()
    x = None; r = []; one(s)
    for f in [i + '.sf3' for i in ID[1:]] + ['sc3jp.faces', 'sc2jp.blood']:
        a, b = s.d + '/games/' + f, R + '/build/native/games/' + f
        if f.endswith('.sf3') and not filecmp.cmp(a, b, False):         # that one is not the newest: converted by itself now
            x = x or All('one'); b = x.d + '/games/' + f; x.start(SF3_LAUNCHER_CUE=CUE[ID.index(f[:5])]); x.until(x.busy, 10); x.idle(); x.end(); r.append(f)
        assert filecmp.cmp(a, b, False), f + ' differs'
    return 'the same as in build/native/games' + (', singly converted: ' + ', '.join(r) if r else '')
def mixed():                                            # good ones among others, in Japanese
    s = All('mixed', 1); s.start(); s.shot('ja_idle'); s.end(); d = s.d + '/in'
    s.start([foreign(d), cue(d + '/broken.cue', 'gone.bin'), short(d, 2), CUE[0], CUE[0], short(d, 1)]); s.until(lambda: max(s.seen) > 15); s.shot('ja_run')
    t = s.box(); shot(s.m, R + '/build/ja/all_ja_box.png'); s.answer(OK); s.idle(); s.shot('ja_done')
    for w in ('foreign.cue', 'T-12345G', 'broken.cue', 'SHINING_FORCE_3_1.CUE', 'シナリオ1', 'シナリオ2', 'シナリオ3'): assert w in t, (w, t)
    assert [s.has(k) for k in range(4)] == [1, 0, 0, 0] and list(s.settings()) == ['1']; assert s.forward(), s.seen; one(s)
    l = open(s.d + '/logs/convert.txt', encoding='utf-8').read(); assert l.count('====') == 4 and l.index('シナリオ2') < l.index('シナリオ3'), l
    s.end(); return t.replace('\n', ' | ')
def again():                                            # converted already: the three answers
    s = All('again', discs={0: b'old'}); d = s.d + '/in'; q = [CUE[0], short(d, 1)]; old = lambda: open(s.sf3(0), 'rb').read() == b'old'
    s.start(q); t = s.box(); shot(s.m, R + '/build/ja/all_zh_ask.png'); s.answer(CANCEL); s.idle(); assert old() and '第一部' in t and '第二部' not in t, t; s.end()
    s.start(q); s.box(); s.answer(NO); t = s.box(); s.answer(OK); s.idle(); assert old() and '第二部' in t and '第一部' not in t, t; s.end()
    s.start(q[:1]); s.box(); s.answer(NO); t = s.box(); s.answer(OK); s.idle(); assert old() and '都已經轉換好了' in t, t; s.end()
    s.start(q[:1]); s.box(); u.PostMessageW(s.h, 0x10, 0, 0); s.until(lambda: s.p.poll() is None and leave(s), 10); s.p.wait(5); assert old()      # closed while the question stands
    s.start(q[:1]); s.box(); s.answer(YES); s.idle(); one(s); s.end(); return 'cancel, no, no with nothing left, closed at the question, yes'
def leave(s):                                           # answers yes to: cancel and leave?
    h = None
    while h := u.FindWindowExW(None, h, '#32770', None):
        p = W.DWORD(); u.GetWindowThreadProcessId(h, C.byref(p)); b = C.create_unicode_buffer(500)
        if p.value != s.p.pid: continue
        u.SendMessageW(u.GetDlgItem(h, 0xFFFF), 0xD, 500, C.addressof(b))
        if '離開' in b.value: u.PostMessageW(h, 0x111, YES, 0); return True
def cancel():                                           # in the middle of the second; then closing the window in the middle
    s = All('cancel'); s.start([CUE[1], CUE[0], CUE[3]]); s.until(lambda: s.has(0)); time.sleep(3); n = pythons(s.d); s.command(300); t = time.time(); s.idle(); t = time.time() - t; s.shot('zh_cancel')
    assert n and not pythons(s.d) and [s.has(k) for k in range(4)] == [1, 0, 0, 0] and list(s.settings()) == ['1'] and s.forward(), (n, s.settings(), s.seen)
    assert u.IsWindowEnabled(u.GetDlgItem(s.h, 100)); s.end()
    s.start([CUE[3], CUE[1]]); s.until(lambda: max(s.seen) > 5); n = pythons(s.d); u.PostMessageW(s.h, 0x10, 0, 0); s.until(lambda: leave(s), 10); c = time.time(); s.p.wait(10); c = time.time() - c; time.sleep(.5)
    assert n and not pythons(s.d) and s.has(0) and not s.has(1), n; s.end(); return 'stopped in %.1f s, closed in %.1f s' % (t, c)
def drives():                                           # one that gets the next disc, one that stays empty
    s = All('drives'); a, b = s.d + '/drive a', s.d + '/drive b'; os.makedirs(a); os.makedirs(b); E = {'SF3_TEST_DRIVES': a + '|' + b}
    put = lambda k: cue(a + '/disc.cue', os.path.relpath(CUE[k][:-3] + 'BIN', a).replace('\\', '/'))
    s.start(**E); s.command(307); t = s.box(); assert '沒有找到' in t, t; s.answer(OK); s.idle()
    put(0); s.command(307); s.until(lambda: max(s.seen) > 3); s.shot('zh_drive'); t = s.box(); shot(s.m, R + '/build/ja/all_zh_next.png'); first = max(s.seen)
    assert '沒有新的' not in t and '第一部' not in t and '第二部' in t and s.has(0) and s.settings()['1'].endswith('discs/sc1jp.cue'), t
    one(s)
    s.answer(OK); t = s.box(); assert '沒有新的' in t, t                                     # the same disc
    foreign(a); os.remove(a + '/disc.cue'); s.answer(OK); t = s.box(); assert '沒有新的' in t, t; os.remove(a + '/foreign.cue')
    short(a, 1); s.answer(OK); t = s.box(); assert '無法讀取的地方' in t and '沒有新的' not in t, t            # it fails and stays on the list
    s.answer(CANCEL); t = s.box(); s.answer(OK); s.idle(); assert '第一部' in t and '第二部' in t, t; assert first == 100, s.seen; os.remove(a + '/short1.cue')
    i = s.d + '/discs/sc1jp-data.bin'; was = os.path.getmtime(i), os.path.getsize(i)                    # again, given up while the disc is read: the image it plays from stays
    put(0); s.command(307); s.box(); s.answer(YES); s.until(lambda: os.path.exists(i + '.new')); s.command(300); s.idle(); assert (os.path.getmtime(i), os.path.getsize(i)) == was and not s.halves()
    s.command(307); s.box(); s.answer(NO); t = s.box(); assert '都已經轉換好了' in t and '第二部' in t, t; s.answer(CANCEL); s.idle()       # nothing left in the drive, offers the next
    s.command(307); s.box(); s.answer(NO); s.box(); u.PostMessageW(s.h, 0x10, 0, 0); s.until(lambda: leave(s), 10); s.p.wait(5); s.end()
    s.start(**E); s.command(307); s.box(); s.answer(YES); s.until(lambda: os.path.exists(i + '.new')); u.PostMessageW(s.h, 0x10, 0, 0); s.until(lambda: leave(s), 10); s.p.wait(5); s.end(); return 'bar at the first offer: %d' % first
CASES = [four, single, mixed, drives, cancel, again]
def run(f):
    t = time.time()
    try: r = f(); return '%-7s ok      %3.0f s  %s' % (f.__name__, time.time() - t, r), 0
    except Exception: return '%-7s NOT OK  %3.0f s\n%s' % (f.__name__, time.time() - t, traceback.format_exc()), 1
if __name__ == '__main__':
    t = time.time(); bad = 0
    with F.ThreadPoolExecutor(3) as e:
        for x in F.as_completed([e.submit(run, f) for f in CASES if not sys.argv[1:] or f.__name__ in sys.argv[1:]]): bad += x.result()[1]; print(x.result()[0], flush=True)
    if any(b != next(iter(ONE.values())) for b in ONE.values()): bad += 1; print('disc 1 differs', {k: len(b) for k, b in ONE.items()})
    else: print('disc 1 the same in', ', '.join(ONE))
    for d in USED: shutil.rmtree(P + d, ignore_errors=True) if not bad else None
    print('%.0f s' % (time.time() - t), 'NOT OK' if bad else 'ok'); sys.exit(bad > 0)
