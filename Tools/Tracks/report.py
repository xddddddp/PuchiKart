"""Métricas derivadas del recorrido realmente exportado y de las mallas PKM1."""
import csv
from collections import Counter
from types import SimpleNamespace
from PIL import Image,ImageDraw,ImageFont
from pkm import loadpkm
from mesh import FILES, OUT, REPORT, np, cv2
from clearance import prisms,overlap
from sample import SCALES,gauss,normal,curvature,distances

NAMES={'Castle':'Castillo','Chavoltepec':'Chavoltepec','Canyon':'Cañón','Rocky':'Rocky Pass','Galaxy':'Órbita'}
NOTES={
    'Castle':'El recorrido usa las mallas Pista y Suelo Torre. Sustituye dos saltos de puente por enlaces continuos, sube por la espiral, baja por una escalinata suavizada y regresa por el vestíbulo. Se desplazó la salida a una rama recta junto a la meta antigua. En la espiral hay dos alturas distintas en la misma proyección. Conviene probar la cámara y el reinicio tras un golpe allí.',
    'Chavoltepec':'''El atajo se abre a la derecha en la curva de salida del túnel. Sigue las seis monedas de los metros 970 a 1000 y recoge el turbo fijo en el 1012. La calzada recupera su anchura habitual hacia el metro 1081. La siguiente fila de cajas queda a unos 51 m del turbo.

![Trayectoria por el interior y por el eje](Circuitos-Atajo.png)

La [comparación geométrica](../Tools/Tracks/compare.py) mide **164,95 m por el interior frente a 171,85 m por el eje** entre los mismos puntos. El ahorro de 6,90 m depende de la trazada. El tiempo ganado también depende del tráfico, el agarre y el uso del turbo. Ambas líneas comparten una calzada continua y permiten cambiar de carril.

La nueva banda enlaza P3 con P7. Cruza unos 20 m de la entrada de P6, nivelados entre 1,6 y 2,7 m sobre el pavimento antiguo, para evitar el desnivel del puente cortado. La parte exterior del puente queda fuera del recorrido. Conviene comprobar la salida del túnel con ocho pilotos y revisar el techo desde la cámara de carrera.''',
    'Canyon':'ROAD_3 es una bajada abierta. Se utilizó el tramo alto de la carretera para la primera mitad y se trazó un viaducto nuevo de regreso sobre el precipicio. Cerca del 49 % de las secciones de muestreo interceptan el asfalto original. El resto requiere la calzada procedimental. Conviene revisar los dos enlaces y la orientación al reincorporarse.',
    'Rocky':'El GLB trae un atlas único. Se siguieron las aristas interiores de los dos carriles de carretera y se unieron las discontinuidades de otra textura en la recta de meta y en el puente. Se omitió la vía de escape. Es la carrera más larga y estrecha. Conviene probar los adelantamientos en las horquillas de montaña.',
    'Galaxy':'Se leyó el GLB interno del ZIP. El trazado sigue las texturas de roca y salida y algunas superficies sin textura. Se eligió la rama ancha del paso dividido y se suavizaron los cambios de altura de las rampas. Conviene revisar el paso de las compuertas y la última bajada.'
}
def spans(mark,ds,mind=0):
    change=np.flatnonzero(np.diff(np.r_[False,mark,False])).reshape(-1,2)
    return [(int(a),int(b)) for a,b in change if (b-a)*ds>=mind]
def corners(k,ds):
    out=[]
    for side in (-1,1):
        sel=side*k>.00625
        for a,b in spans(~sel,ds):
            if (b-a)*ds<13 and a>0 and b<len(sel):sel[a:b]=True
        for a,b in spans(sel,ds,13):
            turn=np.rad2deg((side*k[a:b]).sum()*ds)
            if turn<22: continue
            radius=1/abs(k[a:b]).max()
            level=2 if radius<24 or turn>=140 else 1 if radius<48 or turn>=75 else 0
            out.append((a,b,radius,turn,level,'derecha' if side>0 else 'izquierda'))
    return sorted(out)

def clock(t):
    t=round(t)
    return f'{t//60} min {t%60:02d} s' if t>=60 else f'{t} s'

