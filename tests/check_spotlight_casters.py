"""Compile actual wall/puzzle draw paths with a recording renderer.

Check that spotlight depth includes actors and excludes scenery. Shared model
paths still follow state changes and preserve the depth shader/rasterizer.
Pixel filtering/projection is exercised separately on Direct3D WARP.
"""
from pathlib import Path
import math
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
source = (root / "scene/WallScene.cpp").read_text(encoding="utf-8-sig")


def block(marker):
    start = source.index(marker)
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


# Spotlight shadows belong to actors; walls, shutters, bridges and raised
# floors still receive illumination without blocking the local light.
spot_pass = block("if (*m_spotReady)")
for call in ("m_playerModel.draw(", "forEachStaticShadowCaster(", "DrawGeometryOnly()"):
    assert call in spot_pass, f"Spotlight is missing {call}"
for call in ("drawStageWalls(", "drawStagePuzzles(", "drawRaisedGeometryOnly("):
    assert call not in spot_pass, f"Scenery must not cast spotlight shadows: {call}"

# The shutter uses a closed textured cube, rather than a plane through the
# middle of a thick collider. Check every face, including the side walls.
shutter = root / "assets/model/kenney-factory/shutter-wall.obj"
vertices, faces, texcoords = [], [], []
for line in shutter.read_text(encoding="utf-8").splitlines():
    if line.startswith("v "):
        vertices.append(tuple(map(float, line.split()[1:4])))
    elif line.startswith("vt "):
        texcoords.append(tuple(map(float, line.split()[1:3])))
    elif line.startswith("f "):
        faces.append([tuple(map(int, v.split("/"))) for v in line.split()[1:]])
assert vertices and faces and texcoords
for axis in range(3):
    assert min(v[axis] for v in vertices) == -0.5
    assert max(v[axis] for v in vertices) == 0.5
areas = {}
for face in faces:
    assert all(1 <= t <= len(texcoords) for _, t, _ in face)
    points = [vertices[v - 1] for v, _, _ in face]
    axis = next(a for a in range(3) if all(abs(p[a] - points[0][a]) < 1e-7 for p in points))
    side = (axis, points[0][axis])
    assert abs(side[1]) == 0.5
    for j in range(1, len(points) - 1):
        a = [points[j][k] - points[0][k] for k in range(3)]
        b = [points[j + 1][k] - points[0][k] for k in range(3)]
        cross = (a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0])
        areas[side] = areas.get(side, 0) + math.sqrt(sum(c*c for c in cross)) * 0.5
assert len(areas) == 6 and all(math.isclose(area, 1, abs_tol=1e-6) for area in areas.values())
assert "map_Kd Textures/colormap.png" in shutter.with_suffix(".mtl").read_text()

