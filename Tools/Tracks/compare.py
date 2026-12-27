"""Compara a escala dos trayectorias con los mismos extremos en Chavoltepec."""
import csv
from PIL import Image, ImageDraw, ImageFont
from mesh import Scene, OUT, REPORT
from shortcut import *
from sample import Surface, SCALES
from report import verify
from pkm import loadpkm


def build():
    name='Chavoltepec'
    p=np.loadtxt(OUT/(name+'.csv'),delimiter=',')
    with (OUT/(name+'_items.csv')).open() as f:
        items=[(k,float(a)*arc(p)[-1],float(b)) for k,a,b in csv.reader(f) if float(b)>.63]
    s=arc(p)[:-1]
    chosen=(s>=925)&(s<1095)
    axes=p[:,:2]
    # Igual que Race::PrepareTrack, estimar la dirección a ±2,8 m del punto.
    length=arc(p)[-1]
    direction=np.column_stack([np.interp(s+2.8,s,col,period=length)-
                               np.interp(s-2.8,s,col,period=length) for col in axes.T])
    yaw=np.arctan2(direction[:,1],direction[:,0])
    right=np.column_stack((-np.sin(yaw),np.cos(yaw)))*p[:,3:4]
    short=p[:,:3].copy()
    short[:,:2]+=right*(LANE*ease((s-926)/48)*ease((1094-s)/64))[:,None]
    center_length=distances(p[:,:3])[chosen].sum()
    short_length=distances(short)[chosen].sum()
    print('Metros por eje e interior',center_length,short_length)
    assert center_length-short_length>6
    geometry=np.vstack(loadpkm(name,False)[1])
    assert not verify(p,geometry)
    # Paso del generador de calzada de PKWorld y comprobación más densa.
    for step in (1.65,.5):
        stations=np.linspace(0,length,int(np.ceil(length/step)),endpoint=False)
        road=np.column_stack([np.interp(stations,s,col,period=length) for col in p.T])
        if verify(road,geometry):
            raise ValueError(f'Obstáculo detectado al muestrear a {step} m')
    model=Scene(name)
    ground=Surface(model.t[model.p==404]*SCALES[name]).query(short)
    on=chosen&np.isfinite(ground)
    assert on.sum()>=8
    print('Muestras sobre P6',s[on], 'desnivel',short[on,2]-ground[on])
    print('Impulsor y monedas',items)
    size=(1480,920)
    ink='#F2F6FA';teal='#56E6C5';gold='#FFCA58';muted='#ADC5DB'
    im=Image.new('RGB',(size[0]*2,size[1]*2),'#0C1726')
    d=ImageDraw.Draw(im)
    def text(x,y,t,sz=24,c=ink,heavy=False):
        d.text((2*x,2*y),t,c,font=ImageFont.truetype('segoeuib.ttf' if heavy else 'segoeui.ttf',2*sz),anchor='la')
    def line(points,c,w=2):
        d.line([(2*x,2*y) for x,y in points],fill=c,width=2*w,joint='curve')
    def dot(pos,c,r=8):
        x,y=pos;d.ellipse((2*(x-r),2*(y-r),2*(x+r),2*(y+r)),c)
    matrix=np.array([[.413,.911],[-.911,.413]])
    def proj(x):
        return (x-[-80.4,125.7])@matrix*8.25+[158,630]
    start,end=np.flatnonzero(chosen)[[0,-1]]
    use=slice(start,end+2)
    left=proj(axes-right)[use];outer=proj(axes+right)[use]
    d.polygon([tuple(2*v) for v in np.vstack((left,outer[::-1]))],fill='#2D4159')
    line(left,muted,3);line(outer,muted,3)
    for i in np.flatnonzero(chosen)[::3]:
        line(proj(axes)[i:i+3],ink,4)
    line(proj(short[:,:2])[use],teal,6)
    for station in (946,1030,1080):
        j=np.argmin(abs(s-station))
        v=proj(short[j,:2]);u=proj(short[j+1,:2])-proj(short[j-1,:2])
        u=u/np.linalg.norm(u);n=np.array([-u[1],u[0]])
        line([v-u*9+n*11,v+u*6,v-u*9-n*11],teal,5)
    for k,a,b in items:
        loc=proj(axes+right*b)
        v=np.array([np.interp(a,s,col) for col in loc.T])
        if k=='coin':
            dot(v,'#233140',12);dot(v,gold,9);dot(v,'#FFE9A8',5)
        else:
            dot(v,'#0C1827',22);dot(v,teal,19)
            for x in (-5,4):
                line([v+[x-4,-8],v+[x+3,0],v+[x-4,8]],'#0C1827',4)
    text(60,42,'PUCHI KART     /     CHAVOLTEPEC                                     925 – 1 097 m',20,teal,True)
    text(58,78,'Atajo a la derecha en la salida del túnel',42,ink,True)
    text(60,684,'Entrada',24,ink,True)
    text(413,498,'6 monedas',26,gold,True);text(413,534,'970 – 1 000 m',21,muted)
    line([(491,476),(491,435)],gold)
    text(638,572,'Turbo fijo',26,teal,True);text(638,608,'1 012 m',21,muted)
    line([(678,548),(678,505)],teal)
    text(1150,406,'Regreso al eje',24,ink,True)
    line([(1212,458),(1212,510)],muted)
    text(1070,181,'Longitud de la trazada',22,muted)
    line([(1072,248),(1113,248)],ink,4)
    line([(1072,293),(1113,293)],teal,5)
    for i,(label,num,c) in enumerate([('Eje',center_length,ink),('Interior',short_length,teal)]):
        text(1132,226+i*45,label,26,c,True)
        text(1272,226+i*45,f'{num:.2f} m'.replace('.',','),26,c,True)
    line([(60,760),(1420,760)],'#37516A',2)
    text(62,787,f'{center_length-short_length:.1f} m menos por el interior'.replace('.',','),31,teal,True)
    text(62,839,'Ambas líneas salen y vuelven al mismo punto de la calzada. La diferencia se mide en 3D, sin contar el turbo.',23,muted)
    line([(1247,813),(1247,799),(1412,799),(1412,813)],muted)
    text(1304,764,'20 m',20,muted)
    im.resize(size,Image.Resampling.LANCZOS).save(REPORT/'Circuitos-Atajo.png')

if __name__=='__main__':
    build()

