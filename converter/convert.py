"""Converts a player's disc:  python converter/convert.py games/sc3jp.json DISC.cue OUT_DIR

Writes one or more .cpp per program and modules.cpp, and returns nothing of the game to the source tree."""
import binascii, json, os, re, sys, time
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from image import Disc, DiscError
from say import say
import analyze, emit, native


def programs(game, disc):
    """[(name, bytes, base)] of every program the game loads."""
    out, names = [], {n[1:]: n for n in disc.files}
    for f, base in game['programs'].items():
        if f in names:
            out.append((f[:-4], disc.read(names[f]), int(base, 16)))
    for s in game['scenes'] if isinstance(game['scenes'], list) else [game['scenes']]:
        for f in sorted(names):
            if f.startswith(s['prefix']) and f.endswith('.BIN') and f not in game['programs']:
                out.append((f[:-4], disc.read(names[f]), int(s['base'], 16)))
    for c in game.get('containers', ()):
        d, n = disc.read(names[c['file']]), int(c['chunk'], 16)
        for i in range(0, len(d), n):
            out.append(('%s%02X' % (c['prefix'], i // n), d[i:i + n], int(c['base'], 16)))
    return [(re.sub(r'\W', '_', 'P' + n if n[0].isdigit() else n), d + b'\0' * (len(d) & 1), b) for n, d, b in out]


def scan(job):
    return analyze.Program(*job)


def pack(job):
    p, others, hooks, enter, out = job
    head, code, entries, fns = native.module(p, others, hooks, enter)
    return p.name, (head, code), entries, fns, len(p.code)


def write(job):
    p, others, hooks, enter, out = job
    parts, table, entries, fns = emit.module(p, others, hooks, enter)
    files = []
    for i, t in enumerate(parts + [table]):
        f = os.path.join(out, '%s_%s.cpp' % (p.name, i if i < len(parts) else 'tab'))
        if not os.path.exists(f) or open(f).read() != t:       # keep dates: only what changed is compiled again
            open(f, 'w').write(t)
        files.append(os.path.basename(f))
    return p.name, files, entries, fns, len(p.code)


def main(gamefile, cue, out, *missed):
    """out: a folder for C++, or a file NAME.sf3 for machine code"""
    machine = out.endswith('.sf3')
    t0 = time.time()
    game = json.load(open(gamefile, encoding='utf-8'))
    disc = Disc(cue)
    if disc.ident() != (game['product'], game['version']):
        raise DiscError(say('這張光碟是 %s %s，需要的是 %s %s', 'このディスクは %s %s です。必要なのは %s %s です') % (*disc.ident(), game['product'], game['version']))
    progs = programs(game, disc)
    crc = 0
    for n, d, b in progs: crc = binascii.crc32(d, crc)
    if game.setdefault('sum', '%08X' % crc) != '%08X' % crc:
        raise DiscError(say('這份映像檔裡的遊戲程式和原版光碟不同（可能已套用過補丁），請使用未修改的原版映像檔', 'イメージ内のゲームプログラムが元のディスクと異なります（パッチ適用済みの可能性があります）。変更していないイメージをお使いください'))
    # name -> entry points the analysis does not find by itself: those kept in the game file (only addresses), and those
    # the interpreter had to run (sh2_report), which are added to it
    learned = {k: {int(a, 16) for a in v} for k, v in game.get('seeds', {}).items()}
    known = {n: (b, len(d)) for n, d, b in progs}
    # where our own code (sh2_hook) runs after the instruction, and where it may take a routine's place (sh2_enter). Our code
    # knows a place by scenario 3's address for it: a list is scenario 3's own, otherwise {its address: this disc's}
    places = lambda key: {k: {int(a, 16): int(r, 16) for r, a in (v.items() if isinstance(v, dict) else zip(v, v))} for k, v in game.get(key, {}).items()}
    hooks, enter = places('hooks'), places('enter')
    patched = {k: {int(a, 16) for a in v} for k, v in game.get('patched', {}).items()}
    for f in missed:
        for l in open(f):
            if not l.startswith('#') and len(l.split()) == 3:
                a, _, m = l.split()
                a = int(a, 16)
                if m in known and known[m][0] <= a < sum(known[m]):
                    learned.setdefault(m, set()).add(a)
    if missed or 'sum' not in json.load(open(gamefile, encoding='utf-8')):
        game['seeds'] = {k: ['%08X' % a for a in sorted(v)] for k, v in sorted(learned.items())}
        json.dump(game, open(gamefile, 'w', encoding='utf-8'), indent=1, ensure_ascii=False)
    done = [0]

    def each(it):                       # for the window that waits (runtime/native/launcher.cpp)
        for x in it:
            done[0] += 1
            print('PROGRESS %d' % (done[0] * 100 // (3 * len(progs))), flush=True)
            yield x
    os.makedirs(os.path.dirname(out) or '.' if machine else out, exist_ok=True)
    with ProcessPoolExecutor() as ex:
        first = list(each(ex.map(scan, [(n, d, b, {b} | learned.get(n, set()), patched.get(n, ())) for n, d, b in progs], chunksize=4)))
        calls = set().union(*(p.calls_out for p in first))
        jobs = [(n, d, b, {b} | learned.get(n, set()) | {a for a in calls if b <= a < b + len(d) and not a & 1}, patched.get(n, ())) for n, d, b in progs]
        ps = list(each(ex.map(scan, jobs, chunksize=4)))
        same = {}
        for p in ps:
            same.setdefault(p.base, []).append(p)
        res = list(each(ex.map(pack if machine else write, [(p, [q for q in same[p.base] if q is not p], hooks.get(p.name, {}), enter.get(p.name, {}), out) for p in ps], chunksize=4)))
    if machine:
        with open(out + '.new', 'wb') as f:
            f.write(native.pack(game, [r[1] for r in res]))
        os.replace(out + '.new', out)
        print('%d programs, %d entries, %d instructions, %d KB, %.0f s' % (len(ps), sum(r[2] for r in res), sum(r[4] for r in res), os.path.getsize(out) >> 10, time.time() - t0))
        return ps
    text = '#include "saturn/sh2.h"\n' + ''.join('extern const SH2Module mod_%s;\n' % p.name for p in ps)
    text += 'static const SH2Module* const list[] = {\n' + ''.join('    &mod_%s,\n' % p.name for p in ps) + '};\n'
    text += 'const SH2Module* const* g_sh2_modules = list;\nint g_sh2_nmodules = %d;\n' % len(ps)
    text += 'const char* g_sf3_product = "%s";\nconst char* g_sf3_version = "%s";\n' % (game['product'], game['version'])
    text += 'const char* g_sf3_title = "%s";\n' % game['title']
    text += 'const char* g_sf3_game = "%s";\n' % game['id']
    mem = game.get('memory', [])
    text += '// places in memory: scenario 3\'s, this disc\'s\nstatic const uint32_t memory[][2] = {\n'
    text += ''.join('    {0x%su, 0x%su},\n' % x for x in (mem.items() if isinstance(mem, dict) else zip(mem, mem))) + '    {0, 0}};\nconst uint32_t (*g_sf3_memory)[2] = memory;\n'
    text += 'int g_sf3_scenario = %d;\n' % game['scenario']
    m = os.path.join(out, 'modules.cpp')
    if not os.path.exists(m) or open(m).read() != text:
        open(m, 'w').write(text)
    files = ['modules.cpp'] + [f for r in res for f in r[1]]
    for f in os.listdir(out):
        if f.endswith('.cpp') and f not in files:
            os.remove(os.path.join(out, f))
    json.dump({'programs': {r[0]: {'entries': r[2], 'functions': r[3], 'instructions': r[4]} for r in res}, 'files': files},
              open(os.path.join(out, 'summary.json'), 'w'), indent=1)
    print('%d programs, %d functions, %d entries, %d instructions, %d files, %.0f s' % (
        len(ps), sum(r[3] for r in res), sum(r[2] for r in res), sum(r[4] for r in res), len(files), time.time() - t0))
    return ps


if __name__ == '__main__':
    try:
        main(*sys.argv[1:])
    except DiscError as e:
        sys.exit('ERROR ' + str(e))
