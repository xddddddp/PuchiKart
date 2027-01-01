"""Convert the locally supplied GLBs to PKM1. Run after generating Tracks/scales.json."""
import argparse
from collections import defaultdict
from io import BytesIO
import json
import struct
import zipfile
import numpy as np
from PIL import Image
from pose import pose, bend_unrigged, CHAINS
from scene import ASSETS, DRIVERS, MAPS, OUTPUT, SKIES, TRAFFIC, VEHICLES, Scene, unit
from virtual import CUSTOM, seated

VERTEX = np.dtype([('v','<f4',8),('color','u1',4)])
LENGTH = {'HotRod':2.65,'WildWing':2.80,'SpeedStar':2.95,'Moto':2.125,'Junior':2.60,
          'Jon':2.65,'MotoNew':2.22,'Bala':2.06,'BulletBike':2.25}
HIDDEN = {'London':{*range(1,14,2),14,15,19},'Meteoro':{0,5,17},'Castle':{0,*range(41,53),57}, 'Chavoltepec':{0,8,11,27},
          'Canyon':{0,5,*range(8,14),16,17}, 'Nono':{0},'Junior':{1},'Garage':{6,7}}
FWD = np.array([[0,0,1],[-1,0,0],[0,1,0]])
WORLD = np.array([[1,0,0],[0,0,1],[0,1,0]])
BACK = np.array([[0,0,-1],[1,0,0],[0,1,0]])

def axis(name):
    if name in MAPS or name=='Farola':
        return WORLD
    return BACK if name in ('Start','Train') else FWD

BODY = {'TrafficCar':(4.10,1.90,1.34),'TrafficVan':(5.2,2.,2.16),'TrafficTruck':(6.8,2.25,2.60)}

def traffic_lamps(name):
    length,width,height=BODY[name]
    # Centers of the original lens rings in each source Y-up body profile.
    # Normalize the measurements alongside both lengths of the lorry.
    if name=='TrafficCar':
        ext=(100.734,70.377,282.562)
        lenses=[(-1,45.45,y,-142.5,2.1) for y in (31.5,37.,42.)]
        lenses.extend((1,y,38.,131.,3.2) for y in (32.,39.))
        mid,ground=-5.524,2.179
    else:
        ext=(133.866,154.758,404.356)
        lenses=[(-1,32.7,28.7,-198.,5.6),(1,49.1,56.,198.,5.9)]
        mid,ground=4.818,.266
    verts,faces=[],[]
    for d,y,z,x,r in lenses:
        albedo=(1.,.008,.002) if d<0 else (1.,.82,.55)
        for side in (-1,1):
            i=len(verts)
            for angle in np.arange(10)*np.pi*.2:
                verts.append([(x-mid)*length/ext[2],(y*side+d*r*np.cos(angle))*width/ext[0],
                              (z-ground+r*np.sin(angle))*height/ext[1],d,0.,0.,0.,0.,*albedo,1.])
            faces.extend((i,i+k,i+k+1) for k in range(1,9))
    return np.asarray(verts),np.asarray(faces)

