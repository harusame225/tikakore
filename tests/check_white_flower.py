"""Validate the supplied white flower's geometry, atlas and shared scale."""
from pathlib import Path
import math
import struct

root = Path(__file__).resolve().parent.parent
assets = root / "assets/model"
vertices, normals, uvs, faces = [], [], [], []
materials = set()
for line in (assets / "flower_white_small_lite.obj").read_text().splitlines():
    fields = line.split()
    if not fields:
        continue
    if fields[0] == "v":
        vertices.append(tuple(map(float, fields[1:])))
    elif fields[0] == "vn":
        normals.append(tuple(map(float, fields[1:])))
    elif fields[0] == "vt":
        uvs.append(tuple(map(float, fields[1:])))
    elif fields[0] == "mtllib":
        assert fields[1] == "flower_white_small_lite.mtl"
    elif fields[0] == "usemtl":
        materials.add(fields[1])
    elif fields[0] == "f":
        assert len(fields) == 4
        faces.append([tuple(map(int, corner.split("/"))) for corner in fields[1:]])

assert len(vertices) == 912 and len(faces) == 1036
assert materials == {"Flower_white_Small_Matte"}
assert all(math.isfinite(c) for p in (*vertices, *normals, *uvs) for c in p)
assert all(abs(sum(c*c for c in n)-1) < 1e-5 for n in normals)
assert all(0 <= c <= 1 for uv in uvs for c in uv)
assert abs(min(p[1] for p in vertices)) < 1e-7
assert math.isclose(max(p[1] for p in vertices), 0.12, abs_tol=1e-7)
for face in faces:
    assert all(0 < v <= len(vertices) and 0 < t <= len(uvs) and 0 < n <= len(normals) for v,t,n in face)
    a,b,c = (vertices[v-1] for v,_,_ in face)
    u = [b[i]-a[i] for i in range(3)]
    v = [c[i]-a[i] for i in range(3)]
    cross = [u[1]*v[2]-u[2]*v[1], u[2]*v[0]-u[0]*v[2], u[0]*v[1]-u[1]*v[0]]
    assert sum(x*x for x in cross) > 1e-20

mtl = (assets / "flower_white_small_lite.mtl").read_text()
assert "map_Kd flower_white_basecolor.png" in mtl
png = (assets / "flower_white_basecolor.png").read_bytes()
assert png[:8] == b"\x89PNG\r\n\x1a\n"
assert struct.unpack(">II", png[16:24]) == (512,512)
assert png[25] == 2  # RGB: opaque texture, matching the supplied model.
batch = (root / "system/GrassBatch.h").read_text(encoding="utf-8-sig")
assert '"assets/model/flower_white_small_lite.obj"' in batch
assert '"assets/model/flower_white_basecolor.png"' in batch
assert "flower_blue" not in batch and "flower_yellow" not in batch
print("White flower passed: 912 vertices / 1036 triangles, 12cm scale, grounding, normals, UVs, white-only opaque atlas.")
