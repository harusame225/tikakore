"""記録用の代替処理で、実際のデバッグメニューと補助表示の描画を確認する。"""
from pathlib import Path
import subprocess
import tempfile

from enemy_test_support import block

root = Path(__file__).resolve().parent.parent
scene = (root / 'scene/WallScene.cpp').read_text(encoding='utf-8-sig')
header = (root / 'scene/WallScene.h').read_text(encoding='utf-8-sig')
stage_header = (root / 'scene/Stage.h').read_text(encoding='utf-8-sig')
draw = block(scene, 'void WallScene::draw(')
assert 'drawDebugOverlays();' in draw
assert 'drawChaseLandingWarnings();' in draw
warning_draw = block(scene, 'void WallScene::drawChaseLandingWarnings(')
assert 'm_debugOverlays' not in warning_draw and '->isVisible()' not in warning_draw
assert 'warningFont.Color = D2D1::ColorF(D2D1::ColorF::Red);' in block(scene, 'void WallScene::init(')
assert 'drawDebugOverlaySettings();' in block(scene, 'void WallScene::drawDebugUI(')
assert 'm_debugOverlays' not in block(scene, 'void WallScene::update(')
assert 'drawStageExit();' in draw and 'player::getThrowSelectionRadius() * BASE_CIRCLE_RADIUS_MULTIPLIER' in draw

stubs = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "system/TransportNavigation.h"
#include "system/EnemyNavigation.h"

constexpr float PI = 3.14159265358979323846f;
struct Vector3 {
    float x{}, y{}, z{};
    Vector3 operator+(Vector3 other) const { return {x + other.x, y + other.y, z + other.z}; }
    Vector3 operator-(Vector3 other) const { return {x - other.x, y - other.y, z - other.z}; }
    Vector3 operator*(float amount) const { return {x * amount, y * amount, z * amount}; }
    float Dot(Vector3 other) const { return x * other.x + y * other.y + z * other.z; }
};
struct Color { float r{}, g{}, b{}, a{}; };
struct Matrix4x4 { static constexpr int Identity = 0; };
struct SRT { Vector3 pos{}, rot{}, scale{1,1,1}; };
struct Application {
    static int GetWidth() { return 1280; }
    static int GetHeight() { return 720; }
};
struct Camera {
    Matrix4x4 GetViewMatrix() const { return {}; }
    Matrix4x4 GetRenderProjMatrix() const { return {}; }
};
namespace DirectX {
    Vector3 XMLoadFloat3(const Vector3* point) { return *point; }
    void XMStoreFloat3(Vector3* target, const Vector3& point) { *target=point; }
    Vector3 XMVector3Project(const Vector3& point, float, float, float width, float height,
        float, float, const Matrix4x4&, const Matrix4x4&, int) {
        return {point.x+width*0.5f,height*0.5f-point.y,0.5f};
    }
}
namespace D2D1 {
    struct Rect { float left, top, right, bottom; };
    Rect RectF(float left,float top,float right,float bottom) { return {left,top,right,bottom}; }
}
constexpr int D2D1_DRAW_TEXT_OPTIONS_NONE=0;
struct TextRenderer {
    struct Draw { std::string text; D2D1::Rect bounds; };
    std::vector<Draw> draws;
    void DrawString(const char* text,const D2D1::Rect& bounds,int,bool) {
        draws.push_back({text,bounds});
    }
};
namespace GM31::GE::Collision {
    struct BoundingSphere { Vector3 center; float radius; };
    struct BoundingCapsule { Vector3 startpoint, endpoint; float radius; };
}
using Sphere = GM31::GE::Collision::BoundingSphere;
Sphere transformBSphere(Sphere local, SRT pose) {
    return {local.center*pose.scale.x+pose.pos,
        local.radius*std::max({pose.scale.x,pose.scale.y,pose.scale.z})};
}

struct Segment {
    struct Draw { Vector3 from, to; Color color; };
    static inline std::vector<Draw> draws;
    Vector3 from, to;
    void SetWidth(float width) { assert(width >= 1.0f); }
    void Draw(int, const Color& color) { draws.push_back({from, to, color}); }
};
std::vector<Sphere> spheres, capsules;
void SphereDrawerDraw(float radius, const Color&, float x, float y, float z) {
    spheres.push_back({{x, y, z}, radius});
}
void CapsuleDrawerDraw(float radius, float height, const Color&, float x, float y, float z) {
    assert(height > 0.0f);
    capsules.push_back({{x, y, z}, radius});
}

