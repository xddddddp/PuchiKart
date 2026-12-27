# Puchi Kart · Copa de medianoche

Proyecto fuente para Windows x64. La versión de destino es **Unreal Engine 5.6.1**. La simulación y las pruebas geométricas se han ejecutado sin el motor. Quedan pendientes la compilación del editor, la comprobación del mando y el rendimiento en la PC de destino.

## Qué cambió en la V4

La cámara de carrera mantiene 74 grados de campo visual y una distancia de 5,85 m al kart. Se acerca si un objeto tapa al piloto. La presentación, la mirada hacia atrás, la pantalla dividida y la meta tienen sus propios encuadres. El cronómetro queda reservado a los resultados. El disco de carga acompaña al recorrido de presentación. Los textos de circuito usan Serpentine Sans y la interfaz usa Carbon Mono Italic. Ambos se incluyen en atlas de letras.

Hay quince pilotos, entre ellos Mauricio, Fasu Sanches, puchi y pinneaplito. Se conservó Burro. Cada piloto tiene poses de conducción, gesto de acierto, baile y caída en dos niveles de detalle. [Ver las poses](Tools/Models/Referencia-poses.jpg).

La V3 se renderizó fuera del motor. El aspecto de la V4 se debe evaluar en el juego con la GPU de destino.

## Arranque en la PC con Unreal

1. Extrae la carpeta completa en una ruta local corta con permiso de escritura, por ejemplo `D:\Juegos\PuchiKart`. Conserva juntos `PuchiKart.uproject`, `Source`, `Content`, `MediaSource`, `Config` y `Tools`.
2. Comprueba que la instalación de Unreal incluya el compilador de proyectos C++. En Windows se utiliza Visual Studio con la carga de desarrollo de juegos con C++, MSVC y Windows SDK compatibles con la versión instalada. Cierra el editor antes de preparar los archivos.
3. Ejecuta **Preparar_y_jugar.cmd**. Detecta la instalación, compila el módulo de editor, importa los 34 sonidos y las sondas, genera los materiales y abre el taller en una ventana de 1280 × 720. La primera compilación de sombreadores puede tardar. Las siguientes ejecuciones reutilizan las importaciones sin cambios.
4. Elige con las flechas o la cruceta. Pulsa **Espacio** o **Start** para salir con los ajustes actuales. El cambio manual está seleccionado de inicio. Puedes escoger el cambio asistido en el taller y en la pausa.
5. Ejecuta **Empaquetar.cmd** para generar una versión Windows Development. Una vez que termine, prueba el ejecutable y comparte la carpeta de salida completa de `EntregaWin64`, incluidas sus dependencias. El archivo ZIP fuente requiere el motor para generar esa versión.

Si hay varias instalaciones se da preferencia a 5.6.1, después a otra revisión 5.6 y a continuación a la versión 5.x posterior más alta. Se puede pasar la carpeta de otra instalación como único argumento.

```powershell
.\Preparar_y_jugar.cmd "D:\Epic Games\UE_5.6"
.\Probar_en_UE.cmd "D:\Epic Games\UE_5.6"
.\Empaquetar.cmd "D:\Epic Games\UE_5.6"
```

La preparación utiliza Python integrado en el editor. No hace falta instalar Python, FFmpeg, Blender o Zig en la PC que ejecuta Unreal. El proyecto habilita ProceduralMeshComponent, PythonScriptPlugin y EditorScriptingUtilities. Si se cambia de versión de Unreal, conviene preparar una copia nueva del ZIP para evitar reutilizar recursos de una versión posterior.

El escenario se crea al pulsar Play en tiempo de ejecución, sobre el nivel de entrada del motor. Ver un nivel vacío al abrir el editor es normal. Los circuitos proceden de los datos de `Content/Puchi`. Los materiales y sonidos de `Content/PKGenerated` se crean durante la preparación. Para trabajar en el editor, prepara primero los recursos, sal del juego y abre el proyecto con la misma versión de UE.

## Jugadores en red

1. Usa la misma versión en cada PC. Para jugar por Internet, conecta los equipos a una red privada virtual de confianza en la que se alcance la IPv4 del anfitrión. En una LAN usa su IPv4 local.
2. El anfitrión ejecuta **Crear_partida.cmd** o pulsa **H** o **X de Xbox** en el taller. Elige circuito, piloto, vehículo y cambio. El contador de sala debe indicar un participante.
3. Los demás abren **Unirse.cmd**, escriben la IPv4, eligen piloto, vehículo y cambio. El anfitrión espera hasta que aparezcan todos y le confirmen su selección. Inicia con Start o Espacio.
4. El juego espera a que las otras PC carguen antes de iniciar la presentación y la cuenta atrás. Mantén Esc o Start durante 1,5 s para abandonar. Si un invitado se va, la IA lo sustituye. Si el anfitrión sale, se cierra la sala. Crea una nueva para la revancha.

