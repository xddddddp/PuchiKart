"""Validate Kalimari against the supplied course and its exported geometry.

Run after generate.py Kalimari, convert.py Kalimari Train, surfaces.py and
probes.py Kalimari. Does not write any data. Distances are expressed in metres.
"""
import csv
import sys
from types import SimpleNamespace
from pathlib import Path
import numpy as np
from mesh import Scene, GAME, OUT
from sample import Surface, SCALES
from shortcut import arc
from surfaces import shoulders
from clearance import prisms, overlap
from pkm import loadpkm
sys.path.insert(0,str(GAME/'Tools'/'Models'))
from railway import HALF, RADIUS, CROSSINGS, axis


def check():
    scene=Scene('Kalimari')
    scale=SCALES['Kalimari']
    road=np.loadtxt(OUT/'Kalimari.csv',delimiter=',')
    d=arc(road)
    rail_length=4*HALF+2*np.pi*RADIUS
    train=np.vstack(loadpkm('Train',False)[1])
    dims=np.ptp(train.reshape(-1,3),axis=0)
    np.testing.assert_allclose(dims,[18.,4.1,6.1],atol=.001)
    assert abs(train[:,:,2].min())<.001
    # Check the complete train strip in the supplied terrain, not just
    # the road-level intersections used by the racer logic.
    rail=np.array([axis(q) for q in np.arange(0,rail_length,.25)])
    centers=np.c_[rail[:,:2],np.full(len(rail),78.078)]
    across=np.c_[-np.sin(rail[:,2]),np.cos(rail[:,2]),np.zeros(len(rail))]
    original=Surface(scene.t[scene.id==7]*scale)
    ceiling=Surface(scene.t[np.isin(scene.id,[4,5,8])]*scale)
    lowest=100.
    for side in (-1,0,1):
        bed=centers+side*across*dims[1]/2
        assert np.isfinite(original.query(bed)).all()
        # Long rigid chassis extends to the outside of the bend.
        shoulder=centers+side*across*(dims[1]/2+.65)
        lowest=min(lowest,np.nanmin(ceiling.query(shoulder,'upper',.25)-centers[:,2]))
    assert lowest>dims[2]+1
    print(f'PASS train {rail_length:.3f} m, {len(rail)} poses x 3 strips, min tunnel height {lowest:.2f} m')

    # Verify that car and train actually occupy the same closed-loop points.
    header=(GAME/'Source/PuchiKart/Sim/KalimariRail.h').read_text('utf8')
    assert f'Radius = {RADIUS};' in header and f'StraightHalf = {HALF};' in header
    for lap,train_at in CROSSINGS:
        assert f'{{{lap}, {train_at}}}' in header
        px=np.array([np.interp(lap,d,np.r_[c,c[0]]) for c in road.T])
        np.testing.assert_allclose(px[:2],axis(train_at)[:2],atol=.0002)
        assert abs(px[2]+.12-78.30)<.07
        print(f'PASS crossing {lap:.3f} m / rail {train_at:.3f} m')
    cross=original.query(road[:,:3])
    marked=np.isfinite(cross)
    assert np.sum(marked & ~np.roll(marked,1))==2
    assert np.allclose(road[:,3],6.9)
    with (OUT/'Kalimari_items.csv').open() as f:
        for name,progress,lane in csv.reader(f):
            assert min(abs(float(progress)*d[-1]-a) for a,_ in CROSSINGS)>18.
    profile=shoulders(scene,road)
    assert not np.any(profile[:,4])
    assert (profile[:,[0,2]]>0).mean()>.9
    print(f'PASS road {d[-1]:.3f} m, {len(road)} points, {100*(profile[:,[0,2]]>0).mean():.1f}% sandy runoff')
    # 12 cm of visual road skin, plus 6 cm for the tops of the steel rails.
    geometry=np.vstack(loadpkm('Kalimari',False)[1])
    for ii,jj,tr,he,hw in prisms(SimpleNamespace(t=geometry),road,1):
        assert not overlap(tr,he+.1,hw+.02,.20,3.).any()
        within=overlap(tr,he+.1,hw+.02,.11,3.)
        for s in d[ii[within]]:
            assert min(abs(s-a) for a,_ in CROSSINGS)<10.
    print(f'PASS {len(geometry)} exported triangles checked, no blocked road volumes')


if __name__=='__main__':
    check()
