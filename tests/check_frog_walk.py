"""カエルの分割前後の面・UV・法線と、対角歩行・停止・影用姿勢を検証する。"""
from collections import Counter
from pathlib import Path
import math
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
assets = root / 'assets/model'


def read_obj(path, pivot=(0, 0, 0)):
    vertices, uvs, normals, faces = [], [], [], Counter()
    for line in path.read_text().splitlines():
        f = line.split()
        if not f:
            continue
        if f[0] == 'v':
            vertices.append(tuple(float(f[a+1])+pivot[a] for a in range(3)))
        elif f[0] == 'vt':
            uvs.append(tuple(map(float, f[1:])))
        elif f[0] == 'vn':
            normals.append(tuple(map(float, f[1:])))
        elif f[0] == 'f':
            assert len(f) == 4
            corners = []
            for token in f[1:]:
                v, t, n = [int(i)-1 for i in token.split('/')]
                corners.append(tuple(round(c, 6) for c in (*vertices[v], *uvs[t], *normals[n])))
            faces[tuple(corners)] += 1
    return vertices, faces


vertices, full = read_obj(assets / 'breath_frog.obj')
assert len(vertices) == 2138 and sum(full.values()) == 3892
assert abs(min(v[1] for v in vertices)) < 1e-7
assert abs(max(v[2] for v in vertices)-min(v[2] for v in vertices)-20.0001) < .00001
parts = re.findall(r'\{"(breath_frog_\w+\.obj)", ([^}]+)\}', (root/'system/FrogModelParts.h').read_text())
assert len(parts) == 5
combined = Counter()
for name, values in parts:
    x, y, z, min_y, reach = [float(v.strip().removesuffix('f')) for v in values.split(',')]
    points, faces = read_obj(assets/name, (x, y, -z))
    assert points and min(p[1] for p in points) >= -1e-7
    combined.update(faces)
assert full == combined, '部位分割で三角形・法線・UVが変化した'
mtl = (assets/'breath_frog.mtl').read_text()
assert 'map_Kd breath_frog_skin.png' in mtl
assert (assets/'breath_frog_skin.png').read_bytes().startswith(b'\x89PNG\r\n\x1a\n')

engine = r'''
#pragma once
#include <cmath>
struct Matrix {float x,y,z,yaw,scale;};
struct Vector3 {
    float x{},y{},z{};
    Vector3()=default;
    Vector3(float a,float b,float c):x(a),y(b),z(c){}
    static Vector3 Transform(Vector3 v,Matrix m) {
        float c=std::cos(m.yaw),s=std::sin(m.yaw);
        return {m.x+m.scale*(v.x*c+v.z*s),m.y+m.scale*v.y,m.z+m.scale*(-v.x*s+v.z*c)};
    }
};
struct SRT {
    Vector3 pos{},rot{},scale{1,1,1},pivot{};
    Matrix GetMatrix()const{return {pos.x,pos.y,pos.z,rot.y,scale.x};}
};
'''
checks = r'''
#include <cassert>
#include <array>
#include "gameobject/FrogDraw.h"
bool near(float a,float b){return std::abs(a-b)<.00003f;}
int main(){
    using namespace FrogWalk;
    InsectWalk::Gait gait;
    gait.advance(250000,STRIDE/4,STRIDE);
    auto l=limbPose(1,gait),r=limbPose(2,gait),hl=limbPose(3,gait),hr=limbPose(4,gait);
    assert(l.lift>.65f && near(l.lift,hr.lift));
    assert(r.lift==0 && hl.lift==0);
    gait.advance(500000,STRIDE/2,STRIDE);
    l=limbPose(1,gait);r=limbPose(2,gait);hl=limbPose(3,gait);hr=limbPose(4,gait);
    assert(r.lift>.65f && near(r.lift,hl.lift) && l.lift==0 && hr.lift==0);
    const auto phase=gait.phase(),weight=gait.weight();
    gait.advance(0,STRIDE);
    assert(gait.phase()==phase && gait.weight()==weight);
    for(int i=0;i<90;++i)gait.advance(16667,0);
    assert(gait.weight()==0 && limbPose(1,gait).lift==0 && limbPose(2,gait).yaw==0);
    // 距離・経過秒数が同じならFPSによらず同じ位相になる。
    InsectWalk::Gait a,b;
    for(int i=0;i<30;++i)a.advance(33333,STRIDE/30,STRIDE);
    for(int i=0;i<60;++i)b.advance(16667,STRIDE/60,STRIDE);
    assert(std::abs(std::remainder(a.phase()-b.phase(),InsectWalk::TAU))<.0001f);
    // 衝突で位置が変わらない場合は停止し、撃破状態は即座にリセットする。
    a.reset();a.observe(16667,0,0,0,2,true,STRIDE);
    for(int i=1;i<30;++i)a.observe(16667,float(i),0,0,2,true,STRIDE);
    assert(a.weight()>.99f);
    for(int i=0;i<90;++i)a.observe(16667,29,0,0,2,true,STRIDE);
    assert(a.weight()==0);
    a.observe(16667,30,0,0,2,true,STRIDE);a.observe(16667,30,0,0,2,false,STRIDE);
    assert(a.weight()==0);
    // 描画を何度実行しても状態を進めず、影と本体で同じ関節位置になる。
    SRT root;root.pos={31,7,-19};root.rot.y=1.2f;root.scale={2,2,2};
    std::array<SRT,5> first{},second{};int n=0;
    gait.reset();gait.advance(250000,STRIDE/4,STRIDE);
    forEachFrogDrawPose(root,gait,[&](const char*,const SRT& p){first[n++]=p;});
    assert(n==5);n=0;
    forEachFrogDrawPose(root,gait,[&](const char*,const SRT& p){second[n++]=p;});
    for(int i=0;i<5;++i){
        assert(near(first[i].pos.x,second[i].pos.x) && near(first[i].pos.y,second[i].pos.y));
        assert(near(first[i].rot.y,second[i].rot.y));
        const auto limb=limbPose(i,gait);
        auto expected=Vector3::Transform({PARTS[i].x,PARTS[i].y+limb.lift,PARTS[i].z},root.GetMatrix());
        assert(near(first[i].pos.x,expected.x) && near(first[i].pos.z,expected.z));
    }
}
'''
with tempfile.TemporaryDirectory(prefix='frog-walk-') as temp:
    d = Path(temp)
    for folder in ('gameobject','system'):
        (d/folder).mkdir()
    for name in ('system/FrogWalk.h','system/FrogModelParts.h','system/InsectWalk.h','gameobject/FrogDraw.h'):
        (d/name).write_bytes((root/name).read_bytes())
    (d/'system/transform.h').write_text(engine)
    (d/'check.cpp').write_text(checks)
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I',temp,str(d/'check.cpp'),'-o',str(d/'check')],check=True)
    subprocess.run([str(d/'check')],check=True)
print('Frog walking passed: geometry, UVs, normals, diagonal pairs, stop, pause, defeat, FPS and shadow poses.')