Se admiten dos a ocho personas en carrera libre, una por PC y pilotos de IA hasta llenar la parrilla. El anfitrión ordena y comparte entradas a 60 Hz. Cada equipo avanza la física a 120 Hz. La latencia de red afecta a la respuesta de los mandos. Cada PC controla su cámara y emisora. No hay búsqueda de salas, retransmisor, predicción de entrada ni migración del anfitrión. Se necesita conectividad TCP en el puerto 7777. Usa una red de confianza, ya que el protocolo carece de cifrado y autenticación. El juego no altera la configuración de red.

Los lanzadores se copian junto al ejecutable de Windows durante el empaquetado. Para usar otro puerto, ambos extremos pueden iniciar el ejecutable con las opciones siguientes. Sustituye la IP de ejemplo por la del anfitrión.

    PuchiKart.exe -PKHost -PKPort=7780
    PuchiKart.exe -PKJoin=192.168.1.20 -PKPort=7780

## Pantalla dividida

Abre **Local_2P.cmd** o pulsa L o Y en el taller. El jugador 1 selecciona como de costumbre. El jugador 2 elige piloto con J/K y vehículo con U/I, o con la cruceta del segundo mando. Corre con cambio asistido. Con dos mandos XInput, el primero dirige la vista de arriba. Con uno, el teclado controla la de arriba y el mando la de abajo. Sin mandos, el teclado alternativo de abajo usa I/K para acelerar y frenar, J/L para dirigir, Mayús derecha para derrapar, O para el objeto, M para mirar atrás y U para recuperar el kart. Se puede pausar la carrera local desde cualquiera de los mandos.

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
| Derrapar mientras se gira | A / cruz | Espacio o X |
| Usar objeto | B / círculo | F |
| Lanzar hacia atrás cuando el objeto lo permita | Stick hacia abajo + B o mirar atrás + B | Mayús izq. + F |
| Mirar atrás | Y / triángulo | C |
| Recolocarse en la vía | X / cuadrado | R |
| Cambiar de radio | Cruceta en carrera, levas en taller | Re Pág y Av Pág |
| Pausa | Start / Options | P o Esc |
| Menú de desarrollo en carrera | View + Y / Share + triángulo | F3 |
| Abandonar el taller | B / círculo | Esc |

Los mandos Xbox se leen directamente por XInput. El juego vuelve a buscar mandos desconectados sin reiniciar. Desde el editor, da el foco a la ventana de juego. En red y en pantalla dividida se desactiva el menú de desarrollo. En el menú de desarrollo, arriba y abajo recorren las opciones y A o Intro las aplican. El menú congela la simulación mientras está abierto. Activa el piloto automático, protección, entrega sucesiva de los nueve objetos, recolocación, luces reducidas, captura de estado o reinicio con la misma semilla. El menú se excluye en compilaciones Shipping.

## Reglas y decisiones de diseño

