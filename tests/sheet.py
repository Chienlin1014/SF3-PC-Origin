"""One picture of a run's screenshots:  python tests/sheet.py RUN_DIR [columns]   -> RUN_DIR/sheet.png"""
import glob, os, sys
from PIL import Image, ImageDraw
d = sys.argv[1]; cols = int(sys.argv[2]) if len(sys.argv) > 2 else 4
fs = sorted(glob.glob(d + '/shot-*.png'), key=lambda f: int(os.path.basename(f)[5:-4]))
w, h = 320, 250
s = Image.new('RGB', (w * cols, h * -(-len(fs) // cols)))
for i, f in enumerate(fs):
    m = Image.open(f).convert('RGB').resize((320, 240)); x, y = i % cols * w, i // cols * h
    s.paste(m, (x, y)); ImageDraw.Draw(s).text((x + 2, y + 239), os.path.basename(f), fill=(255, 255, 0))
s.save(d + '/sheet.png')
