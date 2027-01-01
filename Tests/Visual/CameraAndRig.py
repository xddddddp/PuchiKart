"""Independent, engine-free geometry checks for the cameras, PKR1 and PKD1 rigs.

Run with Python, NumPy and Pillow. Reads only the supplied PKM/PKR/PKD files, track
data and the establishing-shot table. These checks do not measure in-game FPS
or cover post-processing, screen-space overlays or moving scenery.
"""
import ast
import math
import re
import struct
import sys
from pathlib import Path
from math import sin, cos, pi, radians, tan
import numpy as np

PROJ = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(PROJ / 'Tools/Models'))
from icons import decode, OUTPUT, DRIVERS, VEHICLES
from gesture import pose_parts, rig

Z = np.array([0., 0., 1.])
MAPS = ('Chavoltepec', 'Castle', 'Rocky', 'Canyon', 'Galaxy', 'Misty', 'Meteoro', 'Banshee', 'Turnpike', 'Chorros', 'Kalimari', 'London')


def ease(x):
    u = np.clip(x, 0., 1.)
    return u*u*(3.-2.*u)


def camera_table():
    cpp = (PROJ/'Source/PuchiKart/PKWorld.cpp').read_text('utf-8')
    sim = (PROJ/'Source/PuchiKart/Sim/Race.h').read_text('utf-8')
    assert int(re.search(r'\bTrackCount\s*=\s*(\d+)',sim)[1]) == len(MAPS)
    data = cpp.split('Shots[pk::TrackCount][2]=')[1].split('};')[0]
    camera = cpp.split('void APKDriver::RaceViewPK(')[1]
    assert 'ChaseFov=74.' in camera and 'Pos-Forward*585.' in camera
    assert 'RearView?-1.:1.' in camera and 'Run.cars[LocalSlot]' in camera
    assert not re.search(r'Me\.(speed|boost|gear|yaw|hop|swap|drift\w*)\b', camera)
    rows = re.findall(r'\{([0-9.\-,]+)\}', data)
    return np.array([[float(s) for s in row.split(',')] for row in rows]).reshape((len(MAPS), 2, 8))


def obstruction(segments, triangles, label, bounds=None):
    """Segment-triangle intersections after two levels of AABB rejection."""
    sources, targets = np.asarray(segments).transpose(1, 0, 2)
    lower = np.minimum(sources, targets)-1.e-5
    upper = np.maximum(sources, targets)+1.e-5
    lo, hi = bounds if bounds is not None else (triangles.min(1),triangles.max(1))
    candidates = triangles[((hi >= lower.min(0)) & (lo <= upper.max(0))).all(1)]
    if not len(candidates):
        return
    i, j = np.where(((candidates.max(1) >= lower[:, None, :]) &
                     (candidates.min(1) <= upper[:, None, :])).all(2))
    a, b, c = candidates[j].transpose(1, 0, 2)
    e1, e2 = b-a, c-a
    d = targets[i]-sources[i]
    h = np.cross(d, e2)

    def dot(x, y):
        return np.einsum('ij,ij->i', x, y)

    det = dot(e1, h)
    inv = np.divide(1., det, out=np.zeros_like(det), where=np.abs(det) > 1.e-10)
    s = sources[i]-a
    u = dot(s, h)*inv
    q = np.cross(s, e1)
    v = dot(d, q)*inv
    t = dot(e2, q)*inv
    hit = (u >= 0) & (v >= 0) & (u+v <= 1) & (t > 0.) & (t < 1.)
    if hit.any():
        raise AssertionError(f'{label} obstructed at sample {i[hit].min()}')


def check_pass(eyes, targets, triangles, label):
    obstruction(list(zip(eyes, targets)), triangles, label+' sightline')
    obstruction(list(zip(eyes, eyes[1:])), triangles, label+' path')


