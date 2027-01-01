"""Read back PKM1, check the decoded geometry and rasterize HUD icons offline."""
import argparse
from io import BytesIO
import json
from pathlib import Path
import struct
import numpy as np
from PIL import Image
from scene import ASSETS, DRIVERS, OUTPUT, PROPS, VEHICLES, MAPS, unit
from convert import VERTEX

ICONS = [*VEHICLES,*DRIVERS,*[p for p in PROPS if p not in ('Farola','Start','Garage','Explosion','Cone','Rockfall','Train')]]

def decode(name):
    data = BytesIO((OUTPUT/(name+'.pkm')).read_bytes())
    def take(fmt):
        return struct.unpack('<'+fmt,data.read(struct.calcsize('<'+fmt)))
    magic,ni = take('II')
    assert magic==0x314D4B50 and ni<128
    images = []
    for _ in range(ni):
        image = Image.open(BytesIO(data.read(take('I')[0])))
        assert image.format=='PNG' and max(image.size)<=2048
        images.append(np.array(image.convert('RGBA')))
    pieces = []
    for _ in range(take('I')[0]):
        tex,flags,nv,nf = take('iIII')
        assert -1<=tex<ni and flags<4 and nv>2 and nf>0 and nf%3==0
        v = np.frombuffer(data.read(nv*36),dtype=VERTEX,count=nv)
        f = np.frombuffer(data.read(nf*4),dtype='<u4',count=nf).reshape(-1,3)
        assert f.max()<nv and np.isfinite(v['v']).all()
        assert np.allclose(np.linalg.norm(v['v'][:,3:6],axis=1),1,atol=.002)
        a = np.column_stack([v['v'],v['color'].astype(float)/255.])
        pieces.append((a,f,images[tex] if tex!=-1 else None,flags))
    assert pieces and data.read()==b''
    return pieces

def projection(yaw,pitch):
    y,p = np.deg2rad([yaw,pitch])
    toward = np.array([np.cos(y)*np.cos(p),np.sin(y)*np.cos(p),np.sin(p)])
    right = np.array([np.sin(y),-np.cos(y),0])
    down = np.cross(toward,right)
    return np.stack([right,down,toward],axis=1)

def near_clip(v,f,near=-.10):
    """Retain the visible portion of triangles that straddle the near plane."""
    inside = v[f,2]<near
    whole = inside.all(1)
    extra = []
    clipped = []
    for tri in v[f[inside.any(1)&~whole]]:
        ids = []
        for current,prev in zip(tri,np.roll(tri,1,axis=0)):
            if (prev[2]<near)!=(current[2]<near):
                ids.append(len(v)+len(extra))
                extra.append(prev+(current-prev)*((near-prev[2])/(current[2]-prev[2])))
            if current[2]<near:
                ids.append(len(v)+len(extra))
                extra.append(current)
        for j in range(1,len(ids)-1):
            clipped.append((ids[0],ids[j],ids[j+1]))
    if clipped:
        return np.vstack([v,extra]),np.vstack([f[whole],np.asarray(clipped,dtype=f.dtype)])
    return v,f[whole]

def fragments(v,f,side):
    """Barycentric coordinates of visible candidate samples in bounded-size batches."""
    xy = v[f,:2]
    low = np.clip(np.ceil(xy.min(axis=1)),0,side).astype(int)
    high = np.clip(np.floor(xy.max(axis=1)),-1,side-1).astype(int)
    span = np.maximum(high-low+1,0)
    areas = span[:,0]*span[:,1]
    stops = np.cumsum(areas)
    if not len(stops) or not stops[-1]:
        return
    starts = stops-areas
    for start in range(0,stops[-1],180000):
        pix = np.arange(start,min(start+180000,stops[-1]))
        idx = np.searchsorted(stops,pix,side='right')
        dy,dx = np.divmod(pix-starts[idx],span[idx,0])
        x = low[idx,0]+dx
        y = low[idx,1]+dy
        a,b,c = xy[idx].transpose(1,2,0)
        d = b-a
        e = c-a
        det = d[0]*e[1]-d[1]*e[0]
        valid = abs(det)>1.e-7
        det[~valid] = 1
        u = ((x-a[0])*e[1]-(y-a[1])*e[0])/det
        w = ((y-a[1])*d[0]-(x-a[0])*d[1])/det
        valid &= (u>=-1.e-7)&(w>=-1.e-7)&(u+w<=1.0000001)
        if not valid.any():
            continue
        weights = np.stack([1-u-w,u,w],axis=1)[valid]
        yield x[valid],y[valid],np.einsum('ij,ijk->ik',weights,v[f[idx[valid]]])

