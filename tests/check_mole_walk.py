"""読み込んだ剛体形状を検証し、実際の歩行と姿勢のコードをコンパイルする。"""
from collections import Counter
from pathlib import Path
import math
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
assets = root / "assets/model"
header = (root / "system/MoleModelParts.h").read_text()
parts = re.findall(r'\{"([^"]+)", ([^}]+)\}', header)
assert len(parts) == 5


def read_obj(path):
    vertices, normals, uvs, faces = [], [], [], []
    material = None
    for line in path.read_text().splitlines():
        f = line.split()
        if not f:
            continue
        if f[0] == "v": vertices.append(tuple(map(float, f[1:])))
        elif f[0] == "vn": normals.append(tuple(map(float, f[1:])))
        elif f[0] == "vt": uvs.append(tuple(map(float, f[1:])))
        elif f[0] == "usemtl": material = f[1]
        elif f[0] == "f":
            assert len(f) == 4 and material
            face = [tuple(int(i)-1 for i in token.split("/")) for token in f[1:]]
            assert all(0 <= v < len(vertices) and 0 <= t < len(uvs) and 0 <= n < len(normals)
                       for v, t, n in face)
            faces.append((material, face))
    return vertices, normals, uvs, faces


original, original_normals, original_uvs, original_faces = read_obj(assets / "chase_mole.obj")
def canonical_face(material, face, indices):
    return material, tuple((indices[v], tuple(round(x, 6) for x in original_uvs[t]),
                           tuple(round(x, 6) for x in original_normals[n])) for v, t, n in face)

# 読み込み時の頂点や材質の順序に依存せず、実際の形状で照合する。
canonical_positions = {tuple(p): i for i, p in enumerate(original)}
original_ids = [canonical_positions[p] for p in original]
expected = Counter(canonical_face(material, face, original_ids) for material, face in original_faces)
actual = Counter()
vertex_count = triangle_count = 0
for filename, constants in parts:
    x, y, z, min_y, reach = [float(v.strip().removesuffix("f")) for v in constants.split(",")]
    vertices, normals, uvs, faces = read_obj(assets / filename)
    ids = []
    for point in vertices:
        restored = (point[0]+x, point[1]+y, point[2]-z)
        closest = min(range(len(original)), key=lambda i: sum((original[i][a]-restored[a])**2 for a in range(3)))
        assert max(abs(original[closest][a]-restored[a]) for a in range(3)) < 2e-7
        ids.append(original_ids[closest])
    # 分割後も、出力したすべての法線とUVが変更されずに保持されることを確認する。
    for material, face in faces:
        key = material, tuple((ids[v], tuple(round(c, 6) for c in uvs[t]),
                               tuple(round(c, 6) for c in normals[n])) for v, t, n in face)
        actual[key] += 1
    vertex_count += len(vertices)
    triangle_count += len(faces)
    if filename.endswith("body.obj"):
        continue
    # 許可された振り幅の全範囲で、実際に回転した三角形を確認する。
    for step in range(-42, 43):
        angle = step / 100.0
        lift = max(0, -(y + min_y*math.cos(angle) - reach*abs(math.sin(angle))))
        for px, py, pz in vertices:
            # AssimpでZを反転した後、DirectXのX軸回転を適用する。
            height = y + lift + py*math.cos(angle) + pz*math.sin(angle)
            assert height >= -2e-7
assert vertex_count == len(original) == 2657
assert triangle_count == len(original_faces) == 3828
assert actual == expected, "Splitting changed geometry, UVs, normals, materials or winding"

engine = r'''
#pragma once
struct Vector3 {
    float x{}, y{}, z{};
    Vector3() = default;
    Vector3(float a,float b,float c):x(a),y(b),z(c){}
    Vector3 operator+(Vector3 b)const{return {x+b.x,y+b.y,z+b.z};}
};
struct SRT {Vector3 pos{},rot{},scale{1,1,1};};
'''
checks = r'''
#include <cassert>
#include <limits>
#include <string>
#include <vector>
#include "gameobject/MoleDraw.h"
bool near(float a,float b){return std::abs(a-b)<0.00002f;}
int main(){
    using namespace MoleWalk;
    Gait gait;
    assert(gait.swing()==0);
    gait.advance(250000, STRIDE_LENGTH/4);
    assert(gait.swing()>0.95f);
    const auto left=limbPose(1,gait),right=limbPose(2,gait);
    assert(left.pitch>0 && right.pitch<0 && near(left.pitch,-right.pitch));
    assert(limbPose(3,gait).pitch<0 && limbPose(4,gait).pitch>0);
    assert(limbPose(0,gait).pitch==0);
    const auto prior=gait.swing();
    gait.advance(0,100); // 繰り返しの描画とポーズ中のフレームでは、歩行を進めない。
    assert(gait.swing()==prior);
    gait.advance(16667,0);
    assert(gait.swing()>0 && gait.swing()<prior);
    gait.advance(2000000,0);
    assert(gait.swing()==0);
    gait.advance(250000,STRIDE_LENGTH/4);
    gait.reset();
    assert(gait.swing()==0);
    for(int fps:{30,60,120}){
        Gait sampled,whole;
        whole.advance(1000000,STRIDE_LENGTH*2.25f);
        for(int i=0;i<fps;++i)sampled.advance(1000000/fps,STRIDE_LENGTH*2.25f/fps);
        assert(near(sampled.swing(),whole.swing()));
    }
    Gait digging;
    digging.dig(0.25f);
    assert(limbPose(1,digging).yaw < 0 && limbPose(2,digging).yaw < 0);
    digging.dig(0.5f);
    assert(limbPose(1,digging).pitch < limbPose(2,digging).pitch);
    digging.reset();
    assert(limbPose(1,digging).yaw == 0);
    Gait other;
    gait.advance(1000000,STRIDE_LENGTH/4);
    assert(other.swing()==0 && gait.swing()>0.99f);
    other.advance(1000000,STRIDE_LENGTH*.75f);
    assert(other.swing()<-0.99f && gait.swing()>0.99f);
    other.advance(16667,std::numeric_limits<float>::quiet_NaN());
    assert(std::isfinite(other.swing()));
    // 水平回転は関節をキャラクターの周囲で回し、上下の回転は手足だけに適用する。
    SRT root;root.pos={100,50,200};root.scale={3,3,3};root.rot.y=TAU/4;
    int count=0;
    forEachMoleDrawPose(root,gait,[&](const char* id,const SRT& pose){
        const auto& p=PARTS[count];
        assert(std::string(id)==p.meshId);
        assert(near(pose.pos.x,root.pos.x+p.z*3));
        assert(near(pose.pos.z,root.pos.z-p.x*3));
        assert(pose.rot.y==root.rot.y && pose.scale.x==root.scale.x);
        if(count==0)assert(pose.rot.x==0 && pose.pos.y==root.pos.y);
        else assert(std::abs(pose.rot.x)>0.29f);
        ++count;
    });
    assert(count==5);
}
'''
with tempfile.TemporaryDirectory(prefix="mole-walk-") as temp:
    directory = Path(temp)
    (directory / "system").mkdir()
    (directory / "gameobject").mkdir()
    for name in ("system/MoleWalk.h", "system/MoleModelParts.h", "gameobject/MoleDraw.h"):
        (directory / name).write_bytes((root / name).read_bytes())
    (directory / "system/transform.h").write_text(engine)
    cpp, exe = directory / "check.cpp", directory / "check"
    cpp.write_text(checks)
    subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-I", temp, str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print("Mole walking passed: unchanged geometry, ground clearance, diagonal gait, stopping, reset, FPS and independent poses.")
