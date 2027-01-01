"""The numbers with which Black 2's and White 2's title logo stands on any ground.

The game draws its logo with whole dots only, and the outline is already mixed
with the title's own ground: black in Black 2, white in White 2.  On any other
ground that shows as a fringe.  This tool works out, for every cartridge given,
how much of each outline dot is logo and where its colour comes from, and
writes that as games/bw2/ui/sets/title/logo_edge.inc.  No picture goes into the
file: every colour comes from the player's own game
(engine/ui/title/logo_edge.c, which also says how the numbers are read).

Two strings a logo.  The outline: the word Pokemon, the version's name, the TM.
The exact part, Black 2 only: the figure 2 is one drawing in both games, so its
strength is known, 1 - (White 2 - Black 2) / 255.
  - English, Italian, Spanish, Japanese: the two games' 2 lies dot on dot.
  - Korean: at the same place, but not every dot is the same.
  - French, German: the 2 is drawn in another size in the two games.  There
    English's strengths are laid over it (FIT, found with a search), which is
    close and not exact.
English's word Pokemon is exact in the same way.  In the other languages it has
two sizes and is measured against the colour next to it.

    python tools/logo_edge.py OUT.inc CARTRIDGE.nds|.zip ... [CODE=a/0/2/6 file]
    python tools/logo_edge.py --test OUT.txt CODE x0,y0,x1,y1 CARTRIDGE
                   (one picture for EIDOS_DEBUG_LOGO_EDGE; the box is the TM's)
"""
import struct
import sys
import zipfile
from collections import deque

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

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

def G(c,k): a,m=P[c][k]; return np.where(m[...,None],a,255.*k)
def dots(v): return np.floor((np.stack([(v>>j&31).astype(int) for j in(0,5,10)],2)*255+15)/31)
g=lambda q:q.max(-1)-q.min(-1)
FIT=dict(F=(1.0438,1.0496,-6.1764,-6.418),D=(1.0897,1.0839,-13.3467,-32.0306),I=(1.0364,1.0306,-5.5578,5.0341),S=(1.0408,1.0463,-5.2482,-8.6372),J=(.9441,.9456,17.6393,4.8058),K=(1.0268,1.0345,-6.5132,-8.9409))
SHIFT=dict(O=(0,1),I=(1,-22),S=(-1,-12),J=(0,-1),K=(0,0))
TWO=[(204,75.6),(211.6,72.9),(216,72.9),(221.8,75.4),(227.2,79.2),(228.8,84),(229.5,89),(228.8,93.2),(226.6,97.4),(221.6,104.7),(244.2,99.8),(232.2,110.8),(237.4,114.8),(230.6,118),(233,122.9),(187,125.5),(190.8,110.6),(198,107),(207,97),(191,97),(193,90),(199,78)]
ICE=((74,77,180,202),(77,79,180,198),(74,77,221,240),(77,80,226,240),(80,82,226,246),(82,84,228,246),(84,99,229,246),(94,98,227,246),(106,118,176,188))
H,W=192,256
def rim(a,m,GG,use):          # putK.py, unchanged but that it says where a colour comes from
    con=np.abs(a-GG).mean(-1); d=np.where(m,99,0); kind=np.full((H,W),12)
    for k in range(1,5):
        n=np.pad(d,1,constant_values=0); nb=np.minimum.reduce([n[:-2,1:-1],n[2:,1:-1],n[1:-1,:-2],n[1:-1,2:]]); d=np.where((d==99)&(nb==k-1),k,d)
    al=np.where(m,1.,0.); solid=np.zeros((H,W),bool)
    if GG==0:
        mx=a.max(-1)
        for y,x in zip(*np.nonzero((d<=2)&(d>=1)&use)):
            y0,x0=max(0,y-2),max(0,x-2); q=mx[y0:y+3,x0:x+3]*((d[y0:y+3,x0:x+3]>=1)&(d[y0:y+3,x0:x+3]<=2)&use[y0:y+3,x0:x+3]); solid[y,x]=np.sort(q.ravel())[-3]<118
        ch=g(a); add=np.zeros((H,W),bool)
        for y,x in zip(*np.nonzero((d==1)&use&(mx<118))):
            y0,x0=max(0,y-2),max(0,x-2); w=(slice(y0,y+3),slice(x0,x+3)); e=(d[w]==1)&use[w]; i=(d[w]>=2)&use[w]
            add[y,x]=(mx[w][e]<118).mean()>.8 and i.any() and np.median(ch[w][i])<40
        solid|=add; seen=np.zeros((H,W),bool)
        for y,x in zip(*np.nonzero(solid)):
            if seen[y,x]: continue
            q=[(y,x)]; seen[y,x]=1
            for u,v in q:
                for i in(-1,0,1):
                    for j in(-1,0,1):
                        if 0<=u+i<H and 0<=v+j<W and solid[u+i,v+j] and not seen[u+i,v+j]: seen[u+i,v+j]=1; q.append((u+i,v+j))
            if len(q)<8:
                for u,v in q: solid[u,v]=0
    for L in (1,2,3):
        old=al.copy()
        for y,x in zip(*np.nonzero((d==L)&use&~solid)):
            nb=old[max(0,y-1):y+2,max(0,x-1):x+2]; nd=d[max(0,y-1):y+2,max(0,x-1):x+2]
            if L>1 and not ((nb<.3)&(nd<L)).any(): continue
            y0,x0=max(0,y-2),max(0,x-2); q=con[y0:y+3,x0:x+3]*((d[y0:y+3,x0:x+3]>=1)&(d[y0:y+3,x0:x+3]<=L+1)&use[y0:y+3,x0:x+3]); i=np.unravel_index(q.argmax(),q.shape); r=min(1.,1.2*con[y,x]/max(q[i],1))
            r=0 if r<.22 else r
            if r<1: al[y,x]=r; kind[y,x]=(y0+i[0]-y+2)*5+(x0+i[1]-x+2)
    kind[solid]=26
    return al,kind
