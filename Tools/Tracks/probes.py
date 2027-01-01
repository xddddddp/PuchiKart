"""Horneado local de panoramas Radiance para importación como TextureCube.

La intersección se calcula en coordenadas lineales a partir de la malla PKM.
Cada píxel representa una dirección de longitud/latitud. El origen es fijo,
en el eje del kart, a 1,4 m de altura y 9 m después de la meta.
"""
import cv2
import numpy as np
from mesh import FILES, OUT, GAME
from pkm import loadpkm
from sample import normal,distances

SKIES=dict(London='Night',Kalimari='Night',Turnpike='Night',Banshee='Night',Meteoro='Space',Castle='Stars',Chavoltepec='Night',Canyon='Stars',Misty='Night',Rocky='Night',Galaxy='Space')
SKIES['Chorros']='Night'
DEST=GAME/'MediaSource/Probes'
W,H=512,256
BLOCK=8
MOON=np.array([.46,.34,.26],np.float32)
LAMP=np.array([[.36,.68,1.],[1.,.71,.24]],np.float32)

def gather(name):
    p=np.loadtxt(OUT/(name+'.csv'),delimiter=',')
    s=np.r_[0,np.cumsum(distances(p[:,:3]))]
    def at(a,data):
        return np.array([np.interp(a,s,np.r_[v,v[0]]) for v in data.T])
    origin=at(9,p[:,:3])+[0,0,1.4]
    roadnormal=normal(p)
    vertices=[]; tex=[]; uvs=[]; colors=[]; options=[]; images=[]; lamp=[]
    def add(tr,uv,c,tid,flags):
        # Sólo los objetos próximos necesitan detalle a esta resolución.
        tr=np.asarray(tr-origin,dtype=np.float32)
        mask=np.ones(len(tr),bool) if flags&4 else (np.linalg.norm(tr,axis=2).min(1)<300)
        if not mask.any():return
        vertices.append(tr[mask]);uvs.append(uv[mask]);colors.append(c[mask])
        tex.append(np.full(mask.sum(),tid));options.append(np.full(mask.sum(),flags))
    for source in [name,SKIES[name]]:
        sky=source!=name
        textures,parts=loadpkm(source)
        for tid,flags,t,uv,c in parts:
            if sky:t=t*4800+origin
            add(t,uv,c,tid+len(images) if tid>=0 else -1,flags|(4 if sky else 0))
        images.extend(textures)
    # Banda asfaltada a la misma altura que el suelo del juego.
    r=np.column_stack((roadnormal,np.zeros(len(p))))*p[:,3:4]
    center=p[:,:3]+[0,0,.12]
    def strip(a,b,rgb):
        A=center+a*r;B=center+b*r
        C=np.roll(B,-1,axis=0);D=np.roll(A,-1,axis=0)
        tr=np.concatenate([np.stack((A,B,C),1),np.stack((C,D,A),1)])
        add(tr,np.zeros((len(tr),3,2)),np.broadcast_to(np.array([*rgb,255],dtype=np.uint8),(len(tr),3,4)),-1,0)
    strip(-.968,.968,[76,64,49]);strip(-1,-.968,[161,171,180]);strip(.968,1,[161,171,180])
    _,parts=loadpkm('Farola')
    ceilings=np.loadtxt(OUT/(name+'_ceiling.csv'),delimiter=',',ndmin=2)
    hues=LAMP if name!='Banshee' else np.array([[.58,1.,.47],[.71,1.,.38]],np.float32)
    if name=='Chorros':
        # Use the physical left-bank sockets. The hill has no lamps.
        hues=np.array([[.155,.44,1.],[1.,.50,.285]],np.float32)
    if name=='London':
        # Position exactly the poles that survived the runtime geometry checks.
        import csv
        with (GAME/'Tools/Tracks/LampBake.csv').open() as f:
            london=np.array([[float(a) for a in row[1:]] for row in csv.reader(f) if row[0]==name])
    for idx,m in enumerate([] if name=="Meteoro" else np.arange(0,s[-1]-12,66 if name=='Banshee' else 33)):
        if any(a<=m/s[-1]<=b for a,b in ceilings):continue
        side=-1 if idx%2 else 1
        if name=='Kalimari' and min(abs(m-377.21695),abs(m-631.62814))<19.:continue
        if name=='Chorros' and side>0:continue
        row=at(m,p);to=at(m,roadnormal)*side
        pos=row[:3]+np.r_[to*(row[3]+.03),.64]
        if name=='Chorros':pos=row[:3]+np.r_[to*(row[3]+1.65),.155]
        if name=='London':
            delta=london[:,1:3]-row[:2]
            nearest=np.linalg.norm(delta,axis=1).argmin()
            if np.linalg.norm(delta[nearest])>17. or london[nearest,0]!=side: continue
            pos=london[nearest,1:]+np.r_[to*1.10,-3.10]
        if np.linalg.norm(pos-origin)>242:continue
        light=pos+np.r_[-to*1.10,3.16]
        if name in ('Chorros','London'):light=pos+np.r_[-to*1.10,3.10]
        lamp.append((light-origin,hues[idx%2]))
        rot=np.array([[-to[0],-to[1],0],[to[1],-to[0],0],[0,0,1]])
        for tid,flags,t,uv,c in parts:
            if flags&2:
                c=np.broadcast_to(np.r_[hues[idx%2]**(1/2.2)*255,255].astype(np.uint8),c.shape)
            add(t@rot+pos,uv,c,-1,flags|(8 if flags&2 else 0))
    return tuple(np.concatenate(x) for x in (vertices,tex,uvs,colors,options))+(images,lamp)

