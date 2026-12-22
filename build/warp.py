"""warp.py DISC PATTERN[,PATTERN..] [FIELDS KEYS EVERY]: goes to each scene whose X1 program matches, from the end of the opening dream.
Every scene that could come next is given that scene's files. Pictures -> build/warp/DISC_NAME.png"""
import sys,re,os,subprocess,glob
from concurrent.futures import ThreadPoolExecutor
from PIL import Image,ImageDraw
k=sys.argv[1]; pats=sys.argv[2].split(','); n=sys.argv[3] if len(sys.argv)>3 else '1500'; keys=sys.argv[4] if len(sys.argv)>4 else 'MASH:C:40'; ev=sys.argv[5] if len(sys.argv)>5 else '250'
src=dict(zip('123P',('1w','2w','3w','Pw')))[k]; exe=os.environ.get('SF3_EXE')
rows=[]
for l in open('build/scn%s.txt'%k,encoding='utf-8').read().split('\n')[1:]:
    m=re.match(r"(-?\d+) ([0-9A-F]+) ((?:[0-9A-F]{4} ){8})\[(.*)\]",l)
    if m and int(m[1])>=0 and 'X1' in m[4] and 'DREAM.BIN' not in m[4].split(',')[0]: rows.append((int(m[1]),int(m[2],16),m[3].split(),m[4].replace("'",'').split(', ')))
ALL=rows
def go(r):
    i,_,w,nm=r; name='%s_%s_%d'%(k,nm[0][2:-4],i); at=int(open('build/st/%s.txt'%src).read()); wr=[]
    for _,a,x,y in ALL:
        if y[0] in FIRST[k]: wr+=['%d:%08X=%s'%(at+2,a+2*j,w[j]) for j in range(7)]
    p=subprocess.run([sys.executable,'-X','utf8','tests/play.py',src,'w'+name,n,keys,ev,'--lang','1','--wide','54','--write',','.join(wr)],env={**os.environ,'SF3_DISC':k},capture_output=True,text=True,encoding='utf-8',errors='replace')
    out=[l for l in p.stdout.split('\n') if l.strip()]
    log=open('build/play/w%s/log.txt'%name,encoding='utf-8',errors='replace').read()
    bad=[l[:160] for l in log.split('\n') if re.search(r'not as on the disc|FATAL|not done|unknown|illegal',l)]
    it=re.findall(r'interpreted instructions: (\d+)',open('build/play/w%s/interpreted.txt'%name).read()) if os.path.exists('build/play/w%s/interpreted.txt'%name) else ''
    return name,out[-1] if out else '?',it,sorted(set(re.sub(r'^\[.*?\] ','',b) for b in bad))
FIRST={'1':('X1OP101.BIN','X1OP102.BIN','X1OP103.BIN'),'2':('X1SNIOKI.BIN','X1BTL201.BIN','X1OP201.BIN'),'3':('X1OP301.BIN','X1BTL301.BIN','X1HNSNOP.BIN'),'P':('X1BTLPRE.BIN',)}
if __name__=='__main__':
    seen=set(); todo=[]
    for r in rows:
        key=tuple(r[2][:7])
        if key in seen or not any(re.search(p,r[3][0]) for p in pats): continue
        seen.add(key); todo.append(r)
    print(len(todo),'scenes')
    with ThreadPoolExecutor(6) as p:
        for x in p.map(go,todo): print(*x)
