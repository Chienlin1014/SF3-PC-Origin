"""The redrawn portraits of the Premium Disc for scenario 3, taken from the player's own discs:
    python converter/faces.py SCENARIO3.cue PREMIUM.cue OUT.faces
OUT is like lang/*.pic (pictures.py) with the file's new size behind the old one; nothing of it is to be given away."""
import json, os, struct, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import image, portraits
from say import say
HERE = os.path.dirname(os.path.abspath(__file__))


def main(cue3, cuep, out):
    a, p = image.Disc(cue3), image.Disc(cuep)
    if a.ident()[0] != 'GS-9203': raise image.DiscError(say('需要第三部的光碟', 'シナリオ3のディスクが必要です'))
    if p.ident()[0] != '6106979': raise image.DiscError(say('這不是特典光碟（Premium Disc）', 'プレミアムディスクではありません'))
    new = portraits.build(json.load(open(os.path.join(HERE, '..', 'games', 'portraits.json'), encoding='utf-8')), a.read, p.read)
    b = b''
    for f, n in sorted(new.items()):
        o = a.read(f)
        assert (len(n) + 2047) // 2048 <= (len(o) + 2047) // 2048, f
        runs, m = [], max(len(o), len(n))
        x, y = o.ljust(m, b'\0'), n.ljust(m, b'\0')
        for i in range(0, m, 16):
            if x[i:i + 16] != y[i:i + 16]:
                if runs and runs[-1][1] == i: runs[-1][1] = min(i + 16, m)
                else: runs.append([i, min(i + 16, m)])
        k = f.encode()
        b += struct.pack('<I', len(k)) + k + struct.pack('<IIII', len(o), len(n), zlib.crc32(o), len(runs)) + b''.join(struct.pack('<II', s, e - s) + y[s:e] for s, e in runs)
    os.makedirs(os.path.dirname(out) or '.', exist_ok=True)
    open(out + '.new', 'wb').write(b); os.replace(out + '.new', out)
    print(len(new), 'files', len(b) >> 10, 'KB')


if __name__ == '__main__':
    try:
        main(*sys.argv[1:])
    except (image.DiscError, portraits.PortraitError) as e:
        sys.exit('ERROR ' + str(e))
