# Puchi Kart V6 · Nueve circuitos a 150 cc

Rocky Pass tiene dos vueltas y los otros ocho circuitos tienen tres. Las distancias siguen el eje tridimensional y se redondean después de calcular el recorrido completo. El ancho mide la banda jugable. Los tiempos proceden del simulador C++ sin Unreal.

| Circuito | Vuelta | Carrera | Ancho mín. / medio / máx. | Rectas | Curvas | Media por vuelta |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Castillo](Castle.png) | 2402 m | 7206 m | 9.8 / 13.0 / 14.4 m | 39 % | 13 | 60,214 s |
| [Chavoltepec](Chavoltepec.png) | 1167 m | 3501 m | 13.2 / 15.0 / 25.9 m | 21 % | 9 | 29,036 s |
| [Cañón](Canyon.png) | 3217 m | 9651 m | 10.4 / 10.4 / 10.4 m | 40 % | 22 | 74,442 s |
| [Rocky Pass](Rocky.png) | 5955 m | 11909 m | 10.3 / 10.3 / 10.3 m | 49 % | 43 | 135,957 s |
| [Órbita](Galaxy.png) | 1046 m | 3137 m | 9.2 / 12.7 / 13.2 m | 47 % | 8 | 26,630 s |
| [Polvito](Misty.png) | 1514 m | 4542 m | 10.2 / 12.6 / 12.8 m | 35 % | 14 | 36,594 s |
| [Meteoro](Meteoro.png) | 1863 m | 5590 m | 10.3 / 11.4 / 12.6 m | 48 % | 9 | 46,995 s |
| [Banshee Boardwalk](Banshee.png) | 2330 m | 6989 m | 11.0 / 11.0 / 11.0 m | 64 % | 17 | 52,300 s |
| [Turnpike](Turnpike.png) | 2121 m | 6363 m | 16.0 / 16.0 / 16.0 m | 49 % | 5 | 55,981 s |

El [desglose en ocho sectores](Sectores.csv) asigna cada triángulo del entorno PKM a la muestra 3D más cercana a su centroide. Es una medida de densidad geométrica. No mide tiempo de GPU, visibilidad ni triángulos de pilotos y accesorios. La [tabla de curvas](Curvas.csv) incluye la entrada, la salida, el radio mínimo y el sentido de cada giro.

## Prueba del simulador de carrera sin el editor

Las [pruebas registradas](../Tests/Sim/Resultados.txt) completaron 918 carreras con ocho vehículos. El [simulador](../Tests/Sim/SimTests.cpp) integra la física a 120 Hz. En cada pista se comparó la semilla 202701 con entradas a 30 y 144 Hz y se probaron otras 100 semillas a 60 Hz. La tabla recoge la carrera de referencia del piloto 0 con la parrilla GridFor(202701). La media divide el tiempo de esa carrera por sus vueltas. El rendimiento gráfico en UE 5.6.1 queda pendiente de medición.

| Circuito | Vueltas | Tiempo de carrera | Media por vuelta | Posición |
| --- | ---: | ---: | ---: | ---: |
| Castillo | 3 | 180,641 s | 60,214 s | 8 |
| Chavoltepec | 3 | 87,109 s | 29,036 s | 5 |
| Cañón | 3 | 223,327 s | 74,442 s | 6 |
| Rocky Pass | 2 | 271,913 s | 135,957 s | 5 |
| Órbita | 3 | 79,889 s | 26,630 s | 4 |
| Polvito | 3 | 109,783 s | 36,594 s | 1 |
| Meteoro | 3 | 140,986 s | 46,995 s | 7 |
| Banshee Boardwalk | 3 | 156,899 s | 52,300 s | 2 |
| Turnpike | 3 | 167,944 s | 55,981 s | 8 |

## Comprobación geométrica

| Circuito | Escala base | Muestras | Paso 3D en m | Triángulos de entorno | Intersecciones |
| --- | ---: | ---: | ---: | ---: | ---: |
| Castillo | 0.78 | 1201 | 1.992–2.000 | 54605 | 0 |
| Chavoltepec | 0.58 | 584 | 1.997–1.998 | 46320 | 0 |
| Cañón | 0.78 | 1609 | 1.997–1.999 | 13486 | 0 |
| Rocky Pass | 0.67 | 2977 | 2.000–2.000 | 84631 | 0 |
| Órbita | 0.98 | 523 | 1.993–2.000 | 2468 | 0 |
| Polvito | 1.28 | 757 | 1.997–2.001 | 30511 | 0 |
| Meteoro | 158 | 932 | 1.998–1.999 | 111598 | 0 |
| Banshee Boardwalk | 0.182 | 1165 | 1.997–2.000 | 2464 | 0 |
| Turnpike | 0.116 | 1061 | 1.999–1.999 | 3502 | 0 |