- Todas las carreras son de 150 cc. Las referencias de las marchas son 50, 90, 135 y 180 km/h. La punta depende del vehículo, las monedas y el impulso. Se puede reducir de cuarta a tercera a alta velocidad. El motor retiene y sube de tono. El abuso de pulsaciones consecutivas sigue penalizado.
- Para el turbo de salida aprieta al menos la mitad de RT o pulsa W durante los últimos 0,40 s del 2 y mantén hasta la salida. El impulso dura 0,91 s. Acelerar antes deja el kart trabado 0,78 s sin sonido de golpe. A partir del 1 sales normalmente.
- Gira y mantén A para iniciar el derrape por encima de 36 km/h. El kart salta 14 cm durante 0,30 s. Mantén la dirección o corrige con el stick. Las chispas cambian a azul, naranja y violeta con los tres niveles. Suelta para obtener el miniturbo. Los impactos de objetos activan parpadeo y protección durante 1,2 s.
- El Gran Premio recorre Chavoltepec, Castillo, Rocky Pass y Cañón. Rocky Pass tiene dos vueltas, calzada jugable de 10,3 m y 41 hileras de cajas. Los demás circuitos tienen tres vueltas. En carrera libre también están Órbita y Play Misty for Me. Rocky y Misty tienen lluvia. En Misty hay más niebla.
- Los rivales anticipan la entrada y salida de las curvas, eligen por dónde adelantar, valoran si compensa desplazarse para recoger objetos y reservan los ataques según la distancia y orientación del objetivo.
- La posición y el tiempo se fijan al cruzar la meta. El kart continúa siete segundos y el piloto baja para bailar. Quienes siguen en pista pueden derribarlo. En red y local se espera a los demás jugadores hasta 45 segundos desde la primera llegada humana. Se reparten 15, 12, 10, 8, 6, 4, 2 y 1 puntos. Los DNF se quedan sin puntos. En caso de empate en la copa se comparan victorias y después la última posición.
- Las tres estaciones reúnen 5, 4 y 3 canciones. Consulta la [mezcla por canción y el filtro de impactos](Informes/Audio.md). Una cuarta opción silencia la radio. El límite solicitado se interpretó como pico de muestra de −18 dBFS en cada WAV de música, antes de la compresión del motor. Los efectos de motor, ralentí, frenada, cambio, subida de revoluciones y derrape provienen de la grabación suministrada. El resto se seleccionó de la biblioteca de efectos. El inventario con cortes y niveles está en [Audio.json](Informes/Audio.json).

## Objetos de carrera

Hay dos casillas vacías al salir. La ruleta muestra los nueve objetos durante 0,85 s al recoger una caja. B o círculo usa la de mayor tamaño. La de reserva avanza al consumir la última carga de la primera. Con las dos ocupadas las nuevas cajas permanecen en pista. El minimapa representa a los pilotos con puntos y a los proyectiles con rombos.

| Objeto | Efecto |
|---|---|
| Burrito | Impulso de 1,45 s |
| Cat Burger | Impulso de 6 s |
| Gorra de Ramón | Proyectil lanzable hacia delante o detrás con rebote lateral |
| Pizza Sub | Impulso y protección de 4 s |
| Gorro de Quico | Busca al competidor inmediatamente anterior |
| Piña | Se lanza recta y estalla al impactar con un rival o borde. Soltada detrás tiene una mecha de 1,3 s. Afecta a los rivales en 3,2 m |
| Varita | Un acierto intercambia las posiciones con el piloto inmediatamente anterior. Cada uno conserva su velocidad |
| Escoba | Cinco barridos a corta distancia con un intervalo de 0,80 s |
| 3 pesos | Suma tres monedas, con un máximo de diez. Un golpe enemigo quita hasta tres |

El líder recibe únicamente moneda, gorra de Ramón, piña o escoba. Se ponderan la posición sostenida, la diferencia de progreso convertida a segundos aproximados, la vuelta, la última recompensa y los indicios de detención deliberada. El algoritmo reduce la ayuda en la última vuelta y limita los objetos potentes tras perder puestos repentinamente. El azar de los objetos se separa del que utiliza cada IA. [Probabilidades.csv](Informes/Probabilidades.csv) recoge 96 situaciones modelo, sin penalización por el objeto anterior, en porcentajes. Es una política inicial para evaluar con el medidor de equidad del autor.

## Primera prueba y diagnóstico

**Probar_en_UE.cmd** inicia una carrera con conducción automática. El menú de desarrollo permite recuperar el control. La primera prueba debe comprobar la carga de modelos y audio, los cambios de marcha, los obstáculos y la llegada tras una vuelta. Después conviene completar el Gran Premio y probar Órbita y Misty en carrera libre.

- Ante un fallo de compilación, guardar la primera línea de error y el registro de compilación de `Saved/Logs`. Si falla la preparación, buscar `PK-Import-*.log` y el marcador `Saved/PKReady.txt`. Una preparación completa debería indicar 34 sonidos, 6 sondas y 8 materiales.
- El juego registra inicios, configuración, sorteos, llegada y estado periódico en `Saved/Logs`. El último estado queda en `Saved/PuchiLastState.txt`. Si se produce un cierre inesperado, revisar también `Saved/Crashes` si Unreal ha podido crearlo. En versiones empaquetadas, revisar también `%LOCALAPPDATA%\PuchiKart\Saved`.
- Medir en la PC mínima con el juego empaquetado a 720p. Usar `stat unit`, `stat fps` y `stat gpu` si está disponible. Comparar tres recorridos con el mismo vehículo y la misma semilla. Objetivo provisional de 33,3 ms por fotograma a 30 FPS y 16,7 ms a 60 FPS. No hay mediciones de GPU hechas en esta entrega.
- Revisar en especial la espiral del Castillo, los enlaces del viaducto de Cañón, las horquillas de Rocky Pass y las compuertas de Órbita. Comprobar el ajuste de manos, pies y cámara en la moto y en las combinaciones de distinta altura.

