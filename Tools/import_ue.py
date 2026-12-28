"""Executed by Unreal's Python commandlet. Keep WAV/HDR sources outside Content."""
from pathlib import Path
from bisect import bisect_right
import hashlib
import json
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
diagnostics = ready.with_name('PKMaterials.json')
log = ue.log
cache_in = set(cache.read_text('utf-8').splitlines()) if cache.exists() else set()
cache_out = []
signature = hashlib.sha256((base/'Tools'/'import_ue.py').read_bytes()).hexdigest()
signature += ':'+str(ue.SystemLibrary.get_engine_version()).split('-')[0]
report = dict(version=6, signature=signature, complete=False, materials={}, probes={})

def record():
    diagnostics.write_text(json.dumps(report,indent=2,ensure_ascii=False),encoding='utf-8')

record()
for folder in [generated,generated+'/Audio',generated+'/Probes',generated+'/Surface']:
    if not editor.does_directory_exist(folder):
        editor.make_directory(folder)

def save(obj):
    if not editor.save_loaded_asset(obj, only_if_is_dirty=False):
        raise RuntimeError('Could not save '+obj.get_path_name())

def import_one(path, folder):
    dest=generated+'/'+folder
    name=dest+'/'+path.stem
    key=signature+' '+name+' '+hashlib.sha256(path.read_bytes()).hexdigest()
    cache_out.append(key)
    expected={'Audio':ue.SoundWave,'Probes':ue.TextureCube,'Surface':ue.Texture2D}[folder]
    if key in cache_in and editor.does_asset_exist(name):
        existing=editor.load_asset(name)
        if isinstance(existing,expected):
            return existing
    task=ue.AssetImportTask()
    for k,v in dict(filename=str(path),destination_path=dest,destination_name=path.stem,
                    automated=True,replace_existing=True,save=True).items():
        task.set_editor_property(k,v)
    tools.import_asset_tasks([task])
    obj=editor.load_asset(name) if editor.does_asset_exist(name) else None
    if not isinstance(obj,expected):
        raise RuntimeError('Expected %s at %s, got %s. Check %s and the import log.' %
                           (expected.__name__,name,type(obj).__name__,path))
    if folder=='Audio':
        obj.set_editor_property('looping',path.stem in ('Idle','Motor','Rain'))
        save(obj)
    if folder=='Surface':
        # PKM PNGs are color maps, even when the importer guesses normal data.
        # Resize NPOT images instead of padding them and shifting UVs.
        obj.set_editor_property('compression_settings',ue.TextureCompressionSettings.TC_DEFAULT)
        obj.set_editor_property('srgb',True)
        obj.set_editor_property('power_of_two_mode',ue.TexturePowerOfTwoSetting.STRETCH_TO_POWER_OF_TWO)
        obj.set_editor_property('filter',ue.TextureFilter.TF_TRILINEAR)
        obj.set_editor_property('mip_gen_settings',ue.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
        save(obj)
    return obj

songs=sorted((base/'MediaSource').glob('*.wav'))
if len(songs)!=42 or not {'Radio0_5','Radio1_4','Radio2_3','Ident0','Ident1','Ident2','ItemHit','Warning','Rain'} <= {s.stem for s in songs}:
    raise RuntimeError('Expected 42 WAV files from Puchi Kart V6. Extract the entire ZIP first.')
for sound in songs:
    import_one(sound,'Audio')
probes=[]
circuits=('Chavoltepec','Castle','Rocky','Canyon','Galaxy','Misty','Meteoro','Banshee','Turnpike')
for circuit in circuits:
    hdr=base/'MediaSource'/'Probes'/(circuit+'.hdr')
    if not hdr.is_file():
        raise RuntimeError('Missing required HDR probe '+str(hdr))
    asset=import_one(hdr,'Probes')
    if asset.get_editor_property('srgb'):
        raise RuntimeError('Expected linear TextureCube for '+circuit)
    report['probes'][circuit]=asset.get_path_name()
    probes.append(asset)
    record()
# Cook the texture tables embedded at the start of each PKM1 file. This lets
# the hardware select a filtered mip instead of showing the full PNG at 100m.
# Object names follow the same rules as APKDriver::ReadModel.
source_tex=ready.parent/'PKAlbedos'
source_tex.mkdir(exist_ok=True)
report['albedos']=0
for model in sorted((base/'Content'/'Puchi'/'Models').glob('*.pkm')):
    with model.open('rb') as data:
        magic,count=struct.unpack('<4sI',data.read(8))
        if magic!=b'PKM1' or count>1024:
            raise RuntimeError('Bad model header '+model.name)
        for slot in range(count):
            size=struct.unpack('<I',data.read(4))[0]
            if not 0<size<=32*1024*1024:raise RuntimeError('Bad PNG size '+model.name)
            raw=data.read(size)
            if len(raw)!=size or raw[:8]!=b'\x89PNG\r\n\x1a\n':raise RuntimeError('Bad PNG '+model.name)
            png=source_tex/('T_'+model.stem+'_'+str(slot)+'.png')
            if not png.exists() or png.read_bytes()!=raw:png.write_bytes(raw)
            image=import_one(png,'Surface')
            if (not image.get_editor_property('srgb') or
                image.get_editor_property('mip_gen_settings')!=ue.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE):
                raise RuntimeError('Invalid color mip chain '+png.name)
            report['albedos']+=1
if not report['albedos']:raise RuntimeError('Missing PKM1 source textures')
record()
log('PK_MIPMAPS_OK '+str(report['albedos']))

def static_bounce(circuit, source, route, roofs):
    """Prepare the static scenery light per PKM vertex, in linear space.

    The procedural track has no unique UV layout. A small streamed table is
    indexed by original vertices instead. Lights affect nearby walls with
    quadratic falloff and the height horizon estimates sky occlusion. This
    runs once at preparation, before the game loads or starts rendering.
    """
    fields=struct.Struct('<6f12x')
    magic,count=struct.unpack_from('<4sI',source)
    if magic!=b'PKM1':raise ValueError('Unknown mesh '+circuit)
    offset=8
    for _ in range(count):
        offset+=4+struct.unpack_from('<I',source,offset)[0]
    chunks=struct.unpack_from('<I',source,offset)[0]
    offset+=4
    vertices=[]
    for _ in range(chunks):
        _,_,nv,ni=struct.unpack_from('<iIII',source,offset)
        offset+=16
        vertices.extend(fields.iter_unpack(source[offset:offset+36*nv]))
        offset+=36*nv+4*ni
    if not vertices or offset!=len(source):raise ValueError('Invalid mesh '+circuit)

    # Same road profile and pole spacing as Geometry and RoadLightPK.
    line=[tuple(map(float,row.split(','))) for row in route.splitlines() if row.strip()]
    cover=[tuple(map(float,row.split(','))) for row in roofs.splitlines() if row.strip()]
    line.append(line[0])
    arc=[0.]
    for a,b in zip(line,line[1:]):
        arc.append(arc[-1]+math.dist(a[:3],b[:3]))
    length=arc[-1]

    def at(distance):
        distance%=length
        i=bisect_right(arc,distance)-1
        t=(distance-arc[i])/(arc[i+1]-arc[i])
        return tuple(x+(y-x)*t for x,y in zip(line[i],line[i+1]))

    lights={}
    haunted=circuit=='Banshee'
    hues=((.19,.93,.61),(.36,.55,.91)) if haunted else ((1.,.44,.155),(.285,.5,1.))
    if circuit!='Meteoro':
        for j,s in enumerate(range(0,math.ceil(length-12.),66 if haunted else 33)):
            if any(a*length-.8<s<b*length+.8 for a,b in cover):continue
            x,y,z,r=at(s)
            left,right=at(s-2.8),at(s+2.8)
            bearing=math.atan2(right[1]-left[1],right[0]-left[0])
            d=(r-1.07)*(-1 if j%2 else 1)
            x,y=x-math.sin(bearing)*d,y+math.cos(bearing)*d
            for dx in (-1,0,1):
                for dy in (-1,0,1):
                    key=math.floor(x/18)+dx, math.floor(y/18)+dy
                    lights.setdefault(key,[]).append((x,y,z+3.71,hues[j%2]))

    # Coarse horizon of surrounding scenery. Group duplicate positions from
    # material seams; never change alpha masks or the original surface color.
    heights={}
    for x,y,z,*_ in vertices:
        k=math.floor(x*.5),math.floor(y*.5)
        heights[k]=max(z,heights.get(k,z))
    horizon={}
    table=bytearray(struct.pack('<4sII',b'PKL1',len(source),len(vertices)))
    for x,y,z,nx,ny,nz in vertices:
        a,b,c=math.floor(x*.5),math.floor(y*.5),math.floor(z)
        cell=a,b,c
        if cell not in horizon:
            shade=0.
            for dx,dy in ((1,0),(-1,0),(0,1),(0,-1),(1,1),(1,-1),(-1,1),(-1,-1)):
                front=heights.get((a+dx,b+dy),c)-c-1.
                far=heights.get((a+3*dx,b+3*dy),c)-c-1.
                shade+=min(1.,max(0.,front*.24,far*.089))
            horizon[cell]=shade*.058
        occlusion=min(.65,horizon[cell]+.09*(1.-nz))
        r,g,blue=(.002,.009,.009) if haunted else (.004,.007,.016)
        for lx,ly,lz,hue in lights.get((math.floor(x/18),math.floor(y/18)),()):
            dx,dy,dz=lx-x,ly-y,lz-z
            d2=dx*dx+dy*dy+dz*dz
            if d2>=324.:continue
            facing=max(0.,(dx*nx+dy*ny+dz*nz)/math.sqrt(.01+d2))
            power=(.28+.72*facing)*min(.47,6.2*(1.-d2/324.)**2/(5.+d2))
            r+=power*hue[0];g+=power*hue[1];blue+=power*hue[2]
        table.extend(min(255,round(q*255.)) for q in (r,g,blue,occlusion))
    return bytes(table)

# DirectoriesToAlwaysStageAsUFS includes Content/Puchi in the packaged game.
baked=base/'Content'/'Puchi'/'Baked'
baked.mkdir(parents=True,exist_ok=True)
report['baked']={}
for circuit in circuits:
    model=(baked.parent/'Models'/(circuit+'.pkm')).read_bytes()
    guide=(baked.parent/'Tracks'/(circuit+'.csv')).read_bytes()
    ceiling=(baked.parent/'Tracks'/(circuit+'_ceiling.csv')).read_bytes()
    target=baked/(circuit+'.pkb')
    key=signature+' '+circuit+' '+hashlib.sha256(model+guide+ceiling).hexdigest()
    table=target.read_bytes() if target.is_file() else b''
    if not table or key+' '+hashlib.sha256(table).hexdigest() not in cache_in:
        table=static_bounce(circuit,model,guide.decode('utf8'),ceiling.decode('utf8'))
        target.write_bytes(table)
    cache_out.append(key+' '+hashlib.sha256(table).hexdigest())
    report['baked'][circuit]=(len(table)-12)//4
    log('PK_BAKED '+circuit+' '+str(report['baked'][circuit])+' vertices')
record()

def asphalt_png(white=False,wood=False):
    """Tileable asphalt under the road UVs. One texture drives both color and roughness."""
    rng=random.Random(103)
    w,h=(8,8) if white else (512,256)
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
            if wood:
                # Sixteen weathered boards, with the grain running across the road.
                row=y%16
                grain_wave=math.sin(x*math.tau/128+row*.76)
                fibers=math.sin(2.8*row+grain_wave)+.4*math.sin(.7*row+x*math.tau/64)
                tone=int(172+12*fibers+17*math.sin(y//16*3.97)+.41*grit)
                if row==0 or (row in (5,11) and x%128 in (9,10,117,118)):tone=66
                elif row==1:tone+=25
                q=max(0,min(255,tone))
                data.extend((q,int(.92*q),int(.82*q)))
                continue
            q=max(0,min(251,tone))
            data.extend((255,255,255) if white else (q,q+1,q+3))
    def chunk(k,v):
        return struct.pack('>I',len(v))+k+v+struct.pack('>I',zlib.crc32(k+v))
    header=struct.pack('>IIBBBBB',w,h,8,2,0,0,0)
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',header)+
            chunk(b'IDAT',zlib.compress(bytes(data),6))+chunk(b'IEND',b''))

asphalt=ready.with_name('StreetAsphalt.png')
asphalt.write_bytes(asphalt_png())
grain=import_one(asphalt,'Surface')
boards=ready.with_name('PKBoards.png')
boards.write_bytes(asphalt_png(wood=True))
import_one(boards,'Surface')
flat=ready.with_name('PKWhite.png')
flat.write_bytes(asphalt_png(white=True))
white=import_one(flat,'Surface')

def make(kind):
    name='M_'+kind
    path=generated+'/'+name
    key=signature+' '+name+' '+str(len(probes))
    cache_out.append(key)
    if key in cache_in and editor.does_asset_exist(path):
        try:
            validate(kind,editor.load_asset(path))
            return
        except RuntimeError as error:
            ue.log_warning('PK_REBUILD '+name+' '+str(error))
    if editor.does_asset_exist(path):
        mat=editor.load_asset(path)
        graph.delete_all_material_expressions(mat)
    else:
        mat=tools.create_asset(name,generated,ue.Material,ue.MaterialFactoryNew())
    if not mat: raise RuntimeError(path)
    mat.set_editor_property('two_sided',True)
    mat.set_editor_property('blend_mode',ue.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property('shading_model',ue.MaterialShadingModel.MSM_DEFAULT_LIT)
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
        if not nd: raise RuntimeError(name+' cannot create '+what)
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
    def add(a,b,x,y):
        c=node('Add',x,y)
        wire(a,c,'A');wire(b,c,'B')
        return c
    def color(r,g,b,x,y):
        return node('Constant3Vector',x,y,constant=ue.LinearColor(r,g,b,1.))
    def single(what,a,x,y):
        c=node(what,x,y)
        wire(a,c,'')
        return c
    vertex=node('VertexColor',-1550,-180)
    st=ue.MaterialSamplerType.SAMPLERTYPE_COLOR if white.get_editor_property('srgb') else ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    tex=node('TextureSampleParameter2D',-1550,90,texture=white,parameter_name='Albedo',sampler_type=st)
    base_color=mul(vertex,tex,-1210,-100)
    # A live versioned parameter survives cooking and can be checked by the
    # game even if it was opened directly, without the preparation script.
    energy=scalar('PKV6Energy',1.,-1250,470)
    if kind=='Track':
        # Retain the original map textures and mute their color only in the shader.
        weights=node('Constant3Vector',-1250,-490,constant=ue.LinearColor(.28,.58,.14,1.))
        luma=node('DotProduct',-990,-430)
        wire(base_color,luma,'A');wire(weights,luma,'B')
        tint=node('LinearInterpolate',-740,-285)
        wire(luma,tint,'A');wire(base_color,tint,'B')
        wire(node('Constant',-1000,-570,r=.78),tint,'Alpha')
        base_color=tint
    if kind=='Sky':
        # The supplied star fields have a near-zero black point. A directional
        # gradient leaves the stars legible while separating dark silhouettes.
        direction=node('CameraVectorWS',-1950,-900)
        height=node('DotProduct',-1690,-920)
        wire(direction,height,'A');wire(color(0.,0.,1.,-1940,-770),height,'B')
        horizon=single('Abs',height,-1430,-950)
        horizon=mul(horizon,node('Constant',-1390,-755,r=2.7),-1190,-920)
        horizon=single('OneMinus',single('Saturate',horizon,-990,-920),-800,-920)
        mist=mul(horizon,color(.007,.012,.025,-830,-740),-600,-810)
        sky=add(mist,color(.0014,.0025,.0075,-680,-560),-440,-660)
        base_color=add(base_color,sky,-305,-410)
    if kind in ('Haze','Glow'):
        hue=node('VectorParameter',-1250,-400,parameter_name='Tint',default_value=ue.LinearColor(1.,1.,1.,1.))
        base_color=mul(base_color,hue,-830,-260)
    if kind=='Road':
        st_grain=(ue.MaterialSamplerType.SAMPLERTYPE_COLOR if grain.get_editor_property('srgb')
                  else ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        grit=node('TextureSampleParameter2D',-1580,-700,parameter_name='Pavement',texture=grain,sampler_type=st_grain)
        base_color=mul(base_color,grit,-820,-130)
        wet=node('Multiply',-960,-590)
        wire(grit,wet,'A','R');wire(scalar('RoughSpread',.31,-1220,-510),wet,'B')
        plug(add(wet,scalar('RoughFloor',.125,-1070,-375),-740,-500),'ROUGHNESS')
        plug(node('Constant',-440,-320,r=.54),'SPECULAR')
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
            if kind=='Shell':
                # Chassis paint and pilot skin share a graph but not clearcoat.
                plug(scalar('RoughFloor',.46,-400,-275),'ROUGHNESS')
                plug(scalar('SpecularLevel',.31,-400,-415),'SPECULAR')
            else:
                plug(node('Constant',-390,-270,r=.79),'ROUGHNESS')
                plug(node('Constant',-390,-395,r=.16),'SPECULAR')
        ambient=node('Constant',-950,300,r={'Shell':.125,'Track':.073,'Cutout':.094,'Road':.13}[kind])
        em=mul(base_color,mul(ambient,energy,-690,310),-430,190)
        if kind in ('Shell','Cutout'):
            flash=scalar('Flash',0.,-1280,690)
            ice=node('Constant3Vector',-990,735,constant=ue.LinearColor(.48,1.34,1.53,1.))
            pulse=mul(flash,ice,-690,680)
            bright=node('Add',-280,570)
            wire(em,bright,'A');wire(pulse,bright,'B')
            em=bright
        if kind in ('Road','Shell'):
            direction=node('ReflectionVectorWS',-1550,1050)
            cube=node('TextureSampleParameterCube',-1210,1050,parameter_name='NightProbe',texture=probes[0],
                      sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
            wire(direction,cube,'')
            amount=scalar('ProbeScale',.17 if kind=='Road' else .045,-950,1280)
            sheen=mul(cube,amount,-680,1060)
        if kind in ('Road','Track','Cutout'):
            # UV1.xy and UV2.x carry linear RGB. The road stores visibility,
            # static scenery stores occlusion so a zero channel is neutral.
            uv1=node('TextureCoordinate',-1650,1450,coordinate_index=1)
            uv2=node('TextureCoordinate',-1650,1610,coordinate_index=2)
            ao=node('ComponentMask',-1370,1820,r=False,g=True,b=False,a=False)
            blue=node('ComponentMask',-1370,1630,r=True,g=False,b=False,a=False)
            wire(uv2,ao,'');wire(uv2,blue,'')
            light=node('AppendVector',-1120,1550)
            wire(uv1,light,'A');wire(blue,light,'B')
            if kind!='Road':ao=single('OneMinus',ao,-1150,1820)
            plug(ao,'AMBIENT_OCCLUSION')
            em=mul(add(em,mul(base_color,light,-940,1460),-710,1410),ao,-510,1330)
            if kind=='Road':sheen=mul(sheen,ao,-440,1100)
        if kind in ('Road','Shell'):
            em=add(em,sheen,-190,340)
        plug(em,'EMISSIVE_COLOR')
    graph.recompile_material(mat)
    save(mat)
    validate(kind,mat)


def validate(kind,mat):
    """Check the saved graph in a commandlet, without relying on an open material editor."""
    if not isinstance(mat,ue.Material):
        raise RuntimeError('Missing material M_'+kind)
    actual=dict(path=mat.get_path_name(),nodes=graph.get_num_material_expressions(mat),
                scalars=sorted(map(str,graph.get_scalar_parameter_names(mat))),
                textures=sorted(map(str,graph.get_texture_parameter_names(mat))),
                vectors=sorted(map(str,graph.get_vector_parameter_names(mat))),
                blend=str(mat.get_editor_property('blend_mode')))
    report['materials'][kind]=actual
    record()
    expected=dict(scalars={'PKV6Energy'},textures={'Albedo'},vectors=set())
    if kind in ('Shell','Road'):
        expected['textures'].add('NightProbe')
        expected['scalars'].add('ProbeScale')
    if kind=='Shell':expected['scalars'].update(('RoughFloor','SpecularLevel'))
    if kind=='Road':
        expected['textures'].add('Pavement')
        expected['scalars'].update(('RoughFloor','RoughSpread'))
    if kind in ('Shell','Cutout'):expected['scalars'].add('Flash')
    if kind in ('Haze','Glow'):expected['vectors'].add('Tint')
    blend={'Shadow':ue.BlendMode.BLEND_TRANSLUCENT,'Haze':ue.BlendMode.BLEND_ADDITIVE,
           'Cutout':ue.BlendMode.BLEND_MASKED}.get(kind,ue.BlendMode.BLEND_OPAQUE)
    if actual['nodes']<5 or mat.get_editor_property('blend_mode')!=blend:
        raise RuntimeError('Incomplete graph or invalid blend for M_'+kind)
    for key,names in expected.items():
        # FName comparisons are case-insensitive. An editor session can reuse
        # the display capitalization from an earlier asset with the same name.
        seen={parameter.casefold() for parameter in actual[key]}
        missing={parameter for parameter in names if parameter.casefold() not in seen}
        if missing:
            raise RuntimeError('Missing '+key+' in M_'+kind+': '+', '.join(sorted(missing)))
    log('PK_MATERIAL_OK '+json.dumps(actual))

for style in ('Shell','Track','Road','Glow','Sky','Cutout','Haze','Shadow'):
    make(style)
report['complete']=True
record()
cache.write_text('\n'.join(cache_out),encoding='utf-8')
ready.write_text('Puchi Kart | %d sounds | %d probes | 8 materials\n'%(len(songs),len(probes)),encoding='utf-8')
log('PK_IMPORT_OK '+ready.read_text('utf-8'))
