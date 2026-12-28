"""How much of each dot of Black 2's and White 2's title logo is logo.

The game draws its logo with whole dots only, and the rim of the word Pokemon
is already mixed with the title's own ground: black in Black 2, white in White
2.  On any other ground that rim shows as a fringe.  This tool works out, for
every cartridge given, the part each dot of that rim has of the logo, and
writes the numbers as engine/ui/title/logo_rim.inc.  No picture goes into the
file: the colours come from the player's own game (logo.c).

English: the word is the same drawing at the same place in both versions, once
on black and once on white, so the part is known exactly:
1 - (White 2 - Black 2) / 255.  The other languages draw it in two sizes, there
each rim dot is measured between the ground and the logo's colour next to it.

    python tools/logo_rim.py OUT.inc CARTRIDGE.nds|.zip ... [--extract CODE=a/0/2/6 file]
"""
import struct
import sys
import zipfile
from collections import deque

import numpy as np

# where the TM stands: x0, y0, x1, y1 (only its letters stay, not their plate)
TM = dict(IREO=(207,88,223,98),IRDO=(209,88,223,98),IRDF=(200,87,207,91),IREF=(206,85,213,90),IRED=(193,99,200,103),IRDD=(203,88,213,98),IRDJ=(221,58,231,64),IREJ=(220,58,230,64),IRDK=(214,79,224,84),IREK=(215,78,225,84),IREI=(209,85,216,90),IRDI=(205,85,213,90),IRES=(206,85,213,89),IRDS=(203,86,210,91))

def lz(d):
    t=d[0]; n=d[1]|d[2]<<8|d[3]<<16; p=4; o=bytearray()
    if t not in(0x10,0x11): return d
    while len(o)<n:
        f=d[p]; p+=1
        for b in range(8):
            if len(o)>=n: break
            if not f&(0x80>>b): o.append(d[p]); p+=1; continue
            a=d[p]
            if t==0x10: l=(a>>4)+3; s=((a&15)<<8|d[p+1])+1; p+=2
            else:
                k=a>>4
                if k==0: l=((a&15)<<4|d[p+1]>>4)+0x11; s=((d[p+1]&15)<<8|d[p+2])+1; p+=3
                elif k==1: l=((a&15)<<12|d[p+1]<<4|d[p+2]>>4)+0x111; s=((d[p+2]&15)<<8|d[p+3])+1; p+=4
                else: l=k+1; s=((a&15)<<8|d[p+1])+1; p+=2
            for _ in range(l): o.append(o[-s])
    return bytes(o)
def sec(d,m):
    p=struct.unpack_from("<H",d,12)[0]
    while p<len(d):
        t,s=d[p:p+4],struct.unpack_from("<I",d,p+4)[0]
        if t==m: return d[p+8:p+s]
        p+=s
def fileid(r,path):
    f=struct.unpack_from("<I",r,0x40)[0]; cur=0
    parts=path.split("/")
    for i,name in enumerate(parts):
        so,first,_=struct.unpack_from("<IHH",r,f+8*(cur&0xfff)); p=f+so; fid=first
        while True:
            l=r[p]; p+=1
            nm=r[p:p+(l&127)].decode("latin1"); p+=l&127
            if l&128:
                if nm==name and i<len(parts)-1: cur=struct.unpack_from("<H",r,p)[0]; break
                p+=2
            else:
                if nm==name: return fid
                fid+=1
def narc(d):
    p=16; n=struct.unpack_from("<H",d,p+8)[0]; e=[struct.unpack_from("<II",d,p+12+8*i) for i in range(n)]
    p+=struct.unpack_from("<I",d,p+4)[0]; p+=struct.unpack_from("<I",d,p+4)[0]+8
    return [d[p+a:p+b] for a,b in e]

N4=((0,1),(1,0),(0,-1),(-1,0))
def grow(m,seed):
    out=np.zeros(m.shape,int); q=deque()
    for y,x in zip(*np.nonzero(seed)): out[y,x]=seed[y,x]; q.append((y,x))
    while q:
        y,x=q.popleft()
        for i,j in N4:
            u,w=y+i,x+j
            if 0<=u<m.shape[0] and 0<=w<m.shape[1] and m[u,w] and not out[u,w]: out[u,w]=out[y,x]; q.append((u,w))
    return out
