"""Seal the cut edges of the mountain without placing triangles inside the racing lane."""
import numpy as np

def repairs(root,parts):
    p=np.loadtxt(root/'Rocky.csv',delimiter=',')
    t=np.roll(p,-1,axis=0)-np.roll(p,1,axis=0)
    n=t[:,[1,0]]*[-1,1]
    n/=np.linalg.norm(n,axis=1,keepdims=True)
    # Restore the UVs and elevations of clipped rocks. Project onto the outside
    # of the guardrail if a point would enter the racing corridor.
    for key,v,faces in parts:
        if not len(faces):continue
        a=v[faces].copy()
        a=a[np.linalg.norm(np.cross(a[:,1,:3]-a[:,0,:3],a[:,2,:3]-a[:,0,:3]),axis=1)>1.e-6]
        center=a[:,:,:3].mean(axis=1)
        ids=np.concatenate([((q[:,None,:]-p[None,:,:3])**2).sum(2).argmin(1) for q in np.array_split(center,12)])
        lat=((a[:,:,:2]-p[ids,None,:2])*n[ids,None,:]).sum(2)
        z=(a[:,:,2]-p[ids,None,2])
        for sign in (-1,1):
            # Do not extrude triangles spanning the whole roadway.
            ok=(lat.mean(1)*sign>2.4)&(z.max(1)>.18)
            if not ok.any():continue
            b=a[ok].copy()
            shift=np.maximum(p[ids[ok],None,3]+.32-lat[ok]*sign,0.)
            b[:,:,:2]+=sign*n[ids[ok],None,:]*shift[:,:,None]
            yield key,(b.reshape(-1,12),np.arange(3*len(b),dtype='i').reshape(-1,3))
    # Continuous dark stone shoulders below the deck conceal small seams.
    rng=np.random.default_rng(56)
    for sign in (-1,1):
        vv=[];ff=[]
        for k,(offset,z) in enumerate([(-.16,-.05),(.48,-.35),(2.0,-2.8),(3.8,-8.)]):
            col=np.array([.065,.071,.089])*(1.-.18*k)*rng.uniform(.65,1,(len(p),1))
            xyz=np.c_[p[:,:2]+n*sign*(p[:,3:]+offset),p[:,2]+z]
            vv.append(np.c_[xyz,sign*.8*n,np.full(len(p),.6),np.zeros((len(p),2)),col,np.ones(len(p))])
            if k:
                j=np.arange(len(p))+(k-1)*len(p);b=np.roll(j,-1)
                ff.extend([np.c_[j,b,j+len(p)],np.c_[b,b+len(p),j+len(p)]])
        yield (-1,0),(np.vstack(vv),np.vstack(ff).astype('i'))