struct field { float GetHeight2(Vector3) { return 0.0f; } };
struct GroundAimGuide {
    struct Ring { Vector3 center; float radius; Color color; };
    struct Line { Vector3 from, to; float width; };
    std::vector<Ring> rings;
    std::vector<Line> lines;
    template<class Ground>
    void DrawRing(Vector3 center, float radius, Color color, Ground ground, float height) {
        center.y = ground(center) + height;
        rings.push_back({center, radius, color});
    }
    template<class Ground>
    void DrawLine(Vector3 from, Vector3 to, Color, float width, Ground ground, float height) {
        from.y = ground(from) + height;
        to.y = ground(to) + height;
        lines.push_back({from, to, width});
    }
};
struct Object { SRT pose{}; SRT getSRT() const { return pose; } };
struct player : Object {
    Vector3 getPos() const { return pose.pos; }
    static float getThrowSelectionRadius() { return 70.0f; }
    struct ThrowSettings {
        float guideHeightOffset{3.0f}, guideMarkerRadius{5.0f};
        int guideLineWidth{3};
        Color guideLineColor{1, 0.75f, 0, 0.9f}, guideMarkerColor{1, 0.5f, 0, 0.85f};
    };
    static const ThrowSettings& getThrowSettings() { static ThrowSettings settings; return settings; }
};
struct CInputManager {
    enum { MOUSE_RIGHT };
    static CInputManager GetInstance() { return {}; }
    uint32_t GetMouseHoldTime(int) const { return 150; }
};
struct FollowerCar : Object {
    bool isWallHit() const { return false; }
    struct Settings { float followerScale{0.4f}; };
    static Settings getSettings() { return {}; }
};
struct enemy : Object {
    virtual ~enemy() = default;
    struct Settings {
        int visionSegments{16}, visionLineWidth{3};
        float visionHeightOffset{1.5f};
        Color visionColor{1, 0.45f, 0, 0.9f};
    };
    struct Attack { float range; };
    Settings settings() const { return {}; }
    float visionRange() const { return 80.0f; }
    virtual Attack attackSettings() const { return {40.0f}; }
};
struct WanderEnemy : enemy {};
struct BreathEnemy : enemy { Attack attackSettings() const override { return {120.0f}; } };
struct ChaseEnemy : enemy {
    bool onGround{true}, visible{true}, warningVisible{};
    Vector3 warningPosition{};
    bool canTouchFollowers() const { return onGround; }
    bool isVisible() const { return visible; }
    bool isLandingWarningVisible() const { return warningVisible; }
    Vector3 getLandingWarningPosition() const { return warningPosition; }
    Attack attackSettings() const override { return {60.0f}; }
};
struct CollectibleItem : Object {
    struct Treasure { float height, hitRadius, connectionRadius; };
    const Treasure* settings{};
    const Treasure* treasure() const { return settings; }
    enum class VisualType { Humanoid, DefeatedEnemy };
    VisualType visualType{};
    bool locked{}, delivered{}, full{};
    bool isDelivered() const { return delivered; }
    bool isTransportLocked() const { return locked; }
    bool isAcceptingFollowers() const { return !locked && !delivered && !full; }
    VisualType getVisualType() const { return visualType; }
    struct Settings { float connectionRadiusMultiplier{1.0f}; };
    static Settings getSettings() { return {}; }
};
struct wall : Object {
    float width{100.0f}, height{100.0f};
    float getwidth() const { return width; }
    float getheight() const { return height; }
    int getEquation() const { return 0; }
};
struct PressureGateSettings { int fixedWallSlot{}; };
RAISED_FLOOR_AREA
struct StageSettings {
    struct FixedWall { bool stoneTexture{}; };
    std::vector<FixedWall> fixedWalls;
    std::vector<PressureGateSettings> pressureGates;
    std::vector<RaisedFloorArea> raisedFloorAreas;
};
struct WallData {
    Vector3 pos, rot;
    float width, height, depth;
    int plane;
    wall* pwallobj;
    int breakableSlot{-1};
};
std::vector<Color> wallsDrawn;
std::vector<WallData> wallShapes;
struct CMaterial {
    Color tint{};
    void SetDiffuse(Color color) { tint = color; }
    void Update() {}
};
struct CShader { void SetGPU() {} };
struct Renderer { static void DisableCulling(bool) {} };
struct ShaderManager {
    template<class Shader> static Shader* Get(const char*) {
        static Shader shader;
        return &shader;
    }
};
struct StageFloorMask {
    bool restrictPositiveZ{};
    bool isRestricted(TransportNavigation::Point point) const { return restrictPositiveZ && point.z > 0; }
};
enum StageModel { ROCK_WALL_MODEL, SHUTTER_MODEL, TEXTURED_WALL_MODEL };
std::vector<std::pair<StageModel, WallData>> stageModels;
void drawStageModel(StageModel model, const WallData& data, CMaterial* material = nullptr, bool = false) {
    stageModels.emplace_back(model, data);
    if (material) wallsDrawn.push_back(material->tint);
}
void drawSolidWall(const WallData& data, const Color& color) {
    if (color.a < 1.0f) wallShapes.push_back(data);
    else wallsDrawn.push_back(color);
}
float getWallDepth(int index, const StageSettings&) { return index == 2 ? 25.0f : 2.0f; }

