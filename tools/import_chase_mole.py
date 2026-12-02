"""Import the lite mole from the user ZIP, matching the old Chase model length.

Run from the project root: python3 tools/import_chase_mole.py mole_game_asset.zip
"""
from pathlib import Path
import argparse
import re
from zipfile import ZipFile


def convert(archive, destination=Path("assets/model"), reference=Path("assets/model/car002.x")):
    with ZipFile(archive) as z:
        obj = z.read("mole_game_asset/lite/mole_lite.obj").decode("utf-8-sig")
        mtl = z.read("mole_game_asset/lite/mole_lite.mtl").decode("utf-8-sig")
    vertices, attributes, groups = [], [], {}
    material = None
    for line in obj.splitlines():
        if line.startswith("v "):
            vertices.append(tuple(map(float, line.split()[1:4])))
        elif line.startswith(("vt ", "vn ")):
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
    out = ["# User-provided mole_game_asset.zip: lite, 2657 vertices / 3828 triangles.",
           "# Y=0 feet; centered footprint; Assimp converts +Z to game -Z forward.",
           f"# Uniform scale {scale:.10g}; original Chase length {length:.10g}.",
           "mtllib chase_mole.mtl", "o ChaseMole"]
    out += ["v " + " ".join(f"{c:.9g}" for c in ((x-center[0])*scale, (y-low[1])*scale, (z-center[2])*scale)) for x,y,z in vertices]
    out += attributes
    # Merge the 43 decorative parts into seven material batches.
    for name, faces in groups.items():
        out += [f"usemtl {name}"] + faces
    destination.mkdir(parents=True, exist_ok=True)
    (destination / "chase_mole.obj").write_text("\n".join(out) + "\n", encoding="utf-8")
    lines = mtl.splitlines()
    for i,line in enumerate(lines):
        if line.startswith("Ka "):
            diffuse = next(v for v in lines[i+1:] if v.startswith("Kd "))
            lines[i] = "Ka " + diffuse[3:] # Preserve each part's color under ambient light.
    (destination / "chase_mole.mtl").write_text("\n".join(lines).rstrip() + "\n", encoding="utf-8")
    print(f"Lite mole: {len(vertices)} vertices, {sum(map(len, groups.values()))} triangles, {len(groups)} batches; length {length:.5f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    convert(parser.parse_args().archive)
