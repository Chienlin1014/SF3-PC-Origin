"""A quick save must leave the saves the game made itself alone: F1, record in the church, F2, record again.
python tests/quick_saves.py   (needs build/st/h.state: a church, about to record, and build/play/sv0.bup)"""
import hashlib, os, shutil, struct, sys, tempfile, time; sys.path[:0] = ['tests']
from window import *
T = tempfile.mkdtemp(prefix='sf3keys').replace('\\', '/'); f = T + '/SF3.bup'; shutil.copy(R + '/build/play/sv0.bup', f)
def key(v): u.PostMessageW(s.h, 0x100, v, 0); time.sleep(.1); u.PostMessageW(s.h, 0x101, v, 0xC0000000); time.sleep(.06)
def saves():
    b = open(f, 'rb').read(); i = 0; r = []
    while i < len(b): n = struct.unpack_from('<I', b, i + 28)[0]; r.append((b[i:i + 12].rstrip(b'\0').decode(), hashlib.md5(b[i:i + 32 + n]).hexdigest()[:8])); i += 32 + n
    return r
def record():
    t = time.time()
    for at in (20, 200, 400, 600, 800, 1000): time.sleep(max(0, at / 60 - (time.time() - t))); key(0x43)
    time.sleep(4)
s = Game('3', 'h', save=f); time.sleep(1.5); a = saves(); print('at first      ', a)
key(0x70); time.sleep(.5); record(); b = saves(); print('recorded      ', b)
key(0x71); time.sleep(2); c = saves(); print('gone back     ', c, 'kept' if c == b != a else 'WRONG')
time.sleep(1); s.party(122); u.SendMessageW(s.w, 0x10, 0, 0); record(); d = saves(); print('recorded again', d, 'valid', len(d) >= len(b))
shot(s.h, R + '/build/play/quicksaves.png'); s.close()
