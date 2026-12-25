"""Makes dist/SF3-PC-Origin/, what a player gets:  python -X utf8 tools/package.py
The program, the converter with its own copy of this computer's Python (PSF licence, which lets it be passed on), the
translation. Nothing of the game: every player's own discs are converted on the player's computer."""
import glob, os, py_compile, re, shutil, sys, zipfile
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); os.chdir(R)
OUT = 'dist/SF3-PC-Origin/'
CONVERTER = ('convert', 'analyze', 'emit', 'native', 'isa', 'image', 'faces', 'blood', 'portraits', 'update', 'say')
LEFT_OUT = {'test', 'idlelib', 'tkinter', 'ensurepip', 'lib2to3', 'turtledemo', 'site-packages', '__pycache__', 'venv', 'pydoc_data', 'curses', 'sqlite3', 'dbm', 'distutils', 'unittest', 'wsgiref', 'xmlrpc', '_pyrepl', 'msilib'}
PYD = ('_socket', 'select', '_multiprocessing', '_queue', '_overlapped', '_asyncio', '_ctypes', 'unicodedata')


def copy(a, b):
    os.makedirs(os.path.dirname(b), exist_ok=True); shutil.copy2(a, b)


def python(to):
    base, v = sys.base_prefix, '%d%d' % sys.version_info[:2]
    for f in ('python.exe', 'python%s.dll' % v, 'python3.dll', 'vcruntime140.dll', 'vcruntime140_1.dll'):
        if os.path.exists(os.path.join(base, f)): copy(os.path.join(base, f), to + f)
    copy(os.path.join(base, 'LICENSE.txt'), to + 'LICENSE.txt')
    for f in PYD:
        if os.path.exists('%s/DLLs/%s.pyd' % (base, f)): copy('%s/DLLs/%s.pyd' % (base, f), to + f + '.pyd')
    for f in glob.glob(base + '/DLLs/libffi*.dll'): copy(f, to + os.path.basename(f))
    lib = os.path.join(base, 'Lib')
    with zipfile.ZipFile(to + 'python%s.zip' % v, 'w', zipfile.ZIP_DEFLATED) as z:
        for d, ds, fs in os.walk(lib):
            ds[:] = [x for x in ds if x not in LEFT_OUT]
            for f in fs:
                if not f.endswith('.py') or f in ('turtle.py', 'pydoc.py', 'doctest.py'): continue
                n = os.path.relpath(os.path.join(d, f), lib)
                c = py_compile.compile(os.path.join(d, f), 'build/x.pyc', n, doraise=True, invalidation_mode=py_compile.PycInvalidationMode.UNCHECKED_HASH)
                z.write(c, n + 'c')
    open(to + 'python%s._pth' % v, 'w').write('python%s.zip\n.\n' % v)


def main():
    keep = [x for x in ('discs', 'saves', 'settings.ini') if os.path.exists(OUT + x)]
    if keep: sys.exit('%s has a player\'s %s: move it away first' % (OUT, ', '.join(keep)))
    if os.path.exists(OUT): shutil.rmtree(OUT)
    copy('build/native/native.exe', OUT + 'SF3-PC-Origin.exe')
    for f in CONVERTER: copy('converter/%s.py' % f, OUT + 'converter/%s.py' % f)
    python(OUT + 'converter/python/')
    for f in glob.glob('games/*.json'): copy(f, OUT + f)
    for f in glob.glob('lang/*'):
        if not f.endswith('.pic') or '--pictures' in sys.argv: copy(f, OUT + f)     # title cards hold pictures of the game: for one's own use only
    for f in glob.glob('docs/player/*'): copy(f, OUT + os.path.basename(f))
    copy('LICENSE', OUT + 'licenses/SF3-PC-Origin.txt')
    copy('third_party/saturn-recomp/LICENSE', OUT + 'licenses/saturn-recomp.txt')
    copy('third_party/saturn-recomp/THIRD_PARTY.md', OUT + 'licenses/saturn-recomp-third-party.txt')
    m = 'third_party/saturn-recomp/runtime/third_party/musashi/'
    copy(m + 'readme.txt', OUT + 'licenses/musashi.txt'); copy(m + 'softfloat/README.txt', OUT + 'licenses/softfloat.txt')
    for f in glob.glob('docs/licenses/*'): copy(f, OUT + 'licenses/' + os.path.basename(f))
    bad = [f for f in glob.glob(OUT + '**/*', recursive=True) if f.endswith(('.sf3', '.faces', '.blood', '.bup', '.bin')) and 'font12' not in f]
    assert not bad, bad
    n = sum(os.path.getsize(f) for f in glob.glob(OUT + '**/*', recursive=True) if os.path.isfile(f))
    print(OUT, n >> 20, 'MB')
    if '--zip' in sys.argv:                     # its name is what a player's program looks for (runtime/native/update.cpp)
        v = re.search(r'SF3_VERSION "([\d.]+)"', open('runtime/include/version.h').read())[1]
        assert v.encode() in open('build/native/native.exe', 'rb').read(), 'build first: the program is not v' + v
        shutil.make_archive('dist/SF3-PC-Origin_v' + v, 'zip', 'dist', 'SF3-PC-Origin'); print('dist/SF3-PC-Origin_v%s.zip' % v)


main()
