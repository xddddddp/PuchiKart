"""Build portable road-edge profiles and optional routes from the original track meshes."""
import json
import numpy as np

from mesh import Scene, FILES, GAME, OUT
from layout import SCALES, controls
from sample import Surface, normal
from shortcut import arc

TARGET = GAME / 'Source/PuchiKart/Sim/SurfaceData.h'
SKIP = json.loads((OUT / 'skip.json').read_bytes())
ORDER = sorted([*FILES,'Chorros'])


def wall_clearance(scene, p, n, height=.38):
    """Cast horizontal rays at bumper height into the retained scene mesh.

    Return clear travel in metres beyond each painted edge. This catches
    rock faces, guard rails and walls even on a flat apron behind them.
    """
    keep = (~scene.horizontal) & (np.ptp(scene.t[:,:,2],axis=1)*SCALES[scene.name]>.22)
    keep[SKIP[scene.name]]=False
    t=scene.t[keep]*SCALES[scene.name]
    reach=8.5 if scene.name=='London' else 5.
    result=np.full((len(p),2),reach)
    if not len(t): return result
    lo,hi=t.min(axis=1),t.max(axis=1)
    for start in range(0,len(p),32):
        a=p[start:start+32]
        q=a[:,:3].copy()
        q[:,2]+=.12+height
        width=a[:,3,None]+reach
        mask=(lo[:,2][None,:]<=q[:,2:3]) & (hi[:,2][None,:]>=q[:,2:3])
        for k in (0,1):
            mask&=(lo[:,k][None,:]<=q[:,k:k+1]+width)&(hi[:,k][None,:]>=q[:,k:k+1]-width)
        i,j=np.nonzero(mask)
        # Intersect each triangle with the vertical plane normal to the path.
        delta=t[j]-q[i,None,:]
        v=n[start+i]
        along=delta[:,:,0]*v[:,1:2]-delta[:,:,1]*v[:,0:1]
        m,k=np.nonzero((along>=0)!=(np.roll(along,-1,axis=1)>=0))
        k2=(k+1)%3
        f=along[m,k]/(along[m,k]-along[m,k2])
        h=delta[m,k]+f[:,None]*(delta[m,k2]-delta[m,k])
        lateral=(h[:,:2]*v[m]).sum(1)
        valid=(h[::2,2]>=0)!=(h[1::2,2]>=0)
        y=h[::2,2][valid]
        u=y/(y-h[1::2,2][valid])
        x=lateral[::2][valid]*(1.-u)+lateral[1::2][valid]*u
        index=i[m[::2][valid]]
        gap=np.abs(x)-a[index,3]
        ok=(gap>=-.20)&(gap<reach)
        np.minimum.at(result,(start+index[ok],(x[ok]>0).astype(int)),np.maximum(0.,gap[ok]))
    return result



