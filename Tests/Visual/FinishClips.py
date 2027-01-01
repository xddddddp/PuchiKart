"""Check bank layout without dependencies, or skin all 25,024 poses with --skin."""
from array import array
from pathlib import Path
import argparse
import math
import struct
import sys


def require(ok, msg):
    if not ok:
        raise ValueError(msg)


def verify(root, skin=False):
    folder=Path(root)/'Content/Puchi'
    models=folder/'Models'
    finish=folder/'Finish'
    pilots={p.stem for p in models.glob('*.pkd') if not p.stem.endswith('_Low')}
    require(pilots and pilots=={p.stem for p in finish.glob('*.pkd')},'Missing or unexpected finish banks')
    if skin:
        sys.path.insert(0,str(Path(root)/'Tools/Models'))
        from dance import load,ground
        import numpy as np
    worst=0.
    for who in sorted(pilots):
        blob=(finish/(who+'.pkd')).read_bytes()
        magic,n,fps,a,b,c,hi,lo=struct.unpack_from('<4s7I',blob)
        count=a+b+c
        require((magic,n,fps,a,b,c)==(b'PKD2',15,24,194,155,195),who+' clip layout')
        require(len(blob)==32+(n*48+8)*count,who+' bank size')
        vals=array('f',blob[32:])
        if sys.byteorder=='big':
            vals.byteswap()
        require(all(map(math.isfinite,vals)),who+' invalid motion')
        require(0<=min(vals[-count:]) and max(vals[-count:])<.211,who+' jump range')
        for suffix,vertices in (('',hi),('_Low',lo)):
            key=who+suffix
            with (models/(key+'.pkd')).open('rb') as src:
                tag,v,joints,_,rate=struct.unpack('<4sIIII',src.read(20))
            require((tag,v,joints,rate)==(b'PKD1',vertices,n,fps),key+' rig pairing')
            if not skin:
                continue
            poses=np.frombuffer(blob,'<f4',count*n*12,offset=32).reshape(count,n,3,4).copy()
            adjustment,jumps=np.frombuffer(blob,'<f4',2*count,offset=len(blob)-8*count).reshape(2,count)
            if suffix:
                poses[:,:,2,3]+=adjustment[:,None]
            rest,base,_=load(key)
            require(np.allclose(np.linalg.det(poses[:,:,:,:3]),1.,atol=.002),key+' rotation')
            require(np.ptp(base[-18:],axis=0).max()>.2,key+' missing reaction')
            for dance in np.split(poses,[a,a+b]):
                require(np.ptp(dance,axis=0).max()>.5,key+' static')
                gap=dance[0,:,:,:3]@dance[-1,:,:,:3].swapaxes(1,2)
                require(np.min(np.trace(gap,axis1=1,axis2=2))>2.75,key+' discontinuous loop')
            support=poses[:,0,2,3]-ground(rest,poses)[:,0,2,3]
            err=float(np.max(np.abs(support-jumps)))
            require(err<.0001,key+' floor')
            worst=max(worst,err)
    print('PASS: %d PKD2 banks, 3 new dances x %d rigs, 544 samples per bank at 24 Hz' %
          (len(pilots),2*len(pilots)))
    if skin:
        print('PASS: %d skinned poses, loop closure, rotations, reaction, largest ground error %.6f m' %
              (len(pilots)*2*544,worst))


if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('--skin',action='store_true')
    verify(Path(__file__).resolve().parents[2],skin=ap.parse_args().skin)
