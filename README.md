# Puchi Kart · Copa de medianoche

**PK11 para Windows x64 y Unreal Engine 5.6.1.** Hay 23 pilotos, nueve vehículos y diez circuitos nocturnos. Cada carrera reúne a ocho pilotos a 150 cc. La IA ocupa las plazas libres.

![Chorros a la altura de Tadisa](Media/Chorros-PK11.jpg)

*Vista previa del modelo fuera de Unreal. El tráfico y la iluminación de esta imagen son ilustrativos.*

## Cambios de PK11

- En las curvas de mayor riesgo hay rieles. En los demás bordes de la ruta principal, la contención permite seguir avanzando tras un roce. Se conservan los saltos naturales y los accesos a rutas alternativas. Se quitaron cuatro rampas añadidas en PK10.
- Todos los vehículos recuperan el agarre antes sobre mojado. En [Terrenos](Informes/Terrenos.md) se indican las entradas al muelle de Polvito, al puente de Chavoltepec y al carril de Órbita.
- **Chorros** tiene tres carriles, lluvia, tráfico en ambos sentidos y conos. En la segunda vuelta cae una roca a la derecha junto a Tadisa. Permanece durante la tercera. Si la rozas, te aparta sin aturdimiento ni pérdida de marcha.
- La gorra de Ramón, la varita y la piña lanzada mantienen su rumbo en las curvas. **Cuatro caras** ayuda a remontar desde la segunda mitad del pelotón.
- En la [sala de espera](Informes/Online.md), pulsa **Espacio o Start** para marcarte listo. El anfitrión inicia la carrera cuando todos confirmen. En resultados, **Intro o A** vuelve a la misma sala.

Consulta las [mediciones y límites de las pruebas](Informes/PK11.md) y los [controles](LEEME.md). Los vídeos de la carpeta Media son de versiones anteriores.

## Primera ejecución

El repositorio contiene el proyecto fuente. Para jugar por Internet conserva la configuración privada del producto EOS. Si aún no tienes `Config/DefaultOnline.ini`, arrastra la carpeta de la distribución PK9 sobre `Preparar_online_PK11.cmd` antes de compilar. El asistente comprueba los campos y conserva la configuración local existente. El archivo de credenciales se excluye del ZIP fuente y de Git.

Extrae la carpeta completa en la PC con Unreal, cierra el editor y ejecuta **Preparar_y_jugar.cmd**. Necesitas Visual Studio 2022 con desarrollo de juegos con C++, MSVC y el SDK de Windows. El lanzador verifica los archivos, compila el módulo y prepara texturas, ocho materiales, diez sondas HDR y 42 sonidos. Espera a que se abra el taller.

| Para jugar | Abre |
|---|---|
| Una carrera o un Gran Premio | `Preparar_y_jugar.cmd` |
| Crear una sala privada por Internet con EOS | `Crear_online.cmd` |
| Entrar con el código de sala copiado | `Unirse_online.cmd` |
| Crear una sala TCP para 2 a 8 jugadores | `Crear_partida.cmd` |
| Entrar con la IPv4 del anfitrión | `Unirse.cmd` |
| Dos jugadores en pantalla dividida | `Local_2P.cmd` |
| Tres vueltas de Chorros con tráfico y derrumbe | `Probar_Chorros.cmd` |
| Una vuelta de Tung Tung Tung Sahur en Bala por Turnpike | `Probar_Turnpike.cmd` |
| Una vuelta de emanem en Hot Rod por Banshee Boardwalk | `Probar_Banshee.cmd` |
| Una vuelta de Nermal en Vórtice por Meteoro | `Probar_Meteoro.cmd` |
| Una vuelta de Jenny en Jon Speed por Polvito | `Probar_Polvito.cmd` |
| Probar Cañón con conducción automática | `Probar_en_UE.cmd` |
| Generar la distribución de Windows | `Empaquetar.cmd` |

Las salas de Internet usan EOS y códigos de invitación `PK11`. Todos los participantes deben usar esta misma versión del proyecto. El modo LAN por TCP 7777 permanece disponible para una red de confianza o una VPN compartida.

## Verificación

Pasaron [120 carreras completas del simulador y tres vueltas de referencia](Tests/Sim/Resultados.txt), [pruebas de terreno](Tests/Sim/Terrenos.txt), [15 recorridos del muelle](Tests/Sim/Muelle.txt) y [ensayos locales de la sala](Tests/Net/LEEME.md). El código de esta revisión se ha probado fuera del motor. Falta compilar en UE 5.6.1, comprobar la cámara dentro del juego y verificar una sesión real de EOS entre dos PC.

[Guía de diagnóstico](LEEME.md) · [Poses de conducción](Tools/Models/Referencia-poses.jpg) · [Recursos](Informes/Recursos.md)
