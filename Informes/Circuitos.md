# Análisis de los circuitos de Puchi Kart

Las distancias se miden sobre la línea central generada. Cada carrera tiene tres vueltas. La anchura corresponde a la banda jugable superpuesta, ajustada a las superficies del modelo. Los tiempos son estimaciones cinemáticas. No se ha ejecutado Unreal.

| Circuito | Vuelta | Carrera | Ancho mín. / medio / máx. | Rectas | Curvas | Vuelta estimada |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Castillo](Castle.png) | 2402 m | 7206 m | 9.8 / 13.0 / 14.4 m | 39 % | 13 | 1 min 12 s |
| [Chavoltepec](Chavoltepec.png) | 1167 m | 3501 m | 13.2 / 15.0 / 25.9 m | 21 % | 9 | 37 s |
| [Cañón](Canyon.png) | 3217 m | 9651 m | 10.4 / 10.4 / 10.4 m | 40 % | 22 | 1 min 25 s |
| [Rocky Pass](Rocky.png) | 5955 m | 17864 m | 7.3 / 7.3 / 8.0 m | 49 % | 43 | 2 min 45 s |
| [Órbita](Galaxy.png) | 1046 m | 3137 m | 9.2 / 12.7 / 13.2 m | 47 % | 8 | 32 s |

El [desglose en ocho sectores](Sectores.csv) asigna cada triángulo del entorno PKM a la muestra 3D más cercana a su centroide. Es una medida de densidad geométrica. No mide tiempo de GPU, visibilidad ni triángulos de pilotos y accesorios. La [tabla de curvas](Curvas.csv) incluye la entrada, la salida, el radio mínimo y el sentido de cada giro.

## Prueba del simulador de carrera sin el editor

El [ensayo de C++](../Tests/Sim/SimTests.cpp) con semilla 202701 se ejecutó a ritmos de entrada de 30 y 144 fotogramas por segundo. El piloto automático del puesto de control 0, con atributos de valor 5, terminó las tres vueltas en las dos ejecuciones. El tiempo no incluye la cuenta atrás. Las comprobaciones de progreso de los demás pilotos y de coherencia de resultados entre frecuencias se superaron. Estos ritmos de entrada no miden el rendimiento gráfico de una PC.

| Circuito | Tres vueltas | Media por vuelta | Posición |
| --- | ---: | ---: | ---: |
| Castillo | 199,333 s | 66,44 s | 5 |
| Chavoltepec | 101,792 s | 33,93 s | 6 |
| Cañón | 241,500 s | 80,50 s | 2 |
| Rocky Pass | 444,142 s | 148,05 s | 1 |
| Órbita | 88,367 s | 29,46 s | 1 |

## Comprobación geométrica

| Circuito | Escala uniforme | Muestras | Paso 3D en m | Triángulos de entorno | Intersecciones |
| --- | ---: | ---: | ---: | ---: | ---: |
| Castillo | 0.78 | 1201 | 1.992–2.000 | 54605 | 0 |
| Chavoltepec | 0.58 | 584 | 1.997–1.998 | 46320 | 0 |
| Cañón | 0.78 | 1609 | 1.997–1.999 | 13486 | 0 |
| Rocky Pass | 0.67 | 2977 | 2.000–2.000 | 49381 | 0 |
| Órbita | 0.98 | 523 | 1.993–2.000 | 2468 | 0 |

Se verificó la malla empaquetada frente a prismas sucesivos que cubren la banda desde 0,11 hasta 3 m sobre la línea central. La calzada visible se sitúa a 0,12 m. La máscara de descarte retira elementos que invadían ese espacio, incluidos barriles y señales. La prueba estática no incluye el arco de salida, la cámara, los efectos, los pilotos ni los objetos creados durante la partida.

## Cómo leer los resultados

Los intervalos indican metros desde la salida, en sentido de carrera. Se listan hasta cuatro tramos largos por categoría. En las plantas, el rosa señala radios menores de 29 m. Los números del 2 al 8 marcan comienzos de sector. El primero empieza en la línea de salida.

