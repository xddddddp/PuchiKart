# Puchi Kart · Copa de medianoche

Proyecto fuente **PK13 para Windows x64 y Unreal Engine 5.6.1**. Las [pruebas de red](Tests/Net/LEEME.md) cubren dos y ocho participantes en una misma PC, dos procesos independientes y el regreso a la sala entre carreras. La comprobación de la versión anterior en Unreal y EOS corresponde a PK9. Queda pendiente compilar PK13 en UE 5.6.1 y probar el juego y las invitaciones entre equipos.

## Cómo probar PK13

Para compilar en otra PC, arrastra la carpeta extraída de PK9 sobre `Preparar_online_PK13.cmd` si aún no tienes la configuración privada de EOS en el proyecto. Después usa `Empaquetar.cmd` con UE 5.6.1 para generar una distribución de Windows. Conserva las dos versiones en carpetas distintas. Todos los participantes deben abrir PK13.

Consulta las [rutas y bordes](Informes/Terrenos.md) y la [guía de pruebas de conducción](Informes/PK13.md).

El modo de [online privado con EOS](Informes/Online.md) permite crear una sala con **O**, compartir el código copiado y entrar desde otra computadora con **J**. Los lanzadores Crear_online.cmd y Unirse_online.cmd hacen lo mismo al abrir el juego. Este modo requiere Config/DefaultOnline.ini con la configuración del producto EOS. Los controles **H** para LAN y **L** para pantalla dividida se conservan.

| Prueba | Lanzador | Qué observar |
|---|---|---|
| London | `Probar_London.cmd` | Lluvia, dos puentes y trazado urbano |
| Kalimari | `Probar_Kalimari.cmd` | Tres vueltas, dos cruces de tren y arcenes de tierra |
| Chorros | `Probar_Chorros.cmd` | Lluvia, doble sentido, derrumbe junto a Tadisa en la segunda vuelta |
| Turnpike | `Probar_Turnpike.cmd` | Sahur con Bala, lluvia, tráfico, conos y rebufo |
| Banshee Boardwalk | `Probar_Banshee.cmd` | emanem con Hot Rod entre bancos de niebla |
| Cañón | `Probar_en_UE.cmd` | Visibilidad de los puentes, curvas y derrape |
| Meteoro | `Probar_Meteoro.cmd` | Nermal con Vórtice, faro delantero y cruce a dos alturas |
| Polvito | `Probar_Polvito.cmd` | Jenny con Jon Speed, iluminación y lluvia bajo techo |

Estos lanzadores preparan el proyecto y arrancan una vuelta con IA, salvo Chorros y Kalimari, donde se corren las tres. También puedes indicar `-PKTest -PKDemo=Turnpike` o `-PKTest -PKDemo=Banshee` al ejecutable. La [demostración MP4](Media/Turnpike-V6.mp4) usa una simulación externa. En el montaje se oye *Lie to me* al inicio. En el juego comienza *fakemink + feng type beat see ya*.

Para probar los nuevos modelos desde Unreal puedes añadir `-PKPilot=Subaru -PKVehicle=BulletBike` o `-PKPilot=Bart -PKVehicle=BulletBike` al iniciar el juego. Los dos pilotos están al final de la fila y la moto al final de la selección de vehículos.

En el taller están los 23 pilotos, incluidos Subaru y Bart Simpson con su traje de Bartman. Bullet Bike es el noveno vehículo. Cada piloto modifica el rendimiento del vehículo sin alterar su carrocería de colisión. Nermal con Vórtice conserva 10 en aceleración, velocidad, agarre y miniturbo, 5 de peso y 9,5 de protección.

## Arranque en la PC con Unreal

