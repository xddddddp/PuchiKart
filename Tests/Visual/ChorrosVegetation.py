"""Check PKM alpha masks and separation from the road, without Unreal or source art."""
import sys
from pathlib import Path

import numpy as np
from scipy.spatial import cKDTree

GAME = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(GAME / 'Tools/Models'))
from icons import decode

path = np.loadtxt(GAME / 'Content/Puchi/Tracks/Chorros.csv', delimiter=',')
axis = path[:, :2]
steps = np.arange(0, 1, .125)[:, None, None]
dense = axis + (np.roll(axis, -1, axis=0) - axis) * steps
tree = cKDTree(dense.reshape(-1, 2))
clearance = float('inf')
textures = set()
count = 0
for vertices, faces, image, flags in decode('Chorros'):
    if flags != 1:
        continue
    textures.add(id(image))
    coverage = (image[:, :, 3] >= 72).mean()
    assert .30 < coverage < .90, 'Missing tree alpha or opaque matte'
    a, b, c = vertices[faces, :2].transpose(1, 0, 2)
    count += len(faces)
    # Sample each edge and the interior on a triangular grid.
    for i in range(9):
        for j in range(9 - i):
            points = (i * a + j * b + (8 - i - j) * c) / 8.
            clearance = min(clearance, tree.query(points)[0].min())
assert len(textures) == 5 and count > 0
assert clearance >= path[:, 3].max() + 2., 'Tree cards encroach on the driving surface'
print(f'PASS Chorros: {len(textures)} masked tree textures, {count} foliage triangles, '
      f'minimum sampled distance to track centre {clearance:.2f} m')
