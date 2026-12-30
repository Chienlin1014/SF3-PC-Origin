"""The last battle of scenario 1: Prince Arrogant's lightning on six of the party, after which the scene has to end:
    python tests/lightning.py [SEEDS] [PROGRAM.exe]
From v1.11.2 to v1.16.0 it stood still for good after the last of the six (runtime/core/loader.cpp)."""
import os, random, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path.insert(0, 'tests')
seeds = (sys.argv[1] if len(sys.argv) > 1 else '1,2,3,4').split(','); exe = sys.argv[2] if len(sys.argv) > 2 else 'native/native.exe'
sys.argv = ['enemies.py', '1']
import enemies as E
from ram import ram, off
FOES, PARTY, UNIT = 0x0602F6E0, 0x06032020, 0xB0
AROUND = [(16, 28), (15, 29), (17, 29), (15, 28), (17, 28), (16, 30)]
if not os.path.exists('build/st/afull.state'):      # the battle with a party of twelve
    E.FIELDS = 3500; to = next(x[2] for x in E.scenes('1') if x[3] == 'X1BTL129')
    E.run('1', '1w', 'afull', 3500, [(2, '%08X=%s' % (a + 2 * j, to[j])) for _, a, _, n in E.scenes('1') if n in E.FIRST['1'] for j in range(7)]
          + [(3, '%08X=11' % (0x0602F3E0 + i)) for i in range(8)] + [(3, '%08X=03E7' % (PARTY + i * UNIT + o)) for i in range(20) for o in (0x10, 0x82)], exe, 1)
at = int(open('build/st/afull.txt').read())
WAYS = {'as it comes': '--cpu 300 --wide 54', 'three times as fast': '--cpu 300 --wide 54 --speed 300', 'at the pace of a Saturn': '--cpu 100'}
def go(job):
    way, s = job; r = random.Random(int(s)); who = [0] + r.sample(range(1, 12), 5); sq = AROUND[:]; r.shuffle(sq)
    w = [(3, FOES + i * UNIT + o, '0000') for i in range(1, 16) for o in (0x10, 0x82, 0x96, 0x98)] + [(3, PARTY + i * UNIT + 0x98, '00') for i in range(12) if i not in who]
    w += [(3, PARTY + i * UNIT + 0x7C, '%02X00%02X00' % p) for i, p in zip(who, sq)] + [(t, PARTY + i * UNIT + 0x82, '03E7') for t in range(3, 3000, 250) for i in who] + [(t, FOES + 0x82, '0258') for t in range(3, 3000, 250)]
    name = 'li%d_%s' % (list(WAYS).index(way), s)
    p = subprocess.run([sys.executable, '-X', 'utf8', 'tests/play.py', 'afull', name, '3000', 'MASH:C:%d' % (35 + 2 * int(s)), '1000', '--lang', '1', '--write', ','.join('%d:%08X=%s' % (at + t, a, v) for t, a, v in w), *WAYS[way].split()],
                       env={**os.environ, 'SF3_DISC': '1', 'SF3_EXE': exe, 'SF3_GAME': 'build/native/games/sc1jp.sf3'}, capture_output=True, text=True, encoding='utf8')
    return way, s, 'exit 0' in p.stdout and not any(ram(name)[off(0x0601FAA8):][:4])        # the game's "read nothing more"
bad = 0
with ThreadPoolExecutor(6) as p:
    for way, s, ok in p.map(go, [(w, s) for w in WAYS for s in seeds]): bad += not ok; print('ok  ' if ok else 'BAD ', way + ', seed', s, flush=True)
print('NOT OK' if bad else 'all right'); sys.exit(bad > 0)