def directions():
    v,u=np.mgrid[0:H,0:W]
    theta=((u+.5)/W-.5)*2*np.pi
    phi=(.5-(v+.5)/H)*np.pi
    return np.stack([np.cos(phi)*np.cos(theta),np.cos(phi)*np.sin(theta),np.sin(phi)],axis=-1).astype('f')

def texture_sample(texid,uv,images):
    rgba=np.ones((len(uv),4),dtype=np.float32)
    for i in np.unique(texid):
        if i<0:continue
        src=images[i]
        use=texid==i
        coords=(uv[use]%1)*np.array([src.shape[1],src.shape[0]])-.5
        xy=coords.astype('f').reshape(-1,1,2)
        # remap limita cada dimensión a 32766.
        for start in range(0,len(xy),32000):
            c=cv2.remap(src,xy[start:start+32000],None,cv2.INTER_LINEAR,borderMode=cv2.BORDER_WRAP)
            rgba[np.flatnonzero(use)[start:start+len(c)]]=c.reshape(-1,4)/255
    return rgba

def cast(name):
    tri,tex,uv,c,flags,images,lamps=gather(name)
    rays=directions()
    center=tri.mean(1)
    distance=np.maximum(1.e-5,np.linalg.norm(center,axis=1))
    radius=np.linalg.norm(tri-center[:,None,:],axis=2).max(1)
    cones=np.cos(np.minimum(np.pi,np.arcsin(np.minimum(1.,radius/distance))+BLOCK*np.pi/H*.72))
    cones[radius>=distance]=-1.
    unit=center/distance[:,None]
    # Si V tiene como columnas los tres vértices de un triángulo respecto al
    # observador, inv(V) @ dirección proporciona las baricéntricas / distancia.
    valid=abs(np.linalg.det(tri))>1.e-7
    inv=np.zeros_like(tri)
    inv[valid]=np.linalg.inv(tri[valid])
    blocks=np.arange(H*W).reshape(H//BLOCK,BLOCK,W//BLOCK,BLOCK).transpose(0,2,1,3).reshape(-1,BLOCK**2)
    sample=rays.reshape(-1,3)[blocks]
    mid=sample.mean(1);mid/=np.linalg.norm(mid,axis=1)[:,None]
    hits=[]
    for start in range(0,len(mid),64):
        dot=np.einsum('ik,jk->ij',mid[start:start+64],unit,optimize=False)
        ib,j=np.where((dot>=cones)&valid)
        ib+=start
        for idx in range(0,len(j),10000):
            h=j[idx:idx+10000];k=ib[idx:idx+10000]
            v=sample[k]@inv[h]
            i,pixel=np.where((v>=-1.e-10).all(2))
            if not len(i):continue
            weights=v[i,pixel]
            depth=1/np.maximum(1.e-9,weights.sum(1))
            hits.append((blocks[k[i],pixel],h[i],depth,weights*depth[:,None]))
    pixel,j,z,w=[np.concatenate(l) for l in zip(*hits)]
    uvhit=np.einsum('ij,ijk->ik',w,uv[j])
    tint=np.einsum('ij,ijk->ik',w,c[j])/255.
    rgba=texture_sample(tex[j],uvhit,images)*tint
    valid=((flags[j]&1)==0)|(rgba[:,3]>.35)
    depth=np.full(W*H,np.inf)
    np.minimum.at(depth,pixel[valid],z[valid])
    pick=valid&(z<=depth[pixel])
    pix=pixel[pick]
    tag=flags[j[pick]]
    d=depth[pix,None]
    at=rays.reshape(-1,3)[pix]*d
    normals=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
    normals/=np.maximum(1e-9,np.linalg.norm(normals,axis=1))[:,None]
    N=normals[j[pick]]
    N=np.where((N*at).sum(1,keepdims=True)>0,-N,N)
    albedo=rgba[pick,:3]**2.2
    moon=np.clip((N*np.array([-.25,.4,.87])).sum(1,keepdims=True),0,1)
    light=MOON*(.13+moon*.35)
    local=np.zeros_like(light)
    for position,color in lamps:
        delta=position-at
        dist2=np.sum(delta**2,axis=1)
        use=dist2<15.5**2
        intensity=np.maximum(0,(delta[use]*N[use]).sum(1)/np.sqrt(dist2[use]+.1))
        val=55*intensity*(1-dist2[use]/15.5**2)**2/(dist2[use]+1)
        local[use]+=color*val[:,None]
    rgb=albedo*(light+local)
    rgb+=np.where(((tag&2)!=0)[:,None],albedo*1.35,0)
    fog=1-np.exp(-d/165)
    rgb=rgb*(1-fog)+fog*np.array([.032,.014,.008])
    sky=(tag&4)!=0
    rgb[sky]=albedo[sky]*.20
    emit=(tag&8)!=0
    rgb[emit]=albedo[emit]*6.
    canvas=np.broadcast_to([.03,.015,.008],(W*H,3)).astype(np.float32).copy()
    canvas[pix]=rgb
    canvas=canvas.reshape(H,W,3)
    # Halo corto de los emisores visibles, con continuidad de longitud.
    bloom=np.maximum(0,canvas-.7)
    for radius,gain in [(1.15,.34),(3.8,.5)]:
        pad=np.pad(bloom,((0,0),(15,15),(0,0)),mode='wrap')
        canvas+=gain*cv2.GaussianBlur(pad,(0,0),radius)[:,15:-15]
    return canvas

if __name__=='__main__':
    import sys
    DEST.mkdir(exist_ok=True,parents=True)
    for name in sys.argv[1:] or FILES:
        probe=cast(name)
        file=DEST/(name+'.hdr')
        assert np.isfinite(probe).all() and cv2.imwrite(str(file),probe)
        check=cv2.imread(str(file),cv2.IMREAD_UNCHANGED)
        assert check.shape==(H,W,3) and check.dtype==np.float32 and np.isfinite(check).all()
        print(name,'sRGB medio',np.round((np.clip(check,0,1)**(1/2.2)).mean((0,1))*255).tolist(),'pico lineal',check.max(),flush=True)