def ex_of(c):
    e=(1-(G(c,1)-G(c,0))/255).mean(-1); return np.where(e>.93,1,np.where(e<.06,0,e))
def warp(q,p,fill):
    yy,xx=np.mgrid[:H,:W].astype(float); yy=np.clip(p[0]*yy+p[2],0,H-1.001); xx=np.clip(p[1]*xx+p[3],0,W-1.001); y0,x0=yy.astype(int),xx.astype(int); fy,fx=yy-y0,xx-x0
    return (q[y0,x0]*(1-fy)*(1-fx)+q[y0+1,x0]*fy*(1-fx)+q[y0,x0+1]*(1-fy)*fx+q[y0+1,x0+1]*fy*fx)
def moved(a,dy,dx):
    o=np.full(a.shape,255.); o[max(0,dy):H+min(0,dy),max(0,dx):W+min(0,dx)]=a[max(0,-dy):H+min(0,-dy),max(0,-dx):W+min(0,-dx)]; return o
def strength2(c):
    dy,dx=SHIFT[c]; w=moved(G(c,1),dy,dx); al=(1-(w-G(c,0))/255).mean(-1); return np.clip(np.where(al>.96,1,np.where(al<.02,0,al)),0,1),g(w)<40
def exact(c,m,opt):
    B=G(c,0); src=opt.get("src","O"); p=FIT.get(c,(1,1,0,0))        # p: from this picture to English (the places), p2: to the language the strength is from
    poly=[((x-p[3])/p[1]+0,(y+26-p[2])/p[0]) for x,y in TWO]
    if c in SHIFT: al,gw=strength2(c)
    else:
        p2=opt["p2"]; a0,gw0=strength2(src); al=np.clip(warp(a0,p2,0),0,1); gw=warp(gw0.astype(float),p2,1)>.5
    Q=24; i=Image.new("L",(W*Q,H*Q)); ImageDraw.Draw(i).polygon([(x*Q,y*Q) for x,y in poly],fill=255)
    t3=np.array(i.resize((W*3,H*3),Image.BOX)).astype(float)/255; near=(np.array(Image.fromarray((t3>0).astype("uint8")*255).filter(ImageFilter.MaxFilter(9)))>0).reshape(H,3,W,3).any((1,3))
    pm0=B.mean(-1); cut=np.zeros((H,W),bool)
    for y0,y1,x0,x1 in opt.get("ice",ICE):
        f=(lambda v:v) if opt.get("raw") else None
        if opt.get("raw"): cut[y0:y1,x0:x1]=1
        else: cut[int(round((y0+26-p[2])/p[0])):int(round((y1+26-p[2])/p[0])),int(round((x0-p[3])/p[1])):int(round((x1-p[3])/p[1]))]=1
    if c not in SHIFT: cut[:int(round((98-p[2])/p[0]))]=1
    for y0,y1,x0,x1 in opt.get('cut',()): cut[y0:y1,x0:x1]=1
    al=np.where(cut,0,al)
    gB=g(B)<40; reach=~m&near; mx=B.max(-1); grey=gB&gw
    for _ in range(5):
        n=np.pad(reach,1); nb=n[:-2,1:-1]|n[2:,1:-1]|n[1:-1,:-2]|n[1:-1,2:]; reach|=nb&grey&near&(mx<170)&m
    gr=grey|~m; hi=reach&gr; own=m&grey&near&~reach&(t3.reshape(H,3,W,3).mean((1,3))>.9)
    for y0,y1,x0,x1 in opt.get("keep",()):
        q=np.zeros((H,W),bool); q[y0:y1,x0:x1]=1; q&=m&gB; own|=q; hi&=~q
    n=np.pad(hi,1); by=np.any([n[1+i:1+i+H,1+j:1+j+W] for i in(-1,0,1) for j in(-1,0,1)],0)
    way=np.zeros((H,W),int); way[by&gr]=2; way[hi]=1; way[own]=np.where(gr[own],3,4); return al,way
