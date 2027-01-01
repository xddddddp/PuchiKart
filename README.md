# Puchi Kart · Copa de medianoche

**PK13 para Windows x64 y Unreal Engine 5.6.1.** Hay 23 pilotos, nueve vehículos y doce circuitos nocturnos. Cada carrera reúne a ocho pilotos a 150 cc. La IA ocupa las plazas libres.

![London bajo la lluvia](Media/London-PK13.jpg)

*Vista externa de la pista. La imagen ilustra el entorno y la iluminación.*

## Primeros pasos

Al iniciar apareces en el **mundo libre**, una explanada nocturna con seis isletas. Pulsa **Triángulo / Y / E** para abrir el menú. Desde allí puedes jugar un Gran Premio, correr una pista, crear una sala, usar una invitación, configurar el juego o elegir pantalla dividida.

- **Gran Premio online.** El anfitrión selecciona Gran Premio en Modo y cambia la Copa en la cuarta fila. Medianoche recorre Chavoltepec, Castillo, Rocky Pass y Cañón. Horizonte une London, Turnpike, Chorros y Kalimari Desert. Todos confirman con Espacio o Start. El anfitrión reparte los puntos y mantiene la sala durante las cuatro carreras.
- **Emotes en carrera.** Pulsa tres veces Triángulo o Y. Con teclado usa T. Mantén el botón del mando para ver la parte trasera. La espera de tres segundos empieza al terminar la risa.
- **London.** Dos puentes, lluvia y colisiones ajustadas a la geometría urbana. Los karts dejan agua en el pavimento mojado. El miniturbo pasa de rojo a morado al completar la carga.
- **Meta.** Se alternan cuatro bailes. Bala se ve un 10 % más pequeña y mantiene sus dimensiones físicas.

Consulta [la guía de PK13](Informes/PK13.md), [las mejoras de PK12](Informes/PK12.md), [los controles](LEEME.md) y [las salas de espera](Informes/Online.md).

## Primera ejecución

El repositorio contiene el proyecto fuente. Para jugar por Internet conserva la configuración privada del producto EOS. Si aún no tienes `Config/DefaultOnline.ini`, arrastra la carpeta de la distribución PK9 sobre `Preparar_online_PK13.cmd` antes de compilar. El asistente comprueba los campos y conserva la configuración local existente. El archivo de credenciales se excluye del ZIP fuente y de Git.

Extrae la carpeta completa en la PC con Unreal, cierra el editor y ejecuta **Preparar_y_jugar.cmd**. Necesitas Visual Studio 2022 con desarrollo de juegos con C++, MSVC y el SDK de Windows. El lanzador verifica los archivos, compila el módulo y prepara texturas, ocho materiales, doce sondas HDR y 44 sonidos. Espera a que se abra el mundo libre.

| Para jugar | Abre |
|---|---|
| Una carrera o un Gran Premio | `Preparar_y_jugar.cmd` |
| Crear una sala privada por Internet con EOS | `Crear_online.cmd` |
| Entrar con el código de sala copiado | `Unirse_online.cmd` |
| Crear una sala TCP para 2 a 8 jugadores | `Crear_partida.cmd` |
| Entrar con la IPv4 del anfitrión | `Unirse.cmd` |
| Dos jugadores en pantalla dividida | `Local_2P.cmd` |
| Una vuelta a London | `Probar_London.cmd` |
| Tres vueltas de Kalimari con tren | `Probar_Kalimari.cmd` |
| Tres vueltas de Chorros con tráfico y derrumbe | `Probar_Chorros.cmd` |
| Una vuelta de Tung Tung Tung Sahur en Bala por Turnpike | `Probar_Turnpike.cmd` |
| Una vuelta de emanem en Hot Rod por Banshee Boardwalk | `Probar_Banshee.cmd` |
| Una vuelta de Nermal en Vórtice por Meteoro | `Probar_Meteoro.cmd` |
| Una vuelta de Jenny en Jon Speed por Polvito | `Probar_Polvito.cmd` |
| Probar Cañón con conducción automática | `Probar_en_UE.cmd` |
| Generar la distribución de Windows | `Empaquetar.cmd` |

Las salas de Internet usan EOS y códigos de invitación `PK13`. Todos los participantes deben usar esta misma versión del proyecto. El modo LAN por TCP 7777 permanece disponible para una red de confianza o una VPN compartida.

## Verificación

Pasaron [144 carreras completas del simulador y tres vueltas de referencia](Tests/Sim/Resultados.txt), [pruebas de terreno](Tests/Sim/Terrenos.txt), [15 recorridos del muelle](Tests/Sim/Muelle.txt) y [ensayos locales de la sala](Tests/Net/LEEME.md). El código de esta revisión se ha probado fuera del motor. Falta compilar en UE 5.6.1, comprobar la cámara dentro del juego y verificar una sesión real de EOS entre dos PC.

[Guía de diagnóstico](LEEME.md) · [Poses de conducción](Tools/Models/Referencia-poses.jpg) · [Recursos](Informes/Recursos.md)
