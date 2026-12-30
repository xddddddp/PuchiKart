"""Bake the two reusable driver gestures without duplicating meshes or textures.

Run after convert.py, with the original GLBs in the workspace. The renderer
and the game only need the resulting .pkr files next to their .pkm files.
"""
from functools import lru_cache
import math
import struct
import numpy as np
from scene import OUTPUT, DRIVERS, Scene, unit
from pose import CHAINS, pose
from convert import regularize, HIDDEN, FWD, driver_lod_cell
from virtual import CUSTOM
from icons import decode


@lru_cache(maxsize=30)
def rig(name):
    b=(OUTPUT/(name+'.pkr')).read_bytes()
    magic,n,*p=struct.unpack_from('<4sI6f',b)
    assert magic==b'PKR1' and len(b)==32+n*2
    return np.array(p[:3]),np.array(p[3:]),np.frombuffer(b,'u1',offset=32).reshape(n,2)/255.


def pose_parts(name,parts,arm=0.,nod=0.):
    """Rotate about the right upper arm and neck in seated PKM coordinates."""
    if not arm and not nod:
        return parts
    shoulder,neck,weights=rig(name)
    def pitch(a):
        s,c=math.sin(a),math.cos(a)
        return np.array([[c,0,-s],[0,1,0],[s,0,c]])
    s,c=math.sin(.69*arm),math.cos(.69*arm)
    up=np.array([[1,0,0],[0,c,s],[0,-s,c]]) @ pitch(1.90*arm)
    down=pitch(-.49*nod)
    offset=0
    out=[]
    for v,f,img,flags in parts:
        w=weights[offset:offset+len(v)]
        offset+=len(v)
        copy=v.copy()
        for j,pivot,r,amount in [(0,shoulder,up,arm),(1,neck,down,nod)]:
            if not amount:continue
            change=r.T-np.eye(3)
            copy[:,:3]+=w[:,j,None]*((v[:,:3]-pivot)@change)
            copy[:,3:6]+=w[:,j,None]*(v[:,3:6]@change)
        copy[:,3:6]=unit(copy[:,3:6])
        out.append((copy,f,img,flags))
    assert offset==len(weights)
    return out


NECK={'Barriga':61,'Chilindrina':13,'Diego':5,'Florinda':29,
      'Jaimito':16,'Jirafales':29,'Asuka':13,'Alex':47,'Burro':57,'Nono':29,
      'Subaru':41,'Bart':26}

