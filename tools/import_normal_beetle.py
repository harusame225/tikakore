"""Import the lite beetle from the user ZIP, matching the old normal enemy model length.

Run from the project root: python3 tools/import_normal_beetle.py gold_beetle_game_asset.zip
"""
from pathlib import Path
import argparse
import re
from zipfile import ZipFile


def convert(archive, destination=Path("assets/model"), reference=Path("assets/model/car000.x")):
    with ZipFile(archive) as z:
        obj = z.read("gold_beetle_game_asset/lite/gold_beetle_lite.obj").decode("utf-8-sig")
        mtl = z.read("gold_beetle_game_asset/lite/gold_beetle_lite.mtl").decode("utf-8-sig")
    vertices, attributes, groups = [], [], {}
    material = None
    for line in obj.splitlines():
        if line.startswith("v "):
            vertices.append(tuple(map(float, line.split()[1:4])))
        elif line.startswith("vt "):
            # Supplied OBJ uses glTF UVs; undo Assimp's OBJ V flip so the
            # original shell/head textures keep their intended orientation.
            u,v = map(float, line.split()[1:3])
            attributes.append(f"vt {u:.9g} {1-v:.9g}")
        elif line.startswith("vn "):
            attributes.append(line)
        elif line.startswith("usemtl "):
            material = line.split()[1]
            groups.setdefault(material, [])
        elif line.startswith("f "):
            assert material and len(line.split()) == 4
            groups[material].append(line)
    low = [min(v[a] for v in vertices) for a in range(3)]
    high = [max(v[a] for v in vertices) for a in range(3)]
    car = reference.read_text(encoding="utf-8-sig")
    mesh = re.search(r"\bMesh\s*(?:\w+\s*)?\{\s*(\d+)\s*;", car)
    positions = [tuple(map(float, v)) for v in re.findall(
        r"([-+\d.eE]+);\s*([-+\d.eE]+);\s*([-+\d.eE]+);", car[mesh.end():])[:int(mesh[1])]]
    length = max(v[2] for v in positions) - min(v[2] for v in positions)
    scale = length / (high[2] - low[2])
    center = [(low[a] + high[a]) * 0.5 for a in range(3)]
    out = ["# User-provided gold_beetle_game_asset.zip: lite, 4092 vertices / 5540 triangles.",
           "# Y=0 feet; centered footprint; Assimp converts +Z to game -Z forward.",
           f"# Uniform scale {scale:.10g}; original normal enemy length {length:.10g}.",
           "mtllib normal_beetle.mtl", "o NormalBeetle"]
    out += ["v " + " ".join(f"{c:.9g}" for c in ((x-center[0])*scale, (y-low[1])*scale, (z-center[2])*scale)) for x,y,z in vertices]
    out += attributes
    # Keep one batch per material in the lite model.
    for name, faces in groups.items():
        out += [f"usemtl {name}"] + faces
    destination.mkdir(parents=True, exist_ok=True)
    (destination / "normal_beetle.obj").write_text("\n".join(out) + "\n", encoding="utf-8")
    lines = []
    for line in mtl.splitlines():
        if line.startswith("map_Kd "):
            texture = Path(line.split()[1]).name
            line = "map_Kd normal_beetle_" + texture
        lines.append(line)
        if line.startswith("Kd "):
            lines.append("Ka " + line[3:])
    (destination / "normal_beetle.mtl").write_text("\n".join(lines).rstrip() + "\n", encoding="utf-8")
    with ZipFile(archive) as z:
        for name in ("carapace_basecolor.png", "head_basecolor.png"):
            (destination / ("normal_beetle_" + name)).write_bytes(z.read("gold_beetle_game_asset/" + name))
    print(f"Lite beetle: {len(vertices)} vertices, {sum(map(len, groups.values()))} triangles, {len(groups)} batches; length {length:.5f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    convert(parser.parse_args().archive)
