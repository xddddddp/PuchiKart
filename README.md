# Puchi Kart · Copa de medianoche

**V6 para Windows x64 y Unreal Engine 5.6.1.** Hay 23 pilotos, nueve vehículos y nueve circuitos nocturnos. Cada carrera reúne a ocho pilotos a 150 cc. La IA ocupa las plazas libres.

[![Sahur en Bala con la parrilla de salida de Turnpike bajo la lluvia](Media/Turnpike-V6.jpg)](Media/Turnpike-V6.mp4)

[Ver la demostración de Turnpike en MP4](Media/Turnpike-V6.mp4) · [Controles y configuración](LEEME.md) · [Circuitos](Informes/Circuitos.md) · [Audio](Informes/Audio.md)

El vídeo de 64 segundos es una simulación externa a 1080p y 60 fps, con el código de carrera y los modelos del proyecto. Empieza con *Lie to me*. A los 17,7 s se ve el choque contra el tráfico y la caída a segunda. A los 24 s suena InvasoraFM con *Pq Sigues Fingiendo*. La llegada comienza a los 56,9 s. En el juego, SupremaFM abre con *fakemink + feng type beat see ya*. Las tres emisoras suman 15 canciones y tienen anuncios propios.

## Para probar los cambios

Subaru y Bart Simpson están al final de la selección de pilotos. Bart conserva el traje de Bartman del FBX proporcionado. Bullet Bike es el noveno vehículo y se elige en la fila de vehículos del taller. Incluyen retratos, dos niveles de detalle, gestos, baile y reacción al choque. Esta incorporación se probó desde Unreal y en una distribución ejecutable para Windows.


- En **Carrera libre**, elige **Turnpike** y prueba a **Tung Tung Tung Sahur** en **Bala**. La vagoneta gira antes de que su trayectoria termine de cambiar. Aprovecha el rebufo de otro piloto y sal de su línea antes de llegar al tráfico. Un choque contra un vehículo de carretera te deja parado en segunda durante dos segundos.
- Prueba **Banshee Boardwalk** con niebla densa. Cambia entre los cinco perfiles de gráficos desde **F2** o **View** en el taller. El mismo menú permite ajustar los volúmenes y reasignar controles.
- Se conservan Harry, Tori y emanem, junto con las estadísticas especiales de Nermal en Vórtice. El resto de la parrilla tiene velocidades más próximas y conserva diferencias de masa, agarre y aceleración.

## Primera ejecución

El repositorio contiene el proyecto fuente. Extrae la carpeta completa en la PC con Unreal, cierra el editor y ejecuta **Preparar_y_jugar.cmd**. Necesitas Visual Studio 2022 con desarrollo de juegos con C++, MSVC y el SDK de Windows. El lanzador verifica los archivos, compila el módulo y prepara texturas, ocho materiales, nueve sondas HDR y 42 sonidos. Espera a que se abra el taller.

| Para jugar | Abre |
|---|---|
| Una carrera o un Gran Premio | `Preparar_y_jugar.cmd` |
| Crear una sala privada por Internet con EOS | `Crear_online.cmd` |
| Entrar con el código de sala copiado | `Unirse_online.cmd` |
| Crear una sala TCP para 2 a 8 jugadores | `Crear_partida.cmd` |
| Entrar con la IPv4 del anfitrión | `Unirse.cmd` |
| Dos jugadores en pantalla dividida | `Local_2P.cmd` |
| Una vuelta de Tung Tung Tung Sahur en Bala por Turnpike | `Probar_Turnpike.cmd` |
| Una vuelta de emanem en Hot Rod por Banshee Boardwalk | `Probar_Banshee.cmd` |
| Una vuelta de Nermal en Vórtice por Meteoro | `Probar_Meteoro.cmd` |
| Una vuelta de Jenny en Jon Speed por Polvito | `Probar_Polvito.cmd` |
| Probar Cañón con conducción automática | `Probar_en_UE.cmd` |
| Generar la distribución de Windows | `Empaquetar.cmd` |

Las salas de Internet usan EOS y códigos de invitación `PK9`. Todos los participantes deben usar esta misma versión del proyecto. El modo LAN por TCP 7777 permanece disponible para una red de confianza o una VPN compartida.

## Verificación

Pasaron [918 carreras del simulador C++](Tests/Sim/Resultados.txt), con las 207 combinaciones de piloto y vehículo repartidas entre las pruebas de cada pista, y [dos ensayos TCP locales](Tests/Net/LEEME.md) de dos y ocho participantes. Se detectó un mando USB en la PC de desarrollo. La compilación del editor y la importación en Unreal 5.6.1 pasaron. Se revisaron Subaru, Bart y Bullet Bike en el taller. El paquete de Windows se compiló y se comprobó que abre, completa una vuelta y crea una sala privada de EOS. Quedan pendientes las pulsaciones con mandos físicos y las partidas entre equipos.

[Guía de diagnóstico](LEEME.md) · [Poses de conducción](Tools/Models/Referencia-poses.jpg) · [Recursos](Informes/Recursos.md)
