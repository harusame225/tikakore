"""WallScene.cppのマップ設定を使い、運搬と敵のC++回帰テストを実行する。

Python 3とg++が必要。DirectXやプロジェクト内の生成ファイルは不要。
"""
from pathlib import Path
import math
import re
import subprocess
import tempfile
from enemy_test_support import block

root = Path(__file__).resolve().parent.parent
scene = (root / "scene/WallScene.cpp").read_text(encoding="utf-8-sig")
header = (root / "scene/WallScene.h").read_text(encoding="utf-8-sig")
enemy = (root / "gameobject/enemy.cpp").read_text(encoding="utf-8-sig")
stage6 = (root / "scene/Stage6.cpp").read_text(encoding="utf-8-sig")
stage1 = (root / "scene/Stage1.cpp").read_text(encoding="utf-8-sig")
stage5 = (root / "scene/Stage5.cpp").read_text(encoding="utf-8-sig")
stage2 = (root / "scene/Stage2.cpp").read_text(encoding="utf-8-sig")
layouts = stage6 + "\n" + stage1 + "\n" + stage5 + "\n" + stage2


def number(text):
    text = text.strip().removesuffix("f")
    return math.pi * float(text.split("*")[1]) if "PI" in text else float(text)


def array(name, source=layouts):
    start = source.index(name)
    return source[start:source.index(";", start)]


def walls(name):
    result = []
    pattern = r"Vector3\(([^)]+)\),\s*([^,]+),\s*([^,]+),\s*([^,]+),\s*([^,}]+)"
    for position, yaw, width, height, depth in re.findall(pattern, array(name)):
        x, _, z = map(number, position.split(","))
        result.append(f"{{ {{ {x}f, {z}f }}, {number(yaw)}f, {number(width)}f, {number(depth)}f }}")
    return result


def positions(name, source=layouts):
    result = []
    for position in re.findall(r"Vector3\(([^)]+)\)", array(name, source)):
        x, _, z = map(number, position.split(","))
        result.append(f"{{ {x}f, {z}f }}")
    return result


def wander_spawns(floor):
    source=(root/'gameobject/WanderEnemy.cpp').read_text(encoding='utf-8-sig')
    routes=block(source, f'const std::vector<std::vector<Vector3>> FLOOR{floor}_ROUTES')
    points=re.findall(r'\{\s*\{\s*([-0-9.]+),\s*([-0-9.]+),\s*([-0-9.]+)\s*\}',routes)
    return [f'{{{float(x)}f,{float(z)}f}}' for x,_,z in points]

# シャッターを開放した状態。高台の上の運搬は初期化テストで高さも含めて確認する。
fixed = walls("FIXED_INTERIOR_WALL_SETTINGS")[3:]
broken = walls("BREAKABLE_WALL_SETTINGS")
assert len(fixed) <= int(re.search(r"FIXED_INTERIOR_WALL_COUNT = (\d+)", header)[1])
assert len(broken) <= int(re.search(r"BREAKABLE_WALL_COUNT = (\d+)", header)[1])
width = number(re.search(r"FIELD_SIZE_X = ([^;]+)", scene)[1])
depth = number(re.search(r"FIELD_SIZE_Z = ([^;]+)", scene)[1])
wall_depth = number(re.search(r"WALL_COLLISION_DEPTH = ([^;]+)", scene)[1])
perimeter = [
    f"{{ {{ 0, {-depth / 2}f }}, 0, {width + wall_depth * 2}f, {wall_depth}f }}",
    f"{{ {{ 0, {depth / 2}f }}, 0, {width + wall_depth * 2}f, {wall_depth}f }}",
    f"{{ {{ {-width / 2}f, 0 }}, {math.pi / 2}f, {depth + wall_depth * 2}f, {wall_depth}f }}",
    f"{{ {{ {width / 2}f, 0 }}, {math.pi / 2}f, {depth + wall_depth * 2}f, {wall_depth}f }}",
]
base_x, _, base_z = map(number, re.search(r"6, Vector3\(([^)]+)\)", stage6)[1].split(","))
exit_x, _, exit_z = map(number, re.search(r"6, Vector3\([^)]+\), Vector3\(([^)]+)\)", stage6)[1].split(","))
fixture = "\n".join([
    "const std::vector<Wall> mapFixedWalls{ " + ",\n".join(perimeter + fixed) + " };",
    "const std::vector<Wall> mapBreakableWalls{ " + ",\n".join(broken) + " };",
    "const std::vector<Point> mapItems{ " + ",".join(positions("COLLECTIBLE_START_POSITIONS")) + " };",
    "const std::vector<Point> mapEnemies{ " + ",".join(positions("ENEMY_START_POSITIONS", enemy) + wander_spawns(6)) + " };",
    f"const Point mapBase{{ {base_x}f, {base_z}f }};",
    f"const Point mapExit{{ {exit_x}f, {exit_z}f }};",
])