def blobs(m,eight):
    seen=np.zeros(m.shape,bool); nb=N4+((1,1),(1,-1),(-1,1),(-1,-1)) if eight else N4
    for y,x in zip(*np.nonzero(m)):
        if seen[y,x]: continue
        q=[(y,x)]; seen[y,x]=1; k=0
        while k<len(q):
            for i,j in nb:
                u,w=q[k][0]+i,q[k][1]+j
                if 0<=u<m.shape[0] and 0<=w<m.shape[1] and m[u,w] and not seen[u,w]: seen[u,w]=1; q.append((u,w))
            k+=1
        yield q
def parts(a,m):
    """1 the word Pokemon, 2 the version's name, 3 the TM"""
    yel=(a[...,0]>240)&(abs(a[...,1]-206)<14)&(a[...,2]<20)&m; seed=np.zeros(m.shape,int)
    big=[q for q in blobs(yel,True) if len(q)>60]
    if not big: seed[m]=2; word=False
    else:
        word=True; foot=max(max(y for y,x in q) for q in big); seed[foot+14:][m[foot+14:]]=2
        for q in big:
            for y,x in q: seed[y,x]=1
    p=grow(m,seed)
    for q in blobs(m&(p==0),True): 
        if len(q)<40:
            for y,x in q: p[y,x]=2
    # the word: strong colours only reach through strong colours, so that what hangs on below is the name's
    return p,word
def alpha(a,m,G,tm):
    p,word=parts(a,m)
    far=np.abs(a-G).max(2); ch=a.max(2)-a.min(2); H,W=m.shape
    T=np.zeros((H,W),bool)
    if tm: x0,y0,x1,y1=tm; T[y0:y1,x0:x1]=1
    al=np.where(m,1.,0.); open_=~m
    for q in blobs(m&(p==1)&(far<=60)&(ch<=60),False):         # the ground seen through the word's letters
        s=set(q); r=[(y+i,x+j) for y,x in q for i in(-1,0,1) for j in(-1,0,1) if (y+i,x+j) not in s]
        if all(m[z] and p[z]==1 for z in r):
            for z in q: open_[z]=1; al[z]=-1
    use=(p==1)&~T          # the names of the versions stay as they are
    front=deque((y,x,0) for y,x in zip(*np.nonzero(open_))); done=open_.copy()
    def solve(y,x,R):
        best=None
        for u in range(max(0,y-R),min(H,y+R+1)):
            for w in range(max(0,x-R),min(W,x+R+1)):
                if not m[u,w] or p[u,w]!=p[y,x] or T[u,w] or far[u,w]<=far[y,x] or not(far[u,w]>=110 or ch[u,w]>=50): continue
                f=a[u,w]-G; d=a[y,x]-G; t=min(1.,max(0.,(d@f)/(f@f))); e=((t*f-d)**2).sum()+14*((u-y)**2+(w-x)**2)
                if best is None or e<best[0]: best=(e,t)
        return best
    while front:
        y,x,k=front.popleft()
        if k==3: continue
        for i,j in N4+((1,1),(1,-1),(-1,1),(-1,-1)):
            u,w=y+i,x+j
            if not(0<=u<H and 0<=w<W) or done[u,w] or not m[u,w] or not use[u,w]: continue
            if abs(i)+abs(j)==2 and k>0: continue
            done[u,w]=1; b=solve(u,w,2); t=1. if b is None or b[0]>3000 else b[1]
            if t==1. and far[u,w]<=48 and ch[u,w]<=48 and (k==0 or p[u,w]==1): t=0.   # nothing but ground
            al[u,w]=1. if t>.95 else t
            if t<.4: front.append((u,w,k+1))
    for y,x in zip(*np.nonzero(al==-1)):
        b=solve(y,x,3); al[y,x]=0 if b is None else b[1]
    if tm:
        l=a.mean(2); q=np.clip(l/215,0,1) if G==0 else np.clip((255-l)/150,0,1); al=np.where(T&m,np.where(q<.3,0,q),al)
    return al,p,T

