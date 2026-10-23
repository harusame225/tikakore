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
assert scene.count("throwSettings.throwHorizontalSpeed") == 5
assert "throwSettings.throwGravity * frameScale" in scene
assert "throwSettings.guideMarkerRadius" in scene
assert "BOSS_ENEMY_SETTINGS" not in scene and "ENEMYMAX" not in scene_header
assert "m_isTopDownCamera = cameraSettings.startTopDown;" in scene
assert "m_isTopDownCamera = !m_isTopDownCamera;" in scene
assert "cameraSettings.topDownWheelAngleStepDegrees" in scene
assert scene.count("m_camera.FollowPlayer(") == 2  # Spawn and every gameplay update.
assert scene.count("hasDamagedBossThisThrow.assign(") == 2  # Spawn and a new throw.

stubs = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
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
};
struct Color { float r,g,b,a; Color(float w,float x,float y,float z):r(w),g(x),b(y),a(z){} };
struct Matrix4x4 { float first{}, second{}, third{}, fourth{}; };
namespace DirectX {
    float XMConvertToRadians(float value) { return value * PI / 180.0f; }
    Matrix4x4 XMMatrixLookAtLH(Vector3 eye, Vector3, Vector3) { return {eye.x, eye.y, eye.z, 1}; }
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
int main() {
    ACCESS_CHECKS
    const auto& throwSettings = player::getThrowSettings();
    const float radius = 11.1733f;
    const float flight = calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed,
        throwSettings.throwVerticalSpeed, throwSettings.throwGravity,
        radius * throwSettings.launchHeightRadiusMultiplier);
    const float twiceFlight = calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed * 2,
        throwSettings.throwVerticalSpeed, throwSettings.throwGravity,
        radius * throwSettings.launchHeightRadiusMultiplier);
    assert(flight > 0 && near(twiceFlight, flight * 2));
    assert(player::getThrowSelectionRadius() > 0);
    const auto& cameraSettings = Camera::getSettings();
    Camera camera;
    camera.Init();
    Vector3 base{ -380, 7, 375 };
    const float angle = Camera::clampTopDownAngle(cameraSettings.topDownInitialAngleDegrees);
    bool topDown = cameraSettings.startTopDown;
    camera.FollowPlayer(base, 0, topDown, angle, true);
    const float expectedHeight = topDown ? cameraSettings.topDownHeight : cameraSettings.followHeight;
    assert(near(camera.GetPosition().y, base.y + expectedHeight));
    assert(near(camera.GetLookat().z, base.z));
    assert(near(camera.GetViewMatrix().second, camera.GetPosition().y)); // Initialized before Draw.
    topDown = !topDown;
    camera.FollowPlayer(base, PI * 0.5f, topDown, angle);
    assert(near(camera.GetPosition().y, base.y + (topDown ? cameraSettings.topDownHeight : cameraSettings.followHeight)));
    camera.FollowPlayer(base, 0, true, angle);
    const float beforeWheel = camera.GetPosition().z;
    const float changedAngle = Camera::clampTopDownAngle(angle - cameraSettings.topDownWheelAngleStepDegrees);
    camera.FollowPlayer(base, 0, true, changedAngle);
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
    std::cout << "Gameplay settings and camera checks passed (enemies: " << count << ")\n";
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
