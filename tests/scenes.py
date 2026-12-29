"""Every scene of a game, converted against interpreted:  python tests/scenes.py DISC [PATTERN]
Goes straight to each scene from the end of the opening dream (build/warp.py), talks and walks a little; every picture must be the same.
SF3_GAME_DIR=build/native/games tests the machine code instead of the C++; SF3_OTHER=DIR/PROGRAM.exe against another build of it."""
import sys,os,re,subprocess,glob
from concurrent.futures import ThreadPoolExecutor
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path.insert(0,'build')
k=sys.argv[1]; pat=sys.argv[2] if len(sys.argv)>2 else '.'
sys.argv=['warp.py',k,'.']; import warp
src=k+'wj'; G=os.environ.get('SF3_GAME_DIR'); I=os.environ.get('SF3_OTHER') or {'1':'interp1/interp1.exe','2':'interp2/interp2.exe','3':'interp/interp.exe','P':'interpP/interpP.exe'}[k]
at=int(open('build/st/%s.txt'%src).read()); N=900
# scenario 3: line 0 of the list lies before the game's own table (0602F7D0) and is no scene; two more are the developers' leftovers, which no
# exit of any scene leads to: 78 has a map without two blocks its kind needs, 166 a program made for an older 1ST.BIN (it calls 32 old addresses)
NONE={'3':(0,)}.get(k,()); LEFT={'3':(78,166)}.get(k,())
KEYS='5:C 45:C 85:C 125:C 165:C 205:C 245:C 300:LEFT@40 350:DOWN@60 420:C 460:C 500:RIGHT@50 560:UP@40 610:C 650:C 690:C 730:C 770:A 800:UP@20 830:C 870:C'
def go(r):
    i,_,w,nm=r; name='%s_%s_%d'%(k,nm[0][2:-4],i)
    wr=','.join('%d:%08X=%s'%(at+2,a+2*j,w[j]) for _,a,x,y in warp.ALL if y[0] in warp.FIRST[k] for j in range(7)); out=[]
    for t,exe in (('n',os.environ.get('SF3_NEW','native/native.exe') if G else 'sc%sjp/sc%sjp.exe'%(k.lower(),k.lower())),('i',I)):
        p=subprocess.run([sys.executable,'-X','utf8','tests/play.py',src,'z%s%s'%(t,name),str(N),KEYS,'60','--write',wr],env={**os.environ,'SF3_DISC':k,'SF3_EXE':exe,'SF3_GAME':G+'/sc%sjp.sf3'%k.lower() if G and (t=='n' or os.environ.get('SF3_OTHER')) else ''},capture_output=True,text=True,encoding='utf-8',errors='replace')
        out.append(p.stdout.strip().split('\n')[-1])
        try: os.remove('build/st/z%s%s.state'%(t,name))
        except OSError: pass
    f=sorted(glob.glob('build/play/zi%s/*.png'%name)); rd=lambda x: open(x,'rb').read() if os.path.exists(x) else b''
    bad=[int(re.findall(r'(\d+)\.png',x)[0])-at for x in f if rd(x)!=rd(x.replace('/zi','/zn').replace('\\zi','\\zn'))]
    for t in 'ni':
        for x in glob.glob('build/play/z%s%s/*.png'%(t,name)):
            if not bad: os.remove(x)
    return name,len(f),bad,out if 'exit 0' not in out[0] or 'exit 0' not in out[1] else ''
if __name__=='__main__':
    seen=set(); todo=[]
    for r in warp.rows:
        q=tuple(r[2][:7])
        if r[0] in NONE or q in seen or not re.search(pat,r[3][0]): continue
        seen.add(q); todo.append(r)
    ok=pics=left=0
    with ThreadPoolExecutor(8) as p:
        for n,c,bad,o in p.map(go,todo):
            pics+=c
            if int(n.rsplit('_',1)[1]) in LEFT: left+=1; print(n,'a leftover the game never goes to:',c,'pictures, differ at',bad,o,flush=True)
            elif bad or o or not c: print(n,c,'pictures, differ at',bad,o,flush=True)
            else: ok+=1
    print('scenario %s: %d of %d scenes the same, %d pictures'%(k,ok,len(todo)-left,pics))
