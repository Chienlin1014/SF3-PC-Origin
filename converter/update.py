"""Opens a downloaded release into a folder:  python update.py ZIP FOLDER
Only what belongs to the program comes out: a release never holds anything of the player's or of a disc, and one that did would
be refused whole."""
import os, sys, zipfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from say import say
TOP = 'SF3-PC-Origin/'
OWN = ('saves', 'discs', 'logs', 'screenshots', 'update', 'settings.ini')
MADE = ('.sf3', '.faces', '.blood', '.bup', '.state', '.pic')


def wrong(name):
    p = name.split('/')
    return '\\' in name or ':' in name or any(x in ('', '.', '..') or x != x.rstrip(' .') for x in p) or p[0].lower() in OWN or name.lower().endswith(MADE)


def main(path, to):
    with zipfile.ZipFile(path) as z:
        files = [i for i in z.infolist() if not i.is_dir()]
        if sum(i.file_size for i in files) > 300 << 20: return say('更新檔的內容不對：太大了', '更新ファイルの内容が正しくありません：大きすぎます')
        for i in files:
            if not i.filename.startswith(TOP) or wrong(i.filename[len(TOP):]): return say('更新檔的內容不對：', '更新ファイルの内容が正しくありません：') + i.filename
        names = {i.filename[len(TOP):] for i in files}
        if not {'SF3-PC-Origin.exe', 'converter/convert.py', 'converter/update.py', 'converter/python/python.exe'} <= names: return say('更新檔不完整', '更新ファイルが不完全です')
        for n, i in enumerate(files):
            f = os.path.join(to, i.filename[len(TOP):])
            os.makedirs(os.path.dirname(f), exist_ok=True)
            with z.open(i) as a, open(f, 'wb') as b:            # reading it to its end checks its CRC
                while d := a.read(1 << 20): b.write(d)
            print('PROGRESS', (n + 1) * 100 // len(files), flush=True)


if __name__ == '__main__':
    try: said = main(*sys.argv[1:3])
    except (OSError, zipfile.BadZipFile, RuntimeError, EOFError) as e: said = say('無法解開更新檔（%s）', '更新ファイルを展開できません（%s）') % e
    if said: print('ERROR', said); sys.exit(1)
