"""Reads a disc image, BIN/CUE with one file or one a track, 2352 or 2048 bytes a sector."""
import os, re, struct
from say import say


class DiscError(Exception):
    pass


def text_of(path):
    t = open(path, 'rb').read()
    for enc in ('utf-8-sig', 'cp950', 'cp932', 'latin1'):
        try:
            return t.decode(enc)
        except UnicodeDecodeError:
            pass


class Disc:
    def __init__(self, cue):
        name = mode = None
        for l in text_of(cue).splitlines():
            m = re.match(r'\s*FILE\s+"(.*)"', l)
            if m and name is None: name = m[1]
            m = re.match(r'\s*TRACK\s+0*1\s+(\S+)', l)
            if m: mode = m[1]; break
        if not name or mode not in ('MODE1/2352', 'MODE1/2048'):
            raise DiscError(say('這不是可以使用的 CUE 檔（第一軌必須是 MODE1 資料軌）', 'この CUE ファイルは使えません（トラック1が MODE1 のデータである必要があります）'))
        path = os.path.join(os.path.dirname(cue), name)
        if not os.path.exists(path):          # a CUE in another encoding: the BIN of the same name
            path = next((p for p in (os.path.splitext(cue)[0] + e for e in ('.bin', '.BIN', '.img')) if os.path.exists(p)), None)
            if not path: raise DiscError(say('找不到 CUE 檔指定的 BIN 檔', 'CUE ファイルに書かれている BIN ファイルが見つかりません'))
        self.size, self.skip = (2352, 16) if mode.endswith('2352') else (2048, 0)
        self.f = open(path, 'rb')
        pvd = self.sec(16)
        if pvd[1:6] != b'CD001': raise DiscError(say('映像檔裡沒有光碟檔案系統', 'イメージにディスクのファイルシステムがありません'))
        self.files = {}
        self.walk(*struct.unpack_from('<I4xI', pvd, 158), '/')

    def sec(self, lba, n=1):
        self.f.seek(lba * self.size)
        raw = self.f.read(self.size * n)
        return b''.join(raw[i * self.size + self.skip:][:2048] for i in range(n))

    def walk(self, lba, size, path):
        d, i = self.sec(lba, (size + 2047) // 2048), 0
        while i < len(d):
            n = d[i]
            if not n:
                i = (i // 2048 + 1) * 2048
                continue
            at, sz = struct.unpack_from('<I4xI', d, i + 2)
            name = d[i + 33:i + 33 + d[i + 32]]
            if name not in (b'\0', b'\1'):
                p = path + name.decode('ascii', 'replace').split(';')[0]
                if d[i + 25] & 2: self.walk(at, sz, p + '/')
                else: self.files[p] = (at, sz)
            i += n

    def read(self, path):
        at, sz = self.files[path]
        return self.sec(at, (sz + 2047) // 2048)[:sz]

    def ident(self):
        """product number, version"""
        ip = self.sec(0)
        return ip[0x20:0x2A].decode('ascii', 'replace').strip(), ip[0x2A:0x30].decode('ascii', 'replace').strip()
