# Reconstrucción opcional de circuitos

El juego ya contiene las rutas, mallas convertidas y sondas. Para abrirlo únicamente se necesita el flujo normal del proyecto. Las herramientas de esta carpeta sirven para repetir el análisis o actualizar los datos cuando cambia el material de origen.

## London

El archivo aportado `london-city.zip` contiene la malla urbana de *Traffic Slam 2*. Su [atribución](../../Informes/Recursos.md) se conserva con los demás modelos. El recorrido de 2482,59 m es propio de Puchi Kart. Sigue el bulevar hasta la curva de la plaza, cruza el río por un viaducto de acero nuevo, baja a las manzanas del sur y vuelve al puente original. Se mantiene la lluvia excepto bajo las tres vigas superiores del puente.

El proceso conserva las fachadas y retira las capas de iluminación superpuestas de la malla, las referencias de colisión del original y los elementos que invaden la vía. El generador sitúa luces tenues sobre las ventanas usando las coordenadas de la textura de ladrillo y cristal. Las farolas se apoyan sobre el pavimento original. El viaducto occidental tiene tablero, pilas y protección en ambos bordes.

La tabla de colisiones mide ambos lados cada medio metro a cuatro alturas. Cada intervalo de cuatro metros conserva el espacio libre mínimo de sus extremos. Los dos bits bajos de `Edge.rails` representan las defensas y los dos siguientes excluyen farolas demasiado próximas a las fachadas. La [prueba de geometría](../../Tests/Visual/London.txt) recorre también los arcenes transitables cada 25 cm y comprueba la distancia a las fachadas. La prueba de C++ fuerza impactos contra los edificios y las dos estructuras del río.

Para repetir la conversión, coloca el ZIP original sin extraer en `../Modelos(Mapas)`. Desde la raíz del proyecto, con las dependencias de los demás circuitos y un compilador C++17, ejecuta el siguiente bloque en PowerShell.

```powershell
python -B Tools/Tracks/generate.py London
python -B Tools/Tracks/surfaces.py
python -B Tools/Models/convert.py London
zig c++ -std=c++17 -O2 Tools/Tracks/StreetLights.cpp Source/PuchiKart/Sim/Race.cpp -o StreetLights.exe
.\StreetLights.exe --write
python -B Tools/Tracks/probes.py London
python -B Tools/Models/icons.py --verify
python -B Tools/Tracks/london.py
zig c++ -std=c++17 -O2 Tools/Tracks/check_surfaces.cpp Source/PuchiKart/Sim/Race.cpp -o Terrain.exe
.\Terrain.exe
python -B Tools/manifest.py
python -B Tools/verify.py
```

## Chorros

El trazado, la sonda HDR, las seis muestras del vídeo, los carteles y el escenario ya están empaquetados. Para regenerar únicamente esta pista con NumPy, SciPy, OpenCV y Pillow, ejecuta `python -B Tools/Tracks/chorros.py`. El generador reutiliza las muestras desde Chorros.pkm. Con `--video RUTA_AL_MP4` vuelve a extraer las texturas del original. Los puntos de control toman como referencia el croquis del usuario. El trayecto de retorno por la carretera inferior y las cotas son adaptaciones para el juego.

Desde PK12, `python -B Tools/Tracks/chorros.py --scenery-only` recompone el entorno y la sonda sin escribir en los tres CSV de carrera. Para importar de nuevo los cinco grupos de árboles usa también `--trees ../arboles`. El paquete incluye copias ya adaptadas en las posiciones 10 a 14 de la tabla de texturas. La posición 11 también se usa en la cresta lejana del Cañón. Conserva este orden al actualizar el material. El follaje tiene recorte alfa y carece de colisión de cámara. La bruma se limita a dos bandas detrás del guardarraíl izquierdo y sigue la altura de la ladera.

Tras editar el recorrido o los bordes, ejecuta `python Tools/Tracks/surfaces.py`, vuelve a compilar StreetLights con el simulador y ejecuta `StreetLights.exe --write`. Actualiza la ficha de la malla en `Tools/Models/inventory.json` si cambian sus cifras, ejecuta `python Tools/manifest.py` y comprueba `python Tools/verify.py`. Consulta [las pruebas de PK11](../../Informes/PK11.md).

## Kalimari

La pista de 1387,74 m cruza el óvalo ferroviario en los metros 377,22 y 631,63. Las señales están 16 m antes de cada cruce. La arena admite circulación con menor adherencia y mayor resistencia. Su anchura se reduce junto a las rocas y a las vallas.

La reconstrucción requiere `3ds_-_mario_kart_7_-_n64_kalimari_desert.glb` y `3ds-mario-kart-7-n64-kalimari-desert.zip` en `../Modelos(Mapas)`. El ZIP aporta los canales alfa de las vallas. La locomotora procede de `../Modelotraficoyconos(parapista)/industrial_train_dr14.glb`. Ejecuta desde la raíz de PuchiKart.

```powershell
python -B Tools/Tracks/generate.py Kalimari
python -B Tools/Tracks/surfaces.py
python -B Tools/Models/convert.py Kalimari Train
python -B Tools/Tracks/probes.py Kalimari
python -B Tools/Models/icons.py --verify
python -B Tools/Tracks/kalimari.py
```

Si cambian las vías, ajusta el radio, la longitud de la recta y los cruces en `Tools/Models/railway.py` y `Source/PuchiKart/Sim/KalimariRail.h`. La prueba recorre la vía cada 25 cm, valida las intersecciones y comprueba el espacio libre bajo los túneles y sobre la calzada. Tras regenerar el alumbrado con StreetLights, ejecuta `python Tools/manifest.py` y `python Tools/verify.py`.

