"""Compile the actual tuning blocks and camera code without the DirectX runtime.

Minimal math/render stubs check the camera's positions and projection arguments;
this does not replace a Visual Studio build or a rendered gameplay check.
"""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent


def read(path):
    data = (root / path).read_bytes()
    try:
        return data.decode("utf-8-sig")
    except UnicodeDecodeError:
        return data.decode("cp932")


def block(source, marker):
    start = source.index(marker)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def without_includes(source):
    return re.sub(r"^\s*#(?:include|pragma)[^\n]*", "", source, flags=re.M)


scene = read("scene/WallScene.cpp")
scene_header = read("scene/WallScene.h")
player = read("gameobject/player.cpp")
enemy = read("gameobject/enemy.cpp")
camera = read("system/camera.cpp")
player_header = read("gameobject/player.h")
enemy_header = read("gameobject/enemy.h")

# Each consumer must use the new source of truth, including recall and real throws.
assert "followerSettings.throw" not in scene
assert scene.count("throwSettings.throwHorizontalSpeed") == 3
assert "throwSettings.throwGravity * frameScale" in scene
assert "throwSettings.guideMarkerRadius" in scene
assert "BOSS_ENEMY_SETTINGS" not in scene and "ENEMYMAX" not in scene_header
assert "m_isTopDownCamera = cameraSettings.startTopDown;" in scene
assert "m_isTopDownCamera = !m_isTopDownCamera;" in scene
assert "cameraSettings.topDownWheelAngleStepDegrees" in scene
assert scene.count("m_camera.FollowPlayer(") == 1  # Shared wall adapter.
assert "updateGameplayCamera(deltatime);" in block(scene, "void WallScene::update(")
assert "updateGameplayCamera(0, true);" in block(scene, "void WallScene::initializeStage(")
assert scene.count("hasDamagedBossThisThrow.assign(") == 2  # Spawn and a new throw.

