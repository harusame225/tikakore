"""アリ・コガネムシの形状保存、接地、交互歩行と停止・空中の遷移を検証する。"""
from collections import Counter, defaultdict
import importlib.util
import itertools
import math
from pathlib import Path
import re
import subprocess
import tempfile
from enemy_test_support import block

root = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("insect_split", root / "tools/split_insect_models.py")
splitter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(splitter)
header = (root / "system/InsectModelParts.h").read_text()


def geometry_check(name, label):
    source = splitter.read_obj(root / f"assets/model/{name}.obj")
    section = header.split(label, 1)[1].split("}};", 1)[0]
    parts = re.findall(r'\{"([^"]+)", ([^}]+)\}', section)
    assert len(parts) == 7
    if label == "BEETLE_PARTS":
        head = re.search(r'BEETLE_HEAD\{"([^"]+)", ([^}]+)\}', header)
        assert head
        parts.append(head.groups())

    buckets = defaultdict(list)
    for position in source[0]:
        buckets[tuple(math.floor(c * 10000) for c in position)].append(position)

    def restore(position):
        key = tuple(math.floor(c * 10000) for c in position)
        candidates = [p for delta in itertools.product((-1, 0, 1), repeat=3)
                      for p in buckets.get(tuple(key[a] + delta[a] for a in range(3)), ())]
        closest = min(candidates, key=lambda p: sum((p[a] - position[a])**2 for a in range(3)))
        assert max(abs(closest[a] - position[a]) for a in range(3)) < 2e-8
        return closest

    def canonical(mesh, pivot=(0, 0, 0)):
        positions, uv, normals, faces = mesh
        return Counter((material, tuple(
            (restore(tuple(positions[v][a] + pivot[a] for a in range(3))),
             uv[t], normals[n]) for v, t, n in face)) for material, face in faces)

    expected = canonical(source)
    actual = Counter()
    all_points = []
    for part, (filename, constants) in enumerate(parts):
        x, y, z, reach = [float(v.strip().removesuffix("f")) for v in constants.split(",")]
        mesh = splitter.read_obj(root / "assets/model" / filename)
        actual.update(canonical(mesh, (x, y, -z)))
        all_points.append(mesh[0])
        if part == 7:
            # 首の上下動の全振幅でも、口元や触角が地面に潜らない。
            assert x == 0 and reach == 0
            for step in range(117):
                pitch = -0.40 + step * 0.005
                for _, py, pz in mesh[0]:
                    height = y + py * math.cos(pitch) + pz * math.sin(pitch)
                    assert height >= -2e-7, (filename, pitch, height)
        elif part:
            # 元の6本の脚は左右で分離され、前・中・後の正しい支点を持つ。
            assert x < 0 if part <= 3 else x > 0
            assert reach > 2
            for step in range(129):
                phase = step / 128 * math.tau + (math.pi if part % 2 == 0 else 0)
                side = -1 if part <= 3 else 1
                raised = max(0, math.sin(phase))
                roll = side * 0.65 / reach * raised**2
                for px, py, _ in mesh[0]:
                    height = y + px * math.sin(roll) + py * math.cos(roll)
                    assert height >= -2e-7, (filename, phase, height)
    assert actual == expected, "分割で三角形・色・UV・法線・面の向きが変化した"
    assert sum(map(len, all_points)) == len(source[0]), "頂点の欠落または重複"


geometry_check("follower_ant", "ANT_PARTS")
geometry_check("normal_beetle", "BEETLE_PARTS")

# 元OBJだけから同じ分割モデルと支点を再生成できることを確認する。
with tempfile.TemporaryDirectory(prefix="insect-assets-") as temp:
    destination = Path(temp)
    (destination / "assets/model").mkdir(parents=True)
    (destination / "system").mkdir()
    for name in ("follower_ant.obj", "normal_beetle.obj"):
        (destination / "assets/model" / name).write_bytes((root / "assets/model" / name).read_bytes())
    splitter.ROOT = destination
    splitter.main()
    for path in (destination / "assets/model").glob("*.obj"):
        assert path.read_bytes() == (root / "assets/model" / path.name).read_bytes()
    assert (destination / "system/InsectModelParts.h").read_bytes() == (root / "system/InsectModelParts.h").read_bytes()

