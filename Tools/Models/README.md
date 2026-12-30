# Preparación de los modelos de Puchi Kart

Los datos listos para el juego se encuentran en `Content/Puchi/Models`. El juego lee directamente las mallas PKM, los pesos PKR, los clips PKD y los iconos. El proceso de conversión es opcional para quien abra el proyecto en Unreal.

## Comprobaciones sin el motor

El entorno de preparación utiliza Python 3.13, NumPy 2.2.3 y Pillow 11.0.0. Desde la raíz de `PuchiKart`, la primera orden comprueba los índices, las normales, las texturas, los límites de lectura, las 29 variantes de distancia y los iconos. Regenera `inventory.json` con los recuentos de geometría y tamaños por modelo. La segunda revisa la longitud de cada clip, los pesos y el apoyo en el suelo de los 273 fotogramas de cada malla. La tercera contrasta los asientos con `PKGame.cpp` y comprueba los 168 montajes en ambas resoluciones. Mide la distancia vertical del piloto al suelo y la proximidad de la cadera al asiento en la pose de conducción.

```powershell
python -B Tools/Models/icons.py --verify
python -B Tools/Models/dance.py --verify
python -B Tools/Models/reference.py --check-seats
```

Para generar otra lámina de geometría a partir de las mallas procesadas y las rutas de carrera, ejecuta la siguiente orden.

```powershell
python -B Tools/Models/reference.py --width 512
python -B Tools/Models/roster.py
```

La lámina `Referencia-modelos.jpg` combina ocho montajes de piloto y vehículo con el taller y con una muestra del circuito correspondiente. El renderizador de software aplica una iluminación sencilla y una cámara de referencia. La pista adicional de conducción, el HUD, los efectos, la iluminación nocturna y las colisiones se comprueban en el motor. [Referencia de iconos](Referencia-iconos.png) muestra los 41 iconos de 192 × 192, los dos lados de la pancarta y la explosión. [Referencia de poses](Referencia-poses.jpg) muestra los 21 pilotos en tres momentos, con el brazo levantado al acertar, bailando y reaccionando al atropello.

## Reconversión desde originales

Solo para el equipo que conserve las carpetas originales junto a `PuchiKart`. La conversión lee GLB y las entradas GLB de los ZIP suministrados. Las transparencias originales de los árboles de Canyon proceden de los dos PNG de vegetación del ZIP de esa pista. Se utilizan las escalas de `Content/Puchi/Tracks/scales.json` y los índices de triángulos a excluir de `skip.json`. Las órdenes siguientes reemplazan los modelos derivados y los iconos. Para repetir solo ciertos modelos, admite sus identificadores separados por espacios tras el nombre del script.

```powershell
python -B Tools/Models/convert.py
python -B Tools/Models/gesture.py
python -B Tools/Models/dance.py
python -B Tools/Models/icons.py
python -B Tools/Models/roster.py
python -B Tools/Models/resources.py
```

Para regenerar únicamente a Harry, Tori y emanem, define la variable de entorno `PK_MODEL_SOURCE` con la carpeta que contiene `Harry.glb`, `tori.glb` y `red_mms_over_wario.glb`. Añade `Harry Tori Emanem` como argumentos a las cuatro primeras órdenes. Los tres pilotos adaptan las rotaciones de `Nermal.pkd` a sus proporciones. Después ejecuta `python -B Tools/Models/icons.py --verify` y `python -B Tools/manifest.py` desde la raíz del proyecto.

Los identificadores y nombres base de los ficheros están en `scene.py`. La extensión implícita es `.glb`. Los proyectos externos con otros esqueletos o distinta numeración de articulaciones necesitan configurar `pose.py` y volver a revisar el montaje. La última orden extrae los [créditos](../../Informes/Recursos.md) de los GLB locales.

## Decisiones de integración