1. Extrae la carpeta completa en una ruta local corta con permiso de escritura, por ejemplo `D:\Juegos\PuchiKart`. Conserva juntos `PuchiKart.uproject`, `Source`, `Content`, `MediaSource`, `Config`, `Tools` y `ThirdParty`.
2. Comprueba que la instalación de Unreal incluya el compilador de proyectos C++. En Windows se utiliza Visual Studio con la carga de desarrollo de juegos con C++, MSVC y Windows SDK compatibles con la versión instalada. Cierra el editor antes de preparar los archivos.
3. Ejecuta **Preparar_y_jugar.cmd**. Detecta la instalación, compila el módulo de editor, importa los 44 sonidos, las texturas y las doce sondas, genera los materiales y abre el mundo libre en una ventana de 1280 × 720. La primera compilación de sombreadores puede tardar. Las siguientes ejecuciones reutilizan las importaciones sin cambios.
4. Abre el menú con E o Triángulo / Y. Elige con las flechas o la cruceta. Pulsa **Espacio** o **Start** para salir con los ajustes actuales. El cambio manual está seleccionado de inicio. Puedes escoger el cambio asistido en el taller y en la pausa.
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

1. Usen la misma compilación y los mismos recursos. Las invitaciones empiezan por **PK13.** y son incompatibles con las versiones anteriores. Por Internet, el anfitrión pulsa **O** o **X de Xbox**, comparte el código y los invitados lo copian y pulsan **J**. En LAN se crea con **H** o **Crear_partida.cmd** y se entra con **Unirse.cmd** y la IPv4 del anfitrión.
2. En la sala aparecen las ocho plazas, el piloto, el vehículo y el estado de cada participante. El anfitrión elige carrera libre o Gran Premio en Modo, y el circuito o la copa en la cuarta fila. Cada participante, incluido el anfitrión, marca **Listo** con **Espacio / Start** o con **Intro / A** en la última fila. **Esc / B** cancela la confirmación. Cambiar de piloto, vehículo o tipo de cambio también la cancela. Cambiar el circuito borra todas las confirmaciones.
3. Con dos a ocho personas confirmadas, el anfitrión pulsa **Iniciar carrera**. La IA cubre los puestos vacíos. Se espera a que cada PC cargue el circuito antes de iniciar la presentación. Durante la carrera se bloquean las incorporaciones. Mantener **Esc / Start** durante 1,5 s abandona la sala.
4. Entre mangas de una copa hay ocho segundos de clasificación y se carga el siguiente circuito en la misma sala. Al terminar la copa se muestra la general. En carrera libre, pulsa **Intro / A** para volver a la misma sala o espera diez segundos. El juego sincroniza los últimos resultados antes de reabrirla. Se conserva el anfitrión, el código y las plazas ocupadas. Pueden entrar nuevos jugadores. Para la siguiente carrera todos vuelven a marcar **Listo**.
5. En la sala, **Esc / B** sin estar listo sale de la sesión. Si se va un invitado en carrera, lo sustituye la IA. Si se va el anfitrión, la sala se cierra.

Se admite una persona por PC. El anfitrión comparte entradas a 60 Hz y la física avanza a 120 Hz. Cada PC controla la cámara y la emisora. La latencia afecta a la respuesta. EOS admite retransmisión cuando hace falta. La opción LAN usa TCP 7777 sin cifrado ni autenticación y requiere una red de confianza. El juego no cambia la configuración de red.

Los lanzadores se copian junto al ejecutable de Windows durante el empaquetado. Para usar otro puerto, ambos extremos pueden iniciar el ejecutable con las opciones siguientes. Sustituye la IP de ejemplo por la del anfitrión.

    PuchiKart.exe -PKHost -PKPort=7780
    PuchiKart.exe -PKJoin=192.168.1.20 -PKPort=7780

## Pantalla dividida

Abre **Local_2P.cmd** o pulsa L o Y en el taller. El jugador 1 selecciona como de costumbre. El jugador 2 elige piloto con J/K y vehículo con U/I, o con la cruceta del segundo mando. Corre con cambio asistido. Con dos mandos compatibles, el primero dirige la vista de arriba. Con uno, el teclado controla la de arriba y el mando la de abajo. Sin mandos, el teclado alternativo de abajo usa I/K para acelerar y frenar, J/L para dirigir, Mayús derecha para derrapar, O para el objeto, M para mirar atrás y U para recuperar el kart. Se puede pausar la carrera local desde cualquiera de los mandos.

## Configuración

