"""Executed by Unreal's Python commandlet. Keep WAV/HDR sources outside Content."""
from pathlib import Path
import hashlib
import math
import random
import struct
import zlib
import unreal as ue

base = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).resolve()
generated = '/Game/PKGenerated'
editor = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
graph = ue.MaterialEditingLibrary
ready = base / 'Saved' / 'PKReady.txt'
ready.parent.mkdir(parents=True,exist_ok=True)
cache = ready.with_name('PKImportCache.txt')
log = ue.log
cache_in = set(cache.read_text('utf-8').splitlines()) if cache.exists() else set()
cache_out = []
signature = hashlib.sha256((base/'Tools'/'import_ue.py').read_bytes()).hexdigest()
for folder in [generated,generated+'/Audio',generated+'/Probes',generated+'/Surface']:
    if not editor.does_directory_exist(folder):
        editor.make_directory(folder)

def save(obj):
    if not editor.save_loaded_asset(obj, only_if_is_dirty=False):
        raise RuntimeError('Could not save '+obj.get_path_name())

def import_one(path, folder, required=True):
    dest=generated+'/'+folder
    name=dest+'/'+path.stem
    key=signature+' '+name+' '+hashlib.sha256(path.read_bytes()).hexdigest()
    cache_out.append(key)
    if key in cache_in and editor.does_asset_exist(name):
        return editor.load_asset(name)
    task=ue.AssetImportTask()
    for k,v in dict(filename=str(path),destination_path=dest,destination_name=path.stem,
                    automated=True,replace_existing=True,save=True).items():
        task.set_editor_property(k,v)
    tools.import_asset_tasks([task])
    obj=editor.load_asset(name) if editor.does_asset_exist(name) else None
    if not obj:
        if required: raise RuntimeError('Import failed for '+str(path))
        ue.log_warning('No reflection texture for '+name)
        return None
    if folder=='Audio':
        obj.set_editor_property('looping',path.stem in ('Idle','Motor'))
        save(obj)
    return obj

songs=sorted((base/'MediaSource').glob('*.wav'))
if len(songs)!=32: raise RuntimeError('Missing WAV sources. Extract the entire ZIP first.')
for sound in songs:
    import_one(sound,'Audio')
probes=[]
for hdr in sorted((base/'MediaSource'/'Probes').glob('*.hdr')):
    asset=import_one(hdr,'Probes',False)
    if isinstance(asset,ue.TextureCube): probes.append(asset)
if len(probes)!=5:
    ue.log_warning('Expected 5 TextureCube assets. Found %d. Missing maps will use a fallback.' % len(probes))
white=editor.load_asset('/Engine/EngineResources/WhiteSquareTexture')
if not white: raise RuntimeError('WhiteSquareTexture not available in engine.')

def asphalt_png():
    """Tileable asphalt under the road UVs. One texture drives both color and roughness."""
    rng=random.Random(103)
    w,h=512,256
    patches=[[rng.random() for _ in range(16)] for _ in range(8)]
    data=bytearray()
    for y in range(h):
        data.append(0)  # unfiltered PNG row
        v=y/32
        j=int(v); j2=(j+1)%8
        b=v-j; b=b*b*(3-2*b)
        bend=math.sin(math.tau*y/h)*3+math.sin(math.tau*2*y/h)
        for x in range(w):
            u=x/32
            i=int(u); i2=(i+1)%16
            a=u-i; a=a*a*(3-2*a)
            wet=((1-a)*patches[j][i]+a*patches[j][i2])*(1-b)+((1-a)*patches[j2][i]+a*patches[j2][i2])*b
            tread=abs(abs((x+64+bend)%128-64)-21)
            grit=(rng.random()-.5)*41+(rng.random()-.5)*24
            stone=17 if rng.random()<.026 else 0
            tone=int(200-45*wet+grit+stone-30*max(0.,1-tread/5.5))
            q=max(0,min(251,tone))
            data.extend((q,q+1,q+3))
    def chunk(k,v):
        return struct.pack('>I',len(v))+k+v+struct.pack('>I',zlib.crc32(k+v))
    header=struct.pack('>IIBBBBB',w,h,8,2,0,0,0)
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',header)+
            chunk(b'IDAT',zlib.compress(bytes(data),6))+chunk(b'IEND',b''))

asphalt=ready.with_name('StreetAsphalt.png')
asphalt.write_bytes(asphalt_png())
grain=import_one(asphalt,'Surface')

