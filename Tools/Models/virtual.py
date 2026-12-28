"""Virtual skin for source meshes without joints. Work in glTF Y-up axes."""
import numpy as np
from pose import align
from scene import unit

CUSTOM=('Mauricio','Fasu','Puchi','Jenny','Nermal','Harry','Tori','Emanem','Sahur')
VIRTUAL=('Chaves','DonRamon',*CUSTOM)
HEIGHT={'Chaves':1.45,'DonRamon':1.87,'Mauricio':1.16,'Fasu':1.65,'Puchi':1.74,
        'Jenny':1.61,'Nermal':1.13,'Harry':1.32,'Tori':1.68,'Emanem':1.26,'Sahur':1.46}
# Hip, spine, head, 3 joints per arm, 3 joints per leg, left first.
PARENTS=(-1,0,1,1,3,4,1,6,7,0,9,10,0,12,13)
def blend(x):return np.clip(x,0.,1.)

def propagate(pivot,rotation,center):
    q=np.zeros_like(pivot)
    q[0]=center
    for j,p in enumerate(PARENTS[1:],1):
        q[j]=q[p]+rotation[p]@(pivot[j]-pivot[p])
    return q

def bind(s,v,n):
    """Use individual arm, glove, head and garment groups before texture packing."""
    name=s.name
    height=HEIGHT[name]
    low,high=v.min(0),v.max(0)
    center=(low+high)*.5
    center[1]=low[1]
    xyz=(v-center)/(high[1]-low[1])
    if name in ('Chaves','DonRamon'): xyz[:,2]=v[:,2]/(high[1]-low[1])
    if name=='Sahur':
        # The prop shares its vertices with the hand. Compress the protruding
        # handle and bat around the fist, so neither clips the wheel or tires.
        a,b,c=v.T
        # The left foot also extends below the bat, separated by a clear gap.
        bat=(a< -1.78)&(b<4.68)&((a< -2.85)|(b>1.))
        handle=(a< -1.)&(b>5)&(b<7.)&(c< -1.85)&((a< -1.24)|(c< -2.2))
        xyz=(v-[.02,0.,-.71])/(high[1]-low[1])
        # Pin each end to the center of its connection to the fist.
        tip=np.array([-.16,.333,.035])
        grip=np.array([-.125,.40,-.066])
        xyz[bat]=tip+(xyz[bat]-tip)*.23
        xyz[handle]=grip+(xyz[handle]-grip)*.18
    x,y,z=xyz.T
    w=np.zeros((len(v),15))
    if name in CUSTOM:
        node=s.virtual_nodes
    if name=='Mauricio':
        hip,neck=.105,.31
        offset=.10
        arm=[(.131,.306,.083),(.202,.352,.09),(.258,.39,.096)]
        leg=[(.077,hip,.105),(.092,.082,.105),(.113,.055,.117)]
        head=np.isin(node,[2,3])|((node==5)&(y>.35))
    elif name=='Fasu':
        hip,neck=.456,.802
        offset=-.068
        arm=[(.088,.775,-.071),(.132,.607,-.065),(.170,.485,-.06)]
        leg=[(.055,hip,-.068),(.065,.273,-.067),(.082,.054,-.097)]
        head=np.isin(node,[3,4,5,6,10])
    elif name=='Puchi':
        hip,neck=.503,.826
        offset=-.054
        xyz[:,0]-=.014
        arm=[(.098,.79,-.05),(.124,.624,-.018),(.041,.576,.043)]
        leg=[(.047,hip,-.054),(.063,.286,-.054),(.071,.048,-.059)]
        head=node<=6
    elif name=='Sahur':
        hip,neck,offset=.381,.676,0.
        arm=[(.116,.653,-.021),(.151,.539,-.027),(.163,.413,.031)]
        leg=[(.065,hip,0.),(.069,.24,.015),(.071,.057,-.023)]
        head=blend((y-.638)/.052)
    elif name=='Jenny':
        hip,neck,offset=.46,.752,-.013
        arm=[(.092,.708,-.029),(.184,.606,-.031),(.256,.53,.028)]
        leg=[(.055,hip,offset),(.058,.24,-.01),(.067,.054,-.018)]
        head=np.maximum((node==2)|((node==4)&(y>.705)),blend((y-.723)/.061))
    elif name=='Nermal':
        hip,neck,offset=.302,.53,-.059
        arm=[(.162,.461,-.061),(.31,.461,-.061),(.416,.461,-.061)]
        leg=[(.117,hip,offset),(.117,.201,-.061),(.117,.138,-.069)]
        head=np.maximum(np.isin(node,[1,2,5,6]),
                        blend((y-.473)/.066)*blend((.345-np.abs(x))/.061))
    elif name=='Harry':
        hip,neck,offset=.248,.594,-.097
        arm=[(.066,.513,-.126),(.223,.495,-.125),(.346,.477,-.117)]
        leg=[(.071,hip,-.08),(.072,.164,-.081),(.073,.084,-.081)]
        head=np.maximum(np.isin(node,[5,6]),blend((y-.542)/.066)*blend((.27-np.abs(x))/.05))
    elif name=='Tori':
        hip,neck,offset=.478,.816,.004
        arm=[(.082,.781,-.008),(.208,.71,-.002),(.297,.645,.027)]
        leg=[(.051,hip,.004),(.078,.279,-.009),(.106,.096,-.018)]
        # Hair, face and lashes follow the same joint even below the shoulders.
        head=np.maximum(np.isin(node,[12,14,16,32,34,36,38]),blend((y-.8)/.036))
    elif name=='Emanem':
        hip,neck,offset=.393,.64,-.10
        arm=[(.267,.669,offset),(.433,.668,offset),(.605,.667,offset)]
        leg=[(.127,hip,offset),(.132,.273,offset),(.137,.137,offset)]
        # A single rigid shell carries both the face and the separate eyes.
        head=np.isin(node,[3,4])
    else:
        hip,neck,offset=(.315,.663,.007) if name=='Chaves' else (.475,.744,-.037)
        arm=[(.095,neck-.044,0.),(.222,neck-.119,.011),(.298,neck-.161,.035)]
        leg=[(.062,hip,offset),(.07,.16 if name=='Chaves' else .31,.025),(.074,.05,.01)]
        head=blend((y-neck+.019)/.055)
    pivots=[[0.,hip,offset],[0.,hip+(neck-hip)*.36,offset],[0.,neck,offset]]
    for limb in (arm,leg):
        for sign in (1,-1):
            pivots.extend([[a*sign,b,c] for a,b,c in limb])
    if name=='Puchi':
        pivots[6:9]=[[-.12,.797,-.052],[-.158,.744,.054],[-.105,.822,.111]]
    pivots=np.asarray(pivots)
    w[:,2]=head
    for j,side in enumerate([1,-1]):
        a=3+3*j
        l=9+3*j
        if name=='Mauricio':
            strength=(node==6)*blend((side*x-.132)/.046)
            elbow=blend((side*x-.175)/.05)
            wrist=blend((side*x-.237)/.044)
            foot=(node==7)*1.
        elif name=='Fasu':
            cloth=(np.isin(node,[8,9]))*blend((side*x-.092)/.053)*blend((y-.453)/.044)
            strength=np.maximum(cloth,(node==7)*(x*side>0)|(node==11)*(side<0))
            elbow=blend((.650-y)/.081)
            wrist=blend((.51-y)/.046)
            wrist[node==11]=1.
            foot=blend((hip+.030-y)/.087)
        elif name=='Puchi':
            sleeve=np.isin(node,[15,16,17])*(side*x>0)
            strength=sleeve*blend((side*x-.074)/.043)+np.isin(node,[9,10] if side>0 else [7,8])
            if side>0:
                elbow=blend((.658-y)/.079)
                wrist=blend((.587-y)/.040)
            else:
                elbow=blend((z-.02)/.067)
                wrist=blend((y-.801)/.05)
            foot=blend((hip+.006-y)/.063)
        elif name=='Sahur':
            strength=blend((side*x-.105)/.023)*blend((.688-y)/.038)*blend((y-.272)/.033)
            elbow=blend((.570-y)/.058)
            wrist=blend((.444-y)/.05)
            if side<0:
                strength=np.maximum(strength,blend((-x-.098)/.014)*blend((.422-y)/.032)*blend((y-.292)/.044))
                grip_ring=blend((-x-.092)/.014)*blend((-z-.029)/.026)*blend((.46-y)/.039)
                strength=np.maximum(strength,grip_ring)
                wrist=np.maximum(wrist,grip_ring)
                strength[bat|handle]=1.
                wrist[bat|handle]=1.
            foot=blend((hip-.004-y)/.035)
        elif name=='Jenny':
            strength=blend((side*x-.079)/.048)*blend((y-.404)/.05)*blend((.736-y)/.043)
            elbow=blend((side*x-.163)/.045)
            wrist=blend((side*x-.229)/.048)
            # A continuous skirt shares the upper leg pivot across its centre.
            foot=blend((hip+.019-y)/.082)
        elif name=='Nermal':
            arm_band=blend((y-.347)/.055)*blend((.512-y)/.047)*blend((.048-z)/.06)
            strength=(node==4)*blend((side*x-.159)/.085)*np.maximum(arm_band,blend((side*x-.277)/.028))
            elbow=blend((side*x-.277)/.065)
            wrist=blend((side*x-.38)/.062)
            foot=(node==3)*1.
        elif name=='Harry':
            arm_band=blend((y-.414)/.045)*blend((.56-y)/.032)
            strength=(node==3)*blend((side*x-.049)/.057)*np.maximum(arm_band,blend((side*x-.28)/.04))
            elbow=blend((side*x-.194)/.06)
            wrist=blend((side*x-.32)/.047)
            foot=(node==2)*1.
        elif name=='Tori':
            sleeve=(node==30)*blend((side*x-.063)/.052)*blend((y-.637)/.046)
            strength=np.maximum(sleeve,np.isin(node,[8,18])&(side*x>0))
            elbow=blend((side*x-.18)/.053)
            wrist=blend((side*x-.277)/.04)
            # Carry the continuous skirt along with the thighs while bending.
            foot=blend((hip+.035-y)/.075)
        elif name=='Emanem':
            # The export groups gloves with shoes and arms with legs.
            limb=np.isin(node,[2,5])
            strength=limb*(y>.55)*blend((side*x-.205)/.08)
            elbow=blend((side*x-.395)/.075)
            wrist=blend((side*x-.558)/.047)
            foot=limb*(y<.55)*blend((.445-y)/.082)
        else:
            strength=blend(np.minimum.reduce([(side*x-.085)/.055,(y-.375)/.04,(neck+.026-y)/.04]))
            elbow=blend((side*x-.176)/.079);wrist=blend((side*x-.280)/.045)
            foot=blend((hip+.045-y)/.062)
        strength=np.minimum(strength,1.-w[:,2])
        w[:,a]=strength*(1.-elbow);w[:,a+1]=strength*elbow*(1.-wrist);w[:,a+2]=strength*elbow*wrist
        knee=blend((pivots[l+1,1]+.035-y)/.07)
        ankle=blend((pivots[l+2,1]+.023-y)/.045)
        if name=='Mauricio':ankle=np.ones_like(y);knee=ankle
        amount=foot*blend((side*x+.022)/.044)*(1.-strength)
        if name in ('Nermal','Harry','Emanem'):
            # Keep each toe on its own side and the whole paw below the ankle.
            amount=foot*(side*x>0)
            ankle=blend((pivots[l+2,1]+.024-y)/.034)
            if name=='Emanem':
                ankle[node==2]=1.
        w[:,l]=amount*(1.-knee)
        w[:,l+1]=amount*knee*(1.-ankle)
        w[:,l+2]=amount*knee*ankle
    rem=blend(1.-w.sum(1))
    w[:,1]=rem*blend((y-hip-.017)/(.55*(neck-hip)))
    w[:,0]=rem-w[:,1]
    w/=w.sum(1)[:,None]
    if name=='Sahur':
        # The single organic mesh merges the shoulders, fists and prop. Diffuse
        # across UV seams so those shared edges never tear in a strong gesture.
        face=s.acc(next(iter(s.pieces()))[2]['indices']).reshape(-1,3)
        unique,index=np.unique(v.round(4),axis=0,return_inverse=True)
        index=index.ravel()
        src=index[face].ravel()
        dst=index[np.roll(face,1,axis=1)].ravel()
        counts=np.bincount(src,minlength=len(unique))
        weights=np.empty((len(unique),15))
        weights[index]=w
        for _ in range(8):
            average=np.stack([np.bincount(src,weights[dst,k],minlength=len(unique)) for k in range(15)],axis=1)
            weights=(weights*2+average)/(counts[:,None]+2)
        w=weights[index]
        # A narrow strip on the source mesh joins palm to hip. Separate its
        # two boundary loops and close both cuts so the wrist can turn freely.
        palm=w[:,6:9].sum(1)>.5
        low=v[face,1].max(1)<7.
        seam=low & palm[face].any(1) & ~palm[face].all(1)
        caps=[]
        for side in (False,True):
            mixed=face[seam]
            edges=mixed[(palm[mixed]==side).sum(1)==2]
            edges=edges[palm[edges]==side].reshape(-1,2)
            link={}
            for left,right in edges:
                link.setdefault(index[left],[]).append(right)
                link.setdefault(index[right],[]).append(left)
            assert all(len(adj)==2 for adj in link.values())
            chain=[edges[0,0],edges[0,1]]
            while len(chain)<len(link):
                chain.append(next(q for q in link[index[chain[-1]]] if index[q]!=index[chain[-2]]))
            caps.extend((chain[0],a,b) for a,b in zip(chain[1:-1],chain[2:]))
        s.sahur_faces=np.vstack([face[~seam],caps]).astype(np.int32)
        palm_ring=(v[:,1]<6.8)&(v[:,1]>4.)&(v[:,0]<-1.)
        w[palm_ring&~palm,6:9]=0
        w[palm_ring&palm,:6]=0
        w[palm_ring&palm,9:]=0
        w/=w.sum(1)[:,None]
    return xyz*height,n.copy(),pivots*height,w