stubs = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>
constexpr float PI = 3.14159265358979323846f;
struct Vector3 {
    float x{}, y{}, z{};
    Vector3 operator-() const { return {-x,-y,-z}; }
    Vector3 operator+(Vector3 b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vector3 operator-(Vector3 b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vector3 operator*(float k) const { return {x*k,y*k,z*k}; }
    float Dot(Vector3 b) const { return x*b.x+y*b.y+z*b.z; }
};
// Record the exact transform recipe passed to Renderer, including model pivots.
struct Matrix4x4 {
    std::vector<float> recipe;
    static Matrix4x4 CreateTranslation(Vector3 p) { return {{p.x,p.y,p.z}}; }
    Matrix4x4 operator*(Matrix4x4 b) const {
        auto out = *this;
        out.recipe.insert(out.recipe.end(), b.recipe.begin(), b.recipe.end());
        return out;
    }
};
struct SRT {
    Vector3 pos{}, rot{}, scale{1,1,1};
    Matrix4x4 GetMatrix() const {
        return {{pos.x,pos.y,pos.z,rot.x,rot.y,rot.z,scale.x,scale.y,scale.z}};
    }
};
struct Color {};
const Color MAP_BREAKABLE_WALL_COLOR, MAP_WALL_CONTACT_COLOR, MAP_FIXED_WALL_COLOR;
int stateChanges = 0;
struct CMaterial { void SetDiffuse(Color) { ++stateChanges; } void Update() { ++stateChanges; } };
struct CShader { void SetGPU() { ++stateChanges; } };
struct ShaderManager { template<class T> static T* Get(const char*) { static T value; return &value; } };
struct Draw { std::string id; std::vector<float> world; bool depth; };
std::vector<Draw> draws;
struct Renderer {
    static inline Matrix4x4 world;
    static void SetWorldMatrix(Matrix4x4* p) { world = *p; }
    static void DisableCulling(bool) { ++stateChanges; }
};
struct CStaticMeshRenderer {
    std::string id;
    void Draw() { draws.push_back({id,Renderer::world.recipe,false}); }
    void Draw(CMaterial&) { Draw(); }
    void DrawGeometryOnly() { draws.push_back({id,Renderer::world.recipe,true}); }
};
struct MeshManager {
    template<class T> static T* getRenderer(const char* id) {
        static T value; value.id = id; return &value;
    }
};
struct WallData { Vector3 pos{},rot{}; float width{},height{},depth{}; };
struct StageFloorMask { bool isRestricted(std::array<float,2> p) const { return p[1] < 0; } };
struct Wall {
    SRT pose; float width{60}, height{40};
    SRT getSRT() const { return pose; }
    float getwidth() const { return width; }
    float getheight() const { return height; }
};
struct RaisedFloorArea {
    Vector3 center; float width{},depth{},height{};
    bool matchesFootprint(float x,float z,float w,float d) const {
        return x==center.x && z==center.z && w==width && d==depth;
    }
};
struct PressureGateSettings { int fixedWallSlot{}; };
struct Bridge { std::vector<Vector3> bridgeTiles; Vector3 boardPilePosition; };
struct Settings { std::vector<PressureGateSettings> pressureGates; std::vector<RaisedFloorArea> raisedFloorAreas; std::vector<Bridge> bridgePuzzles; };
constexpr int WALLNUM=6, BREAKABLE_WALL_FIRST_INDEX=4, BOUNDARY_WALL_COUNT=1;
int getBreakableWallSlot(int i) { return i>=4 ? i-4 : -1; }
float getWallDepth(int, const Settings&) { return 20; }
struct Overlay { bool wallContact{false}; const Overlay& forIndex(int) const { return *this; } };
struct WallScene {
    std::array<std::shared_ptr<Wall>,WALLNUM> m_walls;
    std::array<int,2> m_breakableWallHealth{15,15};
    std::array<bool,WALLNUM> m_playerWallCollisionStates{};
    struct { Overlay fixedWalls; } m_debugOverlays;
    Settings m_stageSettings;
    StageFloorMask m_stageFloor;
    Vector3 m_playerRespawnPosition;
    CMaterial m_wallModelMaterial;
    int m_stageNumber=6;
    std::vector<int> m_bridgeDeliveredBoards, m_bridgeReservedBoards;
    std::vector<std::shared_ptr<Wall>> m_followerCars;
    struct FollowerState { int carryingBoardPuzzleIndex{-1}; };
    std::vector<FollowerState> m_followerCarStates;
    RaisedFloorArea getPressureSwitchSurface(size_t) const { return {{20,4,0},30,30,8}; }
    void drawStageWalls(bool depthOnly=false);
    void drawStagePuzzles(bool depthOnly=false);
};
'''

models_start = source.index("\tstruct StageModel")
models_end = source.index("\n\tstd::array<Load3DInfo", models_start)
actual = source[models_start:models_end] + "\n" + "\n".join(block(marker) for marker in (
    "void drawStageModel(", "void drawRockWall(",
    "void WallScene::drawStageWalls(", "void WallScene::drawStagePuzzles("))

checks = r'''
int main() {
    assert(std::string(SHUTTER_MODEL.id)=="shutter-wall.obj");
    assert(SHUTTER_MODEL.center.x==0 && SHUTTER_MODEL.center.y==0 && SHUTTER_MODEL.center.z==0);
    assert(SHUTTER_MODEL.size.x==1 && SHUTTER_MODEL.size.y==1 && SHUTTER_MODEL.size.z==1);
    WallScene scene;
    for (int i=0;i<WALLNUM;++i) {
        scene.m_walls[i]=std::make_shared<Wall>();
        scene.m_walls[i]->pose.pos={float(i*100),20,0};
        scene.m_walls[i]->pose.rot.y=PI/3;
    }
    scene.m_walls[4]->width=240; // Three rock sections with the same facing in both passes.
    scene.m_walls[5]->width=0;
    scene.m_stageSettings.pressureGates.push_back({1});
    scene.m_stageSettings.raisedFloorAreas.push_back({{300,20,0},60,20,40});
    scene.m_stageSettings.bridgePuzzles.push_back({{{0,0,50},{0,0,100}},{-50,0,0}});
    scene.m_bridgeDeliveredBoards={3}; scene.m_bridgeReservedBoards={1};
    scene.m_followerCars={std::make_shared<Wall>()};
    scene.m_followerCars[0]->pose.pos={10,0,20};
    scene.m_followerCarStates={{0}};
    auto frame=[&](bool depth) {
        draws.clear(); stateChanges=0;
        scene.drawStageWalls(depth); scene.drawStagePuzzles(depth);
        if (depth) assert(stateChanges==0); // Do not replace the depth shader/rasterizer.
        else assert(stateChanges>0);
        return draws;
    };
    auto sameGeometry=[&]() {
        const auto visible=frame(false), shadow=frame(true);
        assert(visible.size()==shadow.size());
        for (size_t i=0;i<visible.size();++i) {
            assert(visible[i].id==shadow[i].id && visible[i].world==shadow[i].world);
            assert(!visible[i].depth && shadow[i].depth);
        }
        return shadow;
    };
    const auto initial=sameGeometry();
    assert(initial.size()==15); // 2 fixed, 1 shutter, 3 rocks, 8 boards, 1 switch.
    scene.m_breakableWallHealth[0]=0;
    const auto broken=sameGeometry();
    assert(broken.size()==initial.size()-3);
    scene.m_walls[2]->pose.pos.y+=25;
    const auto opened=sameGeometry();
    assert(opened.size()==broken.size() && opened[2].world!=broken[2].world);
    scene.m_followerCars[0]->pose.pos.x+=20;
    const auto carried=sameGeometry();
    assert(carried[carried.size()-2].world!=opened[opened.size()-2].world);
    scene.m_followerCarStates[0].carryingBoardPuzzleIndex=-1;
    scene.m_bridgeDeliveredBoards={8}; scene.m_bridgeReservedBoards={0};
    const auto built=sameGeometry();
    assert(built.size()==carried.size()); // All boards now form the bridge, none in transit.
    for (size_t i=3;i<built.size()-1;++i) assert(built[i].world[4]==0.8f);
}
'''
with tempfile.TemporaryDirectory() as temp:
    cpp = Path(temp) / "spotlight.cpp"
    exe = Path(temp) / "spotlight"
    cpp.write_text(stubs + actual + checks, encoding="utf-8")
    subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print("Actor-only spotlight shadows, solid shutter bounds, wall destruction and bridge delivery passed.")
