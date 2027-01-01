"""Retarget dance.glb or the supplied Nermal PKD clip to both driver LODs.

The PKD stream uses the same vertex order as the seated PKM. No copies of
textures or triangles. Only the authoring pass needs the original GLBs.
"""
from functools import lru_cache
from pathlib import Path
from struct import pack,unpack_from
import argparse
import numpy as np
from scene import Scene,OUTPUT,DRIVERS,matrix,unit
from icons import decode,render
from convert import HIDDEN,FWD,regularize
from pose import CHAINS,pose,align,rotate_x
from virtual import VIRTUAL,CUSTOM,PARENTS,bind,propagate
from gesture import transfer,NECK

FPS=24
HIT=18
SOURCE=(9,12,15,18,19,20,42,43,44,65,66,67,70,71,72)
N=len(SOURCE)
VERTEX=np.dtype([('rest','<f4',6),('joints','u1',4),('weights','u1',4)])

def segment_map(scene,joints):
    """Collapse fingers, toes, facial joints and twist bones onto 15 channels."""
    def chain(j):
        yield j
        for c in scene.nodes[j].get('children',()):yield from chain(c)
    table=np.zeros(len(scene.nodes),dtype=int)
    for slot,root in enumerate(joints):
        table[list(chain(root))]=slot
    if scene.name in ('Florinda','Jirafales'):
        table[32 if scene.name=='Florinda' else 33]=1
        table[55 if scene.name=='Florinda' else 53]=1
    if scene.name=='Florinda':
        table[list(chain(52))]=4
        table[list(chain(75))]=7
    return table

def skin(scene,parts,joints):
    result=[]
    groups=segment_map(scene,joints)
    for i,m,a in parts:
        weights=np.zeros((len(scene.acc(a['POSITION'])),N))
        if 'skin' in scene.nodes[i] and 'JOINTS_0' in a:
            rig=scene.doc['skins'][scene.nodes[i]['skin']]
            ids=groups[np.asarray(rig['joints'])[scene.acc(a['JOINTS_0'])]]
            np.add.at(weights,(np.arange(len(weights))[:,None],ids),scene.acc(a['WEIGHTS_0']))
        weights[weights.sum(axis=1)<.01,1]=1.
        result.append(weights/weights.sum(axis=1)[:,None])
    return np.vstack(result)

def read_source(name):
    s=Scene(name)
    parts=[(i,m,a) for i,m,p,a,mat in s.pieces() if p.get('material') not in HIDDEN.get(name,())
           and not (name=='Puchi' and p.get('material')==6)
           and mat.get('pbrMetallicRoughness',{}).get('baseColorFactor',[1]*4)[3]>=.05]
    def geom():
        return map(np.vstack,zip(*(s.geom(i,m,a) for i,m,a in parts)))
    seated=None
    if name in ('Burro','Alex'):
        # Keep the animal's forequarters raised in its two-legged stance;
        # tuck the long tail clear of the feet on a spin.
        saved=s.world.copy()
        def rotate(j,ang,p=None):
            if p is None:p=s.world[j][:3,3]
            xf=np.eye(4)
            xf[:3,:3]=rotate_x(ang)
            xf[:3,3]=p-xf[:3,:3]@p
            def visit(k):
                s.world[k]=xf@s.world[k]
                for child in s.nodes[k].get('children',[]):visit(child)
            visit(j)
        if name=='Burro':
            rotate(77,-61);rotate(59,55)
        else:
            rotate(91,-32);rotate(86,80)
    xyz,nor=geom()
    tall=np.ptp(xyz[:,1])
    if name in VIRTUAL:
        if name in CUSTOM:
            s.virtual_nodes=np.concatenate([np.full(len(s.acc(a['POSITION'])),i) for i,m,a in parts])
        rest,normal,pivot,w=bind(s,xyz,nor)
    else:
        if name=='Burro':
            joints=[83,77,59,73,72,71,66,65,64,13,12,11,82,81,80]
            height=1.56
        else:
            h,al,ar,ll,lr,height=CHAINS[name]
            d=-1 if name in ('Alex','Bart') else 1
            spine={'Alex':67,'Barriga':32,'Subaru':13,'Bart':89}.get(name,h+1)
            joints=[h,spine,NECK[name],al,al+d,al+2*d,ar,ar+d,ar+2*d,
                    ll,ll+d,ll+2*d,lr,lr+d,lr+2*d]
        pivot=np.array([s.world[j][:3,3] for j in joints])
        rest,normal=xyz*(height/tall),nor
        pivot*=height/tall
        w=skin(s,parts,joints)
        if name in ('Burro','Alex'):s.world=saved
    center=pivot[0].copy()
    center[1]=rest[:,1].min()
    rest=rest-center
    pivot-=center
    pose(s)
    v,n=geom()
    seated=regularize(s,v,n,tall)[0]
    return seated,rest@FWD.T,normal@FWD.T,pivot,w