def estimate(k,ds):
    # Misma referencia de agarre y multiplicador que un piloto IA intermedio.
    v=np.clip(np.sqrt(27/np.maximum(abs(k),.00001)),12,160/3.6)*.93
    for _ in range(3):
        for i in reversed(range(len(v))):v[i-1]=min(v[i-1],np.sqrt(v[i]**2+2*15.5*ds))
        for i in range(len(v)):v[i]=min(v[i],np.sqrt(v[i-1]**2+2*6.5*ds))
    return (ds/v).sum()

def verify(p,t):
    count=0
    for ii,jj,tr,he,hw in prisms(SimpleNamespace(t=t),p,1):
        count+=int(overlap(tr,he+.1,hw+.02,.11,3.).sum())
    return count

def zone_text(seg,ds,limit=4):
    best=sorted(sorted(seg,key=lambda r:r[0]-r[1])[:limit])
    return ', '.join(f'{round(a*ds)}–{round(b*ds)} m' for a,b in best) or 'Sin tramos que cumplan el criterio'

def draw(name,p,info,rows,k):
    # Mapa vectorial calculado desde la curva exportada.
    factor=2
    w,h=1560,990
    bg='#0c1624'; pane='#121f31'; text='#f5f7fd'; muted='#abc1d5'
    blue='#89a5c9'; green='#50e3bd'; yellow='#ffc675'; pink='#f282b4'
    im=Image.new('RGB',(w*factor,h*factor),bg)
    d=ImageDraw.Draw(im)
    def txt(x,y,s,size=24,col=text,bold=False,anchor='la'):
        font=ImageFont.truetype('segoeuib.ttf' if bold else 'segoeui.ttf',size*factor)
        d.text((x*factor,y*factor),str(s),col,font=font,anchor=anchor)
    def line(points,col,th=1):d.line([(int(x*factor),int(y*factor)) for x,y in points],fill=col,width=int(th*factor),joint='curve')
    def dot(x,y,r,fill,outline=None):
        d.ellipse(tuple(round(factor*a) for a in (x-r,y-r,x+r,y+r)),fill,outline=outline,width=3)
    rot=np.array([[0,-1],[1,0]]) if name=='Canyon' else np.eye(2)
    plan=p[:,:2]@rot
    mid=(plan.min(0)+plan.max(0))/2
    scale=min(np.array([940,655])/np.ptp(plan,axis=0))
    xy=(plan-mid)*scale+[557,337 if name=='Canyon' else 493]
    txt(56,40,'PUCHI KART     /     CIRCUITOS',19,green,True)
    txt(56,68,NAMES[name],42,text,True)
    txt(1067,88,'3 vueltas     ·     8 pilotos',24,muted,False,'ra')
    d.rounded_rectangle((1110*factor,44*factor,1510*factor,946*factor),radius=22*factor,fill=pane)
    txt(1142,78,'PERFIL DE VUELTA',19,muted,True)
    for j,(label,val) in enumerate(info):
        y=126+58*j
        line([(1142,y+45),(1478,y+45)],'#2b3b52')
        txt(1142,y,label,22,muted)
        txt(1478,y,val,22,text,True,'ra')
    txt(1142,624,'LEYENDA',19,muted,True)
    for j,(label,color) in enumerate([('Recta y curva suave',blue),('Curva cerrada',pink),('Fila de tres cajas',yellow),('Acelerador',green),('Salida y meta',text)]):
        y=687+j*48
        if j<2:line([(1148,y),(1180,y)],color,8)
        elif j==2:dot(1164,y,8,color)
        elif j==3:
            line([(1156,y-10),(1166,y),(1156,y+10)],color,5)
            line([(1169,y-10),(1179,y),(1169,y+10)],color,5)
        else:line([(1164,y-12),(1164,y+12)],color,7)
        txt(1200,y,label,21,text,False,'lm')
    scale_m=next((v for v in [500,200,100,50,20] if scale*v<202),10)
    unit=scale*scale_m
    for a in np.arange(557%unit,1100,unit):
        if a>50:line([(a,146),(a,859)],'#142338')
    for a in np.arange(493%unit,860,unit):
        if a>145:line([(55,a),(1064,a)],'#142338')
    loop=np.vstack([xy,xy[0]])
    line(loop,'#2c435f',18)
    line(loop,blue,10)
    for i in np.flatnonzero(abs(k)>1/29):
        line(loop[i:i+2],pink,10)
    norm=normal(p)@rot
    for i in np.linspace(0,len(p),9,endpoint=True).astype(int)[1:-1]:
        x,y=xy[i];delta=norm[i]*26
        if name=='Canyon':delta=np.array([0.,51. if i<len(p)*.49 else -51.])
        x2,y2=xy[i]+delta
        if x2>1035 or y2>840 or y2<159:x2,y2=xy[i]-delta
        line([(x,y),(x2,y2)],muted,1.5)
        dot(x2,y2,15,pane,muted)
        txt(x2,y2-2,str(1+round(i/len(p)*8)),17,text,True,'mm')
    for kind,f,lateral in rows:
        i=round(f*len(p))%len(p)
        x,y=xy[i]
        if kind=='box' and lateral==0:
            dot(x,y,8,yellow,bg)
        if kind=='pad':
            dot(x,y,13,bg,green)
            line([(x-4,y-6),(x+4,y),(x-4,y+6)],green,4)
    for idx in [0]:
        point=xy[idx]
        v=norm[idx]
        line([point-v*16,point+v*16],bg,11)
        line([point-v*16,point+v*16],text,6)
        t=np.array([v[1],-v[0]])
        line([point+10*t-8*v,point+19*t,point+10*t+8*v],text,4)
    if name=='Canyon':
        txt(87,548,'ALTURA SOBRE EL PUNTO MÁS BAJO',18,green,True)
        profile=p[:,2]-p[:,2].min()
        for elev in [0,50,100,150]:
            line([(172,794-elev),(1029,794-elev)],'#34455b')
            txt(92,794-elev,f'{elev} m',18,muted,False,'lm')
        for frac in [0,.25,.5,.75,1.0]:
            x=172+857*frac
            txt(x,820,f'{round(100*frac)} %',18,muted,False,'ma')
        line(np.stack((np.linspace(172,1029,len(p)+1),794-np.r_[profile,profile[0]]),1),green,4)
        txt(346,620,'Bajada',18,text,True,'ma')
        txt(792,620,'Viaducto de retorno',18,text,True,'ma')
    line([(58,906),(58,917),(58+unit,917),(58+unit,906)],muted,2)
    txt(58+unit/2,875,f'{scale_m} m',21,muted,False,'ma')
    txt(1067,891,'Los números marcan el inicio de cada octavo de vuelta.',20,muted,False,'ra')
    im.resize((w,h),Image.Resampling.LANCZOS).save(REPORT/(name+'.png'))