def check_canyon(route, arc, sample, basis):
    """Bound the support boxes, backdrop and sky with route-relative margins."""
    center = np.array([-853., -311., 780.])
    cam_radius = np.linalg.norm(route[:, :2]-center[:2], axis=1).max()+16.
    assert cam_radius+200 < (1150.-140.)*np.cos(pi/192.)
    assert route[:, 2].min() > center[2]-286.+200.
    stars = np.vstack([v[f, :3] for v, f, *_ in decode('Stars')])
    a, b, c = stars.transpose(1, 0, 2)
    normals = np.cross(b-a, c-a)
    normals /= np.linalg.norm(normals, axis=1)[:, None]
    inradius = np.abs(np.einsum('ij,ij->i', normals, a)).min()*4800.
    assert np.hypot(cam_radius+1556., 540.) < inradius
    clearance = np.inf
    supports = []
    for s in range(1500, 3060, 40):
        base = sample(s)[:3]
        other = np.abs(arc-s) > 25.
        margin = np.linalg.norm(route[other, :2]-base[:2], axis=1)-route[other, 3]
        # Radius of the cap + half the CSV point spacing, rounded up.
        clearance = min(clearance, margin.min()-6.)
        f, r = basis(s)
        f[2] = 0.
        f /= np.linalg.norm(f)
        for z0, z1, w, d in [(1., 3., 8.5, 3.8), (3., 140., 4., 3.)]:
            p = np.array([base+f*(x*d*.5)+r*(y*w*.5) for x, y in ((1, 1), (1, -1), (-1, -1), (-1, 1))])
            for x, y in zip(p, np.roll(p, 1, axis=0)):
                q, t = Z*(.12-z0), Z*(.12-z1)
                supports.extend([[x+q, x+t, y+q], [y+q, y+t, x+t]])
    assert clearance > 0.
    print(f'OK Canyon: 39 piers, {clearance:.1f} m margin at other road segments, sky inradius ~{inradius:.0f} m')
    return np.asarray(supports)


