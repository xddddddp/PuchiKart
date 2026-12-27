"""Recreate UE editor import media from the owner's source folders, never overwriting originals."""
from pathlib import Path
import subprocess, wave, sys, json, shutil
import numpy as np

project = Path(__file__).resolve().parents[1]
root = project.parent
out = project/'MediaSource'
out.mkdir(exist_ok=True)
ff = shutil.which("ffmpeg") or next((root/'.pktools'/'imageio_ffmpeg').glob('binaries/ffmpeg*.exe'),None)
if not ff:
    raise SystemExit('FFmpeg required to regenerate the WAVs.')
sfx=sorted(next(root.glob('02-Efeitos*')).rglob('*.*'))
sounds = {
    'Error':('1000_error',0.42),'Click':('sys_slct_cursor',0.16),'Accept':('sys_slct_decide',0.55),
    'Tick':('sys_2pr_countdown_3',0.46),'Go':('sys_2pr_countdown_0',0.8),
    'Boost':('6000_sn_boost01',1.3),'Pickup':('1030_itemget',1.0),
    'Coin':('1030_coin',0.65),'Launch':('2001_item_use',0.65),'Hit':('6000_wallhit',0.55),
    'Explosion':('short_explosion.wav',1.1),'Swap':('4080_elec_shock',0.82),
    'Lap':('sys_slct_unlock',0.9),'Finish':('sys_boost_ring_max',1.65),
    'Air':('Swoosh_transição_1.mp3',0.45)
}
manifest={}
def convert(src, name, music=False, limit=None, offset=None):
    rate=44100 if music else 32000
    ch=2 if music else 1
    cmd=[str(ff),'-hide_banner','-loglevel','error','-nostdin','-i',str(src),'-vn','-ac',str(ch),'-ar',str(rate),'-f','f32le','pipe:1']
    if offset is not None:
        cmd[5:5]=['-ss',str(offset),'-t',str(limit)]
    arr=np.frombuffer(subprocess.check_output(cmd),dtype='<f4').reshape(-1,ch)
    db=-18 if music else -4
    if not music:
        valid=np.flatnonzero(abs(arr[:,0])>0.008*np.max(abs(arr)))
        start=max(0,valid[0]-100)
        arr=arr[start:min(valid[-1]+320,start+round(rate*limit))].copy()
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
car=next((root/'NFSCARBON_SOUNDS').glob('*.mp3'))
for name,offset,limit in [('Motor',35.64,1.92),('Idle',0.145,0.438),('Shift',12.45,0.38),('Brake',41.52,0.64),('Drift',42.96,1.42),('Rev',5.25,0.94)]:
    convert(car,name,limit=limit,offset=offset)
for name,(match,duration) in sounds.items():
    convert(next(x for x in sfx if match.lower() in x.name.lower() and x.suffix.lower() in ['.mp3','.wav']),name,limit=duration)
for st,folder in enumerate(['Default','Radio1','Radio2']):
    songs=sorted(p for p in (root/'Radio1'/folder).iterdir() if p.suffix.lower() in ['.mp3','.wav','.flac','.ogg'])
    for i,path in enumerate(songs):
        convert(path,f'Radio{st}_{i}',True)
(project/'Informes').mkdir(exist_ok=True)
(project/'Informes'/'Audio.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2),encoding='utf-8')
