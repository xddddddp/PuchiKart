# Preparación de los modelos de Puchi Kart

Los datos listos para el juego se encuentran en `Content/Puchi/Models`. El juego lee directamente los PKM y los iconos. El proceso de conversión es opcional para quien abra el proyecto en Unreal.

## Comprobaciones sin el motor

El entorno de preparación utiliza Python 3.13, NumPy 2.2.3 y Pillow 11.0.0. Desde la raíz de `PuchiKart`, la siguiente orden comprueba los índices, las normales, las texturas, los límites de lectura, las 18 variantes de distancia y los iconos. Regenera `inventory.json` con los recuentos de geometría y tamaños por modelo.

```powershell
python -B Tools/Models/icons.py --verify
```

Para generar otra lámina de geometría a partir de las mallas procesadas y las rutas de carrera, ejecuta la siguiente orden.

```powershell
python -B Tools/Models/reference.py --width 512
```

La lámina `Referencia-modelos.jpg` combina cinco montajes de piloto y vehículo con el taller y con una muestra del circuito correspondiente. El renderizador de software aplica una iluminación sencilla y una cámara de referencia. La pista adicional de conducción, el HUD, los efectos, la iluminación nocturna y las colisiones se comprueban en el motor. `Referencia-iconos.png` muestra los 28 iconos de 192 × 192 y los dos lados de la pancarta.

## Reconversión desde originales

Solo para el equipo que conserve las carpetas originales junto a `PuchiKart`. La conversión lee GLB y las entradas GLB de los ZIP suministrados. Las transparencias originales de los árboles de Canyon proceden de los dos PNG de vegetación del ZIP de esa pista. Se utilizan las escalas de `Content/Puchi/Tracks/scales.json` y los índices de triángulos a excluir de `skip.json`. Las órdenes siguientes reemplazan los modelos derivados y los iconos. Para repetir solo ciertos modelos, admite sus identificadores separados por espacios tras el nombre del script.

```powershell
python -B Tools/Models/convert.py
python -B Tools/Models/icons.py
```

Los identificadores y nombres base de los ficheros están en `scene.py`. La extensión implícita es `.glb`. Los proyectos externos con otros esqueletos o distinta numeración de articulaciones necesitan configurar `pose.py` y volver a revisar el montaje.

## Decisiones de integración

- Las posiciones están en metros, con X hacia delante, Y a la derecha y Z hacia arriba. Los mapas utilizan las coordenadas mundiales glTF X, Z, Y en ese orden. La conversión de metros a centímetros corresponde al lector del juego.
- El asiento es el origen del piloto. Se aplicó una postura de conducción a los esqueletos originales y se fijó el resultado en una malla estática. Chaves y DonRamon se ajustaron mediante deformación por zonas porque sus archivos carecían de articulaciones. Los pilotos tienen una pose común a los vehículos. El contacto exacto de manos y pies y las posibles intersecciones necesitan revisión en el juego.
- Se separaron el vehículo Junior y el piloto Nono del ejemplo combinado. WildWing conservó una sola de las tres carrocerías superpuestas y recibió cuatro ruedas generadas para sus huecos vacíos.
- Cada vehículo y piloto cuenta con una variante `_Low.pkm` mediante agrupación espacial de vértices y reducción de texturas. Los atlas reúnen materiales compatibles. Las texturas de albedo, los tintes y los recortes de opacidad se conservan en el formato final. Los mapas de normales y las animaciones de origen quedan fuera del PKM.
- Las mallas grandes de los mapas se separaron en secciones espaciales. Se retiraron la geometría auxiliar de colisión, las metas y monedas ya reemplazadas por el juego y los vehículos estáticos de salida de Canyon. El informe mide las mallas estáticas exportadas. El coste de la carrera depende además de los objetos activos, los materiales, la cámara y el hardware.

## Formato PKM1

Todos los campos están en little endian. Tras la firma `PKM1` se guarda el número de texturas en uint32. Cada textura contiene su longitud en uint32 y sus bytes PNG. A continuación se guarda el número de secciones en uint32.

Por cada sección se escriben el índice de textura en int32 (−1 para color de vértice), las banderas en uint32 (bit 0 de recorte y bit 1 de emisión), y los recuentos de vértices e índices, ambos en uint32. Cada vértice ocupa 36 bytes y contiene posición XYZ, normal XYZ, UV en ocho float32 y cuatro bytes de color RGBA con RGB en sRGB. Los índices en uint32 forman triángulos.