namespace ImGui {
    std::string click;
    std::vector<std::string> scopes, objectLabels;
    bool Begin(const char* name) { assert(std::string_view(name) == "Debug Information"); return true; }
    void End() { assert(scopes.empty()); }
    bool CollapsingHeader(const char* label) { return std::string_view(label) == "当たり判定・範囲表示"; }
    bool TreeNode(const char* label) { scopes.emplace_back(label); return true; }
    bool TreeNode(const char* id, const char*, const char* name, size_t index) {
        objectLabels.push_back(std::string(name) + " #" + std::to_string(index));
        return TreeNode(id);
    }
    void TreePop() { scopes.pop_back(); }
    void PushID(int index) { scopes.push_back(std::to_string(index)); }
    void PopID() { scopes.pop_back(); }
    void SameLine() {}
    bool SmallButton(const char* label) {
        std::string path;
        for (const auto& scope : scopes) path += scope + '/';
        if (path + label != click) return false;
        click.clear();
        return true;
    }
    bool Checkbox(const char* label, bool* value) {
        if (!SmallButton(label)) return false;
        *value = !*value;
        return true;
    }
}

struct WallScene {
    static constexpr int WALLNUM = 3, BOUNDARY_WALL_COUNT = 0, BREAKABLE_WALL_FIRST_INDEX = 2, BREAKABLE_WALL_COUNT = 1;
    OVERLAY_SETTINGS
    DebugOverlaySettings m_debugOverlays;
    std::unique_ptr<player> m_player = std::make_unique<player>();
    std::unique_ptr<field> m_field = std::make_unique<field>();
    Camera m_camera;
    std::unique_ptr<TextRenderer> m_chaseWarningTextRenderer = std::make_unique<TextRenderer>();
    std::vector<std::unique_ptr<FollowerCar>> m_followerCars;
    struct FollowerState { bool launching{}; bool isLaunchingReward() const { return launching; } };
    std::vector<FollowerState> m_followerCarStates;
    std::vector<std::unique_ptr<enemy>> m_enemies;
    std::vector<float> m_bossEnemyHealth;
    std::vector<std::unique_ptr<ChaseEnemy>> m_chaseEnemies;
    std::vector<std::unique_ptr<CollectibleItem>> m_collectibleItems;
    std::array<std::unique_ptr<wall>, WALLNUM> m_walls;
    std::array<uint8_t, WALLNUM> m_playerWallCollisionStates{};
    std::array<float, BREAKABLE_WALL_COUNT> m_breakableWallHealth{15.0f};
    int m_stageNumber{1};
    StageSettings m_stageSettings{};
    CMaterial m_wallModelMaterial;
    StageFloorMask m_stageFloor;
    Vector3 m_playerRespawnPosition{};
    Sphere m_carLocalSphere{{}, 10.0f}, m_localbscollectible{{}, 5.0f};
    float m_playerCollisionScale{0.6f};
    bool m_isRecallAiming{};
    float m_longRecallRadius{55.0f};
    GroundAimGuide m_groundAimGuide;
    int m_throwingFollowerIndex{-1};
    Vector3 m_recallAimPosition{30, 0, 0}, m_throwAimPosition{40, 0, 0}, m_committedThrowAim{50, 0, 0};
    SRT getFollowerContactSRT(size_t i) const { return m_followerCars[i]->getSRT(); }
    GM31::GE::Collision::BoundingCapsule getPlayerCollisionCapsule(Vector3 pos, float scale) const {
        return {pos, pos + Vector3(0, 20.0f * scale, 0), 5.0f * scale};
    }
    void drawDebugOverlays();
    void drawChaseLandingWarnings();
    void drawDebugOverlaySettings();
    void drawStageWalls(bool depthOnly = false);
    void drawWallModels() { drawStageWalls(); }
};

