"""添付の軽量カエルを、ゲーム用の全身モデルと関節原点の5部位へ変換する。

プロジェクト直下で実行：blender -b --python tools/import_breath_frog.py -- tree_frog_model.zip
Blender 4.3以降を使用。元の三角形・UV・頂点法線を保持する。
"""
from pathlib import Path
from zipfile import ZipFile
from collections import Counter
import math
import re
import sys
import tempfile
import bpy


def convert(archive, destination=Path('assets/model')):
    with ZipFile(archive) as source, tempfile.TemporaryDirectory() as temp:
        blend_name = next(n for n in source.namelist() if n.endswith('/tree_frog.blend'))
        blend = Path(temp) / 'frog.blend'
        blend.write_bytes(source.read(blend_name))
        bpy.ops.wm.open_mainfile(filepath=str(blend))
        texture = source.read(next(n for n in source.namelist()
                                   if n.endswith('/textures/frog_skin_basecolor.png')))
    frog = bpy.data.objects['Frog_GameMesh']
    mesh = frog.data
    assert all(len(p.vertices) == 3 for p in mesh.polygons)
    positions = [tuple(frog.matrix_world @ v.co) for v in mesh.vertices]
    low = [min(v[a] for v in positions) for a in range(3)]
    high = [max(v[a] for v in positions) for a in range(3)]
    car = (destination / 'car_white.x').read_text(encoding='utf-8-sig')
    start = re.search(r'\bMesh\s*(?:\w+\s*)?\{\s*(\d+)\s*;', car)
    car_points = [tuple(map(float, v)) for v in re.findall(
        r'([-+\d.eE]+);\s*([-+\d.eE]+);\s*([-+\d.eE]+);', car[start.end():])[:int(start[1])]]
    length = max(v[2] for v in car_points) - min(v[2] for v in car_points)
    scale = length / (high[1] - low[1])
    cx, cy = (low[0]+high[0])/2, (low[1]+high[1])/2

    # BlenderのZ上・-Y前を、OBJのY上・+Z前へ回す。Assimpで+Zは-Zへ変換される。
    def point(p):
        return ((p[0]-cx)*scale, (p[2]-low[2])*scale, -(p[1]-cy)*scale)

    pivots = {'body': (0, 0, 0),
              'fore_l': point((-.59, -.32, .80)), 'fore_r': point((.59, -.32, .80)),
              'hind_l': point((-.70, .56, .55)), 'hind_r': point((.70, .56, .55))}
    parts = {name: [] for name in pivots}
    labels = {}
    for v in mesh.vertices:
        limb_names = [frog.vertex_groups[g.group].name for g in v.groups if g.weight > .5
                      and re.match(r'^[LR] (foreleg|front |hind |folded hind )', frog.vertex_groups[g.group].name)]
        assert len(limb_names) <= 1, (v.index, limb_names)
        name = limb_names[0] if limb_names else ''
        labels[v.index] = ('fore_' if 'foreleg' in name or 'front ' in name else 'hind_') + name[0].lower() if name else 'body'
    for p in mesh.polygons:
        names = {labels[i] for i in p.vertices}
        assert len(names) == 1, ('部位をまたぐ三角形', p.index, names)
        parts[names.pop()].append(p)

    def write_obj(path, polygons, pivot):
        used = sorted({v for p in polygons for v in p.vertices})
        remap = {v: i+1 for i, v in enumerate(used)}
        points = [tuple(point(positions[v])[a]-pivot[a] for a in range(3)) for v in used]
        out = ['# tools/import_breath_frog.py で生成。Y上、+Z前。',
               'mtllib breath_frog.mtl', 'o '+path.stem]
        out += ['v '+' '.join(f'{c:.9f}' for c in p) for p in points]
        loops = [loop for p in polygons for loop in p.loop_indices]
        uv = mesh.uv_layers.active.data
        out += [f'vt {uv[i].uv.x:.9f} {uv[i].uv.y:.9f}' for i in loops]
        out += ['vn '+' '.join(f'{c:.9f}' for c in (mesh.corner_normals[i].vector.x,
                 mesh.corner_normals[i].vector.z, -mesh.corner_normals[i].vector.y)) for i in loops]
        out += ['usemtl FrogSkin']
        for n, p in enumerate(polygons):
            out.append('f '+' '.join(f'{remap[v]}/{n*3+j+1}/{n*3+j+1}' for j, v in enumerate(p.vertices)))
        path.write_text('\n'.join(out)+'\n', encoding='utf-8')
        return min(p[1] for p in points), max(math.hypot(p[0], p[2]) for p in points)

    destination.mkdir(parents=True, exist_ok=True)
    write_obj(destination / 'breath_frog.obj', list(mesh.polygons), (0,0,0))
    entries = []
    for name, polygons in parts.items():
        assert polygons, name
        pivot = pivots[name]
        min_y, reach = write_obj(destination / f'breath_frog_{name}.obj', polygons, pivot)
        # 描画側の関節座標と地面補正はAssimp変換後の座標を使う。
        values = (*pivot[:2], -pivot[2], min_y, reach)
        entries.append('    {"breath_frog_'+name+'.obj", '+', '.join(f'{v:.9f}f' for v in values)+'},')
    (destination / 'breath_frog_skin.png').write_bytes(texture)
    (destination / 'breath_frog.mtl').write_text('''newmtl FrogSkin
Ka 1.0 1.0 1.0
Kd 1.0 1.0 1.0
Ks 0.0 0.0 0.0
d 1.0
illum 1
map_Kd breath_frog_skin.png
''', encoding='utf-8')
    header = destination.parent.parent / 'system/FrogModelParts.h'
    header.write_text('''// tools/import_breath_frog.pyで生成。座標はAssimp変換後の値。
#pragma once
#include <array>
namespace FrogWalk {
struct ModelPart { const char* meshId; float x, y, z, minY, reach; };
inline constexpr std::array<ModelPart, 5> PARTS{{
'''+ '\n'.join(entries)+'\n}};\n}\n', encoding='utf-8')
    print('カエル:', len(mesh.vertices), '頂点 /', len(mesh.polygons), '三角形 / 全長', length,
          '/ 部位別三角形', Counter({n: len(p) for n,p in parts.items()}))


if __name__ == '__main__':
    convert(Path(sys.argv[sys.argv.index('--')+1]).resolve())
