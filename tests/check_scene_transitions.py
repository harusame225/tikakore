"""描画と入力のスタブを使い、実際のシーン管理、タイトル、リザルトをコンパイルする。"""
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from player_test_support import player_model_scale_declaration

root = Path(__file__).resolve().parent.parent
for project in root.glob('*.vcxproj*'):
    entries = [node.get('Include') for node in ET.parse(project).iter()]
    for name in ('TitleScene', 'WallScene', 'ResultScene'):
        for extension in ('h', 'cpp'):
            assert entries.count(f'scene\\{name}.{extension}') == 1
assert b'SceneManager::SetCurrentScene("TitleScene")' in (root / 'game.cpp').read_bytes()

rendering = r'''
#pragma once
#include <algorithm>
#include <array>
#include <functional>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include "system/GrassPlacement.h"
#include "system/DustParticles.h"

struct Vector2 {
    float x{}, y{};
    void Normalize() { *this = *this * (1.0f / std::hypot(x, y)); }
    Vector2 operator+(Vector2 p) const { return {x + p.x, y + p.y}; }
    Vector2 operator-(Vector2 p) const { return {x - p.x, y - p.y}; }
    Vector2 operator*(float scale) const { return {x * scale, y * scale}; }
};
struct Matrix4x4;
struct Vector3 {
    float x{}, y{}, z{};
    float Length() const { return std::sqrt(x * x + y * y + z * z); }
    Vector3 operator+(Vector3 v) const { return {x + v.x, y + v.y, z + v.z}; }
    Vector3 operator-(Vector3 v) const { return {x - v.x, y - v.y, z - v.z}; }
    Vector3 operator*(float scale) const { return {x * scale, y * scale, z * scale}; }
    static Vector3 Transform(Vector3, const Matrix4x4&);
};
struct Vector4 {
    float x{}, y{}, z{}, w{};
    Vector4() = default;
    Vector4(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {}
};
using Color = Vector4;
struct LIGHT { bool Enable{}; Vector4 Direction, Diffuse, Ambient; };
struct Matrix4x4 {
    float width{}, height{};
    Vector3 position, scale, rotation;
};
inline Vector3 Vector3::Transform(Vector3 p, const Matrix4x4& m) {
    const float c=std::cos(m.rotation.y),s=std::sin(m.rotation.y);
    return {m.position.x+p.x*m.scale.x*c+p.z*m.scale.z*s,
            m.position.y+p.y*m.scale.y,m.position.z-p.x*m.scale.x*s+p.z*m.scale.z*c};
}
struct SRT {
    Vector3 pos{}, scale{1.0f, 1.0f, 1.0f}, rot{}, pivot{};
    Matrix4x4 GetMatrix() const { return {0.0f, 0.0f, pos, scale, rot}; }
};
namespace DirectX {
    constexpr float XM_PI = 3.141592654f;
    inline Matrix4x4 XMMatrixLookAtLH(Vector3 eye, Vector3 at, Vector3 up) {
        assert(eye.x == 0 && eye.y > 0 && eye.z == 0);
        assert(at.x == 0 && at.y == 0 && at.z == 0 && up.x == 0 && up.y == 0 && up.z == 1);
        return {};
    }
    inline Matrix4x4 XMMatrixOrthographicLH(float width, float height, float nearPlane, float farPlane) {
        assert(0 < nearPlane && nearPlane < 350 && farPlane > 351);
        return {width, height, {}, {}, {}};
    }
}
struct Application {
    static inline unsigned width = 1280, height = 720;
    static unsigned GetWidth() { return width; }
    static unsigned GetHeight() { return height; }
};
struct Renderer {
    static inline Matrix4x4 projection, world;
    static inline bool viewSet{};
    static inline float brightness{};
    static void* GetSwapChain() { return nullptr; }
    static void SetClearColor(Color color) { assert(color.x == color.y && color.y == color.z); }
    static void SetLight(LIGHT light) {
        assert(light.Enable && light.Direction.y == -1 && light.Diffuse.x == light.Diffuse.y && light.Diffuse.y == light.Diffuse.z);
        brightness = light.Diffuse.x;
    }
    static void SetViewMatrix(Matrix4x4*) { viewSet = true; }
    static void SetProjectionMatrix(Matrix4x4* matrix) { projection = *matrix; }
    static void SetWorldMatrix(Matrix4x4* matrix) { world = *matrix; }
    static Vector2 screenPoint(Vector3 p) {
        return {Application::width * (0.5f + p.x / projection.width),
                Application::height * (0.5f - p.z / projection.height)};
    }
};
struct CShader {
    static inline int loads{};
    static inline bool bound{};
    void Create(const std::string& vs, const std::string& ps) {
        assert(vs == "shader/vertexLightingVS.hlsl" && ps == "shader/vertexLightingPS.hlsl");
        ++loads;
    }
    void SetGPU() { bound = true; }
};
struct CStaticMesh {
    enum class Asset { Follower, Chase, ChaseLimb, FollowerLimb };
    Asset asset{};
    void Load(const std::string& filename, const std::string& directory) {
        assert(directory == "assets/model/");
        assert(filename.starts_with("assets/model/follower_ant_") || filename.starts_with("assets/model/chase_mole_"));
        asset = filename == "assets/model/follower_ant_body.obj" ? Asset::Follower :
            filename.starts_with("assets/model/follower_ant_") ? Asset::FollowerLimb :
            filename == "assets/model/chase_mole_body.obj" ? Asset::Chase : Asset::ChaseLimb;
    }
};
inline bool depthPass{};
// 描画APIだけ置き換え、砂煙の生成・更新には本体のプールを使用する。
struct DustParticleSystem {
    static inline DustParticleSystem* current{};
    Dust::Pool pool;
    Vector3 lastPosition{};
    unsigned drawCalls{}, emissionCalls{};
    void Init() { current = this; }
    void Clear() { pool.clear(); emissionCalls = 0; }
    void Update(uint64_t time) { pool.update(time); }
    void EmitTrail(const void* source, Vector3 before, Vector3 after,
        float radius, const Dust::Style& style, uint64_t time) {
        assert(time > 0 && radius > 0 && style.intervalSeconds == Dust::MOLE.intervalSeconds);
        assert(before.y == 0 && after.y == 0);
        lastPosition = after;
        ++emissionCalls;
        pool.emitTrail(source, {before.x, before.y, before.z},
            {after.x, after.y, after.z}, radius, style, time);
    }
    void Draw(const Matrix4x4&) {
        assert(!depthPass && Renderer::viewSet);
        ++drawCalls;
    }
    std::size_t activeCount() const {
        return std::count_if(pool.particles().begin(), pool.particles().end(),
            [](const auto& p) { return p.active; });
    }
    ~DustParticleSystem() { current = nullptr; }
};
struct GrassBatch {
    static inline int loads{}, draws{}, disposals{};
    template<class Ground>
    bool create(const std::vector<GrassPlacement::Instance>& plants, Ground ground) {
        assert(!plants.empty());
        const auto flowers=std::count_if(plants.begin(),plants.end(),[](const auto& p) {
            return p.kind==GrassPlacement::Kind::WhiteFlower;
        });
        assert(size_t(flowers)==size_t(std::round(plants.size()*GrassPlacement::WHITE_FLOWER_RATIO)));
        for (const auto& p : plants) {
            assert(std::abs(p.x)+GrassPlacement::CLEARANCE<500);
            assert(std::abs(p.z)+GrassPlacement::CLEARANCE<500);
            assert(p.height>=GrassPlacement::GRASS_MIN_HEIGHT && p.height<=GrassPlacement::GRASS_MAX_HEIGHT);
            assert(std::abs(ground(p.x,p.z)+0.18f)<0.001f);
        }
        ++loads;
        return true;
    }
    void draw() { assert(!depthPass && Renderer::brightness==0.85f); ++draws; }
    ~GrassBatch() { ++disposals; }
};
struct CStaticMeshRenderer {
    using Asset = CStaticMesh::Asset;
    struct DrawnCar { Vector2 position; float yaw, scale; Asset asset; float pitch, height, roll; };
    static inline int loads{}, disposals{};
    static inline std::vector<DrawnCar> cars, shadows;
    static inline std::vector<DrawnCar> antLegs, antLegShadows;
    Asset asset{};
    void Init(CStaticMesh& mesh) { asset = mesh.asset; ++loads; }
    void Draw() {
        assert(CShader::bound && (depthPass || Renderer::brightness > 0.32f) && Renderer::world.scale.x > 0.0f);
        auto& target = asset == Asset::FollowerLimb ? (depthPass ? antLegShadows : antLegs) : (depthPass ? shadows : cars);
        target.push_back({Renderer::screenPoint(Renderer::world.position),
                        Renderer::world.rotation.y, Renderer::world.scale.x, asset, Renderer::world.rotation.x,
                        Renderer::world.position.y, Renderer::world.rotation.z});
    }
    ~CStaticMeshRenderer() { ++disposals; }
};
struct FollowerCar {
    struct Settings { float followerScale; };
    static Settings getSettings() { return {0.4f}; }
};
struct enemy {
    struct Settings { float scale; };
    static Settings getSettings() { return {2.0f}; }
};
struct ChaseEnemy { static float getSizeMultiplier() { return 1.7f; } };
struct HumanActor {
    PLAYER_MODEL_SCALE_DECLARATION
    struct DrawnPlayer { Vector2 position; float yaw, scale; };
    static inline std::vector<DrawnPlayer> players, shadows;
    static inline int loads{}, disposals{};
    static inline float walkSpeed{};
    void init() { ++loads; }
    void reset() { walkSpeed = 0.0f; }
    bool update(uint64_t elapsed, float distance, float = 0.0f) {
        assert(elapsed > 0 && distance > 0.0f);
        walkSpeed = distance * 1000000.0f / static_cast<float>(elapsed);
        return false;
    }
    void draw(const SRT& pose, float modelScale) {
        assert(CShader::bound && (depthPass || Renderer::brightness > 0.32f));
        (depthPass ? shadows : players).push_back({Renderer::screenPoint(pose.pos), pose.rot.y, modelScale});
    }
    ~HumanActor() { ++disposals; }
};
class IScene;
struct field {
    static inline int loads{}, draws{}, disposals{};
    float sizeX{}, sizeZ{};
    explicit field(IScene*) {}
    void setsize(float width, float height) { sizeX = width; sizeZ = height; }
    void init() { assert(sizeX == 1000.0f && sizeZ == 1000.0f); ++loads; }
    float GetHeight2(Vector3) { return 0; }
    void draw(uint64_t) {
        assert(Renderer::viewSet && Renderer::projection.width <= sizeX && Renderer::projection.height <= sizeZ);
        assert(Renderer::brightness == 0.32f || Renderer::brightness == 0.22f);
        const float aspect = static_cast<float>(Application::width) / Application::height;
        assert(std::abs(Renderer::projection.width / Renderer::projection.height - aspect) < .001f);
        CShader::bound = false;
        ++draws;
    }
    void draw(CShader&) { assert(Renderer::brightness == 0.22f); draw(0); }
    void dispose() { ++disposals; }
};
struct Rect { float left, top, right, bottom; };
using D2D1_RECT_F = Rect;
namespace D2D1 {
    inline Rect RectF(float left, float top, float right, float bottom) { return {left, top, right, bottom}; }
    struct ColorF { enum Enum { White }; ColorF(Enum) {} };
}
namespace FontList { enum class FontName { Google, CaramelHop }; constexpr auto GameFont = FontName::Google; }
constexpr int DWRITE_FONT_WEIGHT_BOLD = 700, DWRITE_TEXT_ALIGNMENT_CENTER = 2;
constexpr int DWRITE_TEXT_ALIGNMENT_TRAILING = 1;
constexpr int DWRITE_PARAGRAPH_ALIGNMENT_CENTER = 1, D2D1_DRAW_TEXT_OPTIONS_NONE = 0;
struct FontData {
    FontList::FontName font{FontList::GameFont};
    int fontWeight{}, textAlignment{}, paragraphAlignment{};
    float fontSize{};
    D2D1::ColorF Color{D2D1::ColorF::White};
};
inline bool FAILED(int status) { return status < 0; }
struct DirectWrite {
    struct Draw { std::string text; Rect rect; float fontSize, tilt; int alignment; FontList::FontName face; };
    static inline int loads{}, destructions{};
    static inline int loadingDraws{};
    static inline std::vector<std::string> lines;
    static inline std::vector<Draw> draws;
    static inline std::vector<Rect> hovered;
    FontData font;
    DirectWrite() = default;
    explicit DirectWrite(const FontData& font) : font(font) {}
    ~DirectWrite() { ++destructions; }
    int Init(void*) { ++loads; return 0; }
    void SetFont(FontData selected) { font = selected; }
    void DrawFadedOverlay(const std::string&, Rect rect, float, float opacity) {
        if (opacity == 1.0f) lines.clear();
        else { assert(opacity > 0.0f && opacity < 1.0f); hovered.push_back(rect); }
    }
    void DrawString(const std::string& text, Rect rect, int = 0, bool = false, float tilt = 0.0f) {
        assert(font.font == FontList::GameFont || font.font == FontList::FontName::CaramelHop);
        lines.push_back(text);
        draws.push_back({text, rect, font.fontSize, tilt, font.textAlignment, font.font});
        if (text == "ローディング…") ++loadingDraws;
    }
};
struct TitleTextRun {
    DirectWrite* font{}; const char8_t* text{}; Rect rect{}; float tilt{}, heightAboveFloor{}; bool hovered{};
};
using TitleTextRuns = std::array<TitleTextRun, 7>;
struct TitleShadows {
    CShader floorShader;
    static inline std::vector<TitleTextRun> glyphs;
    bool init() { return true; }
    void prepareText(const TitleTextRuns&, float) {}
    bool render(Vector2 size, const std::function<void()>& draw) {
        assert(size.x == 1000 && size.y == 1000);
        depthPass = true;
        floorShader.SetGPU();
        draw();
        depthPass = false;
        return true;
    }
    void drawText(const TitleTextRuns& text, Vector2, float) {
        assert(depthPass);
        for (auto run : text) if (run.font) glyphs.push_back(run);
    }
};
struct PlayerDepthShadow { static void unbindFloor() {} };
'''.replace('PLAYER_MODEL_SCALE_DECLARATION', player_model_scale_declaration())

