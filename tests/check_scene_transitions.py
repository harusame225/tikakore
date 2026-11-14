"""Compile the actual scene manager, title and result scenes with render/input stubs."""
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parent.parent
for project in root.glob('*.vcxproj*'):
    entries = [node.get('Include') for node in ET.parse(project).iter()]
    for name in ('TitleScene', 'WallScene', 'ResultScene'):
        for extension in ('h', 'cpp'):
            assert entries.count(f'scene\\{name}.{extension}') == 1
assert 'SceneManager::SetCurrentScene("TitleScene")' in (root / 'game.cpp').read_text(encoding='cp932')

rendering = r'''
#pragma once
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

struct Vector2 {
    float x{}, y{};
    void Normalize() { *this = *this * (1.0f / std::hypot(x, y)); }
    Vector2 operator+(Vector2 p) const { return {x + p.x, y + p.y}; }
    Vector2 operator-(Vector2 p) const { return {x - p.x, y - p.y}; }
    Vector2 operator*(float scale) const { return {x * scale, y * scale}; }
};
struct Vector3 {
    float x{}, y{}, z{};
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
    static const Matrix4x4 Identity;
};
inline const Matrix4x4 Matrix4x4::Identity{};
struct SRT {
    Vector3 pos{}, scale{1.0f, 1.0f, 1.0f}, rot{};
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
    void Load(const std::string& filename, const std::string& directory) {
        assert(filename == "assets/model/car001.x" && directory == "assets/model/");
    }
};
struct CStaticMeshRenderer {
    struct DrawnCar { Vector2 position; float yaw; };
    static inline int loads{}, disposals{};
    static inline std::vector<DrawnCar> cars;
    void Init(CStaticMesh&) { ++loads; }
    void Draw() {
        assert(CShader::bound && Renderer::brightness > 0.32f && Renderer::world.scale.x > 0.0f);
        cars.push_back({Renderer::screenPoint(Renderer::world.position), Renderer::world.rotation.y});
    }
    ~CStaticMeshRenderer() { ++disposals; }
};
struct Segment {
    struct Endpoints { Vector2 from, to; };
    static inline std::vector<Endpoints> tethers;
    Vector3 start, end;
    Segment(Vector3 from, Vector3 to) : start(from), end(to) {}
    void SetWidth(float width) { assert(width > 0.0f); }
    void Draw(Matrix4x4, Color) {
        CShader::bound = false;
        tethers.push_back({Renderer::screenPoint(start), Renderer::screenPoint(end)});
    }
};
class IScene;
struct field {
    static inline int loads{}, draws{}, disposals{};
    float sizeX{}, sizeZ{};
    explicit field(IScene*) {}
    void setsize(float width, float height) { sizeX = width; sizeZ = height; }
    void init() { assert(sizeX == 1000.0f && sizeZ == 1000.0f); ++loads; }
    void draw(uint64_t) {
        assert(Renderer::viewSet && Renderer::projection.width <= sizeX && Renderer::projection.height <= sizeZ);
        assert(Renderer::brightness == 0.32f);
        const float aspect = static_cast<float>(Application::width) / Application::height;
        assert(std::abs(Renderer::projection.width / Renderer::projection.height - aspect) < .001f);
        ++draws;
    }
    void dispose() { ++disposals; }
};
struct Rect { float left, top, right, bottom; };
using D2D1_RECT_F = Rect;
namespace D2D1 {
    inline Rect RectF(float left, float top, float right, float bottom) { return {left, top, right, bottom}; }
    struct ColorF { enum Enum { White }; ColorF(Enum) {} };
}
namespace FontList { enum class FontName { Google }; constexpr auto GameFont = FontName::Google; }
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
    struct Draw { std::string text; Rect rect; float fontSize, tilt; int alignment; };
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
        assert(font.font == FontList::GameFont);
        lines.push_back(text);
        draws.push_back({text, rect, font.fontSize, tilt, font.textAlignment});
        if (text == "ロード中…") ++loadingDraws;
    }
};
'''

