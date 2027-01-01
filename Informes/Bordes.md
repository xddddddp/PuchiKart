# PK12 · Golpes, roces y caídas

## Rocky Pass

Con el acelerador a fondo durante dos minutos, mantener la dirección neutra permitía recorrer el 88 % de lo que recorría un piloto que seguía el centro de la pista. Ahora permite recorrer el **38 %**. En ambos ensayos se sale a 180 km/h del metro 30 con cambio automático y sin rivales, recogidas ni tráfico. No hubo rescates en ninguna de las cuatro pasadas.

| Dirección | Avance PK11 | Avance PK12 | Promedio PK11 | Promedio PK12 |
|---|---:|---:|---:|---:|
| Seguir el eje de la carretera | 5.871 m | 5.664 m | 176,1 km/h | 169,9 km/h |
| Sin girar | 5.158 m | 2.178 m | 154,8 km/h | 65,3 km/h |

En la galería, el ensayo parte a 180 km/h junto al muro derecho. El ángulo se mide desde la tangente de la carretera. La última columna mide cuánto se aparta el kart del muro durante las dos décimas siguientes al contacto.

| Ángulo | Velocidad tras impacto PK11 | Velocidad tras impacto PK12 | Separación PK12 |
|---:|---:|---:|---:|
| 10° | 178,3 km/h | 156,9 km/h | 0,60 m |
| 30° | 162,0 km/h | 119,9 km/h | 0,64 m |
| 60° | 112,0 km/h | 58,0 km/h | 0,64 m |
| 90° | 43,2 km/h | 0,0 km/h | 0,65 m |

Al chocar, la velocidad paralela a la pared disminuye con el ángulo. El retroceso perpendicular devuelve hasta el 13 % de la velocidad de aproximación, con un máximo de 5,4 m/s. El neumático disipa ese impulso. El roce sostenido acumula fricción incluso con turbo. Al corregir, la fricción se desvanece y el kart puede salir a baja velocidad. Un golpe de más de 6 m/s contra la pared vacía la carga de derrape.

## Dónde se puede caer

Una línea discontinua roja y ámbar avisa de los tramos abiertos. Las distancias se miden desde la meta en el sentido de carrera. Una colisión entre pilotos concede 0,8 s de margen para contravolantear al borde.

| Circuito | Izquierda (m) | Derecha (m) |
|---|---|---|
| Cañón | 2848–2924 | 2104–2180 |
| Rocky Pass | 1004–1036 y 5104–5156 | 4220–4256 |
| Castillo | 646–688 | 896–940 |
| Órbita | 480–512 | — |
| Meteoro | 628–696 | 528–560 |
| Banshee | 806–820 | — |
| Polvito | — | 1012–1040 |

Se forzó una salida por cada una de las doce aperturas. El kart cayó de 3,86 a 8,03 m, reapareció detrás del punto de salida y avanzó al menos 40 m en los cuatro segundos siguientes al recuperar la dirección. En todos los casos se canceló la gorra lanzada antes de la caída y se bloqueó la activación de la cabeza durante el rescate.

La clasificación durante una caída se calcula desde el último lugar seguro. Se bloquean los intercambios y el juego espera a que se confirme el aterrizaje para validar una vuelta en salto libre. La recuperación conserva espacio de aceleración antes de saltos. El control de atajos compara la distancia realmente recorrida en vuelo con el avance sobre la ruta cuando falta suelo. Descuenta las correcciones de solapamiento entre karts y respeta los empalmes y saltos previstos del circuito. También se verificó el reinicio manual tras cruzar la meta en el aire y una caída por debajo de la calzada.

## Ensayos de estrés en once circuitos

| Configuración | Rescates al seguir recto | Rescates tras choque lateral | Atascos o rescates repetidos |
|---|---:|---:|---:|
| Cada 73 m a 150 y 220 km/h | 5 de 716 | 0 de 1.432 | 0 |
| Cada 19 m, nueve vehículos alternados a 180 y 238 km/h | 29 de 2.738 | 3 de 5.476 | 0 |

Se simularon 10.362 maniobras de 2,5 s a 120 Hz. En los golpes laterales un rival empuja al kart cerca del borde y el jugador comienza a corregir a los 233 ms. Los tres rescates tras un golpe ocurrieron en Polvito (uno) y Castillo (dos). La prueba exige que cada caída pase por una zona abierta y concede tres segundos extra tras la recuperación para comprobar que el kart vuelve a avanzar al menos 12 m. Estas cifras miden maniobras deliberadas de estrés y no predicen la frecuencia de caídas en una carrera normal.

El muelle de Polvito superó las quince combinaciones de velocidad y acelerador. La prueba de lluvia de Turnpike midió 0,451 m de diferencia lateral respecto al seco en 3,2 s con la misma entrada. En recta la diferencia fue nula.

## Repetir las pruebas

Desde la raíz del proyecto con Clang C++17 o sustituyendo `clang++` por `zig c++` en Windows.

```powershell
$dir = "Source/PuchiKart/Sim"
foreach ($prueba in "BarrierTests","EdgeTests","CliffTests","WetTests","DockRoute") {
    clang++ -std=c++17 -O2 -ffp-contract=off -I $dir "Tests/Sim/$prueba.cpp" "$dir/Race.cpp" -o "$prueba.exe"
    if ($LASTEXITCODE -ne 0) { throw $prueba }
    & ".\$prueba.exe"
    if ($LASTEXITCODE -ne 0) { throw $prueba }
}
.\EdgeTests.exe --fleet
if ($LASTEXITCODE -ne 0) { throw "EdgeTests --fleet" }
clang++ -std=c++17 -O2 -ffp-contract=off Tools/Tracks/check_surfaces.cpp "$dir/Race.cpp" -o Terrain.exe
if ($LASTEXITCODE -ne 0) { throw "Terrain" }
.\Terrain.exe
```

Para comparar con PK11, compilar el mismo `BarrierTests.cpp` con `-DPK11_REFERENCE`, apuntando la inclusión y el archivo `Race.cpp` a la copia de PK11. Para reconstruir o comprobar las tablas de superficie, consultar [Terrenos](Terrenos.md).

Resultados de [impactos y recuperación](../Tests/Sim/Barreras.txt), [bordes](../Tests/Sim/Bordes.txt), [cuatro trayectorias de riesgo](../Tests/Sim/Caidas.txt), [terrenos](../Tests/Sim/Terrenos.txt), [muelle](../Tests/Sim/Muelle.txt) y [lluvia](../Tests/Sim/Lluvia.txt).

Las pruebas ejecutan el simulador C++ de carrera. Queda por revisar en UE5 la posición visual de las marcas y los rieles, la cámara y la sensación de conducción al mando. Los perfiles físicos aproximan el terreno continuo. La decoración individual puede quedar fuera del perfil.