OVERLAY_METHODS

void click(WallScene& scene, const char* path) {
    ImGui::click = path;
    ImGui::objectLabels.clear();
    scene.drawDebugOverlaySettings();
    assert(ImGui::click.empty());
}
void drawOverlays(WallScene& scene) {
    Segment::draws.clear();
    spheres.clear();
    capsules.clear();
    scene.m_groundAimGuide.rings.clear();
    scene.m_groundAimGuide.lines.clear();
    scene.drawDebugOverlays();
}
bool near(float a, float b) { return std::abs(a - b) < 0.01f; }
template<class T>
std::unique_ptr<T> at(float x) {
    auto value = std::make_unique<T>();
    value->pose.pos = {x, 0, 0};
    return value;
}
void checkLandingWarningDrawing() {
    WallScene scene;
    scene.m_debugOverlays.throwAim=false;
    scene.m_debugOverlays.recallRange=false;
    scene.m_chaseEnemies.push_back(at<ChaseEnemy>(450));
    auto& chase=*scene.m_chaseEnemies[0];
    chase.visible=false;
    chase.onGround=false;
    chase.warningVisible=true;
    chase.warningPosition={120,0,-80};
    chase.pose.scale={3.4f,3.4f,3.4f};
    scene.m_stageSettings.raisedFloorAreas.push_back({{120,0,-80},200,200,28});
    for(int stage=0;stage<=6;++stage) {
        scene.m_stageNumber=stage;
        Segment::draws.clear();
        scene.m_chaseWarningTextRenderer->draws.clear();
        scene.drawChaseLandingWarnings();
        assert(Segment::draws.size()==48);
        const float radius=10.0f*3.4f+10.0f*FollowerCar::getSettings().followerScale;
        const auto& first=Segment::draws.front();
        assert(near(first.from.x,chase.warningPosition.x+radius));
        assert(near(first.from.y,30) && near(first.from.z,chase.warningPosition.z));
        for(const auto& line:Segment::draws)
            assert(line.color.r==1 && near(line.color.g,.05f) && near(line.color.b,.05f));
        const auto& labels=scene.m_chaseWarningTextRenderer->draws;
        assert(labels.size()==1 && labels[0].text=="!");
        const auto& box=labels[0].bounds;
        assert(near((box.left+box.right)*.5f,120+1280*.5f));
        assert(near((box.top+box.bottom)*.5f,720*.5f-28-8));
    }
    chase.warningVisible=false;
    Segment::draws.clear();
    scene.m_chaseWarningTextRenderer->draws.clear();
    scene.drawChaseLandingWarnings();
    assert(Segment::draws.empty() && scene.m_chaseWarningTextRenderer->draws.empty());
    chase.warningVisible=true;
    scene.m_chaseWarningTextRenderer.reset();
    scene.drawChaseLandingWarnings();
    assert(Segment::draws.size()==48); // 文字描画の初期化に失敗しても、円の表示と操作を使えるようにする。
    std::cout<<"Chase warning drawing passed: hidden phase, blink, predicted point, elevation, danger radius and all floors.\n";
}