- **Rectas y curvas.** La curvatura horizontal se calcula sobre una ventana de unos 16 m. Se considera recta una sección de radio superior a 160 m. Una curva debe durar al menos 13 m y acumular 22° de giro. Se agrupan interrupciones cortas. La dificultad sube a media con radio inferior a 48 m o giro de 75°, y a difícil con menos de 24 m o al menos 140°.
- **Vuelta estimada.** Una vuelta lanzada usa la referencia de agarre 5 de la IA, aptitud 0,93, aceleración efectiva supuesta de 6,5 m/s² y frenado de 15,5 m/s². El límite previo al factor de aptitud es 160 km/h. No se predice el efecto de cambios de marcha, tráfico, derrapes o ítems.
- **Derrape y adelantamiento.** Se buscan curvas de 16 a 58 m de radio con 8,4 m de ancho y 24 m de desarrollo para derrapar. En Rocky Pass se recomiendan únicamente derrapes en solitario con radio de 24 a 58 m. Para adelantar se buscan 38 m de recorrido con más de 7,25 m de ancho y radio superior a 85 m.
- **Repetición y riesgo.** La monotonía identifica arcos de más de 95 m casi rectos. Los puntos para probar la IA incluyen pendientes superiores al 25,5 %, curvas de menos de 24 m de radio o curvas estrechas de menos de 40 m de radio. Son candidatos para pruebas, no bloqueos observados.
- **Recogidas.** Las filas de cajas favorecen zonas de visibilidad despejada. El algoritmo mantiene los impulsores a 46 m o más de las filas y evita curvas cerradas en los 50 m siguientes. Sus ubicaciones se calculan a partir de la pista y son independientes del sorteo del ítem.


## Castillo

El recorrido usa las mallas Pista y Suelo Torre. Sustituye dos saltos de puente por enlaces continuos, sube por la espiral, baja por una escalinata suavizada y regresa por el vestíbulo. Se desplazó la salida a una rama recta junto a la meta antigua. En la espiral hay dos alturas distintas en la misma proyección. Conviene probar la cámara y el reinicio tras un golpe allí.

![Vista en planta de Castillo](Castle.png)

- **Curvas.** Suaves 1 · Medias 4 · Difíciles 8. Desnivel entre extremos de 76.9 m.
- **Derrape.** 78–188 m, 406–492 m, 1414–1594 m, 1636–1738 m.
- **Adelantamiento.** 576–760 m, 852–980 m, 1236–1408 m, 2226–2378 m.
- **Posible monotonía.** 584–754 m, 856–966 m, 1240–1402 m, 2244–2372 m.
- **Prioridad de pruebas de IA.** 314–336 m, 520–542 m, 1274–1328 m, 2052–2096 m.
- **Cajas.** 11 filas de tres, situadas en los metros 84, 354, 560, 738, 960, 1190, 1386, 1634, 1856, 2058, 2280.
- **Impulsores.** 3 por vuelta, en los metros 216, 1256, 2134. Hay 48 monedas.
- **Mayor concentración de geometría.** Sector 8 con 22237 triángulos del escenario.

## Chavoltepec

El atajo se abre a la derecha en la curva de salida del túnel. Sigue las seis monedas de los metros 970 a 1000 y recoge el turbo fijo en el 1012. La calzada recupera su anchura habitual hacia el metro 1081. La siguiente fila de cajas queda a unos 51 m del turbo.

![Trayectoria por el interior y por el eje](Circuitos-Atajo.png)

La [comparación geométrica](../Tools/Tracks/compare.py) mide **164,95 m por el interior frente a 171,85 m por el eje** entre los mismos puntos. El ahorro de 6,90 m depende de la trazada. El tiempo ganado también depende del tráfico, el agarre y el uso del turbo. Ambas líneas comparten una calzada continua y permiten cambiar de carril.

La nueva banda enlaza P3 con P7. Cruza unos 20 m de la entrada de P6, nivelados entre 1,6 y 2,7 m sobre el pavimento antiguo, para evitar el desnivel del puente cortado. La parte exterior del puente queda fuera del recorrido. Conviene comprobar la salida del túnel con ocho pilotos y revisar el techo desde la cámara de carrera.

![Vista en planta de Chavoltepec](Chavoltepec.png)

- **Curvas.** Suaves 2 · Medias 2 · Difíciles 5. Desnivel entre extremos de 32.4 m.
- **Derrape.** 42–120 m, 202–320 m, 366–454 m, 492–573 m.
- **Adelantamiento.** 741–855 m, 1005–1099 m.
- **Posible monotonía.** 747–845 m.
- **Prioridad de pruebas de IA.** 384–400 m, 508–520 m, 783–827 m.
- **Cajas.** 5 filas de tres, situadas en los metros 138, 342, 584, 812, 1063.
- **Impulsores.** 2 por vuelta, en los metros 764, 1012. Hay 30 monedas.
- **Mayor concentración de geometría.** Sector 6 con 6611 triángulos del escenario.

