# PK11 · Bordes, terraplenes y agarre

## La misma maniobra antes y después

En el Cañón, al seguir recto hacia el exterior del puente, el kart antes caía 11,9 m y necesitaba rescate. Ahora toca la barrera cerca del metro 2740 y sigue en marcha. Tres segundos después circula a 183 km/h. El ensayo de derrape en Rocky Pass bajo la lluvia también terminó en pista, a 186 km/h.

| Prueba de 2,5 s | Casos con rescate al seguir recto | Casos con rescate tras golpe lateral | Casos con avance inferior a 12 m |
|---|---:|---:|---:|
| PK10, nueve pistas, 150 y 220 km/h | 434 de 596 | 852 de 1192 | 712 de 1788 |
| PK11, mismas posiciones y velocidades | 0 de 596 | 0 de 1192 | 0 de 1788 |
| PK11, Chorros, 150 y 220 km/h | 0 de 82 | 0 de 164 | 0 de 246 |
| PK11, diez pistas, nueve vehículos alternados, 180 y 238 km/h | 0 de 2592 | 0 de 5184 | 0 de 7776 |

Cada prueba parte de una posición fija a la velocidad indicada. En el primer caso se mantiene el acelerador con la dirección neutra. En el segundo se coloca al jugador cerca del borde y a un rival a su lado, orientado hacia él. Tras 28 pasos de simulación, unos 233 ms, el jugador corrige hacia la carretera. El motor registró contacto entre los dos karts en los 6540 ensayos laterales de PK11.

La primera serie toma una muestra cada 73 m desde el metro 17. La de vehículos toma una cada 19 m desde el metro 4 y alterna la configuración del piloto. En ambas se simulan 300 pasos a 120 Hz con cambio automático, sin tráfico, objetos ni control de IA. Las cifras representan situaciones de estrés deliberadas. No estiman la frecuencia de caídas en carreras normales.

## Cómo responde el kart

- Se comprueba qué suelo continúa a cada lado del asfalto y hasta dónde puede avanzar un parachoques antes de tocar una pared, una roca o una valla. El perfil se calcula cada 4 m con los modelos originales. En la simulación se interpola el ancho libre y se descuenta el espacio ocupado por el vehículo. Así se puede pisar hierba o grava y perder velocidad, sin terminar detrás de una pared por haber detectado suelo al otro lado.
- En curvas de riesgo se añaden tramos de riel exterior. Para seleccionarlos se compara la trayectoria recta con la posición de la pista 44 m por delante. El resto se protege con límites físicos en el extremo del terreno. Cuando hay un roce, se conserva la mayor parte de la velocidad tangencial. Un impacto perpendicular frena mucho más.
- En Chorros el riel izquierdo está a 7,15 m del eje y la montaña derecha a 7,30 m. Se comprobaron ambos límites cada metro durante la vuelta. Las 44 farolas quedan a la izquierda.
- Para entrar en un desvío se comprueba que el jugador haya girado hacia él al aproximarse. Los golpes no abren el límite por sí solos. Se retiraron las cuatro rampas artificiales del Cañón, Castillo y Meteoro. Se conservaron los saltos del muelle de Polvito, el puente de Chavoltepec y la discontinuidad del tablero en Banshee. El muelle se recorrió en 15 combinaciones de velocidad y acelerador.
- En mojado, la pérdida máxima de respuesta al giro se redujo del 15 % al 5,5 % y al contravolante queda en 2,4 %. Al repetir la misma entrada en Turnpike durante 3,2 s, la separación lateral máxima entre seco y mojado bajó de 1,357 m a 0,451 m. En recta, la diferencia lateral fue nula.

## Repetir las pruebas

Desde la raíz del proyecto, con un compilador C++17. En Windows se puede sustituir `clang++` por `zig c++`.

```powershell
$sim = "Source/PuchiKart/Sim/Race.cpp"
foreach ($prueba in "EdgeTests","CliffTests","WetTests","DockRoute") {
    clang++ -std=c++17 -O2 -ffp-contract=off "Tests/Sim/$prueba.cpp" $sim -o "$prueba.exe"
    if ($LASTEXITCODE -ne 0) { throw $prueba }
    & ".\$prueba.exe"
    if ($LASTEXITCODE -ne 0) { throw $prueba }
}
.\EdgeTests.exe --fleet
clang++ -std=c++17 -O2 -ffp-contract=off Tools/Tracks/check_surfaces.cpp $sim -o Terrain.exe
.\Terrain.exe
```

`CliffTests` y `WetTests` admiten una carpeta existente como argumento para guardar trayectorias CSV. La cabecera `SurfaceData.h` viene generada. Sólo para reconstruirla o contrastarla mediante `python Tools/Tracks/surfaces.py --check` se necesitan las mallas fuente originales y las dependencias del generador.

Resultados por pista en [Bordes](../Tests/Sim/Bordes.txt), [Caídas](../Tests/Sim/Caidas.txt), [Terrenos](../Tests/Sim/Terrenos.txt), [Muelle](../Tests/Sim/Muelle.txt) y [Lluvia](../Tests/Sim/Lluvia.txt).

Los ensayos ejecutan el simulador C++ de carrera. Queda por revisar en UE5 la alineación visual de los rieles con el entorno y la sensación al mando. Los perfiles aproximan el borde y el terreno continuo. No se comprueba cada objeto decorativo por separado. Un salto intencional mal calculado en un desvío todavía puede terminar en rescate.