int main() {
    checkLandingWarningDrawing();
    WallScene scene;
    scene.m_followerCars.push_back(at<FollowerCar>(10));
    scene.m_followerCars.emplace_back(); // 削除したフォロワーの枠は空いたままにする。
    scene.m_followerCars.push_back(at<FollowerCar>(20));
    scene.m_followerCarStates.resize(3);
    scene.m_enemies.push_back(at<enemy>(100));
    scene.m_enemies.push_back(at<BreathEnemy>(300));
    scene.m_enemies.push_back(at<WanderEnemy>(350));
    scene.m_bossEnemyHealth = {10, 10, 10};
    scene.m_chaseEnemies.push_back(at<ChaseEnemy>(450));
    scene.m_collectibleItems.push_back(at<CollectibleItem>(550));
    for (auto& entry : scene.m_walls) entry = std::make_unique<wall>();
    scene.m_playerWallCollisionStates.fill(1);

    drawOverlays(scene);
    assert(capsules.empty() && spheres.empty() && Segment::draws.empty());
    assert(scene.m_groundAimGuide.rings.size() == 1 && scene.m_groundAimGuide.rings[0].center.x == 40);
    assert(scene.m_groundAimGuide.rings[0].radius == 5);
    assert(scene.m_groundAimGuide.lines.size() == 1 && scene.m_groundAimGuide.lines[0].to.x == 35);
    scene.m_isRecallAiming = true;
    drawOverlays(scene);
    assert(Segment::draws.empty() && spheres.empty() && capsules.empty());
    assert(scene.m_groundAimGuide.rings.size() == 1 && scene.m_groundAimGuide.rings[0].center.x == 30);
    assert(scene.m_groundAimGuide.rings[0].radius == scene.m_longRecallRadius);
    click(scene, "プレイヤー/右クリックの呼び戻し範囲");
    click(scene, "プレイヤー/投擲の照準ガイド");
    drawOverlays(scene);
    assert(spheres.empty() && capsules.empty() && Segment::draws.empty());
    assert(scene.m_groundAimGuide.rings.empty() && scene.m_groundAimGuide.lines.empty());
    assert(wallShapes.empty());
    scene.drawWallModels();
    assert(wallsDrawn.size() == 3 && near(wallsDrawn[0].r, 0.23f) && near(wallsDrawn[1].r, 0.23f));

    // ステージ4の描画専用の裾が、下げた床との隙間を塞ぐことを確認する。
    stageModels.clear();
    scene.m_stageNumber = 4;
    scene.drawWallModels();
    assert(stageModels.size() == 3);
    for (size_t i = 0; i < stageModels.size(); ++i) {
        const auto& drawn = stageModels[i].second;
        const auto pose = scene.m_walls[i]->getSRT();
        const float collisionHeight = scene.m_walls[i]->getheight();
        assert(near(drawn.pos.y - drawn.height * 0.5f, pose.pos.y - collisionHeight * 0.5f - 0.5f));
        assert(near(drawn.pos.y + drawn.height * 0.5f, pose.pos.y + collisionHeight * 0.5f));
        assert(near(drawn.width, scene.m_walls[i]->getwidth()));
        assert(near(drawn.pos.x, pose.pos.x) && near(drawn.pos.z, pose.pos.z));
        assert(near(drawn.rot.y, pose.rot.y));
    }
    scene.m_stageNumber = 1;

    stageModels.clear();
    scene.m_stageSettings.fixedWalls = {{false}, {true}};
    scene.drawWallModels();
    assert(stageModels.size() == 3 && stageModels[0].first == TEXTURED_WALL_MODEL && stageModels[1].first == TEXTURED_WALL_MODEL && stageModels[2].first == ROCK_WALL_MODEL);
    scene.m_stageSettings.fixedWalls.clear();

    click(scene, "フォロワー/2/object/当たり判定");
    assert(std::find(ImGui::objectLabels.begin(), ImGui::objectLabels.end(), "フォロワー #1") == ImGui::objectLabels.end());
    drawOverlays(scene);
    assert(spheres.size() == 1 && spheres[0].center.x == 20 && Segment::draws.empty());
    click(scene, "フォロワー/すべて表示");
    scene.m_followerCars.push_back(at<FollowerCar>(30));
    scene.m_followerCarStates.emplace_back();
    scene.m_followerCarStates[2].launching = true;
    drawOverlays(scene);
    assert(spheres.size() == 2 && spheres[0].center.x == 10 && spheres[1].center.x == 30);
    click(scene, "フォロワー/0/object/当たり判定");
    drawOverlays(scene);
    assert(spheres.size() == 1 && spheres[0].center.x == 30);
    click(scene, "フォロワー/すべて非表示");

    click(scene, "敵/1/object/攻撃範囲");
    drawOverlays(scene);
    assert(spheres.empty() && Segment::draws.size() == 16 && near(Segment::draws[0].from.x, 420.0f));
    click(scene, "敵/0/object/視野");
    scene.m_enemies[0]->pose.rot.y = -PI * 0.5f;
    click(scene, "敵/2/object/当たり判定");
    click(scene, "チェイスエネミー/0/object/攻撃範囲");
    click(scene, "チェイスエネミー/0/object/当たり判定");
    drawOverlays(scene);
    assert(Segment::draws.size() == 50 && near(Segment::draws[0].from.x, 100.0f));
    assert(near(Segment::draws[8].to.x, 180.0f) && near(Segment::draws[8].to.z, 0.0f));
    assert(near(Segment::draws[17].to.x, 100.0f));
    assert(spheres.size() == 2 && spheres[0].center.x == 350 && spheres[1].center.x == 450);
    scene.m_bossEnemyHealth[1] = 0;
    scene.m_chaseEnemies[0]->onGround = false;
    drawOverlays(scene);
    assert(Segment::draws.size() == 18 && spheres.size() == 1);
    click(scene, "敵/すべて非表示");

    click(scene, "収集アイテム/0/object/接続範囲");
    click(scene, "収集アイテム/0/object/当たり判定");
    drawOverlays(scene);
    assert(Segment::draws.size() == 30 && spheres.size() == 1 && spheres[0].radius == 5);
    const CollectibleItem::Treasure treasure{8.f, 7.f, 46.f};
    scene.m_collectibleItems[0]->settings = &treasure;
    drawOverlays(scene);
    assert(spheres.size() == 1 && near(spheres[0].radius, 7.f));
    assert(Segment::draws.size() == 30 && near(Segment::draws.front().from.x, 550.f + 46.f));
    scene.m_collectibleItems[0]->full = true;
    drawOverlays(scene);
    assert(Segment::draws.empty() && spheres.size() == 1);
    scene.m_collectibleItems[0]->delivered = true;

    click(scene, "プレイヤー/当たり判定");
    click(scene, "プレイヤー/右クリックの呼び戻し範囲");
    drawOverlays(scene);
    assert(capsules.size() == 1 && capsules[0].radius == 3 && spheres.empty());
    assert(Segment::draws.empty() && scene.m_groundAimGuide.rings.size() == 1);
    assert(scene.m_groundAimGuide.rings[0].radius == scene.m_longRecallRadius);
    scene.m_isRecallAiming = false;
    drawOverlays(scene);
    assert(Segment::draws.empty());
    click(scene, "プレイヤー/投擲・自動呼び戻し範囲");
    drawOverlays(scene);
    assert(Segment::draws.size() == 30 && near(Segment::draws[0].from.x, 70.0f));
    click(scene, "プレイヤー/投擲の照準ガイド");
    scene.m_throwingFollowerIndex = 0;
    drawOverlays(scene);
    assert(Segment::draws.size() == 30 && spheres.empty());
    assert(scene.m_groundAimGuide.rings.size() == 1 && scene.m_groundAimGuide.rings[0].center.x == 50);
    scene.m_stageSettings.raisedFloorAreas.push_back({{30,0,0}, 280, 280, 28});
    scene.m_committedThrowAim.y = 28;
    scene.m_isRecallAiming = true;
    drawOverlays(scene);
    assert(near(scene.m_groundAimGuide.rings[0].center.y, 28 + player::getThrowSettings().guideHeightOffset));
    assert(scene.m_groundAimGuide.rings[0].center.x == 30);
    assert(near(scene.m_groundAimGuide.lines[0].from.y, 28 + player::getThrowSettings().guideHeightOffset));
    // 円周の表示と、待機車・戦闘中の車・運搬物に使用する半径を共通にする。
    for (uint32_t time : {0u, 150u, 300u, 1000u}) {
        scene.m_longRecallRadius = calculateExpandingRecallRadius(time, 5.0f, 105.0f);
        drawOverlays(scene);
        assert(near(scene.m_groundAimGuide.rings[0].radius,
            time == 0 ? 5.0f : time == 150 ? 55.0f : 105.0f));
    }
    scene.m_stageSettings.raisedFloorAreas.clear();
    scene.m_isRecallAiming = false;
    scene.m_committedThrowAim.y = 0;

    click(scene, "固定壁/1/object/接触時の色");
    wallsDrawn.clear();
    stageModels.clear();
    scene.drawWallModels();
    assert(wallsDrawn.size() == 3 && near(wallsDrawn[0].r, 0.23f) && near(wallsDrawn[1].r, 0.75f));
    assert(near(wallsDrawn[2].r, 0.55f));
    assert(stageModels.size() == 3 && stageModels[0].first == TEXTURED_WALL_MODEL && stageModels[1].first == TEXTURED_WALL_MODEL && stageModels[2].first == ROCK_WALL_MODEL);
    stageModels.clear();
    scene.m_walls[2]->width = 200.0f;
    scene.m_stageFloor.restrictPositiveZ = true;
    scene.m_stageSettings.pressureGates.push_back({1});
    scene.drawWallModels();
    assert(stageModels.size() == 4 && stageModels[0].first == TEXTURED_WALL_MODEL && stageModels[1].first == SHUTTER_MODEL);
    assert(stageModels[2].first == ROCK_WALL_MODEL && stageModels[3].first == ROCK_WALL_MODEL);
    assert(near(stageModels[2].second.width, 100.0f) && near(stageModels[2].second.rot.y, PI));
    assert(near(stageModels[3].second.pos.x - stageModels[2].second.pos.x, 100.0f));
    stageModels.clear();
    scene.m_walls[1]->height = 0;
    scene.drawWallModels();
    assert(stageModels.size() == 3);
    assert(std::none_of(stageModels.begin(), stageModels.end(), [](const auto& draw) {
        return draw.first == SHUTTER_MODEL;
    }));
    scene.m_walls[2]->width = 100.0f;
    scene.m_walls[2]->pose.pos.y = 50.0f;
    scene.m_walls[2]->pose.rot.y = PI * 0.5f;
    click(scene, "壊せる壁/0/object/接続範囲");
    drawOverlays(scene);
    assert(wallShapes.size() == 3 && near(wallShapes[0].depth, 12.5f) && near(wallShapes[1].depth, 12.5f));
    assert(near(wallShapes[0].pos.x, -18.75f) && near(wallShapes[1].pos.x, 18.75f));
    assert(near(wallShapes[2].height, 2.0f) && near(wallShapes[2].pos.y, 101.0f));
    scene.m_breakableWallHealth[0] = 0.0f;
    wallShapes.clear();
    drawOverlays(scene);
    assert(wallShapes.empty());
    stageModels.clear();
    scene.drawWallModels();
    assert(stageModels.size() == 1 && stageModels[0].first == TEXTURED_WALL_MODEL);
    std::cout << "Debug overlays passed: default aiming guides, per-object and group controls, active ranges and wall coloring.\n";
}
'''

settings = '\n'.join(block(header, 'struct ' + name) + ';' for name in
                     ('DebugObjectOverlays', 'DebugOverlayGroup', 'DebugOverlaySettings'))
methods = '\n'.join(block(scene, signature) for signature in (
    'int getBreakableWallSlot(', 'bool isActiveWall(', 'WallData makeWallData(', 'float wallTopY(', 'void drawRockWall(',
    'TransportNavigation::Wall wallFootprint(', 'float calculateExpandingRecallRadius(',
    'GM31::GE::Collision::BoundingSphere getCollectibleLocalSphere(',
    'void drawGroundOutline(', 'void drawCollisionSphere(',
    'void WallScene::drawChaseLandingWarnings(',
    'void WallScene::drawDebugOverlays(', 'void WallScene::drawDebugOverlaySettings('))
params = []
for name in ('LONG_RECALL_EXPAND_TIME_MS', 'LONG_RECALL_RADIUS_MULTIPLIER', 'WALL_TOP_CONNECTION_HEIGHT',
             'MAP_FIXED_WALL_COLOR', 'MAP_BREAKABLE_WALL_COLOR', 'MAP_WALL_CONTACT_COLOR'):
    params.append(next(line.strip().split(';')[0] + ';' for line in scene.splitlines()
                       if name in line and line.strip().startswith(('constexpr ', 'const Color '))))
methods = '\n'.join(params) + '\n' + block(stage_header, 'inline float stageAimSurfaceHeight(') + '\n' + methods
stubs = stubs.replace('RAISED_FLOOR_AREA', block(stage_header, 'struct RaisedFloorArea') + ';')
methods += '\n' + block(scene, 'void WallScene::drawStageWalls(') + '\n'

with tempfile.TemporaryDirectory(prefix='debug-overlays-') as temp:
    source = Path(temp) / 'check.cpp'
    source.write_text(stubs.replace('OVERLAY_SETTINGS', settings).replace('OVERLAY_METHODS', methods))
    exe = source.with_suffix('')
    subprocess.run(['g++', '-std=c++20', '-Wall', '-Wextra', '-Werror', '-I', str(root), str(source), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

