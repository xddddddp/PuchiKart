# Online privado con Epic Online Services

En el mundo libre abre el menú con E o Triángulo / Y. Elige **Crear sala online** o **Entrar con invitación**. Desde el taller, pulsar **O** para crear una sala de Internet. EOS identifica este dispositivo mediante Connect Device ID. Al terminar de crear la sala, el juego copia automáticamente su código al portapapeles. Compartirlo únicamente con los invitados. Pulsar **C** para copiarlo de nuevo.

El invitado copia el código completo **PK13.** y pulsa **J** en el taller. La sala de espera muestra ocho plazas, piloto, vehículo y confirmación. **Espacio / Start** marca **Listo** desde cualquier fila. También sirve **Intro / A** en la última fila. **Esc / B** cancela la confirmación. Si se modifica el circuito, todos deben confirmar de nuevo. Cada piloto puede cambiar su selección y volver a marcar **Listo**. El anfitrión también confirma y, cuando todos están listos y hay al menos un invitado, pulsa **Iniciar carrera**. La IA cubre las plazas vacías.

Entre las cuatro pruebas del Gran Premio, la sala conserva las plazas y el anfitrión distribuye la tabla de puntos. Cada intermedio dura al menos ocho segundos y se espera a que todos carguen antes de reanudar. La sala vuelve a admitir jugadores al finalizar la cuarta manga.

En carrera libre, al llegar a resultados se mantienen las conexiones. Pulsar **Intro / A** vuelve a la sala una vez sincronizado el último paso de la carrera. También se vuelve automáticamente tras diez segundos. El código, el anfitrión y las plazas se conservan. Las confirmaciones y las entradas de conducción se reinician. Se puede cambiar de circuito e invitar a más personas entre carreras.

**Esc / B** sin estar listo abandona la sala. Durante una carrera hay que mantener **Esc / Start** 1,5 segundos para salir. La IA sustituye a los invitados que abandonan la carrera. Si el anfitrión sale, la sala se cierra.

En Windows también se puede usar Crear_online.cmd y Unirse_online.cmd. El segundo lee el código del portapapeles. Las versiones de juego y recursos deben coincidir en todas las computadoras.

La sala de EOS usa InviteOnly y no se anuncia en búsquedas. El código contiene la identidad del anfitrión y un nombre de socket aleatorio de 128 bits, generado de nuevo para cada sala. Quien conoce el código puede pedir entrada mientras haya plazas. El anfitrión registra únicamente a los jugadores admitidos. No hay navegador público de salas ni integración con amigos de Epic. No se necesita iniciar sesión con una cuenta de Epic para este modo.

EOS proporciona identificación, registro de la sesión y transporte P2P fiable y ordenado. El anfitrión coordina los comandos y todas las máquinas ejecutan la simulación existente. EOS intenta conectar directamente y permite relay cuando hace falta. El argumento -PKForceRelay fuerza retransmisión para pruebas. No hay servidor dedicado ni migración de anfitrión. Al salir el anfitrión, termina la conexión. Las sanciones de EOS están habilitadas en la sesión y se comprueba el resultado individual del registro.

La configuración de cliente está en Config/DefaultOnline.ini. No se incluye en Git. Config/DefaultOnline.example.ini indica los campos. El cliente debe exigir usuario autenticado y permitir Sessions createSession y managePlayers. Las credenciales del cliente se incluyen en las entregas de prueba, por lo que sus permisos deben permanecer limitados al juego. Este archivo no es una credencial de administración del portal.

La identidad de dispositivo es local. Probar con dos ventanas del mismo usuario puede producir la misma identidad. Para comprobar una partida real entre jugadores, usar dos computadoras con identidades distintas. La desaparición de esa identidad puede perder la asociación con ese jugador, porque esta versión no incluye vinculación de cuentas ni progreso en la nube.

La misma sesión privada de EOS abarca todas las carreras. El anfitrión inicia la sesión de EOS una vez y bloquea la admisión de enlaces nuevos durante cada carrera. Al volver a la sala permite otra vez el registro de invitados. El juego sigue atendiendo los mensajes de red en la pantalla de resultados. Espera los acuses de los participantes conectados hasta 30 segundos para que un cliente desincronizado no deje al resto atrapado en resultados.

Las [pruebas locales de PK13](../Tests/Net/LEEME.md) cubren TCP y un transporte ordenado simulado con fragmentación y envíos pendientes. El ensayo opcional EOSSmoke usa dos dispositivos y dos carreras breves. Queda pendiente ejecutarlo contra el servicio real, compilar en Unreal y verificar dos carreras consecutivas entre dos computadoras. Las comprobaciones anteriores de la DLL y creación de sala corresponden a PK9.
