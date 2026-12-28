"""Makes lang/<disc>.zh-TW.txt, the UTF-8 translation the program reads, out of the Traditional Chinese patch project:
    python -X utf8 converter/lang.py PATCH_PROJECT DISC.CUE sc3jp

One message a line, NUMBER=TEXT, the number in hexadecimal. {..} are the game's own codes; those that take a value have it
behind a colon. Section [*] is what most files say; a file's own section has only what it says differently."""
import collections, json, os, re, sys, zlib, zipfile
import wording
HERE = os.path.dirname(os.path.abspath(__file__))
TOK = re.compile(r'\{([0-9A-F]+)(?::([0-9A-F]+))?\}|(.)', re.S)
TAKES = {8: 1, 9: 1, 10: 1, 11: 1, 12: 1, 15: 1, 0x11: 1, 0x1C: 2}      # codes with values behind them (X003, 060398B4)

EMPTY = {'sc3': {(2, 0x16): '公會'}}          # said nowhere: disc -> (bank, number) -> text


def codes_of(text, table):
    """The patch's text as a list of characters and numbers, values of codes as numbers."""
    out, want = [], 0
    for m in TOK.finditer(text):
        if m.group(3) is None:
            new = [int(m.group(1), 16)] + ([int(m.group(2), 16)] if m.group(2) else [])
        else:
            new = [m.group(3)]
        for x in new:
            if want:
                out[-1].append(table[x] if isinstance(x, str) else x)
                want -= 1
            elif isinstance(x, int):
                out.append([x]); want = TAKES.get(x, 0)
            else:
                out.append(x)
    assert not want, text
    return out


def show(seq):
    return ''.join(x if isinstance(x, str) else '{%s}' % ':'.join('%X' % v for v in x) for x in seq)