def build_reports():
    lines=['# Análisis de los circuitos de Puchi Kart','',
        'Las distancias se miden sobre la línea central generada. Cada carrera tiene tres vueltas. La anchura corresponde a la banda jugable superpuesta, ajustada a las superficies del modelo. Los tiempos son estimaciones cinemáticas. No se ha ejecutado Unreal.','',
        '| Circuito | Vuelta | Carrera | Ancho mín. / medio / máx. | Rectas | Curvas | Vuelta estimada |',
        '| --- | ---: | ---: | ---: | ---: | ---: | ---: |']
    detail=[]
    checks=[]
    all_turns=[]
    with (REPORT/'Sectores.csv').open('w',encoding='utf-8-sig',newline='') as f:
        wr=csv.writer(f)
        wr.writerow(['mapa','sector','inicio_m','fin_m','anchura_min_m','anchura_media_m','recta_pct','curvas_inicio','filas_cajas','pads','monedas','triangulos_entorno'])
        for name in FILES:
            p=np.loadtxt(OUT/(name+'.csv'),delimiter=',')
            with (OUT/(name+'_items.csv')).open() as fi: rows=[(kind,float(fr),float(l)) for kind,fr,l in csv.reader(fi)]
            t=np.vstack(loadpkm(name,False)[1])
            d=distances(p[:,:3]);ds=d.mean();length=d.sum()
            w=p[:,3]*2
            k=gauss(curvature(p,4),1.25)
            turns=corners(k,ds)
            for number,(a,b,r,deg,level,side) in enumerate(turns,1):
                all_turns.append([name,number,round(a*ds,1),round(b*ds,1),side,round(r,1),round(deg,1),('suave','media','difícil')[level]])
            sec=np.arange(len(p))*8//len(p)
            # El centroide 3D asigna elementos a la altura correcta de puentes y túneles.
            pts=np.ascontiguousarray(t.mean(1),np.float32)
            _,near=cv2.batchDistance(pts,np.ascontiguousarray(p[:,:3],np.float32),cv2.CV_32F,normType=cv2.NORM_L2SQR,K=1)
            tris=np.bincount(sec[near.ravel()],minlength=8)
            straight=abs(k)<1/160
            time=estimate(k,ds)
            costs=[sum(c[4]==i for c in turns) for i in range(3)]
            counts=Counter(r[0] for r in rows)
            for j in range(8):
                use=sec==j
                c=Counter(kind for kind,fr,l in rows if int(fr*8)==j)
                wr.writerow([name,j+1,round(length*j/8),round(length*(j+1)/8),round(w[use].min(),1),round(w[use].mean(),1),round(straight[use].mean()*100,1),sum(sec[q[0]]==j for q in turns),c['box']//3,c['pad'],c['coin'],tris[j]])
            width=' / '.join(f'{x:.1f}' for x in (w.min(),w.mean(),w.max()))
            lines.append(f'| [{NAMES[name]}]({name}.png) | {length:.0f} m | {length*3:.0f} m | {width} m | {straight.mean()*100:.0f} % | {len(turns)} | {clock(time)} |')
            drift=spans((abs(k)>=1/58)&(abs(k)<1/16)&(w>=8.4),ds,24)
            passing=spans((abs(k)<1/85)&(w>7.25),ds,38)
            repeats=spans(abs(k)<1/140,ds,95)
            risk=spans((abs(k)>1/24)|((w<8.2)&(abs(k)>1/40))|(abs(np.gradient(p[:,2]))/ds>.255),ds,8)
            def pickup(kind):
                return ', '.join(str(round(fr*length)) for typ,fr,l in rows if typ==kind and (typ!='box' or l==0))
            collisions=verify(p,t)
            if collisions:raise ValueError(f'{name} obstruido, {collisions} cruces')
            checks.append(f'| {NAMES[name]} | {SCALES[name]} | {len(p)} | {d.min():.3f}–{d.max():.3f} | {len(t)} | {collisions} |')
            drift_label='Derrape'
            if not drift:
                drift=spans((abs(k)>=1/58)&(abs(k)<1/24),ds,26)
                drift_label='Derrape en solitario por falta de espacio'
            pad_locations=('en el metro ' if counts['pad']==1 else 'en los metros ')+pickup('pad')
            detail.extend(['',f'## {NAMES[name]}','',NOTES[name],'',f'![Vista en planta de {NAMES[name]}]({name}.png)','',
                f'- **Curvas.** Suaves {costs[0]} · Medias {costs[1]} · Difíciles {costs[2]}. Desnivel entre extremos de {np.ptp(p[:,2]):.1f} m.',
                f'- **{drift_label}.** {zone_text(drift,ds)}.',
                f'- **Adelantamiento.** {zone_text(passing,ds)}.',
                f'- **Posible monotonía.** {zone_text(repeats,ds)}.',
                f'- **Prioridad de pruebas de IA.** {zone_text(risk,ds)}.',
                f'- **Cajas.** {counts["box"]//3} filas de tres, situadas en los metros {pickup("box")}.',
                f'- **Impulsores.** {counts["pad"]} por vuelta, {pad_locations}. Hay {counts["coin"]} monedas.',
                f'- **Mayor concentración de geometría.** Sector {1+tris.argmax()} con {tris.max()} triángulos del escenario.'])
            draw(name,p,[('Longitud',f'{length:.0f} m'),('Vuelta estimada',clock(time)),('Ancho medio',f'{w.mean():.1f} m'),('Rectas',f'{straight.mean()*100:.0f} %'),('Curvas',len(turns)),('Filas de cajas',counts['box']//3),('Impulsores',counts['pad']),('Monedas',counts['coin'])],rows,k)
    with (REPORT/'Curvas.csv').open('w',encoding='utf-8-sig',newline='') as f:
        wr=csv.writer(f)
        wr.writerow(['mapa','curva','inicio_m','fin_m','sentido','radio_min_m','giro_grados','dificultad'])
        wr.writerows(all_turns)
    lines.extend(['','El [desglose en ocho sectores](Sectores.csv) asigna cada triángulo del entorno PKM a la muestra 3D más cercana a su centroide. Es una medida de densidad geométrica. No mide tiempo de GPU, visibilidad ni triángulos de pilotos y accesorios. La [tabla de curvas](Curvas.csv) incluye la entrada, la salida, el radio mínimo y el sentido de cada giro.','',
        '## Prueba del simulador de carrera sin el editor','',
        'El [ensayo de C++](../Tests/Sim/SimTests.cpp) con semilla 202701 se ejecutó a ritmos de entrada de 30 y 144 fotogramas por segundo. El piloto automático del puesto de control 0, con atributos de valor 5, terminó las tres vueltas en las dos ejecuciones. El tiempo no incluye la cuenta atrás. Las comprobaciones de progreso de los demás pilotos y de coherencia de resultados entre frecuencias se superaron. Estos ritmos de entrada no miden el rendimiento gráfico de una PC.','',
        '| Circuito | Tres vueltas | Media por vuelta | Posición |',
        '| --- | ---: | ---: | ---: |',
        '| Castillo | 199,333 s | 66,44 s | 5 |',
        '| Chavoltepec | 101,792 s | 33,93 s | 6 |',
        '| Cañón | 241,500 s | 80,50 s | 2 |',
        '| Rocky Pass | 444,142 s | 148,05 s | 1 |',
        '| Órbita | 88,367 s | 29,46 s | 1 |','',
        '## Comprobación geométrica','',
        '| Circuito | Escala uniforme | Muestras | Paso 3D en m | Triángulos de entorno | Intersecciones |','| --- | ---: | ---: | ---: | ---: | ---: |',*checks,'',
        'Se verificó la malla empaquetada frente a prismas sucesivos que cubren la banda desde 0,11 hasta 3 m sobre la línea central. La calzada visible se sitúa a 0,12 m. La máscara de descarte retira elementos que invadían ese espacio, incluidos barriles y señales. La prueba estática no incluye el arco de salida, la cámara, los efectos, los pilotos ni los objetos creados durante la partida.',
        '', '## Cómo leer los resultados','',
        'Los intervalos indican metros desde la salida, en sentido de carrera. Se listan hasta cuatro tramos largos por categoría. En las plantas, el rosa señala radios menores de 29 m. Los números del 2 al 8 marcan comienzos de sector. El primero empieza en la línea de salida.',
        '',
        '- **Rectas y curvas.** La curvatura horizontal se calcula sobre una ventana de unos 16 m. Se considera recta una sección de radio superior a 160 m. Una curva debe durar al menos 13 m y acumular 22° de giro. Se agrupan interrupciones cortas. La dificultad sube a media con radio inferior a 48 m o giro de 75°, y a difícil con menos de 24 m o al menos 140°.',
        '- **Vuelta estimada.** Una vuelta lanzada usa la referencia de agarre 5 de la IA, aptitud 0,93, aceleración efectiva supuesta de 6,5 m/s² y frenado de 15,5 m/s². El límite previo al factor de aptitud es 160 km/h. No se predice el efecto de cambios de marcha, tráfico, derrapes o ítems.',
        '- **Derrape y adelantamiento.** Se buscan curvas de 16 a 58 m de radio con 8,4 m de ancho y 24 m de desarrollo para derrapar. En Rocky Pass se recomiendan únicamente derrapes en solitario con radio de 24 a 58 m. Para adelantar se buscan 38 m de recorrido con más de 7,25 m de ancho y radio superior a 85 m.',
        '- **Repetición y riesgo.** La monotonía identifica arcos de más de 95 m casi rectos. Los puntos para probar la IA incluyen pendientes superiores al 25,5 %, curvas de menos de 24 m de radio o curvas estrechas de menos de 40 m de radio. Son candidatos para pruebas, no bloqueos observados.',
        '- **Recogidas.** Las filas de cajas favorecen zonas de visibilidad despejada. El algoritmo mantiene los impulsores a 46 m o más de las filas y evita curvas cerradas en los 50 m siguientes. Sus ubicaciones se calculan a partir de la pista y son independientes del sorteo del ítem.',
        '',*detail])
    (REPORT/'Circuitos.md').write_text('\n'.join(lines)+'\n',encoding='utf8')
if __name__=='__main__':build_reports()

