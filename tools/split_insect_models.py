"""既存OBJの形状・UV・材質を保ち、胴体と6本の脚へ分割する。

プロジェクトのルートで実行: python3 tools/split_insect_models.py
頂点番号は取り込み済みモデル固有。元モデルは運搬アイテム用にも残す。
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read_obj(path):
    vertices, uv, normals, faces = [], [], [], []
    material = None
    for line in path.read_text().splitlines():
        fields = line.split()
        if not fields:
            continue
        if fields[0] == "v":
            vertices.append(tuple(map(float, fields[1:4])))
        elif fields[0] == "vt":
            uv.append(tuple(map(float, fields[1:])))
        elif fields[0] == "vn":
            normals.append(tuple(map(float, fields[1:])))
        elif fields[0] == "usemtl":
            material = fields[1]
        elif fields[0] == "f":
            assert material and len(fields) == 4
            faces.append((material, tuple(tuple(int(i) - 1 for i in f.split("/")) for f in fields[1:])))
    return vertices, uv, normals, faces


def split(name, expected_vertices, ranges, pivots, head_ranges=(), head_pivot=(0, 0, 0)):
    vertices, uv, normals, faces = read_obj(ROOT / f"assets/model/{name}.obj")
    assert len(vertices) == expected_vertices, "元モデル変更時は脚の割り当てを更新する"
    owner = [0] * len(vertices)
    for part, spans in enumerate(ranges, 1):
        for begin, end in spans:
            for i in range(begin, end):
                assert owner[i] == 0
                owner[i] = part
    for begin, end in head_ranges:
        for i in range(begin, end):
            assert owner[i] == 0
            owner[i] = 7
    partitions = [[] for _ in range(8 if head_ranges else 7)]
    for material, face in faces:
        part = owner[face[0][0]]
        assert all(owner[v] == part for v, _, _ in face), "脚の境界で三角形が分断されている"
        partitions[part].append((material, face))

    descriptors = []
    suffixes = ("body", "front_l", "middle_l", "rear_l", "front_r", "middle_r", "rear_r")
    if head_ranges:
        suffixes += ("head",)
    for part, suffix in enumerate(suffixes):
        pivot = (0.0, 0.0, 0.0) if part == 0 else head_pivot if part == 7 else pivots[part - 1]
        group = partitions[part]
        assert group
        used = [sorted({corner[a] for _, face in group for corner in face}) for a in range(3)]
        maps = [{old: new + 1 for new, old in enumerate(indices)} for indices in used]
        output = ["# tools/split_insect_models.py で生成。", f"mtllib {name}.mtl", f"o {name}_{suffix}"]
        points = [tuple(vertices[i][a] - pivot[a] for a in range(3)) for i in used[0]]
        output += ["v " + " ".join(f"{v:.12g}" for v in p) for p in points]
        output += ["vt " + " ".join(f"{v:.12g}" for v in uv[i]) for i in used[1]]
        output += ["vn " + " ".join(f"{v:.12g}" for v in normals[i]) for i in used[2]]
        current = None
        for material, face in group:
            if current != material:
                output.append(f"usemtl {material}")
                current = material
            output.append("f " + " ".join("/".join(str(maps[a][corner[a]]) for a in range(3)) for corner in face))
        filename = f"{name}_{suffix}.obj"
        (ROOT / "assets/model" / filename).write_text("\n".join(output) + "\n")
        # 低い頂点から接地点を推定し、脚ごとの横幅に合わせて振り角を変える。
        if 1 <= part <= 6:
            low = min(p[1] for p in points)
            toes = [p for p in points if p[1] < low + 0.15]
            reach = abs(sum(p[0] for p in toes) / len(toes))
        else:
            reach = 0.0
        # Assimpの読み込みでZが反転するので、支点も同じ座標系へ変換する。
        descriptors.append((filename, (pivot[0], pivot[1], -pivot[2], reach)))
    assert sum(map(len, partitions)) == len(faces)
    print(f"{name}: {len(faces)} triangles, {len(partitions)} parts")
    return descriptors


def main():
    ant = split("follower_ant", 2884,
        [[(2245, 2458)], [(2458, 2671)], [(2671, 2884)],
         [(1275, 1488)], [(1488, 1701)], [(1701, 1914)]],
        [(-1.33779, 4.27558, 2.92945), (-1.33779, 4.27558, 1.41696), (-1.33779, 4.27558, -0.33995),
         (1.3451, 4.27558, 2.92945), (1.3451, 4.27558, 1.41696), (1.3451, 4.27558, -0.33995)])
    beetle = split("normal_beetle", 4092,
        [[(936, 1022), (1525, 1635), (2396, 2562), (3633, 3663)],
         [(1022, 1108), (1635, 1745), (2562, 2728), (3663, 3693)],
         [(1108, 1194), (1745, 1855), (2728, 2894), (3693, 3723)],
         [(1194, 1280), (1928, 2038), (2894, 3060), (3822, 3852)],
         [(1280, 1366), (2038, 2148), (3060, 3226), (3852, 3882)],
         [(1366, 1452), (2148, 2258), (3226, 3392), (3882, 3912)]],
        [(-2.1018, 1.5173, 3.9422), (-2.657, 1.438, 0.611), (-2.379, 1.359, -2.8),
         (2.1018, 1.5173, 3.9422), (2.657, 1.438, 0.611), (2.379, 1.359, -2.8)],
        # 頭・目・口元・触角を同じ首の支点で動かす。脚の付け根は胴体側に残す。
        head_ranges=[(783, 936), (1452, 1525), (1855, 1928), (3392, 3496), (3534, 3633), (3723, 3822)],
        head_pivot=(0.0, 1.9, 5.1))
    output = ["// tools/split_insect_models.pyで生成。支点はAssimp変換後のモデル座標。",
              "#pragma once", "#include <array>", "namespace InsectWalk {",
              "struct ModelPart { const char* meshId; float x, y, z, reach; };"]
    for label, parts in (("ANT_PARTS", ant), ("BEETLE_PARTS", beetle[:7])):
        output.append(f"inline constexpr std::array<ModelPart, 7> {label}{{{{")
        for filename, values in parts:
            output.append('    {"' + filename + '", ' + ", ".join(f"{v:.9f}f" for v in values) + "},")
        output.append("}};")
    filename, values = beetle[7]
    output.append('inline constexpr ModelPart BEETLE_HEAD{"' + filename + '", ' +
                  ", ".join(f"{v:.9f}f" for v in values) + "};")
    output.append("}")
    (ROOT / "system/InsectModelParts.h").write_text("\n".join(output) + "\n")


if __name__ == "__main__":
    main()