def make(kind):
    name='M_'+kind
    path=generated+'/'+name
    key=signature+' '+name+' '+str(len(probes))
    cache_out.append(key)
    if key in cache_in and editor.does_asset_exist(path): return
    if editor.does_asset_exist(path):
        mat=editor.load_asset(path)
        graph.delete_all_material_expressions(mat)
    else:
        mat=tools.create_asset(name,generated,ue.Material,ue.MaterialFactoryNew())
    if not mat: raise RuntimeError(path)
    mat.set_editor_property('two_sided',True)
    if kind=='Cutout':
        mat.set_editor_property('blend_mode',ue.BlendMode.BLEND_MASKED)
        mat.set_editor_property('opacity_mask_clip_value',0.28)
    if kind=='Shadow':
        mat.set_editor_property('blend_mode',ue.BlendMode.BLEND_TRANSLUCENT)
    if kind=='Haze':
        mat.set_editor_property('blend_mode',ue.BlendMode.BLEND_ADDITIVE)
    if kind in ('Sky','Glow','Haze','Shadow'):
        mat.set_editor_property('shading_model',ue.MaterialShadingModel.MSM_UNLIT)
    def node(what,x,y,**attrs):
        nd=graph.create_material_expression(mat,getattr(ue,'MaterialExpression'+what),x,y)
        for k,v in attrs.items(): nd.set_editor_property(k,v)
        return nd
    def wire(a,b,pin,out=''):
        if not graph.connect_material_expressions(a,out,b,pin):
            raise RuntimeError('Invalid connection to '+pin+' in '+name)
    def plug(a,prop,out=''):
        if not graph.connect_material_property(a,out,getattr(ue.MaterialProperty,'MP_'+prop)):
            raise RuntimeError('Invalid material property '+prop+' in '+name)
    def scalar(param,value,x,y):
        return node('ScalarParameter',x,y,parameter_name=param,default_value=value)
    def mul(a,b,x,y):
        c=node('Multiply',x,y)
        wire(a,c,'A');wire(b,c,'B')
        return c
    vertex=node('VertexColor',-1550,-180)
    st=ue.MaterialSamplerType.SAMPLERTYPE_COLOR if white.get_editor_property('srgb') else ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    tex=node('TextureSampleParameter2D',-1550,90,texture=white,parameter_name='Albedo',sampler_type=st)
    base_color=mul(vertex,tex,-1210,-100)
    energy=scalar('Energy',1.,-1250,470)
    if kind=='Track':
        # Retain the original map textures and mute their color only in the shader.
        weights=node('Constant3Vector',-1250,-490,constant=ue.LinearColor(.28,.58,.14,1.))
        luma=node('DotProduct',-990,-430)
        wire(base_color,luma,'A');wire(weights,luma,'B')
        tint=node('LinearInterpolate',-740,-285)
        wire(luma,tint,'A');wire(base_color,tint,'B')
        wire(node('Constant',-1000,-570,r=.63),tint,'Alpha')
        base_color=tint
    if kind=='Haze':
        hue=node('VectorParameter',-1250,-400,parameter_name='Tint',default_value=ue.LinearColor(1.,1.,1.,1.))
        base_color=mul(base_color,hue,-830,-260)
    if kind=='Road':
        st_grain=(ue.MaterialSamplerType.SAMPLERTYPE_COLOR if grain.get_editor_property('srgb')
                  else ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        grit=node('TextureSample',-1580,-700,texture=grain,sampler_type=st_grain)
        base_color=mul(base_color,grit,-820,-130)
        wet=node('Multiply',-960,-590)
        wire(grit,wet,'A','R');wire(node('Constant',-1220,-510,r=.51),wet,'B')
        plug(wet,'ROUGHNESS')
    if kind=='Cutout':
        mask=node('Multiply',-600,760)
        wire(tex,mask,'A','A');wire(vertex,mask,'B','A')
        plug(mask,'OPACITY_MASK')
    if kind in ('Haze','Shadow'): plug(vertex,'OPACITY','A')
    if kind in ('Glow','Haze','Sky','Shadow'):
        plug(mul(base_color,energy,-440,100),'EMISSIVE_COLOR')
    else:
        plug(base_color,'BASE_COLOR')
        if kind!='Road':
            plug(node('Constant',-390,-270,r=.33 if kind=='Shell' else .76),'ROUGHNESS')
        ambient=node('Constant',-950,300,r={'Shell':.37,'Track':.164,'Cutout':.24,'Road':.095}[kind])
        em=mul(base_color,mul(ambient,energy,-690,310),-430,190)
        if kind in ('Shell','Cutout'):
            flash=scalar('Flash',0.,-1280,690)
            ice=node('Constant3Vector',-990,735,constant=ue.LinearColor(.48,1.34,1.53,1.))
            pulse=mul(flash,ice,-690,680)
            bright=node('Add',-280,570)
            wire(em,bright,'A');wire(pulse,bright,'B')
            em=bright
        if probes and kind in ('Road','Shell'):
            try:
                direction=node('ReflectionVectorWS',-1550,1050)
                cube=node('TextureSampleParameterCube',-1210,1050,parameter_name='NightProbe',texture=probes[0],
                          sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
                wire(direction,cube,'')
                amount=scalar('ProbeScale',.104 if kind=='Road' else .071,-950,1280)
                sheen=mul(cube,amount,-680,1060)
                total=node('Add',-190,340)
                wire(em,total,'A');wire(sheen,total,'B')
                em=total
            except Exception as exc:
                ue.log_warning('Using ambient lighting without cube for '+kind+' '+str(exc))
        plug(em,'EMISSIVE_COLOR')
    graph.recompile_material(mat)
    save(mat)

for style in ('Shell','Track','Road','Glow','Sky','Cutout','Haze','Shadow'):
    make(style)
cache.write_text('\n'.join(cache_out),encoding='utf-8')
ready.write_text('Puchi Kart | %d sounds | %d probes | 8 materials\n'%(len(songs),len(probes)),encoding='utf-8')
log('PK_IMPORT_OK '+ready.read_text('utf-8'))