def render(pieces,yaw,pitch,size=192,focus=None,width=None,roll=0,aa=2,eye=None,fov=55):
    side = aa*size
    mat = projection(yaw,pitch)
    c,s = np.cos(np.deg2rad(roll)),np.sin(np.deg2rad(roll))
    mat = mat @ np.array([[c,s,0],[-s,c,0],[0,0,1]])
    if eye is not None:
        view = unit(np.asarray(eye)-focus)
        right = unit(np.cross(view,[0,0,1]))
        mat = np.stack([right,np.cross(view,right),view],axis=1)
    all_xyz = np.vstack([v[:,:3] for v,_,_,_ in pieces])@mat
    ctr = (all_xyz.max(0)+all_xyz.min(0))/2 if focus is None else np.array(focus)@mat
    scale = (side-1)/(width if width is not None else np.ptp(all_xyz[:,:2],axis=0).max()*1.10)
    out = np.zeros((side*side,4),dtype=np.uint8)
    depth = np.full(side*side,-np.inf)
    for vertices,f,img,flags in pieces:
        v = vertices.copy()
        if eye is not None:
            v[:,:3] = (v[:,:3]-eye)@mat
            v,f = near_clip(v,f)
            v[:,2] = -1/np.minimum(-.06,v[:,2])
            v[:,:2] *= v[:,2:3]*(side/2)/np.tan(np.deg2rad(fov)/2)
            v[:,3:] *= v[:,2:3]
        else:
            v[:,:3] = (v[:,:3]@mat-ctr)*scale
        v[:,:2] += (side-1)/2
        v[:,3:6] = v[:,3:6]@mat
        xy = v[f,:2]
        f = f[((xy.min(1)<side)&(xy.max(1)>=0)).all(axis=1)]
        for x,y,fragment in fragments(v,f,side):
            keep = (x>=0)&(x<side)&(y>=0)&(y<side)
            ix = y[keep]*side+x[keep]
            fragment = fragment[keep]
            if eye is not None:
                fragment[:,3:] /= fragment[:,2:3]
            color = fragment[:,8:].copy()
            if img is not None:
                h,w = img.shape[:2]
                uv = np.floor(fragment[:,6:8]*[w,h]).astype(int)
                color *= img[uv[:,1]%h,uv[:,0]%w]/255.
            z = fragment[:,2]
            visible = (z>depth[ix])
            if flags&1:
                visible &= color[:,3]>.3
            if not visible.any():
                continue
            ix,z,color,nn = ix[visible],z[visible],color[visible],unit(fragment[visible,3:6])
            np.maximum.at(depth,ix,z)
            ok = depth[ix]==z
            nn = nn[ok]
            key = np.maximum(0,nn@unit(np.array([-.36,-.55,.76])))
            rim = np.maximum(0,nn@unit(np.array([.82,-.35,-.3])))
            if flags&2:
                rgb = color[ok,:3]*1.05
            else:
                rgb = color[ok,:3]*(.72+.47*key[:,None])+rim[:,None]**3*[.11,.21,.29]
                rgb += .06*key[:,None]**24
            out[ix[ok],:3] = np.clip(255*rgb+.5,0,255).astype('u1')
            out[ix[ok],3] = 255
    return Image.fromarray(out.reshape(side,side,4)).resize((size,size),Image.Resampling.LANCZOS)

