"""Validate the lite normal enemy asset, matching size, materials and forward axis."""
from pathlib import Path
import math
import re

root = Path(__file__).resolve().parent.parent
assets = root / "assets/model"
vertices, normals, uvs, faces, groups = [], [], [], [], []
material = None
for line in (assets / "normal_beetle.obj").read_text().splitlines():
    fields = line.split()
    if not fields: continue
    if fields[0] == "v": vertices.append(tuple(map(float, fields[1:])))
    elif fields[0] == "vn": normals.append(tuple(map(float, fields[1:])))
    elif fields[0] == "vt": uvs.append(tuple(map(float, fields[1:])))
    elif fields[0] == "usemtl":
        material = fields[1]
        groups.append(material)
    elif fields[0] == "f":
        assert len(fields) == 4 and material
        face = [tuple(map(int, f.split("/"))) for f in fields[1:]]
        assert all(0 < v <= len(vertices) and 0 < t <= len(uvs) and 0 < n <= len(normals) for v,t,n in face)
        faces.append((material, face))
assert len(vertices) == 4092 and len(faces) == 5540 and len(groups) == len(set(groups)) == 7
car = (assets / "car000.x").read_text(encoding="utf-8-sig")
start = re.search(r"\bMesh\s*(?:\w+\s*)?\{\s*(\d+)\s*;", car)
reference = [tuple(map(float, p)) for p in re.findall(r"([-+\d.eE]+);\s*([-+\d.eE]+);\s*([-+\d.eE]+);", car[start.end():])[:int(start[1])]]
low = [min(v[a] for v in vertices) for a in range(3)]
high = [max(v[a] for v in vertices) for a in range(3)]
assert abs(low[1]) < 1e-6
assert abs(low[0] + high[0]) < 1e-6 and abs(low[2] + high[2]) < 1e-6
assert math.isclose(high[2]-low[2], max(p[2] for p in reference)-min(p[2] for p in reference), abs_tol=1e-5)
assert all(math.isfinite(c) for p in vertices for c in p)
assert all(abs(sum(c*c for c in n)-1) < 1e-5 for n in normals)
head = {v for m,face in faces if m == "Head_Olive" for v,_,_ in face}
assert head and sum(vertices[v-1][2] for v in head)/len(head) > 0
materials = {}
for line in (assets / "normal_beetle.mtl").read_text().splitlines():
    fields = line.split()
    if not fields: continue
    if fields[0] == "newmtl": materials[fields[1]] = {}; current = materials[fields[1]]
    elif fields[0] in ("Ka", "Kd"): current[fields[0]] = tuple(map(float, fields[1:]))
assert set(materials) == set(groups)
assert all(m["Ka"] == m["Kd"] for m in materials.values())
scene = (root / "scene/WallScene.cpp").read_text(encoding="utf-8-sig")
assert '"assets/model/normal_beetle.obj"' in scene
assert 'visit(m_enemies[i]->meshId(), pose)' in scene
assert 'setDefeatedEnemyMeshId(m_enemies[bossIndex]->meshId())' in scene
assert 'return "normal_beetle.obj"' in (root / "gameobject/enemy.h").read_text(encoding="utf-8-sig")
assert 'return "car000.x"' in (root / "gameobject/WanderEnemy.h").read_text(encoding="utf-8-sig")
for line in (assets / "normal_beetle.mtl").read_text().splitlines():
    if line.startswith("map_Kd "):
        texture = assets / line.split()[1]
        assert texture.read_bytes().startswith(b"\x89PNG\r\n\x1a\n")
print("Lite normal beetle passed: 4092 vertices / 5540 triangles, 7 batches, car-length size, grounding, facing, textures and defeated transport.")
