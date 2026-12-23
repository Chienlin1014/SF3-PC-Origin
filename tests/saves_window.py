"""The window for bringing saves in, in the player's program:  python -X utf8 tests/saves_window.py MY.bup KRONOS SSF_FOLDER
Works on copies in build/play/savewin; pictures go to build/play/sw-*.png."""
import os, shutil, sys; sys.path[:0] = ['tests']
from window import *
mine, kronos, ssf = sys.argv[1:4]
T = R + '/build/play/savewin'; shutil.rmtree(T, ignore_errors=True); os.makedirs(T + '/saves'); os.makedirs(T + '/kronos')
shutil.copy('build/native/native.exe', T + '/SF3-PC-Origin.exe'); shutil.copy(mine, T + '/saves/SF3.bup'); shutil.copy(kronos, T + '/kronos/bkram.bin')
shutil.copytree(ssf + '/Backup', T + '/ssf/Backup')
class Launcher(Game):
    def __init__(s):
        s.p = subprocess.Popen([T + '/SF3-PC-Origin.exe'], cwd=T, env={**os.environ, 'LOCALAPPDATA': T})
        import atexit; atexit.register(s.p.kill)
        s.h = s.wait('SF3-PC-OriginLauncher')
    def wait(s, cls):
        for _ in range(60):
            time.sleep(.1); h = s.find(cls)
            if h: time.sleep(.3); return h
    def path(s, p): s.type(101, p); time.sleep(1.2)
    def press(s, i, name):                                  # and the message that comes of it
        u.PostMessageW(s.w, 0x111, i, s.item(i)); m = s.wait('#32770'); assert m, 'no message'
        b = C.create_unicode_buffer(2000); u.SendMessageW(u.GetDlgItem(m, 0xFFFF), 0xD, 2000, C.addressof(b)); shot(m, R + '/build/play/sw-%s.png' % name)
        u.PostMessageW(m, 0x10, 0, 0); time.sleep(.5); return b.value
    def list(s): return u.SendMessageW(s.item(104), 0x1004, 0, 0)
def tree(): return {os.path.relpath(os.path.join(d, f), T).replace('\\', '/'): open(os.path.join(d, f), 'rb').read() for d, _, fs in os.walk(T) for f in fs if not f.endswith('.exe')}
if __name__ == '__main__':
    a = tree(); s = Launcher(); shot(s.h, R + '/build/play/sw-launcher.png')
    u.PostMessageW(s.h, 0x111, 301, 0); s.w = s.wait('SF3-PC-OriginSaves'); print('window', bool(s.w), 'launcher waits', not u.IsWindowEnabled(s.h))
    print('Kronos found by itself:', s.text(101)); print(s.list(), s.text(108)); s.shot('sw-kronos.png')
    print(s.press(106, 'in1')); s.shot('sw-kronos2.png')
    print('again:', s.press(106, 'in2'))
    s.path(T + '/ssf'); print(s.list(), s.text(108)); s.shot('sw-ssf.png'); s.pick(105, 1); print(s.press(106, 'in3'))
    s.path(T + '/nothing'); print(s.list(), s.text(108))
    b = tree(); print('files new or changed:', [k for k in b if a.get(k) != b[k]], 'gone:', [k for k in a if k not in b])
    u.SendMessageW(s.w, 0x111, 107, s.item(107)); time.sleep(.3); print('closed', not s.find('SF3-PC-OriginSaves'), 'launcher back', bool(u.IsWindowEnabled(s.h))); u.PostMessageW(s.h, 0x10, 0, 0); print('exit', s.p.wait(5))