def check_map(name, shots):
    raw = np.loadtxt(OUTPUT.parent/'Tracks'/(name+'.csv'), delimiter=',')
    route = np.vstack((raw, raw[0]))
    arc = np.r_[0, np.cumsum(np.linalg.norm(np.diff(route[:, :3], axis=0), axis=1))]
    length = arc[-1]

    def sample(s):
        return np.stack([np.interp(s % length, arc, v) for v in route.T], axis=-1)

    v = sample(arc+2.8)-sample(arc-2.8)
    yaw = np.unwrap(np.arctan2(v[:, 1], v[:, 0]))
    pitch = np.arctan2(v[:, 2], np.linalg.norm(v[:, :2], axis=1))

    def basis(s):
        y = np.interp(s % length, arc, yaw)
        p = np.interp(s % length, arc, pitch)
        return np.array([cos(p)*cos(y), cos(p)*sin(y), sin(p)]), np.array([-sin(y), cos(y), 0.])

    tr = np.vstack([v[f, :3] for v, f, *_ in decode(name)])
    right = np.stack([-np.sin(yaw), np.cos(yaw), np.zeros_like(yaw)], axis=1)
    road = route[:, :3]+Z*.12
    a, b = road+right*route[:, 3:], road-right*route[:, 3:]
    strip = np.vstack((np.stack((a[:-1], a[1:], b[:-1]), axis=1),
                       np.stack((b[:-1], a[1:], b[1:]), axis=1)))
    geometry = np.vstack((tr, strip))
    if name == 'Canyon':
        geometry = np.vstack((geometry, check_canyon(route, arc, sample, basis)))
    for i, (a, b, x, y, z, w, d, t) in enumerate(shots):
        eyes, targets = [], []
        for u in np.linspace(0., 1., 76):
            s = a+u*(b-a)
            _, side = basis(s)
            eyes.append(sample(s)[:3]+side*(x+u*(y-x))+Z*(z+u*(w-z)))
            targets.append(sample(s+d)[:3]+Z*t)
        check_pass(eyes, targets, geometry, f'{name} establishing shot {i+1}')
    # Sweep eye-to-anchor rays against actual mesh triangles, including
    # ceilings. Test both directions at three lane positions on every sample.
    bounds = geometry.min(1), geometry.max(1)
    forward = v[:-1, :3]/np.linalg.norm(v[:-1, :3], axis=1)[:, None]
    for offset in (-.70, 0., .70):
        center = raw[:, :3]+Z*.16+right[:-1]*raw[:, 3:]*offset
        for start in range(0, len(raw), 24):
            c, f = center[start:start+24], forward[start:start+24]
            rays = [(q+Z*.83, q+direction*5.85*a+Z*2.41) for q,a in zip(c,f) for direction in (-1,1)]
            obstruction(rays, geometry, f'{name} track rays {offset=} {start=}', bounds)
    # Sweep the real grid positions and the eight staggered parking spots.
    # Include the arm anchor before Unreal's collision shortening.
    for finish in (False, True):
        for slot in range(8):
            s = 12.+1.5*slot if finish else -2.5-slot*2.1
            forward, right = basis(s)
            q = sample(s)
            margin = .82*69/84
            sign = 1 if slot % 2 == int(not finish) else -1
            lateral = sign*(min(2.9, (q[3]-margin)*.82) if finish else min(1.6, (q[3]-margin)*.5))
            pos = q[:3]+right*lateral+Z*.16
            dancer = sample(s-1.4)[:3]+basis(s-1.4)[1]*lateral*.19+Z*.146
            chase = pos-forward*5.85+Z*2.41
            rear = pos+forward*5.85+Z*2.41
            assert abs(np.linalg.norm(chase-rear)-11.7) < 1.e-6
            eyes, anchors = [], []
            for t in np.linspace(0., 1., 90):
                u = 1.-ease(t) if finish else ease(t)
                w = ease(.58*t/.23) if finish else 0.
                center = pos*(1.-w)+dancer*w
                anchors.append(center+Z*(.70 if finish else .83))
                offset = 1.99 if finish else np.clip(q[3]-.39-abs(lateral), 0., 2.26)
                radius = 3.89 if finish else 2.35
                orbit = center+forward*(radius*cos(u*pi))+Z*((1.27 if finish else .9)+.96*u)
                orbit += right*sign*((-1 if finish else 1)*offset*sin(u*pi)-(.97 if finish else 0.)*(1.-u))
                settle = ease((u-.53)/.47)
                eyes.append(orbit*(1-settle)+chase*settle)
            np.testing.assert_allclose(eyes[0 if finish else -1], chase)
            check_pass(eyes, anchors, geometry, f'{name} orbit {finish=} {slot=}')
            if finish:
                look = anchors[-1]
                ray = look-eyes[-1]
                screen = np.cross(Z, ray)
                screen /= np.linalg.norm(screen)
                pan = [(eyes[-1], look-screen*np.linalg.norm(ray)*.286*u) for u in np.linspace(0., 1., 26)]
                obstruction(pan, geometry, f'{name} results pan {slot=}')
    print(f'OK {name}: 2 establishing shots, 8 launch and 8 dismount orbits, {6*len(raw)} route rays')


def check_driver(key):
    parts = decode(key)
    shoulder, neck, w = rig(key)
    assert np.isfinite([shoulder, neck]).all()
    assert (w.max(axis=0) > .80).all() and (w.sum(axis=1) <= 1.01).all()
    original = np.vstack([v[:, :3] for v, *_ in parts])
    assert w.shape == (len(original), 2)
    for arm, nod in [(1., 0.), (.5, 0.), (0., 1.)]:
        updated = pose_parts(key, parts, arm, nod)
        v = np.vstack([p[0] for p in updated])
        assert np.isfinite(v).all() and np.allclose(np.linalg.norm(v[:, 3:6], axis=1), 1.)
        fixed = w[:, 0 if arm else 1] == 0.
        d = v[:, :3]-original
        assert (d[fixed] == 0.).all() and np.max(np.linalg.norm(d, axis=1)) > .045
        if arm:
            assert d[:, 2].max() > .075, key
    np.testing.assert_array_equal(original, np.vstack([v[:, :3] for v, *_ in parts]))