def portrait(name,pieces):
    if name=='Buddha':
        # 2x2 atlas in gameplay order: joy, calm, sadness, anger.
        out=Image.new('RGBA',(192,192))
        for k,angle in enumerate((135,45,225,315)):
            out.paste(render(pieces,angle,3,size=96,aa=4),(96*(k%2),96*(k//2)))
        return out
    if name in DRIVERS:
        v = np.vstack([p[0] for p in pieces])
        high = v[:,2].max()
        mask = v[:,2]>high-.43
        f = np.mean(v[mask,:3],axis=0)
        f[2] = high-.34
        if name=='Mauricio':
            return render(pieces,16,2,focus=[0.,0.,high-.51],width=1.07)
        if name=='Nermal':
            return render(pieces,14,3,focus=[0.,0.,high-.388],width=.827)
        if name=='Harry':
            return render(pieces,14,3,focus=[.02,0.,high-.306],width=.692)
        if name=='Tori':
            return render(pieces,15,3,focus=[.012,0.,high-.233],width=.496)
        if name=='Subaru':
            return render(pieces,17,3,focus=[.012,0.,high-.222],width=.515)
        if name=='Emanem':
            # The gloves overlap the smile from the front. Use the shell and eyes.
            from gesture import rig
            head = rig(name)[2][:,1] > .5
            portrait_parts = []
            for vertices,faces,texture,flags in pieces:
                keep = head[faces].all(axis=1)
                portrait_parts.append((vertices,faces[keep],texture,flags))
                head = head[len(vertices):]
            return render(portrait_parts,13,2,focus=[.025,0.,high-.408],width=.90)
        if name=='Jenny':
            return render(pieces,16,3,focus=[.02,0.,high-.288],width=.63)
        if name in ('Fasu','Puchi'):
            f=np.mean(v[v[:,2]>high-.21,:3],axis=0)
            f[2]=high-.256
            return render(pieces,-16 if name=='Fasu' else 16,3,focus=f,width=.555)
        if name=='Burro':
            f[2] = high-.42
            return render(pieces,22,1,focus=f,width=.91)
        if name=='Alex':
            f[2] = high-.365
            return render(pieces,20,4,focus=f,width=.83)
        return render(pieces,22,4,focus=f,width=.75)
    if name in VEHICLES:
        return render(pieces,53,16)
    yaw,pitch,roll = {'Varita':(0,0,36),'Escoba':(180,0,-36),'Coin':(12,0,0),'Pina':(200,9,-12),
                      'Gorra':(68,20,0),
                      'Box':(7,10,0),'Pizza':(8,37,0),'Burrito':(21,24,0),
                      'Pill':(5,12,-36),'Torta':(20,27,0)}.get(name,(25,16,0))
    return render(pieces,yaw,pitch,roll=roll)

def inventory():
    report = {}
    sources = dict(ASSETS,Chorros='chorros')
    for name in sources:
        for key in ([name,name+'_Low'] if name in DRIVERS or name in VEHICLES else [name]):
            parts = decode(key)
            pos = np.vstack([p[0][:,:3] for p in parts])
            tex = {id(p[2]):p[2] for p in parts if p[2] is not None}
            report[key] = dict(source=sources[name],sizeBytes=(OUTPUT/(key+'.pkm')).stat().st_size,
                               triangles=sum(len(p[1]) for p in parts),vertices=len(pos),
                               sections=len(parts),textures=len(tex),decodedTextureBytes=sum(t.nbytes for t in tex.values()),
                               minimumMeters=pos.min(0).round(4).tolist(), maximumMeters=pos.max(0).round(4).tolist())
            if name in MAPS or name=='Chorros':
                report[key]['maxTrianglesInSection'] = max(len(p[1]) for p in parts)
            if name in ICONS and key==name:
                icon = Image.open(OUTPUT/'Icons'/(key+'.png'))
                assert icon.size==(192,192) and icon.mode=='RGBA' and icon.getbbox()
                icon.load()
    out = Path(__file__).with_name('inventory.json')
    out.write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(f'Validated {len(report)} models and {len(ICONS)} icons.')

if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('models',nargs='*',help='Optional list of model ids')
    parser.add_argument('--verify',action='store_true',help='Check every PKM without rendering')
    args = parser.parse_args()
    if not args.verify:
        (OUTPUT/'Icons').mkdir(exist_ok=True)
    for name in args.models or ASSETS:
        parts = decode(name)
        pos = np.vstack([p[0][:,:3] for p in parts])
        print(name,len(pos),np.round(pos.min(0),3),np.round(pos.max(0),3),flush=True)
        if name in ICONS and not args.verify:
            img = portrait(name,parts)
            assert img.getbbox()
            img.save(OUTPUT/'Icons'/(name+'.png'))
    if not args.models:
        inventory()
