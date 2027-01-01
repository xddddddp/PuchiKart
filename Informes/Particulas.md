# PK13 · Agua, miniturbo y Bala

En pista mojada, cada eje trasero deja una estela durante 0,20 s. Sigue el recorrido real de los neumáticos al derrapar. La intensidad aumenta entre 18 y 112 km/h y se corta al saltar, entrar bajo techo, perder apoyo o reaparecer. Los reflejos del asfalto se ven a través de la pulverización. Las motos dejan un solo rastro.

Al cargar el derrape las chispas nacen rojas y crecen. Solo pasan a morado al llegar al nivel 3. Al soltar el botón, el escape y la luz del miniturbo mantienen el color de la carga. Los turbos de salida y de objeto conservan su azul.

La carrocería de Bala, sus luces y la posición del piloto en el asiento usan el 90 % de la escala visual anterior. El piloto recupera su tamaño de pie al bajarse. Las dimensiones del simulador, la masa, la suspensión y los puntos de recogida conservan sus valores. Por eso el límite físico puede sobresalir del modelo unos 7 cm en cada extremo y 6 cm a los lados.

## Preparación y procedencia

Las tablas de [ParticleData.h](../Source/PuchiKart/VFX/ParticleData.h) ya están incluidas. Los archivos GLB originales solo se necesitan para regenerarlas con `python Tools/Models/particles.py` desde la carpeta del proyecto. La opción `--check` comprueba que coincidan. El directorio de originales se puede indicar mediante `PK_MODEL_SOURCE`.

- [FireBall](https://sketchfab.com/3d-models/fireball-1db91a370a33485dac4a764ea8eb91b9) de [tamminen](https://sketchfab.com/tamminen), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Se adaptaron las proporciones y el giro de veinte formas a los chorros de las ruedas. El color se controla con la carga del derrape.
- [Looping Particle Trail FBX 0.9MB!](https://sketchfab.com/3d-models/looping-particle-trail-fbx-09mb-5b0496d88a7c4ed49219869673322100) de [IZ.MdVerz](https://sketchfab.com/IZ.MdVerz), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Se extrajeron veintidós canales de posición y escala en veinticuatro fotogramas y se adaptaron al agua que levantan las ruedas.

El simulador comparte el estado de carga que ya transmite la carrera. La representación se calcula en cada equipo con mallas reutilizables sin colisión y los materiales de juego existentes. Se puede compilar [ParticleTests.cpp](../Tests/Visual/ParticleTests.cpp) con C++17 para repetir las [pruebas de movimiento](../Tests/Visual/ParticulasPK13.txt). Falta comprobar color, transparencia y rendimiento en Unreal Engine 5.6.1.