## Rendimiento, arte y limitaciones

Los faros dinámicos se concentran en los jugadores locales. El resto usa luces de proximidad y efectos de bajo coste. Se emplean geometría por sectores, consultas de oclusión, distancias de dibujado, versiones de bajo detalle de pilotos y vehículos, sombras de contacto simplificadas y conos de luz transparentes. El perfil usa DirectX 11, sin Lumen, trazado de rayos ni niebla volumétrica.

Cada pista tiene una sonda HDR precalculada y un asfalto con brillo húmedo. La reflexión planar en tiempo real es opcional porque vuelve a renderizar la escena. Para evaluarla, activar `r.AllowGlobalClipPlane=True` bajo `[/Script/Engine.RendererSettings]` en `Config/DefaultEngine.ini` antes de preparar el proyecto. Iniciar con `-PKPlanar` en el ejecutable del juego. Se limita a la zona de meta a resolución reducida y se oculta con las luces reducidas. Comparar tiempos antes de dejarla activa.

Los pilotos parten de una pose de conducción. Los archivos PKR incluyen los pesos del brazo y del cuello en ambos niveles de detalle para aplicar los gestos comunes. La inclinación se anima por código. El ajuste fino de articulaciones, los materiales, los reflejos, la mezcla final del audio y las colisiones de cámara necesitan una revisión en Unreal. El modelo de cada pista conserva el entorno y recibe una calzada continua generada a partir del análisis. El contacto de los vehículos con los límites, los objetos y los rivales se resuelve en la simulación. La malla de escenario tiene colisión de consulta para la cámara. Los impulsos de suelo se dibujan con flechas generadas. Los bucles de carretera y las zonas adaptadas se detallan en el informe.

## Integridad del contenido

Se verifican 219 archivos mediante SHA-256. Tras importar, se revisan Saved/PKMaterials.json, Saved/PKReady.txt y el registro de compilación de shaders. Busca PK_WORLD_V4 junto al nombre de cada pista. Si aparece PK_SHADER_CHECK_FAILED o PK_PROBE_MISSING, cierra el editor y repite la preparación desde una carpeta nueva. Los PKM incluyen las texturas de cada modelo. Las sondas HDR están en MediaSource/Probes. Los materiales de Unreal se reconstruyen con Tools/import_ue.py y se incluyen al cocinar el juego. No se necesita la caché de shaders de otra GPU.

Para quienes editen los datos fuente, Tools/manifest.py regenera el manifiesto tras comprobar los cambios.

## Archivos útiles

- [Análisis y planos de las seis pistas](Informes/Circuitos.md) y [desglose de 48 sectores](Informes/Sectores.csv).
- [Pilotos y poses](Tools/Models/Referencia-poses.jpg) y [preparación de modelos](Tools/Models/README.md).
- [Pruebas geométricas de las cámaras y los gestos](Tests/Visual/CameraAndRig.py), ejecutables con Python, NumPy y Pillow.
- [Pruebas independientes del simulador](Tests/Sim/Resultados.txt) y [código de carrera](Source/PuchiKart/Sim/Race.cpp).
- [Procedimiento de regeneración de circuitos](Tools/Tracks/README.md). Solo se necesita el material original para volver a generar los datos.
- Para comprobar el contenido extraído sin usar Unreal, ejecutar `python Tools/verify.py` con Python 3.9 o superior. La prueba revisa las rutas, recursos, formas de onda e índices de las mallas.

La compilación y la primera prueba de Unreal son necesarias para confirmar compatibilidad con la instalación de destino. Los modelos y audios se han tomado de los materiales facilitados para este proyecto. Revisa los permisos de esos recursos antes de publicar el juego.

Documentación de Epic Games sobre [preparación con Python](https://dev.epicgames.com/documentation/en-us/unreal-engine/scripting-the-unreal-editor-using-python), [audio](https://dev.epicgames.com/documentation/unreal-engine/importing-audio-files?lang=en-US), [reflejos planares](https://dev.epicgames.com/documentation/en-us/unreal-engine/planar-reflections-in-unreal-engine) y [empaquetado](https://dev.epicgames.com/documentation/unreal-engine/packaging-your-project?lang=es-ES).
