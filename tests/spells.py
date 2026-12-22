"""Every spell at every level, converted against interpreted:  python tests/spells.py DISC [IDS 1-24]
The hero of a saved battle uses a herb that is made to cast it (build/spell.py). Then again at 16:9: one row of pictures each, build/spells_DISC_N.png"""
import os,sys,glob,struct
from concurrent.futures import ThreadPoolExecutor
os.chdir(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path.insert(0,'build')
import spell
from PIL import Image,ImageDraw
k=sys.argv[1]; a,b=map(int,(sys.argv[2] if len(sys.argv)>2 else '1-24').split('-'))
I={'1':'interp1/interp1.exe','2':'interp2/interp2.exe','3':'interp/interp.exe','P':'interpP/interpP.exe'}[k]
src=spell.K[k][0]; j=src+'j'                       # the same start with no translated message under way
d=open('build/st/%s.state'%src,'rb').read(); i=d.find(b'\x04text')
if i>=0: n=struct.unpack_from('<Q',d,i+5)[0]; d=d[:i]+b'\x04text'+struct.pack('<Q',16)+bytes(16)+d[i+13+n:]
open('build/st/%s.state'%j,'wb').write(d); open('build/st/%s.txt'%j,'w').write(open('build/st/%s.txt'%src).read())
KJ=dict(spell.K); KJ[k]=(j,)+spell.K[k][1:]
num=lambda x:int(x.split('-')[-1][:-4]); at=int(open('build/st/%s.txt'%src).read())
rd=lambda x: open(x,'rb').read() if os.path.exists(x) else b''
def go(x):
    s,l=x; spell.K=KJ
    if '--look' not in sys.argv:
        ni,oi=spell.cast(k,s,l,1500,30,exe=I,tag='i'); nn,on=spell.cast(k,s,l,1500,30,tag='n')
        fi=glob.glob('build/play/%s/*.png'%ni); bad=sorted({num(f)-at for f in fi if rd(f)!=rd(f.replace(ni,nn))})
        if not bad:
            for f in fi+glob.glob('build/play/%s/*.png'%nn): os.remove(f)
    else: bad=[];fi=[1];oi=on='exit 0'
    nw,ow=spell.cast(k,s,l,1500,20,('--lang','1','--wide','54'),tag='w')
    return x,len(fi),bad,oi,on,ow,nw
todo=[(s,l) for s in range(a,b+1) for l in range(1,5)]
same=0; rows=[]
with ThreadPoolExecutor(8) as p:
    for x,c,bad,oi,on,ow,nw in p.map(go,todo):
        if bad or not c or any('exit 0' not in o for o in (oi,on,ow)): print(x,c,bad,[o for o in (oi,on,ow) if 'exit 0' not in o],flush=True)
        else: same+=1
        rows.append((x,nw))
print('scenario %s: %d of %d spells the same'%(k,same,len(todo)))
for q in range(0,len(rows),16):
    W=Image.new('RGB',(12*158,16*92)); dr=ImageDraw.Draw(W)
    for i,(x,nw) in enumerate(rows[q:q+16]):
        f=sorted(glob.glob('build/play/%s/gpu*.png'%nw),key=num); f=[y for y in f if num(y)-at>=600][:36:3]
        for m,y in enumerate(f): W.paste(Image.open(y).convert('RGB').resize((156,88)),(m*158,i*92))
        dr.text((2,i*92+2),'%d:%d'%x,fill='yellow')
    W.save('build/spells_%s_%d.png'%(k,q//16))
