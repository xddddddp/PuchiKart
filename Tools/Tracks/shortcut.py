"""Chavoltepec. El carril interior enlaza la entrada del ramal P6 con la subida P7."""
import numpy as np
from sample import distances,sample,normal,curvature
from features import gates

LANE=.68
BOOST=1012.

def arc(p):
    return np.r_[0,np.cumsum(distances(p[:,:3]))]

def ease(t):
    return (1-np.cos(np.pi*np.clip(t,0,1)))*.5

def widen(base):
    # Estaciones de la pista base, antes de remuestrear. Mismo desplazamiento
    # del eje y del semiancho para conservar la banda de la izquierda.
    s=arc(base)[:-1]
    delta=5.8*ease((s-944)/60)*ease((1085-s)/62)
    road=base.copy()
    road[:,:2]+=normal(base)*delta[:,None]
    road[:,3]+=delta
    rebuilt=sample(road)
    if np.max(np.abs(curvature(rebuilt))*rebuilt[:,3])>.7:
        raise ValueError("Pliegue en el borde interior del atajo")
    print('V2',round(arc(rebuilt)[-1],3),'m, ancho máximo',round(rebuilt[:,3].max()*2,3))
    return rebuilt,base,road

def remap_pickups(base,road,p):
    # Mantener el resto de recogidas en sus sectores originales. Se corrige
    # la fracción porque el eje recorta la curva y cambia el largo de vuelta.
    old,new=arc(base),arc(road)
    result=[(kind,np.interp(f*old[-1],old,new)/new[-1],lane) for kind,f,lane in gates(base)]
    length=arc(p)[-1]
    assert all(abs(f*length-BOOST)>46 for k,f,l in result if k=='box')
    result.extend(('coin',s/length,LANE) for s in (970,976,982,988,994,1000))
    result.append(('pad',BOOST/length,LANE))
    return sorted(result,key=lambda x:x[1])

