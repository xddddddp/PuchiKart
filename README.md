# Puchi Kart · Copa de medianoche

**V4 para Windows x64 y Unreal Engine 5.6.1.** Seis circuitos nocturnos, quince pilotos, cinco vehículos y ocho plazas por carrera a 150 cc. La IA ocupa los puestos libres.

## Primera ejecución

Descarga el proyecto completo en una carpeta nueva y cierra el editor. Ejecuta **Preparar_y_jugar.cmd**. Necesitas Unreal y la carga de desarrollo de juegos con C++ de Visual Studio 2022. El primer arranque verifica 219 archivos de juego, compila el módulo e importa los materiales, las seis sondas HDR y 34 sonidos. Espera hasta que se abra el taller.

| Para jugar | Abre |
|---|---|
| Una carrera o un Gran Premio | `Preparar_y_jugar.cmd` |
| Crear una sala TCP para 2 a 8 jugadores | `Crear_partida.cmd` |
| Entrar con la IPv4 del anfitrión | `Unirse.cmd` |
| Dos jugadores en pantalla dividida | `Local_2P.cmd` |
| Probar Cañón con conducción automática | `Probar_en_UE.cmd` |
| Generar la distribución de Windows | `Empaquetar.cmd` |

Para jugar por Internet hace falta que la dirección del anfitrión sea accesible para todos. Usa una red privada de confianza o una VPN compartida. La conexión es directa por TCP 7777 y carece de autenticación y cifrado propios.

**Estado de las pruebas.** Pasaron 612 carreras del simulador, las [pruebas TCP en una PC](Tests/Net/LEEME.md) y las comprobaciones de geometría y recursos. La compilación en Unreal, la presentación gráfica, el mando físico y la partida entre equipos siguen pendientes de comprobar.

[Guía y controles](LEEME.md) · [Circuitos](Informes/Circuitos.md) · [Poses de los 15 pilotos](Tools/Models/Referencia-poses.jpg) · [Audio](Informes/Audio.md) · [Recursos](Informes/Recursos.md) · [Pruebas de carrera](Tests/Sim/Resultados.txt)