En el taller elige **Configuración** o pulsa **F2** o **View**. En una carrera sin conexión puedes abrirla desde la pausa. Se guardan los ajustes en GameUserSettings.ini, sección `PuchiKart.Preferences6`.

- **Sonido.** Ajusta el volumen general, la música y emisoras o los efectos y motor con izquierda y derecha. Van de 0 a 100 % en pasos de 5.
- **Gráficos.** Hay cinco niveles. Mínima, Baja, Media, Alta y Máxima usan, respectivamente, 60 %, 74 %, 85 %, 100 % y 100 % de resolución interna. También varían el número de luces móviles, el filtrado anisotrópico, los reflejos, la oclusión ambiental, el resplandor y el suavizado. El valor inicial es Alta.
- **Controles.** Escoge una de las doce acciones, cambia entre teclado y mando con izquierda o derecha, pulsa Intro o A y luego la nueva tecla o botón. Si ya estaba asignado, las dos acciones intercambian el botón. Esc o Start cancela la captura. Hay una opción para restaurar los controles de carrera.

## Controles predeterminados

| Acción | Mando Xbox / PlayStation | Teclado |
|---|---|---|
| Recorrer el taller | Cruceta o stick izquierdo | Flechas o WASD |
| Aceptar y pasar a la fila siguiente | A / cruz | Intro |
| Salir a pista o confirmar en sala | Start / Options | Espacio |
| Cancelar listo o salir de la sala | B / círculo | Esc |
| Volver a la sala desde resultados | A / cruz | Intro |
| Acelerar | RT / R2 | W o flecha arriba |
| Frenar y, estando parado, retroceder | LT / L2 | S o flecha abajo |
| Girar | Stick izquierdo o cruceta horizontal | A y D o flechas |
| Bajar y subir una marcha | LB y RB / L1 y R1 | Q y E |
| Derrapar mientras se gira | A / cruz | Espacio o X |
| Usar objeto | B / círculo | F |
| Lanzar hacia atrás cuando el objeto lo permita | Stick hacia abajo + B o mirar atrás + B | Mayús izq. + F |
| Menú del mundo libre | Y / triángulo | E |
| Mirar atrás | Mantener Y / triángulo | C |
| Emote en carrera | Tres toques de Y / triángulo | Tres toques de T (P2 usa N) |
| Recolocarse en la vía | X / cuadrado | R |
| Cambiar de radio | Cruceta arriba y abajo en carrera, levas en taller | Re Pág y Av Pág |
| Configuración del taller | View | F2 |
| Pausa | Start / Options | P o Esc |
| Menú de desarrollo en carrera | View + Y / Share + triángulo | F3 |
| Volver del taller al mundo libre | B / círculo | Esc |

El proyecto incluye [SDL3](ThirdParty/SDL3/LICENSE.txt) para mandos compatibles con Windows, incluidos DualShock y GameCube USB. Si no encuentra mandos por SDL, intenta XInput. Un joystick USB sin perfil usa una asignación inicial genérica. Comprueba el contador de mandos en Configuración y reasigna los botones si hace falta. Da el foco a la ventana del juego. El sistema busca de nuevo los mandos que se desconectan.

En la PC de desarrollo se detectó un mando USB con identificadores `0E6F:0185`. Los ensayos con [entradas simuladas](Tests/Input/PadTests.cpp) cubren botones, gatillos, zonas muertas y reconexión. Queda pendiente comprobar las pulsaciones físicas y la disposición de botones de cada modelo. Un adaptador que Windows no reconozca como dispositivo de juego puede requerir su propio controlador.

En red y en pantalla dividida se desactiva el menú de desarrollo. En el menú de desarrollo, arriba y abajo recorren las opciones y A o Intro las aplican. El menú congela la simulación mientras está abierto. Activa el piloto automático, protección, entrega sucesiva de los doce objetos, recolocación, luces reducidas, captura de estado o reinicio con la misma semilla. El menú se excluye en compilaciones Shipping.

## Reglas y decisiones de diseño

