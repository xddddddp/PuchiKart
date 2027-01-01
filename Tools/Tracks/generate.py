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
        if name=='Kalimari':
            # Avoid urging a pickup or a boost just before a closing crossing.
            gate=gates(p,196)
            pickups=[(kind,u-.023 if kind=='coin' and .250<u<.274 else u,lane)
                     for kind,u,lane in gate]
        if name=='London':
            pickups=gates(p,178)
        if name=='Chavoltepec':
            p,old,new=widen(p)
            pickups=remap_pickups(old,new,p)
        rejected,zones=clear(scene,p)
        if name=='Kalimari':
            # The game supplies the start banner. Remove only the original high gantry.
            gate=(scene.id==1)&(abs(scene.ctr[:,0]-2165.)<600.)&(abs(scene.ctr[:,1]+1985.)<550.)
            rejected=sorted(set(rejected).union(np.flatnonzero(gate).tolist()))
        if name=='London':
            # Keep every building and the original suspension bridge. Omit
            # remote reference triangles and the duplicate lightmap shells.
            keep_out=(np.max(abs(scene.t[:,:,2]),1)>450.)|np.isin(scene.id,[*range(1,14,2),14,15,19])
            # Remove complete transparent tree cards cut by the west S bend.
            keep_out|=(scene.id==22)&(scene.ctr[:,0]<-83)&(scene.ctr[:,0]>-100)&(scene.ctr[:,1]<-366)&(scene.ctr[:,1]>-463)
            assert not np.any(np.isin(scene.id[rejected],[0,2,4,6,8,10,18]))
            rejected=sorted(set(rejected).union(np.flatnonzero(keep_out).tolist()))
        skip[name]=rejected
        np.savetxt(OUT/(name+'.csv'),p,delimiter=',',fmt='%.5f')
        np.savetxt(OUT/(name+'_ceiling.csv'),zones,delimiter=',',fmt='%.7f')
        write_items(OUT/(name+'_items.csv'),p,pickups)
    mask.write_text(json.dumps(skip,separators=(',',':'))+'\n',encoding='utf8')

if __name__=='__main__': build(sys.argv[1:])