def source(name):
    model=Scene(name)
    parts=[(i,m,a) for i,m,p,a,material in model.pieces()
           if p.get('material') not in HIDDEN.get(name,()) and not (name=='Puchi' and p.get('material')==6)
           and material.get('pbrMetallicRoughness',{}).get('baseColorFactor',[1]*4)[3]>=.05]
    height=np.ptp(np.concatenate([model.geom(i,m,a)[0][:,1] for i,m,a in parts]))
    pose(model)
    coords=np.vstack([model.geom(i,m,a)[0] for i,m,a in parts])
    if name in CUSTOM:
        model.virtual_nodes=np.concatenate([np.full(len(model.acc(a['POSITION'])),i) for i,m,a in parts])
        xyz=regularize(model,coords,np.zeros_like(coords),height)[0]
        pivot=model.virtual_seat[[6,2]]@FWD.T+[0.,0.,.075]
        w=model.virtual_weights
        return xyz,pivot,np.stack([w[:,6:9].sum(1),w[:,2]],axis=1)
    if name in ('Chaves','DonRamon'):
        # Same two virtual joints as bend_unrigged. Work in the standing pose
        # to keep hands on the arm layer, separate from face and steering wheel.
        x,y,z=(coords/height).T
        y=y-y.min()
        hip,shoulder,scale=(.315,.618,1.45) if name=='Chaves' else (.475,.70,1.87)
        w=np.clip(np.minimum.reduce([(-x-.085)/.055,(y-.375)/.04,(shoulder+.070-y)/.04]),0,1)
        n=np.clip((y-shoulder-.015)/.060,0,1)*(1.-w)
        pivot=np.array([[0.,.095*scale,(shoulder-hip)*scale+.075],
                        [0.,0.,(shoulder-hip+.044)*scale+.075]])
        weights=np.stack((w,n),axis=1)
    else:
        def subtree(j):
            yield j
            for k in model.nodes[j].get('children',[]):yield from subtree(k)
        j=CHAINS[name][2] if name in CHAINS else 66
        k=NECK[name]
        pivot=np.array([model.world[q][:3,3] for q in (j,k)])
        pivot=regularize(model,pivot,np.zeros_like(pivot),height)[0]
        arm,head=list(subtree(j)),list(subtree(k))
        if name in ('Florinda','Jirafales'):
            # These two skins parent both clavicles to the neck.
            head=[k,*subtree(30)]
        weights=[]
        for i,m,a in parts:
            if 'skin' not in model.nodes[i] or 'JOINTS_0' not in a:
                weights.append(np.zeros((len(model.acc(a['POSITION'])),2)))
                continue
            skin=model.doc['skins'][model.nodes[i]['skin']]
            joints=np.asarray(skin['joints'])[model.acc(a['JOINTS_0'])]
            w=model.acc(a['WEIGHTS_0'])
            weights.append(np.stack([(w*np.isin(joints,b)).sum(axis=1) for b in [arm,head]],axis=1))
        weights=np.vstack(weights)
    xyz=regularize(model,coords,np.zeros_like(coords),height)[0]
    return xyz,pivot,weights

def transfer(name,xyz,v,w,low):
    """Interpolate a source field at the exact quantization cells of the seated PKM."""
    def labels(a):
        if name=='Puchi':
            step=np.where(a[:,2:3]>.59,.038,.061) if low else np.where(a[:,2:3]>.59,.0165,.026)
        elif not low:
            step=np.where(a[:,2:3]>.81,.0075,.018) if name=='Diego' else 1.e-6
        else:
            step=driver_lod_cell(name,a)
        return np.rint(a/step).astype(np.int64)
    keys,inv=np.unique(np.vstack([labels(xyz),labels(v)]),axis=0,return_inverse=True)
    src,dst=np.split(inv.ravel(),[len(xyz)])
    count=np.bincount(src,minlength=len(keys))
    layer=np.stack([np.bincount(src,b,minlength=len(keys))/np.maximum(count,1) for b in w.T],axis=1)
    result=layer[dst]
    for i in np.flatnonzero(count[dst]==0):
        delta=xyz-v[i]
        result[i]=w[np.argmin(np.einsum('ij,ij->i',delta,delta))]
    return result

def bake(name):
    xyz,pivots,w=source(name)
    for low in (False,True):
        key=name+('_Low' if low else '')
        v=np.vstack([v[:,:3] for v,*_ in decode(key)])
        # Match the same quantization cells as the converter. Shared seam
        # vertices use identical weights even when they belong to separate UVs.
        result=transfer(name,xyz,v,w,low)
        if name=='Diego':
            # The source fingertips carry weak torso weights. Keep the glove
            # rigid with the forearm while retaining the shoulder's soft blend.
            palm=(v[:,0]>.20)&(result[:,0]>.30)
            result[palm,0]=1.
        assert np.isfinite(result).all() and (result.max(axis=0)>.80).all()
        packed=np.rint(np.clip(result,0,1)*255).astype('u1')
        with (OUTPUT/(key+'.pkr')).open('wb') as out:
            out.write(struct.pack('<4sI6f',b'PKR1',len(v),*pivots.ravel()))
            out.write(packed.tobytes())
        print(key,len(v),np.sum(packed>0,axis=0))

if __name__=='__main__':
    import sys
    for model in sys.argv[1:] or DRIVERS:bake(model)
