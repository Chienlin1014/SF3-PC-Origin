"""The Blood Rain force as scenario 3 shows them, for the challenge in scenario 2 (runtime/core/blood.cpp), taken from the player's own discs:
    python converter/blood.py SCENARIO2.cue OTHER.cue OUT.blood
OTHER is scenario 3 or the Premium Disc: both have the same six. Nothing of OUT is to be given away.

OUT: 'SF3BLOOD', the six models for the fights (size, data), then the six figures for the map: where in the game's
memory they are to go, for each its number and the addresses of its frames and animations there, and the data."""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image
from say import say
MODELS = range(872, 878)
FIGURES = range(0x174, 0x17A)
AT = 0x252000                       # behind scenario 2's own XBTL218.CHR (at 0x210000), where the game's memory is free in that battle
ROOM = 0x18000
SOURCES = {'GS-9203': ('XBTL317.CHR', 'XBTL323.CHR', 'XBTL326.CHR'), '6106979': ('XBTLP03.CHR',)}


def word(b, a): return struct.unpack_from('>I', b, a)[0]


def figures(b):
    """{number: (header, [animation], [frame's data])} of a .CHR file"""
    head, i = [], 0
    while b[i:i + 2] != b'\xff\xff': head.append(b[i:i + 24]); i += 24
    frames, starts = {}, set()
    for h in head:
        at, l = word(h, 16), []
        while word(b, at): l.append(word(b, at)); at += 4
        frames[h[:2]] = l; starts.update(l)
    ends = sorted(starts) + [len(b)]
    out = {}
    for h in head:
        anims = []
        for j in range(16):
            s = q = word(b, word(h, 20) + 4 * j)
            if not s: anims.append(None); continue
            while word(b, q) >> 16 not in (0xF2, 0xFE, 0xFF): q += 4
            anims.append(b[s:q + 4])
        out[struct.unpack('>H', h[:2])[0]] = h, anims, [b[f:ends[ends.index(f) + 1]] for f in frames[h[:2]]]
    return out


def model(old, new):
    """Scenario 3 keeps the textures of these a little otherwise: what scenario 2's program looks for is not there."""
    b = bytearray(new)
    struct.pack_into('>I', b, word(b, 32) + 12, 0xFFFFFFFF)
    return bytes(b)


def main(cue2, other, out):
    a, d = image.Disc(cue2), image.Disc(other)
    if a.ident()[0] != 'GS-9188': raise image.DiscError(say('需要第二部的光碟', 'シナリオ2のディスクが必要です'))
    if d.ident()[0] not in SOURCES: raise image.DiscError(say('需要第三部或特典光碟', 'シナリオ3かプレミアムディスクが必要です'))
    o = [b'SF3BLOOD']
    for n in MODELS:
        m = model(a.read('/X8PC%d.BIN' % n), d.read('/X8PC%d.BIN' % n)); o += [struct.pack('<I', len(m)), m]
    own, new = figures(a.read('/XBTL218.CHR')), {}
    for f in SOURCES[d.ident()[0]]:
        for k, v in figures(d.read('/' + f)).items(): new.setdefault(k, v)
    data, table = bytearray(), []
    for k in FIGURES:
        h, anims, frames = new[k]
        assert h[2:10] == own[k][0][2:10], hex(k)       # size, directions
        data += bytes(-len(data) % 4)
        kept, lists = [], []                            # only the movements scenario 2 has: standing and walking
        for x, y in zip(anims, own[k][1]):
            if y is None: lists.append(0); continue
            s = bytearray(x)
            for q in range(0, len(s), 4):
                f = struct.unpack_from('>H', s, q)[0]
                if f >= 0xF0: continue
                if f not in kept: kept.append(f)
                struct.pack_into('>H', s, q, 4 * kept.index(f))
            lists.append(AT + len(data)); data += s
        table += [k, AT + len(data)]; data += struct.pack('>16I', *lists)
        at = len(data); table.insert(-1, AT + at)
        use = [frames[f + i] for f in kept for i in range(4)]
        data += bytes(4 * len(use) + 8)
        for i, f in enumerate(use):
            data += bytes(-len(data) % 4)
            struct.pack_into('>I', data, at + 4 * i, AT + len(data)); data += f
    data += bytes(-len(data) % 4)
    assert len(data) <= ROOM, len(data)
    o += [struct.pack('<II', AT, len(data)), struct.pack('<18I', *table), bytes(data)]
    os.makedirs(os.path.dirname(out) or '.', exist_ok=True)
    open(out + '.new', 'wb').write(b''.join(o)); os.replace(out + '.new', out)
    print(len(data) >> 10, 'KB of figures', sum(map(len, o)) >> 10, 'KB')


if __name__ == '__main__':
    try: main(*sys.argv[1:])
    except image.DiscError as e: sys.exit('ERROR ' + str(e))
