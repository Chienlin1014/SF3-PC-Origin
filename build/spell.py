"""python build/spell.py DISC SPELL:LEVEL ... [-n N] [-e EVERY] [-w WIDE] [-x interp]: the hero uses a herb that casts this spell on the enemy beside"""
import subprocess,sys,os
from concurrent.futures import ThreadPoolExecutor
K={'1':('1m',0x0602BA9A,0x06032020,0),'2':('2m',0x0602D5D6,0x06033260,20),'3':('gr',0x0602DCCA,0x06033BE0,31),'P':('Ph',0x0602DD7A,0x060332C0,1)}
def cast(k,s,l,n=900,ev=20,opt=(),exe=os.environ.get('SF3_NEW','native/native.exe'),tag=''):
    st,tab,tb,who=K[k]; at=int(open('build/st/%s.txt'%st).read())+1; nm='sp%s%s_%d_%d'%(tag,k,s,l)
    w='%d:%08X=0055,%d:%08X=%02X%02X'%(at,tb+176*who+48,at,tab+6*24,s,l)
    keys='10:A 60:RIGHT@16 100:C 150:C 210:C 290:C 370:C' if k=='3' else '20:RIGHT@16 60:C 120:C 180:C 250:C 330:C' if k=='P' else '40:RIGHT@16 80:C 140:C 200:C 270:C 340:C 410:C'
    r=subprocess.run([sys.executable,'-X','utf8','tests/play.py',st,nm,str(n),keys,str(ev),'--write',w,*opt],env={**os.environ,'SF3_DISC':k,'SF3_EXE':exe,'SF3_GAME':'' if 'interp' in exe else os.environ.get('SF3_GAME_DIR','build/native/games')+'/sc%sjp.sf3'%k.lower()},capture_output=True,text=True,encoding='utf-8',errors='replace')
    for e in ('state','txt'):
        try: os.remove('build/st/%s.%s'%(nm,e))
        except OSError: pass
    return nm,r.stdout.strip()
