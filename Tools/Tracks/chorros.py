"""Generate the authored mountain loop from the supplied Los Chorros references.

From the project root: python -B Tools/Tracks/chorros.py
Reuses packed video and foliage texture samples if the originals are absent.
To resample pass --video PATH_TO_CHORROS_MP4. No audio is read.
Use --trees PATH_TO_ARBOLES to recompile the five masked woodland materials.
Use --scenery-only to leave the route, ceiling and item data unchanged.
Requires Python 3, numpy, scipy, pillow and opencv-python.
"""
from pathlib import Path
import argparse, struct, math, io
import numpy as np
import cv2
from scipy.ndimage import gaussian_filter1d
from PIL import Image,ImageFont,ImageDraw
from mesh import GAME,OUT
from features import gates

NAME='Chorros'
WIDTH=6.90
MODEL=OUT.parent/'Models'/'Chorros.pkm'
UP=np.array([0.,0.,1.])
# Map coordinates in the 656x383 survey image. X east and Y south, clockwise.
# Lower connection follows the arterial road back to Pedrera Las Lajas.
BENDS=np.array([
 (70,78),(99,75),(129,57),(156,41),(179,32),(199,34),
 (216,50),(230,61),(244,58),(258,56),(268,62),(286,63),(307,56),
 (321,58),(332,65),(343,58),(354,55),(364,61),(373,78),(376,94),
 (384,102),(413,105),(433,103),(440,106),(448,118),(452,124),
 (459,114),(471,111),(484,114),(495,121),(494,134),(485,152),
 (486,170),(484,184),(474,195),(452,199),(439,210),(423,214),
 (408,214),(377,205),(342,194),(301,181),(249,166),(205,158),
 (167,153),(134,145),(112,137),(76,132),(53,124),(37,110),(35,91),(45,81)
],float)

def norm(a):
    return a/np.maximum(1e-12,np.linalg.norm(a,axis=-1,keepdims=True))
def spaced(p,n):
    q=np.vstack((p,p[:1]))
    s=np.r_[0.,np.linalg.norm(np.diff(q,axis=0),axis=1).cumsum()]
    return np.column_stack([np.interp(np.arange(n)*s[-1]/n,s,col) for col in q.T])
def length(p):
    return np.linalg.norm(np.roll(p,-1,axis=0)-p,axis=1).sum()
def route():
    # Smooth the tight branches while keeping sightlines and a broad, constant width.
    p=spaced(BENDS,5000)
    for sigma in (7.,11.,11.):
        p=gaussian_filter1d(p,sigma*5000/length(p),axis=0,mode='wrap')
        p=spaced(p,5000)
    k=np.linalg.norm(p-[310,184],axis=1).argmin()
    p=np.roll(p,3750-k,axis=0)
    xy=(p-[270,125])*2.89
    t=np.arange(len(p))/len(p)
    z=23.+9.8*np.cos(t*2*np.pi-.72)+2.9*np.cos(t*8*np.pi-2.4)-1.6*np.cos(t*12*np.pi-.72)
    path=np.column_stack((xy,z))
    p=spaced(path,round(length(path)/2.))
    return np.column_stack((p,np.full(len(p),WIDTH)))
def metrics(p):
    u=norm(np.roll(p[:,:2],-1,axis=0)-np.roll(p[:,:2],1,axis=0))
    dist=length(p)/len(p)
    curvature=np.linalg.norm(np.roll(u,-1,axis=0)-np.roll(u,1,axis=0),axis=1)/(2*dist)
    print('Metres:',round(length(p),3),'min radius',round(1/max(curvature),2),'at',curvature.argmax()/len(p))
    print('Worst stations',[(round(i/len(p),3),round(1/curvature[i],1)) for i in range(0,len(p),10) if curvature[i]>.016])
    print('Grid',p[0],p[0,:2]/2.89+[270,125], 'Tadisa',p[round(.75*len(p)),:2]/2.89+[270,125])
    print('Max grade',max(abs(np.gradient(p[:,2])))/dist)