def regularize(s,v,n,base):
    name = s.name
    if name in DRIVERS:
        if name in CUSTOM:
            v,n = seated(s,v,n)
        elif name in ('DonRamon','Chaves'):
            v,n = bend_unrigged(name,v,n)
        else:
            v = v-s.hip
            if name=='Burro':
                v[:,2] -= .24
                v *= [.78,.656,.64]
            else:
                v *= CHAINS[name][-1]/base
        # Shorten the lower-leg reach in the smallest cockpits to keep boots
        # within the floorboard and away from the front wheels.
        if name in ('DonRamon','Jirafales','Asuka','Florinda','Diego','Chilindrina'):
            v[:,1] = np.maximum(v[:,1],-.035)+np.minimum(v[:,1]+.035,0)*.58
        if name in ('Jirafales','Asuka','DonRamon'):
            v[:,2] -= np.maximum(v[:,2]-.42,0)*.30
        if name=='Subaru':
            v[:,1] = np.maximum(v[:,1],-.24)+np.minimum(v[:,1]+.24,0)*.50
        v[:,1] += .075
    if name in MAPS:
        scales = json.loads((OUTPUT.parent/'Tracks'/'scales.json').read_text(encoding='utf-8-sig'))
        v *= scales[name]
        if name=='Meteoro':
            v[:,1]*=.145
            n[:,1]/=.145
            n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1.e-8)
    elif name in VEHICLES:
        if name=='Bala':
            v,n = v[:,[2,1,0]]*[-1,1,1],n[:,[2,1,0]]*[-1,1,1]
        if name=='MotoNew':
            # This bike faces +X. Keep a right-handed coordinate system.
            v,n = v[:,[2,1,0]]*[-1,1,1],n[:,[2,1,0]]*[-1,1,1]
        v -= (v.max(0)+v.min(0))/2
        v[:,1] -= v[:,1].min()
        v *= LENGTH[name]/np.ptp(v[:,2])
        if name=='WildWing':
            # Source is an exchangeable bare body with empty wheel arches.
            v[:,1] += .145
    elif name=='Train':
        # Long nose faces -Z in the supplied Dr14, +X in game.
        v -= (v.max(0)+v.min(0))/2
        v[:,1] -= v[:,1].min()
        scale=np.array([4.1,6.1,18.])/np.ptp(v,axis=0)
        v*=scale
        n=unit(n/scale)
    elif name=='Rockfall':
        v -= (v.max(0)+v.min(0))/2
        v[:,1] -= v[:,1].min()
        scale=np.array([3.3,2.12,3.5])/np.ptp(v,axis=0)
        v*=scale
        n=unit(n/scale)
    elif name=='Cone':
        v -= (v.max(0)+v.min(0))/2
        v[:,1] -= v[:,1].min()
        v *= .56/np.ptp(v[:,0])
    elif name in TRAFFIC:
        length,width,height=BODY[name]
        v -= (v.max(0)+v.min(0))/2
        v[:,1] -= v[:,1].min()
        scale=np.array([width,height,length])/np.ptp(v,axis=0)
        v*=scale
        n=unit(n/scale)
    elif name in SKIES:
        if name!='Night':
            v -= (v.max(0)+v.min(0))/2
        v /= np.ptp(v[:,0])/2
    elif name not in DRIVERS and name not in ('Garage','Farola','Start'):
        v -= (v.max(0)+v.min(0))/2
        v *= {'Coin':.56,'Varita':1.50,'Escoba':1.50,'Explosion':1.0,'Box':.84}.get(name,.8)/max(np.ptp(v,axis=0))
    rot = axis(name)
    return v@rot.T,n@rot.T

def driver_lod_cell(name,xyz):
    if name=='Emanem':
        # The eyelids are only a few millimetres in front of the eyes.
        front=(xyz[:,2:3]>.15)&(xyz[:,0:1]>.12)&(xyz[:,0:1]<.35)
        return np.where(front,.009,.045)
    return {'Burro':.050,'Mauricio':.069}.get(name,.059)

def cluster(v,f,cell,uv):
    """Decimate dense props by clustering vertices. Keep UV seams apart."""
    key = np.rint(v[:,:3]/cell).astype(np.int32)
    # Separate texture islands can share positions. Contract their geometry
    # together first, keeping per-island UVs and tints for seam continuity.
    _,geom,n = np.unique(key,axis=0,return_inverse=True,return_counts=True)
    geom = geom.ravel()
    pos = np.stack([np.bincount(geom,x)/n for x in v[:,:3].T],axis=1)
    v = v.copy()
    v[:,:3] = pos[geom]
    if uv:
        key = np.column_stack([key,np.floor(v[:,6:8]*16).astype(np.int32)])
    _,inv,count = np.unique(key,axis=0,return_inverse=True,return_counts=True)
    inv = inv.ravel()
    v = np.stack([np.bincount(inv,x)/count for x in v.T],axis=1)
    f = inv[f]
    f = f[np.all(f!=np.roll(f,1,axis=1),axis=1)]
    f = f[np.unique(np.sort(f,axis=1),axis=0,return_index=True)[1]]
    v[:,3:6] = unit(v[:,3:6])
    return v,f

