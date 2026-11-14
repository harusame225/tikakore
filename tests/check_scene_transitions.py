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
#include <string>
#include <vector>

struct Matrix4x4 {
    float x, y, z;
    static Matrix4x4 CreateTranslation(float x, float y, float z) { return {x, y, z}; }
};
struct Application {
    static unsigned GetWidth() { return 1280; }
    static unsigned GetHeight() { return 720; }
};
struct Renderer {
    static inline bool depthEnabled = true;
    static void SetDepthEnable(bool enable) { depthEnabled = enable; }
    static void* GetSwapChain() { return nullptr; }
};
struct CSprite {
    static inline int loads{}, draws{}, disposals{};
    CSprite(int width, int height, const char* path) {
        assert(width == 1280 && height == 720 && std::string(path) == "assets/texture/Title.png");
        ++loads;
    }
    void Draw(Matrix4x4 position) {
        assert(!Renderer::depthEnabled && position.x == 640 && position.y == 360 && position.z == 0);
        ++draws;
    }
    void Dispose() { ++disposals; }
};
struct Rect {};
namespace D2D1 {
    inline Rect RectF(float, float, float, float) { return {}; }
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
    static inline int loads{}, destructions{};
    static inline std::vector<std::string> lines;
    ~DirectWrite() { ++destructions; }
    int Init(void*) { ++loads; return 0; }
    void SetFont(FontData) {}
    void DrawFadedOverlay(const std::string&, Rect, float, float opacity) {
        assert(opacity == 1.0f); lines.clear();
    }
    void DrawString(const std::string& text, Rect, int, bool) { lines.push_back(text); }
};
'''

test = r'''
#include "rendering.h"
#include "dinput.h"
#include "system/Inputmanager.h"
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

void frame(bool enter) {
    CInputManager::GetInstance().setEnter(enter);
    SceneManager::Update(16667);
    SceneManager::Draw(16667);
    SceneManager::GetCurrentScene()->drawDebugUI();
}

int main() {
    SceneManager::Init();
    SceneManager::SetCurrentScene("TitleScene");
    frame(false);
    assert(dynamic_cast<TitleScene*>(SceneManager::GetCurrentScene()));
    assert(CSprite::loads == 1 && CSprite::draws == 1 && Renderer::depthEnabled && WallScene::loads == 0);

    frame(true);
    auto* gameplay = dynamic_cast<WallScene*>(SceneManager::GetCurrentScene());
    assert(gameplay && gameplay->elapsed == 0);
    assert(WallScene::entries == 1 && WallScene::updates == 0 && WallScene::draws == 1);
    frame(true);
    assert(SceneManager::GetCurrentScene() == gameplay && gameplay->elapsed == 1);
    frame(false);
    frame(true);
    assert(dynamic_cast<ResultScene*>(SceneManager::GetCurrentScene()));
    assert(DirectWrite::loads == 1);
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

    frame(false);
    frame(true);
    assert(SceneManager::GetCurrentScene() == gameplay && gameplay->elapsed == 0);
    assert(CSprite::loads == 1 && WallScene::loads == 1 && WallScene::entries == 2);
    ResultScene::show({ResultOutcome::GameOver, 0, 2, "05:00", 0});
    frame(false);
    assert(dynamic_cast<ResultScene*>(SceneManager::GetCurrentScene()));
    assert(DirectWrite::loads == 1 && DirectWrite::lines.front() == "ゲームオーバー");
    assert(DirectWrite::lines[2] == "0/2" && DirectWrite::lines[4] == "05:00");

    SceneManager::Dispose();
    SceneManager::Update(16667);
    SceneManager::Draw(16667);
    assert(!SceneManager::GetCurrentScene());
    assert(CSprite::disposals == 1 && WallScene::disposals == 1 && DirectWrite::destructions == 1);
    std::cout << "Scene transitions passed: factory registration, single-frame Enter, result snapshots, replay, debug UI and disposal.\n";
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
    for name in ('system/renderer.h', 'system/DirectWrite.h', 'system/CSprite.h'):
        (directory / name).write_text('#include "../rendering.h"\n')
    (directory / 'Application.h').write_text('#include "rendering.h"\n')
    (directory / 'rendering.h').write_text(rendering)
    (directory / 'system/noncopyable.h').write_text('struct NonCopyable {};\n')
    (directory / 'dinput.h').write_text('#pragma once\nconstexpr int DIK_RETURN = 28;\n')
    (directory / 'system/Inputmanager.h').write_text(r'''
#pragma once
class CInputManager {
    bool down{}, triggered{};
public:
    static CInputManager& GetInstance() { static CInputManager instance; return instance; }
    void setEnter(bool pressed) { triggered = pressed && !down; down = pressed; }
    bool IsKeyTriggered(int) const { return triggered; }
};
''')
    (directory / 'check.cpp').write_text(test)
    executable = directory / 'check'
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-I', tmp,
                    *(str(directory / name) for name in sources), str(directory / 'check.cpp'),
                    '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
