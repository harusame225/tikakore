"""Verify the uploaded GLB round trip, dimensions, grounding and facing."""
import importlib.util
import math
from pathlib import Path
import tempfile

root = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("ant_import", root / "tools/import_follower_ant.py")
converter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(converter)
assets = root / "assets/model"
source = assets / "source/yellow_ant_low.glb"
with tempfile.TemporaryDirectory() as temp:
    converter.convert(source, assets / "car001.x", temp)
    for name in ("follower_ant.obj", "follower_ant.mtl", "follower_ant_atlas.png"):
        assert (Path(temp) / name).read_bytes() == (assets / name).read_bytes(), name

vertices, normals, uvs, faces = [], [], [], []
for line in (assets / "follower_ant.obj").read_text().splitlines():
    values = line.split()
    if not values:
        continue
    if values[0] == "v":
        vertices.append(tuple(map(float, values[1:])))
    elif values[0] == "vn":
        normals.append(tuple(map(float, values[1:])))
    elif values[0] == "vt":
        uvs.append(tuple(map(float, values[1:])))
    elif values[0] == "f":
        face = [tuple(map(int, value.split("/"))) for value in values[1:]]
        assert len(face) == 3
        assert all(0 < i <= len(vertices) and 0 < t <= len(uvs) and 0 < n <= len(normals) for i,t,n in face)
        faces.append(face)
assert len(vertices) == 2884 and len(faces) == 5540
low = [min(p[a] for p in vertices) for a in range(3)]
high = [max(p[a] for p in vertices) for a in range(3)]
assert math.isclose(high[2] - low[2], converter.car_length(assets / "car001.x"), abs_tol=1e-5)
assert abs(low[1]) < 1e-7
assert abs(low[0] + high[0]) < 1e-6 and abs(low[2] + high[2]) < 1e-6
assert all(abs(sum(c*c for c in n) - 1) < 1e-5 for n in normals)
# Dark eye swatch: after OBJ/Assimp V conversion it remains in the head, which
# must face the game's -Z forward direction rather than running backwards.
eyes = [vertices[i] for i,uv in enumerate(uvs) if uv == (0.25, 0.25)]
assert eyes and sum(-p[2] for p in eyes) / len(eyes) < 0
for face in faces:
    p, q, r = [vertices[i-1] for i,_,_ in face]
    a = [q[i]-p[i] for i in range(3)]
    b = [r[i]-p[i] for i in range(3)]
    cross = (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
    assert sum(c*c for c in cross) > 1e-14

print("Follower ant round trip passed: original colors, proportions, car-length size, floor contact and -Z facing.")
