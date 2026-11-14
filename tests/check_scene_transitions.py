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
#include <cassert>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

struct Vector3 {
    float x, y, z;
    Vector3(float x, float y, float z) : x(x), y(y), z(z) {}
};
struct Vector4 {
    float x{}, y{}, z{}, w{};
    Vector4() = default;
    Vector4(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {}
};
using Color = Vector4;
struct LIGHT { bool Enable{}; Vector4 Direction, Diffuse; };
struct Matrix4x4 {
    float width{}, height{};
};
namespace DirectX {
    inline Matrix4x4 XMMatrixLookAtLH(Vector3 eye, Vector3 at, Vector3 up) {
        assert(eye.x == 0 && eye.y > 0 && eye.z == 0);
        assert(at.x == 0 && at.y == 0 && at.z == 0 && up.x == 0 && up.y == 0 && up.z == 1);
        return {};
    }
    inline Matrix4x4 XMMatrixOrthographicLH(float width, float height, float nearPlane, float farPlane) {
        assert(0 < nearPlane && nearPlane < 350 && farPlane > 351);
        return {width, height};
    }
}
struct Application {
    static inline unsigned width = 1280, height = 720;
    static unsigned GetWidth() { return width; }
    static unsigned GetHeight() { return height; }
};
struct Renderer {
    static inline Matrix4x4 projection;
    static inline bool viewSet{};
    static void* GetSwapChain() { return nullptr; }
    static void SetClearColor(Color color) { assert(color.x == color.y && color.y == color.z); }
    static void SetLight(LIGHT light) {
        assert(light.Enable && light.Direction.y == -1 && light.Diffuse.x == light.Diffuse.y && light.Diffuse.y == light.Diffuse.z);
    }
    static void SetViewMatrix(Matrix4x4*) { viewSet = true; }
    static void SetProjectionMatrix(Matrix4x4* matrix) { projection = *matrix; }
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
namespace FontList { enum class FontName { Google }; }
constexpr int DWRITE_FONT_WEIGHT_BOLD = 700, DWRITE_TEXT_ALIGNMENT_CENTER = 2;
constexpr int DWRITE_PARAGRAPH_ALIGNMENT_CENTER = 1, D2D1_DRAW_TEXT_OPTIONS_NONE = 0;
struct FontData {
    FontList::FontName font{};
    int fontWeight{}, textAlignment{}, paragraphAlignment{};
    float fontSize{};
    D2D1::ColorF Color{D2D1::ColorF::White};
};
inline bool FAILED(int status) { return status < 0; }
struct DirectWrite {
    struct Draw { std::string text; Rect rect; float fontSize; };
    static inline int loads{}, destructions{};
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
    void DrawString(const std::string& text, Rect rect, int = 0, bool = false) {
        lines.push_back(text);
        draws.push_back({text, rect, font.fontSize});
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
    void init() override { ++loads; }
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

void frame(bool enter, int x = 0, int y = 0, bool click = false) {
    auto& input = CInputManager::GetInstance();
    input.setEnter(enter);
    input.setMouse(x, y, click);
    DirectWrite::draws.clear();
    DirectWrite::hovered.clear();
    SceneManager::Update(16667);
    SceneManager::Draw(16667);
    SceneManager::GetCurrentScene()->drawDebugUI();
}

int main() {
    SceneManager::Init();
    SceneManager::SetCurrentScene("TitleScene");
    frame(false);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()));
    assert(!SceneManager::GetCurrentScene()->showsDebugInformation());
    assert(field::loads == 1 && field::draws == 1 && WallScene::loads == 0);
    assert(DirectWrite::lines == std::vector<std::string>({"チ", "カ", "コ", "レ", "はじめる", "おわる"}));
    assert(DirectWrite::hovered.empty() && DirectWrite::draws.front().fontSize > DirectWrite::draws.back().fontSize);
    for (std::size_t i = 1; i < 4; ++i)
        assert(DirectWrite::draws[i - 1].rect.right < DirectWrite::draws[i].rect.left);
    assert(DirectWrite::draws[4].rect.bottom < DirectWrite::draws[5].rect.top);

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
    ImGui::GetIO().WantCaptureKeyboard = false;
    frame(false);

    frame(true);
    auto* gameplay = dynamic_cast<WallScene*>(SceneManager::GetCurrentScene());
    assert(gameplay && gameplay->elapsed == 0);
    assert(WallScene::entries == 1 && WallScene::updates == 0 && WallScene::draws == 1);
    frame(true);
    assert(SceneManager::GetCurrentScene() == gameplay && gameplay->elapsed == 1);
    frame(false);
    frame(true);
    assert(dynamic_cast<ResultScene*>(SceneManager::GetCurrentScene()));
    assert(DirectWrite::loads == 3);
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
    frame(false);
    Application::width = 960;
    Application::height = 720;
    frame(false, 480, 492);
    assert(DirectWrite::hovered.size() == 1 && DirectWrite::draws[4].fontSize == 36.0f);
    frame(false, 480, 492, true);
    assert(SceneManager::GetCurrentScene() == gameplay && gameplay->elapsed == 0);
    assert(field::loads == 1 && WallScene::loads == 1 && WallScene::entries == 2);
    ResultScene::show({ResultOutcome::GameOver, 0, 2, "05:00", 0});
    frame(false);
    assert(dynamic_cast<ResultScene*>(SceneManager::GetCurrentScene()));
    assert(DirectWrite::loads == 3 && DirectWrite::lines.front() == "ゲームオーバー");
    assert(DirectWrite::lines[2] == "0/2" && DirectWrite::lines[4] == "05:00");

    SceneManager::Dispose();
    SceneManager::Update(16667);
    SceneManager::Draw(16667);
    assert(!SceneManager::GetCurrentScene());
    assert(field::disposals == 1 && WallScene::disposals == 1 && DirectWrite::destructions == 3);
    std::cout << "Scene transitions passed: floor rendering, title layout, mouse start/quit/hover, Enter, result snapshots and replay.\n";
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
    for name in ('system/renderer.h', 'system/DirectWrite.h', 'gameobject/field.h'):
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