wall_stub = r'''
#pragma once
#include "rendering.h"
#include "dinput.h"
#include "system/Inputmanager.h"
#include "system/imgui/imgui.h"
#include "system/SceneClassFactory.h"
#include "system/scenemanager.h"
#include "scene/ResultScene.h"
#include "scene/TitleScene.h"
#include <iostream>

class WallScene : public IScene {
public:
    static inline int loads{}, entries{}, updates{}, draws{}, debugDraws{}, disposals{};
    static inline int selectedStage{};
    static void selectStartStage(int stage) { selectedStage = stage; }
    int elapsed{};
    void init() override {
        assert(DirectWrite::loadingDraws > 0);
        ++loads;
    }
    void onEnter() override { ++entries; elapsed = 0; }
    void update(uint64_t) override {
        ++updates;
        ++elapsed;
        if (CInputManager::GetInstance().IsKeyTriggered(DIK_RETURN)) {
            ResultScene::show({ResultOutcome::Cleared, 3, 12, "01:23", 22});
            assert(SceneManager::GetCurrentScene() == this);
        }
    }
    void draw(uint64_t) override { ++draws; }
    void drawDebugUI() override { ++debugDraws; }
    void dispose() override { ++disposals; }
};
'''

test = r'''
#include "scene/WallScene.h"
REGISTER_CLASS(WallScene)

void setInput(bool enter, int x, int y, bool click) {
    auto& input = CInputManager::GetInstance();
    input.setEnter(enter);
    input.setMouse(x, y, click);
}

void frame(bool enter, int x = 0, int y = 0, bool click = false, uint64_t elapsed = 16667) {
    setInput(enter, x, y, click);
    DirectWrite::draws.clear();
    DirectWrite::lines.clear();
    DirectWrite::hovered.clear();
    CStaticMeshRenderer::shadows.clear();
    CStaticMeshRenderer::antLegShadows.clear();
    CStaticMeshRenderer::antLegs.clear();
    HumanActor::shadows.clear();
    TitleShadows::glyphs.clear();
    CStaticMeshRenderer::cars.clear();
    HumanActor::players.clear();
    const int grassBefore = GrassBatch::draws, floorBefore = field::draws;
    SceneManager::Update(elapsed);
    SceneManager::Draw(elapsed);
    if (dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene())) {
        assert(GrassBatch::loads == 1 && field::draws == floorBefore + 1);
        // ステージ選択とロード中は土の床と選択肢だけを描画する。
        if (!DirectWrite::lines.empty() && DirectWrite::lines.front() == "ステージセレクト") {
            assert(GrassBatch::draws == grassBefore && TitleShadows::glyphs.empty());
            assert(DirectWrite::lines.size() == 8 || DirectWrite::lines.size() == 9);
            for (int i=1; i<=6; ++i) assert(DirectWrite::lines[i] == "ステージ" + std::to_string(i));
            assert(DirectWrite::lines[7] == "もどる" && DirectWrite::hovered.size() == 7);
            return;
        }
        assert(GrassBatch::draws == grassBefore + 1);
        assert(CStaticMeshRenderer::cars.size() == CStaticMeshRenderer::shadows.size());
        const auto& legs = CStaticMeshRenderer::antLegs;
        const auto& legShadows = CStaticMeshRenderer::antLegShadows;
        assert(legs.size() == legShadows.size());
        assert(legs.size() == 6 * static_cast<size_t>(std::count_if(CStaticMeshRenderer::cars.begin(), CStaticMeshRenderer::cars.end(),
            [](const auto& car) { return car.asset == CStaticMesh::Asset::Follower; })));
        for (size_t i = 0; i < legs.size(); ++i) {
            assert(legs[i].yaw == legShadows[i].yaw && legs[i].roll == legShadows[i].roll);
            assert(legs[i].position.x == legShadows[i].position.x && legs[i].position.y == legShadows[i].position.y);
            assert(legs[i].height == legShadows[i].height);
        }
        for (size_t i = 0; i < CStaticMeshRenderer::cars.size(); ++i) {
            const auto& car = CStaticMeshRenderer::cars[i];
            const auto& shadow = CStaticMeshRenderer::shadows[i];
            assert(car.asset == shadow.asset && car.scale == shadow.scale && car.yaw == shadow.yaw);
            assert(car.pitch == shadow.pitch && car.height == shadow.height);
            assert(car.position.x == shadow.position.x && car.position.y == shadow.position.y);
        }
        assert(HumanActor::players.size() == HumanActor::shadows.size());
        assert(DirectWrite::draws.size() == TitleShadows::glyphs.size());
        for (size_t i = 0; i < DirectWrite::draws.size(); ++i) {
            const auto& label = DirectWrite::draws[i];
            const auto& shadow = TitleShadows::glyphs[i];
            assert(label.face == FontList::FontName::CaramelHop);
            assert(label.text == reinterpret_cast<const char*>(shadow.text));
            assert(label.tilt == shadow.tilt && shadow.heightAboveFloor > 0);
            assert(label.rect.left == shadow.rect.left && label.rect.top == shadow.rect.top);
            assert(label.rect.right == shadow.rect.right && label.rect.bottom == shadow.rect.bottom);
        }
    }
    SceneManager::GetCurrentScene()->drawDebugUI();
}

bool near(float a, float b) { return std::abs(a - b) < 0.01f; }

Vector2 center(Rect rect) {
    return {(rect.left + rect.right) * 0.5f, (rect.top + rect.bottom) * 0.5f};
}

bool outside(Vector2 point) {
    return point.x < 0 || point.x > Application::width || point.y < 0 || point.y > Application::height;
}

void checkIntro(unsigned width, unsigned height) {
    Application::width = width;
    Application::height = height;
    const std::string text[]{"チ", "カ", "コ", "レ"};
    const Vector2 positions[]{{461, 515}, {799, 476}, {1127, 490}, {1457, 505}};
    const Vector2 directions[]{{1, -1}, {1, 1}, {-1, -1}, {-1, -1}};
    const float scale = std::min(width / 1920.0f, height / 1080.0f);
    for (std::size_t i = 0; i < 4; ++i) {
        SceneManager::SetCurrentScene("TitleScene");
        frame(false, 0, 0, false, 0);
        const Vector2 expected{width * 0.5f + (positions[i].x - 960) * scale,
                               height * 0.5f + (positions[i].y - 540) * scale};
        frame(false, 0, 0, false, i * 1150000 + 10000);
        assert(DirectWrite::draws.size() == i + 3);
        const auto start = center(DirectWrite::draws[i].rect);
        assert(DirectWrite::draws[i].text == text[i] && outside(start));
        if (i == 0 || i == 2) assert(start.y > height);
        if (i == 1) assert(start.y < 0);
        if (i == 3) assert(start.x > width);
        assert(start.x * directions[i].x < expected.x * directions[i].x);
        assert(start.y * directions[i].y < expected.y * directions[i].y);
        assert(CStaticMeshRenderer::cars.size() >= 3);
        const auto& cars = CStaticMeshRenderer::cars;
        const std::vector<CStaticMeshRenderer::DrawnCar> enteringCars(cars.end() - 3, cars.end());
        for (const auto& car : enteringCars) assert(outside(car.position));

        frame(false, 0, 0, false, 900000);
        const auto moving = center(DirectWrite::draws[i].rect);
        assert(!outside(moving) && (moving.x - start.x) * directions[i].x > 0 && (moving.y - start.y) * directions[i].y > 0);
        assert(cars.size() == 3);
        for (std::size_t j = 0; j < 3; ++j) {
            const auto& car = cars[j];
            const auto& entered = enteringCars[j];
            assert(near(car.position.x - entered.position.x, moving.x - start.x));
            assert(near(car.position.y - entered.position.y, moving.y - start.y));
            assert(near(car.yaw, entered.yaw));
        }
        const float movingTilt = DirectWrite::draws[i].tilt;
        assert(i == 3 ? movingTilt > 0.0f && movingTilt < 17.0f : movingTilt == 0.0f);

        frame(false, 0, 0, false, 130000);
        const auto placed = center(DirectWrite::draws[i].rect);
        assert(near(placed.x, expected.x) && near(placed.y, expected.y));
        assert(DirectWrite::draws[i].tilt == (i == 3 ? 17.0f : 0.0f));
        assert(cars.size() == 3);
        const auto parked = CStaticMeshRenderer::cars.back().position;

        frame(false, 0, 0, false, 350000);
        const auto leaving = CStaticMeshRenderer::cars[2];
        assert((leaving.position.x - parked.x) * directions[i].x < 0);
        assert((leaving.position.y - parked.y) * directions[i].y < 0);
        assert(near(leaving.yaw - enteringCars.back().yaw, DirectX::XM_PI));
        const auto stillPlaced = center(DirectWrite::draws[i].rect);
        assert(near(stillPlaced.x, placed.x) && near(stillPlaced.y, placed.y));
    }
    frame(false, 0, 0, false, 1000000);
    assert(CStaticMeshRenderer::cars.empty() && HumanActor::players.empty());
    assert(DirectWrite::lines == std::vector<std::string>({"チ", "カ", "コ", "レ", "はじめる", "おわる"}));
    assert(DirectWrite::draws.front().fontSize > DirectWrite::draws.back().fontSize);
    for (std::size_t i = 1; i < 4; ++i)
        assert(DirectWrite::draws[i - 1].rect.right < DirectWrite::draws[i].rect.left);
    assert(DirectWrite::draws[4].rect.bottom < DirectWrite::draws[5].rect.top);
}

struct CrossingFrame {
    HumanActor::DrawnPlayer player;
    std::vector<CStaticMeshRenderer::DrawnCar> cars;
};

CrossingFrame sampleCrossing() {
    assert(HumanActor::players.size() == 1 && CStaticMeshRenderer::cars.size() == 15);
    auto bodies = CStaticMeshRenderer::cars;
    std::erase_if(bodies, [](const auto& part) { return part.asset == CStaticMesh::Asset::ChaseLimb; });
    assert(bodies.size() == 11);
    return {HumanActor::players.front(), bodies};
}

int crossingRoute(Vector2 position, Vector2 movement) {
    const Vector2 lines[][2]{
        {{0, 133}, {1920, 886}}, {{435, 0}, {1520, 1080}},
        {{1418, 0}, {445, 1080}}, {{1920, 141}, {0, 886}},
    };
    const auto atResolution = [](Vector2 point) {
        return Vector2{point.x * Application::width / 1920.0f, point.y * Application::height / 1080.0f};
    };
    for (int route = 0; route < 8; ++route) {
        const int side = route % 2;
        const auto entry = atResolution(lines[route / 2][side]);
        const auto delta = atResolution(lines[route / 2][1 - side]) - entry;
        // 0.2秒で、表示されている経路の10分の1を進む。
        if (!near(movement.x * 10.0f, delta.x) || !near(movement.y * 10.0f, delta.y)) continue;
        const float fraction = (position.x - entry.x) / delta.x;
        assert(fraction > 0.0f && fraction < 1.0f);
        assert(near(position.y, entry.y + delta.y * fraction));
        return route;
    }
    assert(false && "The convoy must follow a reference line at a two-second crossing pace");
    return -1;
}

void checkCrossings(unsigned width, unsigned height) {
    Application::width = width;
    Application::height = height;
    SceneManager::SetCurrentScene("TitleScene");
    const auto step = [](uint64_t time = 50000) { frame(false, 0, 0, false, time); };
    step(0);
    assert(HumanActor::players.empty());
    step(5500000);
    assert(HumanActor::players.empty() && CStaticMeshRenderer::cars.empty());
    assert(DustParticleSystem::current && DustParticleSystem::current->activeCount() == 0);
    assert(DustParticleSystem::current->emissionCalls == 0);
    assert(DirectWrite::lines == std::vector<std::string>({"チ", "カ", "コ", "レ", "はじめる", "おわる"}));

    std::array<bool, 8> usedRoutes{};
    int lastRoute = -1;
    for (int pass = 0; pass < 9; ++pass) {
        for (int wait = 0; wait < 20 && HumanActor::players.empty(); ++wait) step();
        const auto entering = sampleCrossing();
        assert(outside(entering.player.position));
        for (const auto& car : entering.cars) assert(outside(car.position));

        step(1250000);
        const auto first = sampleCrossing();
        step(200000);
        const auto second = sampleCrossing();
        const auto* dust = DustParticleSystem::current;
        assert(dust->activeCount() > 0 && dust->emissionCalls > 0);
        // 砂煙の発生地点は、後ろを追うモグラの描画位置と一致する。
        const auto dustPosition = Renderer::screenPoint(dust->lastPosition);
        assert(near(dustPosition.x, second.cars.back().position.x));
        assert(near(dustPosition.y, second.cars.back().position.y));
        const auto drawCalls = dust->drawCalls;
        const auto emissionCalls = dust->emissionCalls;
        step(0);
        assert(dust->drawCalls == drawCalls + 1 && dust->emissionCalls == emissionCalls);
        const auto movement = second.player.position - first.player.position;
        const int route = crossingRoute(first.player.position, movement);
        assert(route != lastRoute);
        lastRoute = route;
        if (pass < 8) {
            assert(!usedRoutes[route]);
            usedRoutes[route] = true;
        }
        assert(near(first.player.scale, HumanActor::DEFAULT_MODEL_SCALE));
        const float worldPerPixel = Renderer::projection.height / height;
        const float pixelsMoved = std::hypot(movement.x, movement.y);
        assert(near(HumanActor::walkSpeed, pixelsMoved * worldPerPixel / 0.2f));
        assert(near(-std::sin(first.player.yaw), movement.x / pixelsMoved));
        assert(near(std::cos(first.player.yaw), movement.y / pixelsMoved));
        for (std::size_t index = 0; index < second.cars.size(); ++index) {
            const auto& car = second.cars[index];
            const auto& prior = first.cars[index];
            const Vector2 gap = second.player.position - car.position;
            const float behind = (gap.x * movement.x + gap.y * movement.y) * worldPerPixel / pixelsMoved;
            const float sideways = (gap.x * movement.y - gap.y * movement.x) * worldPerPixel / pixelsMoved;
            assert(!outside(car.position));
            assert(near(car.position.x - prior.position.x, movement.x));
            assert(near(car.position.y - prior.position.y, movement.y));
            assert(near(car.yaw, second.player.yaw));
            if (index < 10) {
                assert(car.asset == CStaticMesh::Asset::Follower && near(car.scale, 0.4f));
                assert(behind > 25.0f && behind < 100.0f && std::abs(sideways) < 30.0f);
            } else {
                assert(car.asset == CStaticMesh::Asset::Chase && near(car.scale, 3.4f));
                assert(behind > 100.0f && near(sideways, 0.0f));
            }
        }

        auto leaving = second;
        for (int wait = 0; wait < 50 && !HumanActor::players.empty(); ++wait) {
            leaving = sampleCrossing();
            step();
        }
        assert(HumanActor::players.empty() && CStaticMeshRenderer::cars.empty());
        assert(DustParticleSystem::current->activeCount() == 0);
        assert(outside(leaving.player.position));
        for (const auto& car : leaving.cars) assert(outside(car.position));
    }
}

void checkLoading() {
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()));
    assert(DirectWrite::lines.back() == "ローディング…" && DirectWrite::hovered.size() == 7);
    const auto& loading = DirectWrite::draws.back();
    assert(loading.alignment == DWRITE_TEXT_ALIGNMENT_TRAILING);
    assert(loading.rect.left > Application::width / 2 && loading.rect.right < Application::width);
    assert(loading.rect.top > Application::height / 2 && loading.rect.bottom < Application::height);
}

int main() {
    SceneManager::Init();
    SceneManager::SetCurrentScene("TitleScene");
    frame(false);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()));
    assert(!SceneManager::GetCurrentScene()->showsDebugInformation());
    assert(field::loads == 1 && field::draws == 1 && WallScene::loads == 0);
    assert(CShader::loads == 1 && CStaticMeshRenderer::loads == 12 && HumanActor::loads == 1);
    checkIntro(1280, 720);
    checkCrossings(1280, 720);

    frame(false, 24, 36, true);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()) && quitCount == 0);
    frame(false, 640, 536);
    assert(DirectWrite::hovered.size() == 1);
    const auto start = DirectWrite::draws[4].rect;
    assert(DirectWrite::hovered[0].top == start.top && DirectWrite::hovered[0].bottom == start.bottom);
    ImGui::GetIO().WantCaptureMouse = true;
    frame(false, 640, 536, true);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()) && DirectWrite::hovered.empty());
    ImGui::GetIO().WantCaptureMouse = false;
    frame(false, 640, 536, true);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene())); // すでに押し続けているボタンでは、開始できない。

    ImGui::GetIO().WantCaptureKeyboard = true;
    frame(true);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()));
    assert(DirectWrite::loadingDraws == 0);
    ImGui::GetIO().WantCaptureKeyboard = false;
    frame(false);

    frame(true);
    assert(DirectWrite::lines.front()=="ステージセレクト" && WallScene::selectedStage==0);
    frame(false);
    // 描画していない場合は、更新が再度来ても読み込み画面からゲームへ進まない。
    setInput(true, 0, 0, false);
    SceneManager::Update(1000000);
    setInput(true, 0, 0, false);
    SceneManager::Update(1000000);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()) && WallScene::loads == 0);
    frame(true);
    assert(WallScene::selectedStage==1);
    checkLoading();
    frame(true, 640, 633, true, 100000);
    checkLoading();
    assert(quitCount == 0 && WallScene::loads == 0);
    frame(true, 0, 0, false, 200000);
    auto* gameplay = dynamic_cast<WallScene*>(SceneManager::GetCurrentScene());
    assert(gameplay && gameplay->elapsed == 0);
    assert(WallScene::entries == 1 && WallScene::updates == 0 && WallScene::draws == 1);
    frame(true);
    assert(SceneManager::GetCurrentScene() == gameplay && gameplay->elapsed == 1);
    frame(false);
    frame(true);
    assert(dynamic_cast<ResultScene*>(SceneManager::GetCurrentScene()));
    assert(DirectWrite::loads == 4);
    assert(DirectWrite::lines == std::vector<std::string>({"クリア", "回収数", "3/12",
        "残り時間", "01:23", "増やした仲間", "22", "ENTERでタイトルへ"}));
    const int updates = WallScene::updates, debugDraws = WallScene::debugDraws;
    frame(true);
    assert(dynamic_cast<ResultScene*>(SceneManager::GetCurrentScene()));
    frame(false);
    frame(true);
    frame(true);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()));
    assert(WallScene::updates == updates && WallScene::debugDraws == debugDraws);
    assert(DirectWrite::draws.front().text == "チ" && outside(center(DirectWrite::draws.front().rect)));
    assert(DirectWrite::draws.size() == 3);

    checkIntro(2560, 1080);
    checkCrossings(2560, 1080);

    Application::width = 1920;
    Application::height = 1080;
    frame(false, 960, 949);
    assert(DirectWrite::hovered.size() == 1 && DirectWrite::draws.back().fontSize == 72.0f);
    assert(DirectWrite::draws.front().fontSize == 272.0f);
    const auto quit = DirectWrite::draws.back().rect;
    assert((quit.left + quit.right) * 0.5f == 960.0f && (quit.top + quit.bottom) * 0.5f == 949.0f);
    frame(false, 960, 949, true);
    assert(quitCount == 1 && dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()));
    frame(false, 960, 949, true);
    assert(quitCount == 1);
    SceneManager::SetCurrentScene("TitleScene");
    frame(false, 0, 0, false, 0);
    Application::width = 960;
    Application::height = 720;
    frame(false, 480, 492);
    assert(DirectWrite::draws.size() == 3 && DirectWrite::draws[1].text == "はじめる");
    assert(DirectWrite::hovered.size() == 1 && DirectWrite::draws[1].fontSize == 36.0f);
    frame(false, 480, 492, true);
    assert(DirectWrite::lines.front()=="ステージセレクト");
    frame(false, 720, 400);
    frame(false, 720, 400, true);
    assert(WallScene::selectedStage==6);
    checkLoading();
    assert(WallScene::entries == 1);
    frame(false, 480, 492, true, 300000);
    assert(SceneManager::GetCurrentScene() == gameplay && gameplay->elapsed == 0);
    assert(field::loads == 1 && WallScene::loads == 1 && WallScene::entries == 2);
    ResultScene::show({ResultOutcome::GameOver, 0, 2, "05:00", 0});
    frame(false);
    assert(dynamic_cast<ResultScene*>(SceneManager::GetCurrentScene()));
    assert(DirectWrite::loads == 4 && DirectWrite::lines.front() == "ゲームオーバー");
    assert(DirectWrite::lines[2] == "0/2" && DirectWrite::lines[4] == "05:00");

    SceneManager::Dispose();
    SceneManager::Update(16667);
    SceneManager::Draw(16667);
    assert(!SceneManager::GetCurrentScene());
    assert(field::disposals == 1 && WallScene::disposals == 1 && DirectWrite::destructions == 4);
    assert(CStaticMeshRenderer::disposals == 12 && HumanActor::disposals == 1);
    assert(GrassBatch::disposals == 1);
    assert(DustParticleSystem::current == nullptr);
    std::cout << "Scene transitions passed: title deliveries, eight randomized two-second crossings, loading, controls and replay.\n";
}
'''

