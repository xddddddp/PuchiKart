"""Distribución reproducible por geometría; nunca consulta el RNG del jugador."""
import numpy as np
from sample import distances,curvature,gauss

def rolling_extreme(v,before,after,maximum=True):
    op=np.maximum if maximum else np.minimum
    return op.reduce([np.roll(v,-d) for d in range(-before,after+1)])

def gates(p,row_interval=226):
    n=len(p)
    ds=distances(p[:,:3]).mean()
    total=ds*n
    t=np.arange(n)*ds
    angle=curvature(p,4)
    k=abs(angle)
    grade=abs(np.gradient(p[:,2]))/ds
    speed=np.clip(np.sqrt(27/np.maximum(k,.0001)),12,160/3.6)*.93
    # Penaliza cimas, peraltes fuertes y cambios de sentido consecutivos.
    gradepen=rolling_extreme(grade,4,8)
    local=rolling_extreme(k,8,9)
    cost=local*22+gradepen+np.maximum(0,5-p[:,3])*.05
    count=round(total/row_interval)
    rows=[]
    for r in range(count):
        center=(r+.48)*total/count
        delta=abs(t-center)
        bias=(delta/49)**2*.65
        i=np.where(delta<min(42,total/count*.15),cost+bias,np.inf).argmin()
        rows.append(int(i))

    def spacing(ids):
        gap=np.full(n,total)
        for i in ids:
            arc=np.abs(t-t[i])
            gap=np.minimum(gap,np.minimum(arc,total-arc))
        return gap

    # Busca zonas de salida con trazada abierta durante los siguientes 50 m.
    # Cada sector largo compite con los otros por un solo acelerador.
    num=max(1,round(total/745))
    pads=[]
    rowdist=spacing(rows)
    ahead=rolling_extreme(k,2,25)
    before=rolling_extreme(k,29,-4)
    padcost=ahead*44+gradepen*.65+local*8+np.maximum(0,30-speed)*.02-np.minimum(.045,before)*8
    for r in range(num):
        center=(r+.61)*total/num
        allowed=(t>115)&(t<total-95)&(rowdist>=46)&(spacing(pads)>365)
        allowed&=(abs(t-center)<total/num*.47)&(ahead<.023)&(gradepen<.31)
        if allowed.any():
            i=np.where(allowed,padcost+((t-center)/(total/num))**2*.75,np.inf).argmin()
            pads.append(int(i))
    pickups=[]
    for i in rows:
        pickups.extend(('box',i/n,lane) for lane in (-.6,0,.6))
    for idx,i in enumerate(pads):
        pickups.append(('pad',i/n,(-1 if idx%2 else 1)*.39))
    # Monedas en pequeños arcos y carriles alternos. Los márgenes se comprueban
    # con los extremos de la hilera, sin acercarlas a cajas o aceleradores.
    num=max(3,round(total/150))
    chains=[]
    fixed=spacing(rows+pads)
    for r in range(num):
        center=(r+.44)*total/num
        allow=(fixed>31)&(spacing(chains)>76)&(t>54)&(t<total-38)
        allow&=(abs(t-center)<71)&(grade<.305)
        if allow.any():
            loss=np.abs(t-center)/80+np.maximum(0,local-.039)*15
            i=int(np.where(allow,loss,np.inf).argmin())
            chains.append(i)
            lane=(-1 if r%2 else 1)*.45
            if abs(angle[i])>.012:lane=np.sign(angle[i])*.4
            pickups.extend(('coin',(i+di)/n,lane) for di in (-3,0,3))
    return sorted(pickups,key=lambda row:row[1])

def write_items(path,p,pickups=None):
    if pickups is None: pickups=gates(p)
    with path.open('w',encoding='ascii',newline='') as f:
        for kind,frac,lane in pickups:
            f.write(f'{kind},{frac:.8f},{lane:.3f}\n')
    return pickups
