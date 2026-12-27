"""Bake seated poses into the submitted skins, retaining the artist's vertex weights."""
import numpy as np
from scene import unit

# Hip, left/right upper arm, left/right thigh, height before bending (metres).
CHAINS = {
    'Barriga':(15,38,66,16,25,1.30), 'Chilindrina':(9,17,37,56,61,1.53),
    'Diego':(2,16,8,19,11,1.79), 'Florinda':(15,33,56,17,22,1.80),
    'Jaimito':(12,20,36,51,56,1.44), 'Jirafales':(15,34,54,17,22,1.93),
    'Asuka':(9,17,25,32,37,1.96), 'Nono':(26,37,65,98,106,1.20),
    'Alex':(93,14,62,71,76,1.30)
}

def rotate_x(angle):
    a = np.deg2rad(angle)
    return np.array([[1,0,0],[0,np.cos(a),-np.sin(a)],[0,np.sin(a),np.cos(a)]])

def align(v,t):
    v,t = unit(np.array(v)), unit(np.array(t))
    x,y,z = np.cross(v,t)
    skew = np.array([[0,-z,y],[z,0,-x],[-y,x,0]])
    return np.eye(3)+skew+(skew@skew)/max(1.e-8,1+v@t)

def pose(s):
    """Solve two-link limbs in world space, then bake using inverse bind matrices."""
    name = s.name
    if name not in CHAINS and name not in ('Burro','Donkey'):
        return
    src = {j:mm.copy() for j,mm in s.world.items()}
    at = lambda j: s.world[j][:3,3]
    def affect(ids,pivot,rot):
        xf = np.eye(4)
        xf[:3,:3] = rot
        xf[:3,3] = pivot-rot@pivot
        for j in ids:
            s.world[j] = xf @ s.world[j]
    def subtree(j):
        yield j
        for c in s.nodes[j].get('children',[]):
            yield from subtree(c)
    def aim(i,k,target):
        affect(subtree(i),at(i),align(at(k)-at(i),target))
    def reset(i):
        rot = src[i][:3,:3] @ np.linalg.inv(s.world[i][:3,:3])
        affect(subtree(i),at(i),rot)
    if name in CHAINS:
        h,arm1,arm2,leg1,leg2,_ = CHAINS[name]
        s.hip = at(h).copy()
        step = -1 if name=='Alex' else 1
        for sign,arm,leg in [(1,arm1,leg1),(-1,arm2,leg2)]:
            elbow = arm+step
            wrist = arm+step*2
            bulky = name in ('Barriga','Nono','Jaimito')
            long_arms = name in ('Jirafales','Asuka','Diego','Florinda')
            aim(arm,elbow,[sign*(0.15 if bulky else 0.35),-0.91 if long_arms else -0.66,0.57])
            before = s.world[elbow].copy()
            aim(elbow,wrist,[sign*(-0.48 if bulky else -0.22),0.10 if long_arms else -0.12,1.])
            if name=='Florinda':
                # Her forearm twist branch is a sibling of the elbow.
                delta = s.world[elbow]@np.linalg.inv(before)
                for k in subtree(52 if sign>0 else 75):
                    s.world[k] = delta@s.world[k]
            knee = leg+step
            foot = leg+2*step
            aim(leg,knee,[sign*0.15,0.24,1.])
            aim(knee,foot,[sign*0.02,-0.78,0.61])
            reset(foot)
        if name=='Alex':
            affect(subtree(91),at(91),rotate_x(-32))
            affect(subtree(86),at(86),rotate_x(80))
        return
    # The two quadrupeds use different rigs. Fold the spine upward while keeping
    # the head level. Forelegs turn toward the steering wheel, hind feet forward.
    if name=='Burro':
        s.hip = at(83).copy()
        affect(subtree(77),at(77),rotate_x(-61))
        affect(subtree(59),at(59),rotate_x(55))
        for j in (73,66):
            aim(j,j-1,[0,-.8,.36])
            aim(j-1,j-2,[0,-.45,.9])
            aim(j-2,j-3,[0,.18,1])
        for j in (13,82):
            aim(j,j-1,[0,.12,1])
            aim(j-1,j-2,[0,-.42,1])
            aim(j-2,j-3,[0,-.98,.20])
    else:
        s.hip = at(36).copy()
        legs = [15,16,22,23,27,28,31,32,39,40,43,44,47,48]
        head = [8,9,10,11,19,20,21,26,35]
        paws = [17,18,24,25,29,30,33,34,41,42,45,46,49,50]
        affect([37,38]+head+paws,at(37),rotate_x(-62))
        affect(head,at(35),rotate_x(56))
        affect(paws,at(17),rotate_x(28))
        affect(paws[2:8]+paws[-2:],at(41),rotate_x(-47))
        affect(legs,at(15),rotate_x(-84))
        affect(legs[2:8]+legs[-2:],at(39),rotate_x(54))

def bend_unrigged(name,v,n):
    """Soft blend between hand-placed virtual bones for the two meshes without skins."""
    chaves = name=='Chaves'
    v = v.copy()
    v[:,1] -= v[:,1].min()
    v /= np.ptp(v[:,1])
    hip,knee,shoulder = (.315,.16,.618) if chaves else (.475,.31,.70)
    center_z = .007 if chaves else -.037
    pos,nor = v.copy(),n.copy()
    def mix(mask,pivot,target,rot):
        w = np.clip(mask,0,1)[:,None]
        pos[:] += w*((v-pivot)@rot.T+target-pos)
        nor[:] += w*(n@rot.T-nor)
    p = np.array([0,hip,center_z])
    q = np.array([0,knee,.025])
    r = align(q-p,[0,.18,1])
    mix((hip+.045-v[:,1])/.062,p,p,r)
    mix((knee+.015-v[:,1])/.030,q,(q-p)@r.T+p,rotate_x(-49 if not chaves else -29))
    for side in [1,-1]:
        sh = np.array([.095*side,shoulder,0])
        el = np.array([.222*side,shoulder-.075,.011])
        mask = np.minimum((v[:,0]*side-.085)/.055,np.minimum((v[:,1]-.375)/.04,(shoulder+.070-v[:,1])/.04))
        r = align(el-sh,[side*.3,-.68,.74])
        mix(mask,sh,sh,r)
        r2 = align([side*.13,-.095,.07],[0,-.12,1])
        mix(np.minimum(mask,(side*v[:,0]-.195)/.059),el,(el-sh)@r.T+sh,r2)
    return (pos-p)*(1.45 if chaves else 1.87),unit(nor)