def sample_channel(t,v,query,rot):
    """Normalized shortest-arc lerp of dense glTF keys. Preserve cyclic sign changes."""
    if rot:
        v=v.copy()
        direction=np.where((v[1:]*v[:-1]).sum(1)<0,-1,1)
        v[1:]*=np.cumprod(direction)[:,None]
    val=np.stack([np.interp(query,t,row) for row in v.T],axis=1)
    return unit(val) if rot else val

def sample_animation(s,joints):
    """World transforms of the requested joints, with all animated ancestors."""
    clip=s.doc['animations'][0]
    end=max(s.acc(k['input'])[-1,0] for k in clip['samplers'])
    times=np.linspace(0,end,int(round(float(end)*FPS)),endpoint=False)
    keys={}
    used=set()
    for j in joints:
        while j is not None:
            used.add(j)
            j=s.parents[j]
    for ch in clip['channels']:
        j=ch['target']['node']
        if j not in used:continue
        sampler=clip['samplers'][ch['sampler']]
        path=ch['target']['path']
        assert sampler.get('interpolation','LINEAR')=='LINEAR'
        key=sample_channel(s.acc(sampler['input'])[:,0],s.acc(sampler['output']),times,path=='rotation')
        keys.setdefault(j,{})[path]=key
    seq={}
    for i in s.world:
        if i not in used:continue
        if i in keys:
            transforms=[]
            for f in range(len(times)):
                node=dict(s.nodes[i])
                node.update({path:k[f] for path,k in keys[i].items()})
                transforms.append(matrix(node))
            local=np.stack(transforms)
        else:local=np.broadcast_to(matrix(s.nodes[i]),(len(times),4,4))
        p=s.parents[i]
        seq[i]=seq[p]@local if p is not None else local
    return np.stack([seq[j] for j in joints],axis=1)

@lru_cache(None)
def dance_source():
    s=Scene('Dance')
    rest=np.stack([s.world[i] for i in SOURCE])
    animated=sample_animation(s,SOURCE)
    delta=(animated@np.linalg.inv(rest))[:,:,:3,:3]
    # Ignore inherited non-uniform FBX scaling in the skin's rotations.
    u,_,v=np.linalg.svd(delta)
    rot=u@v
    travel=animated[:,0,:3,3]-rest[0,:3,3]
    return rest[:,:3,3],rot,travel

def rotate_z(a):
    c,s=np.cos(a),np.sin(a)
    return np.array([[c,-s,0],[s,c,0],[0,0,1]])

def nermal_clip(target):
    """Retarget the shipped standing, dance and reaction frames in glTF axes."""
    _,keys,fps=load('Nermal')
    if fps!=FPS:
        raise ValueError(f'Nermal clip uses {fps} fps, expected {FPS}')
    # Bind pivots of the shipped PKD, from virtual.py at the time it was baked.
    # The mesh is centered on the hips in X/Z and uses the sole as its Y origin.
    hip,neck,depth=.302,.53,-.059
    reference=[[0.,hip,depth],[0.,hip+(neck-hip)*.36,depth],[0.,neck,depth]]
    arms=[(.162,.461,-.061),(.31,.461,-.061),(.416,.461,-.061)]
    legs=[(.117,hip,depth),(.117,.201,-.061),(.117,.138,-.069)]
    for limb in (arms,legs):
        for side in (1,-1):
            reference.extend((side*x,y,z) for x,y,z in limb)
    reference=(np.asarray(reference)-[0.,0.,depth])*1.13

    rotations=FWD.T@keys[:,:,:,:3]@FWD
    root_track=rotations[:,0]@reference[0]+keys[:,0,:,3]@FWD
    travel=root_track-root_track[0]
    # The donor's vertical offset was fitted to its own feet. ground() will
    # find support on the target mesh for each frame and each LOD.
    travel[:,1]=0.
    correction=np.tile(np.eye(3),(N,1,1))
    for j in (3,4,6,7,9,10,12,13):
        correction[j]=align(target[j+1]-target[j],reference[j+1]-reference[j])
    correction[5]=correction[4]
    correction[8]=correction[7]
    rotations[1:]=rotations[1:]@correction
    return skin_matrices(target,rotations,target[0]+travel)

