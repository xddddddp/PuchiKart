"""Read only the glTF 2.0 channels used by this pack. No DCC or engine required."""
from pathlib import Path
from io import BytesIO
import json
import os
import struct
import zipfile
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
OUTPUT = Path(__file__).resolve().parents[2] / 'Content' / 'Puchi' / 'Models'
MAPS = {'London':'london-city.zip','Kalimari':'3ds_-_mario_kart_7_-_n64_kalimari_desert','Castle':'el_chavo_kart_mobile_castle', 'Chavoltepec':'el_chavo_kart_mobile_-_chavoltepecchapultepec',
        'Canyon':'nfs_carbon_canyon_racer','Rocky':'nfs_iii_hot_pursuit_-_rocky_pass',
        'Misty':'play_misty_for_me','Galaxy':'super-star-kartz-ds-gallaxhars-spaceship.zip',
        'Meteoro':'map_tkgcz','Turnpike':'n64_toads_turnpike','Banshee':'n64_banshee_boardwalk'}
DRIVERS = {'DonRamon':'-_el_chavo_kart_2015__don_ramon', 'Barriga':'barriga_rig_el_chavo',
           'Chaves':'chaves', 'Chilindrina':'chilindrina_rig_mixamo_el_chavo', 'Diego':'Diego_vega_rig',
           'Florinda':'florinda_rig_el_chavo',
           'Jaimito':'jaimito_rig_mixamo_el_chavo', 'Jirafales':'jirafales_rig_el_chavo',
           'Asuka':'neon_genesis_evangelion-asuka_langley_sohryurig',
           'Alex':'super-star-kartz-alex.zip', 'Burro':'super-star-kartz-donkey.zip',
           'Nono':'el_chavo_kart_nono_junior', 'Mauricio':'super_mario_64_toad',
           'Fasu':'hermione_granger','Puchi':'Puchi12','Jenny':'jenny_ps2_version','Nermal':'nermal',
           'Harry':'Harry','Tori':'tori','Emanem':'red_mms_over_wario','Sahur':'tung_tung_tung_sahur',
           'Subaru':'Subaru','Bart':'Bart'}
VEHICLES = {'HotRod':'boom_karts_hot_rod','WildWing':'mkt_wild_wing',
            'SpeedStar':'sonic_and_sega__all-stars_racing_-_speed_star','Moto':'motorcycle-lowpoly.zip',
            'Junior':'el_chavo_kart_nono_junior','Jon':'jon_arbuckles_kart_speed',
            'MotoNew':'motorcycle','Bala':'minecraft_minecart_2nd','BulletBike':'BulletBike'}
SKIES = {'Night':'sky-night.zip','Stars':'skybox_of_constellations','Space':'sonic_colors_space'}
TRAFFIC = {'TrafficCar':'old_rusty_car_2','TrafficVan':'old_truck','TrafficTruck':'old_truck'}
PROPS = {'Train':'industrial_train_dr14','Rockfall':'rock','Cone':'dystopian_bent_traffic_cone','Garage':'nfs-no-limits-garage.zip','Farola':'puchi-kart-farola-nocturna-ps1',
         'Start':'puchi-kart-manta','Box':'barril_-_ejercicio_6','Coin':'3_pesos',
         'Pill':'pill_capsule','Torta':'sandwich','Buddha':'buddha_-_four_faces',
         'Burrito':'burrito','Burger':'cat_burger','Gorra':'don_ramon_gorra_el_chavo',
         'Pizza':'pizza_sub','Quico':'quico_gorro','Pina':'pina','Varita':'varita_magicamagical_wad-',
         'Escoba':'escoba','Explosion':'explosion_action_effect_part'}
ASSETS = {**VEHICLES,**SKIES,**DRIVERS,**PROPS,**TRAFFIC,**MAPS}
DTYPES = {5120:'i1', 5121:'u1', 5122:'<i2', 5123:'<u2', 5125:'<u4', 5126:'<f4'}
SIZES = {'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16,'SCALAR':1}

def matrix(node):
    if 'matrix' in node:
        return np.array(node['matrix']).reshape(4,4).T
    m = np.eye(4)
    m[:3,3] = node.get('translation', [0,0,0])
    x,y,z,w = node.get('rotation',[0,0,0,1])
    m[:3,:3] = np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],
                         [2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],
                         [2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]]) * node.get('scale',[1,1,1])
    return m

def unit(a):
    return a / np.maximum(np.linalg.norm(a,axis=-1,keepdims=True),1.e-12)

def transform(x,m):
    return x @ m[:3,:3].T + m[:3,3]

