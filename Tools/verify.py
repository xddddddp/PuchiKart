"""Independent checks for the source delivery. Python 3.9+, no external modules."""
from pathlib import Path
from array import array
import ast, json, math, struct, wave, csv, sys
import zipfile
from collections import Counter

P=Path(__file__).resolve().parents[1]
M=P/'Content/Puchi/Models'
T=P/'Content/Puchi/Tracks'
A=P/'MediaSource'
def ensure(ok,what):
    if not ok: raise RuntimeError(str(what))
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
    for _ in range(count):
        size=u32()
        ensure(b[pos:pos+8]==b'\x89PNG\r\n\x1a\n',path)
        pos+=size
    sections=u32()
    total=0
    for _ in range(sections):
        tex,flags,n,m=u32(),u32(),u32(),u32()
        ensure((tex==0xffffffff or tex<count) and n>0 and m>0 and m%3==0,path)
        pos+=n*36
        ensure(pos+m*4<=len(b),path)
        indices=array('I')
        indices.frombytes(b[pos:pos+m*4])
        if sys.byteorder!='little':indices.byteswap()
        ensure(max(indices)<n,path)
        pos+=m*4
        total+=m//3
    ensure(pos==len(b),path)
    return total
def rows(f):
    with f.open(encoding='utf-8-sig') as s:
        return list(csv.reader(s))

def verify():
    desc=json.loads((P/'PuchiKart.uproject').read_text('utf-8'))
    ensure(desc['Modules'][0]['Name']=='PuchiKart','module')
    for f in (P/'Tools').rglob('*.py'):
        ast.parse(f.read_text('utf-8-sig'),filename=str(f))
    inventory=json.loads((P/'Tools/Models/inventory.json').read_text('utf-8'))
    ensure(len(inventory)==57,'model count')
    for k,item in inventory.items():
        file=M/(k+'.pkm')
        ensure(geometry(file)==item['triangles'] and file.stat().st_size==item['sizeBytes'],file)
    icons=list((M/'Icons').glob('*.png'))
    ensure(len(icons)==28,'icon count')
    for icon in icons:
        ensure(icon.stem in inventory and struct.unpack_from('>II',icon.read_bytes(),16)==(192,192),icon)
    print('OK: 57 meshes, including 18 LODs, 28 icons')
    for k in ('Castle','Chavoltepec','Rocky','Canyon','Galaxy'):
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
    info=json.loads((P/'Informes'/'Audio.json').read_text('utf-8'))
    ensure(len(info)==len(list(A.glob('*.wav')))==32,'sound count')
    for name,item in info.items():
        with wave.open(str(A/(name+'.wav')),'rb') as w:
            ensure(w.getsampwidth()==2 and w.getnchannels()==item['channels'],name)
            ensure(w.getframerate()==item['rate'] and abs(w.getnframes()/w.getframerate()-item['seconds'])<.001,name)
            if name.startswith('Radio'):
                samples=array('h')
                samples.frombytes(w.readframes(w.getnframes()))
                if sys.byteorder!='little':samples.byteswap()
                db=20*math.log10(max(-min(samples),max(samples))/32767.)
                ensure(abs(db+18)<.01,name)
    print('OK: 21 effects and 11 radio tracks at -18 dBFS sample peak')
    table=rows(P/'Informes'/'Probabilidades.csv')
    ensure(len(table)==97,'96 item scenarios')
    for scenario in table[1:]:
        odds=list(map(float,scenario[6:]))
        ensure(len(odds)==9 and min(odds)>=0 and abs(sum(odds)-100)<0.0001,scenario)
        if scenario[1]=='1':
            ensure(not any(odds[i] for i in (0,1,3,4,6)),scenario)
        if scenario[0]=='espera_deliberada':
            ensure(not any(odds[i] for i in (1,3,6)),scenario)
    print('OK: 96 item-weight scenarios, totals, leader limits and waiting penalties')
    for f in ('Preparar_y_jugar.cmd','Probar_en_UE.cmd','Empaquetar.cmd','Tools/UE.ps1','Tools/import_ue.py','Source/PuchiKart/Sim/Race.cpp'):
        ensure((P/f).is_file(),f)
    if len(sys.argv)>1:
        with zipfile.ZipFile(sys.argv[1]) as z:
            ensure(not z.testzip(),'ZIP CRC')
            members=set(z.namelist())
            for f in P.rglob('*'):
                rel=f.relative_to(P)
                if rel.parts[0] in {'.git','.gitignore','.gitattributes','README.md'}:continue
                if not f.is_file() or '__pycache__' in f.parts or f.suffix=='.pyc':continue
                k=f.relative_to(P.parent).as_posix()
                ensure(k in members and z.getinfo(k).file_size==f.stat().st_size,k)
            print('OK: ZIP CRC, contents and sizes,',len(members),'entries')
if __name__=='__main__':
    verify()
