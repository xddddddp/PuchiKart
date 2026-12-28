# Puchi Kart · Copa de medianoche

**V5 para Windows x64 y Unreal Engine 5.6.1.** Elige entre 20 pilotos, siete vehículos y siete circuitos nocturnos. Cada carrera reúne a ocho pilotos a 150 cc. La IA ocupa las plazas libres.

Al final de la fila de pilotos están Harry, Tori y **emanem**. Este último destaca por su agarre y peso. Harry destaca en velocidad y agarre, y Tori en aceleración y miniturbo. Para probar las combinaciones de la V5 original, elige a **Nermal con Vórtice** o a Jenny con Jon Speed. Elige **Meteoro** en carrera libre para ver la pista nueva. En **Polvito** y **Rocky Pass** hay niebla, lluvia y rocío detrás de las ruedas. Los barriles con «?» sortean once objetos, entre ellos la Torta de Hígado y Viagra.

## Primera ejecución

Este repositorio contiene el proyecto fuente. En la PC con Unreal, extrae la carpeta completa, cierra el editor y ejecuta **Preparar_y_jugar.cmd**. Hace falta Visual Studio 2022 con desarrollo de juegos con C++, MSVC y el SDK de Windows. El lanzador verifica los archivos, compila el módulo y prepara texturas, ocho materiales, siete sondas HDR y 36 sonidos. Espera a que se abra el taller.

Si en una instalación anterior apareció el error **C4458** por el nombre compartido `Fps`, la V5 separa la frecuencia de la animación y el contador de rendimiento. Prepara la V5 en una carpeta nueva para que se reconstruyan el módulo y los materiales.

| Para jugar | Abre |
|---|---|
| Una carrera o un Gran Premio | `Preparar_y_jugar.cmd` |
| Crear una sala TCP para 2 a 8 jugadores | `Crear_partida.cmd` |
| Entrar con la IPv4 del anfitrión | `Unirse.cmd` |
| Dos jugadores en pantalla dividida | `Local_2P.cmd` |
| Una vuelta de Nermal en Vórtice por Meteoro | `Probar_Meteoro.cmd` |
| Una vuelta de Jenny en Jon Speed por Polvito | `Probar_Polvito.cmd` |
| Probar Cañón con conducción automática | `Probar_en_UE.cmd` |
| Generar la distribución de Windows | `Empaquetar.cmd` |

Para jugar por Internet hace falta que la dirección del anfitrión sea accesible para todos. Usa una red privada de confianza o una VPN compartida. La conexión es directa por TCP 7777 y carece de autenticación y cifrado propios.

**Pruebas de la V5.** Con Harry, Tori y emanem se comprobaron 140 combinaciones de piloto y vehículo en el simulador. En la versión original pasaron [714 carreras del simulador C++](Tests/Sim/Resultados.txt) con las 119 combinaciones de piloto y vehículo en cada pista, además de los [ensayos TCP en una sola PC](Tests/Net/LEEME.md). Quedan por validar en Unreal la compilación y el empaquetado, la imagen, el sonido, el mando físico y las partidas entre equipos.

[Guía y controles](LEEME.md) · [Circuitos](Informes/Circuitos.md) · [Poses de conducción](Tools/Models/Referencia-poses.jpg) · [Audio](Informes/Audio.md) · [Recursos](Informes/Recursos.md) · [Pruebas de carrera](Tests/Sim/Resultados.txt)
