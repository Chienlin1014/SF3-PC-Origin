import sys,glob
from PIL import Image
# newsheet.py OUT COLS FIRST STEP COUNT DIRS...
o,c,a,s,n=sys.argv[1],*map(int,sys.argv[2:6]); L=[]
for d in sys.argv[6:]:
    f=sorted(glob.glob('build/play/%s/gpu*.png'%d),key=lambda x:int(x.split('-')[-1][:-4])); L+=f[a:][::s][:n]
w=1900//c; W=Image.new('RGB',(c*w,-(-len(L)//c)*(w*9//16)))
for i,x in enumerate(L): W.paste(Image.open(x).convert('RGB').resize((w-2,w*9//16-2)),(i%c*w,i//c*(w*9//16)))
W.save('build/%s.png'%o); print(len(L),W.size)
