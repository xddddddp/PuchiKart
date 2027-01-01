"""Small emissive panes projected onto the supplied London facade atlas."""
import numpy as np
from railway import Batch


def panes():
    # Pixel coordinates in the first 1024px texture, excluding mullions.
    boxes=[]
    def grid(xs,ys,w,h):
        boxes.extend((x,y,w,h) for x in xs for y in ys)
    grid([13,57,88,135,179,211],[20,91,166],20,15)
    grid(range(388,501,17),range(5,220,19),12,12)
    grid([800,844,922,966],[103,127,189,213],19,14)
    grid([26,50,73,94,143,166,188,210],[261,282,323,345,367,388,409,430,454,475],18,15)
    grid([303,328,362,386,422,448],[276,327,386],17,13)
    grid([646,662,678,694,710,730,746,762,778,794,813,829,845,861,877],[398,436,474],12,17)
    grid([284,318,352,392,427,461],[534,577],24,22)
    grid([15,49,82,115,148,182,216],[781,816,854,889,928,965,1002],16,13)
    grid([275,295,337,357,401,421,465,485],[787,807,850,875,905,919],11,10)
    grid([523,583,629,675,735],[912,975],19,24)
    return np.array(boxes,dtype=float)


def windows(groups,folder):
    walls=np.vstack([v[f] for v,f in groups[(0,0)]])
    xyz=walls[:,:,:3]
    uv=walls[:,:,6:8]*1024.
    n=np.cross(xyz[:,1]-xyz[:,0],xyz[:,2]-xyz[:,0])
    area=np.linalg.norm(n,axis=1)
    n/=np.maximum(area,1.e-10)[:,None]
    delta=uv[:,1:]-uv[:,:1]
    active=(area>6.)&(np.abs(n[:,2])<.08)&(abs(np.linalg.det(delta))>40.)
    road=np.loadtxt(folder/'London.csv',delimiter=',')[::7]
    rng=np.random.default_rng(1304)
    light=Batch()
    tiles=panes()
    centers=tiles[:,:2]+.5*tiles[:,2:]
    for i in np.flatnonzero(active):
        candidate=np.flatnonzero(((centers>=uv[i].min(0))&(centers<uv[i].max(0))).all(1))
        if not len(candidate):continue
        mapping=np.linalg.inv(delta[i])
        pair=(centers[candidate]-uv[i,0])@mapping
        inside=(pair>=0).all(1)&(pair.sum(1)<1)
        if not inside.any():continue
        steps=mapping@(xyz[i,1:]-xyz[i,0])
        for j in candidate[inside]:
            if rng.random()>.185: continue
            center=xyz[i,0]+(centers[j]-uv[i,0])@steps
            point=road[np.linalg.norm(road[:,:2]-center[:2],axis=1).argmin()]
            d=point[:3]-center
            if np.linalg.norm(d)>125. or d[2]>-4.1:continue
            face=n[i] if d@n[i]>0 else -n[i]
            if d@face<6.:continue
            du,dv=steps*(tiles[j,2:]*.5)[:,None]
            size=np.linalg.norm([du,dv],axis=1)
            if min(size)<.09 or max(size)>1.62:continue
            if abs(du@dv)>.10*size[0]*size[1]:continue
            hue=(1.,.55,.18) if rng.random()<.66 else (.36,.69,1.)
            light.plate(center+face*.039,du,dv,face,np.array(hue)*rng.uniform(.18,.82))
            # Dim the sill and keep the brightest patch near the ceiling.
            for vertex in light.verts[-4:]:
                if vertex[2]<center[2]:
                    vertex[8:11]=np.asarray(vertex[8:11])*.44
    print('London lit windows',len(light.verts)//4)
    groups[(-1,2)].append(light.data())