class Scene:
    def __init__(self, name):
        self.name = name
        source = 'dance' if name=='Dance' else ASSETS[name]
        if not source.endswith('.zip'):
            source += '.glb'
        folder = os.environ.get('PK_MODEL_SOURCE')
        if folder:
            self.path = Path(folder) / source
        else:
            matches = sorted(ROOT.glob('*/'+source))
            self.path = matches[0] if matches else ROOT / source
        self.external = {}
        if source.endswith('.zip'):
            with zipfile.ZipFile(self.path) as z:
                raw = z.read(next(q for q in z.namelist() if q.lower().endswith('.glb')))
                self.external = {Path(q).name:z.read(q) for q in z.namelist() if q.lower().endswith(('.png','.jpg','.jpeg'))}
        else:
            raw = self.path.read_bytes()
        magic,version,length,jslen,kind = struct.unpack_from('<4sIII4s',raw)
        assert (magic,version,length,kind)==(b'glTF',2,len(raw),b'JSON')
        self.doc = json.loads(raw[20:20+jslen])
        self.buf = memoryview(raw)[28+jslen:]
        self.nodes = self.doc['nodes']
        self.mats = self.doc.get('materials',[])
        self.world = {}
        self.parents = {}
        def walk(i,parent):
            self.parents[i] = parent
            self.world[i] = (self.world[parent] if parent is not None else np.eye(4)) @ matrix(self.nodes[i])
            for child in self.nodes[i].get('children',[]):
                walk(child,i)
        for root in self.doc['scenes'][self.doc.get('scene',0)]['nodes']:
            walk(root,None)

    def view(self,k):
        v = self.doc['bufferViews'][k]
        start = v.get('byteOffset',0)
        return self.buf[start:start+v['byteLength']]

    def acc(self,k):
        a = self.doc['accessors'][k]
        d = np.dtype(DTYPES[a['componentType']])
        w = SIZES[a['type']]
        v = a['bufferView']
        stride = self.doc['bufferViews'][v].get('byteStride',w*d.itemsize)
        out = np.ndarray((a['count'],w),dtype=d,buffer=self.view(v),offset=a.get('byteOffset',0),strides=(stride,d.itemsize))
        if a.get('normalized'):
            out = np.maximum(out.astype(float)/np.iinfo(d).max,-1.)
        return out

    def image(self,tex):
        img = self.doc['images'][self.doc['textures'][tex]['source']]
        if 'bufferView' in img:
            return Image.open(BytesIO(self.view(img['bufferView'])))
        return Image.open(BytesIO(self.external[Path(img['uri']).name]))

    def pieces(self):
        for idx,m in self.world.items():
            node = self.nodes[idx]
            # The supplied cat exports include separate closed-eye lids
            # sitting over the open eyes. Keep one expression in every pass.
            if self.name in ('Nermal','Harry') and node.get('name','').startswith('o Eyelids_'):
                continue
            if 'mesh' not in node:
                continue
            for p in self.doc['meshes'][node['mesh']]['primitives']:
                if p.get('mode',4) != 4:
                    continue
                attributes = p['attributes']
                mat = p.get('material',-1)
                yield idx,m,p,attributes,self.mats[mat] if mat >= 0 else {}

    def skin(self,idx,attr,pos,norm):
        skin = self.doc['skins'][self.nodes[idx]['skin']]
        joints = np.array([self.world[j] for j in skin['joints']])
        bind = self.acc(skin['inverseBindMatrices']).reshape(-1,4,4).transpose(0,2,1)
        mats = (joints @ bind)[:,:3,:]
        weights = self.acc(attr['WEIGHTS_0'])
        ids = self.acc(attr['JOINTS_0'])
        out = np.zeros_like(pos,dtype=float)
        normal = np.zeros_like(out)
        for k in range(weights.shape[1]):
            sel = weights[:,k]>0
            if not np.any(sel):
                continue
            w = weights[sel,k,None]
            mm = mats[ids[sel,k]]
            out[sel] += w*(np.einsum('ijk,ik->ij',mm[:,:,:3],pos[sel])+mm[:,:,3])
            normal[sel] += w*np.einsum('ijk,ik->ij',mm[:,:,:3],norm[sel])
        return out,unit(normal)

    def geom(self,idx,m,attr):
        pos = self.acc(attr['POSITION'])
        norm = self.acc(attr['NORMAL']) if 'NORMAL' in attr else np.zeros_like(pos)
        if 'skin' in self.nodes[idx] and 'JOINTS_0' in attr:
            return self.skin(idx,attr,pos,norm)
        return transform(pos,m),unit(norm @ np.linalg.pinv(m[:3,:3]))