def wheels():
    """A small lathed tyre and stepped alloy hub for each open wheel arch."""
    rubber = [.020,.023,.031,1]
    rim = [.48,.51,.57,1]
    dark = [.052,.063,.078,1]
    red = [.76,.013,.023,1]
    rings = [(0,-.12,dark),(.87,-.12,rubber),(.97,-.085,rubber),(1,-.06,rubber),
             (1,.063,rubber),(.95,.095,rubber),(.82,.115,rubber),(.7,.115,rubber),
             (.68,.115,rim),(.56,.114,rim),(.49,.09,dark),(.33,.092,dark),
             (.29,.123,rim),(.19,.13,rim),(.17,.132,red),(0,.138,red)]
    verts,faces = [],[]
    steps = 16
    for x,y,r in [(-.664,.6,.295),(.712,.58,.273)]:
        for sign in (-1,1):
            off = len(verts)
            for i,(radius,lateral,tint) in enumerate(rings):
                for j in range(steps):
                    a = 2*np.pi*j/steps
                    c,s = np.cos(a),np.sin(a)
                    side = -1. if i<2 else (0. if i<5 else 1.)
                    radial = 1. if 1<=i<=5 else .0
                    norm = unit(np.array([radial*c,side*sign,radial*s]))
                    verts.append([x+r*radius*c,sign*(y+lateral),r*(1+radius*s),*norm,0,0,*tint])
                    if i>0:
                        a = off+i*steps+j
                        b = off+i*steps+(j+1)%steps
                        faces.extend([(a,b,a-steps),(a-steps,b,b-steps)])
    return np.array(verts),np.array(faces,dtype=np.int32)

def barrel_badges():
    """Four embossed question marks on the staves, using one untextured draw."""
    rows = ('01110','11011','00011','00110','00100','00000','00100')
    verts,faces=[],[]
    def corner(x,z,r,color):
        angle=theta-(x-2.5)*.142
        c,s=np.cos(angle),np.sin(angle)
        verts.append([r*c,r*s,(3.5-z)*.049,c,s,0.,0.,0.,*color,1.])
    for theta in np.arange(4)*np.pi/2:
        for j in range(-1,8):
            for i in range(-1,6):
                edge=i in (-1,5) or j in (-1,7)
                if i in (-1,5) and j in (-1,7):continue
                tint=([.02,.73,.73] if edge else
                      [1.,.74,.08] if rows[j][i]=='1' else [.009,.021,.055])
                n=len(verts)
                for x,z in [(i,j),(i+1,j),(i+1,j+1),(i,j+1)]:
                    corner(x,z,.369-.013*abs(3.5-z),tint)
                faces.extend([(n,n+1,n+2),(n,n+2,n+3)])
    return np.array(verts),np.array(faces,dtype=np.int32)

def srgb(color):
    rgb = np.clip(color[:,:3],0,1)
    rgb = np.where(rgb<=.0031308,12.92*rgb,1.055*rgb**(1/2.4)-.055)
    return np.rint(255*np.column_stack([rgb,np.clip(color[:,3],0,1)])).astype('u1')