engine = r'''
#pragma once
#include <cmath>
struct Matrix4x4;
struct Vector3 {
    float x{}, y{}, z{};
    Vector3()=default;
    Vector3(float a,float b,float c):x(a),y(b),z(c){}
    static Vector3 Transform(Vector3, const Matrix4x4&);
};
struct Matrix4x4 { Vector3 pos,rot,scale; };
struct SRT {
    Vector3 pos{},rot{},scale{1,1,1},pivot{};
    Matrix4x4 GetMatrix() const { return {pos,rot,scale}; }
};
inline Vector3 Vector3::Transform(Vector3 p, const Matrix4x4& m) {
    const float x=p.x*m.scale.x,y=p.y*m.scale.y,z=p.z*m.scale.z;
    const float cx=std::cos(m.rot.x),sx=std::sin(m.rot.x);
    const float cy=std::cos(m.rot.y),sy=std::sin(m.rot.y);
    const float cz=std::cos(m.rot.z),sz=std::sin(m.rot.z);
    const float xx=x*cz-y*sz, yy=x*sz+y*cz;
    const float yyy=yy*cx-z*sx, zz=yy*sx+z*cx;
    return {xx*cy+zz*sy+m.pos.x,yyy+m.pos.y,-xx*sy+zz*cy+m.pos.z};
}
'''

checks = r'''
#include <cassert>
#include <limits>
#include <string>
#include "gameobject/InsectDraw.h"
#include "gameobject/LocustDraw.h"
#include "system/FrogWalk.h"
using namespace InsectWalk;
bool near(float a,float b) {return std::abs(a-b)<0.00005f;}
int main() {
    Gait gait;
    assert(gait.weight()==0);
    gait.advance(1000000,ANT_STRIDE/4);
    // A組だけが持ち上がり、B組は接地する。左右の回転符号は反転する。
    for(int p:{1,3,5}) assert(std::abs(limbPose(p,gait,4,ANT_STRIDE).roll)>0.1f);
    for(int p:{2,4,6}) assert(std::abs(limbPose(p,gait,4,ANT_STRIDE).roll)<0.00001f);
    assert(limbPose(1,gait,4,ANT_STRIDE).roll<0);
    assert(limbPose(5,gait,4,ANT_STRIDE).roll>0);
    gait.advance(1000000,ANT_STRIDE/2);
    for(int p:{2,4,6}) assert(std::abs(limbPose(p,gait,4,ANT_STRIDE).roll)>0.1f);
    for(int p:{1,3,5}) assert(std::abs(limbPose(p,gait,4,ANT_STRIDE).roll)<0.00001f);
    assert(limbPose(0,gait,0,ANT_STRIDE).yaw==0);
    const float phase=gait.phase(),weight=gait.weight();
    gait.advance(0,100);
    assert(gait.phase()==phase && gait.weight()==weight);
    gait.advance(16667,0);
    assert(gait.phase()==phase && gait.weight()<weight && gait.weight()>0);
    gait.advance(2000000,0);
    assert(gait.weight()==0);
    for(int fps:{30,60,120}) for(float cycles:{2.25f,100.25f}) {
        Gait sampled,whole;
        whole.advance(1000000,ANT_STRIDE*cycles);
        for(int i=0;i<fps;++i)sampled.advance(1000000/fps,ANT_STRIDE*cycles/fps);
        assert(std::abs(std::remainder(sampled.phase()-whole.phase(),TAU))<0.002f);
        assert(near(sampled.weight(),whole.weight()));
    }
    Gait other;
    assert(other.weight()==0);
    other.advance(1000000,std::numeric_limits<float>::quiet_NaN());
    assert(std::isfinite(other.phase()) && other.weight()==0);
    // 見た目の大きさが違っても、同じ体長分の移動で同じ歩数になる。
    Gait small,large;
    small.observe(1000000,0,0,0,.4f,true);
    large.observe(1000000,0,0,0,2,true);
    small.observe(1000000,.6f,0,0,.4f,true);
    large.observe(1000000,3,0,0,2,true);
    assert(near(small.phase(),large.phase()) && small.weight()>.99f);
    // 投擲、着地、瞬間移動で歩数を飛ばさず、次の地上移動から再開する。
    small.observe(1000000,200,0,0,.4f,false);
    assert(small.weight()==0);
    small.observe(1000000,400,0,0,.4f,true);
    assert(small.weight()==0);
    small.observe(1000000,400.6f,0,0,.4f,true);
    assert(small.weight()>.99f);
    small.observe(1000000,10000,0,0,.4f,true);
    assert(small.weight()==0);
    Gait turn;
    turn.observe(1000000,0,0,0,1,true);
    turn.observe(1000000,0,0,TAU/8,1,true);
    assert(turn.weight()>.99f);
    // 全体の回転・拡縮が支点にも適用され、空中の静止姿勢でパーツが分離しない。
    Gait rest;
    for(const auto* parts:{&ANT_PARTS,&BEETLE_PARTS}) {
        SRT root;root.pos={100,50,200};root.scale={2,2,2};root.rot={.3f,TAU/4,.5f};
        int count=0;
        forEachInsectDrawPose(root,rest,*parts,ANT_STRIDE,[&](const char* id,const SRT& pose) {
            const auto& p=(*parts)[count++];
            assert(std::string(id)==p.meshId);
            Vector3 local{.4f,-.5f,.7f};
            const auto actual=Vector3::Transform(local,pose.GetMatrix());
            const auto expected=Vector3::Transform({local.x+p.x,local.y+p.y,local.z+p.z},root.GetMatrix());
            assert(near(actual.x,expected.x) && near(actual.y,expected.y) && near(actual.z,expected.z));
        });
        assert(count==7);
        assert(rest.phase()==0 && rest.weight()==0);
    }
    SRT root;root.pos={100,0,200};root.scale={2,2,2};root.rot.y=TAU/4;
    for(float pitch:{0.18f,-0.40f,-0.30f,0.0f}) {
        int count=0;
        forEachBeetleDrawPose(root,rest,pitch,[&](const char* id,const SRT& pose) {
            if(count<7) {
                assert(std::string(id)==BEETLE_PARTS[count].meshId);
                assert(pose.rot.x==root.rot.x && pose.rot.y==root.rot.y);
            } else {
                assert(std::string(id)==BEETLE_HEAD.meshId);
                assert(near(pose.rot.x,pitch) && pose.rot.y==root.rot.y);
                assert(near(pose.pos.x,root.pos.x+BEETLE_HEAD.z*2));
                assert(near(pose.pos.y,BEETLE_HEAD.y*2) && near(pose.pos.z,root.pos.z));
            }
            ++count;
        });
        assert(count==8);
    }
}
'''

