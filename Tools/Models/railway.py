"""Supplementary geometry in metres for the supplied Kalimari and Dr14 meshes."""
import numpy as np

UP=np.array([0.,0.,1.])
RADIUS,HALF=88.7406,95.4681
CROSSINGS=((377.21694581,133.57620559),(631.62813516,804.86820974))

def axis(distance):
    """Clockwise railway centreline in X,Y. Third coordinate is tangent angle."""
    length=np.pi*RADIUS
    s=distance%(4*HALF+2*length)
    if s<length:
        a=s/RADIUS
        return -RADIUS*np.cos(a),-HALF-RADIUS*np.sin(a),a-np.pi/2
    if s<length+2*HALF:
        return RADIUS,s-length-HALF,np.pi/2
    if s<2*length+2*HALF:
        a=(s-length-2*HALF)/RADIUS
        return RADIUS*np.cos(a),HALF+RADIUS*np.sin(a),a+np.pi/2
    return -RADIUS,2*length+3*HALF-s,-np.pi/2

class Batch:
    def __init__(self):
        self.verts=[]
        self.faces=[]
    def polygon(self,pts,n,rgb):
        i=len(self.verts)
        self.verts.extend([*p,*n,0.,0.,*rgb,1.] for p in pts)
        self.faces.extend((i,i+j,i+j+1) for j in range(1,len(pts)-1))
    def plate(self,c,u,v,n,rgb):
        self.polygon([c-u-v,c+u-v,c+u+v,c-u+v],n,rgb)
    def disc(self,c,tangent,n,radius,rgb):
        self.polygon([c+radius*(np.cos(a)*tangent+np.sin(a)*UP)
                      for a in np.arange(16)*np.pi/8],n,rgb)
    def data(self):
        return np.array(self.verts),np.array(self.faces,dtype=np.int32)

def train_lenses():
    lights=Batch()
    for sign,x in [(1,8.108),(-1,-7.56)]:
        normal=np.array([sign,0,0])
        right=np.array([0.,1.,0.])
        color=[1.,.8,.48] if sign>0 else [1.,.018,.003]
        lights.disc(np.array([x,0.,4.38]),right,normal,.171,color)
        for side in (-1,1):
            lights.disc(np.array([x,.975*side,4.33]),right,normal,.092,color)
    return lights.data()

def apron(road,station):
    # Connect the synthetic driving strip to the sand below the cambered
    # original, with the vertical offsets used by SurfaceMap::Query.
    f=np.roll(road,-1,0)[:,:2]-np.roll(road,1,0)[:,:2]
    f/=np.linalg.norm(f,axis=1,keepdims=True)
    right=np.column_stack((-f[:,1],f[:,0],np.zeros(len(f))))
    distance=np.minimum.reduce([abs(station-a) for a,_ in CROSSINGS])
    n=len(road)
    vertices,faces=[],[]
    for side in (-1,1):
        # Outer skirt disappears below the source mesh, without a bare gap.
        for width,z in [(0.,.089),(.67,.078),(1.35,.06),(5.2,.06),(8.8,-3.4)]:
            p=road[:,:3]+right*side*(road[:,3:]+width)+UP*z
            fade=np.clip((distance-9.)/11.,0,1)
            p[:,2]-=(1.-fade)*.13
            base=n*len(vertices)
            vertices.append(np.column_stack([p,np.broadcast_to(UP,p.shape),p[:,:2]*.21,
                             np.broadcast_to([.83,.77,.72,1],(n,4))]))
            if width==0:continue
            i=np.arange(n)+base
            j=np.roll(i,-1)
            faces.extend([np.column_stack((i,j,i-n)),np.column_stack((i-n,j,j-n))])
    return np.vstack(vertices),np.vstack(faces).astype(np.int32)

def junctions(groups,folder):
    road=np.loadtxt(folder/'Kalimari.csv',delimiter=',')
    station=np.r_[0,np.cumsum(np.linalg.norm(np.roll(road,-1,0)[:,:3]-road[:,:3],axis=1))]
    def point(d):
        return np.array([np.interp(d,station,np.r_[v,v[0]]) for v in road[:,:3].T])
    # Texture 0 in the GLB is kd_sand01. Retain the native dune pattern.
    groups[(0,0)].append(apron(road,station[:-1]))
    steel,glow=Batch(),Batch()
    for crossing,rail in CROSSINGS:
        def track(delta,side=0,height=0):
            x,y,a=axis(rail+delta)
            u=np.clip((abs(delta)-14.)/12.,0.,1.)
            return np.array([x-side*np.sin(a),y+side*np.cos(a),78.3+height-.224*u*u*(3.-2.*u)])
        # Both running rails follow the oval. A short panel ramps down to
        # the original trackbed past the pavement to avoid a missing rail.
        for s in np.arange(-25,25,.5):
            steel.polygon([track(s,-2.20,-.035),track(s,2.20,-.035),
                           track(s+.5,2.20,-.035),track(s+.5,-2.20,-.035)],UP,[.056,.036,.018])
            for side in (-1,1):
                a=1.125*side
                steel.polygon([track(s,a-.083),track(s,a+.083),
                               track(s+.5,a+.083),track(s+.5,a-.083)],UP,[.79,.76,.68])
            if s==int(s):
                steel.polygon([track(s,-1.86,-.02),track(s,1.86,-.02),
                               track(s+.37,1.86,-.02),track(s+.37,-1.86,-.02)],UP,[.25,.133,.058])

        # Facing the approach, all four fixtures use the same offsets as
        # the runtime red lamps: 16 m before the train, 8.3 m off centre.
        signal=crossing-16.
        forward=point(signal+2.8)-point(signal-2.8)
        forward[2]=0
        forward/=np.linalg.norm(forward)
        across=np.cross(UP,forward)
        for side in (-1,1):
            p=point(signal)+across*(8.3*side)
            for tangent,normal in [(across,forward),(forward,-across),(-across,-forward),(-forward,across)]:
                steel.plate(p+UP*1.61+normal*.095,tangent*.095,UP*2.11,normal,[.33,.37,.4])
            face=p+UP*2.44-forward*.128
            steel.plate(face,across*.636,UP*.355,-forward,[.014,.016,.023])
            for lens in [-1,1]:
                lamp=face+across*.31*lens
                steel.disc(lamp-.012*forward,across,-forward,.264,[.22,.24,.27])
                steel.disc(lamp-.022*forward,across,-forward,.217,[.080,.003,.002])
                steel.plate(lamp+UP*.263-forward*.109,across*.26,forward*.13,UP,[.19,.20,.22])
            for way in (-1,1):
                u=.775*across+way*.632*UP
                v=.632*across-way*.775*UP
                c=p+UP*3.67-forward*(.185+.016*way)
                glow.plate(c,u*1.19,v*.134,-forward,[.70,.63,.48])
                for end in (-1,1):
                    glow.plate(c+u*.91*end-forward*.008,u*.18,v*.135,-forward,[.93,.065,.003])
            for step in range(4):
                glow.plate(p+UP*(.35+step*.5)-forward*.11,across*.105,UP*.112,-forward,[.84,.33,.013])
    groups[(-1,0)].append(steel.data())
    groups[(-1,2)].append(glow.data())