def picture(m):
    """the logo's 256 x 192 dots as 15-bit colours, and which are there"""
    m=[lz(x) if x[:1] in(b"\x10",b"\x11") else x for x in m[:3]]
    c=sec(m[0],b"RAHC"); s=sec(m[1],b"NRCS"); l=sec(m[2],b"TTLP"); ch=c[24:]
    w,h=struct.unpack_from("<HH",s,0); e=np.frombuffer(s[12:],"<u2"); pal=np.frombuffer(l[16:],"<u2")
    t=np.frombuffer(ch[:len(ch)//64*64],np.uint8).reshape(-1,8,8); out=np.zeros((h,w),np.uint8)
    for k in range(w//8*(h//8)):
        q=t[e[k]&1023]
        if e[k]&1024: q=q[:,::-1]
        if e[k]&2048: q=q[::-1]
        y,x=k//(w//8)*8,k%(w//8)*8; out[y:y+8,x:x+8]=q
    out=out[:192,:256]; return pal[out]&0x7fff,out!=0
def rgb(v): return np.stack([(v>>j&31).astype(int)*255//31 for j in(0,5,10)],2).astype(float)
def key(v,m):
    h=2166136261
    for x in np.where(m,v|0x8000,0).ravel():
        h=((h^(int(x)&255))*16777619)&0xffffffff; h=((h^(int(x)>>8))*16777619)&0xffffffff
    return h
def pack(al,m):
    """the logo's dots row by row: 0-9 A-V a part of 31, a-z 1 to 26 whole dots, * 200 whole dots"""
    s="";run=0;D="0123456789ABCDEFGHIJKLMNOPQRSTUV"
    for v in al[m]:
        q=int(round(float(v)*31))
        if q==31: run+=1; continue
        s+="*"*(run//200); run%=200; s+="z"*(run//26); run%=26
        if run: s+=chr(96+run)
        run=0; s+=D[q]
    return s
def main():
    pics={}; args=sys.argv[2:]
    for z in args:
        if z[:2]=="--": continue
        if "=" in z[:5]: pics[z[:4]]=picture(narc(open(z[5:],"rb").read())); continue
        r=open(z,"rb").read() if z.lower().endswith(".nds") else None
        if r is None:
            Z=zipfile.ZipFile(z); n=[n for n in Z.namelist() if n.lower().endswith(".nds")]; r=Z.read(n[0]) if n else b""
        code=r[12:16].decode("latin1")
        if code in pics or code[:3] not in("IRE","IRD"): continue
        i=fileid(r,"a/0/2/6"); a,b=struct.unpack_from("<II",r,struct.unpack_from("<I",r,0x48)[0]+8*i); pics[code]=picture(narc(r[a:b]))
    exact=None
    if "IREO" in pics and "IRDO" in pics:
        (k,mk),(w,mw)=pics["IREO"],pics["IRDO"]
        exact=(1-(np.where(mw[...,None],rgb(w),255.)-np.where(mk[...,None],rgb(k),0.))/255).mean(2); exact=np.where(exact>.93,1,np.where(exact<.06,0,exact))
    f=open(sys.argv[1],"w",newline="\n"); f.write("/* made by tools/logo_rim.py: the key of a logo's picture, its ground, the parts of its rim */\n")
    for c in sorted(pics):
        v,m=pics[c]; G=0. if c[2]=="E" else 255.; al,p,T=alpha(rgb(v),m,G,TM[c])
        if c[3]=="O" and exact is not None: al=np.where((p==1)&~T&m,exact,al)
        s=pack(al,m); f.write("{ 0x%08Xu, %d, /* %s */\n"%(key(v,m),int(G),c)); f.write("\n".join('  "%s"'%s[i:i+100] for i in range(0,len(s),100))+" },\n"); print(c,"%08X"%key(v,m),len(s))
        if len(s)>4000: print("  long")
main()