def check_framing():
    """At fixed vertical FOV, a horizontal split cannot crop the rear tires."""
    vf = tan(radians(37.))*9/16
    for name in VEHICLES:
        points = np.vstack([v[:, :3] for v, *_ in decode(name)])*.69
        for slope in (-18, 0, 18):
            p = radians(slope)
            hill = np.array([[cos(p), 0., -sin(p)], [0., 1., 0.], [sin(p), 0., cos(p)]])
            for rear in (False, True):
                ahead = hill[:, 0]*(-1. if rear else 1.)
                eye = -ahead*5.85+Z*2.41
                ray = ahead*3.25+Z*.84-eye
                ray /= np.linalg.norm(ray)
                right = np.cross(Z, ray)
                right /= np.linalg.norm(right)
                up = np.cross(ray, right)
                for drift in (-.61, 0., .61):
                    yaw = np.array([[cos(drift), -sin(drift), 0.],
                                    [sin(drift), cos(drift), 0.], [0., 0., 1.]])
                    delta = points @ (yaw @ hill).T-eye
                    d = delta @ ray
                    assert d.min() > .1
                    assert (np.abs(delta @ up) < vf*d).all(), (name, slope, rear, drift)
                    for aspect in (16/9, 32/9):
                        assert (np.abs(delta @ right) < vf*d*aspect).all()
    print(f'OK {len(VEHICLES)} vehicles, forward and rear, full and horizontal split, 3 slopes and 3 yaw angles')


def check_bake():
    """Run only the pure data conversion, without invoking the Unreal commandlet."""
    script=PROJ/'Tools/import_ue.py'
    tree=ast.parse(script.read_text('utf8'))
    fn=next(f for f in tree.body if isinstance(f,ast.FunctionDef) and f.name=='static_bounce')
    scope={'struct':struct, 'math':math}
    exec(compile(ast.Module(body=[fn],type_ignores=[]),str(script),'exec'),scope)
    total=0
    sockets=(PROJ/'Tools/Tracks/LampBake.csv').read_text('utf8')
    for name in MAPS:
        model=(OUTPUT/(name+'.pkm')).read_bytes()
        table=scope['static_bounce'](name,model,sockets)
        magic,size,count=struct.unpack_from('<4sII',table)
        assert magic==b'PKL1' and size==len(model) and len(table)==12+4*count
        assert count==sum(len(v) for v,*_ in decode(name))
        values=np.frombuffer(table,np.uint8,offset=12).reshape((-1,4))
        assert values[:,3].max()<170 and np.ptp(values[:,3])>0
        # Meteoro has no lamps. Every other circuit has localized color.
        assert (np.ptp(values[:,:3],axis=0).max()==0)==(name=='Meteoro')
        total+=count
    print(f'OK scene lighting for {len(MAPS)} circuits, {total} vertices, static lamp bounce and occlusion')


def check_vehicle_lights_and_traffic():
    """Check metric sockets against both PKM LODs and lane widths against traffic."""
    cpp=(PROJ/'Source/PuchiKart/PKWorld.cpp').read_text('utf-8')
    bulbs=cpp.split('BulbsPK[]=')[1].split('};')[0]
    coords=re.findall(r'\{([0-9.\-,]+)\}', bulbs)
    lens=np.array([[float(v) for v in row.split(',')] for row in coords])*.01
    assert lens.shape==(len(VEHICLES),3)
    # StreetLights.cpp measures clearance from the usable shoulder to the mast.
    # Test all headings by enclosing the actual vehicle geometry in a circle.
    race_scale=float(re.search(r'constexpr double RaceScale=([.\d]+);',cpp).group(1))
    for suffix in ('','_Low'):
        for vehicle in VEHICLES:
            chassis=np.vstack([v[:,:2] for v,*_ in decode(vehicle+suffix)])
            assert np.linalg.norm(chassis,axis=1).max()*race_scale<1.16, vehicle
        vertices=np.vstack([v[:,:3] for v,*_ in decode('MotoNew'+suffix)])
        assert np.linalg.norm(vertices-lens[6],axis=1).min()<.034
        face=np.vstack([v[:,:3] for v,*_ in decode('Bala'+suffix)])
        np.testing.assert_allclose(face.max(0), [1.03,.824,1.03], atol=.001)
        assert 0.<lens[7,0]-face[:,0].max()<.02
        assert np.all(np.abs(lens[7,1:])<face[:,1:].max(0))
    assert 'BeamOriginPK(Chassis,Cars[Viewer.LocalSlot])' in cpp
    assert 'BeamOriginPK(Bodies[Id],Cars[Id])' in cpp
    route=np.loadtxt(OUTPUT.parent/'Tracks'/'Turnpike.csv', delimiter=',')
    lane_width=route[:,3].min()*.5
    assert lane_width>=4.
    for key,size in [('Cone',(.56,.56)),('TrafficCar',(4.1,1.9)),
                     ('TrafficVan',(5.2,2.)),('TrafficTruck',(6.8,2.25))]:
        parts=decode(key)
        body=np.vstack([v[:,:3] for v,_,_,flags in parts if not flags&2])
        np.testing.assert_allclose(np.ptp(body,axis=0)[:2],size,atol=.032)
        assert abs(body[:,2].min())<.01 and np.abs(body[:,1]).max()<lane_width/2.
        if key!='Cone':
            lamps=np.vstack([v[:,:3] for v,_,_,flags in parts if flags&2])
            assert lamps[:,0].min()<-.45*size[0] and lamps[:,0].max()>.45*size[0]
    print('OK Vortice/Bala lens positions, traffic scale, 4 lanes, cone and emissive lights')