def reaction():
    """A short startled arch, outstretched hands, tucked knees and recovery.
    The game handles world-space direction, fall, knockback and return to the road.
    """
    keys=[]
    for t in np.linspace(0,1,HIT):
        hit=np.sin(np.pi*t)**.55
        kick=np.sin(np.pi*min(t/.43,1))**1.5
        tuck=np.sin(np.pi*max(0,(t-.20)/.8))**1.3
        r=np.tile(np.eye(3),(N,1,1))
        r[0]=rotate_x(-8*kick+13*tuck)
        r[1]=rotate_x(-15*kick+30*tuck)
        r[2]=rotate_x(-21*kick+52*tuck)
        for j,side in enumerate([1,-1]):
            a=3+j*3;l=9+j*3
            r[a]=rotate_x(-15*hit)@rotate_z(side*(.48*kick-.66*tuck))
            r[a+1]=r[a+2]=rotate_x(24*tuck)@rotate_z(side*(.76*kick+.23*tuck))
            r[l]=rotate_x(-(32+j*9)*hit)@rotate_z(.19*side*hit)
            r[l+1]=r[l+2]=rotate_x((50-j*15)*tuck-12*kick)
        keys.append(r)
    return np.stack(keys)

def matrices(name,p):
    if name in ('Harry','Tori','Emanem','Subaru','Bart'):
        return nermal_clip(p)
    rest,dance,travel=dance_source()
    correction=np.tile(np.eye(3),(N,1,1))
    for j in [3,4,6,7,9,10,12,13]:
        correction[j]=align(p[j+1]-p[j],rest[j+1]-rest[j])
    correction[5]=correction[4];correction[8]=correction[7]
    if name=='Puchi':
        correction[8]=align([.042,.092,.014],[-1.,0.,0.])
    # The source's feet are parallel to the road in bind space. Preserve that.
    mats=np.concatenate([np.tile(np.eye(3),(1,N,1,1)),dance@correction,reaction()@correction])
    roots=np.tile(p[0],(len(mats),1))
    # Keep travel inside the finish lane while preserving the original steps.
    roots[1:1+len(travel),:]+=.29*np.tanh(travel*.69)
    return skin_matrices(p,mats,roots)

def skin_matrices(p,mats,roots):
    q=np.stack([propagate(p,m,root) for m,root in zip(mats,roots)])
    result=np.empty((len(mats),N,3,4))
    result[:,:,:,:3]=FWD@mats@FWD.T
    result[:,:,:,3]=(q-np.einsum('fjmn,jn->fjm',mats,p))@FWD.T
    assert np.isfinite(result).all() and np.min(np.linalg.det(result[:,:,:,:3]))>.999
    return result

def pack_weights(x):
    idx=np.argsort(-x,axis=1)[:,:4]
    val=np.take_along_axis(x,idx,axis=1)
    val=np.rint(val/val.sum(1,keepdims=True)*255).astype(int)
    val[:,0]+=255-val.sum(1)
    assert val.min()>=0 and val.max()<=255
    return idx,val

def ground(stream,mats):
    """Find actual support vertices after skinning. Acrobatic turns can land on a hand."""
    out=mats.copy()
    j=stream['joints']
    weight=stream['weights']/255.
    xyz=np.column_stack([stream['rest'][:,:3],np.ones(len(j))])
    # Project to the vertical axis. This accounts for rotations and foot sizes.
    for i,pose in enumerate(out):
        z=np.einsum('vkn,vn,vk->v',pose[:,2,:][j],xyz,weight)
        pose[:,2,3]-=z.min()
    return out

