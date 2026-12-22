import sys,json,struct,collections; sys.path.insert(0,'converter'); from disc import Disc; import convert
k=sys.argv[1]; g=json.load(open('games/sc%sjp.json'%k.lower())); d=Disc(open('build/discs.txt',encoding='utf8').read().strip()+'/SHINING_FORCE_3_%s.CUE'%k)
names=[f.strip('/') for f in d.files]
P={n:(b,a) for n,b,a in convert.programs(g,d)}
b,a=P['X002']; X1={i+2 for i,n in enumerate(names) if n.startswith('X1')}; best=(0,)
w=[b[i]<<8|b[i+1] for i in range(0,len(b)-1,2)]
for s0 in range(8):
    r=0
    for i in range(s0,len(w),8):
        r=r+1 if w[i] in X1 or w[i]==0xFFFF and r else 0
        if r>best[0]: best=(r,i-(r-1)*8)
r,i=best; print(k,'entries',r,'first at',hex(a+i*2))
nm=lambda f: names[f-2] if 2<=f<len(names)+2 else '-'
for n in range(-1,r+2):
    e=w[i+n*8:i+n*8+8]
    print(n,'%X'%(a+i*2+n*16),' '.join('%04X'%x for x in e),[nm(x) for x in e if nm(x)!='-'])
