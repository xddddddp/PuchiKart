"""Proyecciones de diagnóstico. Uso manual opcional: python inspect_road.py Castle Rocky."""
from mesh import *
import sys
def show(s,rng,masks):
    (x,y,w,h,unit,scale)=rng
    im=np.full((int(h*scale),int(w*scale),3),32,dtype=np.uint8)
    xy=lambda a: ((a[...,:2]-[x,y])*scale).round().astype(np.int32)
    pts=xy(s.t)
    for mask,bgr in masks:
        for i in np.flatnonzero(mask): cv2.fillConvexPoly(im,pts[i],bgr)
    for i in range(x,x+w,unit):
        xx=round((i-x)*scale)
        cv2.line(im,(xx,0),(xx,im.shape[0]),(74,74,74))
        cv2.putText(im,str(i),(xx,16),cv2.FONT_HERSHEY_PLAIN,1,(240,240,240))
    for j in range(y,y+h,unit):
        yy=round((j-y)*scale)
        cv2.line(im,(0,yy),(im.shape[1],yy),(74,74,74))
        cv2.putText(im,str(j),(0,yy+8),cv2.FONT_HERSHEY_PLAIN,1,(240,240,240))
    for idx,(n,m,t,u) in enumerate(s.prim):
        if n.lower().startswith('pista') and 'collider' not in n:
            cv2.putText(im,str(idx),tuple(xy(t.mean((0,1)))),cv2.FONT_HERSHEY_PLAIN,.85,(50,50,255))
        if 'moneda_chavo' in n:
            cv2.circle(im,tuple(xy(t.mean((0,1)))),2,(0,255,255),-1)
    cv2.imwrite(str(HERE/(s.name+'.png')),im)
if __name__=='__main__':
    for name in sys.argv[1:]:
        s=Scene(name)
        road=np.array([n.lower().startswith('pista') and 'collider' not in n for n,m,t,u in s.prim])[s.p]
        ismat=lambda v:np.isin(s.id,v)
        if name=='Castle':
            show(s,(-650,-350,850,800,50,1.4),[(ismat([32,41,51]),(89,76,45)),(road,(150,150,150)),(ismat([53]),(255,0,255))])
        if name=='Chavoltepec':
            show(s,(-350,-350,650,750,50,1.5),[(road,(160,160,160)),(ismat([5]),(255,0,255))])
        if name=='Canyon':
            show(s,(-1400,-3300,1400,4000,100,.45),[(ismat([19]),(90,70,50)),(ismat([21]),(100,90,70)),(ismat([18]),(220,220,220))])
        if name=='Galaxy':
            show(s,(-200,-200,400,400,50,2.5),[(ismat([0,2]),(160,160,160)),(ismat([1]),(255,0,255))])
        if name=='Rocky':
            show(s,(-800,-1000,2600,2200,200,.57),[(s.horizontal,(90,90,90)),(abs(s.norm[:,2])>.982*np.linalg.norm(s.norm,axis=1),(180,180,180))])

