"""Exercise the real vertex light baker without importing unreal or writing caches."""
from pathlib import Path
import ast
import json
import math
import struct

root = Path(__file__).resolve().parents[2]
importer = root / 'Tools/import_ue.py'
tree = ast.parse(importer.read_text('utf-8'))
function = next(x for x in tree.body if isinstance(x, ast.FunctionDef) and x.name == 'static_bounce')
circuits = next(ast.literal_eval(x.value) for x in tree.body if isinstance(x, ast.Assign)
                and getattr(x.targets[0], 'id', '') == 'circuits')
assert len(set(circuits)) == len(circuits) == 10
baker = {'math': math, 'struct': struct}
exec(compile(ast.Module(body=[function], type_ignores=[]), str(importer), 'exec'), baker)
sockets = (root / 'Tools/Tracks/LampBake.csv').read_text('utf8')
inventory = json.loads((root / 'Tools/Models/inventory.json').read_text('utf8'))
for track in circuits:
    mesh = (root / f'Content/Puchi/Models/{track}.pkm').read_bytes()
    table = baker['static_bounce'](track, mesh, sockets)
    magic, size, vertices = struct.unpack_from('<4sII', table)
    assert magic == b'PKL1' and size == len(mesh) and len(table) == 12 + 4 * vertices
    assert vertices == inventory[track]['vertices'] and max(table[14::4]) > 0
    print(f'PASS {track}: {vertices} lit vertices, {len(table)} bytes')
