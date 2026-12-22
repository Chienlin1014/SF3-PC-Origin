"""Casts any spell at any level, to look at its effect:  python tests/cast.py SPELL:LEVEL ... [-n FIELDS] [-e EVERY] [-p PREFIX]
Gracia (state gr, the harbour battle) uses an item whose spell is replaced; pictures go to build/play/PREFIX_S_L.
Spells: 1 Blaze 2 Freeze 3 Spark 4 Hell Blast 5 Soul Steal 6 Inferno 7 Support 8 Slow 9 Shining 10 Resist 11 Attack
12 Anti-spell 13 Confuse 14 Sleep 15 Charm 16 Drain 17 Heal 18 Aura (the order of the game's own list)."""
import subprocess,sys
from concurrent.futures import ThreadPoolExecutor
a=sys.argv[1:]; n,ev='1300','10'
if '-n' in a: k=a.index('-n'); n=a[k+1]; del a[k:k+2]
if '-e' in a: k=a.index('-e'); ev=a[k+1]; del a[k:k+2]
pre='sp'
if '-p' in a: k=a.index('-p'); pre=a[k+1]; del a[k:k+2]
def go(x):
    s,l=map(int,x.split(':'))
    w='113061:06035160=004F,113061:0602DCCA=%02X%02X'%(s,l)
    r=subprocess.run([sys.executable,'-X','utf8','tests/play.py','gr','%s_%d_%d'%(pre,s,l),n,"10:A 60:RIGHT@16 100:C 150:C 210:C 290:C 370:C",ev,'--write',w],capture_output=True,text=True)
    return x,r.stdout.strip().replace('\n',' | ')
with ThreadPoolExecutor(8) as p:
    for r in p.map(go,a): print(*r)
