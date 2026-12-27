"""Offline assembly proof. Simple software camera, independent of Unreal Engine."""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from icons import decode,render,unit,OUTPUT

SEAT = {'HotRod':(-.40,.48),'WildWing':(-.37,.53),'SpeedStar':(.00,.48),'Moto':(-.33,.91),'Junior':(-.27,.36)}
SAMPLES = [('HotRod','Chaves','Castle',0),('WildWing','Chilindrina','Chavoltepec',0),
           ('SpeedStar','Jaimito','Canyon',13),('Moto','Diego','Rocky',3),('Junior','Nono','Galaxy',1)]

def vehicle(car,driver):
    pieces = decode(car)
    x,z = SEAT[car]
    for v,f,img,flags in decode(driver):
        if car=='Moto':
            t = np.deg2rad(11)
            c,s = np.cos(t),np.sin(t)
            r = np.array([[c,0,-s],[0,1,0],[s,0,c]])
            v[:,:3] = v[:,:3]@r
            v[:,3:6] = v[:,3:6]@r
        v[:,:3] += [x,0,z]
        pieces.append((v,f,img,flags))
    return pieces

def stage(track,point):
    path = np.loadtxt(OUTPUT.parent/'Tracks'/(track+'.csv'),delimiter=',')[:,:3]
    base = path[point]
    forward = unit(path[point+1]-path[point])
    right = unit(np.cross([0,0,1],forward))
    m = np.stack([forward,right,np.cross(forward,right)],axis=1)
    for v,f,img,flags in decode(track):
        v[:,:3] = (v[:,:3]-base)@m
        v[:,3:6] = v[:,3:6]@m
        visible = ((v[:,0]>-7)&(v[:,0]<300)&(abs(v[:,1])<250))
        f = f[visible[f].any(axis=1)]
        if len(f):
            v[:,8:11] *= [.60,.67,.78]
            yield v,f,img,flags

def sheet(size):
    h = round(size*9/16)
    row = h+30
    panel = Image.new('RGB',(2*size+36,68+row*len(SAMPLES)),(12,21,31))
    draw = ImageDraw.Draw(panel)
    try:
        bold = ImageFont.truetype('arialbd.ttf',18)
        small = ImageFont.truetype('arial.ttf',14)
    except OSError:
        bold,small = ImageFont.load_default(18),ImageFont.load_default(14)
    draw.text((12,10),'PUCHI KART    /    MONTAJE DE MODELOS',font=bold,fill='#FFBE44')
    draw.text((12,36),'Referencia geométrica fuera de UE5. Cámara, sombreado y fondos aproximados. Sin HUD ni efectos del juego.',font=small,fill='#BDD2E7')
    for i,(car,driver,track,point) in enumerate(SAMPLES):
        mesh = vehicle(car,driver)
        for j in range(2):
            if j:
                bg = list(stage(track,point))
                eye = np.array([-4.75,0,2.18])
                target = np.array([1.7,0,.72])
                fov = 68
            else:
                bg = decode('Garage')
                target = np.array([0,0,.97 if car=='Moto' else .64])
                eye = target+unit(np.array([.74,.65,.35]))*5.44
                fov = 51
            frame = render(bg+mesh,0,0,size=size,focus=target,eye=eye,fov=fov,aa=2)
            frame = frame.crop((0,(size-h)//2,size,(size-h)//2+h))
            x,y = 12+j*(size+12),65+i*row
            panel.paste(frame,(x,y),frame)
            label = f'{i+1:02d}   {car}   /   {driver}' if not j else f'{track}   /   Vista trasera'
            draw.text((x,y+h+4),label,font=small,fill='#E6EEF9')
        print(car,driver,track,flush=True)
    panel.save(Path(__file__).with_name('Referencia-modelos.jpg'),quality=94,subsampling=0)

if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--width',type=int,default=520)
    sheet(parser.parse_args().width)
