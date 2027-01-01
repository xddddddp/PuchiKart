"""Comprobación tridimensional del corredor por intersección de triángulos y prismas."""
from sample import *
import json

def prisms(s,p,scale):
    """Devuelve pares (tramo, triángulo) y coordenadas en base local a cada tramo."""
    t=s.t*scale
    grid={}
    tile=24
    for i,(lo,hi) in enumerate(zip(np.floor(t[:,:,:2].min(1)/tile).astype(int),np.floor(t[:,:,:2].max(1)/tile).astype(int))):
        for x in range(lo[0],hi[0]+1):
            for y in range(lo[1],hi[1]+1):
                grid.setdefault(x+100000*y,[]).append(i)
    nxt=np.roll(p,-1,axis=0)
    d=nxt-p
    cen=(p+nxt)*.5
    ds=np.linalg.norm(d[:,:2],axis=1)
    f=d[:,:2]/ds[:,None]
    left=f[:,::-1]*[-1,1]
    query=cen[:,3:4]+1.5
    low=np.floor((cen[:,:2]-query)/tile).astype(int)
    high=np.floor((cen[:,:2]+query)/tile).astype(int)
    pairs=[]
    for i,(lo,hi) in enumerate(zip(low,high)):
        for x in range(lo[0],hi[0]+1):
            for y in range(lo[1],hi[1]+1):
                pairs.extend((i,j) for j in grid.get(x+100000*y,()))
    links=np.array(pairs,dtype=int)
    for start in range(0,len(links),65536):
        ii,jj=links[start:start+65536].T
        tr=t[jj]-cen[ii,None,:3]
        x=(tr[:,:,:2]*f[ii,None,:]).sum(2)
        y=(tr[:,:,:2]*left[ii,None,:]).sum(2)
        z=tr[:,:,2]-x*(d[ii,2]/ds[ii])[:,None]
        yield ii,jj,np.stack([x,y,z],axis=2),ds[ii]*.5,cen[ii,3]

def overlap(t,he,hw,z_low,z_high):
    """SAT exacto entre cada triángulo y su prisma de calzada."""
    half=np.stack((he,hw,np.full_like(he,(z_high-z_low)/2)),axis=1)
    tc=t.copy()
    tc[:,:,2]-=(z_high+z_low)/2
    prelim=(tc.min(1)<=half).all(1)&(tc.max(1)>=-half).all(1)
    if not prelim.any():return prelim
    q=tc[prelim]
    e=q-np.roll(q,1,axis=1)
    n=np.cross(e[:,0],e[:,1])
    axes=np.concatenate((n[:,None,:],np.cross(e[:,:,None,:],np.eye(3)[None,None,:,:]).reshape(len(q),9,3)),1)
    r=np.sum(abs(axes)*half[prelim,None,:],axis=2)
    pr=q@axes.transpose(0,2,1)
    prelim[prelim]=((pr.min(1)<=r)&(pr.max(1)>=-r)).all(1)
    return prelim

def clear(s,p,verbose=False):
    # Ignorar los materiales omitidos también en el empaquetado visual.
    excluded={'London':[*range(1,14,2),14,15,19],'Kalimari':[],'Turnpike':[],'Banshee':[],'Meteoro':[0,5,17],'Castle':[0,*range(41,53),57],'Chavoltepec':[0,8,11,27],
              'Canyon':[0,5,*range(8,14),16,17],'Misty':[],'Rocky':[],'Galaxy':[]}[s.name]
    keep=~np.isin(s.id,excluded)
    blockers=np.zeros(len(s.t),bool)
    low=np.zeros(len(p),bool)
    roof=[]
    for ii,jj,t,he,hw in prisms(s,p,SCALES[s.name]):
        # El piso visible se añade 12 cm sobre el spline. Descartar intersecciones
        # que crucen esa altura y dejar espacio al piloto y a la cámara.
        m=overlap(t,he+.18,hw+.1,.085,3.05)&keep[jj]
        blockers[jj[m]]=True
        low[ii[m]]=True
        c=overlap(t,he+.2,hw,3,7.4)&keep[jj]
        roof.append((ii[c],jj[c]))
    for ii,jj in roof:low[ii[~blockers[jj]]]=True
    # Los adornos pequeños se quitan enteros para no dejar barriles o señales
    # recortados. En edificios grandes se mantiene el resto del modelo.
    small={'Castle':[7,8,27,58], 'Chavoltepec':[9,10,26], 'Canyon':[1,2,14]}.get(s.name,[])
    parts=np.unique(s.p[blockers&np.isin(s.id,small)])
    blockers|=np.isin(s.p,parts)
    if verbose:
        for part in np.unique(s.p[blockers]):
            m=(s.p==part)&blockers
            print(part,s.prim[part][0],s.id[m][0],m.sum(),len(s.prim[part][2]),s.ctr[m].mean(0).round())
    print('Retirados',blockers.sum(),'de',len(s.t),'techo estrecho',round(100*low.mean(),1),'%')
    if s.name in ('Rocky','Misty','Turnpike','London'):
        # Cubrir sólo cuando hay superficies reales sobre al menos 3 de 5 rayos.
        # Las paredes y adornos lateralmente cercanos no cortan la lluvia.
        rays=np.repeat(p[:,None,:3],5,axis=1)
        rays[:,:,:2]+=normal(p)[:,None,:]*p[:,None,3:]*np.linspace(-.72,.72,5)[None,:,None]
        overhead=keep&~blockers
        if s.name=='London': overhead&=s.id!=22  # foliage cards do not stop rain
        surface=Surface(s.t[overhead]*SCALES[s.name])
        above=surface.query(rays,'upper',2.75).reshape(len(p),5)-p[:,2:3]
        low=np.sum(above<42,axis=1)>=3
        low=gauss(low.astype(float),.85)>.47
        print('Lluvia al aire libre',round(100*(1-low.mean()),2),'%')
    flag=np.zeros_like(low)
    for i in ([0] if s.name in ('Rocky','Misty','Turnpike','London') else range(-7,8)):flag|=np.roll(low,i)
    zones=np.flatnonzero(np.diff(np.r_[False,flag,False])).reshape(-1,2)/len(p)
    return np.flatnonzero(blockers).tolist(),zones
