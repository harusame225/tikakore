"""Convert the provided static GLB to the game's textured OBJ format.

Usage: python3 tools/import_follower_ant.py path/to/yellow_ant_low.glb
The original proportions are preserved; length matches car001.x, feet rest at
Y=0 and the footprint is centered. Assimp converts source +Z forward to the
game's -Z forward, and flips the exported OBJ V coordinates back on import.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct


def read_glb(path):
    raw = Path(path).read_bytes()
    assert struct.unpack_from("<4sII", raw) == (b"glTF", 2, len(raw))
    chunks = {}
    offset = 12
    while offset < len(raw):
        length, kind = struct.unpack_from("<II", raw, offset)
        chunks[kind] = raw[offset + 8:offset + 8 + length]
        offset += length + 8
    return json.loads(chunks[0x4E4F534A]), chunks[0x004E4942], hashlib.sha256(raw).hexdigest()


def accessor(document, binary, index):
    item = document["accessors"][index]
    view = document["bufferViews"][item["bufferView"]]
    assert view.get("buffer", 0) == 0 and not item.get("sparse")
    count = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[item["type"]]
    component = {5123: "H", 5125: "I", 5126: "f"}[item["componentType"]]
    fmt = "<" + component * count
    stride = view.get("byteStride", struct.calcsize(fmt))
    offset = view.get("byteOffset", 0) + item.get("byteOffset", 0)
    return [struct.unpack_from(fmt, binary, offset + stride * i) for i in range(item["count"])]


def car_length(path):
    source = Path(path).read_text(encoding="utf-8-sig")
    start = re.search(r"\bMesh\s*(?:\w+\s*)?\{\s*(\d+)\s*;", source)
    assert start, "Reference car has no text mesh"
    vertices = [tuple(map(float, v)) for v in re.findall(
        r"([-+\d.eE]+);\s*([-+\d.eE]+);\s*([-+\d.eE]+);", source[start.end():])[:int(start[1])]]
    return max(v[2] for v in vertices) - min(v[2] for v in vertices)


def convert(source, reference, destination):
    doc, binary, digest = read_glb(source)
    # This upload is a single static mesh with identity scene transforms.
    assert len(doc["meshes"]) == 1 and not doc.get("skins") and not doc.get("animations")
    for node in doc["nodes"]:
        assert not any(k in node for k in ("matrix", "translation", "rotation", "scale"))
    primitive, = doc["meshes"][0]["primitives"]
    assert primitive.get("mode", 4) == 4
    attrs = primitive["attributes"]
    positions = accessor(doc, binary, attrs["POSITION"])
    normals = accessor(doc, binary, attrs["NORMAL"])
    uv = accessor(doc, binary, attrs["TEXCOORD_0"])
    indices = [v[0] for v in accessor(doc, binary, primitive["indices"])]
    assert len(positions) == len(normals) == len(uv) and len(indices) % 3 == 0
    assert all(0 <= i < len(positions) for i in indices)
    low = [min(v[a] for v in positions) for a in range(3)]
    high = [max(v[a] for v in positions) for a in range(3)]
    target = car_length(reference)
    scale = target / (high[2] - low[2])
    center = [(low[a] + high[a]) * 0.5 for a in range(3)]
    positions = [((x-center[0])*scale, (y-low[1])*scale, (z-center[2])*scale) for x,y,z in positions]

    material = doc["materials"][primitive["material"]]
    pbr = material["pbrMetallicRoughness"]
    assert pbr.get("baseColorFactor", [1, 1, 1, 1]) == [1, 1, 1, 1]
    image_index = doc["textures"][pbr["baseColorTexture"]["index"]]["source"]
    image = doc["images"][image_index]
    assert image["mimeType"] == "image/png"
    view = doc["bufferViews"][image["bufferView"]]
    start = view.get("byteOffset", 0)
    png = binary[start:start + view["byteLength"]]
    assert png.startswith(b"\x89PNG\r\n\x1a\n")

    destination = Path(destination)
    destination.mkdir(parents=True, exist_ok=True)
    obj = ["# Source: user-provided yellow_ant_low(1).glb",
           f"# Source SHA256: {digest}",
           f"# Uniform scale {scale:.10g}; length {target:.10g}; Y-up, +Z forward before Assimp.",
           "mtllib follower_ant.mtl", "o FollowerAnt"]
    obj += ["v " + " ".join(f"{c:.9g}" for c in p) for p in positions]
    obj += [f"vt {u:.9g} {1-v:.9g}" for u,v in uv]
    obj += ["vn " + " ".join(f"{c:.9g}" for c in n) for n in normals]
    obj += ["usemtl AntAtlas"]
    obj += ["f " + " ".join(f"{i+1}/{i+1}/{i+1}" for i in indices[j:j+3]) for j in range(0, len(indices), 3)]
    (destination / "follower_ant.obj").write_text("\n".join(obj) + "\n", encoding="utf-8")
    (destination / "follower_ant.mtl").write_text(
        "newmtl AntAtlas\nKa 1 1 1\nKd 1 1 1\nKs 0 0 0\nd 1\nmap_Kd follower_ant_atlas.png\n", encoding="utf-8")
    (destination / "follower_ant_atlas.png").write_bytes(png)
    print(f"Follower ant: {len(positions)} vertices, {len(indices)//3} triangles; length {target:.5f}, scale {scale:.6f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("--reference", type=Path, default=Path("assets/model/car001.x"))
    parser.add_argument("--destination", type=Path, default=Path("assets/model"))
    args = parser.parse_args()
    convert(args.source, args.reference, args.destination)