def seated(s,v,n):
    xyz,nor,p,w=bind(s,v,n)
    mat=np.tile(np.eye(3),(15,1,1))
    for j,side in enumerate([1,-1]):
        a=3+3*j
        l=9+3*j
        upper,forearm=[side*.28,-.76,.73],[-side*.16,.11,1]
        thigh=[side*.12,.20,1.]
        if s.name=='Sahur':
            upper,forearm=[side*.30,-.80,.92],[-side*.12,.11,1.]
            thigh=[side*.19,.17,1.]
        if s.name=='Harry':
            # His shoulders sit well below the wheel and the paws are broad.
            upper,forearm=[side*.46,-.45,1.],[side*.08,.29,1.]
        elif s.name=='Tori':
            upper,forearm=[side*.28,-.69,.9],[-side*.1,.11,1.]
        elif s.name=='Emanem':
            upper,forearm=[side*.23,-.80,1.],[-side*.50,.29,1.]
            thigh=[side*.68,.14,1.]
        for k,target in [(a,upper),(a+1,forearm),
                         (l,thigh),(l+1,[0,-.73,.63])]:
            mat[k]=align(p[k+1]-p[k],target)
        mat[a+2]=mat[a+1]
        if s.name=='Emanem':
            # Keep the broad shoes outside the bike fairing.
            mat[l+1]=align(p[l+2]-p[l+1],[side*.48,-.83,.54])
            mat[l+2]=align([0.,0.,1.],[side*.2,-.24,1.])
            mat[a+2]=align([side,0.,0.],[-side*.31,-.14,1.])
        if s.name=='Mauricio':
            mat[a+1]=align(p[a+2]-p[a+1],[0.,-.12,1.])
            mat[a+2]=mat[a+1]
        if s.name=='Puchi' and j==1:
            mat[a+2]=align([.036,.099,.018],[-side*.06,.0,1])
    q=propagate(p,mat,np.zeros(3))
    out=np.zeros_like(xyz)
    normals=np.zeros_like(nor)
    for j in range(15):
        sel=w[:,j]>0
        out[sel]+=w[sel,j,None]*((xyz[sel]-p[j])@mat[j].T+q[j])
        normals[sel]+=w[sel,j,None]*(nor[sel]@mat[j].T)
    if s.name=='Mauricio':
        out[:,2]+=.055
        q[:,2]+=.055
    if s.name!='Mauricio':
        out[:,1]=np.maximum(out[:,1],-.035)+np.minimum(out[:,1]+.035,0)*.62
    s.virtual_seat=q
    s.virtual_weights=w
    return out,unit(normals)