test = r'''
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
    CStaticMeshRenderer::cars.clear();
    Segment::tethers.clear();
    SceneManager::Update(elapsed);
    SceneManager::Draw(elapsed);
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
        const auto firstCar = CStaticMeshRenderer::cars.back();
        for (std::size_t j = CStaticMeshRenderer::cars.size() - 3; j < CStaticMeshRenderer::cars.size(); ++j)
            assert(outside(CStaticMeshRenderer::cars[j].position));

        frame(false, 0, 0, false, 900000);
        const auto moving = center(DirectWrite::draws[i].rect);
        assert(!outside(moving) && (moving.x - start.x) * directions[i].x > 0 && (moving.y - start.y) * directions[i].y > 0);
        assert(CStaticMeshRenderer::cars.size() == 3 && Segment::tethers.size() == 3);
        for (std::size_t j = 0; j < 3; ++j) {
            const auto& car = CStaticMeshRenderer::cars[j];
            const auto& tether = Segment::tethers[j];
            assert(near(car.position.x, tether.from.x) && near(car.position.y, tether.from.y));
            assert(near(moving.x, tether.to.x) && near(moving.y, tether.to.y));
            assert(near(car.yaw, firstCar.yaw));
        }
        const float movingTilt = DirectWrite::draws[i].tilt;
        assert(i == 3 ? movingTilt > 0.0f && movingTilt < 17.0f : movingTilt == 0.0f);

        frame(false, 0, 0, false, 130000);
        const auto placed = center(DirectWrite::draws[i].rect);
        assert(near(placed.x, expected.x) && near(placed.y, expected.y));
        assert(DirectWrite::draws[i].tilt == (i == 3 ? 17.0f : 0.0f));
        assert(CStaticMeshRenderer::cars.size() == 3 && Segment::tethers.empty());
        const auto parked = CStaticMeshRenderer::cars.back().position;

        frame(false, 0, 0, false, 350000);
        const auto leaving = CStaticMeshRenderer::cars[2];
        assert((leaving.position.x - parked.x) * directions[i].x < 0);
        assert((leaving.position.y - parked.y) * directions[i].y < 0);
        assert(near(leaving.yaw - firstCar.yaw, DirectX::XM_PI));
        const auto stillPlaced = center(DirectWrite::draws[i].rect);
        assert(near(stillPlaced.x, placed.x) && near(stillPlaced.y, placed.y));
    }
    frame(false, 0, 0, false, 1000000);
    assert(CStaticMeshRenderer::cars.empty() && Segment::tethers.empty());
    assert(DirectWrite::lines == std::vector<std::string>({"チ", "カ", "コ", "レ", "はじめる", "おわる"}));
    assert(DirectWrite::draws.front().fontSize > DirectWrite::draws.back().fontSize);
    for (std::size_t i = 1; i < 4; ++i)
        assert(DirectWrite::draws[i - 1].rect.right < DirectWrite::draws[i].rect.left);
    assert(DirectWrite::draws[4].rect.bottom < DirectWrite::draws[5].rect.top);
}

void checkLoading() {
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()));
    assert(DirectWrite::lines.back() == "ロード中…" && DirectWrite::hovered.empty());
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
    assert(CShader::loads == 1 && CStaticMeshRenderer::loads == 1);
    checkIntro(1280, 720);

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
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene())); // An already held button cannot start.

    ImGui::GetIO().WantCaptureKeyboard = true;
    frame(true);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()));
    assert(DirectWrite::loadingDraws == 0);
    ImGui::GetIO().WantCaptureKeyboard = false;
    frame(false);

    // Without a draw, loading must not enter gameplay even if another update arrives.
    setInput(true, 0, 0, false);
    SceneManager::Update(1000000);
    setInput(true, 0, 0, false);
    SceneManager::Update(1000000);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()) && WallScene::loads == 0);
    frame(true);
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
    assert(CStaticMeshRenderer::disposals == 1);
    std::cout << "Scene transitions passed: follower deliveries and return routes, loading, mouse and keyboard controls, results and replay.\n";
}
'''

with tempfile.TemporaryDirectory(prefix='scene-transitions-') as tmp:
    directory = Path(tmp)
    sources = ('system/scenemanager.cpp', 'scene/TitleScene.cpp', 'scene/ResultScene.cpp')
    headers = ('system/IScene.h', 'system/scenemanager.h', 'system/SceneClassFactory.h',
               'scene/TitleScene.h', 'scene/ResultScene.h')
    for name in (*sources, *headers):
        dest = directory / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes((root / name).read_bytes())
    (directory / 'gameobject').mkdir()
    (directory / 'system/imgui').mkdir()
    for name in ('system/renderer.h', 'system/DirectWrite.h', 'system/C3DShape.h',
                 'system/CShader.h', 'system/CStaticMeshRenderer.h', 'gameobject/field.h'):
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
constexpr int DIK_RETURN = 28;
inline int quitCount{};
inline void PostQuitMessage(int code) { assert(code == 0); ++quitCount; }
''')
    (directory / 'system/Inputmanager.h').write_text(r'''
#pragma once
class CInputManager {
    bool down{}, triggered{};
    int mouseX{}, mouseY{};
    bool mouseDown{}, mouseTriggered{};
public:
    enum MouseButton { MOUSE_LEFT };
    static CInputManager& GetInstance() { static CInputManager instance; return instance; }
    void setEnter(bool pressed) { triggered = pressed && !down; down = pressed; }
    bool IsKeyTriggered(int) const { return triggered; }
    void setMouse(int x, int y, bool pressed) {
        mouseX = x; mouseY = y; mouseTriggered = pressed && !mouseDown; mouseDown = pressed;
    }
    int GetMouseX() const { return mouseX; }
    int GetMouseY() const { return mouseY; }
    bool IsMouseTriggered(MouseButton) const { return mouseTriggered; }
};
''')
    (directory / 'check.cpp').write_text(test)
    executable = directory / 'check'
    subprocess.run(['g++', '-std=c++20', '-Wall', '-Wextra', '-Werror', '-I', tmp,
                    *(str(directory / name) for name in sources), str(directory / 'check.cpp'),
                    '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