## Cañón

ROAD_3 es una bajada abierta. Se utilizó el tramo alto de la carretera para la primera mitad y se trazó un viaducto nuevo de regreso sobre el precipicio. Cerca del 49 % de las secciones de muestreo interceptan el asfalto original. El resto requiere la calzada procedimental. Conviene revisar los dos enlaces y la orientación al reincorporarse.

![Vista en planta de Cañón](Canyon.png)

- **Curvas.** Suaves 9 · Medias 11 · Difíciles 2. Desnivel entre extremos de 160.0 m.
- **Derrape.** 538–598 m, 1042–1080 m, 1523–1567 m, 3053–3149 m.
- **Adelantamiento.** 1649–1863 m, 1879–2013 m, 2023–2603 m, 2815–2943 m.
- **Posible monotonía.** 2067–2193 m, 2409–2593 m.
- **Prioridad de pruebas de IA.** 732–748 m, 768–802 m.
- **Cajas.** 14 filas de tres, situadas en los metros 78, 316, 576, 820, 1022, 1260, 1497, 1717, 1947, 2165, 2427, 2643, 2867, 3095.
- **Impulsores.** 4 por vuelta, en los metros 378, 1427, 2099, 2983. Hay 63 monedas.
- **Mayor concentración de geometría.** Sector 4 con 7284 triángulos del escenario.

## Rocky Pass

El GLB trae un atlas único. Se siguieron las aristas interiores de los dos carriles de carretera y se unieron las discontinuidades de otra textura en la recta de meta y en el puente. Se omitió la vía de escape. Es la carrera más larga y estrecha. Conviene probar los adelantamientos en las horquillas de montaña.

![Vista en planta de Rocky Pass](Rocky.png)

- **Curvas.** Suaves 13 · Medias 23 · Difíciles 7. Desnivel entre extremos de 153.2 m.
- **Derrape en solitario por falta de espacio.** 454–526 m, 1004–1064 m, 1860–1944 m, 4660–4746 m.
- **Adelantamiento.** 2488–2728 m, 2742–2964 m, 3740–3988 m, 5153–5419 m.
- **Posible monotonía.** 2224–2404 m, 2504–2680 m, 3744–3982 m, 5221–5417 m.
- **Prioridad de pruebas de IA.** 464–518 m, 1496–1560 m, 4812–4878 m, 4952–5017 m.
- **Cajas.** 26 filas de tres, situadas en los metros 110, 354, 574, 828, 1010, 1258, 1472, 1706, 1966, 2152, 2380, 2628, 2844, 3086, 3328, 3552, 3774, 3996, 4238, 4446, 4680, 4910, 5171, 5381, 5607, 5837.
- **Impulsores.** 8 por vuelta, en los metros 712, 1194, 1770, 2552, 3666, 4340, 5041, 5561. Hay 120 monedas.
- **Mayor concentración de geometría.** Sector 2 con 6671 triángulos del escenario.

## Órbita

Se leyó el GLB interno del ZIP. El trazado sigue las texturas de roca y salida y algunas superficies sin textura. Se eligió la rama ancha del paso dividido y se suavizaron los cambios de altura de las rampas. Conviene revisar el paso de las compuertas y la última bajada.

![Vista en planta de Órbita](Galaxy.png)

- **Curvas.** Suaves 0 · Medias 4 · Difíciles 4. Desnivel entre extremos de 25.8 m.
- **Derrape.** 204–260 m, 516–556 m, 592–632 m, 656–722 m.
- **Adelantamiento.** 272–462 m, 730–800 m, 808–886 m, 916–1046 m.
- **Posible monotonía.** 920–1046 m.
- **Prioridad de pruebas de IA.** 162–178 m, 216–234 m, 600–620 m, 968–988 m.
- **Cajas.** 5 filas de tres, situadas en los metros 114, 320, 498, 756, 934.
- **Impulsores.** 1 por vuelta, en el metro 406. Hay 21 monedas.
- **Mayor concentración de geometría.** Sector 7 con 474 triángulos del escenario.
