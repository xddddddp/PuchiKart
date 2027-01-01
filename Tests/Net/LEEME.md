# Pruebas de sala PK13 en Windows

NetTests ejecuta simulaciones independientes con sockets TCP reales en un proceso. LoopbackRoom utiliza dos procesos de Windows y TransportTests simula un transporte de bytes ordenado. La opción `PK_LOOPBACK_TEST` restringe la escucha de las pruebas a `127.0.0.1`.

## Repetir el ensayo

Desde la carpeta PuchiKart en Windows, con Zig 0.13.0 y C++17

```powershell
zig c++ -std=c++17 -O2 -fno-exceptions -fno-rtti -DPK_LOOPBACK_TEST Source/PuchiKart/Sim/Race.cpp Source/PuchiKart/Sim/Network.cpp Tests/Net/NetTests.cpp -lws2_32 -o NetTests.exe
.\NetTests.exe Content/Puchi/Tracks
zig c++ -std=c++17 -O2 -fno-exceptions -fno-rtti -DPK_LOOPBACK_TEST Source/PuchiKart/Sim/Network.cpp Tests/Net/TransportTests.cpp -lws2_32 -o TransportTests.exe
.\TransportTests.exe
zig c++ -std=c++17 -O2 -fno-exceptions -fno-rtti -DPK_LOOPBACK_TEST Source/PuchiKart/Sim/Network.cpp Tests/Net/LoopbackRoom.cpp -lws2_32 -o LoopbackRoom.exe
$server = Start-Process .\LoopbackRoom.exe -ArgumentList 'host','48837' -WindowStyle Hidden -PassThru
Start-Sleep -Milliseconds 300
.\LoopbackRoom.exe join 48837
$guestExit = $LASTEXITCODE
$server.WaitForExit()
if ($server.ExitCode -ne 0 -or $guestExit -ne 0) { throw 'Fallo en la sala' }
```

## Resultados

| Escenario | Resultado |
|---|---|
| Chavoltepec, dos participantes | Ambos completaron la misma carrera. Se abrió la siguiente sala con el mismo anfitrión y puerto. |
| Turnpike, ocho participantes | Siete terminaron conectados tras la salida de un invitado. La IA completó su carrera. Entró otro invitado al volver a la sala. |
| London, ocho participantes | Tres vueltas con lluvia y resultados iguales tras la salida de un participante. |
| Kalimari, ocho participantes | Tres vueltas con tren, salida de un participante y resultados iguales en los siete clientes restantes. |
| Chorros, ocho participantes | Tres vueltas con tráfico bidireccional y derrumbe sincronizado, sustitución por IA y reapertura de la sala. |
| Dos procesos de Windows | Anfitrión e invitado completaron dos series de 180 pasos, con dos circuitos, sin cambiar de conexión ni de asiento. |
| Transporte simulado con dos y ocho pilotos | Pasaron la cancelación, el descarte de confirmaciones antiguas al cambiar de circuito, los envíos fragmentados, el retraso del último invitado, la espera de 40 segundos en sala y una segunda carrera sin controles residuales. |
| Pantalla de espera | El inicio esperó a que cargara el último participante. Una conexión inactiva se retiró de la sala y pudo volver a entrar antes del inicio. |
| Fallos | Pasaron los controles de dirección y puerto, el vencimiento del tiempo de carga, la sustitución por IA, el límite de pasos acumulados y la salida del anfitrión. |

El protocolo 13 requiere la misma compilación y los mismos recursos en todos los equipos. En las pruebas TCP de carrera un controlador automático ajusta las entradas según el rumbo del kart y la siguiente curva. Se comprueba la igualdad de posición XYZ, orientación, altura de suelo, velocidad vertical, contacto con el terreno y estado del tráfico entre todas las réplicas.

Cada cliente comparó la máscara y todas las entradas de todos los pasos con las del anfitrión. Al terminar coincidieron posición, tiempo, distancia, desplazamiento lateral, monedas, inventario, suspensión, velocidad, humedad de los neumáticos, rebufo, marcha, aturdimiento y estado de los pilotos. El número total de pasos puede variar entre ensayos según el instante en que se reciben los comandos. La igualdad se exige entre todos los participantes de una misma partida.

## Integración

- El anfitrión publica la pista y las selecciones. Todos deben marcar **Listo** y solo el anfitrión inicia la carrera. Después se reparte la semilla y cada participante indica cuándo ha cargado el circuito.
- Se reciben entradas de los mandos y el anfitrión decide la secuencia de comandos cuantizados a 60 Hz. Todos, incluido el anfitrión, consumen las mismas entradas en dos pasos de física a 120 Hz. Las pulsaciones rápidas se conservan hasta el siguiente paso de red.
- Los sockets funcionan sin bloquear el hilo de juego, con TCP_NODELAY, mensajes de tamaño acotado y cola de hasta 300 pasos recibidos. Al perder un invitado, su vehículo pasa a la IA. La salida del anfitrión finaliza la conexión. No se admite entrar a mitad de carrera.
- El tiempo máximo sin mensajes es de 10 s en TCP y 30 s en transporte externo, con hasta 120 s para cargar. Cada participante confirma los resultados al consumir el último paso. El anfitrión reabre la sala cuando todos los presentes confirman o tras 30 s. Durante los resultados y en espera se mantienen los mensajes periódicos.

La opción LAN utiliza IPv4 directa sin autenticación, cifrado ni migración de anfitrión. Reservarla para una red de confianza. La opción [EOS](../../Informes/Online.md) se verifica por separado con dos identidades. EOSSmoke usa el mismo ejercicio de dos mangas que LoopbackRoom. Queda pendiente la comprobación de EOS y de la interfaz con Unreal 5.6.1 en dos PC.
