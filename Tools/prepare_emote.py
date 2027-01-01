"""Pack the supplied reaction PNG and laughter from EMOTEINREALTIME."""
import json, math, shutil, subprocess, sys, wave
from array import array
from pathlib import Path
root=Path(__file__).resolve().parents[1]
assets=root.parent/'EMOTEINREALTIME'
src=next(assets.glob('*.mp3'))
exe=sys.argv[1] if len(sys.argv)>1 else 'ffmpeg'
samples=array('h',subprocess.check_output([exe,'-loglevel','error','-i',str(src),'-ac','1','-ar','32000','-f','s16le','-']))
peak=max(map(abs,samples))
gain=32767*10**(-9/20)/peak
with wave.open(str(root/'MediaSource/Emote.wav'),'wb') as wav:
    wav.setparams((1,2,32000,0,'NONE','not compressed'))
    wav.writeframes(array('h',(round(i*gain) for i in samples)).tobytes())
f=root/'Informes/Audio.json'
db=json.loads(f.read_text(encoding='utf8'))
db['Emote']=dict(file=src.name,offset=0,peak_dBFS=-9.,seconds=round(len(samples)/32000,4),rate=32000,channels=1)
f.write_bytes((json.dumps(db,ensure_ascii=False,indent=2)+'\n').encode())
shutil.copyfile(assets/'jijijaja.png',root/'Content/Puchi/UI/Emote.png')
print(len(samples),len(samples)/32000)
