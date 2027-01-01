"""London export checks and lamp heights measured against the supplied scene."""
from types import SimpleNamespace
import csv
import numpy as np
from mesh import Scene, OUT, GAME
from sample import SCALES, Surface, normal
from shortcut import arc
from clearance import prisms, overlap
from pkm import loadpkm

def poses(road,station):
    """Same tangent sampling as Race::PrepareTrack, including seam wrapping."""
    d=arc(road)
    def sample(t):
        return np.stack([np.interp(t % d[-1],d,np.r_[c,c[0]]) for c in road.T],axis=-1)
    heading=sample(d+2.8)-sample(d-2.8)
    yaw=np.interp(station,d,np.unwrap(np.arctan2(heading[:,1],heading[:,0])))
    return sample(station),np.stack([-np.sin(yaw),np.cos(yaw)],axis=-1)

def lamps(scene,road,edges):
    # Adjust the imported streetlight feet, independently of kart suspension,
    # to the actual pavement under the pole. Some curbs are 30 cm higher.
    d=arc(road)
    s=np.arange(0.,d[-1]-12.,33.)
    q,n=poses(road,s)
    k=(s//4).astype(int)
    side=np.where(np.arange(len(s))%2==0,1,-1)
    guard=edges[k,4]&np.where(side>0,2,1)
    width=np.where(side>0,2,0)
    a=edges[k,width]; b=edges[(k+1)%len(edges),width]
    w=np.where(guard>0,0.,.25*(a+(b-a)*(s/4.-k)))
    q[:,:2]+=n*(side*(q[:,3]+w+1.65))[:,None]
    street=Surface(scene.t[(scene.id==12)&scene.horizontal]*SCALES['London'])
    height=street.query(q[:,:3])-q[:,2]-.158
    # The custom viaduct and unsupported sidewalks have no free-standing poles.
    return np.where(np.isfinite(height)&(abs(height)<1.25),height,-999.)

def check():
    from surfaces import shoulders,SKIP,wall_clearance
    scene=Scene('London')
    road=np.loadtxt(OUT/'London.csv',delimiter=',')
    d=arc(road)
    profile=shoulders(scene,road)
    assert np.allclose(road[:,3],7.8)
    assert not np.isin(scene.id[SKIP['London']],[0,2,4,6,8,10,18]).any()
    geometry=np.vstack(loadpkm('London',False)[1])
    for i,j,t,he,hw in prisms(SimpleNamespace(t=geometry),road,1):
        hit=overlap(t,he+.1,hw+.02,.11,3.)
        assert not hit.any(),(d[i[hit]],geometry[j[hit]])
    station=np.arange(0.,d[-1],.25)
    q,n=poses(road,station)
    k=(station//4).astype(int)
    ix=(k+1)%len(profile)
    f=(station-k*4.)/(np.where(ix==0,d[-1],ix*4.)-k*4.)
    gap=profile[k][:,[0,2]]*.25*(1.-f[:,None])+profile[ix][:,[0,2]]*.25*f[:,None]
    gap[(profile[k,4,None]&[1,2])>0]=0.
    # Test a conservative swept envelope including the legal shoulders
    # against every imported building, rather than just the asphalt.
    front=(scene.id<12)&(scene.id%2==0)
    walls=scene.t[front]*SCALES['London']
    corridor=q.copy()
    corridor[:,:2]+=n*(gap[:,1:]-gap[:,:1])*.5
    corridor[:,3]+=gap.mean(axis=1)
    for i,j,t,he,hw in prisms(SimpleNamespace(t=walls),corridor,1.):
        hit=overlap(t,he+.05,hw,.08,2.3)
        assert not hit.any(),(d[-1],station[i[hit]][:10],walls[j[hit]][:2])
    print(f'PASS London {d[-1]:.2f} m, {len(geometry)} triangles, {len(walls)} building faces, {len(station)} route samples at 25 cm')
    # Count nearby facades, and ensure interpolated containment always wins.
    scene.horizontal|=~front
    room=wall_clearance(scene,q,n,.46)
    contacts=room<4.9
    assert contacts.sum()>400 and np.all(gap[contacts]<room[contacts])
    print(f'PASS {contacts.sum()} facade samples within 4.90 m of the kerb; minimum collision margin {(room-gap)[contacts].min():.2f} m')
    floor=Surface(geometry)
    span=(station>1103)&(station<1214)
    for offset in (-7.,0.,7.):
        point=q[span,:3].copy()
        point[:,:2]+=offset*n[span]
        deck=floor.query(point)
        assert np.isfinite(deck).all() and np.max(abs(deck-point[:,2]))<.25
    print(f'PASS west bridge, 3 support rays at each of {span.sum()} stations')
    lamps_csv=[]
    with (GAME/'Tools/Tracks/LampBake.csv').open() as source:
        for key,side,x,y,z in csv.reader(source):
            if key=='London':lamps_csv.append((int(side),float(x),float(y),float(z)))
    assert len(lamps_csv)>=25
    ground=Surface(scene.t[scene.id==12]*SCALES['London'])
    lifts=[]
    for side,x,y,z in lamps_csv:
        nearest=np.argmin(np.linalg.norm(q[:,:2]-[x,y],axis=1))
        foot=np.r_[[x,y]+n[nearest]*side*1.1,z-3.1]
        lifts.append(foot[2]-ground.query(foot)[0])
    assert np.max(np.abs(lifts))<.04,lifts
    print(f'PASS {len(lifts)} grounded lamps, maximum vertical error {np.max(np.abs(lifts)):.3f} m')
    with (OUT/'London_items.csv').open() as f:
        pickups=[(kind,float(u),float(lane)) for kind,u,lane in csv.reader(f)]
    assert all(0<u<1 and abs(lane)<=.6 for kind,u,lane in pickups)
    print('PASS',', '.join(f'{sum(k==what for k,u,l in pickups)} {what}' for what in ('box','coin','pad')))

if __name__=='__main__': check()
