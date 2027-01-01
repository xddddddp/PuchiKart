"""Close the west quay with an original steel viaduct. Units are metres."""
import numpy as np
from railway import Batch, UP


def viaduct(groups,folder):
    road=np.loadtxt(folder/'London.csv',delimiter=',')
    d=np.r_[0,np.cumsum(np.linalg.norm(np.diff(road[:,:3],axis=0),axis=1))]
    steel,glow=Batch(),Batch()
    navy=(.058,.114,.147)
    blue=(.15,.23,.31)
    concrete=(.32,.31,.29)
    brass=(.64,.32,.083)
    def center(s):
        return np.array([np.interp(s,d,v) for v in road[:,:3].T])
    def frame(s):
        t=center(s+.45)-center(s-.45)
        t[2]=0
        t/=np.linalg.norm(t)
        return t,np.array([-t[1],t[0],0.])
    def at(s,offset,z):
        return center(s)+frame(s)[1]*offset+z*UP
    def beam(a,b,w,h,color,mesh=steel):
        along=b-a
        n=along/np.linalg.norm(along)
        ref=UP if abs(n[2])<.95 else np.array([1.,0.,0.])
        right=np.cross(n,ref)
        right/=np.linalg.norm(right)
        up=np.cross(right,n)
        v=right*w*.5
        u=up*h*.5
        mid=(a+b)*.5
        for sign in (-1.,1.):
            mesh.plate(mid+sign*v,along*.5,u,right*sign,color)
            mesh.plate(mid+sign*u,along*.5,v,up*sign,color)
            mesh.plate(mid+along*.5*sign,u,v,n*sign,color)

    # A road slab, two girders and the stone foundations sit below the
    # playable surface. The procedural road owns its paint and guard rails.
    for s in range(1090,1222,2):
        for lateral in (-1,1):
            x=lateral*8.12
            steel.polygon([at(s,0,-.17),at(s,x,-.17),at(s+2,x,-.17),at(s+2,0,-.17)],UP,concrete)
            beam(at(s,x,-.59),at(s+2,x,-.59),.44,.86,blue)
            if s%6==0:
                beam(at(s,lateral*8.,.12),at(s,lateral*8.,.57),.16,.12,brass,glow)
    for s in (1116,1156,1196):
        for sign in (-1,1):
            beam(at(s,sign*5.8,-.83),at(s,sign*5.8,-13),2.6,3.3,concrete)
        beam(at(s,-8.15,-.93),at(s,8.15,-.93),4.,.86,concrete)
    # Riveted blue trusses. Clear space overhead so that orbit cameras,
    # rain and headlamps remain continuous over this crossing.
    for sign in (-1,1):
        x=sign*8.55
        for s in range(1096,1216,8):
            h0=1.04+2.85*np.sin(np.pi*(s-1096.)/120)
            h1=1.04+2.85*np.sin(np.pi*(s+8-1096.)/120)
            beam(at(s,x,h0),at(s+8,x,h1),.30,.32,blue)
            beam(at(s,x,-.39),at(s+8,x,-.39),.32,.37,navy)
            beam(at(s,x,-.59),at(s,x,h0),.29,.27,navy)
            beam(at(s,x,-.31),at(s+8,x,h1),.12,.12,blue)
            if s%16==8:
                beam(at(s,x,h0),at(s,x,h0+.26),.26,.28,(.16,.73,1.),glow)
        beam(at(1216,x,-.59),at(1216,x,1.04),.29,.27,navy)

    groups[(-1,0)].append(steel.data())
    groups[(-1,2)].append(glow.data())