- Todas las carreras son de 150 cc. Las referencias de las marchas son 50, 90, 135 y 180 km/h. La punta depende del vehículo, las monedas y el impulso. Se puede reducir de cuarta a tercera a alta velocidad. El motor retiene y sube de tono. El abuso de pulsaciones consecutivas sigue penalizado.
- Para el turbo de salida aprieta al menos la mitad de RT o pulsa W durante los últimos 0,40 s del 2 y mantén hasta la salida. El impulso dura 0,91 s. Acelerar antes deja el kart trabado 0,78 s sin sonido de golpe. A partir del 1 sales normalmente.
- Gira y mantén A para iniciar el derrape por encima de 36 km/h. El kart salta 14 cm durante 0,30 s. Mantén la dirección o corrige con el stick. Las chispas rojas pasan a morado al completarse la carga. El morado indica el nivel máximo. Suelta para obtener el miniturbo. La protección tras un golpe se muestra con parpadeo. Dura al menos 1,2 s y cubre todo el aturdimiento.
- La Copa de Medianoche recorre Chavoltepec, Castillo, Rocky Pass y Cañón. Rocky Pass tiene dos vueltas, calzada jugable de 10,3 m y 41 hileras de barriles. Los demás circuitos tienen tres vueltas. La Copa Horizonte incluye London, Turnpike, Chorros y Kalimari. En carrera libre también están Órbita, Polvito, Meteoro, Banshee Boardwalk, Turnpike, Chorros, Kalimari y London.
- **Rebufo.** Alinea el kart a menos de 26 m detrás de un rival en movimiento. La resistencia puede bajar hasta un 13 %, lo que da hasta un 7,2 % más de velocidad punta en cuarta. Al apartarte, el efecto desaparece gradualmente. La IA también puede aprovecharlo.
- **Bala.** Esta vagoneta tiene una respuesta de giro más rápida que el cambio de trayectoria. Cuatro rayos verticales contra la superficie local de la carretera gobiernan la suspensión. Al pasar por debajo de un cruce se usa el tramo actual.
- **Tráfico.** En Turnpike circulan 24 turismos, furgonetas y camiones repartidos en cuatro carriles. Sus velocidades oscilan entre 39,6 y 64,8 km/h. Un choque te deja parado en segunda durante 2 s. Los 18 conos quitan un 7 % de velocidad al tocarlos y reaparecen después de 5 s.
- Los rivales anticipan la entrada y salida de las curvas, eligen por dónde adelantar, valoran si compensa desplazarse para recoger objetos y reservan los ataques según la distancia y orientación del objetivo. Se adaptan progresivamente al jugador humano más adelantado, con una corrección entre −2,5 % y +5,8 %. El ajuste solo se aplica a los rivales controlados por IA.
- La posición y el tiempo se fijan al cruzar la meta. El piloto baja tras el derrape final y comienza a bailar. Quienes siguen en pista pueden derribarlo. En red y local se espera a los demás jugadores hasta 45 segundos desde la primera llegada humana. Se reparten 15, 12, 10, 8, 6, 4, 2 y 1 puntos. Los DNF se quedan sin puntos. En caso de empate en la copa se comparan victorias y después la última posición.
- SupremaFM, InvasoraFM y GordilcarFM ofrecen seis, cinco y cinco temas, respectivamente. Al cambiar de estación se escucha otra canción con un fundido. Los anuncios tienen una espera independiente de 42 s desde la salida de cada emisora. La cuarta opción silencia la radio. Consulta los [temas nuevos y la mezcla](Informes/Audio.md).

## Objetos de carrera

Hay dos casillas vacías al salir. La ruleta muestra los doce objetos durante 0,85 s al recoger un barril. B o círculo usa la de mayor tamaño. La de reserva avanza al consumir la última carga de la primera. Con las dos ocupadas los nuevos barriles permanecen en pista. El minimapa representa a los pilotos con puntos, los proyectiles con rombos y la meta con una bandera de cuadros.

