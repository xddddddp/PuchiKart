"""Reconstruye curvas, alturas y máscaras de visibilidad, sin editar los GLB."""
from mesh import Scene, FILES, OUT
from sample import profile
from clearance import clear
from features import write_items,gates
from shortcut import widen,remap_pickups
import numpy as np
import json
import sys

def build(names=()):
    mask=OUT/'skip.json'
    skip=json.loads(mask.read_text(encoding='utf8')) if names and mask.exists() else {}
    for name in names or FILES:
        scene=Scene(name)
        p=profile(scene)
        pickups=gates(p,145) if name=='Rocky' else None
        if name=='Chavoltepec':
            p,old,new=widen(p)
            pickups=remap_pickups(old,new,p)
        rejected,zones=clear(scene,p)
        skip[name]=rejected
        np.savetxt(OUT/(name+'.csv'),p,delimiter=',',fmt='%.5f')
        np.savetxt(OUT/(name+'_ceiling.csv'),zones,delimiter=',',fmt='%.7f')
        write_items(OUT/(name+'_items.csv'),p,pickups)
    mask.write_text(json.dumps(skip,separators=(',',':'))+'\n',encoding='utf8')

if __name__=='__main__': build(sys.argv[1:])