def bake(name):
    seated,rest,normal,pivot,w=read_source(name)
    m=matrices(name,pivot)
    for low in [False,True]:
        key=name+('_Low' if low else '')
        parts=decode(key)
        v=np.vstack([vv[:,:3] for vv,*_ in parts])
        field=transfer(name,seated,v,np.hstack([rest,normal,w]),low)
        stream=np.empty(len(v),VERTEX)
        stream['rest'][:,:3]=field[:,:3]
        nn=unit(field[:,3:6])
        nn[np.linalg.norm(nn,axis=1)<.5]=[0,1,0]
        stream['rest'][:,3:]=nn
        stream['joints'],stream['weights']=pack_weights(field[:,6:])
        keys=ground(stream,m)
        assert np.isfinite(stream['rest']).all() and np.isfinite(keys).all()
        with (OUTPUT/(key+'.pkd')).open('wb') as f:
            f.write(pack('<4sIIII',b'PKD1',len(v),N,len(keys),FPS))
            f.write(stream.tobytes())
            f.write(keys.astype('<f4').tobytes())
        print(key,len(v),len(keys),'frames',flush=True)

@lru_cache(maxsize=30)
def load(name):
    raw=(OUTPUT/(name+'.pkd')).read_bytes()
    magic,n,j,nf,fps=unpack_from('<4sIIII',raw)
    assert magic==b'PKD1' and j==N and nf>HIT+2 and fps>0
    v=np.frombuffer(raw,VERTEX,count=n,offset=20)
    keys=np.frombuffer(raw,'<f4',offset=20+n*VERTEX.itemsize).reshape(nf,j,3,4)
    assert np.all(v['weights'].sum(1)==255) and v['joints'].max()<j
    assert np.isfinite(keys).all() and np.isfinite(v['rest']).all()
    return v,keys,fps

def dance_pose(name,parts,seconds,hit=None):
    """Apply a PKD1 sample to icons.decode parts. A nonnegative hit is time since contact."""
    v,keys,fps=load(name)
    if hit is not None and hit>=0:
        frame=len(keys)-HIT+min(HIT-1,hit*fps)
    elif seconds<0:
        frame=0.
    else:
        frame=1.+(seconds*fps)%(len(keys)-HIT-1)
    a=int(frame);b=a+1
    if a==0:b=0
    if a==len(keys)-HIT-1:b=1
    if b==len(keys):b=a
    m=keys[a]+(frame-a)*(keys[b]-keys[a])
    skin=np.einsum('vjkl,vj->vkl',m[v['joints']],v['weights']/255.)
    out=[]
    start=0
    for orig,f,img,flags in parts:
        vv=orig.copy()
        sub=slice(start,start+len(vv))
        vv[:,:3]=np.einsum('vkl,vl->vk',skin[sub,:,:3],v['rest'][sub,:3])+skin[sub,:,3]
        vv[:,3:6]=unit(np.einsum('vkl,vl->vk',skin[sub,:,:3],v['rest'][sub,3:6]))
        out.append((vv,f,img,flags))
        start+=len(vv)
    assert start==len(v)
    return out

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('drivers',nargs='*')
    ap.add_argument('--verify',action='store_true')
    args=ap.parse_args()
    for name in args.drivers or DRIVERS:
        if not args.verify:bake(name)
        for key in [name,name+'_Low']:
            v,keys,fps=load(key)
            n=sum(len(p[0]) for p in decode(key))
            assert n==len(v) and abs(np.linalg.norm(v['rest'][:,3:],axis=1)-1.).max()<.001
            assert np.allclose(np.linalg.det(keys[:,:,:,:3]),1.,atol=.002)
            assert np.max(abs(ground(v,keys)-keys))<.001
            assert np.ptp(keys[1:-HIT],axis=0).max()>.4
            assert np.ptp(keys[-HIT:],axis=0).max()>.2
            if args.verify:print('OK',key,len(v),len(keys),'frames')