# ステージ1固有の壁と出現位置のデータを、共通の経路探索で使用する。
fixture += "\n".join([
    "\nconst std::vector<Wall> stage1FixedWalls{ " + ",\n".join(walls("STAGE1_FIXED_WALL_SETTINGS")) + " };",
    "const std::vector<Wall> stage1BreakableWalls{ " + ",".join(walls("STAGE1_BREAKABLE_WALL_SETTINGS")) + " };",
    "const std::vector<Point> stage1Items{ " + ",".join(positions("STAGE1_COLLECTIBLE_START_POSITIONS")) + " };",
    "const std::vector<Point> stage1Enemies{ " + ",".join(positions("STAGE1_ENEMY_START_POSITIONS")) + " };",
])
for name, pattern in (("stage1Base", r"1, Vector3\(([^)]+)\)"),
                      ("stage1Exit", r"1, Vector3\([^)]+\), Vector3\(([^)]+)\)")):
    x, _, z = map(number, re.search(pattern, stage1)[1].split(","))
    fixture += f"\nconst Point {name}{{ {x}f, {z}f }};"

fixture += "\n".join([
    "\nconst std::vector<Wall> stage5FixedWalls{ " + ",\n".join(perimeter + walls("STAGE5_FIXED_WALL_SETTINGS")) + " };",
    "const std::vector<Wall> stage5BreakableWalls{ " + ",".join(walls("STAGE5_BREAKABLE_WALL_SETTINGS")) + " };",
    "const std::vector<Point> stage5Items{ " + ",".join(positions("STAGE5_COLLECTIBLE_START_POSITIONS")) + " };",
    "const std::vector<Point> stage5Enemies{ " + ",".join(positions("STAGE5_ENEMY_START_POSITIONS") + wander_spawns(5) + ["{-100, -200}", "{400, 300}"]) + " };",
])
for name, pattern in (("stage5Base", r"5, Vector3\(([^)]+)\)"),
                      ("stage5Exit", r"5, Vector3\([^)]+\), Vector3\(([^)]+)\)")):
    x, _, z = map(number, re.search(pattern, re.sub(r"\s+", " ", re.sub(r"//[^\n]*", "", stage5)))[1].split(","))
    fixture += f"\nconst Point {name}{{ {x}f, {z}f }};"

fixture += "\n".join([
    "\nconst std::vector<Wall> stage2FixedWalls{ " + ",\n".join(perimeter + walls("STAGE2_FIXED_WALL_SETTINGS")) + " };",
    "const std::vector<Wall> stage2BreakableWalls{ " + ",".join(walls("STAGE2_BREAKABLE_WALL_SETTINGS")) + " };",
    "const std::vector<Point> stage2Items{ " + ",".join(positions("STAGE2_COLLECTIBLE_START_POSITIONS")) + " };",
    "const Point stage2Base{0,400}; const Point stage2Exit{0,-450};",
])

with tempfile.TemporaryDirectory(prefix="transport-check-") as temporary:
    directory = Path(temporary)
    (directory / "transport_map_fixture.h").write_text(fixture)
    for source in ("transport_navigation_tests.cpp", "enemy_navigation_tests.cpp"):
        executable = directory / Path(source).stem
        subprocess.run([
            "g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-O2",
            "-I", temporary, str(root / "tests" / source),
            "-o", str(executable),
        ], check=True)
        subprocess.run([str(executable)], check=True)

    # エンジンの基底部分だけをスタブ化し、実際のフォロワークラスをコンパイルする。
    (directory/'gameobject').mkdir(); (directory/'system').mkdir()
    (directory/'gameobject/gameobject.h').write_text('''
#pragma once
#include <cstdint>
struct Vector3 { float x{},y{},z{}; Vector3()=default; Vector3(float a,float b,float c):x(a),y(b),z(c){} };
struct SRT { Vector3 pos{},rot{},scale{1,1,1}; };
struct IScene {};
struct gameobject {
    explicit gameobject(IScene*) {} virtual ~gameobject()=default;
    virtual void init(){} virtual void update(uint64_t){} virtual void draw(uint64_t){} virtual void dispose(){}
    SRT getSRT()const{return m_srt;} void setSRT(const SRT& s){m_srt=s;}
    SRT m_srt;
};
''')
    for name in ('IScene.h','commontypes.h'):
        (directory/'system'/name).write_text('#pragma once\n#include "../gameobject/gameobject.h"\n')
    for name in ('EnemyNavigation.h','TransportNavigation.h','InsectWalk.h'):
        (directory/'system'/name).write_bytes((root/'system'/name).read_bytes())
    for name in ('FollowerCar.h','FollowerCar.cpp'):
        (directory/'gameobject'/name).write_bytes((root/'gameobject'/name).read_bytes())
    executable=directory/'follower_navigation_tests'
    subprocess.run(['g++','-std=c++17','-O2','-Wall','-Wextra','-Werror','-Wno-unused-parameter',
        '-I',temporary,str(root/'tests/follower_navigation_tests.cpp'),str(directory/'gameobject/FollowerCar.cpp'),
        '-o',str(executable)],check=True)
    subprocess.run([str(executable)],check=True)