def check_results(key):
    data = (OUTPUT/(key+'.pkd')).read_bytes()
    magic, count, bones, frames, fps = struct.unpack_from('<4sIIII', data)
    assert magic == b'PKD1' and (bones, frames, fps) == (15, 273, 24)
    assert len(data) == 20+count*32+frames*bones*48
    assert count == len(rig(key)[2])
    vertex = np.frombuffer(data, [('pos', '<f4', 3), ('normal', '<f4', 3),
                                  ('joint', 'u1', 4), ('weight', 'u1', 4)], count, 20)
    skeleton = np.frombuffer(data, '<f4', offset=20+count*32).reshape(frames, bones, 3, 4)
    assert np.isfinite(skeleton).all() and np.isfinite(vertex['pos']).all()
    assert (vertex['weight'].sum(1) == 255).all() and (vertex['joint'] < bones).all()
    coords = np.column_stack([vertex['pos'], np.ones(count)])
    weights = vertex['weight']/255.
    # Sample the dance loop, hit and recovery using the same skinning layout.
    for frame in (0, 1, 64, 127, 185, 254, 255, 264, 272):
        transform = skeleton[frame, vertex['joint']]
        pts = .69*np.einsum('njik,nk,nj->ni', transform, coords, weights)
        assert abs(pts[:, 2].min()) < .01, (key, frame)
        if frame >= frames-18:
            continue
        center = (pts.min(0)+pts.max(0))*.5
        for side in (-1, 1):
            eye = np.array([3.89, -.97*side, 1.27])
            base = np.array([0., 0., .70])-eye
            screen = np.cross(Z, base)
            screen /= np.linalg.norm(screen)
            ray = base-screen*(np.linalg.norm(base)*.286)
            ray /= np.linalg.norm(ray)
            right = np.cross(Z, ray)
            right /= np.linalg.norm(right)
            pixel = 640.+640.*((center-eye) @ right)/(((center-eye) @ ray)*tan(radians(27.)))
            assert 775 < pixel < 1280, (key, frame, pixel)


if __name__ == '__main__':
    check_framing()
    check_vehicle_lights_and_traffic()
    check_bake()
    assert len(DRIVERS) == 23 and {'Harry', 'Tori', 'Emanem', 'Sahur', 'Subaru', 'Bart'}.issubset(DRIVERS) and len(VEHICLES)==9 and {'Bala','BulletBike'}.issubset(VEHICLES)
    for driver in DRIVERS:
        for key in (driver, driver+'_Low'):
            check_driver(key)
            check_results(key)
    print(f'OK {len(DRIVERS)} gesture, dance and run-over rigs at both detail levels')
    for name, shots in zip(MAPS, camera_table()):
        check_map(name, shots)