def shoulders(scene, road):
    """Nearest continuous driveable world surface beyond each road edge, every 4 m."""
    name = scene.name
    _, selection = controls(scene)
    # Continuous horizontal faces at the same elevation include grass, gravel
    # and the mountain foot. Exclude narrow props and other levels of the track.
    if name in ('Castle','Chavoltepec','Rocky','Meteoro','Canyon'):
        selection |= np.abs(scene.norm[:,2]) > .88*np.linalg.norm(scene.norm,axis=1)
    if name == 'Kalimari':
        selection |= (scene.id==0)&scene.horizontal  # kd_sand01 around the concrete crossings
    selection[SKIP[name]] = False
    ground = Surface(scene.t[selection] * SCALES[name])
    d = arc(road)
    s = np.arange(0, d[-1], 4)
    p = np.stack([np.interp(s, d, np.r_[v, v[0]]) for v in road.T], axis=1)
    n = normal(p)
    clearance = wall_clearance(scene,p,n)
    if name=='London':
        # Resolve door recesses, columns and overhangs instead of testing
        # just the ground line. Each interval owns the worst sampled gap,
        # including endpoints, so interpolation cannot cut across a corner.
        station=np.arange(0,d[-1],.5)
        dense=np.stack([np.interp(station,d,np.r_[v,v[0]]) for v in road.T],axis=1)
        dn=normal(dense)
        for height in (.25,.77,1.76,2.45):
            gaps=wall_clearance(scene,dense,dn,height)
            for shift in (0,1):
                np.minimum.at(clearance,((station//4).astype(int)+shift)%len(s),gaps)
        clearance=np.maximum(0,clearance-.16)
    # Detect outer edges where a kart tangent to the road will miss the
    # next bend. Read 44 m ahead (0.72 s at 220 km/h). Higher-risk edges
    # receive visible rails, the rest retain their drivable shoulders.
    reach = np.stack([np.interp((s+44.)%d[-1], d, np.r_[v,v[0]]) for v in road[:,:2].T],axis=1)
    error = np.sum((p[:,:2]-reach)*n,axis=1)
    rails = np.zeros(len(s),dtype=int)
    out = []
    for side in (-1, 1):
        offsets = np.arange(.125, 5.01, .25)
        q = p[:, None, :3] + side * np.c_[n, np.zeros(len(n))][:, None, :] * (p[:, 3, None] + offsets)[:, :, None]
        h = ground.query(q).reshape(len(p), -1) - p[:, 2:3] - .12
        accept = (h < .28) & (h > -.55)
        if name=='Kalimari':
            # A packed sand apron covers the camber of the imported road
            # (+12 cm visual surface, falling to -6 cm on the apron).
            # Clip before rising banks, vertical geometry and railway signals.
            accept=(h<-.028)&(h>-3.)
            h[:]=-.06
            near=np.minimum(abs(s-(377.217-16.)),abs(s-(631.628-16.)))
            clearance[near<4.,int(side>0)]=.75
        if name=='London':
            # Road curbs, masonry frontages and entrances between buildings.
            # The second bridge uses integral rails and has no open shoulder.
            accept=(h<.35)&(h>-.60)
            accept[(s>1096.)&(s<1218.)]=False
            h=np.clip(h,-.24,.18)
        count = np.cumprod(accept, axis=1).sum(1)
        count = np.minimum(count, np.minimum(np.roll(count, 1), np.roll(count, -1)))
        # Preserve an open entrance to every authored branch. Do not add a
        # second rail through the original route's walls or over the dock.
        guard = (side*error>p[:,3]*1.25)
        if name=='Canyon':
            guard |= ((s>2708)&(s<2788)&(side<0)) | ((s>1458)&(s<1540)&(side<0)) | ((s>2360)&(s<2430)&(side>0))
        if name=='Rocky':
            guard |= (s>2955)&(s<3033)&(side<0)
            guard &= ~((s>2350)&(s<2640))
        exclude={'Misty':(855,1125),'Rocky':(5350,5560),'Chavoltepec':(948,1164),
                 'Galaxy':(750,950),'Banshee':(1040,1180)}
        keep = np.ones_like(guard)
        if name in exclude:
            a,b=exclude[name]
            keep = (s<a)|(s>b)
        if name=='London':
            guard|=((s>=1096.)&(s<1218.))|((s>=2272.)&(s<2382.))
            count[guard]=0
        if name=='Kalimari': guard[:]=False  # nothing across the train tracks
        limit = 20 if name=='Misty' else 10 if name in ('Rocky','Banshee','Castle') else 3
        guard &= keep & (count<=limit)
        guard = guard & (np.roll(guard,1)|np.roll(guard,-1))
        guard = (guard|np.roll(guard,1)|np.roll(guard,2)|np.roll(guard,3)) & keep & (count<=limit)
        rails |= guard.astype(int) * (1 if side<0 else 2)
        # A flat layer behind a wall or rock face is not usable runoff.
        # Keep a narrow surface on the approach side, rounded inwards.
        count=np.minimum(count,np.floor(clearance[:,int(side>0)]*4).astype(int))
        count[guard | np.roll(guard,1)] = 0
        # Limit shoulder narrowing to 0.75 m per 4 m so a wide patch of
        # grass does not stop abruptly and throw a driver across the road.
        for _ in range(7):
            count=np.minimum(count,np.minimum(np.roll(count,1),np.roll(count,-1))+3)
        if name=='London':
            # Bits 2/3 reserve façade space for lamps while bits 0/1
            # continue to identify the steel guard rail on either edge.
            tight=clearance[:,int(side>0)] < (count*.25+2.1)
            rails |= ((tight|np.roll(tight,1)|np.roll(tight,-1)).astype(int)*(4 if side<0 else 8))
        # Store the substrate at the outer tyre. Suppress steps on segment boundaries.
        h_edge = np.where(count>0, h[np.arange(len(h)), np.maximum(0, count-1)], 0.)
        out.extend((count,np.rint(100*h_edge).astype(int)))
    return np.stack([*out,rails], axis=1)


def patches(scene):
    name = scene.name
    ids = np.arange(len(scene.t))
    lips = set()
    if name == 'Misty':
        take = (scene.p == 27) & (scene.ctr[:, 1] * SCALES[name] > 145)
        lips = {29117, 29118, 29133, 29134, 29135, 29136, 29143, 29144, 29151, 29152}
        kind = 3
    elif name == 'Banshee':
        take = np.isin(ids, [2100, 2101, 2108, 2109, 2110, 2111])
        kind = 3
    elif name == 'Galaxy':
        take = np.isin(scene.p, range(45, 50))
        kind = 2
    elif name == 'Chavoltepec':
        take = scene.p == 404
        lips = set(ids[take & ((scene.t[:,:,1].min(axis=1) * SCALES[name]) < 1.)])
        kind = 1
    elif name == 'Rocky':
        take = scene.p == 1323
        kind = 4
    else:
        return
    for i in ids[take & scene.horizontal]:
        tri = scene.t[i] * SCALES[name]
        tri[:, 2] -= .12
        yield i, kind, i in lips, i in SKIP[name], tri


def connections(name, road, source):
    """Complementary faces in the same metres as Race::Sample. No collision on decorative walls."""
    d = arc(road)
    norms = normal(road)

    def point(s, shift=0., side=0):
        i = np.searchsorted(d, s) - 1
        t = (s - d[i]) / (d[i+1] - d[i])
        p = road[i] * (1-t) + road[i+1] * t
        n = norms[i] * (1-t) + norms[i+1] * t
        p[:2] += (shift + p[3] * side) * (n / np.linalg.norm(n))
        return p[:3].copy()

    serial = 0

    def strip(stations, kind, lip=False):
        nonlocal serial
        for a, b in zip(stations, stations[1:]):
            for xyz in ((a[0], a[1], b[0]), (a[1], b[1], b[0])):
                tri = np.asarray(xyz, dtype=float)
                normal_z = np.cross(tri[1] - tri[0], tri[2] - tri[0])[2]
                if abs(normal_z) < 1e-6:
                    continue
                serial -= 1
                if normal_z < 0:
                    tri = tri[[1, 0, 2]]
                yield serial, kind, lip, True, tri

    def cheek(stations, side, kind, floor):
        ribbon = []
        for s, width in stations:
            inner = point(s, -side*.10, side)
            outer = point(s, side*width, side)
            outer[2] = floor(outer)
            assert np.isfinite(outer[2]), (name, s, width)
            ribbon.append((inner, outer))
        yield from strip(ribbon, kind)

    if name in ('Misty', 'Chavoltepec', 'Rocky', 'Banshee'):
        surface = Surface(np.array([entry[4] for entry in source]))
        def floor(q):
            return surface.query(q)[0] + .025

    if name == 'Misty':
        # A triangular wooden apron closes the seam between the lowered dock and the tarmac.
        yield from cheek([(889, .05),(894, 1.45),(899, 3.3),(905, 5.8)], -1, 3, lambda v: -6.74)
    elif name == 'Chavoltepec':
        # Ease the old 2 m step at the entrance to P6 over ~10 metres of crossfall.
        yield from cheek([(1004,5),(1008,9),(1012,11),(1017,12),(1021,13),(1025,14)], 1, 2, floor)
    elif name == 'Rocky':
        yield from cheek([(5444.5,3.5),(5446,3.5),(5450,3.5),(5453,3.5)], 1, 4, floor)
    elif name == 'Banshee':
        for a,b in [(1082,1088),(1142,1148)]:
            strips = []
            for s in (a,b):
                left, right = point(s,-5.5), point(s,5.5)
                if s in (1088,1142):
                    left[2], right[2] = floor(left), floor(right)
                strips.append((left,right))
            yield from strip(strips, 3)
    elif name == 'Galaxy':
        yield from strip([
            [point(770,2.8), point(770,6.45)],
            [[-148.2,-15.,19.68],[-156.0,-15.,19.67]],
            [[-152,0,19.60],[-159.8,0,19.58]],
            [[-154.5,12,19.54],[-162.2,12,19.53]],
            [[-154.65,23.95,19.50],[-162.34,25.34,19.50]]
        ], 2)
        yield from strip([
            [[-145.78,78.36,19.50],[-152.03,82.96,19.50]],
            [[-133.93,88.90,19.51],[-143.57,90.57,19.51]],
            [[-129.,91.,19.55],[-134.,98.,19.55]],
            [point(903,1.8), point(903,6.30)]
        ], 2)
def fmt(row):
    return ','.join(f'{v:.5f}' for v in row)


def banks(scene, road):
    """Restore the shape of three Rocky Pass bends. Keep the centre line and shoulder edges."""
    _, selection = controls(scene)
    ground = Surface(scene.t[selection] * SCALES[scene.name])
    d = arc(road)[:-1]
    lines = ['struct Bank { double start, end; const double* grade; };']
    rows = []
    for first, last in [(956, 1076), (4800, 4948), (5068, 5196)]:
        stations = np.arange(first, last+1, 4)
        p = np.stack([np.interp(stations, d, v) for v in road.T], axis=1)
        n = np.c_[normal(p), np.zeros(len(p))]
        heights = [ground.query(p[:, :3] + side*2.5*n) for side in (-1, 1)]
        angle = (heights[1] - heights[0]) / 5
        # Half the source gradient, ±5° maximum. Feather the ends into the flat road.
        fade = np.clip(np.minimum(stations-first,last-stations)/16.,0,1)
        grade = np.clip(angle*.5,-np.tan(np.deg2rad(5)),np.tan(np.deg2rad(5)))*fade
        assert np.all(np.isfinite(grade)), first
        lines.append('inline constexpr double grade%d[] = {%s};' % (first, fmt(grade)))
        rows.append('    {%d,%d,grade%d},' % (first, last, first))
    return lines + ['inline constexpr Bank banks[] = {', *rows, '};']


def weather():
    # Keep deterministic grip under the same roofs used by the render pass.
    lines = ['struct Shelter { Map map; double begin, end; };',
             'inline constexpr Shelter shelters[] = {']
    for name in ('Rocky', 'Misty', 'Turnpike', 'Chorros', 'London'):
        for row in (OUT / (name + '_ceiling.csv')).read_text(encoding='utf-8-sig').splitlines():
            if not row.strip():
                continue
            a, b = map(float, row.split(','))
            assert 0 <= a < b <= 1
            lines.append('    {Map::%s,%.7f,%.7f},' % (name,a,b))
    return lines + ['};']


def generate():
    lines = ['// Generated by Tools/Tracks/surfaces.py. Original XYZ metres minus the 12 cm visual offset.',
             '#pragma once', 'namespace pk { namespace terrain {',
             'enum class Map { Unknown, ' + ', '.join(ORDER) + ' };',
             'struct Edge { unsigned char left; signed char leftZ; unsigned char right; signed char rightZ; unsigned char rails; };',
             'struct Face { double xyz[9]; int kind; bool lip,draw; };',
             'struct Course { Map map; double x,y,z,length; const Edge* edges; int count; const Face* faces; int faceCount; };']
    table = []
    for name in ORDER:
        scene = None if name=='Chorros' else Scene(name)
        road = np.loadtxt(OUT / (name + '.csv'), delimiter=',')
        if name == 'Rocky':
            lines.extend(banks(scene, road))
        edges = shoulders(scene, road) if scene else np.tile([1,0,1,0,0], (int(np.ceil(arc(road)[-1]/4.)),1))
        if name=='London':
            from london import lamps
            lines.append('inline constexpr double londonLamps[] = {'+fmt(lamps(scene,road,edges))+'};')
        source = list(patches(scene)) if scene else []
        faces = [*connections(name, road, source), *source]
        lines.append('inline constexpr Edge edges' + name + '[] = {')
        for row in range(0, len(edges), 14):
            lines.append('    ' + ''.join('{%d,%d,%d,%d,%d},' % tuple(edge) for edge in edges[row:row+14]))
        lines.append('};')
        if faces:
            lines.append('inline constexpr Face faces' + name + '[] = {')
            for i, kind, lip, draw, tri in faces:
                lines.append('    {{%s},%d,%d,%d}, // %d' % (fmt(tri.flat), kind, lip, draw, i))
            lines.append('};')
        table.append('    {Map::%s,%s,%.5f,edges%s,%d,%s,%d},' % (
            name, fmt(road[0,:3]), arc(road)[-1], name, len(edges),
            'faces' + name if faces else 'nullptr', len(faces)))
        print(name, len(edges), np.count_nonzero(edges[:,::2]), len(faces), sum(f[3] for f in faces))
    lines += ['inline constexpr Course courses[] = {', *table, '};', *weather(), '}}']
    return '\n'.join(lines) + '\n'


if __name__ == '__main__':
    import argparse
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('--check', action='store_true', help='Compare the original meshes against the exported header')
    if args.parse_args().check:
        if generate() != TARGET.read_text(encoding='utf8'):
            raise SystemExit('The exported SurfaceData.h differs from the source meshes.')
        print('Verified all exported courses.')
    else:
        TARGET.write_text(generate(), encoding='utf8', newline='\n')