Se verificó la malla empaquetada frente a prismas sucesivos que cubren la banda desde 0,11 hasta 3 m sobre la línea central. La calzada visible se sitúa a 0,12 m. La prueba estática no incluye el arco de salida, la cámara, los efectos, los pilotos ni los objetos creados durante la partida.

## Cómo leer los resultados

Los intervalos indican metros desde la salida, en sentido de carrera. Se listan hasta cuatro tramos largos por categoría. En las plantas, el rosa señala radios menores de 29 m. Los números del 2 al 8 marcan comienzos de sector. El primero empieza en la línea de salida.

- **Rectas y curvas.** La curvatura horizontal se calcula sobre una ventana de unos 16 m. Se considera recta una sección de radio superior a 160 m. Una curva debe durar al menos 13 m y acumular 22° de giro. Se agrupan interrupciones cortas. La dificultad sube a media con radio inferior a 48 m o giro de 75°, y a difícil con menos de 24 m o al menos 140°.
- **Derrape y adelantamiento.** Se buscan curvas de 16 a 58 m de radio con 8,4 m de ancho y 24 m de desarrollo para derrapar. Si ninguna curva cumple estos criterios, se indican tramos para practicar en solitario de al menos 26 m con radio de 24 a 58 m. Para adelantar se buscan 38 m de recorrido con más de 7,25 m de ancho y radio superior a 85 m.
- **Repetición y riesgo.** La monotonía identifica arcos de más de 95 m casi rectos. Los puntos para probar la IA incluyen pendientes superiores al 25,5 %, curvas de menos de 24 m de radio o curvas estrechas de menos de 40 m de radio. Estos intervalos orientan las pruebas manuales.
- **Recogidas.** Las marcas de barriles e impulsores se leen de los archivos de objetos de cada pista. La posición longitudinal se expresa en metros desde la salida. La posición lateral de algunos impulsores puede variar entre vueltas.


## Castillo

El recorrido usa las mallas Pista y Suelo Torre. Sustituye dos saltos de puente por enlaces continuos, sube por la espiral, baja por una escalinata suavizada y regresa por el vestíbulo. Se desplazó la salida a una rama recta junto a la meta antigua. En la espiral hay dos alturas distintas en la misma proyección. Conviene probar la cámara y el reinicio tras un golpe allí.

![Vista en planta de Castillo](Castle.png)

- **Curvas.** Suaves 1 · Medias 4 · Difíciles 8. Desnivel entre extremos de 76.9 m.
- **Derrape.** 78–188 m, 406–492 m, 1414–1594 m, 1636–1738 m.
- **Adelantamiento.** 576–760 m, 852–980 m, 1236–1408 m, 2226–2378 m.
- **Posible monotonía.** 584–754 m, 856–966 m, 1240–1402 m, 2244–2372 m.
- **Prioridad de pruebas de IA.** 314–336 m, 520–542 m, 1274–1328 m, 2052–2096 m.
- **Barriles.** 11 filas de tres, situadas en los metros 84, 354, 560, 738, 960, 1190, 1386, 1634, 1856, 2058, 2280.
- **Impulsores.** 3 por vuelta, en los metros 216, 1256, 2134. Hay 48 monedas.
- **Mayor concentración de geometría.** Sector 8 con 22237 triángulos del escenario.

## Chavoltepec

El atajo se abre a la derecha en la curva de salida del túnel. Sigue las seis monedas de los metros 970 a 1000 y recoge el turbo fijo en el 1012. La calzada recupera su anchura habitual hacia el metro 1081. La siguiente fila de barriles queda a unos 51 m del turbo.

![Trayectoria por el interior y por el eje](Circuitos-Atajo.png)

La [comparación geométrica](../Tools/Tracks/compare.py) mide **164,95 m por el interior frente a 171,85 m por el eje** entre los mismos puntos. La diferencia de 6,90 m depende de la trazada. El tiempo ganado también depende del tráfico, el agarre y el uso del turbo. Ambas líneas comparten una calzada continua y permiten cambiar de carril.

La nueva banda enlaza P3 con P7. Cruza unos 20 m de la entrada de P6, nivelados entre 1,6 y 2,7 m sobre el pavimento antiguo, para evitar el desnivel del puente cortado. La parte exterior del puente queda fuera del recorrido. Conviene comprobar la salida del túnel con ocho pilotos y revisar el techo desde la cámara de carrera.

![Vista en planta de Chavoltepec](Chavoltepec.png)