with tempfile.TemporaryDirectory(prefix='scene-transitions-') as tmp:
    directory = Path(tmp)
    sources = ('system/scenemanager.cpp', 'scene/TitleScene.cpp', 'scene/ResultScene.cpp')
    headers = ('system/IScene.h', 'system/scenemanager.h', 'system/SceneClassFactory.h',
               'scene/TitleScene.h', 'scene/ResultScene.h', 'system/GrassPlacement.h',
               'system/MoleWalk.h', 'system/MoleModelParts.h', 'gameobject/MoleDraw.h')
    headers += ('system/DustParticles.h',)
    headers += ('system/InsectWalk.h', 'system/InsectModelParts.h', 'gameobject/InsectDraw.h')
    for name in (*sources, *headers):
        dest = directory / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes((root / name).read_bytes())
    (directory / 'gameobject').mkdir(exist_ok=True)
    (directory / 'system/imgui').mkdir()
    for name in ('scene/TitleShadows.h', 'system/renderer.h', 'system/DirectWrite.h', 'system/transform.h',
                 'system/CShader.h', 'system/CStaticMeshRenderer.h', 'system/HumanActor.h', 'system/GrassBatch.h',
                 'system/DustParticleSystem.h',
                 'gameobject/field.h', 'gameobject/FollowerCar.h', 'gameobject/ChaseEnemy.h'):
        (directory / name).write_text('#include "../rendering.h"\n')
    (directory / 'system/imgui/imgui.h').write_text('''#pragma once
namespace ImGui {
    struct IO { bool WantCaptureMouse{}, WantCaptureKeyboard{}; };
    inline IO& GetIO() { static IO io; return io; }
}
''')
    (directory / 'Application.h').write_text('#include "rendering.h"\n')
    (directory / 'rendering.h').write_text(rendering)
    (directory / 'system/noncopyable.h').write_text('struct NonCopyable {};\n')
    (directory / 'dinput.h').write_text('''#pragma once
constexpr int DIK_RETURN = 28, DIK_ESCAPE = 1, DIK_UP = 200, DIK_DOWN = 208,
    DIK_LEFT = 203, DIK_RIGHT = 205, DIK_W = 17, DIK_A = 30, DIK_S = 31, DIK_D = 32;
inline int quitCount{};
inline void PostQuitMessage(int code) { assert(code == 0); ++quitCount; }
''')
    (directory / 'system/Inputmanager.h').write_text(r'''
#pragma once
#include "dinput.h"
class CInputManager {
    bool down{}, triggered{};
    int mouseX{}, mouseY{};
    bool mouseDown{}, mouseTriggered{};
public:
    enum MouseButton { MOUSE_LEFT };
    static CInputManager& GetInstance() { static CInputManager instance; return instance; }
    void setEnter(bool pressed) { triggered = pressed && !down; down = pressed; }
    bool IsKeyTriggered(int key) const { return key == DIK_RETURN && triggered; }
    void setMouse(int x, int y, bool pressed) {
        mouseX = x; mouseY = y; mouseTriggered = pressed && !mouseDown; mouseDown = pressed;
    }
    int GetMouseX() const { return mouseX; }
    int GetMouseY() const { return mouseY; }
    bool IsMouseTriggered(MouseButton) const { return mouseTriggered; }
};
''')
    (directory / 'scene/WallScene.h').write_text(wall_stub)
    (directory / 'check.cpp').write_text(test)
    executable = directory / 'check'
    subprocess.run(['g++', '-std=c++20', '-Wall', '-Wextra', '-Werror', '-I', tmp,
                    *(str(directory / name) for name in sources), str(directory / 'check.cpp'),
                    '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)