def main(patch, cue, disc):
    sys.path.insert(0, os.path.join(patch, 'tools'))
    import disc as discs, x5
    key = {'sc1jp': 'sc1', 'sc2jp': 'sc2', 'sc3jp': 'sc3', 'scpjp': 'pd'}[disc]
    z = zipfile.ZipFile(os.path.join(patch, 'release', 'SF3_TC_Patch', 'patchdata.zip'))
    chars = json.loads(z.read('manifest.json'))['prefix_table']
    table = {}
    for i, c in enumerate(chars):
        if c: table.setdefault(c, 0x20 + i)
    first, julian = {'sc1jp': (0x37, 7), 'sc2jp': (0x3A, 31), 'sc3jp': (0x3A, 7), 'scpjp': (0x3A, 7)}[disc]       # in bank 1: Synbios's name; Julian's after it
    db = json.load(open(os.path.join(patch, 'data', 'text_%s_zht.json' % key), encoding='utf-8'))
    d = discs.Disc(cue)
    # Some files' tables were left empty in the patch: what the same Japanese is called in other files, else on other discs.
    # The Japanese as numbers for its one-byte letters and the dots of its characters, which every file numbers anew.
    said = collections.defaultdict(collections.Counter)
    same = lambda a, m: tuple(c if c < 0x100 else a['main'][c - 0x100][:24] for c in m)
    others = [(d, db)] + [(discs.Disc(re.sub(r'[123P](?=\.CUE$)', k, cue, flags=re.I)), json.load(open(os.path.join(patch, 'data', 'text_%s_zht.json' % n), encoding='utf-8')))
                          for k, n in (('3', 'sc3'), ('2', 'sc2'), ('P', 'pd')) if n != key and key != 'sc1']
    for w, (o, t) in enumerate(others):
        for f in t:
            a = x5.parse(o.read('/' + f))
            for n, bank in enumerate(t[f]):
                for i, text in enumerate(bank):
                    if text.strip() and n < len(a['banks']) and i < len(a['banks'][n]): said[same(a, a['banks'][n][i])][text] += 1 if w else 10000
    filled, missing = collections.Counter(), {}
    texts, heads, names, changed = {}, {}, {}, {}
    for f in sorted(db):
        jp = d.read('/' + f); a = x5.parse(jp); b = x5.parse(z.read('%s/%s' % (key, f)))
        heads[f] = '%d %08X' % (len(jp), zlib.crc32(jp))
        if [len(k) for k in a['banks']] != [len(k) for k in db[f]]: print(f, 'message counts', [len(k) for k in a['banks']], [len(k) for k in db[f]])
        t = texts[f] = {}
        main_of = {}
        for n, bank in enumerate(db[f]):
            for i, text in enumerate(bank):
                seq = codes_of(text, table)
                # against the patch's own file: the same characters from the same codes
                flat = [v for x in seq for v in ([x] if isinstance(x, str) else x)]
                built = b['banks'][n][i]
                assert len(flat) == len(built), (f, n, i)
                for x, c in zip(flat, built):
                    if isinstance(x, int): assert x == c, (f, n, i, text)
                    elif c < 0x100: assert chars[c - 0x20] == x, (f, n, i, text)
                    else: assert main_of.setdefault(c, x) == x, (f, n, i, text)
                m = a['banks'][n][i]
                if not text.strip() and any(c > 0x20 for c in m):
                    who = said.get(same(a, m))
                    if who: seq = codes_of(who.most_common(1)[0][0], table); filled[f] += 1
                    elif (n, i) in EMPTY.get(key, {}): seq = codes_of(EMPTY[key][n, i], table); filled[f] += 1
                    elif all(c < 0x7F for c in m): seq = [chr(c) for c in m]                # stars
                    else: missing[n, i] = f
                # the patch changed the naming screen's pages of letters; here they are the disc's own
                line = show(seq).replace('漢字一', '平假名').replace('漢字二', '片假名') if n == 0 else show(seq)
                line = line.replace('C0MPLETE', 'COMPLETE')        # the patch's letter O was a character
                t[n << 8 | i] = new = wording.placed(key, n << 8 | i, wording.retold(line) or wording.fix(line))
                if new != line: changed[line] = new
        # code 1A: the three heroes' names in one, two letters, one and two of them (a letter and its voice mark are one)
        if len(a['banks']) > 1 and all(a['banks'][1][first + k] and max(a['banks'][1][first + k]) < 0x100 for k in (julian, 20, 0)):
            jp3, zh3 = b'', ''
            for k, n in ((julian, 2), (20, 1), (0, 2)):
                jp3 += b''.join(re.findall(rb'[^\xDE\xDF][\xDE\xDF]?', bytes(a['banks'][1][first + k]))[:n]); zh3 += db[f][1][first + k][:n]
            names.setdefault(jp3, collections.Counter())[zh3] += 1
        # names people keep in a save are one byte a letter; the list of them is the party's in the text
        if len(a['banks']) > 1:
            for i, c in enumerate(a['banks'][1]):
                if first <= i < first + 60 and c and all(0x20 < x < 0x100 for x in c) and not re.match(rb'PC\d', bytes(c)):
                    names.setdefault(bytes(c), collections.Counter())[db[f][1][i].strip() or t[1 << 8 | i]] += 1
                    p = bytes(x if x < 0x100 else 0 for x in b['banks'][1][i])     # and as saves made with the patch have it
                    if 0 not in p and len(p) > 1 and not all(chr(x) in ' 0123456789' for x in p): names.setdefault(p, collections.Counter())[db[f][1][i].strip() or t[1 << 8 | i]] += 1
    common = {}
    for n in sorted({n for t in texts.values() for n in t}):
        common[n] = collections.Counter(t[n] for t in texts.values() if n in t).most_common(1)[0][0]
    out = ['; Shining Force III, Traditional Chinese. UTF-8; made by converter/lang.py, may be edited with any text editor.', '[*]']
    out += ['%X=%s' % (n, s) for n, s in common.items()]
    out += ['', '; names as they are kept in a save (the original\'s letters) = what is shown', '[names]']
    for k, v in sorted(names.items()): out.append('%s=%s' % (k.hex().upper(), v.most_common(1)[0][0]))
    for f, t in texts.items():
        out += ['', '[%s %s]' % (f, heads[f])] + ['%X=%s' % (n, s) for n, s in t.items() if common[n] != s]
    p = os.path.join(HERE, '..', 'lang', disc + '.zh-TW.txt')
    open(p, 'w', encoding='utf-8', newline='\n').write('\n'.join(out) + '\n')
    print(p, os.path.getsize(p), 'bytes;', len(texts), 'files,', sum(map(len, texts.values())), 'messages,', len(out), 'lines;', len({c for t in texts.values() for s in t.values() for c in re.sub(r'\{.*?\}', '', s)}), 'characters')
    print(len(changed), 'messages in other words;', 'rules never used:', [x.pattern for x, _ in wording.RULES if x.pattern not in wording.USED])
    for a, b in changed.items():
        if wording.width(b) > max(17, wording.width(a)): print('  wider', wording.width(a), wording.width(b), b)
    json.dump(changed, open(os.path.join(HERE, '..', 'build', 'wording.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    print(sum(filled.values()), 'messages the patch had left empty, in', len(filled), 'files; still empty:', ['%d%02X %s' % (*k, v) for k, v in sorted(missing.items())])
    print(len(names), 'names', [k.hex() for k in names if k[0] < 0x80])


if __name__ == '__main__':
    main(*sys.argv[1:])
