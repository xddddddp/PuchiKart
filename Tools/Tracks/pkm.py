"""Cargador de mallas PKM1 para comprobaciones y horneado de sondas."""
import struct
import numpy as np
import cv2
from mesh import OUT

def loadpkm(name,textures=True):
    with (OUT.parent/'Models'/(name+'.pkm')).open('rb') as f:
        def read(fmt):return struct.unpack('<'+fmt,f.read(struct.calcsize('<'+fmt)))
        magic,num=read('II')
        if magic!=0x314D4B50:raise ValueError(name)
        images=[]
        for i in range(num):
            b=f.read(read('I')[0])
            if textures:
                tex=cv2.imdecode(np.frombuffer(b,dtype='u1'),cv2.IMREAD_UNCHANGED)
                if tex.ndim==2:tex=cv2.cvtColor(tex,cv2.COLOR_GRAY2BGRA)
                if tex.shape[2]==3:tex=cv2.cvtColor(tex,cv2.COLOR_BGR2BGRA)
                images.append(tex)
        parts=[]
        for i in range(read('I')[0]):
            tid,flags,n,j=read('iIII')
            dt=np.dtype([('v','<f4',8),('color','u1',4)])
            v=np.frombuffer(f.read(n*36),dtype=dt)
            idx=np.frombuffer(f.read(j*4),dtype='<u4').reshape(-1,3)
            xyz=v['v'][:,:3][idx]
            if textures:
                uv=v['v'][:,6:8][idx]
                colors=v['color'][:,[2,1,0,3]][idx]
                parts.append((tid,flags,xyz,uv,colors))
            else: parts.append(xyz)
        if f.read(1):raise ValueError('PKM contiene datos inesperados')
        return images,parts
