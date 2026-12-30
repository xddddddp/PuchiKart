# Puchi Kart · Copa de medianoche

**PK10 para Windows x64 y Unreal Engine 5.6.1.** Hay 23 pilotos, nueve vehículos y nueve circuitos nocturnos. Cada carrera reúne a ocho pilotos a 150 cc. La IA ocupa las plazas libres.

[Ver Cañón y lluvia · MP4 de 60 s](Media/Canon-lluvia-PK10.mp4) · [Pruebas y mediciones](Informes/PK10.md). El vídeo reconstruye las trayectorias del simulador C++ fuera de Unreal.

## Cambios de PK10

- Cañón queda sin barandillas de contención. El lado abierto permite caer. El pie de roca de la ladera izquierda y las paredes de la galería de Rocky Pass tienen contacto lateral.
- En Polvito, Rocky Pass y Turnpike cuesta un poco más cerrar la curva a alta velocidad y el giro tarda más en disiparse. Bajo techo se recupera el agarre gradualmente.
- El acelerador mantiene el empuje al derrapar. La dirección controla la trayectoria incluso si te alejas de la calzada. Al soltar el derrape con carga obtienes un miniturbo.
- Hay [rutas y terrenos nuevos en los nueve mapas](Informes/Terrenos.md). Para tomar el muelle de Polvito entra por la izquierda desde el metro 868, alinea el kart antes del primer hueco y prepara la salida a la derecha antes del tercero.
- En la [sala de espera](Informes/Online.md), pulsa **Espacio o Start** para marcarte listo. El anfitrión inicia la carrera al reunir las confirmaciones. En resultados, **Intro o A** vuelve a la misma sala. También se vuelve automáticamente tras diez segundos, una vez sincronizada la carrera.
- Se conservan los 23 pilotos de PK9, incluidos Subaru y Bart, y sus nueve vehículos, incluida la Bullet Bike. PK9 y PK10 usan protocolos de red diferentes.

Consulta la [guía de física y validación](Informes/PK10.md) y los [controles](LEEME.md). La demostración Turnpike-V6 en la carpeta Media corresponde a una entrega anterior.

## Primera ejecución

El repositorio contiene el proyecto fuente. Para jugar por Internet conserva la configuración privada del producto EOS. Si aún no tienes `Config/DefaultOnline.ini`, arrastra la carpeta de la distribución PK9 sobre `Preparar_online_PK10.cmd` antes de compilar. El asistente comprueba los campos y conserva la configuración local existente. El archivo de credenciales se excluye del ZIP fuente y de Git.

Extrae la carpeta completa en la PC con Unreal, cierra el editor y ejecuta **Preparar_y_jugar.cmd**. Necesitas Visual Studio 2022 con desarrollo de juegos con C++, MSVC y el SDK de Windows. El lanzador verifica los archivos, compila el módulo y prepara texturas, ocho materiales, nueve sondas HDR y 42 sonidos. Espera a que se abra el taller.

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

Las salas de Internet usan EOS y códigos de invitación `PK10`. Todos los participantes deben usar esta misma versión del proyecto. El modo LAN por TCP 7777 permanece disponible para una red de confianza o una VPN compartida.

## Verificación

Pasaron [108 carreras completas del simulador y tres vueltas de referencia](Tests/Sim/Resultados.txt), [pruebas de terreno](Tests/Sim/Terrenos.txt), [15 recorridos del muelle](Tests/Sim/Muelle.txt) y [ensayos locales de la sala](Tests/Net/LEEME.md). El código de esta revisión se ha probado fuera del motor. Falta compilar en UE 5.6.1, comprobar la cámara dentro del juego y verificar una sesión real de EOS entre dos PC.

[Guía de diagnóstico](LEEME.md) · [Poses de conducción](Tools/Models/Referencia-poses.jpg) · [Recursos](Informes/Recursos.md)
