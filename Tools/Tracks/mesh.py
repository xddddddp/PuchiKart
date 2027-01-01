"""Lectura de las escenas GLB originales. Conserva la jerarquía mundial y devuelve X,Z,Y de glTF."""
import json,struct,zipfile
from pathlib import Path
import numpy as np
import cv2

HERE = Path(__file__).resolve().parent
GAME = HERE.parents[1]
SRC = GAME.parent / 'Modelos(Mapas)'
OUT = GAME / 'Content/Puchi/Tracks'
REPORT = GAME / 'Informes'
FILES = dict(London='london-city.zip',Kalimari='*kalimari*.glb',Turnpike='*turnpike*.glb',Banshee='*banshee*.glb',Meteoro='*tkgcz*.glb',Castle='*castle.glb',Chavoltepec='*chavoltepec*.glb',Canyon='*canyon*.glb',Rocky='*rocky*.glb',Misty='*misty*.glb',Galaxy='super-star*.zip')

def local(n):
    if 'matrix' in n:
        return np.array(n['matrix']).reshape(4,4).T
    x,y,z,w=n.get('rotation',(0,0,0,1))
    m=np.eye(4)
    m[:3,3]=n.get('translation',[0,0,0])
    m[:3,:3]=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+w*y)],
                        [2*(x*y+w*z),1-2*(x*x+z*z),2*(y*z-x*w)],
                        [2*(x*z-w*y),2*(y*z+x*w),1-2*(x*x+y*y)]])*n.get('scale',[1,1,1])
    return m

class Scene:
    def __init__(self,name):
        path=next(SRC.glob(FILES[name]))
        if path.suffix=='.zip':
            with zipfile.ZipFile(path) as z:
                data=z.read('source/traffic_slam_2_map.glb' if name=='London' else 'source/GallaxharsShip.glb')
        else:
            data=path.read_bytes()
        length=struct.unpack_from('<I',data,12)[0]
        self.g=g=json.loads(data[20:20+length])
        self.name=name
        self.mats=[m.get('name',str(i)) for i,m in enumerate(g['materials'])]
        def read(i):
            a=g['accessors'][i]
            b=g['bufferViews'][a['bufferView']]
            dt=np.dtype({5121:'u1',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']])
            s={'VEC3':3,'SCALAR':1,'VEC2':2}[a['type']]
            start=28+length+b.get('byteOffset',0)+a.get('byteOffset',0)
            return np.ndarray((a['count'],s),dt,buffer=data,offset=start,strides=(b.get('byteStride',dt.itemsize*s),dt.itemsize))
        self.prim=[]
        tris,ids,uvs,parts=[],[],[],[]
        def visit(i,m):
            n=g['nodes'][i]
            m=m@local(n)
            if 'mesh' in n:
                for prim in g['meshes'][n['mesh']]['primitives']:
                    attr=prim['attributes']
                    v=read(attr['POSITION'])@m[:3,:3].T+m[:3,3]
                    face=read(prim['indices']).reshape(-1,3) if 'indices' in prim else np.arange(len(v)).reshape(-1,3)
                    uv=read(attr['TEXCOORD_0']) if 'TEXCOORD_0' in attr else np.zeros((len(v),2))
                    t=v[:,[0,2,1]][face]
                    mat=prim['material']
                    parts.append(np.full(len(t),len(self.prim)))
                    self.prim.append((n['name'],mat,t,uv[face]))
                    tris.append(t)
                    ids.append(np.full(len(t),mat))
                    uvs.append(uv[face])
            for c in n.get('children',[]): visit(c,m)
        for i in g['scenes'][g.get('scene',0)]['nodes']: visit(i,np.eye(4))
        self.t=np.concatenate(tris)
        if name=='Meteoro':
            # Convert the near-vertical loop to a banked crossover for the kart chassis.
            self.t[:,:,2]*=.145
            # La nave que cubre la parrilla necesita conservar su altura interior.
            self.t[np.concatenate(ids)==9,:,2]/=.145
        self.uv=np.concatenate(uvs)
        self.id=np.concatenate(ids)
        self.p=np.concatenate(parts)
        self.ctr=self.t.mean(1)
        self.norm=np.cross(self.t[:,1]-self.t[:,0],self.t[:,2]-self.t[:,0])
        self.horizontal=np.abs(self.norm[:,2])>.65*np.linalg.norm(self.norm,axis=1)
    def inspect(self):
        def bbox(t):
            v=t.reshape(-1,3)
            return ' '.join(str(z.round(3)) for z in (v.min(0),v.max(0),np.ptp(v,axis=0),v.mean(0)))
        print(self.name,len(self.t),bbox(self.t))
        for i in np.unique(self.id):
            m=self.id==i
            print(i,self.mats[i],m.sum(),round(abs(self.norm[m,2]).sum()*.5,4),bbox(self.t[m]))

if __name__=='__main__':
    for n in FILES: Scene(n).inspect()
