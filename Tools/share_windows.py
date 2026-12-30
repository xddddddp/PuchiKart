"""Create a shareable Windows test ZIP from an already archived Unreal build."""
from pathlib import Path
import hashlib
import sys
import zipfile

if len(sys.argv) != 3:
    raise SystemExit('Usage: share_windows.py archived-Windows-folder desktop-ZIP-path')
source = Path(sys.argv[1]).resolve()
archive = Path(sys.argv[2]).resolve()
name = archive.stem
if not (source / 'PuchiKart.exe').is_file():
    raise SystemExit('Missing packaged PuchiKart.exe')
if archive.exists():
    raise SystemExit('The ZIP destination already exists')
if not (source / 'PuchiKart/Config/DefaultOnline.ini').is_file():
    raise SystemExit('The packaged EOS client configuration is missing')
if not list(source.rglob('EOSSDK-Win64-Shipping.dll')):
    raise SystemExit('The packaged EOS runtime is missing')
if not list(source.rglob('SDL3.dll')):
    raise SystemExit('The packaged controller runtime is missing')
if not list(source.rglob('*.ucas')) or not list(source.rglob('*.utoc')):
    raise SystemExit('The cooked game containers are missing')

readme = '''PUCHI KART - PK10 - PRUEBA ONLINE PRIVADA - WINDOWS 64 BITS

1. Extrae todo el ZIP en una carpeta local. Conserva todas sus subcarpetas.
2. Abre PuchiKart.exe. Esta entrega no necesita Unreal ni Visual Studio.
3. Si Windows informa que falta Microsoft Visual C++, ejecuta el instalador
   incluido en Engine/Extras/Redist/en-us/vc_redist.x64.exe.

CREAR UNA PARTIDA
En el taller, pulsa O para crear una sala de Internet. Al estar lista, el juego
copia automaticamente su codigo al portapapeles. Comparte ese codigo con quien
va a probar contigo. C permite copiarlo otra vez.

ENTRAR A LA PARTIDA
El invitado abre esta misma version del juego, copia el codigo completo y pulsa
J en el taller. Tambien puede copiar el codigo y ejecutar Unirse_online.cmd.
Tambien puedes abrir Crear_online.cmd para crear una sala al iniciar el juego.
Usa un codigo PK10. Los codigos de versiones anteriores son incompatibles.

SALA DE ESPERA
Entre dos y ocho pilotos pueden correr juntos. Cada uno elige piloto, vehiculo
y cambio. Todos, incluido el anfitrion, pulsan Espacio o Start para marcar LISTO.
Esc o B cancela la confirmacion. Cambiar el circuito borra todas las confirmaciones.
Una vez listos todos, el anfitrion pulsa Espacio o Start para INICIAR CARRERA.
Los puestos vacios los ocupa la IA. Los nuevos invitados entran entre carreras.

REVANCHA
Desde resultados pulsa Intro o A, o espera diez segundos. Tras sincronizar,
todos vuelven a la misma sala con el mismo codigo y vuelven a marcar LISTO.
En la sala, Esc o B sin estar listo permite salir. En carrera, manten Esc o
Start durante 1,5 s. Si se va el anfitrion, se cierra la sala.

CONTROLES BASICOS
Flechas para elegir, Intro para confirmar, Espacio para empezar, Esc para salir.
F2 abre la configuracion y permite consultar o reasignar los controles de carrera.
El modo LAN se conserva con H y el modo local de dos jugadores con L.

PARA ESTA PRUEBA
Los dos participantes deben usar este mismo ZIP, en computadoras diferentes.
Cada uno necesita conexion a Internet. EOS permite conectar mediante relay
cuando no puede establecer una conexion directa. No se requiere cuenta de Epic
para este modo de identidad de dispositivo.

El protocolo se ha probado localmente con dos y ocho participantes.
Para probar EOS, corre dos carreras en pistas distintas usando el mismo
codigo y confirma que ambos equipos vuelvan a la misma sala.

Si falla, anota el mensaje y si ocurrio al crear, unirse o empezar la carrera.
Las instrucciones tecnicas adicionales estan en Online.md.
'''
(source / 'LEEME-ONLINE.txt').write_text(readme, encoding='utf-8', newline='\r\n')
(source / 'LEEME.md').write_text(readme, encoding='utf-8', newline='\r\n')
excluded = {'Saved', 'Intermediate', 'DerivedDataCache', '.git', '__pycache__'}
files = sorted(p for p in source.rglob('*') if p.is_file()
               and not any(part in excluded for part in p.relative_to(source).parts)
               and p.suffix.lower() not in {'.pdb', '.obj', '.lib', '.exp', '.pyc'})
with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=5) as out:
    for path in files:
        method = zipfile.ZIP_STORED if path.suffix.lower() in {'.ucas', '.pak'} else zipfile.ZIP_DEFLATED
        out.write(path, name + '/' + path.relative_to(source).as_posix(), compress_type=method)
with zipfile.ZipFile(archive) as check:
    if check.testzip() is not None:
        raise SystemExit('ZIP integrity validation failed')
    if len(check.namelist()) != len(set(check.namelist())):
        raise SystemExit('Duplicate ZIP members')
    required = ['PuchiKart.exe', 'Crear_online.cmd', 'Unirse_online.cmd', 'Online.ps1',
                'LEEME-ONLINE.txt', 'PuchiKart/Config/DefaultOnline.ini']
    for path in required:
        if name + '/' + path not in check.namelist():
            raise SystemExit('Missing ZIP member ' + path)
with archive.open('rb') as stream:
    digest = hashlib.file_digest(stream, 'sha256').hexdigest()
archive.with_suffix('.sha256.txt').write_text(digest + '  ' + archive.name + '\n', encoding='ascii')
print(archive)
print(f'ZIP verified, {len(files)} files, {archive.stat().st_size / 1024**2:.1f} MiB')
