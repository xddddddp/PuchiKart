"""Generación de la rasante y los límites del recorrido. Las distancias de salida están en metros."""
import numpy as np
from layout import controls,SCALES

def distances(x):
    return np.linalg.norm(np.roll(x,-1,axis=0)-x,axis=1)

def sample(x,step=2):
    d=np.r_[0,np.cumsum(distances(x[:,:3]))]
    pos=np.linspace(0,d[-1],round(d[-1]/step),endpoint=False)
    return np.column_stack([np.interp(pos,d,np.r_[col,col[0]]) for col in x.T])

def gauss(x,sigma):
    # Filtrado circular. Desplazamientos expresados en muestras.
    if sigma<=0:return x
    n=int(np.ceil(3*sigma))
    k=np.exp(-0.5*(np.arange(-n,n+1)/sigma)**2)
    return sum(np.roll(x,i,axis=0)*v for i,v in zip(range(-n,n+1),k/k.sum()))

def normal(x):
    t=np.roll(x,-1,axis=0)[:,:2]-np.roll(x,1,axis=0)[:,:2]
    t/=np.linalg.norm(t,axis=1)[:,None]
    return np.column_stack((-t[:,1],t[:,0]))

def curvature(p,step=1):
    v=normal(p)
    a,b=np.roll(v,step,axis=0),np.roll(v,-step,axis=0)
    return np.arctan2(a[:,0]*b[:,1]-a[:,1]*b[:,0],(a*b).sum(1))/(2*step*np.mean(distances(p[:,:3])))

class Surface:
    """Intersección baricéntrica vertical contra triángulos en teselas espaciales."""
    def __init__(self,t,size=20):
        self.size=size
        d=t[:,1]-t[:,0]; e=t[:,2]-t[:,0]
        den=d[:,0]*e[:,1]-d[:,1]*e[:,0]
        ok=abs(den)>.000001
        d,e,den,t=d[ok],e[ok],den[ok],t[ok]
        self.base=t[:,0]
        self.a=np.stack([e[:,1]/den,-e[:,0]/den,d[:,2]],axis=1)
        self.b=np.stack([-d[:,1]/den,d[:,0]/den,e[:,2]],axis=1)
        self.grid={}
        for i,(lo,hi) in enumerate(zip(np.floor(t[:,:,:2].min(1)/size).astype(int),np.floor(t[:,:,:2].max(1)/size).astype(int))):
            for x in range(lo[0],hi[0]+1):
                for y in range(lo[1],hi[1]+1):
                    self.grid.setdefault(x+100000*y,[]).append(i)
    def query(self,p,mode='nearest',margin=0):
        p=p.reshape(-1,3)
        grid=np.floor(p[:,:2]/self.size).astype(int)
        ids=grid[:,0]+100000*grid[:,1]
        order=np.argsort(ids)
        out=np.full(len(p),np.nan)
        for ii in np.split(order,np.flatnonzero(np.diff(ids[order]))+1):
            if not len(ii):continue
            hit=self.grid.get(ids[ii[0]])
            if not hit:continue
            a,b,c=self.a[hit],self.b[hit],self.base[hit]
            px=p[ii,0:1]-c[:,0]
            py=p[ii,1:2]-c[:,1]
            u=a[:,0]*px+a[:,1]*py
            v=b[:,0]*px+b[:,1]*py
            h=c[:,2]+a[:,2]*u+b[:,2]*v
            sel=(u>=-1e-6)&(v>=-1e-6)&(u+v<=1.000001)
            diff=h-p[ii,2:3]
            if mode=='upper': sel&=(diff>=margin)
            j=np.where(sel,abs(diff),np.inf).argmin(1)
            out[ii]=np.where(sel.any(1),h[np.arange(len(j)),j],np.nan)
        return out

def recenter(p,road,radius):
    bins=np.linspace(-radius,radius,69)
    sec=np.repeat(p[:,None,:],len(bins),axis=1)
    sec[:,:,:2]+=normal(p)[:,None,:]*bins[None,:,None]
    hit=road.query(sec).reshape(len(sec),-1)
    good=(abs(hit-p[:,2:3])<5.8)
    a,b=np.cumprod(good[:,34::-1],axis=1).sum(1),np.cumprod(good[:,34:],axis=1).sum(1)
    dx=(b-a)*radius/68
    shift=gauss(np.clip(dx,-2.5,2.5),3)
    p[:,:2]+=normal(p)*shift[:,None]
    return p,gauss((a+b-2)*radius/68,2)

