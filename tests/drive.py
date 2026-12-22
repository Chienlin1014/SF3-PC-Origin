"""Plays the windowed program through its window, as a player's keyboard would:
    python tests/drive.py EXE CUE LOG "SECONDS:KEY[+KEY] ..."      (KEY@S holds for S seconds; ends with a normal close)"""
import ctypes, ctypes.wintypes as w, subprocess, sys, time
u = ctypes.windll.user32
VK = dict(UP=0x26, DOWN=0x28, LEFT=0x25, RIGHT=0x27, ENTER=0x0D, ESC=0x1B, TAB=0x09, SPACE=0x20, DEL=0x2E, F11=0x7A, F12=0x7B)
exe, cue, log, script = sys.argv[1:5]
args = [exe] + (['--cue', cue] if cue != '-' else []) + sys.argv[5:]
exe = args[0] = __import__("os").path.abspath(exe)
p = subprocess.Popen(args, stderr=open(log, 'w'), stdout=subprocess.DEVNULL)


def window():
    found = []
    @ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    def each(h, _):
        pid = w.DWORD(); u.GetWindowThreadProcessId(h, ctypes.byref(pid))
        c = ctypes.create_unicode_buffer(64); u.GetClassNameW(h, c, 64)
        if pid.value == p.pid and c.value == 'SF3-PC-Origin' and u.IsWindowVisible(h): found.append(h)
        return True
    u.EnumWindows(each, 0)
    return found[0] if found else None


t0 = time.time(); h = None
while not h and time.time() - t0 < 15 and p.poll() is None:
    time.sleep(.05); h = window()
if not h: sys.exit('no window (exit code %s)' % p.poll())
print('window after %.2f s' % (time.time() - t0)); t0 = time.time()


def key(vk, down):
    sc = u.MapVirtualKeyW(vk, 0)
    u.PostMessageW(h, 0x100 if down else 0x101, vk, 1 | sc << 16 | (0 if down else 3 << 30))


for step in script.split():
    at, k = step.split(':'); k, _, hold = k.partition('@')
    time.sleep(max(0, t0 + float(at) - time.time()))
    if p.poll() is not None: sys.exit('ended early, code %s' % p.returncode)
    vk = VK.get(k) or ord(k)
    key(vk, True); time.sleep(float(hold or .1)); key(vk, False)
time.sleep(.6)
u.PostMessageW(h, 0x10, 0, 0)
try: print('exit code', p.wait(10), 'after %.1f s' % (time.time() - t0))
except subprocess.TimeoutExpired: p.kill(); print('did not close')
