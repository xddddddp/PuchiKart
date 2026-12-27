# Audio de carrera · V5

La carpeta `MediaSource` incluye 24 efectos mono a 32 kHz y 12 canciones estéreo a 44,1 kHz, todos en WAV PCM de 16 bits. El [inventario de cortes](Audio.json) recoge los nombres de origen, las duraciones y los picos de los archivos de entrada al editor. Las canciones conservan un pico de muestra de −18 dBFS. El volumen percibido depende además de las ganancias de reproducción.

## Radio

Se midió cada WAV completo con el filtro `ebur128` de FFmpeg. En `PKGame.cpp`, la tabla `RadioMix` compensa la diferencia de sonoridad entre pistas con un objetivo de −23 LUFS integrados para la música. Ese valor describe la radio antes de sumar el motor y los efectos. El nivel final en Unreal depende de la importación y la salida de la PC.

| Selección | Ejemplo de tema | Archivo | LUFS del WAV | Multiplicador |
|---|---|---|---:|---:|
| Predeterminada | Luca Maxim · Lie to me | `Radio0_4.wav` | −26,6 | 1,514 |
| Siguiente emisora | Yeyo · BabyGirl | `Radio1_0.wav` | −28,2 | 1,820 |

SupremaFM es la predeterminada y usa la biblioteca Radio0 (5 temas) y el logo Radio3. InvasoraFM usa Radio1 (4 temas) y GordilcarFM, Radio2 (3 temas). Es la asignación de las tres esferas según los números de carpeta. Al cambiar gira la esfera, el tema saliente se desvanece en 0,46 s y el nuevo entra en 0,52 s. Se sortea cada canción, incluida la primera, evitando repetir el último tema de esa emisora. Al sintonizar cada emisora por primera vez, la reproducción comienza entre el 8 % y el 72 % del tema. Cada estación lleva su propio reloj. Al regresar se calcula el tiempo transcurrido y se avanza de canción cuando corresponde. La cuarta posición desactiva la música. La elección es local para cada PC.

## Clima y alertas

- **Rain.wav** contiene 12 s de lluvia en bucle. Su volumen baja al pasar por los tramos cubiertos de Rocky Pass y Polvito. No afecta a la selección de emisora.
- **Warning.wav** contiene cuatro pulsos en 0,5 s. El aviso se dirige al jugador amenazado. Si los dos pilotos comparten pantalla, se oye en la salida común. La simulación evita repetir el mismo aviso y separa los de amenazas simultáneas al menos 0,57 s por piloto. Un impacto a quemarropa puede llegar sin tiempo de aviso.

Ambos efectos se generaron con [weather_audio.py](../Tools/weather_audio.py).

## Golpes

`ItemHit.wav` contiene 54 400 muestras, exactamente 1,700 segundos. Se eliminaron 0,454469 segundos iniciales sin impacto audible de la grabación suministrada y se suavizaron los 35 ms finales. El golpe conserva el tono original. Solo se reproduce cuando el jugador local es autor o víctima de un impacto confirmado de objeto. Una ventana de 250 ms evita duplicados cuando una explosión alcanza varios coches a la vez.

Los roces de carrocerías usan `Hit.wav`. El resto de pilotos puede oír el roce de cerca. El sonido especial del objeto queda fuera de ese cálculo de distancia.

## Prueba en Unreal 5.6.1

1. Inicia una carrera con la emisora predeterminada. Comprueba que se oye una canción ya avanzada, el motor ruge al pasar al plano frontal y se oyen los tres pitidos.
2. Avanza una emisora con la cruceta derecha o Re Pág. Comprueba el fundido, la identificación de la emisora y que se distingue el motor durante un derrape. Vuelve a la emisora anterior y verifica que la música ha avanzado.
3. Desde el menú de desarrollo, prueba un ataque acertado, otro fallido y un contacto lateral. El golpe especial debe sonar una vez al acertar y también si te alcanza un objeto rival. Comprueba que dos rivales que se atacan cerca solo producen sus efectos ambientales.
4. Recorre el túnel de Polvito con la radio desactivada para distinguir la lluvia. En una partida de dos jugadores lanza una Torta de Hígado desde el segundo puesto y comprueba el aviso en la PC del líder.

No hace falta regenerar los WAV para abrir el proyecto. Para rehacer los cortes de la V3 en la PC de edición, conserva `Radio1/Default` y `Sfxgolpe` junto a la carpeta del proyecto y ejecuta `python Tools/prepare_audio.py --v3-only` desde la carpeta de PuchiKart con NumPy y FFmpeg disponibles.