## Orden de generación de las nueve pistas anteriores

Desde la raíz de PuchiKart, con Python 3.13, NumPy, OpenCV y Pillow, y la carpeta original `Modelos(Mapas)` junto a PuchiKart, ejecutar en este orden.

```powershell
python -B Tools/Tracks/generate.py
python -B Tools/Models/convert.py Castle Chavoltepec Canyon Rocky Misty Galaxy Meteoro Banshee Turnpike Night Space Stars Farola
python -B Tools/Tracks/probes.py
python -B Tools/Tracks/report.py
python -B Tools/Tracks/compare.py
python -B Tools/manifest.py
```

La conversión usa también los archivos originales de cielos y farola. Se respeta la jerarquía de nodos y se transforman los ejes de glTF a X, Z, Y. Los factores de escala están en `Content/Puchi/Tracks/scales.json`. Las vistas en planta emplean Segoe UI de Windows.

En el código, la clave interna de Polvito sigue siendo Misty. Meteoro parte de map_tkgcz.glb y aplica un factor vertical adicional de 0,145 para moderar las pendientes.

Banshee Boardwalk usa la clave `Banshee`. La curva pasa por el lado libre del cobertizo. En Turnpike los dos ramales del cruce se mantienen separados en altura. El tramo inferior suspende la lluvia bajo el puente. El tráfico, sus carriles y los conos se resuelven en la simulación de carrera.

Los puntos de control de `layout.py` corresponden a las versiones originales del circuito. Los nombres de los materiales, las primitivas, las transformaciones y las coordenadas de textura pueden cambiar en una nueva exportación. Hay que verificarlos antes de recalcular. Los archivos PNG en esta carpeta son proyecciones auxiliares de diagnóstico de las mallas. Las nueve plantas definitivas se guardan en `Informes`.

## Atajo de Chavoltepec

Para reconstruir solo este trazado, usa `python -B Tools/Tracks/generate.py Chavoltepec`, seguido de `python -B Tools/Models/convert.py Chavoltepec` y `python -B Tools/Tracks/probes.py Chavoltepec`. Con las nueve mallas ya empaquetadas, ejecuta `report.py` y `compare.py` como en el bloque anterior. Si cambias la geometría, actualiza también el inventario del modelo en `Tools/Models/inventory.json`.

En `shortcut.py`, el desplazamiento a la derecha crece de 0 a 5,8 m entre las estaciones 944 y 1004 de la ruta original, se mantiene hasta la 1023 y vuelve a cero en la 1085. Se suma también al semiancho, con transiciones cosenoidales. Tras remuestrear, la vuelta mide 1166,92 m. La rasante se conserva durante el ensanche para conectar P3, la entrada de P6 y P7 sin cruzar el puente cortado. La zona exterior del puente sigue siendo decorativa.

Las seis monedas y el acelerador fijo siguen el 68 % del semiancho a la derecha. Las filas y premios anteriores se trasladan al nuevo eje por correspondencia de distancias. Al cambiar estas cifras, revisa también la señalización de la calzada y la exención de cambio de carril para impulsores con fracción lateral mayor que 0,58 en la simulación.

`compare.py` lee la pista exportada, comprueba que el corredor esté despejado, prueba la proyección sobre el pavimento P6 y compara la longitud tridimensional del eje con la de una trazada interior de muestra. La imagen reproducible se guarda en `Informes/Circuitos-Atajo.png`.

## Archivos del juego

Cada archivo de ruta contiene una vuelta cerrada sin punto final duplicado. La primera muestra es la salida. La simulación calcula la distancia real en tres dimensiones al cargar cada segmento y registra dos vueltas en Rocky Pass y tres en el resto.

- `Nombre.csv` contiene X, Y, Z y semiancho en metros. La superficie de rodadura visible se crea 12 cm por encima.
- `Nombre_items.csv` contiene tipo, distancia normalizada y desplazamiento como fracción del semiancho. El signo positivo corresponde a la derecha. La colocación de objetos se genera a partir de la curvatura y el perfil. La asignación de recompensas es parte de la simulación.
- `Nombre_ceiling.csv` contiene inicio y fin normalizados para ajustar la cámara cerca de techos y puntos estrechos.
- `skip.json` indexa los triángulos que invaden la zona de conducción antes de convertir el modelo. Los índices siguen las primitivas en orden de recorrido de la escena. Se conservan intactos los originales.

## Reflejos nocturnos

`probes.py` traza los rayos de un panorama de 512 × 256 por circuito y escribe Radiance RGBE en `MediaSource/Probes`. El origen queda en el centro del trazado, a 9 m de la salida y 1,4 m sobre la curva. La iluminación incluye el cielo seleccionado, el escenario PKM, una versión simplificada de la calzada y farolas próximas alternadas a cada 33 m, salvo en Banshee Boardwalk, con una separación de 66 m, y en Meteoro, que prescinde de farolas. La textura es estática y no recoge los demás vehículos. Una sola posición por pista aproxima el brillo ambiental y puede diferir entre el interior de un túnel y el exterior. La orientación y la intensidad finales se deben comprobar en Unreal.

## Qué se verifica

El informe contrasta los triángulos PKM con prismas de paso en los segmentos centrales y registra el coste geométrico por octavo de vuelta. La sección de simulación de C++ documenta una ejecución concreta del simulador de la V6 con semilla 202701. Al cambiar la ruta o las físicas, volver a ejecutar las pruebas de `Tests/Sim` y actualizar esas cifras. Las pruebas de Unreal para cámara, materiales y rendimiento siguen pendientes.
