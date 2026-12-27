# Puchi Kart · Copa de medianoche

Proyecto fuente para Windows x64 con Unreal Engine 5.5 o posterior de la serie 5. Se ha probado la simulación independiente de carrera en Windows. La primera compilación en Unreal, la prueba en pantalla y el empaquetado del ejecutable siguen pendientes. En el equipo de preparación no se instaló Unreal.

## Qué comprobar en la V2

Para repetir la prueba de Chavoltepec extrae el paquete en una carpeta nueva y ejecuta **Probar_en_UE.cmd**. El piloto automático usa la semilla 29 y el mismo conjunto de piloto y vehículo de la vuelta de referencia. Las imágenes del vídeo se generaron fuera de Unreal. El movimiento de los pilotos se anima mediante inclinaciones y giros del modelo.

- Después de un ataque, el piloto y el vehículo parpadean durante 1,2 segundos. Se ve en los ocho participantes y sustituye al aviso de texto en carrera. La varita marca a los dos participantes con arcos violetas durante el intercambio. El minimapa usa puntos para los pilotos y rombos para los proyectiles.
- En cambio asistido, cuarta aguanta las desaceleraciones breves. En manual, tres pulsaciones en 0,34 s o cuatro en 0,84 s reducen la velocidad un 15 % y limitan la potencia durante un segundo. Mantener una leva pulsada no cuenta como pulsaciones sucesivas.
- Los pilotos y vehículos son un 16 % más pequeños. Prueba un roce lateral, un alcance y un derrape entre dos karts. Revisa la separación de las carrocerías y los accesorios con la cámara en movimiento. Las [pruebas de simulación](Tests/Sim/Resultados.txt) cubren las carrocerías.
- En Chavoltepec, toma la vía derecha entre los metros 944 y 1081. Pasa por las monedas y el acelerador. Consulta el [plano del atajo](Informes/Circuitos-Atajo.png).
- Revisa la lectura del asfalto, la línea ámbar, las chispas y los pilotos en las zonas más oscuras. En la mezcla del juego se redujeron la radio en 16 dB y el motor en 12 dB.

## Arranque en la PC con Unreal

1. Extrae la carpeta completa en una ruta local corta con permiso de escritura, por ejemplo `D:\Juegos\PuchiKart`. Conserva juntos `PuchiKart.uproject`, `Source`, `Content`, `MediaSource`, `Config` y `Tools`.
2. Comprueba que la instalación de Unreal incluya el compilador de proyectos C++. En Windows se utiliza Visual Studio con la carga de desarrollo de juegos con C++, MSVC y Windows SDK compatibles con la versión instalada. Cierra el editor antes de preparar los archivos.
3. Ejecuta **Preparar_y_jugar.cmd**. Detecta la instalación, compila el módulo de editor, importa los 32 sonidos y las sondas, genera los materiales y abre el taller en una ventana de 1280 × 720. La primera compilación de sombreadores puede tardar. Las siguientes ejecuciones reutilizan las importaciones sin cambios.
4. Elige con las flechas o la cruceta. Pulsa **Espacio** o **Start** para salir con los ajustes actuales. El cambio manual está seleccionado de inicio. Puedes escoger el cambio asistido en el taller y en la pausa.
5. Ejecuta **Empaquetar.cmd** para generar una versión Windows Development. Una vez que termine, prueba el ejecutable y comparte la carpeta de salida completa de `EntregaWin64`, incluidas sus dependencias. El archivo ZIP fuente requiere el motor para generar esa versión.

Si hay varias instalaciones se prioriza 5.5 y después la versión detectada más alta. Se puede pasar la carpeta de otra instalación como único argumento.

```powershell
.\Preparar_y_jugar.cmd "D:\Epic Games\UE_5.6"
.\Probar_en_UE.cmd "D:\Epic Games\UE_5.6"
.\Empaquetar.cmd "D:\Epic Games\UE_5.6"
```

La preparación utiliza Python integrado en el editor. No hace falta instalar Python, FFmpeg, Blender o Zig en la PC que ejecuta Unreal. El proyecto habilita ProceduralMeshComponent, PythonScriptPlugin y EditorScriptingUtilities. Si se cambia de versión de Unreal, conviene preparar una copia nueva del ZIP para evitar reutilizar recursos de una versión posterior.

El escenario se crea al pulsar Play en tiempo de ejecución, sobre el nivel de entrada del motor. Ver un nivel vacío al abrir el editor es normal. Los circuitos proceden de los datos de `Content/Puchi`. Los materiales y sonidos de `Content/PKGenerated` se crean durante la preparación. Para trabajar en el editor, prepara primero los recursos, sal del juego y abre el proyecto con la misma versión de UE.

## Controles