FOOTBRIDGE=.658
TADISA=.750
def export(p):
    from features import write_items
    np.savetxt(OUT/'Chorros.csv',p,delimiter=',',fmt='%.5f')
    d=length(p)
    np.savetxt(OUT/'Chorros_ceiling.csv',[[FOOTBRIDGE-1.7/d,FOOTBRIDGE+1.7/d]],delimiter=',',fmt='%.7f')
    items=gates(p)
    # Avoid tempting drivers into the rockfall when the right lane closes.
    items=[(kind,t,-abs(lane) if .739<t<.799 else lane) for kind,t,lane in items]
    assert len(set(items))==len(items)
    write_items(OUT/'Chorros_items.csv',p,items)
    print('Pickups', {kind:sum(r[0]==kind for r in items) for kind in ['box','coin','pad']})


# Selections are landscape-only quads in the original 1538x628 frames.
# Exclude cars, plates, passers-by, cursor, browser UI and navigation arrows.
SAMPLES=[
 (10.9,((800,18),(1500,4),(1490,287),(774,240)),(133,141,144),512),
 (21.7,((950,206),(1531,28),(1530,541),(948,400)),(141,137,128),512),
 (64.6,((1030,285),(1530,151),(1531,439),(1029,432)),(170,144,112),512),
 (96.8,((857,49),(1250,6),(1211,308),(849,336)),(80,122,73),256),
 (96.8,((1121,155),(1530,81),(1532,545),(1114,560)),(131,133,103),512),
 (64.6,((1079,148),(1365,31),(1360,136),(1059,260)),(148,142,126),256)]
def video_surfaces(path):
    cap=cv2.VideoCapture(str(path))
    if not cap.isOpened():raise FileNotFoundError(path)
    if (cap.get(3),cap.get(4))!=(1538,628):raise ValueError('Expected 1538x628 source')
    out=[]
    for t,pts,target,size in SAMPLES:
        cap.set(cv2.CAP_PROP_POS_MSEC,1000*t)
        ok,img=cap.read()
        if not ok:raise ValueError(t)
        transform=cv2.getPerspectiveTransform(np.float32(pts),np.float32([(0,0),(size,0),(size,size),(0,size)]))
        tile=cv2.warpPerspective(img,transform,(size,size),flags=cv2.INTER_CUBIC)[:,:,::-1].astype(float)
        # Retain medium and fine detail, removing uneven sunlight on the source.
        blur=cv2.GaussianBlur(tile,(0,0),size/13.)
        tile=(tile-blur)*1.48+target
        tile+=(tile-cv2.GaussianBlur(tile,(0,0),2.))*.58
        for axis in [0,1]:
            tile=np.swapaxes(tile,axis,0)
            blend=size//7
            diff=tile[-1]-tile[0]
            for j in range(blend):
                w=.5*(1.-j/blend)**2
                tile[j]+=diff*w
                tile[-1-j]-=diff*w
            tile=np.swapaxes(tile,axis,0)
        out.append(Image.fromarray(np.clip(tile,0,255).astype('uint8')))
    cap.release()
    return out

