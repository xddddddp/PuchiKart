"""Bake the three user-supplied celebration GLBs into independent PKD2 banks.

Each bank stores 15 joint matrices per sample, one vertical adjustment per
sample for the second LOD, and the source jump heights. Both LODs reuse the
standing vertex weights in their PKD1 rigs. No meshes or sounds from the
animation files are imported.
"""
import argparse
from functools import lru_cache
from struct import pack
import numpy as np
from scipy.spatial.transform import Rotation
from dance import FPS, N, load, ground, skin_matrices, sample_animation
from scene import DRIVERS, OUTPUT, ASSETS, Scene, unit
from convert import FWD
from pose import align
from virtual import PARENTS

DEST=OUTPUT.parent/'Finish'
SOURCES={
'aura_free_fire_emote':(7,21,48,27,28,29,65,66,67,10,11,12,15,16,17),
'crackdown_emote_fortnite':(10,15,94,17,18,19,55,56,57,99,100,105,110,111,116),
'scenario_emote':(16,21,80,23,24,25,51,52,53,81,82,85,88,89,92),
}

def bind_pivots(keys):
    """Recover exact joint centres from the shipped PKD1 transforms.

    Both parent and child map the same joint to its animated position.
    This also works for the drivers authored on a different computer.
    """
    p=np.zeros((N,3))
    for j,i in enumerate(PARENTS[1:],1):
        a=(keys[:,i,:,:3]-keys[:,j,:,:3]).reshape(-1,3)
        b=(keys[:,j,:,3]-keys[:,i,:,3]).ravel()
        p[j],_,rank,_=np.linalg.lstsq(a,b,rcond=1.e-4)
        assert rank==3 and np.max(abs(a@p[j]-b))<1.e-4, (j,rank)
    p[0]=(p[9]+p[12])*.5
    return p@FWD

def close_loop(rot,travel,frames):
    """Ease the final step into the first, following the shortest angular arc."""
    x=np.arange(1,frames+1)/(frames+1.)
    t=x*x*(3.-2.*x)
    r0=rot[-frames:]
    relative=r0.swapaxes(2,3)@rot[:1]
    delta=Rotation.from_matrix(relative.reshape(-1,3,3)).as_rotvec()
    amount=delta*np.repeat(t,N)[:,None]
    rot[-frames:]=r0@Rotation.from_rotvec(amount).as_matrix().reshape(-1,N,3,3)
    travel[-frames:]+=t[:,None]*(travel[:1]-travel[-frames:])

@lru_cache(None)
def source(key):
    ASSETS[key]=key
    s=Scene(key)
    joints=SOURCES[key]
    skin=s.doc['skins'][0]
    ibm=s.acc(skin['inverseBindMatrices']).reshape(-1,4,4).transpose(0,2,1)
    ibm=ibm[[skin['joints'].index(j) for j in joints]]
    bind=np.linalg.inv(ibm)[:,:3,3]
    # Two supplied exports are saved mid-step. Their default pose is not bind.
    animated=sample_animation(s,joints)
    u,_,vt=np.linalg.svd((animated@ibm)[:,:,:3,:3])
    rot=u@vt
    xyz=animated[:,:,:3,3]
    if key=='aura_free_fire_emote':
        # Its unweighted pelvis has an identity inverse bind. Rebuild facing
        # from the left/right femur origins and the spine, avoiding a 90° roll.
        x=unit(xyz[:,9]-xyz[:,12])
        z=unit(np.cross(x,xyz[:,1]-xyz[:,0]))
        rot[:,0]=np.stack([x,np.cross(z,x),z],axis=-1)
    assert np.min(np.linalg.det(rot))>.999
    root=(xyz[:,9]+xyz[:,12])*.5
    feet=xyz[:,[11,14],1].min(axis=1)
    height=np.median(xyz[:,2,1]-feet)
    travel=(root-np.median(root,axis=0))/height
    # Preserve intentional hops. Suppress ankle noise during supported steps.
    travel[:,1]=np.maximum(0.,(feet-np.percentile(feet,20))/height-.026)
    if key=='crackdown_emote_fortnite':
        close_loop(rot,travel,8)
    return bind,rot,travel

def retarget(p,key):
    bind,rot,travel=source(key)
    correction=np.tile(np.eye(3),(N,1,1))
    for j in (3,4,6,7,9,10,12,13):
        correction[j]=align(p[j+1]-p[j],bind[j+1]-bind[j])
    correction[5]=correction[4]
    correction[8]=correction[7]
    # Retain source step timing without moving the pilot into another lane.
    offset=travel*max(.75,p[2,1])
    move=.28*np.tanh(offset/.28)
    move[:,1]=0.
    jump=np.minimum(offset[:,1],.21)
    return skin_matrices(p,rot@correction,p[0]+move),jump

def bake(name):
    hi,base,_=load(name)
    lo,_,_=load(name+'_Low')
    pivots=bind_pivots(base)
    clips,jumps=zip(*(retarget(pivots,k) for k in SOURCES))
    raw=np.concatenate(clips)
    jump=np.concatenate(jumps)
    data=ground(hi,raw)
    correction=ground(lo,raw)[:,0,2,3]-data[:,0,2,3]
    data[:,:,2,3]+=jump[:,None]
    assert np.isfinite(data).all() and np.isfinite(correction).all()
    with (DEST/(name+'.pkd')).open('wb') as f:
        f.write(pack('<4s7I',b'PKD2',N,FPS,*(len(c) for c in clips),len(hi),len(lo)))
        for field in (data,correction,jump):
            f.write(field.astype('<f4').tobytes())
    print('OK',name,len(data),'frames',len(hi),len(lo),'vertices',flush=True)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('drivers',nargs='*')
    args=ap.parse_args()
    DEST.mkdir(exist_ok=True)
    for name in args.drivers or DRIVERS:
        bake(name)