def texture(scene,tex,masked,low):
    img = scene.image(tex)
    if scene.name=='Canyon' and tex in (1,2):
        # The glTF exporter stripped the opacity channel on both foliage cards.
        # Their original PNGs are supplied in the sibling FBX archive.
        with zipfile.ZipFile(scene.path.with_name('nfs-carbon-canyon-racer.zip')) as z:
            data = z.read('textures/Map__8.png' if tex==1 else 'textures/Map__11.png')
        img = Image.open(BytesIO(data)).convert('RGBA').resize(img.size,Image.Resampling.LANCZOS)
    limit = 2048 if scene.name=='Stars' else 1024 if scene.name in MAPS or scene.name in ('Garage','Start','Space') else 512
    if scene.name=='Kalimari' and tex in (7,8):
        # Alpha was stripped on both the trackbed and fences. The owner's
        # texture archive contains the original mask and mirrored sleepers.
        with zipfile.ZipFile(scene.path.with_name('3ds-mario-kart-7-n64-kalimari-desert.zip')) as z:
            raw=z.read('textures/n64kd_saku01.png' if tex==7 else 'textures/n64kd_senro01.png')
        img=Image.open(BytesIO(raw)).convert('RGBA')
        if tex==8:
            # UE's shared sampler repeats. Encode GL_MIRRORED_REPEAT in the tile.
            pixels=np.asarray(img)
            pixels=np.vstack([pixels,pixels[::-1]])
            img=Image.fromarray(np.hstack([pixels,pixels[:,::-1]]))
    if scene.name=='Train': limit=1024
    if scene.name=='Puchi': limit=384
    if low:
        limit = 128
    if img.mode in ('RGBA','LA','P') or 'transparency' in img.info:
        img = img.convert('RGBA')
        if img.getchannel('A').getextrema()[0]==255:
            img = img.convert('RGB')
    else:
        img = img.convert('RGB')
    if scene.name=='Bala':
        # Preserve the 64 x 32 pixel art under bilinear filtering in the engine.
        img=img.resize((limit,limit//2),Image.Resampling.NEAREST)
    else:
        img.thumbnail((limit,limit),Image.Resampling.LANCZOS)
    if img.mode=='RGBA' and masked:
        mask = img.getchannel('A')
        if mask.getextrema()[1]<64:
            img = img.convert('RGB')
    output = BytesIO()
    img.save(output,format='PNG',compress_level=6)
    return output.getvalue(),img.mode=='RGBA'

def split(name,key,v,f):
    # Split large sections into spatial cells. Tiny batches keep one draw per material.
    if name not in MAPS or len(f)<1800:
        yield key,v,f
        return
    size = {'Castle':185,'Chavoltepec':135,'Rocky':244,'Canyon':260}.get(name,155)
    centers = v[f,:2].mean(axis=1)
    grid = np.floor((centers-centers.min(axis=0))/size).astype(int)
    cells = grid[:,0]+grid[:,1]*(1+grid[:,0].max())
    for c in np.unique(cells):
        verts,ix = np.unique(f[cells==c],return_inverse=True)
        yield key,v[verts],ix.reshape(-1,3)

def atlas(groups,images,low):
    """Pack small vehicle/driver texture groups, keeping mask and opaque passes apart."""
    if len(images)<2:
        return groups,images
    new = defaultdict(list)
    out = []
    for flags in sorted({k[1] for k in groups}):
        tiles = []
        for (tex,kind),parts in groups.items():
            if kind!=flags:
                continue
            if tex<0:
                new[(-1,flags)].extend(parts)
                continue
            source = Image.open(BytesIO(images[tex])).convert('RGBA')
            uv = np.vstack([v[:,6:8] for v,_ in parts])
            minimum = np.floor(uv.min(axis=0)+.00001)
            copies = np.maximum(1,np.ceil(uv.max(0)-minimum-.00001)).astype(int)
            if not flags and (copies.max()>2 or np.ptp(uv,axis=0).max()<.0001):
                # Highly repeated dark trim and single-sample flat paint on the fast car.
                colors = np.asarray(source)
                for v,f in parts:
                    texels = np.floor((v[:,6:8]%1)*source.size).astype(int)
                    x,y = texels.T
                    c = colors[y%source.height,x%source.width,:3].astype(float)/255.
                    v[:,8:11] *= np.where(c<=.04045,c/12.92,((c+.055)/1.055)**2.4)
                    v[:,6:8] = 0
                    new[(-1,flags)].append((v,f))
                continue
            tiles.append((parts,source,minimum,copies))
        if not tiles:
            continue
        if len(tiles)==1:
            parts,src,_,_ = tiles[0]
            new[(len(out),flags)].extend(parts)
            page = src
        else:
            cols = 2
            rows = (len(tiles)+cols-1)//cols
            side = min(128 if low else 512,max(max(src.size) for _,src,_,_ in tiles))
            page = Image.new('RGBA',(side*cols,side*rows))
            for slot,(parts,src,minimum,copies) in enumerate(tiles):
                dx = (slot%cols)*side
                dy = (slot//cols)*side
                units = np.minimum(src.size,(side-4)//copies)
                img = np.asarray(src.resize(tuple(units),Image.Resampling.LANCZOS))
                tile = np.tile(img,(copies[1],copies[0],1))
                edge = np.pad(tile,((2,2),(2,2),(0,0)),mode='wrap')
                page.paste(Image.fromarray(edge),(dx,dy))
                for v,f in parts:
                    v[:,6:8] = ((v[:,6:8]-minimum)*units+[dx+2,dy+2])/page.size
                    new[(len(out),flags)].append((v,f))
        buffer = BytesIO()
        if not flags&1:
            page = page.convert('RGB')
        page.save(buffer,format='PNG')
        out.append(buffer.getvalue())
    return new,out

def finish(name,key,pieces,low):
    verts,faces,offset = [],[],0
    for v,f in pieces:
        verts.append(v)
        faces.append(f+offset)
        offset += len(v)
    v,f = np.vstack(verts),np.vstack(faces)
    if name=='Start' and key[0]>=0 and len(v)==4550:
        # Two 91 x 25 panels. Keep both faces, their UVs and their edge rows.
        grid = np.arange(len(v)).reshape(2,25,91)[:,::2,::3]
        a,b = grid[:,:-1,:-1].ravel(),grid[:,:-1,1:].ravel()
        c,d = grid[:,1:,1:].ravel(),grid[:,1:,:-1].ravel()
        f = np.vstack([np.column_stack([a,b,c]),np.column_stack([a,c,d])])
    elif name=='Start' and key[0]<0:
        v,f = cluster(v,f,.017,False)
    elif name=='Puchi':
        cell = np.where(v[:,2:3]>.59,.038,.061) if low else np.where(v[:,2:3]>.59,.0165,.026)
        v,f = cluster(v,f,cell,key[0]>=0)
    elif name=='Train' and key[0]>=0:
        # Four copies of the vehicle can be on screen at a crossing.
        v,f = cluster(v,f,.046,True)
    elif name=='Buddha':
        # Keep the four expressions and the scanner's UV seams in one draw.
        v,f = cluster(v,f,.019,True)
    elif name=='Explosion':
        v,f = cluster(v,f,.022,False)
    elif low and len(f)>120:
        cell = .104 if name in VEHICLES else driver_lod_cell(name,v[:,:3])
        v,f = cluster(v,f,cell,key[0]>=0)
    elif name in ('Diego','Pina','Pizza','Burrito','Torta','MotoNew') and len(f)>5000:
        cell = {'Diego':.018,'Pina':.019,'Pizza':.019,'Burrito':.024,'Torta':.018,'MotoNew':.026}[name]
        if name=='Diego':
            cell = np.where(v[:,2:3]>.81,.0075,.018)
        v,f = cluster(v,f,cell,key[0]>=0)
    elif name=='Moto' and len(f)>5000:
        # The imported faceted geometry repeats almost every corner.
        key2 = np.round(v[:,[0,1,2,8,9,10]],5)
        _,ids,inv = np.unique(key2,axis=0,return_index=True,return_inverse=True)
        f = inv.ravel()[f]
        n = np.stack([np.bincount(inv.ravel(),x) for x in v[:,3:6].T],axis=1)
        v = v[ids]
        v[:,3:6] = unit(n)
    a,b,c = v[f,:3].transpose(1,0,2)
    face = np.cross(b-a,c-a)
    keep = np.linalg.norm(face,axis=1)>1.e-11
    flip = np.einsum('ij,ij->i',face,v[f,3:6].sum(axis=1))>0
    f[flip] = f[flip,::-1]
    f = f[keep]
    if not len(f):
        return
    verts,ix = np.unique(f,return_inverse=True)
    v,f = v[verts],ix.reshape(-1,3)
    invalid = np.linalg.norm(v[:,3:6],axis=1)<1.e-5
    if np.any(invalid):
        v[invalid,3:6] = [0,0,1]
    v[:,3:6] = unit(v[:,3:6])
    yield from split(name,key,v,f)

def build(name,low=False):
    s = Scene(name)
    pilot_height = 1.
    if name in DRIVERS:
        if name in CHAINS:
            y = np.concatenate([s.geom(i,m,a)[0][:,1] for i,m,p,a,mat in s.pieces()
                                if p.get('material') not in HIDDEN.get(name,())])
            pilot_height = np.ptp(y)
        pose(s)
    masks = OUTPUT.parent/'Tracks'/'skip.json'
    remove = np.asarray(json.loads(masks.read_text(encoding='utf-8-sig')).get(name,[]) if masks.exists() and name in MAPS else [],dtype=int)
    groups = defaultdict(list)
    images,lookup = [],{}
    rockCuts=[]
    parts = []
    node_ids=[]
    offset = 0
    for i,m,p,attr,mat in s.pieces():
        node = s.nodes[i].get('name','')
        f = (s.acc(p['indices']).reshape(-1,3).astype(np.int32) if 'indices' in p
             else np.arange(len(s.acc(attr['POSITION']))).reshape(-1,3))
        lo,offset = offset,offset+len(f)
        if name in TRAFFIC and node.startswith('Plane'): continue  # remove baked ground shadow quad
        if p.get('material') in HIDDEN.get(name,()):
            continue
        if name=='WildWing' and 'LOD0' not in node:
            continue
        if len(remove):
            mask = np.ones(len(f),bool)
            mask[remove[(remove>=lo)&(remove<offset)]-lo] = False
            if name=='Rocky':cutFaces=f[~mask].copy()
            f = f[mask]
        if not len(f):
            continue
        xyz,nor = s.geom(i,m,attr)
        if name=='Meteoro' and p.get('material')==9:
            xyz=xyz.copy();nor=nor.copy()
            xyz[:,1]/=.145
            nor[:,1]*=.145
        pbr = mat.get('pbrMetallicRoughness',{})
        base = pbr.get('baseColorTexture',mat.get('emissiveTexture',{}))
        factor = pbr.get('baseColorFactor',[1.,1.,1.,1.])
        if not pbr and name in ('Jenny','Pill'):
            spec = mat.get('extensions',{}).get('KHR_materials_pbrSpecularGlossiness',{})
            base = spec.get('diffuseTexture',base)
            factor = spec.get('diffuseFactor',factor)
        if name=='MotoNew' and max(factor[:3])==0:
            # The source uses black metallic paint and separate emissive cyan
            # wheel strips. Bake both into the stock two-pass kart material.
            factor=[*mat.get('emissiveFactor',[.038,.055,.082]),1.]
        if name=='Puchi' and p.get('material')==6:
            # Transparent lenses cannot use the opaque kart shader.
            continue
        if name=='Night':
            factor = [1.,1.,1.,1.]
        if factor[3] < .05:
            continue
        key = 'TEXCOORD_'+str(base.get('texCoord',0))
        uv = s.acc(attr[key]) if key in attr else np.zeros((len(xyz),2))
        color = np.broadcast_to(np.array(factor,dtype=float),(len(xyz),4)).copy()
        if name=='Explosion':
            radius=np.linalg.norm((xyz-[0.,4.,24.])/[54.,43.,45.],axis=1)
            color[:,:3]=np.column_stack([np.ones(len(xyz)),
                                        np.clip(1.07-radius*.87,.08,.92),
                                        np.clip(.50-radius*.55,.005,.34)])
        if 'COLOR_0' in attr:
            rgba = s.acc(attr['COLOR_0'])
            color[:,:rgba.shape[1]] *= rgba
        masked = (mat.get('alphaMode','OPAQUE') in ('BLEND','MASK') or
                  (name=='Tori' and p.get('material')==6) or
                  (name=='Canyon' and p.get('material') in (1,2)) or
                  (name=='Kalimari' and p.get('material') in (6,7)))
        flags = 2 if name in SKIES or name in ('Box','Explosion') or max(mat.get('emissiveFactor',[0]))>.12 or mat.get('name')=='ventanas_glow' else 0
        if name=='Meteoro' and p.get('material')==15:flags=2
        texid = -1
        if 'index' in base:
            tex = base['index']
            source = s.doc['textures'][tex]['source']
            if source not in lookup:
                data,alpha = texture(s,tex,masked,low)
                lookup[source] = len(images),alpha
                images.append(data)
            texid,alpha = lookup[source]
            if alpha and (masked or name in ('Space','Galaxy')):
                flags |= 1
        if name=='Kalimari' and mat['name']=='kd_senro01':uv=uv*.5
        if name=='Rocky':rockCuts.append(cutFaces)
        parts.append(((texid,flags),np.column_stack([xyz,nor,uv,color]),f))
        if name in CUSTOM:node_ids.append(np.full(len(xyz),i))
    vv = np.vstack([v for _,v,_ in parts])
    if node_ids:s.virtual_nodes=np.concatenate(node_ids)
    vv[:,:3],vv[:,3:6] = regularize(s,vv[:,:3],vv[:,3:6],pilot_height)
    if name=='Sahur':
        key,vertices,_=parts[0]
        parts[0]=(key,vertices,s.sahur_faces)
    if name=='Rocky':
        from embankment import repairs
        originals=[]
        cursor=0
        for (key,v,f),cuts in zip(parts,rockCuts):
            originals.append((key,vv[cursor:cursor+len(v)],cuts))
            cursor+=len(v)
        for key,pair in repairs(OUTPUT.parent/'Tracks',originals):
            groups[key].append(pair)
    begin = 0
    for key,v,f in parts:
        groups[key].append((vv[begin:begin+len(v)],f))
        begin += len(v)
    if name=='WildWing':
        groups[(-1,0)].append(wheels())
    if name in TRAFFIC:
        if name=='TrafficVan':
            vv[:,8:11]*=[.28,.70,1.]
        groups[(-1,2)].append(traffic_lamps(name))
    if name=='London':
        from london_bridge import viaduct
        from london_windows import windows
        viaduct(groups,OUTPUT.parent/'Tracks')
        windows(groups,OUTPUT.parent/'Tracks')
    if name=='Kalimari':
        from railway import junctions
        junctions(groups,OUTPUT.parent/'Tracks')
    if name=='Train':
        from railway import train_lenses
        groups[(-1,2)].append(train_lenses())
    if name=='Box':
        groups[(-1,2)].append(barrel_badges())
    # Jenny uses three textures with independent wrapping in both UV axes.
    if name in VEHICLES or (name in DRIVERS and name!='Jenny'):
        groups,images = atlas(groups,images,low)
    sections = [part for key,pieces in groups.items() for part in finish(name,key,pieces,low)]
    assert sections
    name += '_Low' if low else ''
    target = OUTPUT / (name+'.pkm')
    with target.open('wb') as out:
        out.write(struct.pack('<II',0x314D4B50,len(images)))
        for img in images:
            out.write(struct.pack('<I',len(img)))
            out.write(img)
        out.write(struct.pack('<I',len(sections)))
        for (tid,flags),v,f in sections:
            assert np.isfinite(v).all()
            out.write(struct.pack('<iIII',tid,flags,len(v),f.size))
            packed = np.empty(len(v),dtype=VERTEX)
            packed['v'] = v[:,:8]
            packed['color'] = srgb(v[:,8:])
            out.write(packed.tobytes())
            out.write(f.astype('<u4').tobytes())
    print(f'{name:14} {offset:7} -> {sum(len(f) for _,_,f in sections):6} tris  {len(images):2} PNG  {len(sections):3} sections  {target.stat().st_size/1048576:5.2f} MiB',flush=True)

if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('models',nargs='*',help='Model ids to rebuild, default all')
    args = parser.parse_args()
    OUTPUT.mkdir(exist_ok=True,parents=True)
    for model in args.models or ASSETS:
        build(model)
        if model in VEHICLES or model in DRIVERS:
            build(model,low=True)
