# Online privado con Epic Online Services

Desde el taller, pulsar **O** para crear una sala de Internet. EOS identifica este dispositivo mediante Connect Device ID. Al terminar de crear la sala, el juego copia automáticamente su código al portapapeles. Compartirlo únicamente con los invitados. Pulsar **C** para copiarlo de nuevo.

El invitado copia el código completo y pulsa **J** en el taller. El anfitrión espera a que aparezcan los jugadores y pulsa Espacio para empezar. Hay ocho plazas y los puestos vacíos los ocupa la IA. No se admiten incorporaciones después de empezar. Esc permite salir. Al volver al taller se cierra la sala y hay que crear otra para la siguiente partida.

En Windows también se puede usar Crear_online.cmd y Unirse_online.cmd. El segundo lee el código del portapapeles. Las versiones de juego y recursos deben coincidir en todas las computadoras.

La sala de EOS usa InviteOnly y no se anuncia en búsquedas. El código contiene la identidad del anfitrión y un nombre de socket aleatorio de 128 bits, generado de nuevo para cada sala. Quien conoce el código puede pedir entrada mientras haya plazas. El anfitrión registra únicamente a los jugadores admitidos. No hay navegador público de salas ni integración con amigos de Epic. No se necesita iniciar sesión con una cuenta de Epic para este modo.

EOS proporciona identificación, registro de la sesión y transporte P2P fiable y ordenado. El anfitrión coordina los comandos y todas las máquinas ejecutan la simulación existente. EOS intenta conectar directamente y permite relay cuando hace falta. El argumento -PKForceRelay fuerza retransmisión para pruebas. No hay servidor dedicado ni migración de anfitrión. Al salir el anfitrión, termina la conexión. Las sanciones de EOS están habilitadas en la sesión y se comprueba el resultado individual del registro.

La configuración de cliente está en Config/DefaultOnline.ini. No se incluye en Git. Config/DefaultOnline.example.ini indica los campos. El cliente debe exigir usuario autenticado y permitir Sessions createSession y managePlayers. Las credenciales del cliente se incluyen en las entregas de prueba, por lo que sus permisos deben permanecer limitados al juego. Este archivo no es una credencial de administración del portal.

La identidad de dispositivo es local. Probar con dos ventanas del mismo usuario puede producir la misma identidad. Para comprobar una partida real entre jugadores, usar dos computadoras con identidades distintas. La desaparición de esa identidad puede perder la asociación con ese jugador, porque esta versión no incluye vinculación de cuentas ni progreso en la nube.

La compilación del editor, las pruebas TCP y las pruebas del transporte ordenado se verifican en Windows. EOSSmoke permite probar autenticación, creación de sala y registro del anfitrión contra el servicio real. La prueba de transporte simula fragmentación, envíos pendientes y desconexiones con dos y ocho participantes. Se verificó que el ejecutable empaquetado crea una sala de EOS cargando las DLL de su propia carpeta. La carrera real entre dos computadoras por Internet sigue pendiente de prueba.
