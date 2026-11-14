"""Exercise the real result drawing with a recording DirectWrite adapter."""
from pathlib import Path
import json
import os
import subprocess
import tempfile
from enemy_test_support import block

root = Path(__file__).resolve().parent.parent
scene = (root / 'scene/ResultScene.cpp').read_text(encoding='utf-8-sig')
result_types = (root / 'scene/ResultScene.h').read_text().split('class DirectWrite;', 1)[0]
result_types = result_types[result_types.index('enum class ResultOutcome'):]
harness = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
struct Rect {float left,top,right,bottom;};
namespace D2D1 {
    Rect RectF(float l,float t,float r,float b) {return {l,t,r,b};}
    struct ColorF {enum Enum {White};Enum value;ColorF(Enum v):value(v){}};
}
namespace FontList {enum class FontName {Google};}
constexpr int DWRITE_FONT_WEIGHT_BOLD=700;
constexpr int DWRITE_TEXT_ALIGNMENT_CENTER=2;
constexpr int DWRITE_PARAGRAPH_ALIGNMENT_CENTER=1;
constexpr int D2D1_DRAW_TEXT_OPTIONS_NONE=0;
struct FontData {
    FontList::FontName font{};
    int fontWeight{},textAlignment{},paragraphAlignment{};
    float fontSize{};
    D2D1::ColorF Color{D2D1::ColorF::White};
};
struct DirectWrite {
    struct Draw {std::string text;Rect rect;};
    FontData font;
    int fontChanges{};
    std::vector<Draw> draws;
    Rect background{};
    void SetFont(FontData f) {font=f;++fontChanges;}
    void DrawString(const std::string& s,Rect rect,int options,bool shadow) {
        assert(options==D2D1_DRAW_TEXT_OPTIONS_NONE && shadow);draws.push_back({s,rect});
    }
    void DrawFadedOverlay(const std::string& s,Rect r,float text,float opacity) {
        assert(s.empty() && text==0 && opacity==1);background=r;
    }
};
struct Application {
    static inline int width=1280,height=720;
    static int GetWidth(){return width;}
    static int GetHeight(){return height;}
};
RESULT_TYPES
struct ResultScene {
    GameResult m_result;
    float m_fontSize{};
    std::unique_ptr<DirectWrite> m_textRenderer=std::make_unique<DirectWrite>();
    void draw(uint64_t);
};
DRAW_RESULT
bool near(float a,float b){return std::abs(a-b)<.001f;}
float centerX(Rect r){return (r.left+r.right)*.5f;}
int main() {
    const char* headings[]{"タイムアップ","ゲームオーバー","クリア","FINISHED"};
    const ResultOutcome outcomes[]{ResultOutcome::TimeUp,ResultOutcome::GameOver,
        ResultOutcome::Cleared,ResultOutcome::Finished};
    for(const auto size:std::vector<std::array<int,2>>{{1280,720},{1920,1080},{1600,900},{960,720},{640,360},{2560,1080}}) {
        Application::width=size[0];Application::height=size[1];
        for(int mode=0;mode<4;++mode) {
            ResultScene scene;
            scene.m_result={outcomes[mode],3,12,mode==0?"00:00":"01:23",22};
            scene.draw(0);
            auto& renderer=*scene.m_textRenderer;
            const auto& draws=renderer.draws;
            const float width=static_cast<float>(size[0]),height=static_cast<float>(size[1]);
            assert(renderer.fontChanges==1 && draws.size()==8);
            assert(renderer.font.font==FontList::FontName::Google && renderer.font.fontWeight==DWRITE_FONT_WEIGHT_BOLD);
            assert(renderer.font.textAlignment==DWRITE_TEXT_ALIGNMENT_CENTER);
            assert(renderer.font.paragraphAlignment==DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            assert(renderer.font.Color.value==D2D1::ColorF::White && renderer.font.fontSize>0);
            assert(renderer.background.left==0 && renderer.background.top==0);
            assert(renderer.background.right==width && renderer.background.bottom==height);
            assert(draws[0].text==headings[mode] && draws[7].text=="ENTERでタイトルへ");
            assert(draws[1].text=="回収数" && draws[2].text=="3/12");
            assert(draws[3].text=="残り時間" && draws[4].text==scene.m_result.remainingTime);
            assert(draws[5].text=="増やした仲間" && draws[6].text=="22");
            assert(near(centerX(draws[0].rect),width*.5f) && near(centerX(draws[7].rect),width*.5f));
            for(const auto& draw:draws) {
                const auto r=draw.rect;
                assert(r.left>=0 && r.top>=0 && r.right<=width+.001f && r.bottom<=height+.001f);
                assert(r.left<r.right && r.top<r.bottom);
                assert(r.bottom-r.top>=renderer.font.fontSize*1.2f);
            }
            for(size_t col=0;col<3;++col) {
                const auto label=draws[1+col*2].rect,value=draws[2+col*2].rect;
                assert(near(label.left,value.left) && near(label.right,value.right));
                assert(label.top>draws[0].rect.bottom && label.bottom<value.top);
                assert(value.bottom<draws[7].rect.top);
                assert(near(label.top,draws[1].rect.top) && near(value.top,draws[2].rect.top));
                if(col)assert(draws[1+(col-1)*2].rect.right<label.left);
            }
            assert(near(centerX(draws[1].rect)+centerX(draws[5].rect),width));
            assert(near(centerX(draws[3].rect),width*.5f));
            assert(draws[5].rect.right-draws[5].rect.left>=6*renderer.font.fontSize);
            if(size[0]==1280 && size[1]==720 && mode<3) {
                for(const auto& d:draws)std::cout<<mode<<'\t'<<width<<'\t'<<height<<'\t'<<d.text<<'\t'
                    <<d.rect.left<<'\t'<<d.rect.top<<'\t'<<d.rect.right<<'\t'<<d.rect.bottom<<'\t'<<renderer.font.fontSize<<'\n';
            }
            renderer.draws.clear();scene.draw(0);assert(renderer.fontChanges==1);
            Application::width=size[0]/2;Application::height=size[1]/2;
            scene.draw(0);assert(renderer.fontChanges==2);
            Application::width=size[0];Application::height=size[1];
        }
    }
    ResultScene absent;absent.m_textRenderer.reset();absent.draw(0);
}
'''.replace('RESULT_TYPES', result_types).replace('DRAW_RESULT',
    block(scene, 'const char* resultHeading(') + '\n' + block(scene, 'void ResultScene::draw('))
with tempfile.TemporaryDirectory(prefix='result-layout-') as temporary:
    directory = Path(temporary)
    source = directory / 'check.cpp'
    source.write_text(harness)
    executable = directory / 'check'
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', str(source), '-o', str(executable)], check=True)
    result = subprocess.run([str(executable)], text=True, capture_output=True, check=True)
    if os.environ.get('RESULT_LAYOUT_CAPTURE'):
        records = []
        for line in result.stdout.splitlines():
            mode, width, height, text, left, top, right, bottom, font = line.split('\t')
            records.append(dict(mode=int(mode), width=float(width), height=float(height), text=text,
                                rect=list(map(float, (left, top, right, bottom))), fontSize=float(font)))
        Path(os.environ['RESULT_LAYOUT_CAPTURE']).write_text(json.dumps(records, ensure_ascii=False, indent=2))
print('Result layout passed: shared columns/fonts, titles, values, black background, six resolutions, resize and font reuse.')
