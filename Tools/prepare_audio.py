"""Recreate UE editor import media from the owner's source folders, never overwriting originals."""
from pathlib import Path
import subprocess, wave, sys, json, shutil
import numpy as np

project = Path(__file__).resolve().parents[1]
root = project.parent
out = project/'MediaSource'
out.mkdir(exist_ok=True)
ff = shutil.which("ffmpeg") or next((p for folder in ('.videotools','.pktools')
                                   for p in (root/folder/'imageio_ffmpeg').glob('binaries/ffmpeg*.exe')),None)
if not ff:
    raise SystemExit('FFmpeg required to regenerate the WAVs.')
sounds = {
    'Error':('1000_error',0.42),'Click':('sys_slct_cursor',0.16),'Accept':('sys_slct_decide',0.55),
    'Tick':('sys_2pr_countdown_3',0.46),'Go':('sys_2pr_countdown_0',0.8),
    'Boost':('6000_sn_boost01',1.3),'Pickup':('1030_itemget',1.0),
    'Coin':('1030_coin',0.65),'Launch':('2001_item_use',0.65),'Hit':('6000_wallhit',0.55),
    'Explosion':('short_explosion.wav',1.1),'Swap':('4080_elec_shock',0.82),
    'Lap':('sys_slct_unlock',0.9),'Finish':('sys_boost_ring_max',1.65),
    'Air':('Swoosh_transição_1.mp3',0.45)
}
# Rebuild the two new V3 sources without re-encoding previously imported music.
new_only='--v3-only' in sys.argv or '--v6-only' in sys.argv
inventory=project/'Informes'/'Audio.json'
manifest=json.loads(inventory.read_text(encoding='utf-8')) if inventory.exists() else {}
def convert(src, name, music=False, limit=None, offset=None):
    rate=44100 if music else 32000
    ch=2 if music else 1
    cmd=[str(ff),'-hide_banner','-loglevel','error','-nostdin','-i',str(src),'-vn','-ac',str(ch),'-ar',str(rate),'-f','f32le','pipe:1']
    if offset is not None:
        cmd[5:5]=['-ss',str(offset),'-t',str(limit)]
    arr=np.frombuffer(subprocess.check_output(cmd),dtype='<f4').reshape(-1,ch)
    db=-18 if music else (-12 if name.startswith('Ident') else -4)
    if not music:
        valid=np.flatnonzero(abs(arr[:,0])>0.008*np.max(abs(arr)))
        if not len(valid): raise ValueError('Silent file: '+str(src))
        start=max(0,valid[0]-100)
        arr=arr[start:min(valid[-1]+320,start+round(rate*limit))].copy()
        if name=='ItemHit':
            # Skip the silent lead-in but keep the impact transient and its tail.
            offset=round(float(start)/rate,6)
            if len(arr)!=round(rate*1.7):
                raise ValueError('ItemHit requires exactly 1.70 s of audio')
        if name in ('Motor','Idle'):
            # Crossfade a steady section to loop continuously at different RPM.
            f=min(len(arr)//8,round(0.1*rate))
            t=np.linspace(0,1,f)[:,None]
            arr[-f:]=arr[-f:]*(1-t)+arr[:f]*t
            arr=arr[f:]
        else:
            f=min(len(arr)//5,round(rate*0.035))
            arr[-f:]*=np.linspace(1,0,f)[:,None]
            arr[:32]*=np.linspace(0,1,32)[:,None]
    pk=np.max(abs(arr))
    if not np.isfinite(pk) or pk<=0: raise ValueError(str(src))
    scaled=np.rint(arr*(32767*10**(db/20)/pk)).astype('<i2')
    with wave.open(str(out/(name+'.wav')),'wb') as stream:
        stream.setparams((ch,2,rate,0,'NONE','not compressed'))
        stream.writeframes(scaled.tobytes())
    actual=20*np.log10(float(np.max(abs(scaled)))/32767)
    assert abs(db-actual)<0.005
    manifest[name]=dict(file=src.name,offset=offset,peak_dBFS=round(actual,3),seconds=round(len(arr)/rate,3),rate=rate,channels=ch)
    print(name,manifest[name]['seconds'],flush=True)
if '--pk12-only' in sys.argv:
    convert(root/'Radio1'/'Radio2'/'Anna Yvette - Red Line [NCS Release] - Synthwave (1).mp3','Radio2_4',True)
    inventory.write_text(json.dumps(manifest,ensure_ascii=False,indent=2),encoding='utf-8')
    raise SystemExit(0)
if '--pk11-only' in sys.argv:
    replacements={
        'Radio0_1':('Default','lose control [Official Music Video].mp3'),
        'Radio0_5':('Default','nattcalma.mp3'),
        'Radio1_2':('Radio1','AltaFarra.mp3'),
    }
    for folder,filename in replacements.values():
        src=root/'Radio1'/folder/filename
        if not src.is_file():raise FileNotFoundError(src)
    for key,(folder,filename) in replacements.items():
        convert(root/'Radio1'/folder/filename,key,True)
    inventory.write_text(json.dumps(manifest,ensure_ascii=False,indent=2),encoding='utf-8')
    raise SystemExit(0)
if not new_only:
    car=next((root/'NFSCARBON_SOUNDS').glob('*.mp3'))
    for name,offset,limit in [('Motor',35.64,1.92),('Idle',0.145,0.438),('Shift',12.45,0.38),('Brake',41.52,0.64),('Drift',42.96,1.42),('Rev',5.25,0.94)]:
        convert(car,name,limit=limit,offset=offset)
    sfx=sorted(next(root.glob('02-Efeitos*')).rglob('*.*'))
    for name,(match,duration) in sounds.items():
        convert(next(x for x in sfx if match.lower() in x.name.lower() and x.suffix.lower() in ['.mp3','.wav']),name,limit=duration)
if '--v6-only' not in sys.argv:
    convert(root/'Sfxgolpe'/'sonido de golpe del chavo del 8 xd.mp3','ItemHit',limit=1.7)
if '--v3-only' in sys.argv:
    convert(root/'Radio1'/'Default'/'Luca Maxim - Lie to me.mp3','Radio0_4',True)
for st,folder in enumerate(['Default','Radio1','Radio2']):
    # Stable IDs from Audio.json preserve radio keys across releases.
    directory=root/'Radio1'/folder
    keys=[f'Radio{st}_{n}' for n in range((6,5,5)[st])]
    sources=sorted(p for p in directory.iterdir() if p.suffix.lower() in ('.mp3','.wav','.flac','.ogg'))
    assigned={manifest[key]['file'] for key in keys if key in manifest}
    new=iter(p for p in sources if p.name not in assigned)
    for key in keys:
        src=directory/manifest[key]['file'] if key in manifest else next(new)
        if not new_only or key not in manifest or not (out/(key+'.wav')).exists():
            convert(src,key,True)
    if len(sources)!=len(keys):raise ValueError('Unexpected track count in '+folder)
    ident=('supremafm','invasorafm','gordilcarfm')[st]
    convert(root/'Radio1'/'Anunciantes'/(ident+'.mp3'),f'Ident{st}',limit=30.)
if len(manifest)!=43 or not all((out/(name+'.wav')).is_file() for name in manifest):
    raise ValueError('Incomplete audio set. Run weather_audio.py for rain and proximity alerts.')
(project/'Informes').mkdir(exist_ok=True)
(project/'Informes'/'Audio.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2),encoding='utf-8')