stubs = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <span>
#include <tuple>
#include <vector>
#include "system/EnemyNavigation.h"
constexpr float PI = 3.14159265359f;
struct Vector3 {
    float x{}, y{}, z{};
    Vector3() = default;
    Vector3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vector3 operator+(Vector3 b) const { return {x+b.x, y+b.y, z+b.z}; }
    Vector3 operator-(Vector3 b) const { return {x-b.x, y-b.y, z-b.z}; }
    Vector3 operator*(float k) const { return {x*k, y*k, z*k}; }
};
struct Color { float r,g,b,a; Color(float w,float x,float y,float z):r(w),g(x),b(y),a(z){} };
struct Matrix4x4 { float first{}, second{}, third{}, fourth{}; };
namespace DirectX {
    float XMConvertToRadians(float value) { return value * PI / 180.0f; }
    Matrix4x4 XMMatrixLookAtLH(Vector3 eye, Vector3 focus, Vector3) {
        assert(std::isfinite(eye.x) && std::isfinite(eye.y) && std::isfinite(eye.z));
        assert(std::hypot(eye.x-focus.x,eye.z-focus.z)>0.0001f);
        return {eye.x, eye.y, eye.z, 1};
    }
    Matrix4x4 XMMatrixPerspectiveFovLH(float fov,float aspect,float nearPlane,float farPlane) {
        assert(std::isfinite(fov) && aspect > 0 && nearPlane > 0 && farPlane > nearPlane);
        return {fov,aspect,nearPlane,farPlane};
    }
}
struct Application { static int GetWidth(){return 1920;} static int GetHeight(){return 1080;} };
struct Renderer {
    static void SetViewMatrix(const Matrix4x4*){}
    static void SetProjectionMatrix(const Matrix4x4*){}
    static void SetWorldViewProjection2D(){}
};
'''
types = block(player_header, "struct PlayerThrowSettings") + ";\n"
types += block(enemy_header, "struct EnemySettings") + ";\n"
types += block(enemy_header, "struct EnemyAttackSettings") + ";\n"
types += "class player { public: static float getThrowSelectionRadius(); static const PlayerThrowSettings& getThrowSettings(); };\n"
types += "class enemy { public: static float getVisionRange(); static const EnemySettings& getSettings(); static const std::vector<Vector3>& getSpawnPositions(); };\n"
types += without_includes(read("system/camera.h"))
player_code = block(player, "namespace") + "\n"
for marker in ("float player::getThrowSelectionRadius", "const PlayerThrowSettings& player::getThrowSettings"):
    player_code += block(player, marker) + "\n"
player_code += block(scene, "float calculateMaximumThrowDistance") + "\n"
enemy_code = block(enemy, "namespace") + "\n"
for marker in ("float enemy::getVisionRange", "const EnemySettings& enemy::getSettings", "const std::vector<Vector3>& enemy::getSpawnPositions"):
    enemy_code += block(enemy, marker) + "\n"

# Compile the real dynamic enemy-state declarations and allocation statements.
state_names = ("m_enemies", "m_enemyChaseRoutes", "m_playerEnemyCollisionStates", "m_bossEnemyHealth",
               "m_bossEnemyDamageBarHealth", "m_bossEnemyDamageBarDelay", "m_bossEnemyTargetIndices")
declarations = "\n".join(re.search(r"[^\n]*\b" + name + r"[{}]*;", scene_header)[0] for name in state_names)
allocation = scene[scene.index("const auto& enemyStartPositions ="):scene.index("\n\tfor (size_t bossIndex = 0; bossIndex < enemyCount;")]
enemy_state = "constexpr int BOSS_TARGET_NONE = -2;\nstruct EnemyState {\n" + declarations
enemy_state += "\nvoid init(){ struct { const std::vector<Vector3>& enemies; std::vector<std::vector<Vector3>> wanderRoutes{}; std::vector<Vector3> breathEnemies{}; } stageSettings{enemy::getSpawnPositions()};\n" + allocation + "}\n};\n"
access_checks = "\n".join(
    f"std::ignore = {kind}::{getter}().{field};"
    for prefix, kind, getter in (("throwSettings", "player", "getThrowSettings"),
                                 ("enemySettings", "enemy", "getSettings"),
                                 ("cameraSettings", "Camera", "getSettings"))
    for field in sorted(set(re.findall(prefix + r"\.([a-zA-Z0-9_]+)", scene)))
)
checks = r'''
bool near(float a, float b) { return std::abs(a-b) < 0.001f; }
void checkRearCamera() {
    const auto& settings=Camera::getSettings();
    const float d=settings.followDistance, h=settings.followHeight;
    const float angle=settings.topDownInitialAngleDegrees;
    const Vector3 focus{10,5,20};
    Camera camera;
    camera.FollowPlayer(focus,0,false,angle,0,{},true);
    assert(near(camera.GetPosition().z,focus.z+d) && near(camera.GetPosition().y,focus.y+h));

    // The closer rotated wall wins even when a farther wall appears first.
    const std::array<CameraWall,2> walls{{
        {{focus.x,focus.y+h/2,focus.z+d*.7f},0,100,h,2},
        {{focus.x,focus.y+h/2,focus.z+d*.3f},PI*.5f,2,h,100},
    }};
    camera.FollowPlayer(focus,0,false,angle,0,walls);
    const auto pushed=camera.GetPosition();
    assert(pushed.z>focus.z && pushed.z<focus.z+d*.3f-1);
    assert(pushed.y<focus.y+h && near(pushed.x,focus.x));
    std::array<CameraWall,2> reversed{walls[1],walls[0]};
    camera.FollowPlayer(focus,0,false,angle,0,reversed, true);
    assert(near(camera.GetPosition().z,pushed.z));

    // The wall may break this frame; it must stop blocking, with gradual recovery.
    camera.FollowPlayer(focus,0,false,angle,16667);
    assert(camera.GetPosition().z>pushed.z && camera.GetPosition().z<focus.z+d);
    for(int frame=0;frame<90;++frame)camera.FollowPlayer(focus,0,false,angle,16667);
    assert(camera.GetPosition().z>focus.z+d*.99f);

    // Low and empty walls do not obstruct a boom that passes above them.
    const std::array<CameraWall,2> lowWalls{{
        {{focus.x,focus.y+h*.05f,focus.z+d*.7f},0,100,h*.1f,2},
        {{focus.x,focus.y,focus.z+d*.1f},0,100,0,2},
    }};
    camera.FollowPlayer(focus,0,false,angle,0,lowWalls,true);
    assert(near(camera.GetPosition().z,focus.z+d));
    // Even with the target inside intersecting wall volumes, never put the eye inside.
    const std::array<CameraWall,2> overlapping{{
        {{focus.x,focus.y,focus.z},0,100,h,d*.2f},
        {{focus.x,focus.y,focus.z+d*.12f},0,100,h,d*.2f},
    }};
    camera.FollowPlayer(focus,0,false,angle,0,walls,true);
    camera.FollowPlayer(focus,0,false,angle,0,overlapping);
    assert(camera.GetPosition().z>focus.z+d*.22f);
    const std::array<CameraWall,1> sealed{{{focus,0,d*4,h*4,d*4}}};
    camera.FollowPlayer(focus,0,false,angle,0,sealed);
    assert(camera.GetPosition().y>focus.y+h*2);

    // Translation alone does not rotate the camera, and a new turn is eased.
    camera.FollowPlayer(focus,0,false,angle,0,{},true);
    const Vector3 moved=focus+Vector3(d*.75f,0,0);
    camera.FollowPlayer(moved,0,false,angle,16667);
    assert(near(camera.GetPosition().x,moved.x) && near(camera.GetPosition().z,moved.z+d));
    auto yaw=[&](Vector3 position){const auto delta=camera.GetPosition()-position;return std::atan2(delta.x,delta.z);};
    camera.FollowPlayer(moved,PI*.5f,false,angle,16667);
    assert(yaw(moved)>0 && yaw(moved)<=DirectX::XMConvertToRadians(settings.followMaxTurnDegreesPerSecond)*.016667f+.0001f);
    for(int frame=0;frame<180;++frame)camera.FollowPlayer(moved,PI*.5f,false,angle,16667);
    assert(std::abs(yaw(moved)-PI*.5f)<.01f);
    const float start=DirectX::XMConvertToRadians(179);
    camera.FollowPlayer(focus,start,false,angle,0,{},true);
    camera.FollowPlayer(focus,-start,false,angle,16667);
    const float wrappedStep=std::remainder(yaw(focus)-start,2*PI);
    assert(wrappedStep>0 && wrappedStep<DirectX::XMConvertToRadians(2));
    auto turnAfterHalfSecond=[&](int frames){
        camera.FollowPlayer(focus,0,false,angle,0,{},true);
        for(int i=0;i<frames;++i)camera.FollowPlayer(focus,PI/9,false,angle,500000/frames);
        return yaw(focus);
    };
    assert(near(turnAfterHalfSecond(15),turnAfterHalfSecond(30)));

    // Switching from top-down chooses the actual rear direction before testing walls.
    camera.FollowPlayer(focus,0,true,angle,16667,sealed);
    const auto topDown=focus+camera.calculateTopDownOffset(angle);
    assert(near(camera.GetPosition().y,topDown.y) && near(camera.GetPosition().z,topDown.z));
    camera.FollowPlayer(focus,0,false,angle,16667,walls);
    assert(near(camera.GetPosition().z,pushed.z));

    // Changing the rear height updates a live view without bypassing wall clearance.
    const float rearHeight=h*1.25f;
    camera.SetFollowHeight(rearHeight);
    camera.FollowPlayer(focus,0,false,angle,16667,walls);
    assert(camera.GetPosition().y>pushed.y && near(camera.GetPosition().z,pushed.z));

    // A floor restart and view switches keep both heights; overhead tilt stays the same.
    const float overheadHeight=settings.topDownHeight+100;
    camera.SetTopDownHeight(overheadHeight);
    camera.Init();
    camera.FollowPlayer(focus,0,true,angle,16667);
    assert(near(camera.GetPosition().y,focus.y+overheadHeight));
    const float overheadDistance=(topDown.z-focus.z)*overheadHeight/settings.topDownHeight;
    assert(near(camera.GetPosition().z,focus.z+overheadDistance));
    camera.FollowPlayer(focus,0,false,angle,16667);
    assert(near(camera.GetPosition().y,focus.y+rearHeight));
}
int main() {
    ACCESS_CHECKS
    checkRearCamera();
    const auto& throwSettings = player::getThrowSettings();
    const float radius = 11.1733f;
    const float flight = calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed,
        throwSettings.throwVerticalSpeed, throwSettings.throwGravity,
        radius * throwSettings.launchHeightRadiusMultiplier);
    const float twiceFlight = calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed * 2,
        throwSettings.throwVerticalSpeed, throwSettings.throwGravity,
        radius * throwSettings.launchHeightRadiusMultiplier);
    assert(flight > 0 && near(twiceFlight, flight * 2));
    const float launchHeight = radius * throwSettings.launchHeightRadiusMultiplier;
    const float elevatedFlight = calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed,
        throwSettings.throwVerticalSpeed, throwSettings.throwGravity, launchHeight - 28.0f);
    assert(elevatedFlight > 0 && elevatedFlight < flight);
    assert(calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed,
        throwSettings.throwVerticalSpeed, throwSettings.throwGravity, launchHeight - 100.0f) == 0.0f);
    assert(player::getThrowSelectionRadius() > 0);
    const auto& cameraSettings = Camera::getSettings();
    Camera camera;
    camera.Init();
    Vector3 base{ -380, 7, 375 };
    const float angle = Camera::clampTopDownAngle(cameraSettings.topDownInitialAngleDegrees);
    bool topDown = cameraSettings.startTopDown;
    camera.FollowPlayer(base, 0, topDown, angle, 0, {}, true);
    const float expectedHeight = topDown ? cameraSettings.topDownHeight : cameraSettings.followHeight;
    assert(near(camera.GetPosition().y, base.y + expectedHeight));
    assert(near(camera.GetLookat().z, base.z));
    assert(near(camera.GetViewMatrix().second, camera.GetPosition().y)); // Initialized before Draw.
    topDown = !topDown;
    camera.FollowPlayer(base, PI * 0.5f, topDown, angle, 16667);
    assert(near(camera.GetPosition().y, base.y + (topDown ? cameraSettings.topDownHeight : cameraSettings.followHeight)));
    camera.FollowPlayer(base, 0, true, angle, 16667);
    const float beforeWheel = camera.GetPosition().z;
    const float changedAngle = Camera::clampTopDownAngle(angle - cameraSettings.topDownWheelAngleStepDegrees);
    camera.FollowPlayer(base, 0, true, changedAngle, 16667);
    if (changedAngle < angle) assert(camera.GetPosition().z < beforeWheel);
    assert(Camera::clampTopDownAngle(-1000) >= 1 && Camera::clampTopDownAngle(1000) <= 89);
    camera.Draw();
    assert(near(camera.GetProjMatrix().first, DirectX::XMConvertToRadians(cameraSettings.fieldOfViewDegrees)));
    EnemyState state;
    state.init();
    const auto count = enemy::getSpawnPositions().size();
    assert(state.m_bossEnemyHealth.size() == count && state.m_enemyChaseRoutes.size() == count);
    assert(state.m_bossEnemyDamageBarHealth.size() == count && state.m_bossEnemyDamageBarDelay.size() == count);
    assert(state.m_bossEnemyTargetIndices.size() == count && state.m_playerEnemyCollisionStates.size() == count);
    state.m_bossEnemyHealth.push_back(-1);
    state.init();
    assert(state.m_bossEnemyHealth.size() == count);
    assert(enemy::getSettings().maxHealth > 0 && enemy::getVisionRange() > 0);
    std::cout << "Gameplay settings and camera checks passed: wall clearance, recovery, smooth turning, adjustable heights, camera modes (enemies: " << count << ")\n";
}
'''.replace("ACCESS_CHECKS", access_checks)

with tempfile.TemporaryDirectory(prefix="gameplay-settings-") as temporary:
    directory = Path(temporary)
    for count in (None, 0, 3):
        changed_enemy = enemy_code
        changed_camera = camera
        if count is not None:
            positions = block(changed_enemy, "const std::vector<Vector3> ENEMY_START_POSITIONS")
            replacement = "const std::vector<Vector3> ENEMY_START_POSITIONS {" + ",".join(
                f"Vector3({i * 100}.0f, 0.0f, 0.0f)" for i in range(count)) + "}"
            changed_enemy = changed_enemy.replace(positions, replacement)
            changed_camera = changed_camera.replace("true,\t// startTopDown", "false,\t// startTopDown")
            changed_camera = changed_camera.replace("300.0f,\t// topDownHeight", "150.0f,\t// topDownHeight")
        source = directory / "check.cpp"
        source.write_text(stubs + types + player_code + changed_enemy + without_includes(changed_camera) + enemy_state + checks)
        executable = directory / "check"
        subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-unused-const-variable",
                        "-I", str(root), str(source), "-o", str(executable)], check=True)
        subprocess.run([str(executable)], check=True)
