"""Verify the runtime axle extraction and orbital marks against the packaged PKMs."""
from pathlib import Path
import re
import sys
import numpy as np
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'Tools/Models'))
from icons import decode

source=(root/'Source/PuchiKart/PKWorld.cpp').read_text('utf8')
game=(root/'Source/PuchiKart/PKGame.cpp').read_text('utf8')
layout=source.split('WheelLayoutPK[]={',1)[1].split('};',1)[0]
vehicles=game.split('Vehicles[]={',1)[1].split('};',1)[0]
ids=re.findall(r'\{TEXT\("([^"]+)"\),TEXT\("[^"]+"\),\{(true|false)',vehicles)
rows=re.findall(r'\{(-?\d+),(\d+),(\d+),\{([^;]*?)\}\}',layout)
assert len(rows)==len(ids)==9
for (name,bike),(section,nv,nt,ranges) in zip(ids,rows):
    if name=='Bala':
        assert int(section)==-1
        print('PASS Bala: hovering vehicle')
        continue
    vertices,faces,_,_=decode(name)[int(section)]
    assert len(vertices)==int(nv) and len(faces)==int(nt),name
    runs=re.findall(r'\{(\d+),(\d+)',ranges)
    corners=vertices[np.vstack([faces[int(a):int(b)] for a,b in runs]),:3]*100.
    groups=(corners[:,:,0]>0).astype(int)+(2*(corners[:,:,1]>0) if bike=='false' else 0)
    assert (groups==groups[:,:1]).all(),name
    for index in range(2 if bike=='true' else 4):
        cloud=corners[groups[:,0]==index].reshape(-1,3)
        size=.5*np.ptp(cloud,axis=0)
        assert 18<=size[0]<=33 and abs(size[0]-size[2])<=1.,(name,index,size)
    print('PASS', name, 'axles', int(groups.max())+1)
assert 'Axle.Mesh->SetProcMeshSection(1,OrbitPK)' in source and 'Turn*Spin' in source
