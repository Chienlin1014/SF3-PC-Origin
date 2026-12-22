"""Makes lang/font12.bin, the 12 x 12 pixel characters (Fusion Pixel, OFL 1.1, and the patch's own punctuation):
    python -X utf8 converter/font12.py PATCH_PROJECT
Records of 26 bytes by character: UTF-16 code, 12 rows of 16 dots, both with the high byte first."""
import glob, os, re, struct, sys
patch = sys.argv[1]; sys.path.insert(0, os.path.join(patch, 'tools'))
import tcfont
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
F = tcfont.Fonts()
used = set(''.join(re.sub(r'\{.*?\}', '', open(f, encoding='utf-8').read()) for f in glob.glob('lang/*.txt')))
rows = {c: g for c, g in F.fusion.items() if 0xFF > ord(c) >= 0x21 or 0xFFFF > ord(c) >= 0x2000}
for c in used:
    if ord(c) >= 0x80: rows[c] = F.g12(c)
open('lang/font12.bin', 'wb').write(b''.join(struct.pack('>13H', ord(c), *g) for c, g in sorted(rows.items())))
print(len(rows), 'characters;', len(used), 'used')