# シーン本体の振り分けを実行し、投擲・保持・接続・運搬の状態を確認する。
integration = r'''
#include <memory>
#include <string_view>
#include <vector>
struct Actor {
    SRT pose;
    InsectWalk::Gait gait;
    const char* model{"normal_beetle.obj"};
    SRT getSRT() const {return pose;}
    InsectWalk::Gait& walkGait(){return gait;}
    InsectWalk::Gait& insectGait(){return gait;}
    const char* meshId() const {return model;}
    bool isAirborne() const {return false;}
};
struct FollowerState {
    bool isThrown{},reward{};
    int attachedEnemyIndex{-1},attachedBreakableWallSlot{-1};
    bool isLaunchingReward() const {return reward;}
};
struct WallScene {
    std::vector<std::shared_ptr<Actor>> m_followerCars,m_enemies;
    std::vector<FollowerState> m_followerCarStates;
    std::vector<int> m_bossEnemyHealth;
    int m_throwingFollowerIndex{-1};
    float getFollowerSupportHeight(Vector3) const {return 0;}
    void updateInsectAnimations(uint64_t);
};
''' + block((root / "scene/WallScene.cpp").read_text(encoding="utf-8-sig"), "void WallScene::updateInsectAnimations(")
checks = checks.replace("int main() {", integration + r'''
void integrationChecks() {
    WallScene scene;
    for(int i=0;i<7;++i)scene.m_followerCars.push_back(std::make_shared<Actor>());
    scene.m_followerCarStates.resize(7);
    scene.m_followerCarStates[1].isThrown=true;
    scene.m_followerCarStates[2].reward=true;
    scene.m_throwingFollowerIndex=3;
    scene.m_followerCarStates[4].attachedEnemyIndex=0;
    scene.m_followerCarStates[5].attachedBreakableWallSlot=0;
    scene.m_followerCars[6]->pose.pos.y=2; // 地面より上を落下中。
    scene.m_enemies={std::make_shared<Actor>(),std::make_shared<Actor>(),std::make_shared<Actor>()};
    scene.m_enemies[1]->model="wander_locust.obj";
    scene.m_enemies[2]->model="breath_frog.obj";
    scene.m_bossEnemyHealth={30,30,30};
    scene.updateInsectAnimations(16667);
    for(int frame=0;frame<20;++frame) {
        for(auto& actor:scene.m_followerCars)actor->pose.pos.x+=.1f;
        for(auto& actor:scene.m_enemies)actor->pose.pos.x+=.1f;
        scene.updateInsectAnimations(16667);
    }
    assert(scene.m_followerCars[0]->gait.weight()>.99f);
    for(int i=1;i<7;++i)assert(scene.m_followerCars[i]->gait.weight()==0);
    assert(scene.m_enemies[0]->gait.weight()>.99f && scene.m_enemies[1]->gait.weight()>.99f);
    assert(scene.m_enemies[2]->gait.weight()>.99f);
    const float frogPhase=scene.m_enemies[2]->gait.phase();
    for(int frame=0;frame<90;++frame)scene.updateInsectAnimations(16667);
    assert(scene.m_enemies[2]->gait.weight()==0 && scene.m_enemies[2]->gait.phase()==frogPhase);
    scene.m_bossEnemyHealth[0]=0;
    scene.m_bossEnemyHealth[2]=0;
    scene.updateInsectAnimations(16667);
    assert(scene.m_enemies[0]->gait.weight()==0 && scene.m_enemies[2]->gait.weight()==0);
    // 運搬中は実移動から歩数を得るため、setMove(0)でも歩行を継続できる。
    const float old=scene.m_followerCars[0]->gait.phase();
    scene.m_followerCars[0]->pose.pos.z+=.1f;
    scene.updateInsectAnimations(16667);
    assert(scene.m_followerCars[0]->gait.phase()!=old);
}
int main() {
    integrationChecks();
    const auto locust = [](const Gait& walk, float phase) {
        std::array<SRT,11> parts{};
        size_t i=0;
        forEachLocustDrawPose(SRT{},walk,phase,[&](const char* id,const SRT& p) {
            assert(i<parts.size() && std::string(id)==Locust::PARTS[i].meshId);
            parts[i++]=p;
        });
        assert(i==parts.size());
        for(size_t hip:{3u,8u}) {
            const auto& a=Locust::PARTS[hip];
            const auto& b=Locust::PARTS[hip+1];
            auto knee=Vector3::Transform({b.x-a.x,b.y-a.y,b.z-a.z},parts[hip].GetMatrix());
            const auto& shin=parts[hip+1].pos;
            assert(near(knee.x,shin.x) && near(knee.y,shin.y) && near(knee.z,shin.z));
        }
        return parts;
    };
    Gait walk;
    walk.advance(1000000,LOCUST_STRIDE*.25f,LOCUST_STRIDE);
    auto firstStep=locust(walk,0);
    assert(firstStep[1].rot.z<0 && firstStep[3].rot.z<0 && firstStep[7].rot.z>0);
    assert(near(firstStep[2].rot.z,0) && near(firstStep[6].rot.z,0));
    walk.advance(1000000,LOCUST_STRIDE*.5f,LOCUST_STRIDE);
    auto nextStep=locust(walk,0);
    assert(nextStep[2].rot.z<0 && nextStep[6].rot.z>0 && nextStep[8].rot.z>0);
    auto kick=locust({},.16f), glide=locust({},.5f), land=locust({},.82f);
    assert(kick[0].rot.x>0 && kick[3].rot.x-kick[4].rot.x>1.5f);
    assert(glide[5].rot.y<0 && glide[10].rot.y>0 && land[0].rot.x<0);
    for(auto& part:locust({},1))assert(near(part.rot.x,0) && near(part.rot.y,0));

''')

with tempfile.TemporaryDirectory(prefix="insect-walk-") as temp:
    directory = Path(temp)
    (directory / "system").mkdir()
    (directory / "gameobject").mkdir()
    for name in ("system/InsectWalk.h", "system/InsectModelParts.h", "gameobject/InsectDraw.h", "system/FrogWalk.h", "system/FrogModelParts.h", "gameobject/LocustDraw.h"):
        (directory / name).write_bytes((root / name).read_bytes())
    (directory / "system/transform.h").write_text(engine)
    cpp, exe = directory / "check.cpp", directory / "check"
    cpp.write_text(checks)
    subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-I", temp, str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print("Insect walking passed: original geometry, materials, ground clearance, alternating tripods, stopping, air, turns, FPS and poses.")
