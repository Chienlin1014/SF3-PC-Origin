"""Makes lang/<disc>.pic, what the translation changes in pictures on the disc (the chapters' title cards; the Premium Disc's menus):
    python -X utf8 converter/pictures.py PATCH_PROJECT DISC.CUE sc3jp
For each file: its path's length and path, its size and CRC on the disc, the number of changed pieces, and each one's
place, length and bytes. Numbers are 32 bits, the low byte first."""
import os, struct, sys, zipfile, zlib
patch, cue, disc = sys.argv[1:]
sys.path.insert(0, os.path.join(patch, 'tools'))
import disc as discs
key = {'sc1jp': 'sc1', 'sc2jp': 'sc2', 'sc3jp': 'sc3', 'scpjp': 'pd'}[disc]
z = zipfile.ZipFile(os.path.join(patch, 'release', 'SF3_TC_Patch', 'patchdata.zip')); d = discs.Disc(cue)
out = b''
pieces = 0
for f in ['/MODESEL.SPR', '/MOVIESEL.SPR', '/MOVSEL2.SPR'] if disc == 'scpjp' else ['/STTL1.SPR']:
    a, b = d.read(f), z.read(key + f)
    assert len(a) == len(b)
    runs = []
    for i in range(0, len(a), 2):
        if a[i:i + 2] != b[i:i + 2]:
            if runs and i - runs[-1][1] < 64: runs[-1][1] = i + 2
            else: runs.append([i, i + 2])
    n = f.encode()
    out += struct.pack('<I', len(n)) + n + struct.pack('<III', len(a), zlib.crc32(a), len(runs)) + b''.join(struct.pack('<II', x, y - x) + b[x:y] for x, y in runs)
    c = bytearray(a)
    for x, y in runs: c[x:y] = b[x:y]
    assert c == b
    pieces += len(runs)
open('lang/%s.pic' % disc, 'wb').write(out); print(len(out), 'bytes', pieces, 'pieces')
