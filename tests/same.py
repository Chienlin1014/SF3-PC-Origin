"""The converted program against the interpreter:  python tests/same.py [NAME ...]
Plays the scenes below with both; every picture and the work memory at the end must be the same, byte for byte."""
import glob, os, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
C = '10:A 60:RIGHT@16 100:C 150:C 210:C 290:C 370:C'
S = {'boot': ('-', 1500, ''), 'deck': ('a', 500, ''), 'town': ('e1', 500, '20:L@80 150:DOWN@100 300:R@60'), 'shop': ('s1a', 300, '20:B 80:B 140:B'),
     'port': ('n2', 500, '20:C 60:RIGHT@80 200:UP@60'), 'battle': ('z3', 600, ''), 'spell': ('gr', 700, C), 'aura': ('hA', 500, '10:C 80:C 160:C')}
def wram(n):
    b = open('build/st/%s.state' % n, 'rb').read(); at = 12
    while at < len(b):
        k = b[at]; nm = b[at + 1:at + 1 + k]; sz = struct.unpack_from('<Q', b, at + 1 + k)[0]
        if nm == b'core': return b[at + 9 + k:at + 9 + k + 0x200000]
        at += 9 + k + sz
def go(j):
    n, exe = j; st, f, scr = S[n]
    subprocess.run([sys.executable, '-X', 'utf8', 'tests/play.py', st, 'same_%s_%s' % (n, exe), str(f), scr, str(f // 20)], env={**os.environ, 'SF3_EXE': '%s/%s.exe' % (exe, exe)}, capture_output=True)
names = sys.argv[1:] or list(S)
with ThreadPoolExecutor(8) as p: list(p.map(go, [(n, e) for n in names for e in ('interp', 'sc3jp')]))
for n in names:
    f = sorted(glob.glob('build/play/same_%s_interp/*.png' % n)); r = lambda x: open(x, 'rb').read()
    ok = sum(r(x) == r(x.replace('_interp', '_sc3jp')) for x in f)
    a, b = wram('same_%s_interp' % n), wram('same_%s_sc3jp' % n)
    print('%-7s %d of %d pictures the same; %d bytes of memory differ' % (n, ok, len(f), sum(x != y for x, y in zip(a, b))))
