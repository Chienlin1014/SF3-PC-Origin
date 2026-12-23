"""Bringing saves in, against a second reader written here:  python -X utf8 tests/saves.py TOOL WORK FROM...
TOOL is tests/saves_tool.cpp compiled; WORK a folder for the results (emptied); FROM real saves: files or folders of SSF's, Kronos's memory."""
import hashlib, os, re, shutil, struct, subprocess, sys
TOOL, W, FROM = os.path.abspath(sys.argv[1]), sys.argv[2], sys.argv[3:]
UNITS = {12904: (9208, 21), 16248: (9208, 40), 24344: (13784, 60)}
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
t = re.findall(r'"([0-9A-F]*)"', open(R + '/runtime/native/save_names.inc', encoding='utf8').read()); assert len(t) == 540
NAMES = [[[bytes.fromhex(x) for x in t[(s * 3 + k) * 60:][:60]] for k in range(3)] for s in range(3)]
def run(*a):
    r = subprocess.run([TOOL, *map(str, a)], capture_output=True, text=True, encoding='utf8'); assert r.returncode in (0, 1), (a, r)
    return [l.split('|') for l in r.stdout.splitlines() if '|' in l], next((l[7:] for l in r.stdout.splitlines() if l.startswith('RESULT')), None)
def names(x): a, n = UNITS[len(x)]; return [x[a + i * 176:][:12].split(b'\0')[0] for i in range(n)]
def rest(x): a, n = UNITS[len(x)]; b = bytearray(x); b[4:8] = b'\0' * 4; [b.__setitem__(slice(a + i * 176, a + i * 176 + 12), b'\0' * 12) for i in range(n)]; return bytes(b)
def own(p):
    b = open(p, 'rb').read(); o = {}; i = 0
    while i < len(b): d, n = struct.unpack_from('<II', b, i + 24); o[b[i:i + 12].split(b'\0')[0].decode()] = (b[i + 12:i + 22], d, b[i + 32:i + 32 + n]); i += 32 + n
    return o
def ssf(p): b = open(p, 'rb').read(); return b[:10], struct.unpack_from('<I', b, 12)[0], b[16:]
def image(p):
    f = open(p, 'rb').read(); step = 1 if f[:4] == b'Back' else 2; b = f[step - 1::step]; o = {}; used = set()
    for i in range(2, min(len(b) // 64, 65536)):
        if not b[i * 64] & 0x80: continue
        h = b[i * 64:]; n = struct.unpack_from('>I', h, 30)[0]; v = [i]; s = h[34:64]; k = 1; at = 0
        while True:
            while len(s) < at + 2: s += b[v[k] * 64 + 4:v[k] * 64 + 64]; k += 1
            x = struct.unpack_from('>H', s, at)[0]; at += 2
            if not x: break
            v.append(x)
        for x in v[k:]: s += b[x * 64 + 4:x * 64 + 64]
        assert not used & set(v), 'blocks used twice'; used |= set(v); assert len(v) == 1 + (n + 29) // 58, 'more blocks than Kronos would take'
        o[h[4:15].split(b'\0')[0].decode()] = (h[16:26], struct.unpack_from('>I', h, 26)[0], s[at:at + n])
    return o
def good(x, was):   # the sum, everybody's name, and nothing else changed
    s = {12904: 0, 16248: 1, 24344: 2}[len(x)]; assert struct.unpack_from('>II', x) == (len(x) - 8, sum(x[8:]))
    odd = [(i, a) for i, a in enumerate(names(x)) if a and a != NAMES[s][0][i]]; assert rest(x) == rest(was), 'something else changed'
    assert (names(x)[{0: 0, 1: 20, 2: 7}[s]]) == comments[-1].rstrip(b' \0'); return odd
comments = []
shutil.rmtree(W, ignore_errors=True); os.makedirs(W)
before = {}
for f in FROM:
    for q in [f] if os.path.isfile(f) else [os.path.join(d, z) for d, _, zs in os.walk(f) for z in zs if z.lower().endswith('.bin') and os.path.getsize(os.path.join(d, z)) < 1 << 24]: before[q] = hashlib.sha256(open(q, 'rb').read()).digest()
src = []                                                    # every save there is, by the tool, with its bytes by the reader here
for f in FROM:
    for r in run('list', f)[0]:
        p = r[8]; b = open(p, 'rb').read()
        x = image(p)[r[0]][2] if len(b) > 60000 else b if len(b) in UNITS else ssf(p)[2]
        assert r[2] == '1' and int(r[4]) == struct.unpack_from('>I', x, 24)[0]; src.append((p, r, x))
print(len(src), 'saves read, letters', [r[7] for _, r, _ in src])
odd = 0
for n, (p, r, x) in enumerate(src):                         # each alone, as SSF has it without what goes before it
    one = '%s/%d.bin' % (W, n); open(one, 'wb').write(b' ' * 16 + x); d = '%s/%d' % (W, n); os.makedirs(d)
    g = run('own', d + '/SF3.bup', 0, one); assert g[1] == '', g
    (c, _, y), = own(d + '/SF3.bup').values(); comments.append(c); odd += len(good(y, x))
print('each brought in: as they should be; names of people\'s own kept:', odd)
for f in {p for p, _, _ in src}:                            # from the real files, with their dates and names
    d = W + '/real'; shutil.rmtree(d, ignore_errors=True); os.makedirs(d); g = run('own', d + '/SF3.bup', 1, f); assert g[1] == '', g
    got = own(d + '/SF3-cart.bup'); want = [(r, x) for p, r, x in src if p == f]; assert len(got) == len(want)
    for q, (r, x) in zip(g[0], want): c, t, y = got[q[0]]; comments.append(c); good(y, x); assert t == int(r[6])
kr = [f for f in FROM if f.endswith('bkram.bin')]
if kr:                                                      # a memory with its bytes on every other one, as the machine has them
    b = open(kr[0], 'rb').read()[:1 << 17]; z = bytearray(b'\xff' * (2 * len(b))); z[1::2] = b; open(W + '/odd.bin', 'wb').write(z)
    a = [r[:8] for r in run('list', kr[0])[0]]; assert a and a == [r[:8] for r in run('list', W + '/odd.bin')[0]]; print('every other byte: the same', len(a))
own_bup = W + '/two/SF3.bup'; os.makedirs(W + '/two'); run('own', own_bup, 0, W + '/0.bin'); a = own(own_bup)   # beside what is there
g = run('own', own_bup, 0, W + '/0.bin', W + '/1.bin'); assert g[1] == ''; b = own(own_bup); assert len(b) == 3 and all(b[k] == v for k, v in a.items()); print('beside what was there:', sorted(b))
every = [W + '/%d.bin' % n for n in range(len(src))]
g = run('own', W + '/full/SF3.bup', 0, *every); print('all:', g[1] or 'fits', os.path.exists(W + '/full/SF3.bup')); g = run('own', W + '/full/SF3.bup', 1, *every); print('cartridge, all:', g[1] or 'fits')
for bad in (b'', b'x' * 100, b'BackUpRam Format' * 8, b'\0' * 65536, bytes(range(256)) * 300): open(W + '/bad.bin', 'wb').write(bad); assert run('list', W + '/bad.bin')[0] == []
open(W + '/two/SF3.bup', 'wb').write(b'x' * 100); g = run('own', own_bup, 0, W + '/0.bin'); assert g[1] and open(own_bup, 'rb').read() == b'x' * 100; print('ours damaged: left as it is')
assert all(hashlib.sha256(open(q, 'rb').read()).digest() == h for q, h in before.items()); print(len(before), 'files of theirs unchanged')
