"""Independent checks for the source delivery. Python 3.9+, no external modules."""
from pathlib import Path
from array import array
import ast, re, hashlib, json, math, struct, wave, csv, sys, zlib
import zipfile
from collections import Counter

P=Path(__file__).resolve().parents[1]
M=P/'Content/Puchi/Models'
T=P/'Content/Puchi/Tracks'
A=P/'MediaSource'
UI=P/'Content/Puchi/UI'
PILOTS='Chaves Chilindrina DonRamon Jirafales Florinda Barriga Jaimito Nono Diego Asuka Alex Burro Mauricio Fasu Puchi Jenny Nermal Harry Tori Emanem Sahur Subaru Bart'.split()
TRACKS=('Castle','Chavoltepec','Rocky','Canyon','Misty','Galaxy','Meteoro','Banshee','Turnpike','Chorros','Kalimari','London')
def ensure(ok,what):
    if not ok: raise RuntimeError(str(what))
def png(data,source,limit=4096):
    ensure(data[:8]==b'\x89PNG\r\n\x1a\n' and data[12:16]==b'IHDR',source)
    size=struct.unpack_from('>II',data,16)
    ensure(0<min(size)<=max(size)<=limit,source)
    off=8
    found=False
    while off<len(data):
        n=struct.unpack_from('>I',data,off)[0]
        end=off+n+8
        ensure(end+4<=len(data),source)
        tag=data[off+4:off+8]
        ensure(zlib.crc32(data[off+4:end])==struct.unpack_from('>I',data,end)[0],source)
        if tag==b'IDAT' and n:found=True
        off=end+4
        if tag==b'IEND':break
    ensure(found and tag==b'IEND' and off==len(data),source)
    return size

def geometry(path):
    b=path.read_bytes()
    def u32():
        nonlocal pos
        x=struct.unpack_from('<I',b,pos)[0]
        pos+=4
        return x
    pos=0
    ensure(u32()==0x314d4b50,path)
    count=u32()
    ensure(count<128,path)
    for _ in range(count):
        size=u32()
        png(b[pos:pos+size],path,2048)
        pos+=size
    sections=u32()
    total=vertices=0
    ensure(sections>0,path)
    for _ in range(sections):
        tex,flags,n,m=u32(),u32(),u32(),u32()
        ensure((tex==0xffffffff or tex<count) and 0<=flags<=3 and n>2 and m>0 and m%3==0,path)
        ensure(pos+n*36<=len(b),path)
        for v in struct.iter_unpack('<8f4x',memoryview(b)[pos:pos+n*36]):
            ensure(all(map(math.isfinite,v)) and abs(sum(a*a for a in v[3:6])-1)<.005,path)
        vertices+=n
        pos+=n*36
        ensure(pos+m*4<=len(b),path)
        indices=array('I')
        indices.frombytes(b[pos:pos+m*4])
        if sys.byteorder!='little':indices.byteswap()
        ensure(max(indices)<n,path)
        pos+=m*4
        total+=m//3
    ensure(pos==len(b),path)
    return total,vertices,sections,count

def clip(path,vertices):
    b=path.read_bytes()
    magic,n,bones,frames,fps=struct.unpack_from('<4sIIII',b)
    ensure((magic,n,bones,frames,fps)==(b'PKD1',vertices,15,273,24),path)
    start=20+32*n
    ensure(len(b)==start+frames*bones*48,path)
    for v in struct.iter_unpack('<6f8B',memoryview(b)[20:start]):
        ensure(all(map(math.isfinite,v[:6])) and abs(sum(a*a for a in v[3:6])-1)<.005,path)
        ensure(max(v[6:10])<bones and sum(v[10:])==255,path)
    for matrix in struct.iter_unpack('<12f',memoryview(b)[start:]):
        ensure(all(map(math.isfinite,matrix)),path)
        a,b0,c,_,d,e,f,_,g,h,i,_=matrix
        ensure(abs(a*(e*i-f*h)-b0*(d*i-f*g)+c*(d*h-e*g)-1)<.002,path)
    chunks=[b[pos:pos+48*bones] for pos in range(start,len(b),48*bones)]
    ensure(len(set(chunks[1:-18]))>240 and len(set(chunks[-18:]))>=16,path)
