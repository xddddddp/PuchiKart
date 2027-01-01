"""Make the GLB attribution appendix from the supplied local files only."""
from collections import defaultdict
from pathlib import Path
import re
from scene import ASSETS,Scene,ROOT

def safe(value):
    return ' '.join(value.split()).replace('|','\\|').replace('[','\\[').replace(']','\\]')

def credit(value):
    match=re.fullmatch(r'(.+?) \((https?://[^ ()]+)\)',value)
    if match and match[2].startswith(('https://sketchfab.com/','http://creativecommons.org/','https://creativecommons.org/')):
        return f'[{safe(match[1])}]({match[2].replace("http://","https://")})'
    return safe(value) or 'Sin datos'

def main():
    grouped=defaultdict(list)
    for key,path in ASSETS.items():
        grouped[path].append(key)
    grouped['dance'].append('Dance')
    links=[]
    missing=[]
    processed=[]
    for path,ids in grouped.items():
        try:
            scene=Scene(ids[0])
        except FileNotFoundError:
            if ids[0] not in ('Harry','Tori','Emanem'):raise
            processed.append(f'| {ids[0]} | {path}.glb |')
            continue
        extras=scene.doc.get('asset',{}).get('extras',{})
        title=safe(extras.get('title',scene.path.name))
        src=extras.get('source','')
        if src.startswith('https://sketchfab.com/') and ')' not in src:
            title=f'[{title}]({src})'
        who=credit(extras.get('author',''))
        license_tag=credit(extras.get('license',''))
        labels={'Diego':'pinneaplito','Barriga':'Edgar Vivar','Fasu':'Fasu Sanches','Misty':'Polvito',
                'Box':'Barril','Burger':'BK','Pill':'Viagra','Torta':'Torta de Hígado',
                'Jon':'Jon Speed','MotoNew':'Vórtice','Sahur':'Tung Tung Tung Sahur',
                'Pizza':'Torta de jamón','Banshee':'Banshee Boardwalk','Train':'locomotora con ópticas añadidas y malla simplificada','London':'trazado urbano y segundo puente adaptados','Kalimari':'dos pasos a nivel, arcenes y señales adaptados','Rockfall':'roca de Chorros, ajustada a 3,50 × 3,30 × 2,12 m','Buddha':'Cuatro caras, malla simplificada e iconos'}
        name=', '.join(f'{k} ({labels[k]})' if k in labels else k for k in ids)
        if extras.get('source') or extras.get('author') or extras.get('license'):
            links.append(f'| {name} | {title} | {who} | {license_tag} |')
        else:
            missing.append(f'| {name} | '+chr(96)+safe(scene.path.name)+chr(96)+' |')
    note="""# Créditos de modelos y animación

La tabla recoge los campos de autor, título, fuente y licencia que figuran en los GLB aportados. El piloto Ñoño y el kart Junior proceden del mismo archivo. Burro está asociado al modelo del ZIP del juego de karts y conserva su identificador propio.

Se convirtieron las mallas, se ajustaron las escalas y se agruparon las texturas. Los pilotos incorporan poses de conducción, un esqueleto compartido de 15 articulaciones y una adaptación del baile. El juego también utiliza una reacción de atropello creada para este proyecto. En los circuitos se depuró la geometría y se generaron recorridos de conducción.

Para Turnpike se eliminaron los planos de sombra de los modelos de tráfico, se ajustaron las proporciones, se añadieron luces y se preparó una variante azul más corta del camión. Entre los metadatos hay licencias no comerciales en ambos vehículos de tráfico, BK, Torta de jamón y Torta de Hígado. Los modelos derivados de Torta de jamón y Torta de Hígado conservan la licencia CC BY-NC-SA 4.0 indicada en sus filas. Este listado se limita a geometría y animación. Los archivos de sonido se enumeran en el [inventario de audio](Audio.json).

## Créditos incluidos en los GLB

| Uso en el proyecto | Título y fuente | Autor declarado | Licencia declarada |
|---|---|---|---|
"""
    note+='\n'.join(links)
    note+="""

## Archivos sin atribución declarada en el GLB

Estos archivos carecen de esos campos en sus metadatos. El programa de exportación se omite porque su nombre no identifica a la persona autora.

| Uso en el proyecto | Archivo de origen |
|---|---|
"""
    note+='\n'.join(missing)+'\n'
    if processed:
        note+="""
## Pilotos integrados desde las mallas del repositorio

No se dispuso de los GLB originales de estos pilotos durante la revisión. Los nombres de origen se tomaron de la configuración de conversión. La autoría y la licencia de esas fuentes quedan pendientes de cotejo.

| Piloto | Archivo de origen |
|---|---|
"""
        note+='\n'.join(processed)+'\n'
    dest=ROOT/'PuchiKart'/'Informes'/'Recursos.md'
    dest.write_text(note,encoding='utf8',newline='\n')
    print(len(links),'attributed,',len(missing),'without GLB author/credit')
if __name__=='__main__':main()