| Acción | Mando Xbox / PlayStation | Teclado |
|---|---|---|
| Recorrer el taller | Cruceta o stick izquierdo | Flechas o WASD |
| Aceptar y pasar a la fila siguiente | A / cruz | Intro |
| Salir a pista desde cualquier fila | Start / Options | Espacio |
| Acelerar | RT / R2 | W o flecha arriba |
| Frenar y, estando parado, retroceder | LT / L2 | S o flecha abajo |
| Girar | Stick izquierdo | A y D o flechas |
| Bajar y subir una marcha | LB y RB / L1 y R1 | Q y E |
| Derrapar mientras se gira | A / cruz | Espacio |
| Usar objeto | B / círculo | F |
| Lanzar hacia atrás cuando el objeto lo permita | Stick hacia abajo + B o mirar atrás + B | Mayús izq. + F |
| Mirar atrás | Y / triángulo | C |
| Recolocarse en la vía | X / cuadrado | R |
| Cambiar de radio | Cruceta en carrera, levas en taller | Re Pág y Av Pág |
| Pausa | Start / Options | P o Esc |
| Menú de desarrollo en carrera | View + Y / Share + triángulo | F3 |
| Abandonar el taller | B / círculo | Esc |

En el menú de desarrollo, arriba y abajo recorren las opciones y A o Intro las aplican. El menú congela la simulación mientras está abierto. Activa el piloto automático, protección, entrega sucesiva de los nueve objetos, recolocación, luces reducidas, captura de estado o reinicio con la misma semilla. El menú se excluye en compilaciones Shipping.

## Reglas y decisiones de diseño

- Un participante local y siete rivales controlados por IA. Los trece pilotos comparten cinco vehículos, cuatro karts y una moto. Cada piloto suma un punto a un atributo del vehículo. La moto tiene respuesta más rápida y se inclina hacia la curva.
- El Gran Premio recorre Chavoltepec, Castillo, Rocky Pass y Cañón, siempre tres vueltas por pista. Órbita está en carrera libre junto a las otras cuatro. En el taller, cambiar el circuito pasa a carrera libre.
- La clasificación se cierra al llegar el jugador. Se conservan los tiempos de quienes ya llegaron y el orden por distancia de quienes siguen en pista. Se reparten 15, 12, 10, 8, 6, 4, 2 y 1 puntos. En caso de empate cuentan las victorias y después la última posición.
- Las referencias de cambio son 45, 80, 120 y 160 km/h. La velocidad punta en cuarta depende del vehículo y las monedas. Los impulsos permiten superar temporalmente la referencia. Mantener el freno 0,32 s al detenerse activa la marcha atrás. La recomendación de marcha tiene en cuenta las curvas próximas. El sonido de aviso indica sobrepasar el régimen, exigir una marcha demasiado larga o intentar un cambio inválido.
- Para derrapar hay que girar y mantener el botón por encima de 36 km/h. Se carga hasta tres niveles. Al soltar se obtiene el miniturbo. El borde reduce el agarre y la carga. El control utiliza una guía de pista con inercia lateral y orientación visual separada. Permite contravolante y evita la caída del vehículo por huecos. La conducción queda limitada al ancho de la calzada.
- Las tres estaciones reúnen 4, 4 y 3 canciones. Una cuarta opción silencia la radio. El límite solicitado se interpretó como pico de muestra de −18 dBFS en cada WAV de música, antes de la compresión del motor. Los efectos de motor, ralentí, frenada, cambio, subida de revoluciones y derrape provienen de la grabación suministrada. El resto se seleccionó de la biblioteca de efectos. El inventario con cortes y niveles está en [Audio.json](Informes/Audio.json).

## Objetos de carrera

| Objeto | Efecto |
|---|---|
| Burrito | Impulso de 1,45 s |
| Cat Burger | Impulso de 6 s |
| Gorra de Ramón | Proyectil lanzable hacia delante o detrás con rebote lateral |
| Pizza Sub | Impulso y protección de 4 s |
| Gorro de Quico | Busca al competidor inmediatamente anterior |
| Piña | Explota al impactar. Soltada detrás espera hasta 1,3 s si nadie la toca |
| Varita | Un acierto intercambia las posiciones con el piloto inmediatamente anterior. Cada uno conserva su velocidad |
| Escoba | Cinco barridos a corta distancia |
| 3 pesos | Suma tres monedas, con un máximo de diez. Un golpe enemigo quita hasta tres |

El líder recibe únicamente moneda, gorra de Ramón, piña o escoba. Se ponderan la posición sostenida, la diferencia de progreso convertida a segundos aproximados, la vuelta, la última recompensa y los indicios de detención deliberada. El algoritmo reduce la ayuda en la última vuelta y limita los objetos potentes tras perder puestos repentinamente. El azar de los objetos se separa del que utiliza cada IA. [Probabilidades.csv](Informes/Probabilidades.csv) recoge 96 situaciones modelo, sin penalización por el objeto anterior, en porcentajes. Es una política inicial para evaluar con el medidor de equidad del autor.