def rows(f):
    with f.open(encoding='utf-8-sig') as s:
        return list(csv.reader(s))

def check_bridge():
    src=P/'Source/PuchiKart'
    header=(src/'PKGame.h').read_text(encoding='utf8')
    game=(src/'PKGame.cpp').read_text(encoding='utf8')
    world=(src/'PKWorld.cpp').read_text(encoding='utf8')
    display=(src/'PKDisplay.cpp').read_text(encoding='utf8')
    catalog={}
    race=(src/'Sim/Race.h').read_text(encoding='utf8')
    ensure(re.search(rf'\bPilotCount\s*=\s*{len(PILOTS)}\s*;',race),'pilot count')
    ensure(re.search(r'\bVehicleCount\s*=\s*9\s*;',race),'vehicle count')
    for key,n in [('Vehicles',9),('Pilots',len(PILOTS)),('Maps',12),('Items',13),('Rewards',13)]:
        count={'Pilots':'pk::PilotCount','Vehicles':'pk::VehicleCount','Maps':'pk::TrackCount','Items':'pk::ItemCount','Rewards':'pk::ItemCount'}.get(key,str(n))
        ensure(f'{key}[{count}]' in header,key+' declaration')
        entries=game.split(key+'[]={',1)[1].split('};',1)[0]
        pattern=r'TEXT\("([^"]+)"\)' if key in ('Items','Rewards') else r'\{\s*TEXT\("([^"]+)"\)'
        catalog[key]=re.findall(pattern,entries)
        ensure(len(catalog[key])==n and len(set(catalog[key]))==n,key+' definition')
    ensure(catalog['Pilots']==PILOTS,'driver model IDs and order')
    # Regression guard for the C4458 reported with UE's MSVC toolchain.
    for key in ('Fps','ClipFps','SampleRatePK','SmoothedFpsPK'):
        member=re.search(r'\b'+key+r'\b',header)
        local=re.search(r'(?:uint32|float|double|int32)\s+[^;{}]*?\b'+key+r'\s*=(?!=)',world)
        ensure(not(member and local),'potential C4458: '+key)
    ensure('SmoothedFpsPK' in game and 'SmoothedFpsPK' in display and 'SampleRatePK' in world,'animation sample rate')
    ensure('broomCooldown' not in display and 'Cue::Warning' in game,'V6 input and sounds')
    ensure('PKV6Energy' in world and 'PKV6Energy' in (P/'Tools/import_ue.py').read_text('utf8'),'shader version')
    manifest=json.loads((P/'Tools/ContentManifest.json').read_text('utf8'))
    ensure(manifest['version']==6,'content version')
    roots=(P/'Content/Puchi',P/'MediaSource',P/'ThirdParty/SDL3')
    expected={x.relative_to(P).as_posix() for root in roots for x in root.rglob('*') if x.is_file() and x.suffix.lower() in ('.pkm','.pkr','.pkd','.png','.hdr','.wav','.csv','.json','.dll','.txt')}
    ensure({row['name'] for row in manifest['assets']}==expected,'content list')
    for row in manifest['assets']:
        blob=(P/row['name']).read_bytes()
        ensure(len(blob)==row['bytes'] and hashlib.sha256(blob).hexdigest()==row['sha256'],row['name'])
    ensure(hashlib.sha256((P/'ThirdParty/SDL3/SDL3.dll').read_bytes()).hexdigest()=='6cffcf8abea2d0368ac7685e1e9bdf02a4f8d02bc33f623801f5898de70c9aa1','SDL3 3.4.22 Win64')
    ensure('SettingsKeysPK(' in game and 'OptionsPK(*D)' in display and 'TapPK(7)' in game,'input settings bridge')
    ensure('Race.trafficEnabled=Id==8 || Id==9 || Id==10' in game and catalog['Maps'][7:]==['Banshee','Turnpike','Chorros','Kalimari','London'],'traffic circuit')
    print('OK: runtime catalog and C4458 regression,',len(expected),'content hashes')
    return catalog
