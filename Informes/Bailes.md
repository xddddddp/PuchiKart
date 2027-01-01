# Bailes de llegada

Cada grupo de cuatro llegadas alterna entre el baile anterior y tres coreografías nuevas. El orden cambia según la semilla y el circuito. El segundo grupo usa un orden distinto y un desfase que depende de la plaza y del piloto. Dos equipos que comparten carrera eligen el mismo baile para cada participante sin consumir valores aleatorios de la física ni de la ruleta.

Después de bajar del vehículo, el piloto entra en el baile durante 0,2 s. Un atropello activa la reacción común. Al recuperarse, el piloto retoma el paso que corresponde al tiempo transcurrido. El gesto de llegada es independiente del emote de voz durante la carrera.

## Fuentes suministradas y adaptaciones

| Coreografía | Autor de la publicación | Muestras a 24 Hz |
|---|---|---:|
| [Aura](https://sketchfab.com/3d-models/aura-free-fire-emote-6b619bbd22ff4a1e9735ccea852039bb) | [rocklee.ff](https://sketchfab.com/rocklee.ff123) | 194 |
| [Crackdown](https://sketchfab.com/3d-models/crackdown-emote-fortnite-1731fea303914d7eb82531fcec44f4fb) | [Coldary](https://sketchfab.com/Coldary) | 155 |
| [Scenario](https://sketchfab.com/3d-models/scenario-emote-39299f8fc7524b698ace649fa2a1db34) | [Yung Samzy](https://sketchfab.com/SSLeaker) | 195 |

Las tres fichas GLB locales declaran [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Se extrajeron las curvas de movimiento y se adaptaron a las quince articulaciones de cada piloto. Se ajustaron la amplitud de los pasos, el apoyo de pies, los saltos y la transición de cierre de Crackdown. Se omitieron las mallas y texturas de los personajes de origen. El [inventario general](Recursos.md) documenta el baile original.

## Archivos y pruebas

Los archivos `Content/Puchi/Finish/<piloto>.pkd` contienen las tres secuencias nuevas. El juego reutiliza los pesos de los archivos `Models` para las dos resoluciones de cada personaje. Si falta un banco en ejecución, el registro muestra `PK_DANCE_FALLBACK` y se mantiene el baile original.

Desde la raíz del proyecto, la comprobación rápida usa únicamente Python 3. Para revisar el apoyo del modelo y la rotación de las articulaciones se necesitan las dependencias de las herramientas de modelos. Para regenerar los archivos se necesitan SciPy y los tres GLB originales en una subcarpeta junto al proyecto.

```powershell
python Tests/Visual/FinishClips.py
python Tests/Visual/FinishClips.py --skin
zig c++ -std=c++17 -O2 -Wall -Wshadow -Werror Tests/Visual/FinishClips.cpp -o FinishClips.exe
.\FinishClips.exe
```

El [registro local de pruebas](../Tests/Visual/FinishClips.txt) cubre los dos niveles de detalle, las selecciones por posición, el cierre de los bucles y el retorno tras un atropello. En Unreal queda por comprobar la presentación al cambiar de cámara, al llegar varios pilotos juntos y en una sala EOS entre equipos.