- **Curvas.** Suaves 2 · Medias 2 · Difíciles 5. Desnivel entre extremos de 32.4 m.
- **Derrape.** 42–120 m, 202–320 m, 366–454 m, 492–573 m.
- **Adelantamiento.** 741–855 m, 1005–1099 m.
- **Posible monotonía.** 747–845 m.
- **Prioridad de pruebas de IA.** 384–400 m, 508–520 m, 783–827 m.
- **Barriles.** 5 filas de tres, situadas en los metros 138, 342, 584, 812, 1063.
- **Impulsores.** 2 por vuelta, en los metros 764, 1012. Hay 30 monedas.
- **Mayor concentración de geometría.** Sector 6 con 6611 triángulos del escenario.

## Cañón

ROAD_3 es una bajada abierta. Se utilizó el tramo alto de la carretera para la primera mitad y se trazó un viaducto nuevo de regreso sobre el precipicio. Conviene revisar los dos enlaces y la orientación al reincorporarse.

![Vista en planta de Cañón](Canyon.png)

- **Curvas.** Suaves 9 · Medias 11 · Difíciles 2. Desnivel entre extremos de 160.0 m.
- **Derrape.** 538–598 m, 1042–1080 m, 1523–1567 m, 3053–3149 m.
- **Adelantamiento.** 1649–1863 m, 1879–2013 m, 2023–2603 m, 2815–2943 m.
- **Posible monotonía.** 2067–2193 m, 2409–2593 m.
- **Prioridad de pruebas de IA.** 732–748 m, 768–802 m.
- **Barriles.** 14 filas de tres, situadas en los metros 78, 316, 576, 820, 1022, 1260, 1497, 1717, 1947, 2165, 2427, 2643, 2867, 3095.
- **Impulsores.** 4 por vuelta, en los metros 378, 1427, 2099, 2983. Hay 63 monedas.
- **Mayor concentración de geometría.** Sector 4 con 7284 triángulos del escenario.

## Rocky Pass

Rocky Pass se corre a dos vueltas. El trazado sigue el eje de los dos carriles y omite la vía de escape. Conviene probar los adelantamientos en las horquillas de montaña y comprobar la visibilidad con lluvia.

![Vista en planta de Rocky Pass](Rocky.png)

- **Curvas.** Suaves 13 · Medias 23 · Difíciles 7. Desnivel entre extremos de 153.2 m.
- **Derrape.** 1490–1566 m, 1860–1944 m, 4660–4746 m, 4946–5020 m.
- **Adelantamiento.** 2488–2728 m, 2742–2964 m, 3740–3988 m, 5153–5419 m.
- **Posible monotonía.** 2224–2404 m, 2504–2680 m, 3744–3982 m, 5221–5417 m.
- **Prioridad de pruebas de IA.** 1272–1284 m, 4824–4866 m, 4968–5010 m, 5653–5669 m.
- **Barriles.** 41 filas de tres, situadas en los metros 66, 236, 360, 506, 630, 816, 948, 1082, 1220, 1378, 1536, 1686, 1804, 1972, 2102, 2246, 2380, 2546, 2684, 2824, 2990, 3118, 3276, 3402, 3560, 3694, 3846, 3988, 4136, 4260, 4412, 4554, 4738, 4874, 5028, 5171, 5299, 5447, 5585, 5713, 5879.
- **Impulsores.** 8 por vuelta, en los metros 564, 1174, 1758, 2768, 3764, 4340, 5243, 5823. Hay 120 monedas.
- **Mayor concentración de geometría.** Sector 2 con 11123 triángulos del escenario.

## Órbita

Se leyó el GLB interno del ZIP. El trazado sigue las texturas de roca y salida y algunas superficies sin textura. Se eligió la rama ancha del paso dividido y se suavizaron los cambios de altura de las rampas. Conviene revisar el paso de las compuertas y la última bajada.

![Vista en planta de Órbita](Galaxy.png)

- **Curvas.** Suaves 0 · Medias 4 · Difíciles 4. Desnivel entre extremos de 25.8 m.
- **Derrape.** 204–260 m, 516–556 m, 592–632 m, 656–722 m.
- **Adelantamiento.** 272–462 m, 730–800 m, 808–886 m, 916–1046 m.
- **Posible monotonía.** 920–1046 m.
- **Prioridad de pruebas de IA.** 162–178 m, 216–234 m, 600–620 m, 968–988 m.
- **Barriles.** 5 filas de tres, situadas en los metros 114, 320, 498, 756, 934.
- **Impulsores.** 1 por vuelta, en el metro 406. Hay 21 monedas.
- **Mayor concentración de geometría.** Sector 7 con 474 triángulos del escenario.

## Polvito

La vuelta enlaza la horquilla norte con el muelle exterior. El tramo final baja por el túnel bajo el agua y vuelve a la recta de meta. Conviene probar el cambio de iluminación al entrar y al salir del túnel, especialmente con dos cámaras.