def verify():
    catalog=check_bridge()
    import runpy
    runpy.run_path(str(P/'Tests/Visual/FinishClips.py'))['verify'](P)
    desc=json.loads((P/'PuchiKart.uproject').read_text('utf-8'))
    ensure(desc['Modules'][0]['Name']=='PuchiKart','module')
    for f in (P/'Tools').rglob('*.py'):
        ast.parse(f.read_text('utf-8-sig'),filename=str(f))
    inventory=json.loads((P/'Tools/Models/inventory.json').read_text('utf-8'))
    vehicles_and_pilots=set(PILOTS+catalog['Vehicles'])
    lods={name+'_Low' for name in vehicles_and_pilots}
    expected_icons=vehicles_and_pilots|set(catalog['Items'])
    expected_models=expected_icons|lods|set(TRACKS)|{'Start','Farola','Night','Stars','Space','Garage','Explosion','TrafficCar','TrafficVan','TrafficTruck','Cone','Rockfall','Train'}
    ensure(set(inventory)==expected_models=={p.stem for p in M.glob('*.pkm')},'model inventory')
    for k,item in inventory.items():
        file=M/(k+'.pkm')
        expected_geometry=(item['triangles'],item['vertices'],item['sections'],item['textures'])
        ensure(geometry(file)==expected_geometry and file.stat().st_size==item['sizeBytes'],file)
    albedos=sum(item['textures'] for item in inventory.values())
    ensure(albedos>0,'missing albedos')
    keys={n+lod for n in PILOTS for lod in ('','_Low')}
    ensure(keys=={p.stem for p in M.glob('*.pkr')}=={p.stem for p in M.glob('*.pkd')},'driver rig count')
    for k in keys:
        ensure(k in inventory and (k.endswith('_Low') or k+'_Low' in keys),k)
        data=(M/(k+'.pkr')).read_bytes()
        magic,n,*pivots=struct.unpack_from('<4sI6f',data)
        ensure(magic==b'PKR1' and len(data)==32+n*2 and n==inventory[k]['vertices'],k)
        ensure(all(math.isfinite(x) for x in pivots) and max(data[32::2])>180 and max(data[33::2])>180,k)
        clip(M/(k+'.pkd'),n)
    print(f'OK: {len(keys)} PKR gestures and {len(keys)} PKD standing/dance/knockdown clips for {len(PILOTS)} drivers')
    icons=list((M/'Icons').glob('*.png'))
    ensure({p.stem for p in icons}==expected_icons,'model icons')
    for icon in icons:
        ensure(icon.stem in inventory and png(icon.read_bytes(),icon)==(192,192),icon)
    print(f'OK: {len(inventory)} meshes, including {len(lods)} LODs, {len(icons)} icons, {albedos} albedos')
    for k in TRACKS:
        ensure(k in inventory,k)
        hdr=A/'Probes'/(k+'.hdr')
        ensure(b'-Y 256 +X 512' in hdr.read_bytes()[:200],hdr)
        way=[list(map(float,r)) for r in rows(T/(k+'.csv'))]
        ensure(len(way)>100,k)
        for a,b in zip(way,way[1:]+way[:1]):
            ensure(len(a)==4 and 0.1<math.dist(a[:3],b[:3])<3 and 3<a[3]<25,k)
        for a,b in rows(T/(k+'_ceiling.csv')):
            ensure(0<=float(a)<float(b)<=1,k)
        tally=Counter()
        for key,f,s in rows(T/(k+'_items.csv')):
            ensure(key in ('box','coin','pad') and 0<=float(f)<1 and -1<=float(s)<=1,k)
            tally[key]+=1
        ensure(len(tally)==3,k)
        print('OK:',k,len(way),'points,',dict(tally))
    for k in ('Carbon','Serpentine','Radio1','Radio2','Radio3','Disc','Emote'):
        asset=UI/(k+'.png')
        ensure(asset.is_file(),asset)
        width,height=png(asset.read_bytes(),asset)
        print('OK:',asset.name,width,height)
    info=json.loads((P/'Informes'/'Audio.json').read_text('utf-8'))
    ensure(len(info)==len(list(A.glob('*.wav')))==44,'sound count')
    ensure({k for k in info if k.startswith('Radio')}=={f'Radio{i}_{j}' for i in range(3) for j in range((6,5,5)[i])},'radio inventory')
    ensure('see ya' in info['Radio0_0']['file'].lower(),'startup track')
    for key,original in {'Radio0_1':'lose control [Official Music Video].mp3','Radio0_5':'nattcalma.mp3','Radio1_2':'AltaFarra.mp3','Radio2_4':'Anna Yvette - Red Line [NCS Release] - Synthwave (1).mp3'}.items():
        ensure(info[key]['file']==original,key)
    ensure({k for k in info if k.startswith('Ident')}=={'Ident0','Ident1','Ident2'},'station idents')
    for name,item in info.items():
        with wave.open(str(A/(name+'.wav')),'rb') as w:
            ensure(w.getsampwidth()==2 and w.getnchannels()==item['channels'],name)
            ensure(w.getframerate()==item['rate'] and abs(w.getnframes()/w.getframerate()-item['seconds'])<.001,name)
            if name=='Emote':ensure(w.getnframes()==40125 and w.getframerate()==32000 and w.getnchannels()==1,name)
            if name=='ItemHit':ensure(w.getnchannels()==1 and w.getnframes()*10==17*w.getframerate(),name)
            if name.startswith('Radio'):
                samples=array('h')
                samples.frombytes(w.readframes(w.getnframes()))
                if sys.byteorder!='little':samples.byteswap()
                db=20*math.log10(max(-min(samples),max(samples))/32767.)
                ensure(abs(db+18)<.01,name)
    print('OK: 25 effects, 3 idents and 16 radio tracks at -18 dBFS sample peak')
    table=rows(P/'Informes'/'Probabilidades.csv')
    ensure(len(table)==97,'96 item scenarios')
    for scenario in table[1:]:
        odds=list(map(float,scenario[6:]))
        ensure(len(odds)==12 and min(odds)>=0 and abs(sum(odds)-100)<0.0001,scenario)
        if int(scenario[1])<=4 or scenario[0]=='espera_deliberada':ensure(odds[11]==0,scenario)
        if scenario[1]=='1':
            ensure(not any(odds[i] for i in (0,1,3,4,6,9,10)),scenario)
        if scenario[0]=='espera_deliberada':
            ensure(not any(odds[i] for i in (1,3,6,9,10)),scenario)
    print('OK: 96 item-weight scenarios, totals, leader limits and waiting penalties')
    for f in ('Preparar_online_PK13.cmd','Tools/ConfigurarPK11.ps1','Probar_London.cmd','Probar_Kalimari.cmd','Probar_Chorros.cmd','Probar_Turnpike.cmd','Probar_Banshee.cmd','ThirdParty/SDL3/SDL3.dll','ThirdParty/SDL3/LICENSE.txt','Preparar_y_jugar.cmd','Probar_en_UE.cmd','Empaquetar.cmd','Crear_partida.cmd','Local_2P.cmd','Unirse.cmd','Tools/Session.ps1','Tools/Integrity.ps1','Tools/ContentManifest.json','Tools/UE.ps1','Tools/import_ue.py','Source/PuchiKart/Sim/Race.cpp'):
        ensure((P/f).is_file(),f)
    if len(sys.argv)>1:
        with zipfile.ZipFile(sys.argv[1]) as z:
            ensure(not z.testzip(),'ZIP CRC')
            members=set(z.namelist())
            for f in P.rglob('*'):
                rel=f.relative_to(P)
                if rel.parts[0] in {'.git','.gitignore','.gitattributes','README.md','Binaries','Saved','Intermediate','DerivedDataCache','.vs'}:continue
                if rel.as_posix()=='Config/DefaultOnline.ini' or rel.parts[:2]==('Content','PKGenerated'):continue
                if not f.is_file() or '__pycache__' in f.parts or f.suffix=='.pyc':continue
                k=f.relative_to(P.parent).as_posix()
                ensure(k in members and z.getinfo(k).file_size==f.stat().st_size,k)
            print('OK: ZIP CRC, contents and sizes,',len(members),'entries')
if __name__=='__main__':
    verify()