| Objeto | Efecto | Aturdimiento | Marcha al recibir el golpe en 4.ª |
|---|---|---:|---:|
| Burrito | Impulso de 1,45 s con ataque por contacto | 0,8 s | 3.ª |
| BK | Impulso de 6 s con ataque por contacto | 1 s | 3.ª |
| Gorra de Ramón | Sale recta hacia delante o detrás hasta que impacta o sale del terreno | 2 s | 2.ª |
| Torta de jamón | Impulso y protección de 4 s con ataque por contacto | 1,2 s | 2.ª |
| Gorro de Quico | Persigue al competidor inmediatamente anterior | 1,5 s | 3.ª |
| Piña | Estalla al chocar. Soltada detrás tiene una mecha de 1,3 s. Radio de 3,2 m | 1,2 s | 2.ª |
| Varita | Viaja recta e intercambia posiciones al acertar a un rival | — | 3.ª |
| Escoba | Dos barridos a corta distancia sin espera entre usos | 0,72 s | 3.ª |
| 3 pesos | Suma tres monedas hasta un máximo de diez | — | — |
| Viagra | Encoge al 52 % a los rivales sin protección durante 3,5 s. Bloqueo global de 27 s desde el sorteo | 2,25 s | 1.ª |
| Torta de Hígado | Vuela hacia el líder. Si cambia el líder, cambia de objetivo | 1,5 s | 3.ª |
| Cuatro caras | Guía el kart a 240 km/h durante 4 s. Aparta a los rivales que alcanza | 0,8 s | 3.ª |

**Cuatro caras.** El plazo comienza al revelarse la cara, incluso en reserva. Muy alegre da 5 s, normal 4 s, triste 3 s y enfadada 1 s. Si pasa el tiempo, desaparece. La probabilidad base para los puestos quinto a octavo es de 3 %, 6 %, 10 % y 16 %. En los cuatro primeros puestos es cero.

Los golpes efectivos de objetos quitan hasta tres monedas y pueden dejarte en cero. Puedes recoger un barril con espacio en el inventario incluso si acabas de recibir un golpe o estás en miniatura. En octavo lugar sin esperar deliberadamente, con diez monedas o justo después de recibir 3 pesos, quedan excluidos los 3 pesos del sorteo.

Tras el impacto hay que recuperar velocidad antes de subir de marcha. El modo asistido vuelve a cambiar automáticamente al alcanzar el régimen adecuado. Las pulsaciones de cambio durante el aturdimiento se ignoran. El turbo del suelo y el miniturbo del derrape mantienen el choque normal entre karts.

**Ir primero.** En cabeza solo salen 3 pesos, gorra de Ramón, piña o escoba en los sorteos nuevos. Puedes usar lo que ya tenías. Si no hay nadie por delante, el gorro de Quico sigue recto, la varita se dispara sin intercambio y la torta sale sin buscarte.

**Sorteo.** Se ponderan la posición sostenida, la diferencia de progreso convertida a segundos aproximados, la vuelta, la última recompensa y los indicios de detención deliberada. El algoritmo reduce la ayuda en la tercera vuelta y limita los objetos potentes tras perder puestos repentinamente. El azar de los objetos se separa del que utiliza cada IA. [Probabilidades.csv](Informes/Probabilidades.csv) recoge 96 situaciones modelo, sin penalización por el objeto anterior, en porcentajes. Es una política inicial para evaluar con el medidor de equidad del autor.

## Primera prueba y diagnóstico

**Probar_en_UE.cmd** inicia una carrera con conducción automática. El menú de desarrollo permite recuperar el control. La primera prueba debe comprobar la carga de modelos y audio, los cambios de marcha, los obstáculos y la llegada tras una vuelta. Después conviene completar el Gran Premio y probar Órbita, Polvito y Meteoro en carrera libre.

### Comprobaciones de la V6 en Unreal