def panel(text,detail,bg,fg,side=512):
    img=Image.new('RGB',(side,side//4),bg)
    draw=ImageDraw.Draw(img)
    draw.rounded_rectangle((4,4,side-5,side//4-5),radius=13,width=3,outline=fg)
    face='arialbd.ttf'
    for row,y,h in [(text,.388,.565),(detail,.768,.215)]:
        font=ImageFont.truetype(face,int(h*side/4))
        if font.getlength(row)>.906*side:
            font=ImageFont.truetype(face,int(font.size*.906*side/font.getlength(row)))
        draw.text((side*.5,side*y*.25),row,font=font,anchor='mm',fill=fg)
    return img

def png(img):
    b=io.BytesIO()
    img.save(b,format='PNG',compress_level=9)
    return b.getvalue()
def woodland_materials(folder):
    # Stable slots 10..14. Unreal creates mipmaps for power-of-two textures.
    # Slot 11 doubles as a distant ridge silhouette in the canyon.
    sources=[('arbol.png',512,256),('arboles2.png',1024,512),
             ('arboles3.webp',512,512),('arbooles.webp',512,512),
             ('a-lush-cluster-*.webp',512,256)]
    for name,w,h in sources:
        path,=tuple(folder.glob(name))
        with Image.open(path) as src:
            im=src.convert('RGBA')
        bbox=im.getchannel('A').point(lambda a:255 if a>40 else 0).getbbox()
        if not bbox:raise ValueError(path)
        img=np.array(im.crop(bbox).resize((w-16,h-16),Image.Resampling.LANCZOS))
        # Fade the sides of the distant tree lines into one another and hide
        # white matte in semitransparent fringes when mips blend at distance.
        alpha=img[:,:,3].astype(float)/255.
        x=np.linspace(0.,1.,img.shape[1])
        alpha*=np.clip(np.minimum(x,1.-x)*12.,0.,1.)
        alpha[:2]=alpha[-2:]=0.
        rgb=img[:,:,:3].astype(float)
        y=rgb@np.array([.23,.68,.09])
        rgb=.70*rgb+.30*y[:,:,None]
        rgb=np.maximum(0.,rgb-[6.,8.,2.])*[.88,.95,1.06]
        # Bleed nearby opaque colour outwards, without expanding the mask.
        keep=(alpha>.67).astype(float)
        blur=lambda a:cv2.GaussianBlur(a,(11,11),2.)
        donor=blur(rgb*keep[:,:,None])/np.maximum(1.e-6,blur(keep)[:,:,None])
        img[:,:,:3]=np.clip(np.where((alpha>.67)[:,:,None],rgb,donor),0,255)
        img[:,:,3]=np.clip(alpha*270.,0,255)
        tile=np.pad(img,((8,8),(8,8),(0,0)),mode='edge')
        yield png(Image.fromarray(tile))

def materials(video,trees):
    packed=[]
    if not video or not trees:
        # Packed PNGs are the canonical texture sources in a clean checkout.
        with MODEL.open('rb') as f:
            magic,n=struct.unpack('<II',f.read(8))
            assert magic==0x314d4b50 and n in (10,15)
            packed=[f.read(struct.unpack('<I',f.read(4))[0]) for _ in range(n)]
    if video:
        pics=video_surfaces(video)
        pics.extend([
            panel('TADISA','TALLERES DIVERSIFICADOS',(15,46,77),(246,223,149),1024),
            panel('LOS CHORROS','CARRETERA PANAMERICANA   •   CA-1',(12,74,69),(239,255,220),1024),
            panel('PRECAUCIÓN','ZONA DE DERRUMBES',(244,167,29),(32,24,25)),
            panel('LAS LAJAS','PEDRERA   /   200 m',(53,71,107),(255,233,178))])
        packed=[png(tile) for tile in pics]+packed[10:]
    if trees:
        packed=packed[:10]+list(woodland_materials(trees))
    if len(packed)!=15:raise ValueError('Missing tree textures. Supply --trees FOLDER')
    return packed

class Scene:
    def __init__(self,p):
        self.sections={}
        self.random=np.random.default_rng(75631)
        self.p=np.vstack([p,p[0]])
        self.d=np.r_[0.,np.linalg.norm(np.diff(self.p[:,:3],axis=0),axis=1).cumsum()]
        self.total=self.d[-1]
    def pos(self,s):
        return np.stack([np.interp(s%self.total,self.d,col) for col in self.p.T[:3]],axis=-1)+.12*UP
    def sample(self,s):
        p=self.pos(s)
        delta=self.pos(s+2.8)-self.pos(s-2.8)
        delta[...,2]=0.
        f=norm(delta)
        return p,f,np.cross(UP,f)
    def quad(self,pts,tex=-1,rgb=(255,255,255),uv=None,glow=False,n=None,masked=False):
        q=np.asarray(pts,dtype=float)
        if uv is None:uv=((0,1),(1,1),(1,0),(0,0))
        if n is None:n=norm(np.cross(q[1]-q[0],q[3]-q[0]))
        main=self.sections.setdefault((tex,1 if masked else 2 if glow else 0),[])
        main.append(np.column_stack([q,np.broadcast_to(n,(4,3)),uv,np.broadcast_to(rgb,(4,3))]))
    def block(self,c,a,b,h,rgb,glow=False):
        floor=np.array([c-a-b,c+a-b,c+a+b,c-a+b])
        top=floor+UP*h
        for i in range(4):
            self.quad([floor[i-1],floor[i],top[i],top[i-1]],rgb=rgb,glow=glow)
        self.quad(top,rgb=rgb,glow=glow,n=UP)
        self.quad(floor[::-1],rgb=rgb,glow=glow,n=-UP)
    def strip(self,u,v,tex=-1,rgb=(255,255,255),unit=3.,glow=False,n=None):
        count=len(u)
        for i in range(count):
            j=(i+1)%count
            l,r=i/unit,(i+1)/unit
            self.quad((u[i],u[j],v[j],v[i]),tex,rgb,[(l,1),(r,1),(r,0),(l,0)],glow,n)
    def save(self,images):
        totals=[]
        with io.BytesIO() as b:
            b.write(struct.pack('<II',0x314D4B50,len(images)))
            for img in images:
                b.write(struct.pack('<I',len(img)))
                b.write(img)
            # Keep nearby scenery in the same material batch. The engine
            # can then cull individual pieces behind the mountain.
            chunks=[]
            for key,quads in self.sections.items():
                if len(quads)<1050:
                    chunks.append((key,quads))
                    continue
                xy=np.asarray(quads)[:,:,:2].mean(axis=1)
                # Masked silhouettes are small and repeated. Wider bins
                # reduce draw calls without splitting every stand into cards.
                cells=np.floor((xy+105.)/(425. if key[1]==1 else 225.)).astype(int)
                _,ids=np.unique(cells,axis=0,return_inverse=True)
                for k in np.unique(ids):
                    chunks.append((key,[quads[i] for i in np.flatnonzero(ids.ravel()==k)]))
            b.write(struct.pack('<I',len(chunks)))
            for (tid,flags),quads in chunks:
                verts=np.concatenate(quads).astype('<f4')
                uv=verts[:,6:8]
                uv[:]=uv-np.floor(uv.reshape(-1,4,2).mean(axis=1)/32.).repeat(4,axis=0)*32.
                tri=(np.arange(len(verts)//4)[:,None]*4+np.array([0,1,3,1,2,3])).reshape(-1,3)
                verts,ids=np.unique(verts,axis=0,return_inverse=True)
                tri=ids.reshape(-1)[tri]
                a,c,d=verts[tri,:3].transpose(1,0,2)
                area=np.cross(c-a,d-a)
                flip=(area*verts[tri,3:6].sum(axis=1)).sum(axis=1)>0.
                tri[flip]=tri[flip,::-1]
                assert np.isfinite(verts).all()
                assert (np.linalg.norm(area,axis=1)>.0000001).all(),tid
                assert np.allclose(np.linalg.norm(verts[:,3:6],axis=1),1.,atol=.001),tid
                data=np.empty(len(verts),dtype=[('p','<f4',8),('rgb','u1',4)])
                data['p']=verts[:,:8]
                data['rgb'][:,:3]=np.clip(verts[:,8:11],0,255)
                data['rgb'][:,3]=255
                b.write(struct.pack('<iIII',tid,flags,len(data),tri.size))
                b.write(data.tobytes())
                b.write(tri.astype('<u4').tobytes())
                totals.append((len(data),len(tri)))
            MODEL.write_bytes(b.getvalue())
        print('Chorros.pkm',np.sum(totals,axis=0),'vertices and triangles,',len(images),'albedos,',len(totals),'sections')


def cliffs(m):
    # Constant-width apron, a shotcrete retaining face, then a band of weathered
    # rock and green crags. The slope changes character through each district.
    n=math.ceil(m.total/4.2)
    t=np.arange(n)/n
    p,f,r=m.sample(t*m.total)
    rng=m.random
    def noise(period):
        raw=gaussian_filter1d(rng.normal(size=n),period*.25,mode='wrap')
        return np.clip(raw/raw.std(),-2,2)
    def blend(lo,hi):
        x=np.minimum(np.clip((t-lo)*125,0,1),np.clip((hi-t)*125,0,1))
        return x*x*(3-2*x)
    def offset(w,h):
        return p+r*np.asarray(w)[...,None]+UP*np.asarray(h)[...,None]
    cut=blend(.080,.155)+blend(.566,.691)+blend(.841,.917)
    earth=blend(.17,.29)+blend(.42,.47)+blend(.697,.821)
    veget=(1-cut-earth)
    # A slightly lowered toe overlaps the procedural road edge without Z-fighting.
    a=offset(6.79,-.055)
    b=offset(7.30,-.033)
    c=offset(7.30,.19)
    ledge=offset(7.56+.49*veget+.08*noise(3),1.47+cut*2.5+earth*.78+veget*.35+.38*noise(8)*(1.-cut))
    hill=offset(8.83+.52*noise(4)+1.75*earth+1.55*veget,6.9+1.85*earth+1.2*noise(10))
    peak=offset(14.1+1.18*noise(8),11.45+3.9*earth+1.9*noise(14))
    canopy=offset(23.0+2.75*noise(9),17.6+3.6*noise(20)+4.5*earth)
    end=offset(34.+2.4*noise(14),23.0+5.5*noise(24))
    m.strip(a,b,rgb=(105,110,115),n=UP)
    m.strip(b,c,rgb=(158,155,143))
    for i in range(n):
        j=(i+1)%n
        u=t[i]
        cement=(.083<u<.145 or .581<u<.606 or .843<u<.906)
        stone=(.355<u<.418 or .606<u<.687 or .93<u<.986)
        raw=(.171<u<.286 or .421<u<.468 or .704<u<.807)
        surfaces=[0 if cement else 1 if stone else 2 if raw else 4,
                  0 if cement else 2 if raw else 5 if stone else 4,
                  5 if raw else 4 if stone else 3,3,3]
        layers=[c,ledge,hill,peak,canopy,end]
        for k,tex in enumerate(surfaces):
            bottom,top=layers[k:k+2]
            repeat=2.8 if tex in (2,3,5) else 2.
            left,right=i/repeat,(i+1)/repeat
            rgb=[204,244,232,194,150][k]
            v0,v1=((1,.48) if k==0 else (.48,0)) if k<=1 and surfaces[0]==surfaces[1] else (1,0)
            m.quad([bottom[i],bottom[j],top[j],top[i]],tex,(rgb*.97,rgb,rgb),
                   [(left,v0),(right,v0),(right,v1),(left,v1)])
    # Lower safety curb at the forest edge, W-profile guard and raised reflectors.
    l0=offset(-6.79,-.055)
    l1=offset(-7.54,-.02)
    m.strip(l1,l0,rgb=(126,134,143),n=UP)
    m.strip(offset(-7.15,.17),offset(-7.15,-.02),rgb=(147,154,157))
    rail=[(-7.33,.32),(-7.15,.44),(-7.25,.56),(-7.15,.68),(-7.33,.76)]
    for j in range(4):
        m.strip(offset(*rail[j+1]),offset(*rail[j]),rgb=[(86,93,109),(185,190,201),(132,146,158),(205,214,215)][j])
    for i in range(0,n,2):
        pt=p[i]-r[i]*7.37
        m.block(pt-.08*UP,f[i]*.07,r[i]*.067,.93,(92,101,107))
        m.quad([pt+v*f[i]+UP*h+r[i]*.074 for v,h in [(-.068,.75),(.068,.75),(.068,.846),(-.068,.846)]],
               rgb=(255,159,36),glow=True)
    # Near valley slope, second tree line, and a deep fogged mountain silhouette.
    valley=offset(-11.5,-.72+.21*noise(6))
    bank=offset(-21.,-3.1+1.2*noise(12))
    foot=offset(-36.,-9.3+1.85*noise(16))
    deep=offset(-39.,-74.)
    m.strip(valley,l1,4,(141,155,165))
    m.strip(bank,valley,3,(201,218,208))
    m.strip(foot,bank,3,(165,188,177))
    m.strip(deep,foot,4,(97,115,134))
    woodland(m,p,f,r,valley,bank,foot,peak,canopy)
    for j in range(2):
        a=np.arange(145)/144*math.tau
        d=np.column_stack([np.cos(a),np.sin(a),np.zeros_like(a)])
        radius=920.+j*385.+np.sin(a*8.+j)*47.
        z=118+55*j+41*np.sin(a*8.-.7*j)+19*np.sin(a*17.+j*2.6)+rng.uniform(-12,12,len(a))
        z[-1]=z[0]
        for k in range(144):
            ring=d*radius[:,None]
            q0=ring[k]-UP*74.
            q1=ring[k+1]-UP*74.
            m.quad((q0,q1,ring[k+1]+UP*z[k+1],ring[k]+UP*z[k]),3,
                   (91,118,146) if j==0 else (137,163,199))
    # A deep foundation blocks the sky below the outside of the mountain.
    m.quad(np.array([[-1600,-1600,-43],[1600,-1600,-43],[1600,1600,-43],[-1600,1600,-43]]),
           3,(33,59,81),[(0,0),(65,0),(65,65),(0,65)])

def woodland(m,p,f,r,valley,bank,foot,peak,canopy):
    # Each cluster bends around the bank on a fixed arc. A second set is
    # angled across the first for parallax from both driving directions.
    from scipy.spatial import cKDTree
    road=cKDTree(m.p[:,:2])
    rng=np.random.default_rng(13207)
    def cluster(i,root,side,w,h,texture,angle,tint):
        axis=f[i]*np.cos(angle)+r[i]*np.sin(angle)
        inward=-side*r[i]
        u=np.linspace(0.,1.,5)
        base=root+w*(u[:,None]-.5)*axis
        base+=inward*(w*-.094*(2.*u[:,None]-1.)**2)
        # Check each curved segment against the complete path, including
        # nearby switchbacks. The camera, gantries and lamps stay clear.
        if road.query(base[:,:2])[0].min()<9.75:return
        top=base+UP*h
        normal=norm(inward+.38*UP)
        col=np.clip(np.array(tint)*rng.uniform(.82,1.1),0.,255.)
        if rng.random()<.5:u=u[::-1]
        for j in range(4):
            uv=((u[j],1.),(u[j+1],1.),(u[j+1],0.),(u[j],0.))
            m.quad([base[j],base[j+1],top[j+1],top[j]],texture,col,uv,n=normal,masked=True)
    count=len(p)
    for i in range(0,count,2):
        # A low verge and taller staggered stands leave occasional views
        # into the valley. The bases disappear into the sloped ground.
        if rng.random()<.72:
            cluster(i,valley[i]-r[i]*1.44-UP*1.04,-1,rng.uniform(7.5,13.),rng.uniform(2.2,5.7),
                    rng.choice([10,14]),rng.uniform(-.27,.27),(179,190,198))
        cluster(i,bank[i]-UP*2.05-r[i]*rng.uniform(-1.8,1.8),-1,
                rng.uniform(12.,20.),rng.uniform(8.,16.),rng.choice([11,12,13]),
                rng.uniform(-.68,.68),(207,221,239))
        if i%4==0:
            cluster(i,bank[i]-UP*2.5+r[i]*1.15,-1,rng.uniform(7.,13.),rng.uniform(7.,14.),
                    rng.choice([10,13,14]),rng.choice([-1.,1.])*rng.uniform(.92,1.45),(184,211,226))
    for i in range(0,count,4):
        cluster(i,foot[i]-UP*3.12,-1,rng.uniform(26.,39.),rng.uniform(18.,29.),
                rng.choice([11,12,13]),rng.uniform(-.6,.6),(168,201,239))
    for i in range(0,count,3):
        cluster(i,peak[i]-UP*2.1,1,rng.uniform(14.,21.),rng.uniform(5.,10.),
                rng.choice([10,13,14]),rng.uniform(-.37,.37),(151,177,192))
        cluster(i,canopy[i]-UP*3.3,1,rng.uniform(17.,30.),rng.uniform(8.,18.),
                rng.choice([11,12,13]),rng.uniform(-.6,.6),(156,188,223))


def gantry(m,station,texture,w,h,dz,post):
    base,f,right=m.sample(station)
    # In UE +Y is screen-right for the approaching pilot.
    def at(front,across,z):
        return base+front*f+right*across+UP*z
    metal=(112,130,137)
    if post:
        for side in [-1,1]:
            m.block(at(0,side*7.56,-.20),f*.12,right*.13,dz+h+.32,metal)
        m.block(at(0,0,dz-.10),f*.17,right*7.66,.19,metal)
        for side in [-1,1]:
            m.block(at(-.10,side*7.56,.48),f*.19,right*.20,.86,(196,141,50))
    m.block(at(0,0,dz),f*.18,right*(w/2+.06),h,(55,63,77))
    m.quad([at(-.236,-w/2,dz),at(-.236,w/2,dz),at(-.236,w/2,dz+h),at(-.236,-w/2,dz+h)],
           texture,(202,215,235),glow=True)
    for q in (-.34,0,.34):
        m.block(at(-.365,q*w,dz+h+.04),f*.26,right*.13,.10,(125,137,135))
        m.block(at(-.5,q*w,dz+h),f*.13,right*.23,.07,(188,216,255),True)
def bridge(m):
    s=m.total*FOOTBRIDGE
    center,f,r=m.sample(s)
    steel=(90,124,137)
    for side in (-1,1):
        m.block(center+r*(7.71*side)-UP*.85,f*1.51,r*.33,7.,(151,156,148))
        for leg in (1,-1):
            m.block(center+r*(7.71*side)+f*leg*1.56-UP*.85,f*.15,r*.34,7.,steel)
    m.block(center+UP*5.65,f*1.70,r*9.32,.44,(160,167,168))
    m.block(center+UP*5.51,f*1.34,r*9.,.16,steel)
    for i in (-1,1):
        edge=center+UP*6.09+f*i*1.54
        for h in (.37,.87,1.28):
            m.block(edge+UP*h,f*.05,r*9.28,.065,steel)
        for q in range(-9,10):
            m.block(edge+r*q,f*.055,r*.046,1.33,steel)
    for side in (-1,1):
        m.block(center+UP*5.46+side*r*3.6,f*.12,r*1.42,.09,(221,171,98),True)
    gantry(m,s-2.05,7,8.4,2.1,5.74,False)
    # Warning diamonds and painted maintenance gate in the work zone.
    gantry(m,TADISA*m.total,6,7.2,1.80,5.18,True)
    gantry(m,.71*m.total,8,6.2,1.55,5.05,True)
    gantry(m,.934*m.total,9,5.9,1.475,5.06,True)
    for i in range(12):
        center,f,r=m.sample(m.total*(.741+i*.00079))
        a=center+r*7.21+UP*.22
        m.quad([a-f*1.16,a+f*1.16,a+f*1.16+UP*.64,a-f*1.16+UP*.64],rgb=(75,71,63))
        for j in (-1,0,1):
            t=a-r*.02+f*j*.72
            m.quad([t-f*.38,t+f*.01,t+f*.38+UP*.61,t-f*.01+UP*.61],rgb=(232,136,39),glow=True)
    for i in range(6):
        pos,f,r=m.sample(m.total*(.742+.0015*i))
        m.block(pos+r*7.33+UP*.66,f*.09,r*.14,.62,(81,89,98))
        m.block(pos+r*7.33+UP*1.28,f*.104,r*.124,.185,(235,86,23),True)

def details(m):
    # Distribution lines above the outside rail, with visible cable sag.
    base=[]
    for i in range(84):
        s=i*m.total/84.
        p,f,r=m.sample(s)
        c=p-10.4*r
        m.block(c-1.40*UP,f*.104,r*.11,10.1,(119,121,127))
        m.block(c+8.05*UP,f*.10,r*1.38,.135,(86,94,101))
        row=[]
        for off in (-1.2,.98):
            q=c+off*r
            row.append(q+UP*8.43)
            m.block(q+UP*8.12,f*.067,r*.066,.32,(125,151,137))
        base.append(row)
    for i in range(len(base)):
        for a,b in zip(base[i-1],base[i]):
            mid=(a+b)/2-UP*.62
            for x,y in [(a,mid),(mid,b)]:
                m.quad([x,y,y+UP*.045,x+UP*.045],rgb=(40,43,55))
    # Reflective direction chevrons are grouped on the outer side only.
    for k in range(0,int(m.total),15):
        p,f,r=m.sample(k)
        _,ahead,_=m.sample(k+18.)
        _,behind,_=m.sample(k-8.)
        bend=np.dot(ahead-behind,r)
        if abs(bend)<.22 or k<45:continue
        side=-1 if bend>0 else 1
        horizontal=norm(.95*r-.30*f if side<0 else .44*r+.9*f)
        facing=np.cross(UP,horizontal)
        c=p+side*r*(7.76 if side<0 else 7.36)+UP*1.56
        m.block(c-UP*1.56,f*.041,r*.043,1.35,(126,130,134))
        m.quad([c+horizontal*x+UP*z for x,z in [(-.60,-.62),(.60,-.62),(.60,.62),(-.60,.62)]],
               rgb=(44,42,29))
        normal=-side*horizontal
        for half in (-1,1):
            a=c+.037*facing+normal*.39
            b=c+.037*facing-normal*.11+UP*.46*half
            m.quad([a,b,b-normal*.31,a-normal*.31],rgb=(245,161,33),glow=True)

def generate(video=None,trees=None,scenery_only=False):
    p=route()
    metrics(p)
    if scenery_only:
        assert np.allclose(p,np.loadtxt(OUT/'Chorros.csv',delimiter=','),rtol=0.,atol=5.1e-6)
    else:
        export(p)
    m=Scene(p)
    cliffs(m)
    bridge(m)
    details(m)
    m.save(materials(video,trees))
def probe():
    import probes
    image=probes.cast(NAME)
    assert np.isfinite(image).all()
    assert cv2.imwrite(str(probes.DEST/'Chorros.hdr'),image)
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--video',type=Path)
    parser.add_argument('--trees',type=Path)
    parser.add_argument('--scenery-only',action='store_true')
    parser.add_argument('--no-probe',action='store_true')
    args=parser.parse_args()
    generate(args.video,args.trees,args.scenery_only)
    if not args.no_probe:probe()
