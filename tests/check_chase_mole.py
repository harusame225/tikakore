"""Validate the lite Chase asset, matching size, materials and forward axis."""
from pathlib import Path
import math
import re

root = Path(__file__).resolve().parent.parent
assets = root / "assets/model"
vertices, normals, uvs, faces, groups = [], [], [], [], []
material = None
for line in (assets / "chase_mole.obj").read_text().splitlines():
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
assert len(vertices) == 2657 and len(faces) == 3828 and len(groups) == len(set(groups)) == 7
car = (assets / "car002.x").read_text(encoding="utf-8-sig")
start = re.search(r"\bMesh\s*(?:\w+\s*)?\{\s*(\d+)\s*;", car)
reference = [tuple(map(float, p)) for p in re.findall(r"([-+\d.eE]+);\s*([-+\d.eE]+);\s*([-+\d.eE]+);", car[start.end():])[:int(start[1])]]
low = [min(v[a] for v in vertices) for a in range(3)]
high = [max(v[a] for v in vertices) for a in range(3)]
assert abs(low[1]) < 1e-6
assert abs(low[0] + high[0]) < 1e-6 and abs(low[2] + high[2]) < 1e-6
assert math.isclose(high[2]-low[2], max(p[2] for p in reference)-min(p[2] for p in reference), abs_tol=1e-5)
assert all(math.isfinite(c) for p in vertices for c in p)
assert all(abs(sum(c*c for c in n)-1) < 1e-5 for n in normals)
nose = {v for m,face in faces if m == "Nose_Pink" for v,_,_ in face}
assert nose and sum(vertices[v-1][2] for v in nose)/len(nose) > 0 # +Z becomes game -Z in Assimp.
materials = {}
for line in (assets / "chase_mole.mtl").read_text().splitlines():
    fields = line.split()
    if not fields: continue
    if fields[0] == "newmtl": materials[fields[1]] = {}; current = materials[fields[1]]
    elif fields[0] in ("Ka", "Kd"): current[fields[0]] = tuple(map(float, fields[1:]))
assert set(materials) == set(groups)
assert all(m["Ka"] == m["Kd"] for m in materials.values())
scene = (root / "scene/WallScene.cpp").read_text(encoding="utf-8-sig")
assert 'forEachMoleDrawPose(chase->getSRT(), chase->walkGait(), visit)' in scene
assert 'forEachMoleDrawPose(chaseEnemy->getSRT(), chaseEnemy->walkGait(),' in scene
assert 'forEachMoleDrawPose(chasePose, m_chaseGait,' in (root / "scene/TitleScene.cpp").read_text(encoding="utf-8-sig")
print("Lite Chase mole passed: 2657 vertices / 3828 triangles, 7 batches, car-length size, grounding, facing and shadows.")