def profile(s):
    scale=SCALES[s.name]
    ctrl,m=controls(s)
    road=Surface(s.t[m]*scale)
    p=sample(ctrl*scale)
    if s.name=='London':
        p=sample(gauss(p,5.8))
        width=np.full(len(p),7.8/.78)
    elif s.name=='Kalimari':
        p=sample(gauss(p,3.5))
        # Recenter only on the main road, never on the parallel railway bed.
        # Preserve the two crossings when the rail texture replaces the road.
        for _ in range(4):
            center,_=recenter(p.copy(),road,12.5)
            p[:,:2]=gauss(center[:,:2],1.32)
        p=sample(p)
        width=np.full(len(p),6.9/.78)
    elif s.name in ('Turnpike','Banshee'):
        p=sample(gauss(p,2.35 if s.name=='Turnpike' else 3.8))
        width=np.full(len(p),8./.78 if s.name=='Turnpike' else 5.5/.78)
    elif s.name=='Meteoro':
        # Pista suspendida. No ajustar al tablero de otro nivel en los cruces.
        p=sample(gauss(p,2.8))
        width=7.3+.82*np.cos(np.arange(len(p))*2*np.pi*6/len(p))
    elif s.name in ('Rocky','Canyon'):
        # El eje de la calzada ya son las aristas compartidas de la malla.
        if s.name=='Canyon':
            join=np.argmin(p[:,1])
            c=gauss(p,7)
            weight=np.clip(np.minimum(np.arange(len(p))-join+65,len(p)-np.arange(len(p))+12)/17,0,1)
            p=c*weight[:,None]+gauss(p,2)*(1-weight[:,None])
        else: p=gauss(p,1.45)
        p=sample(p)
        _,width=recenter(p.copy(),road,9.5)
        if s.name=='Canyon':
            width=np.where(width>3,width,6.2)
            width=gauss(width,6)
    else:
        p=gauss(p,3.8)
        for _ in range(3):
            p,width=recenter(p,road,13)
            p=gauss(p,1.9)
    # Minimizar estrechamientos, dejar distancia de seguridad a paredes y
    # evitar que se invierta el borde interior de la cinta en horquillas.
    lo,hi={'London':(7.8,7.8),'Kalimari':(6.9,6.9),'Turnpike':(8,8),'Banshee':(5.5,5.5),'Meteoro':(5.15,6.3),'Castle':(4.9,7.2),'Chavoltepec':(5.4,7.6),'Galaxy':(4.5,6.6),'Rocky':(5.15,6.25),'Misty':(5.1,6.4),'Canyon':(5.2,6.2)}[s.name]
    width=gauss(np.clip(width*.78,lo,hi),5)
    width=np.minimum(width,0.67/np.maximum(.01,abs(curvature(p))))
    width=gauss(width,2)
    # Nivelar el peralte del modelo para que el ancho jugable quede visible.
    sec=np.repeat(p[:,None,:],17,axis=1)
    sec[:,:,:2]+=normal(p)[:,None,:]*np.linspace(-1.02,1.02,17)[None,:,None]*width[:,None,None]
    h=road.query(sec).reshape(len(sec),-1)
    good=abs(h-p[:,2:3])<(.55 if s.name=="Meteoro" else 6.0)
    top=np.where(good,h,-np.inf).max(1)
    ok=good.any(1)
    p[ok,2]=top[ok]
    if s.name=='London':
        # A second crossing at the west quay. Smooth approaches are level
        # with the abutments. The original suspension bridge is untouched.
        west=(p[:,0]<-189*scale)&(p[:,1]<-575*scale)&(p[:,1]>-675*scale)
        u=(-p[west,1]/scale-575.)/100.
        p[west,2]=-9.72*scale+.93*np.sin(np.pi*u)**2
        ok[west]=True
        assert ok.all(), 'London requires continuous support between quays'
    # Suavizar cambios de altura a ambos lados de rampas y uniones.
    # La envolvente impide que el piso antiguo atraviese el nuevo.
    z=gauss(p[:,2],1.7)
    upper=np.maximum(z,p[:,2])
    for i in range(1,17):
        upper=np.maximum(upper,np.maximum(np.roll(p[:,2],i),np.roll(p[:,2],-i))-.68*i)
    z=gauss(upper,1.6)
    rise=np.maximum(0,upper-z)
    c=np.zeros(len(z))
    for i in range(-10,11):
        c=np.maximum(c,np.roll(rise,i)*np.exp(-.5*(i/3.4)**2))
    p[:,2]=z+c+.12
    result=sample(np.column_stack((p,width)))
    if s.name=='Canyon':
        # La parrilla de ocho vehículos queda en la recta, pasado el enlace.
        result=np.roll(result,-25,axis=0)
    print(s.name,'total m',round(distances(result[:,:3]).sum()),'support %',round(ok.mean()*100,1),
          'width',np.round(np.percentile(result[:,3]*2,[0,50,100]),1),
          'max slope',round(abs(np.diff(result[:,2])).max()*.5,2),
          'minimum radius',round(1/abs(curvature(result)).max(),1))
    return result
