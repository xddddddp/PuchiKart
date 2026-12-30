# Subaru, Bart Simpson y Bullet Bike

Integración de los recursos suministrados por el usuario en el proyecto de Unreal Engine 5.6.1 para Windows. El catálogo contiene 23 pilotos, 9 vehículos y 207 combinaciones. Bart conserva su traje de Bartman. Bullet Bike utiliza el montaje completo `menu.dae` y sus texturas incluidas.

Se corrigió el enlace entre esqueleto y geometría de Subaru, se descartaron sus colores auxiliares azules y se adaptaron las poses sentadas. Los dos pilotos tienen retratos, versiones de menor detalle, gestos, baile y reacción al choque. La moto tiene versiones de detalle, retrato, asiento y estadísticas propias. La parrilla de IA recorre el nuevo catálogo de nueve vehículos sin repetir solamente tres tipos.

Verificaciones realizadas en esta PC

- Compilación de PuchiKartEditor Win64 Development y preparación de materiales, texturas y audio en UE 5.6.1 satisfactorias.
- Catálogo y 320 archivos de ejecución verificados por hash. 96 mallas, 44 iconos, 46 clips de gestos y 46 clips de baile/choque válidos.
- 414 montajes de asiento verificados, con una altura mínima al suelo de 0,091 m antes de la escala de carrera.
- Comprobaciones de cámaras, faros, animaciones y nueve circuitos satisfactorias.
- Pruebas C++ de reglas, determinismo y 207 combinaciones satisfactorias. 918 carreras repartidas entre nueve circuitos, con 100 semillas adicionales por circuito.
- Transporte ordenado y TCP local con dos y ocho participantes satisfactorios. No equivale a una prueba real entre dos PC.
- Subaru y Bart comprobados visualmente en el taller de Unreal sobre Bullet Bike. Ambos completaron su vuelta automática en Cañón con esa moto. Subaru terminó cuarto en 73,91 s de simulación y Bart segundo en 72,44 s. Los registros están en `Saved/Logs/PK-Test-Subaru-BulletBike.log` y `Saved/Logs/PK-Test-Bart-BulletBike.log`.

El protocolo pasa a 9 y las invitaciones EOS usan `PK9`. Todos los participantes deben usar esta versión. Los ejecutables y ZIP anteriores conservan su catálogo anterior. Posteriormente se compiló el paquete de Windows a petición del usuario. Se verificó el ZIP completo, una vuelta de Bart con Bullet Bike y la creación de una sala privada desde el ejecutable, cargando EOS y SDL desde su propia carpeta. La prueba real entre dos PC sigue pendiente.
