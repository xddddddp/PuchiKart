# Terrenos de Puchi Kart

Las distancias siguen el trazado principal en metros desde la meta. El signo lateral positivo va a la derecha del piloto. Se conservan la ruta de la IA y los puntos de control del Gran Premio.

## Dónde probarlo

| Circuito | Entrada y trayectoria | Qué se puede comprobar |
|---|---|---|
| Polvito (Misty) | Desde el metro 868, entrar a la izquierda al muelle interior. Preparar el giro a la derecha antes del tercer salto. | Dos islas y tres huecos. Regreso al asfalto cerca del metro 1084. Sigue disponible el arco exterior. |
| Banshee | Tablero entre los metros 1082 y 1148. El borde superior termina cerca del 1105. | Caída libre sobre la madera inferior. El hueco horizontal en el eje mide menos de un metro y el desnivel inicial ronda los 8,9 m. |
| Chavoltepec | Subir por la derecha, entrar al empalme entre 1004 y 1025 y seguir el ramal elevado hasta el corte. | Salto de P6 al regreso de P8. Conviene enfilar la recepción antes del borde. |
| Órbita (Galaxy) | Abrirse a la derecha desde el 770 y regresar por el 903. | Carril paralelo del modelo original con entrada y salida nuevas. |
| Rocky Pass | Peraltes de 956 a 1076, de 4800 a 4948 y de 5068 a 5196. Desvío a la derecha cerca del 5448. | Peraltes hasta 5°. La grava es una escapatoria sin salida. Hay que girar para reincorporarse. |
| Meteoro | Curva de entrada en torno al metro 492. | Paso continuo tras retirar la rampa parcial. |
| Castillo | Puentes del 647 al 658 y del 898 al 909. | Se retiraron las dos rampas que cortaban el carril. |
| Cañón | Entrar al descenso entre el 157 y el 167. | La calzada sigue su pendiente, sin la rampa añadida. La pintura roja y ámbar discontinua marca los precipicios sin contención. |
| Chorros | Tadisa, en torno al 76 % de la vuelta. | Hacia la derecha hay roca y hacia la izquierda un guardarraíl. El derrumbe en la segunda vuelta tapa dos carriles y conserva el paso por la izquierda. |
| Turnpike | Entre los metros 400 y 500, probar a 9,5 m a la derecha. | Arcén con menor agarre. En el cruce elevado se usa la altura de la calzada correspondiente al tramo. |
| Kalimari | Probar los arcenes al acercarse a la vía y pasar por los dos cruces. | Separación entre calzada, tierra y zona de paso del tren. |

## Bordes y luces

La ruta principal dispone de límites laterales que respetan el ancho del terreno transitable. Los rieles visibles señalan curvas de riesgo. Fuera de esos sectores se comprueba el extremo de la zona útil, incluidos el pie de roca, la hierba, los arcenes y la galería de Rocky Pass. Se puede salir de la ruta principal por entradas concretas. Consulta [los bordes y las zonas de caída de PK12](Bordes.md).

Las farolas se apoyan fuera del arcén transitable. La iluminación horneada usa las mismas posiciones que el cálculo de farolas del juego. Si cambian los márgenes o la geometría, recompila la prueba StreetLights descrita en PK10, ejecuta `StreetLights.exe --write` para regenerar `Tools/Tracks/LampBake.csv` y después comprueba los resultados ejecutándola de nuevo sin argumentos.

## Qué se ha reconstruido

Se extraen del modelo original los dos tableros de Banshee, el muelle de Polvito, el puente elevado de Chavoltepec, el carril de Órbita y la escapatoria de Rocky Pass. Los empalmes se diseñaron para este juego. Las piezas nuevas y las cinco caras de madera que faltaban se dibujan en ejecución con las mismas coordenadas que lee la suspensión.

Cada 4 m se muestrea la anchura de terreno transitable conectada al borde del asfalto. Las franjas adicionales llegan hasta 5 m en pasos de 25 cm. La altura del arcén se aproxima con una transición de 1,35 m. En los ramales especiales se intersectan directamente los triángulos. Los peraltes recuperan la mitad del desnivel medido entre puntos separados 5 m, hasta el tope de 5°. La representación visual suma 12 cm a la altura lógica.

El tipo de suelo responde a una decisión de diseño por zona. La malla decorativa completa queda fuera de la consulta de suspensión. Por ello no hay garantía de colisión con cada árbol, fachada o poste. El perfil físico se calcula por tramos. Las rutas de riesgo conservan sus huecos y sus recuperaciones.

| Suelo | Agarre relativo | Pérdida adicional en m/s² a 150 km/h |
|---|---:|---:|
| Calzada | 1,00 | 0 |
| Arcén | 0,91 | 0,90 |
| Madera | 0,95 | 0,18 |
| Grava | 0,86 | 5,10 |
| Césped | 0,83 | 6,60 |

## Repetir las comprobaciones

El equipo de juego recibe las tablas compiladas en `Source/PuchiKart/Sim/SurfaceData.h`. Para verificarlas contra los GLB, colocar la carpeta de originales `Modelos(Mapas)` junto al proyecto. Usar Python con NumPy y OpenCV según [Tools/Tracks](../Tools/Tracks/README.md). Desde la raíz de PuchiKart, ejecutar la orden siguiente. Omitir `--check` para regenerar el encabezado tras cambiar una pista.

```powershell
python -B Tools/Tracks/surfaces.py --check
```

La prueba portátil usa el mismo simulador C++ del juego. Con Zig C++ en Windows, ejecutar desde la raíz del proyecto.

```powershell
zig c++ -std=c++17 -O2 -Wall -Wextra -Werror Tools/Tracks/check_surfaces.cpp Source/PuchiKart/Sim/Race.cpp -o Tools/Tracks/check_surfaces.exe
./Tools/Tracks/check_surfaces.exe
```

### Resultados locales

- El recorrido central se sondeó cada 25 cm en las once pistas. Solo Banshee dio muestras sin apoyo en el eje, concentradas en los 75 cm medidos sobre el hueco del tablero.
- Se hicieron 4.358 consultas cada 12 cm en cuatro ramales. Polvito tuvo tres interrupciones que suman 23,52 m sobre la trayectoria de prueba. Las demás trazadas probadas tuvieron apoyo continuo.
- A 120, 150 y 180 km/h iniciales, la simulación de 120 Hz registró los tres saltos de Polvito, la recepción de P6 en Chavoltepec y el descenso de Banshee sin recuperación automática. Las cuatro rampas artificiales de PK10 ya no forman parte de estos ensayos.
- Otras tres pasadas con dirección y acelerador partieron del centro de Polvito en el metro 868. Las tres llegaron de nuevo a la carretera tras los tres saltos sin recolocar el kart. A 180 km/h queda poco margen para volver.
- Otras tres pruebas de Chavoltepec empezaron en el metro 982 a 120, 150 y 180 km/h. El piloto de prueba frenó en la entrada y aceleró hacia el corte. En las tres pasadas aterrizó en P8 y llegó al metro 1136 sin recuperación. Acelerar a fondo antes del giro puede hacer que se salga por el exterior.

Estas pruebas usan C++ independiente y las rutas CSV. Quedan por revisar en Unreal la altura aparente, la cámara bajo techo, el despeje del decorado y las transiciones de materiales. Para pruebas en línea hay que compilar los clientes y el anfitrión con la misma revisión del código y las tablas.