def code(al,kind,plain,box):
    D="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ!#$%&'()+,-./:;<=>@[]^_`{|}~"; y0,y1,x0,x1=box; s="";run=0
    def flush(r): return "*"*(r//200)+"z"*(r%200//26)+(chr(96+r%200%26) if r%200%26 else "")
    for y in range(y0-3,y1+3):
        for x in range(x0-3,x1+3):
            ok=0<=y<H and 0<=x<W
            if not ok or plain[y,x]: run+=1; continue
            v=int(round(al[y,x]*63)); v=56 if v==57 and al[y,x]<.9 else 18 if v==19 and al[y,x]<=.3 else v; s+=flush(run)+D[v]+D[kind[y,x]]; run=0
    return s
def holes(c,k,opt):
    a,m=P[c][k]; m=m.copy(); f=np.abs(a-255.*k).max(-1)<=opt.get("tol",12); n=0
    for y,x in opt.get("hole",()):
        q=[(y,x)]; assert f[y,x],(c,k,y,x,a[y,x])
        while q:
            u,v=q.pop()
            if m[u,v] and f[u,v]: m[u,v]=False; n+=1; q+=[(u+1,v),(u-1,v),(u,v+1),(u,v-1)]
    for y0,y1,x0,x1 in opt.get("wedge",()):
        z=f[y0:y1,x0:x1]&m[y0:y1,x0:x1]; n+=int(z.sum()); m[y0:y1,x0:x1]&=~z
    if n: print("cleared inside",c,k,n)
    return m
def make(c,k,opt):
    m0=P[c][k][1]; a,m=P[c][k][0],holes(c,k,opt); a=a.astype(float); GG=255.*k; ga=np.where(m[...,None],a,GG); al1,p,T=alpha(a,m,GG,TM[("IRE","IRD")[k]+c])
    tm=T.copy(); word=(p==1)&~T
    if c=="O":
        ex=ex_of("O"); tm[:]=0; tm[88:91,209:223]=1; tm[91:98,207:223]=1; pp=[q_parts(*P[c][i]) for i in(0,1)]
        word=((pp[0]==1)|(pp[1]==1))&~((pp[0]==2)|(pp[1]==2)); word[:88]|=(P[c][0][1]|P[c][1][1])[:88]; word&=~tm; p=pp[k]; al1=ex
    if c!="O":
        far=np.abs(a-GG).max(-1); gy=(g(a)<=45)&(far<=80)&word
        for _ in range(6):
            n=np.pad(al1<.5,1,constant_values=True); nb=np.any([n[1+i:1+i+H,1+j:1+j+W] for i,j in((0,1),(1,0),(0,-1),(-1,0),(1,1),(1,-1),(-1,1),(-1,-1))],0); z=gy&nb&(al1>far/160)
            al1=np.where(z,np.where(far<=30,0,far/200),al1)
    al,kind=rim(a,m,GG,(p==2)&~word&~tm)
    al=np.where(word,al1,al); kind=np.where(word&(al<1),25,kind); l=ga.mean(-1); q=np.clip(l/215,0,1) if k==0 else np.clip((255-l)/150,0,1); q=np.where(q<.3,0,q); al=np.where(tm,q,al); kind=np.where(tm,27,kind)
    if c!="O":          # a few dots left alone belong to nothing
        seen=np.zeros((H,W),bool); on=(al>0)&~tm
        for y,x in zip(*np.nonzero(on)):
            if seen[y,x]: continue
            q=[(y,x)]; seen[y,x]=1
            for u,v in q:
                for i,j in((0,1),(1,0),(0,-1),(-1,0)):
                    if 0<=u+i<H and 0<=v+j<W and on[u+i,v+j] and not seen[u+i,v+j]: seen[u+i,v+j]=1; q.append((u+i,v+j))
            if len(q)<6:
                for u,v in q: al[u,v]=0
    for y,x0,x1 in opt.get("gap",()):
        for x in range(x0,x1): al[y,x]=1; kind[y,x]=28
    ys,xs=np.nonzero(m0); box=(ys.min(),ys.max()+1,xs.min(),xs.max()+1)
    s1=code(al,kind,(kind==12)&(al==np.where(m0,1,0)),box); s2=""
    if k==0 and opt.get("exact",True): a2,way=exact(c,m,opt); s2=code(a2,way,way==0,box)
    return s1,s2,box
def q_parts(a,m):             # parts() of the approved script, for English
    from collections import deque
    p=np.zeros((H,W),int); q=deque(); yel=(a[...,0]>230)&(a[...,1]>190)&(a[...,2]<40)
    for y,x in zip(*np.nonzero(m)):
        if yel[y,x] and y<100: p[y,x]=1; q.append((y,x))
        elif y>108: p[y,x]=2; q.append((y,x))
    while q:
        y,x=q.popleft()
        for i,j in((0,1),(1,0),(0,-1),(-1,0)):
            u,w=y+i,x+j
            if 0<=u<H and 0<=w<W and m[u,w] and not p[u,w]: p[u,w]=p[y,x]; q.append((u,w))
    return p
OPT={("J",0):dict(cut=[(119,128,193,200)]),("F",1):dict(wedge=[(103,106,171,181)]),("I",1):dict(wedge=[(101,106,173,186)],hole=[(70,134),(99,83)]),("S",1):dict(wedge=[(101,107,167,181)],hole=[(101,109),(78,174)]),("F",0):dict(cut=[(92,102,190,204)],src="O",p2=(1.0438,1.0496,-6.1764,-6.418)),("D",0):dict(cut=[(98,105,205,222),(118,137,254,256)],src="O",p2=(1.0897,1.0839,-13.3467,-32.0306)),("O",0):dict(keep=[(133,147,146,162)]),("O",1):dict(gap=[(103,221,225),(104,223,228),(105,224,226),(106,224,226),(107,225,227)])}
P={}; KEY={}
def read(names,only=None):
    for z in names:
        if "=" in z[:5]: code,d=z[:4],open(z[5:],"rb").read()
        else:
            r=open(z,"rb").read() if z.lower().endswith(".nds") else None
            if r is None:
                Z=zipfile.ZipFile(z); n=[n for n in Z.namelist() if n.lower().endswith(".nds")]; r=Z.read(n[0]) if n else b""
            code=r[12:16].decode("latin1"); i=fileid(r,"a/0/2/6"); x,y=struct.unpack_from("<II",r,struct.unpack_from("<I",r,0x48)[0]+8*i); d=r[x:y]
        if code[:3] not in(only or ("IRE","IRD")): continue
        v,m=picture(narc(d)); k=int(code[2] in"DA"); P.setdefault(code[3],[None,None])[k]=(dots(v),m); KEY[code[3],k]=key(v,m)
def literal(s): return "\n".join('  "%s"'%s[i:i+100] for i in range(0,len(s),100)) or '  ""'
def main():
    if sys.argv[1]=="--test":
        out,code,box=sys.argv[2:5]; TM[code]=tuple(int(v) for v in box.split(",")); read(sys.argv[5:],(code[:3],)); c,k=code[3],int(code[2] in"DA"); P[code]=P.pop(c)
        TM[("IRE","IRD")[k]+code]=TM[code]; s1,s2,b=make(code,k,dict(exact=False)); open(out,"w",newline="\n").write("%d\n%s\n%s\n"%(255*k,s1,s2)); print(code,len(s1)); return
    read(sys.argv[2:]); f=open(sys.argv[1],"w",newline="\n"); f.write("/* made by tools/logo_edge.py: the key of a logo's picture, its ground, the outline's numbers, the exact part's */\n")
    for c in sorted(P):
        for k in(0,1):
            if P[c][k] is None: continue
            s1,s2,b=make(c,k,OPT.get((c,k),{})); f.write("{ 0x%08Xu, %d, /* %s%s */\n%s,\n%s },\n"%(KEY[c,k],255*k,("IRE","IRD")[k],c,literal(s1),literal(s2))); print(c,k,"%08X"%KEY[c,k],len(s1),len(s2))
main()