## Primera prueba y diagnóstico

**Probar_en_UE.cmd** inicia una carrera con conducción automática. El menú de desarrollo permite recuperar el control. La primera prueba debe comprobar la carga de modelos y audio, los cambios de marcha, los obstáculos y la llegada tras tres vueltas. Después conviene completar el Gran Premio y probar Órbita en carrera libre.

- Ante un fallo de compilación, guardar la primera línea de error y el registro de compilación de `Saved/Logs`. Si falla la preparación, buscar `PK-Import-*.log` y el marcador `Saved/PKReady.txt`. Una preparación completa debería indicar 32 sonidos, 5 sondas y 8 materiales.
- El juego registra inicios, configuración, sorteos, llegada y estado periódico en `Saved/Logs`. El último estado queda en `Saved/PuchiLastState.txt`. Si se produce un cierre inesperado, revisar también `Saved/Crashes` si Unreal ha podido crearlo. En versiones empaquetadas, revisar también `%LOCALAPPDATA%\PuchiKart\Saved`.
- Medir en la PC mínima con el juego empaquetado a 720p. Usar `stat unit`, `stat fps` y `stat gpu` si está disponible. Comparar tres recorridos con el mismo vehículo y la misma semilla. Objetivo provisional de 33,3 ms por fotograma a 30 FPS y 16,7 ms a 60 FPS. No hay mediciones de GPU hechas en esta entrega.
- Revisar en especial la espiral del Castillo, los enlaces del viaducto de Cañón, las horquillas de Rocky Pass y las compuertas de Órbita. Comprobar el ajuste de manos, pies y cámara en la moto y en las combinaciones de distinta altura.

## Rendimiento, arte y limitaciones

Las luces dinámicas se limitan a cuatro puntos cercanos o dos con luces reducidas. Se emplean geometría por sectores, consultas de oclusión, distancias de dibujado, versiones de bajo detalle de pilotos y vehículos, sombras de contacto simplificadas y conos de luz transparentes. El perfil usa DirectX 11, sin Lumen, trazado de rayos ni niebla volumétrica.

Cada pista tiene una sonda HDR precalculada y un asfalto con brillo húmedo. La reflexión planar en tiempo real es opcional porque vuelve a renderizar la escena. Para evaluarla, activar `r.AllowGlobalClipPlane=True` bajo `[/Script/Engine.RendererSettings]` en `Config/DefaultEngine.ini` antes de preparar el proyecto. Iniciar con `-PKPlanar` en el ejecutable del juego. Se limita a la zona de meta a resolución reducida y se oculta con las luces reducidas. Comparar tiempos antes de dejarla activa.

Los pilotos se prepararon en pose de conducción fija y la inclinación se anima por código. El ajuste fino de articulaciones, los materiales, los reflejos, la mezcla final del audio y las colisiones de cámara necesitan una revisión en Unreal. El modelo de cada pista conserva el entorno y recibe una calzada continua generada a partir del análisis. El contacto de los vehículos con los límites, los objetos y los rivales se resuelve en la simulación. La malla de escenario tiene colisión de consulta para la cámara. Los impulsos de suelo se dibujan con flechas generadas. Los bucles de carretera y las zonas adaptadas se detallan en el informe.

## Archivos útiles

- [Análisis y planos de las cinco pistas](Informes/Circuitos.md) y [desglose de 40 sectores](Informes/Sectores.csv).
- [Montajes renderizados fuera de Unreal](Tools/Models/Referencia-modelos.jpg) y [preparación de modelos](Tools/Models/README.md).
- [Pruebas independientes del simulador](Tests/Sim/Resultados.txt) y [código de carrera](Source/PuchiKart/Sim/Race.cpp).
- [Procedimiento de regeneración de circuitos](Tools/Tracks/README.md). Solo se necesita el material original para volver a generar los datos.
- Para comprobar el contenido extraído sin usar Unreal, ejecutar `python Tools/verify.py` con Python 3.9 o superior. La prueba revisa las rutas, recursos, formas de onda e índices de las mallas.

La compilación y la primera prueba de Unreal son necesarias para confirmar compatibilidad con la instalación de destino. Los modelos y audios se han tomado de los materiales facilitados para este proyecto. Revisa los permisos de esos recursos antes de publicar el juego.

Documentación de Epic Games sobre [preparación con Python](https://dev.epicgames.com/documentation/en-us/unreal-engine/scripting-the-unreal-editor-using-python), [audio](https://dev.epicgames.com/documentation/unreal-engine/importing-audio-files?lang=en-US), [reflejos planares](https://dev.epicgames.com/documentation/en-us/unreal-engine/planar-reflections-in-unreal-engine) y [empaquetado](https://dev.epicgames.com/documentation/unreal-engine/packaging-your-project?lang=es-ES).