1. En el taller, cambia de Jenny a Nermal con la misma moto y observa las barras. Prueba a Edgar Vivar en Speed Star y compara la postura con la moto clásica.
2. En Polvito entra y sal del túnel con la radio apagada. Comprueba la transición de lluvia y sonido, la niebla, el rocío de las ruedas y la visibilidad de los barriles. Cambia de emisora, espera unos segundos y vuelve a la anterior.
3. En solitario, abre F3 y elige **Dar objeto**. Deja un hueco libre antes de pedir el siguiente. Cierra F3 para volver a la carrera. Prueba los dos barridos consecutivos y la piña contra un rival y una barrera. Mantén Mayús izquierda al lanzar otra piña para probar la mecha. Comprueba el encogimiento provocado por Viagra y el vuelo de la Torta de Hígado al lanzarla desde atrás.
4. En Rocky Pass, revisa el borde exterior de la carretera y las uniones de la montaña. En Castillo, comprueba los apoyos de las farolas. En Meteoro, comprueba la trayectoria de los proyectiles en el cruce a dos alturas.
5. En Turnpike comprueba que los vehículos de tráfico se mantienen en sus carriles y que el tráfico del nivel inferior no golpea a los pilotos que pasan por el puente. Prueba los conos y el bloqueo de dos segundos contra un coche.
6. Reasigna una dirección y un botón de objeto. Reinicia el juego para comprobar que conserva las preferencias. Compara los extremos de gráficos en Banshee Boardwalk y en Cañón.
7. Cruza la meta antes que un rival cercano. El derrape debe dar paso al baile. Si el siguiente coche pasa por el bailarín, comprueba la caída y que se conserve la posición obtenida.

### Si falla el arranque

El error C4458 de la V4 se debía a una variable local de frecuencia del baile con el mismo nombre que el contador de rendimiento del jugador. En la V6 se distinguen como ClipFps y SmoothedFpsPK. Si el registro vuelve a mostrar la declaración antigua Fps, comprueba la ruta del proyecto en la primera línea del lanzador y extrae el proyecto completo en una carpeta nueva. El código 6 de Build.bat por sí solo no identifica la causa.

- Ante un fallo de compilación, guardar la primera línea de error y el registro de compilación de `Saved/Logs`. Si falla la preparación, buscar `PK-Import-*.log` y el marcador `Saved/PKReady.txt`. Una preparación completa debería indicar 44 sonidos, 12 sondas y 8 materiales. El informe `Saved/PKMaterials.json` debe indicar `complete` activo y versión 6.
- El juego registra inicios, configuración, sorteos, llegada y estado periódico en `Saved/Logs`. El último estado queda en `Saved/PuchiLastState.txt`. Si se produce un cierre inesperado, revisar también `Saved/Crashes` si Unreal ha podido crearlo. En versiones empaquetadas, revisar también `%LOCALAPPDATA%\PuchiKart\Saved`.
- Medir en la PC mínima con el juego empaquetado a 720p. Usar `stat unit`, `stat fps` y `stat gpu` si está disponible. Comparar tres recorridos con el mismo vehículo y la misma semilla. Objetivo provisional de 33,3 ms por fotograma a 30 FPS y 16,7 ms a 60 FPS. No hay mediciones de GPU hechas en esta entrega.
- Revisar en especial la espiral del Castillo, los enlaces del viaducto de Cañón, las horquillas de Rocky Pass y las compuertas de Órbita. Comprobar el ajuste de manos, pies y cámara en la moto y en las combinaciones de distinta altura.

## Rendimiento, arte y limitaciones

Las pistas se construyen en tiempo de ejecución. Durante la preparación, `Tools/import_ue.py` genera una tabla `.pkb` por pista en `Content/Puchi/Baked`. Recoge luz ambiental, rebote de las farolas y oclusión de geometría fija por vértice. Al cargar el escenario, el motor coloca estos valores en canales UV de la malla. La calzada generada en ejecución también calcula una vez el efecto de farolas, bordes y techos. Los faros locales y los de los rivales más cercanos se actualizan en marcha, con atenuación por distancia. El proyecto usa oclusión ambiental en pantalla y sondas de reflexión precalculadas. No incluye mapas de luz de Lightmass. Se emplean geometría por sectores, consultas de oclusión, distancias de dibujado, versiones de bajo detalle de pilotos y vehículos, sombras de contacto simplificadas y conos de luz transparentes. El perfil usa DirectX 11, sin Lumen, trazado de rayos ni niebla volumétrica.

