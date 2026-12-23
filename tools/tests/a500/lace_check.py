# pages.raw (pages 0+1 = one woven picture of 572 lines): the line numbers it shows
d=open('pi/pages.raw','rb').read(); W=800; L=[]
def lit(y,x): o=(y*W+x)*4; return d[o+1]>128      # A R G B in memory
x0=next(x for x in range(W) if any(lit(y,x) for y in range(100,120)))
for y in range(572):
    L.append(sum(lit(y,x0+8+8*(8-b)+4)<<b for b in range(9)) if lit(y,x0+4) else None)
f=[y for y in range(572) if L[y] is not None]; y0=f[0]
print('x',x0,'first',y0,'lines',len(f),'wrong',sum(L[y]!=y-y0 for y in f),L[y0:y0+8])
