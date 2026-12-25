"""Every text of our own windows has its Japanese, with the same places for values, and nothing in the table is left over:
python -X utf8 tests/ui.py"""
import glob, re, sys
LIT = re.compile(r'(?<![\w"])L"((?:[^"\\]|\\.)*)"')
HAN = re.compile('[\u3400-\u9fff]')
NOT = {'繁體中文', '中文', '日本語', '第一部', '未設定', '未定義'}     # each language in its own words; what is looked for in the game's text
files = [f for f in glob.glob('runtime/host/*.cpp') + glob.glob('runtime/native/*.cpp')]
used = {}
for f in files:
    for i, l in enumerate(open(f, encoding='utf-8'), 1):
        for m in LIT.finditer(l.split('//')[0] if 'http' not in l else l):
            if HAN.search(m[1]): used.setdefault(m[1], '%s:%d' % (f, i))
used.update({t: 'converted' for t in re.findall(r'host_fatal\("([^"]*[\u3400-\u9fff][^"]*)"\)', open('third_party/saturn-recomp/runtime/src/app/main.cpp', encoding='utf-8').read())})
table = dict(re.findall(r'^\{L"((?:[^"\\]|\\.)*)", L"((?:[^"\\]|\\.)*)"\},$', open('runtime/host/ui_ja.inc', encoding='utf-8').read(), re.M)) if '--list' not in sys.argv else {}
if '--list' in sys.argv: print('\n'.join('%s\t%s' % (w, t) for t, w in used.items())); sys.exit()
bad = 0
for t, w in used.items():
    if t not in table and t not in NOT - {'第一部'}: bad += 1; print('no Japanese', w, t)
for t, j in table.items():
    if t not in used: bad += 1; print('not used', t)
    if re.findall(r'%\w+', t) != re.findall(r'%\w+', j): bad += 1; print('values differ', t, j)
    if re.search('[們這請擇轉檔讀寫戰經驗關裡對說為與]', j) or ''.join(c for c in j if c not in '☰⧉').encode('cp932', 'ignore').decode('cp932') != j.replace('☰', '').replace('⧉', ''): bad += 1; print('Chinese in the Japanese?', j)
print(len(used), 'texts,', len(table), 'in Japanese:', 'NOT OK' if bad else 'ok')
sys.exit(bad > 0)
