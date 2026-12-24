"""The updater, against a server on this computer that plays GitHub:  python -X utf8 tests/update.py [CASE ...]
Needs dist/SF3-PC-Origin (tools/package.py). Every case gets its own copy with a player's files in it, which must come through."""
import hashlib, http.server, json, os, shutil, sys, threading, zipfile; sys.path[:0] = ['tests']
from window import *
P = R + '/build/play/更新 測試'; SRC = R + '/dist/SF3-PC-Origin'; NOW = open(R + '/runtime/include/version.h').read().split('"')[1]; NEXT = NOW[:-1] + '9'
S = {}; ASKED = []
class Server(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s):
        ASKED.append((s.path, dict(s.headers))); b = S.get(s.path)
        if b is None: s.send_error(404); return
        s.send_response(200); s.send_header('Content-Length', str(len(b))); s.end_headers()
        try:
            if S.get('cut') and s.path.endswith('.zip'): s.wfile.write(b[:len(b) // 2]); s.close_connection = True; return
            for i in range(0, len(b), 200000):
                s.wfile.write(b[i:i + 200000])
                if S.get('slow') and s.path.endswith('.zip'): time.sleep(.2)
        except OSError: pass
web = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Server); threading.Thread(target=web.serve_forever, daemon=True).start(); U = 'http://127.0.0.1:%d' % web.server_port
def release(change=None, version=NEXT, exe=None, body='', digest=None):
    f = {}
    for d, _, fs in os.walk(SRC):
        for n in fs: q = os.path.join(d, n); f['SF3-PC-Origin/' + os.path.relpath(q, SRC).replace('\\', '/')] = open(q, 'rb').read()
    k = 'SF3-PC-Origin/SF3-PC-Origin.exe'; f[k] = exe or f[k].replace(NOW.encode() + b'\0', version.encode() + b'\0').replace(NOW.encode('utf-16le') + b'\0\0', version.encode('utf-16le') + b'\0\0')
    f['SF3-PC-Origin/lang/sc1jp.zh-TW.txt'] += b'\n; newer\n'; f['SF3-PC-Origin/lang/added.txt'] = b'new here'; f.update(change or {})
    import io; o = io.BytesIO()
    with zipfile.ZipFile(o, 'w', zipfile.ZIP_DEFLATED, compresslevel=1) as z:
        for n, b in f.items(): z.writestr(n, b)
    b = o.getvalue(); S.clear(); S['/f.zip'] = b
    S['/latest'] = json.dumps({'tag_name': 'v' + version, 'body': body or '前言\r\n\r\n## %s 更新內容\r\n- **第一項**：說明 \\"引號\\"\r\n  - 細項 `程式`\r\n\r\n**從舊版更新**：不該出現\r\n\r\n## 下載\r\n不該出現' % version,
                               'assets': [{'name': 'SF3-PC-Origin_v%s.zip' % version, 'size': len(b), 'digest': 'sha256:' + (digest or hashlib.sha256(b).hexdigest()), 'browser_download_url': U + '/f.zip'}]}).encode()
    return f
def tree(d): return {os.path.relpath(os.path.join(a, n), d).replace('\\', '/'): hashlib.md5(open(os.path.join(a, n), 'rb').read()).hexdigest() for a, _, fs in os.walk(d) for n in fs if not os.path.relpath(a, d).startswith('update')}
class Launcher(Game):
    def __init__(s, name, exe='SF3-PC-Origin.exe', env={}, fresh=True):
        s.d = P + '/' + name
        if fresh:
            shutil.rmtree(s.d, ignore_errors=True); shutil.copytree(SRC, s.d)
            if exe != 'SF3-PC-Origin.exe': os.rename(s.d + '/SF3-PC-Origin.exe', s.d + '/' + exe)
            for n, b in {'saves/SF3.bup': b'my save', 'saves/quick/sc1jp.state': b'quick', 'settings.ini': b'volume=55\n', 'games/sc1jp.sf3': b'made', 'games/sc3jp.faces': b'faces', 'lang/sc1jp.pic': b'pic'}.items():
                os.makedirs(os.path.dirname(s.d + '/' + n), exist_ok=True); open(s.d + '/' + n, 'wb').write(b)
        s.before = tree(s.d); s.exe = s.d + '/' + exe
        s.p = subprocess.Popen([s.exe], cwd=s.d, env={**os.environ, 'SF3_UPDATE_URL': U + '/latest', **env}); s.h = s.wait('SF3-PC-OriginLauncher'); time.sleep(.7)
    def wait(s, cls, t=60, pid=None):
        for _ in range(t * 10):
            h = None
            while h := u.FindWindowExW(None, h, cls, None):
                p = W.DWORD(); u.GetWindowThreadProcessId(h, C.byref(p))
                if p.value == (pid or s.p.pid): return h
            time.sleep(.1)
    def of(s, h, i): b = C.create_unicode_buffer(9000); u.SendMessageW(u.GetDlgItem(h, i), 0xD, 9000, C.addressof(b)); return b.value
    def open(s): u.PostMessageW(s.h, 0x111, 302, 0); s.w = s.wait('SF3-PC-OriginUpdate', 5); time.sleep(.3)
    def go(s): u.PostMessageW(s.w, 0x111, 104, 0)
    def said(s, t=60):                          # the message box, and away with it
        h = s.wait('#32770', t)
        if not h: return None
        time.sleep(.2); v = s.of(h, 0xFFFF); u.PostMessageW(h, 0x10, 0, 0); time.sleep(.4); return v
def others(exe):                                # processes of this file or of what took its place
    o = subprocess.run(['powershell', '-NoProfile', '-Command', "Get-Process | ? { $_.Path -like '*\\play\\更新 測試\\*' } | % { \"$($_.Id)|$($_.Path)\" }"], capture_output=True, text=True, encoding='mbcs').stdout
    return [int(l.split('|')[0]) for l in o.split('\n') if '|' in l]
def end():
    for p in others(''): subprocess.run(['taskkill', '/F', '/PID', str(p)], capture_output=True)
FAILED = []
def check(name, **k):
    bad = [a for a, b in k.items() if not b]; print(name, 'ok' if not bad else 'FAILED ' + ', '.join(bad), flush=True); FAILED.extend(bad)
def kept(s, new, own=('SF3-PC-Origin.exe',)):
    a = tree(s.d); return all(a.get(n) == s.before[n] for n in s.before if n.startswith(('saves/', 'games/')) or n == 'lang/sc1jp.pic')
def swapped(name, exe='SF3-PC-Origin.exe'):
    f = release(); s = Launcher(name, exe); label = s.of(s.h, 302); s.open(); notes = s.of(s.w, 102); shot(s.w, R + '/build/play/up-window.png'); shot(s.h, R + '/build/play/up-launcher.png')
    s.go()
    try: s.p.wait(60); gone = True
    except subprocess.TimeoutExpired: gone = False
    time.sleep(1); new = others(''); a = tree(s.d); h = s.wait('SF3-PC-OriginLauncher', 5, new[0]) if new else None
    if h: shot(h, R + '/build/play/up-after.png')
    want = {n[14:].replace('SF3-PC-Origin.exe', exe): hashlib.md5(b).hexdigest() for n, b in f.items()}
    check(name, label=NEXT in label, notes='・第一項：說明 "引號"' .replace('"', '\\"') in notes and '細項 程式' in notes and '不該' not in notes, old_ends=gone, one_new=len(new) == 1 and bool(h), files=all(a.get(n) == m for n, m in want.items()), kept=kept(s, f), settings=b'volume=55' in open(s.d + '/settings.ini', 'rb').read(),
          journal=not os.path.exists(s.d + '/update/swapping'), tidy=sorted(os.listdir(s.d + '/update')) == ['old'], old=os.path.exists(s.d + '/update/old/' + exe) and os.path.exists(s.d + '/update/old/lang/sc1jp.zh-TW.txt'), polite=ASKED[-1][1].get('User-Agent') == 'SF3-PC-Origin')
    end()
def refused(name, words, prepare, env={}, then=None):
    release(); prepare(); s = Launcher(name, env=env); s.open(); hold = then(s) if then else None; s.go(); m = s.said() or ''; a = tree(s.d); a.pop('settings.ini', None); b = dict(s.before); b.pop('settings.ini', None); b.pop('logs/convert.txt', None); a.pop('logs/convert.txt', None)
    check(name, message=words in m, all_as_before=a == b, still_runs=s.p.poll() is None, alone=len(others('')) == 1, journal=not os.path.exists(s.d + '/update/swapping'))
    if words not in m: print('   said:', m)
    if hold: hold.close()
    end()
def cut(name, n):
    release(); s = Launcher(name, env={'SF3_UPDATE_STOP': str(n)}); before = s.before; s.open(); s.go(); s.p.wait(60); mid = tree(s.d)
    t = Launcher(name, fresh=False); a = tree(t.d); [x.pop('settings.ini', None) for x in (a, before)]; shot(t.h, R + '/build/play/up-cut.png')
    check(name, was_cut=mid != before and s.p.returncode == 9, put_back=a == before, journal=not os.path.exists(s.d + '/update/swapping')); end()
def quiet(name):
    release(); s = Launcher(name); s.open(); u.PostMessageW(s.w, 0x111, 105, 0); time.sleep(.6); label = s.of(s.h, 302); end(); ini = open(s.d + '/settings.ini', encoding='utf8').read()
    s = Launcher(name, fresh=False); again = s.of(s.h, 302); s.open(); offered = NEXT in s.of(s.w, 101); u.SendMessageW(u.GetDlgItem(s.w, 103), 0xF5, 0, 0); time.sleep(.4); end(); n = len(ASKED)
    s = Launcher(name, fresh=False); off = len(ASKED) == n; s.open(); time.sleep(1); asked = len(ASKED) == n + 1 and NEXT in s.of(s.w, 101); end()
    check(name, skipped='檢查更新' in label and '檢查更新' in again and 'update_skip=' + NEXT in ini, but_shown_when_asked=offered, off_asks_nothing=off, by_hand=asked)
def answers(name):
    r = {}
    for k, b in {'newest': json.dumps({'tag_name': 'v' + NOW, 'body': '', 'assets': []}).encode(), 'older': b'{"tag_name":"v0.9.0"}', 'garbage': b'{"tag_name": "v9.9.9", "assets": [', 'none': None, 'elsewhere': json.dumps({'tag_name': 'v9.9.9', 'assets': [{'name': 'SF3-PC-Origin_v9.9.9.zip', 'size': 5, 'digest': 'sha256:' + '0' * 64, 'browser_download_url': 'http://example.com/x.zip'}]}).encode()}.items():
        S.clear(); S.update({'/latest': b} if b is not None else {}); s = Launcher(name); s.open(); r[k] = s.of(s.w, 101); end()
    release(body='## %s 更新內容\n- a\n<!-- sf3:reconvert %s --><!-- sf3:quicksaves %s -->' % (NEXT, NEXT, NOW)); s = Launcher(name); s.open(); t = s.of(s.w, 102); end()
    check(name, newest=r['newest'] == '已經是最新版' == r['older'], failed=r['garbage'] == r['none'] == r['elsewhere'] == '無法取得版本資訊', reconvert='重新轉換一次' in t, not_quicksaves='即時存檔' not in t)
def cancel(name):
    release(); S['slow'] = 1; s = Launcher(name); s.open(); s.go(); time.sleep(1.5); shot(s.h, R + '/build/play/up-loading.png'); u.PostMessageW(s.h, 0x111, 300, 0); time.sleep(1.5); a = tree(s.d); a.pop('settings.ini'); s.before.pop('settings.ini')
    check(name, as_before=a == s.before, runs=s.p.poll() is None, tidy=not os.path.exists(s.d + '/update/release.zip')); end()
def held(s): return open(s.d + '/lang/sc1jp.zh-TW.txt', 'rb')            # Python shares no deleting: it cannot be moved
old = R + '/build/play/v131.exe'
CASES = {'success': lambda n: swapped(n), 'renamed': lambda n: swapped(n, '光明力量.exe'), 'cut3': lambda n: cut(n, 1), 'cutexe': lambda n: cut(n, 2), 'quiet': quiet, 'answers': answers, 'cancel': cancel,
         'digest': lambda n: refused(n, '不一致', lambda: release(digest='1' * 64)), 'half': lambda n: refused(n, '下載沒有完成', lambda: S.update(cut=1)), 'gone': lambda n: refused(n, '下載沒有完成', lambda: S.pop('/f.zip')),
         'own': lambda n: refused(n, '內容不對', lambda: release({'SF3-PC-Origin/saves/SF3.bup': b'x'})), 'outside': lambda n: refused(n, '內容不對', lambda: release({'SF3-PC-Origin/../../x.txt': b'x'})), 'made': lambda n: refused(n, '內容不對', lambda: release({'SF3-PC-Origin/games/sc1jp.sf3': b'x'})),
         'broken': lambda n: refused(n, '已還原', lambda: release(exe=b'MZ not a program')), 'silent': lambda n: refused(n, '已還原', lambda: release(exe=open(old, 'rb').read())), 'locked': lambda n: refused(n, '已還原', lambda: None, then=held)}
if __name__ == '__main__':
    os.makedirs(P, exist_ok=True)
    for c in sys.argv[1:] or CASES: CASES[c](c)
    print('failed:', FAILED)