- Las posiciones están en metros, con X hacia delante, Y a la derecha y Z hacia arriba. Los mapas utilizan las coordenadas mundiales glTF X, Z, Y en ese orden. La conversión de metros a centímetros corresponde al lector del juego.
- El asiento es el origen del piloto. Se aplicó una postura de conducción a los esqueletos originales y se fijó el resultado en una malla estática. Chavo, Don Ramón, Mauricio, Fasu, Puchi, Jenny, Nermal, Harry, Tori, emanem y Tung Tung Tung Sahur usan articulaciones virtuales porque sus archivos carecían de esqueleto. Los pilotos tienen una pose común a los vehículos. El contacto exacto de manos y pies y las posibles intersecciones necesitan revisión en el juego.
- La moto clásica se redujo un 15 % y Vórtice mantiene las luces turquesa del original. En Speed Star la cadera bajó 9,5 cm y se desplazó 5,5 cm hacia atrás en el espacio local de la carrocería. El ajuste del asiento es independiente del volumen de colisión.
- La vagoneta Bala mide 2,06 × 1,65 m antes del ajuste de escala de carrera. El asiento se sitúa en X = −0,08 m y Z = 0,54 m. El albedo usa el vecino más próximo para conservar los píxeles del original al pasar de 64 × 32 a 512 × 256. En el modelo de Sahur se separó la palma de la cadera y se acortó el bate en la mano para que acompañe a la muñeca.
- El tráfico de Turnpike conserva los dos modelos originales. El sedán mide 4,10 m de longitud y el camión 6,80 m. La variante corta azul del camión mide 5,20 m. Las lentes de los faros y pilotos posteriores se exportan en una sección emisiva independiente.
- El barril conserva la textura de madera y lleva cuatro signos de interrogación en relieve. El icono y el modelo de pista se generan a partir del mismo archivo.
- Se separaron el vehículo Junior y el piloto Nono del ejemplo combinado. WildWing conservó una sola de las tres carrocerías superpuestas y recibió cuatro ruedas generadas para sus huecos vacíos.
- Cada vehículo y piloto cuenta con una variante `_Low.pkm` mediante agrupación espacial de vértices y reducción de texturas. Los atlas reúnen materiales compatibles. Las texturas de albedo, los tintes y los recortes de opacidad se conservan en el formato final. Los mapas de normales y las animaciones de origen quedan fuera del PKM.
- Las mallas grandes de los mapas se separaron en secciones espaciales. Se retiraron la geometría auxiliar de colisión, las metas y monedas ya reemplazadas por el juego y los vehículos estáticos de salida de Canyon. El informe mide las mallas estáticas exportadas. El coste de la carrera depende además de los objetos activos, los materiales, la cámara y el hardware.

## Formato PKM1

Todos los campos están en little endian. Tras la firma `PKM1` se guarda el número de texturas en uint32. Cada textura contiene su longitud en uint32 y sus bytes PNG. A continuación se guarda el número de secciones en uint32.

Por cada sección se escriben el índice de textura en int32 (−1 para color de vértice), las banderas en uint32 (bit 0 de recorte y bit 1 de emisión), y los recuentos de vértices e índices, ambos en uint32. Cada vértice ocupa 36 bytes y contiene posición XYZ, normal XYZ, UV en ocho float32 y cuatro bytes de color RGBA con RGB en sRGB. Los índices en uint32 forman triángulos.

## Gestos en carrera y animación de meta

Los datos `PKR1` contienen los pivotes de hombro y cuello y dos pesos por vértice para la malla sentada. La animación de pie utiliza `PKD1`, con el mismo orden de vértices, triángulos y texturas que el PKM correspondiente. Cada piloto tiene su archivo de alta resolución y su variante de distancia.

El clip adapta la animación de `dance.glb` de 10,6 segundos a las proporciones y al esqueleto de cada piloto. Se interpolan las rotaciones de la fuente, se ajustan las cadenas de brazos y piernas y se calcula el apoyo real de la malla en cada fotograma. Las manos, los dedos y los accesorios se agrupan en 15 articulaciones. El pelo y la ropa acompañan la pose. Las figuras con sombreros muy grandes y extremidades cortas necesitan revisión visual en los giros más extremos.

En `PKD1` la cabecera contiene la firma de cuatro bytes y cuatro uint32 con el número de vértices, articulaciones, fotogramas y muestras por segundo. Cada vértice ocupa 32 bytes, con posición de pie y normal en seis float32, cuatro índices uint8 y cuatro pesos uint8 cuya suma es 255. Las matrices por fotograma y articulación son de 3 × 4 float32 por filas y ya incluyen la pose de referencia inversa. Las posiciones están en metros. Las normales excluyen la traslación.

El fotograma 0 conserva la pose de pie. Los fotogramas 1 a 254 forman el baile en bucle a 24 muestras por segundo. Los 18 finales contienen una reacción de atropello independiente. En el juego, el vehículo que golpea determina la dirección del vuelco y el desplazamiento del piloto.


## Subaru, Bart Simpson y Bullet Bike

Recursos suministrados por el usuario. `prepare_subaru.py original.glb salida.glb` corrige las matrices inversas de enlace del Subaru y descarta colores auxiliares de vértice para conservar los albedos originales. El original permanece intacto.

`import_supplied.py` se ejecuta con Blender y acepta `--bart modelo.fbx --bike archivo.zip --output carpeta`. Mantiene el esqueleto del Bartman y empaqueta `simpsons_palette_skin.png`. Lee el COLLADA ensamblado `menu.dae` de Bullet Bike, aplica las matrices de sus nodos y conserva sus texturas y colores de vértice. No requiere el importador COLLADA de Blender.

Después, con `PK_MODEL_SOURCE` apuntando a la carpeta de GLB derivados, se ejecutan `convert.py Subaru Bart BulletBike`, `gesture.py Subaru Bart`, `dance.py Subaru Bart` e `icons.py Subaru Bart BulletBike`. Los clips de movimiento se retargetean desde el PKD de Nermal ya incluido. Las dos resoluciones de cada piloto conservan gestos, baile y reacción al choque.
