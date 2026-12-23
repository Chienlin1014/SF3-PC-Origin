"""F1 and F2 in the real window, with its messages, menus and settings.   python tests/quick_keys.py SCENARIO STATE OTHERSTATE"""
import hashlib, os, shutil, sys, tempfile, time; sys.path[:0] = ['tests']
from window import *
n, st, other = sys.argv[1:4]
T = tempfile.mkdtemp(prefix='sf3keys').replace('\\', '/'); save = T + '/SF3.bup'; f = T + '/quick/sc%sjp.state' % n.lower()
def key(s, v, w=.12): u.PostMessageW(s.h, 0x100, v, 0); time.sleep(w); u.PostMessageW(s.h, 0x101, v, 0xC0000000); time.sleep(w)
def log(s): return open(R + '/build/pw-%s.log' % n, encoding='utf8', errors='replace').read()
def loads(s): return log(s).count('quick: loaded')
s = Game(n, st, save=save); time.sleep(2)
P = R + '/build/play/quick%s-' % n
key(s, 0x71); time.sleep(.3); shot(s.h, P + '0none.png'); print('F2 with none: goes on', s.p.poll() is None, 'loads', loads(s))
key(s, 0x70); time.sleep(.5); shot(s.h, P + '1saved.png'); print('F1', os.path.exists(f), os.path.getsize(f))
key(s, 0x25, .8); key(s, 0x28, .8); time.sleep(.5); shot(s.h, P + '2moved.png')
key(s, 0x71); time.sleep(.4); shot(s.h, P + '3back.png'); print('F2 loads', loads(s))
h = hashlib.md5(open(f, 'rb').read()).hexdigest()
key(s, 0x70); time.sleep(.6); print('second F1: the first is kept', hashlib.md5(open(f.replace('.state', '.last.state'), 'rb').read()).hexdigest() == h)
key(s, 0x1B); time.sleep(.3); shot(s.h, P + '4menu.png'); key(s, 0x28); key(s, 0x28); key(s, 0x0D); time.sleep(.5); print('from the menu', loads(s))
u.PostMessageW(s.h, 0x111, 128, 0); time.sleep(.5); print('the one before', loads(s))
for i in range(12): key(s, 0x70 if i % 3 == 0 else 0x71, .02)                 # hammered
time.sleep(1); print('hammered: goes on', s.p.poll() is None, 'loads', loads(s), 'stall/fatal', 'STALL' in log(s) or 'FATAL' in log(s))
s.close()
s = Game(n, other, save=save); time.sleep(1.5); shot(s.h, P + '5other.png'); key(s, 0x71); time.sleep(.6); shot(s.h, P + '6again.png'); print('after starting again, from another scene', loads(s), s.p.poll() is None)
print('own saves made or changed:', os.path.exists(save)); s.close()
print(T)
