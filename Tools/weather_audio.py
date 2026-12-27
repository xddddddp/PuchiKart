"""Generate the seamless rain bed and a four-ping warning, with no external recordings."""
import json,wave
from pathlib import Path
import numpy as np

root=Path(__file__).resolve().parents[1]
rate=32000
report=root/'Informes/Audio.json'
data=json.loads(report.read_text(encoding='utf8'))
def write(name,x,peak):
    x=x-np.mean(x)
    pcm=np.rint(x*(32767*10**(peak/20)/abs(x).max())).astype('<i2')
    with wave.open(str(root/'MediaSource'/(name+'.wav')),'wb') as w:
        w.setparams((1,2,rate,0,'NONE','not compressed'))
        w.writeframes(pcm.tobytes())
    data[name]=dict(file='Tools/weather_audio.py',offset=0,peak_dBFS=peak,seconds=len(x)/rate,rate=rate,channels=1)
rng=np.random.default_rng(718)
n=12*rate
t=np.arange(n)/rate
hz=np.fft.rfftfreq(n,1/rate)
def wash(low,high):
    spec=np.fft.rfft(rng.normal(size=n))
    y=np.fft.irfft(spec*hz/(hz+low)/(1+(hz/high)**3))
    return y/y.std()
x=wash(680,8300)*.24+wash(130,1750)*.50+wash(50,560)*.16
x*=.92+.09*np.cos(2*np.pi*t/6)+.04*np.cos(2*np.pi*t/2.4)
for pos in rng.integers(n,size=6400):
    ts=np.arange(rng.integers(150,1200))/rate
    env=np.exp(-ts*rng.uniform(120,550))*(1-np.exp(-12000*ts))
    drop=rng.normal(size=len(ts))+.23*np.sin(6.283*ts*rng.uniform(1500,5900))
    x[(pos+np.arange(len(ts)))%n]+=drop*env*rng.uniform(.1,1.24)
write('Rain',x,-10)
x=np.zeros(round(.50*rate))
for i in range(4):
    j=int(.102*i*rate)
    ts=np.arange(round(.183*rate))/rate
    y=sum(m*np.sin(2*np.pi*ts*hz) for hz,m in [(1318,1),(2780,.29),(4160,.10)])
    x[j:j+len(y)]+=y*np.exp(-30*ts)*(1-np.exp(-830*ts))*(.72+i*.09)
write('Warning',x,-7)
report.write_bytes((json.dumps(data,indent=2,ensure_ascii=False)+'\n').encode())
