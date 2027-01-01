# Audio de carrera · PK13

La carpeta `MediaSource` incluye 44 WAV PCM de 16 bits. Hay 25 efectos y tres identificaciones de emisora en mono a 32 kHz y 16 canciones estéreo a 44,1 kHz. Las canciones tienen un pico de muestra de −18 dBFS y los anuncios de −12 dBFS antes de aplicar los volúmenes de reproducción. El [inventario de audio](Audio.json) recoge el nombre, la duración, el pico y el formato de cada archivo.

## Reacción en carrera

Emote.wav procede del audio de EMOTEINREALTIME y dura 1,254 segundos. Se reproduce con el volumen de efectos. Después de la risa se esperan tres segundos antes de admitir otra reacción del mismo piloto.

## Nuevas grabaciones

| Emisora | Temas | Tema añadido | Archivo | Identificación |
|---|---:|---|---|---|
| SupremaFM | 6 | lose control · nattcalma | Radio0_1.wav · Radio0_5.wav | Ident0.wav · 3,63 s |
| InvasoraFM | 5 | AltaFarra | Radio1_2.wav | Ident1.wav · 4,80 s |
| GordilcarFM | 5 | Anna Yvette · Red Line [NCS Release] | Radio2_4.wav | Ident2.wav · 4,81 s |

El script `python Tools/prepare_audio.py --pk12-only` prepara Red Line desde la carpeta Radio1/Radio2. Las ganancias individuales de estos temas aproximan un nivel integrado de −23 LUFS antes del control de volumen de la emisora.

**Al abrir el juego**, SupremaFM comienza con *fakemink + feng type beat see ya* desde el principio. El vídeo de demostración de Turnpike emplea la selección musical solicitada para ese montaje y abre con *Lie to me* de Luca Maxim.

**Al cambiar de emisora**, se elige una canción de su biblioteca que sea distinta de la última escuchada en ella. Se entra entre el 8 % y el 72 % de la canción, con un fundido de salida de 0,54 s y de entrada de 0,62 s. Cuando una canción se acaba de forma natural, la siguiente comienza desde el principio. La cuarta posición apaga la radio. Cada PC controla su propia emisora.

**Anunciantes.** Cada identificación suena como máximo una vez por visita. Al salir de una emisora que ha reproducido su anuncio, comienza una espera de 42 s para esa emisora. Si vuelves antes, puedes escuchar la música y la identificación queda en silencio. Salir durante la espera no la reinicia. Al cambiar de canción dentro de una emisora tampoco se repite el anuncio.

La voz entra en 0,21 s y se desvanece en los últimos 0,72 s. La música se atenúa hasta un 22 % bajo la voz y recupera el nivel durante la salida. Las ganancias por canción y anuncio están en [PKGame.cpp](../Source/PuchiKart/PKGame.cpp). Los ajustes de volumen general y de música afectan a las dos capas. El de efectos controla también los motores y la lluvia. Los valores iniciales son 100 %, 85 % y 85 %, respectivamente.

## Clima y alertas

- **Rain.wav** contiene 12 s de lluvia en bucle. Su volumen baja al pasar por los tramos cubiertos de Rocky Pass, Polvito, Turnpike, Chorros y London. No afecta a la selección de emisora.
- **Warning.wav** contiene cuatro pulsos en 0,5 s. El aviso se dirige al jugador amenazado. Si los dos pilotos comparten pantalla, se oye en la salida común. La simulación evita repetir el mismo aviso y separa los de amenazas simultáneas al menos 0,57 s por piloto. Un impacto a quemarropa puede llegar sin tiempo de aviso.

Ambos efectos se generaron con [weather_audio.py](../Tools/weather_audio.py).

## Golpes

`ItemHit.wav` contiene 54 400 muestras, exactamente 1,700 segundos. Se eliminaron 0,454469 segundos iniciales sin impacto audible de la grabación suministrada y se suavizaron los 35 ms finales. El golpe conserva el tono original. Solo se reproduce cuando el jugador local es autor o víctima de un impacto confirmado de objeto. Una ventana de 250 ms evita duplicados cuando una explosión alcanza varios coches a la vez.

Los roces de carrocerías usan `Hit.wav`. El resto de pilotos puede oír el roce de cerca. El sonido especial del objeto queda fuera de ese cálculo de distancia.

## Prueba en Unreal 5.6.1

1. Abre el juego en el taller. Comprueba que arranca *see ya* desde el comienzo, que la identificación de SupremaFM se distingue y que la música recupera su nivel al terminar la voz.
2. Avanza a InvasoraFM y vuelve enseguida a SupremaFM. Debe sonar otro tema sin repetir el anuncio. Sal de SupremaFM y espera al menos 42 s. Al regresar debe oírse la identificación una sola vez. Deja que una canción termine para comprobar que la siguiente empieza sin anuncio.
3. Ajusta los volúmenes desde F2. Comprueba los extremos de cada control. Baja el de música a cero para aislar la lluvia y los motores. Cruza un túnel de Polvito y compara con el exterior.
4. En solitario, desde F3, prueba un ataque acertado, uno fallido y un roce lateral. El golpe especial debe sonar al acertar o recibir un impacto de objeto. En una partida de dos jugadores lanza una Torta de Hígado desde el segundo puesto para comprobar el aviso en la PC del líder.

La [prueba de radio](../Tests/Input/RadioTests.cpp) cubre la selección y las esperas. La mezcla final y la reproducción tras importar en Unreal quedan pendientes de escucha. Los WAV ya vienen preparados. Para regenerar los anuncios y completar las nuevas pistas de V6 con los originales, conserva Radio1/Default, Radio1/Radio1, Radio1/Radio2 y Radio1/Anunciantes junto al proyecto. Ejecuta `python Tools/prepare_audio.py --v6-only` desde PuchiKart con NumPy y FFmpeg disponibles.