Cada pista tiene una sonda HDR precalculada y un asfalto con brillo húmedo. La reflexión planar en tiempo real es opcional porque vuelve a renderizar la escena. Para evaluarla, activar `r.AllowGlobalClipPlane=True` bajo `[/Script/Engine.RendererSettings]` en `Config/DefaultEngine.ini` antes de preparar el proyecto. Iniciar con `-PKPlanar` en el ejecutable del juego. Se limita a la zona de meta a resolución reducida y se oculta con las luces reducidas. Comparar tiempos antes de dejarla activa.

Los pilotos parten de una pose de conducción. Los archivos PKR incluyen los pesos del brazo y del cuello en ambos niveles de detalle para aplicar los gestos comunes. La inclinación se anima por código. El ajuste fino de articulaciones, los materiales, los reflejos, la mezcla final del audio y las colisiones de cámara necesitan una revisión en Unreal. El modelo de cada pista conserva el entorno y recibe una calzada continua generada a partir del análisis. El contacto de los vehículos con los límites, los objetos y los rivales se resuelve en la simulación. La malla de escenario tiene colisión de consulta para la cámara. Los impulsos de suelo se dibujan con flechas generadas. Los bucles de carretera y las zonas adaptadas se detallan en el informe.

## Integridad del contenido

Se verifican mediante SHA-256 los recursos declarados en Tools/ContentManifest.json. Tras importar, se revisan Saved/PKMaterials.json, Saved/PKReady.txt y el registro de compilación de shaders. Busca `PK_BAKED` en la preparación y `PK_BAKE_OK` y `PK_WORLD_V6` al cargar cada pista. Si ves `PK_BAKE_MISSING` o `PK_BAKE_STALE`, vuelve a preparar el proyecto con los archivos fuente de la misma versión. Si aparece PK_SHADER_CHECK_FAILED o PK_PROBE_MISSING, cierra el editor y repite la preparación desde una carpeta nueva. Los PKM incluyen las texturas de cada modelo. El importador genera versiones con niveles de detalle para reducir el parpadeo a distancia. Si ves PK_MIP_FALLBACK, revisa el proceso de importación. Las sondas HDR están en MediaSource/Probes. Los materiales de Unreal se reconstruyen con Tools/import_ue.py y se incluyen al cocinar el juego. No se necesita la caché de shaders de otra GPU.

Para quienes editen los datos fuente, Tools/manifest.py regenera el manifiesto tras comprobar los cambios.

## Archivos útiles

- [Análisis y planos de las nueve pistas anteriores](Informes/Circuitos.md) y [desglose de sectores](Informes/Sectores.csv).
- [Pilotos y poses](Tools/Models/Referencia-poses.jpg) y [preparación de modelos](Tools/Models/README.md).
- [Pruebas geométricas de las cámaras y los gestos](Tests/Visual/CameraAndRig.py), ejecutables con Python, NumPy y Pillow.
- [Pruebas independientes del simulador](Tests/Sim/Resultados.txt) y [código de carrera](Source/PuchiKart/Sim/Race.cpp).
- [Procedimiento de regeneración de circuitos](Tools/Tracks/README.md). Solo se necesita el material original para volver a generar los datos.
- Para comprobar el contenido extraído sin usar Unreal, ejecutar `python Tools/verify.py` con Python 3.9 o superior. La prueba revisa las rutas, recursos, formas de onda e índices de las mallas.

La compilación y la primera prueba de Unreal son necesarias para confirmar compatibilidad con la instalación de destino. Los modelos y audios se han tomado de los materiales facilitados para este proyecto. Revisa los permisos de esos recursos antes de publicar el juego.

Documentación de Epic Games sobre [preparación con Python](https://dev.epicgames.com/documentation/en-us/unreal-engine/scripting-the-unreal-editor-using-python), [audio](https://dev.epicgames.com/documentation/unreal-engine/importing-audio-files?lang=en-US), [reflejos planares](https://dev.epicgames.com/documentation/en-us/unreal-engine/planar-reflections-in-unreal-engine) y [empaquetado](https://dev.epicgames.com/documentation/unreal-engine/packaging-your-project?lang=es-ES).
