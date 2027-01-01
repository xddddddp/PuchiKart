"""Métricas derivadas del recorrido realmente exportado y de las mallas PKM1."""
import csv, re
from decimal import Decimal, ROUND_HALF_UP
from collections import Counter
from types import SimpleNamespace
from PIL import Image,ImageDraw,ImageFont
from pkm import loadpkm
from mesh import FILES, OUT, REPORT, np, cv2
from clearance import prisms,overlap
from sample import SCALES,gauss,normal,curvature,distances

NAMES={'Castle':'Castillo','Chavoltepec':'Chavoltepec','Canyon':'Cañón','Rocky':'Rocky Pass','Galaxy':'Órbita','Misty':'Polvito','Meteoro':'Meteoro','Banshee':'Banshee Boardwalk','Turnpike':'Turnpike'}
NOTES={
    'Banshee':'La ruta atraviesa el cobertizo por el lado libre del hueco en forma de estrella. Los tablones se complementan con una banda jugable continua de 11 m. Entre los apoyos de madera y las curvas próximas al agua interesa comprobar el contraste de las señales con la niebla densa y las luces verdosas.',
    'Turnpike':'La banda jugable mide 16 m y reparte el espacio entre cuatro carriles. El cruce conserva dos alturas, separadas unos 11,6 m. Bajo el puente se interrumpe la lluvia entre el 49,58 % y el 50,71 % de vuelta. Los vehículos de tráfico y los conos se colocan en la simulación. La planta solo representa la geometría fija, los barriles y los impulsores.',
    'Meteoro':'La pista parte del modelo map_tkgcz. La altura del entorno y del recorrido usa un factor adicional de 0,145 para moderar las pendientes a 150 cc. La iluminación usa niebla, el cielo espacial y los faros de los vehículos. Se prescindió de farolas y se añadieron rocas en movimiento fuera de la calzada. Conviene comprobar los cambios de rasante y las curvas con ocho pilotos.',
    'Castle':'El recorrido usa las mallas Pista y Suelo Torre. Sustituye dos saltos de puente por enlaces continuos, sube por la espiral, baja por una escalinata suavizada y regresa por el vestíbulo. Se desplazó la salida a una rama recta junto a la meta antigua. En la espiral hay dos alturas distintas en la misma proyección. Conviene probar la cámara y el reinicio tras un golpe allí.',
    'Chavoltepec':'''El atajo se abre a la derecha en la curva de salida del túnel. Sigue las seis monedas de los metros 970 a 1000 y recoge el turbo fijo en el 1012. La calzada recupera su anchura habitual hacia el metro 1081. La siguiente fila de barriles queda a unos 51 m del turbo.

![Trayectoria por el interior y por el eje](Circuitos-Atajo.png)

La [comparación geométrica](../Tools/Tracks/compare.py) mide **164,95 m por el interior frente a 171,85 m por el eje** entre los mismos puntos. La diferencia de 6,90 m depende de la trazada. El tiempo ganado también depende del tráfico, el agarre y el uso del turbo. Ambas líneas comparten una calzada continua y permiten cambiar de carril.

La nueva banda enlaza P3 con P7. Cruza unos 20 m de la entrada de P6, nivelados entre 1,6 y 2,7 m sobre el pavimento antiguo, para evitar el desnivel del puente cortado. La parte exterior del puente queda fuera del recorrido. Conviene comprobar la salida del túnel con ocho pilotos y revisar el techo desde la cámara de carrera.''',
    'Canyon':'ROAD_3 es una bajada abierta. Se utilizó el tramo alto de la carretera para la primera mitad y se trazó un viaducto nuevo de regreso sobre el precipicio. Conviene revisar los dos enlaces y la orientación al reincorporarse.',
    'Misty':'La vuelta enlaza la horquilla norte con el muelle exterior. El tramo final baja por el túnel bajo el agua y vuelve a la recta de meta. Conviene probar el cambio de iluminación al entrar y al salir del túnel, especialmente con dos cámaras.',
    'Rocky':'Rocky Pass se corre a dos vueltas. El trazado sigue el eje de los dos carriles y omite la vía de escape. Conviene probar los adelantamientos en las horquillas de montaña y comprobar la visibilidad con lluvia.',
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

def simulator():
    raw=(REPORT.parent/'Tests/Sim/Resultados.txt').read_text(encoding='utf-8-sig')
    stats={}
    for key,name in NAMES.items():
        match=re.search(rf'^{re.escape(name)}[ \t]+([23])\s+([0-9]+,[0-9]+) s\s+([1-8])\s*$',raw,re.M)
        if not match:raise ValueError(f'Falta el resultado del simulador para {name}')
        laps,elapsed,rank=match.groups()
        if int(laps)!=(2 if key=='Rocky' else 3):raise ValueError(f'Vueltas inesperadas para {name}')
        stats[key]=(int(laps),Decimal(elapsed.replace(",",".")),int(rank))
    if '918 carreras completadas y 918 aprobadas' not in raw or '202701' not in raw:
        raise ValueError('Revisar la descripción de las pruebas V6')
    return stats

def seconds(t):
    return f'{t.quantize(Decimal("0.001"),rounding=ROUND_HALF_UP)} s'.replace('.',',')

def verify(p,t):
    count=0
    for ii,jj,tr,he,hw in prisms(SimpleNamespace(t=t),p,1):
        count+=int(overlap(tr,he+.1,hw+.02,.11,3.).sum())
    return count

def zone_text(seg,ds,limit=4):
    best=sorted(sorted(seg,key=lambda r:r[0]-r[1])[:limit])
    return ', '.join(f'{round(a*ds)}–{round(b*ds)} m' for a,b in best) or 'Sin tramos que cumplan el criterio'

def draw(name,p,info,rows,k,laps):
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
    txt(1067,88,f'{laps} vueltas     ·     8 pilotos     ·     150 cc',24,muted,False,'ra')
    d.rounded_rectangle((1110*factor,44*factor,1510*factor,946*factor),radius=22*factor,fill=pane)
    txt(1142,78,'PERFIL DE VUELTA',19,muted,True)
    for j,(label,val) in enumerate(info):
        y=126+58*j
        line([(1142,y+45),(1478,y+45)],'#2b3b52')
        txt(1142,y,label,22,muted)
        txt(1478,y,val,22,text,True,'ra')
    txt(1142,624,'LEYENDA',19,muted,True)
    for j,(label,color) in enumerate([('Recta y curva suave',blue),('Curva cerrada',pink),('Fila de tres barriles',yellow),('Acelerador',green),('Salida y meta',text)]):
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
        if name=='Turnpike' and round(i/len(p)*8)==4:delta=np.array([-29.,36.])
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
    stats=simulator()
    runs=[]
    lines=['# Puchi Kart V6 · Nueve circuitos a 150 cc','',
        'Rocky Pass tiene dos vueltas y los otros ocho circuitos tienen tres. Las distancias siguen el eje tridimensional y se redondean después de calcular el recorrido completo. El ancho mide la banda jugable. Los tiempos proceden del simulador C++ sin Unreal.','',
        '| Circuito | Vuelta | Carrera | Ancho mín. / medio / máx. | Rectas | Curvas | Media por vuelta |',
        '| --- | ---: | ---: | ---: | ---: | ---: | ---: |']
    detail=[]
    checks=[]
    all_turns=[]
    with (REPORT/'Sectores.csv').open('w',encoding='utf-8-sig',newline='') as f:
        wr=csv.writer(f)
        wr.writerow(['mapa','sector','inicio_m','fin_m','anchura_min_m','anchura_media_m','recta_pct','curvas_inicio','filas_barriles','pads','monedas','triangulos_entorno'])
        assert set(NAMES)==set(FILES)-{'Kalimari','London'}  # historical V6 report only
        for name in NAMES:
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
            laps,elapsed,rank=stats[name]
            average=seconds(elapsed/laps)
            runs.append(f'| {NAMES[name]} | {laps} | {seconds(elapsed)} | {average} | {rank} |')
            costs=[sum(c[4]==i for c in turns) for i in range(3)]
            counts=Counter(r[0] for r in rows)
            for j in range(8):
                use=sec==j
                c=Counter(kind for kind,fr,l in rows if int(fr*8)==j)
                wr.writerow([name,j+1,round(length*j/8),round(length*(j+1)/8),round(w[use].min(),1),round(w[use].mean(),1),round(straight[use].mean()*100,1),sum(sec[q[0]]==j for q in turns),c['box']//3,c['pad'],c['coin'],tris[j]])
            width=' / '.join(f'{x:.1f}' for x in (w.min(),w.mean(),w.max()))
            lines.append(f'| [{NAMES[name]}]({name}.png) | {length:.0f} m | {length*laps:.0f} m | {width} m | {straight.mean()*100:.0f} % | {len(turns)} | {average} |')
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
                drift_label='Derrape en solitario'
            pad_locations=('en el metro ' if counts['pad']==1 else 'en los metros ')+pickup('pad')
            detail.extend(['',f'## {NAMES[name]}','',NOTES[name],'',f'![Vista en planta de {NAMES[name]}]({name}.png)','',
                f'- **Curvas.** Suaves {costs[0]} · Medias {costs[1]} · Difíciles {costs[2]}. Desnivel entre extremos de {np.ptp(p[:,2]):.1f} m.',
                f'- **{drift_label}.** {zone_text(drift,ds)}.',
                f'- **Adelantamiento.** {zone_text(passing,ds)}.',
                f'- **Posible monotonía.** {zone_text(repeats,ds)}.',
                f'- **Prioridad de pruebas de IA.** {zone_text(risk,ds)}.',
                f'- **Barriles.** {counts["box"]//3} filas de tres, situadas en los metros {pickup("box")}.',
                f'- **Impulsores.** {counts["pad"]} por vuelta, {pad_locations}. Hay {counts["coin"]} monedas.',
                f'- **Mayor concentración de geometría.** Sector {1+tris.argmax()} con {tris.max()} triángulos del escenario.'])
            draw(name,p,[('Longitud',f'{length:.0f} m'),('Media piloto 0',average),('Ancho medio',f'{w.mean():.1f} m'),('Rectas',f'{straight.mean()*100:.0f} %'),('Curvas',len(turns)),('Filas de barriles',counts['box']//3),('Impulsores',counts['pad']),('Monedas',counts['coin'])],rows,k,laps)
    with (REPORT/'Curvas.csv').open('w',encoding='utf-8-sig',newline='') as f:
        wr=csv.writer(f)
        wr.writerow(['mapa','curva','inicio_m','fin_m','sentido','radio_min_m','giro_grados','dificultad'])
        wr.writerows(all_turns)
    lines.extend(['','El [desglose en ocho sectores](Sectores.csv) asigna cada triángulo del entorno PKM a la muestra 3D más cercana a su centroide. Es una medida de densidad geométrica. No mide tiempo de GPU, visibilidad ni triángulos de pilotos y accesorios. La [tabla de curvas](Curvas.csv) incluye la entrada, la salida, el radio mínimo y el sentido de cada giro.','',
        '## Prueba del simulador de carrera sin el editor','',
        'Las [pruebas registradas](../Tests/Sim/Resultados.txt) completaron 918 carreras con ocho vehículos. El [simulador](../Tests/Sim/SimTests.cpp) integra la física a 120 Hz. En cada pista se comparó la semilla 202701 con entradas a 30 y 144 Hz y se probaron otras 100 semillas a 60 Hz. La tabla recoge la carrera de referencia del piloto 0 con la parrilla GridFor(202701). La media divide el tiempo de esa carrera por sus vueltas. El rendimiento gráfico en UE 5.6.1 queda pendiente de medición.','',
        '| Circuito | Vueltas | Tiempo de carrera | Media por vuelta | Posición |',
        '| --- | ---: | ---: | ---: | ---: |',*runs,'',
        '## Comprobación geométrica','',
        '| Circuito | Escala base | Muestras | Paso 3D en m | Triángulos de entorno | Intersecciones |','| --- | ---: | ---: | ---: | ---: | ---: |',*checks,'',
        'Se verificó la malla empaquetada frente a prismas sucesivos que cubren la banda desde 0,11 hasta 3 m sobre la línea central. La calzada visible se sitúa a 0,12 m. La prueba estática no incluye el arco de salida, la cámara, los efectos, los pilotos ni los objetos creados durante la partida.',
        '', '## Cómo leer los resultados','',
        'Los intervalos indican metros desde la salida, en sentido de carrera. Se listan hasta cuatro tramos largos por categoría. En las plantas, el rosa señala radios menores de 29 m. Los números del 2 al 8 marcan comienzos de sector. El primero empieza en la línea de salida.',
        '',
        '- **Rectas y curvas.** La curvatura horizontal se calcula sobre una ventana de unos 16 m. Se considera recta una sección de radio superior a 160 m. Una curva debe durar al menos 13 m y acumular 22° de giro. Se agrupan interrupciones cortas. La dificultad sube a media con radio inferior a 48 m o giro de 75°, y a difícil con menos de 24 m o al menos 140°.',
        '- **Derrape y adelantamiento.** Se buscan curvas de 16 a 58 m de radio con 8,4 m de ancho y 24 m de desarrollo para derrapar. Si ninguna curva cumple estos criterios, se indican tramos para practicar en solitario de al menos 26 m con radio de 24 a 58 m. Para adelantar se buscan 38 m de recorrido con más de 7,25 m de ancho y radio superior a 85 m.',
        '- **Repetición y riesgo.** La monotonía identifica arcos de más de 95 m casi rectos. Los puntos para probar la IA incluyen pendientes superiores al 25,5 %, curvas de menos de 24 m de radio o curvas estrechas de menos de 40 m de radio. Estos intervalos orientan las pruebas manuales.',
        '- **Recogidas.** Las marcas de barriles e impulsores se leen de los archivos de objetos de cada pista. La posición longitudinal se expresa en metros desde la salida. La posición lateral de algunos impulsores puede variar entre vueltas.',
        '',*detail])
    (REPORT/'Circuitos.md').write_bytes(('\n'.join(lines)+'\n').encode('utf8'))
if __name__=='__main__':build_reports()
