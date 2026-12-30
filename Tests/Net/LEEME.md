# Multijugador TCP en Windows

Las pruebas usan sockets TCP reales en la interfaz local `127.0.0.1`. Las instancias del juego comparten un proceso de prueba y cada una ejecuta su propia simulación. La opción de compilación `PK_LOOPBACK_TEST` restringe la escucha al propio equipo durante estos ensayos.

## Repetir el ensayo

Desde la carpeta PuchiKart en Windows, con Zig 0.13.0 y C++17

```powershell
zig c++ -std=c++17 -O2 -fno-exceptions -fno-rtti -DPK_LOOPBACK_TEST Source/PuchiKart/Sim/Race.cpp Source/PuchiKart/Sim/Network.cpp Tests/Net/NetTests.cpp -lws2_32 -o NetTests.exe
.\NetTests.exe Content/Puchi/Tracks
```

## Resultados

| Escenario | Resultado |
|---|---|
| Chavoltepec, dos participantes | Ambos completaron la misma carrera y recibieron 2.878 pasos de red. |
| Turnpike, ocho participantes | Siete terminaron conectados tras la salida de un invitado. La IA completó su carrera. Las siete réplicas recibieron 5.409 pasos en el ensayo registrado. |
| Pantalla de espera | El inicio esperó a que cargara el último participante. Una conexión inactiva se retiró de la sala y pudo volver a entrar antes del inicio. |
| Fallos | Pasaron los controles de dirección y puerto, el vencimiento del tiempo de carga, la sustitución por IA, el límite de pasos acumulados y la salida del anfitrión. |

Estas pruebas corresponden a la V6 con protocolo 9. El anfitrión usa a Bart Simpson. El catálogo incluye Subaru y Bullet Bike. La prueba de Turnpike dirige los mandos simulados hacia huecos entre los carriles de tráfico. Se compararon los modelos, las distancias, los desplazamientos laterales y la reaparición de los conos. Se verificaron los límites de mapa, piloto y vehículo y se aplicaron los modificadores de cada piloto a una base de prueba común. Todas las PC deben usar el mismo protocolo.

Cada cliente comparó la máscara y todas las entradas de todos los pasos con las del anfitrión. Al terminar coincidieron posición, tiempo, distancia, desplazamiento lateral, monedas, inventario, suspensión, rebufo, marcha, aturdimiento y estado de los pilotos. El número total de pasos puede variar entre ensayos según el instante en que se reciben los comandos. La igualdad se exige entre todos los participantes de una misma partida.

## Integración

- El anfitrión reparte la semilla, pista, pilotos y vehículos. Cada participante indica cuándo ha cargado. La simulación empieza al estar todos listos.
- Se reciben entradas de los mandos y el anfitrión decide la secuencia de comandos cuantizados a 60 Hz. Todos, incluido el anfitrión, consumen las mismas entradas en dos pasos de física a 120 Hz. Las pulsaciones rápidas se conservan hasta el siguiente paso de red.
- Los sockets funcionan sin bloquear el hilo de juego, con TCP_NODELAY, mensajes de tamaño acotado y cola de hasta 300 pasos recibidos. Al perder un invitado, su vehículo pasa a la IA. La salida del anfitrión finaliza la conexión. No se admite entrar a mitad de carrera.
- El tiempo máximo de inactividad es de 10 s, con hasta 120 s para cargar. El anfitrión espera hasta 45 s a los jugadores rezagados después de la primera llegada humana.

Usar la misma versión del juego y de los recursos en todas las PC y una red local de confianza. Este modo utiliza IPv4 directa sin autenticación, cifrado, retransmisión externa ni migración de anfitrión. No abrir el puerto a Internet. Queda pendiente probar en varias PC con UE 5.6.1, hardware distinto y retardos reales de red.