![Vista en planta de Polvito](Misty.png)

- **Curvas.** Suaves 0 · Medias 7 · Difíciles 7. Desnivel entre extremos de 15.6 m.
- **Derrape.** 114–294 m, 454–512 m, 770–864 m, 1218–1318 m.
- **Adelantamiento.** 0–72 m, 668–766 m, 1062–1178 m, 1324–1418 m.
- **Posible monotonía.** 1066–1172 m.
- **Prioridad de pruebas de IA.** 480–496 m, 562–588 m, 640–654 m, 1094–1122 m.
- **Barriles.** 7 filas de tres, situadas en los metros 110, 300, 530, 738, 978, 1156, 1386.
- **Impulsores.** 2 por vuelta, en los metros 690, 1340. Hay 30 monedas.
- **Mayor concentración de geometría.** Sector 6 con 9469 triángulos del escenario.

## Meteoro

La pista parte del modelo map_tkgcz. La altura del entorno y del recorrido usa un factor adicional de 0,145 para moderar las pendientes a 150 cc. La iluminación usa niebla, el cielo espacial y los faros de los vehículos. Se prescindió de farolas y se añadieron rocas en movimiento fuera de la calzada. Conviene comprobar los cambios de rasante y las curvas con ocho pilotos.

![Vista en planta de Meteoro](Meteoro.png)

- **Curvas.** Suaves 0 · Medias 5 · Difíciles 4. Desnivel entre extremos de 29.0 m.
- **Derrape.** 88–150 m, 938–968 m, 1040–1078 m, 1615–1649 m.
- **Adelantamiento.** 0–84 m, 386–740 m, 1347–1603 m, 1767–1863 m.
- **Posible monotonía.** 452–736 m, 1359–1597 m.
- **Prioridad de pruebas de IA.** 1241–1291 m.
- **Barriles.** 8 filas de tres, situadas en los metros 134, 344, 586, 830, 1038, 1309, 1509, 1741.
- **Impulsores.** 3 por vuelta, en los metros 490, 882, 1393. Hay 36 monedas.
- **Mayor concentración de geometría.** Sector 8 con 18367 triángulos del escenario.

## Banshee Boardwalk

La ruta atraviesa el cobertizo por el lado libre del hueco en forma de estrella. Los tablones se complementan con una banda jugable continua de 11 m. Entre los apoyos de madera y las curvas próximas al agua interesa comprobar el contraste de las señales con la niebla densa y las luces verdosas.

![Vista en planta de Banshee Boardwalk](Banshee.png)

- **Curvas.** Suaves 1 · Medias 11 · Difíciles 5. Desnivel entre extremos de 6.5 m.
- **Derrape.** 182–222 m, 470–522 m, 1262–1306 m, 1588–1628 m.
- **Adelantamiento.** 528–788 m, 1020–1194 m, 1746–1908 m, 2080–2330 m.
- **Posible monotonía.** 534–784 m, 1024–1190 m, 1750–1902 m, 2084–2330 m.
- **Prioridad de pruebas de IA.** 484–508 m, 1110–1126 m, 1718–1734 m, 2052–2064 m.
- **Barriles.** 10 filas de tres, situadas en los metros 136, 350, 566, 838, 1050, 1242, 1506, 1768, 2010, 2208.
- **Impulsores.** 3 por vuelta, en los metros 398, 1332, 2118. Hay 48 monedas.
- **Mayor concentración de geometría.** Sector 6 con 517 triángulos del escenario.

## Turnpike

La banda jugable mide 16 m y reparte el espacio entre cuatro carriles. El cruce conserva dos alturas, separadas unos 11,6 m. Bajo el puente se interrumpe la lluvia entre el 49,58 % y el 50,71 % de vuelta. Los vehículos de tráfico y los conos se colocan en la simulación. La planta solo representa la geometría fija, los barriles y los impulsores.

![Vista en planta de Turnpike](Turnpike.png)

- **Curvas.** Suaves 0 · Medias 4 · Difíciles 1. Desnivel entre extremos de 11.6 m.
- **Derrape en solitario.** Sin tramos que cumplan el criterio.
- **Adelantamiento.** 6–2115 m.
- **Posible monotonía.** 8–254 m, 866–1365 m, 1741–1931 m.
- **Prioridad de pruebas de IA.** Sin tramos que cumplan el criterio.
- **Barriles.** 9 filas de tres, situadas en los metros 114, 348, 584, 820, 1060, 1291, 1527, 1773, 1999.
- **Impulsores.** 3 por vuelta, en los metros 442, 1235, 1821. Hay 42 monedas.
- **Mayor concentración de geometría.** Sector 3 con 570 triángulos del escenario.
