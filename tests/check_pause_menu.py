"""Record the real pause/result draw calls and verify the pause update boundary."""
from pathlib import Path
import json
import os
import subprocess
import tempfile
from enemy_test_support import block

root = Path(__file__).resolve().parent.parent
scene = (root / 'scene/WallScene.cpp').read_text(encoding='utf-8-sig')
update = block(scene, 'void WallScene::update(')
pause = update.index('if (updatePauseMenu()) return;')
assert update.index('if (m_isResult)') < update.index('if (m_isTitle)') < pause
for marker in ('if (!ImGui::GetIO().WantCaptureKeyboard)', 'if (m_floorIntro.isActive())',
               'if (m_exitConfirmationOpen)', 'm_gameTimer.updateMicroseconds(',
               'm_deliveryRewardNotice.updateMicroseconds(', 'm_player->update(',
               'advanceFollowerEscapeTimers(', 'chaseEnemy->advanceCycle(',
               'updateAttachedFollowerAttacks(', 'm_collisionParticles.Update('):
    assert pause < update.index(marker), marker
draw = block(scene, 'void WallScene::draw(')
assert 'if (m_exitConfirmationOpen && !m_isPaused)' not in draw
confirmation_at = draw.index('else if (m_exitConfirmationOpen) drawStageExitConfirmation();')
for marker in ('m_field->draw(', 'drawTimer();', 'drawCollectionProgress();', 'drawFollowerCount();', 'drawPlayerHealth();', 'drawDeliveryRewards();'):
    assert draw.index(marker) < confirmation_at, marker
assert draw.index('if (m_isPaused) drawPauseMenu();') < confirmation_at
assert draw.index('m_field->draw(') < draw.index('if (m_isPaused) drawPauseMenu();')
assert 'else drawFloorIntro();' in draw

harness = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
struct D2D1_RECT_F {float left,top,right,bottom;};
namespace D2D1 {
    D2D1_RECT_F RectF(float l,float t,float r,float b){return {l,t,r,b};}
    struct ColorF {enum Enum {White};Enum value;ColorF(Enum v):value(v){}};
}
namespace FontList {enum class FontName {Google};}
constexpr int DWRITE_FONT_WEIGHT_BOLD=700,DWRITE_TEXT_ALIGNMENT_CENTER=2;
constexpr int DWRITE_PARAGRAPH_ALIGNMENT_CENTER=1,D2D1_DRAW_TEXT_OPTIONS_NONE=0;
struct FontData {
    FontList::FontName font{};
    int fontWeight{},textAlignment{},paragraphAlignment{};
    float fontSize{};
    D2D1::ColorF Color{D2D1::ColorF::White};
};
struct DirectWrite {
    struct Draw {std::string text;D2D1_RECT_F rect;};
    FontData font;
    int fontChanges{};
    std::vector<Draw> draws;
    std::vector<std::string> operations;
    D2D1_RECT_F background{};
    float backgroundOpacity{};
    void SetFont(FontData f){font=f;++fontChanges;}
    void DrawString(const std::string& s,D2D1_RECT_F r,int options,bool shadow){
        assert(options==D2D1_DRAW_TEXT_OPTIONS_NONE && shadow);draws.push_back({s,r});operations.push_back("text");
    }
    void DrawFadedOverlay(const std::string& s,D2D1_RECT_F r,float text,float opacity){
        assert(s.empty() && text==0);background=r;backgroundOpacity=opacity;operations.push_back("overlay");
    }
};
struct Application {
    static inline int width=1280,height=720;
    static int GetWidth(){return width;}
    static int GetHeight(){return height;}
};
struct Player {bool isDead()const{return false;}};
struct Timer {bool hasExpired()const{return false;}std::string getDisplayText()const{return "05:00";}};
struct WallScene {
    int m_pauseMenuSelection{};
    bool m_isClear{};
    std::unique_ptr<Player> m_player=std::make_unique<Player>();
    Timer m_gameTimer;
    size_t m_resultCollectedItemCount{},m_totalCollectibleItemCount=12,m_totalFollowersAdded{};
    size_t getLivingFollowerCount()const{return 20;}
    float m_resultDisplayFontSize{};
    std::unique_ptr<DirectWrite> m_resultDisplayTextRenderer=std::make_unique<DirectWrite>();
    bool m_exitConfirmationOpen=true,m_isPaused{},m_exitConfirmationProceed=true;
    int m_stageNumber=1;
    std::unique_ptr<DirectWrite> m_resultTextRenderer=std::make_unique<DirectWrite>();
    void drawStageExitConfirmation();
    void drawPauseMenu();
    void drawResult();
};
FUNCTIONS
bool near(float a,float b){return std::abs(a-b)<.001f;}
int main(){
    const std::array<std::string,3> labels{"続ける","やり直す","タイトルに戻る"};
    for(const auto size:std::vector<std::array<int,2>>{{1280,720},{1920,1080},{1600,900},{960,720},{640,360},{2560,1080}}){
        Application::width=size[0];Application::height=size[1];
        WallScene scene;
        auto& renderer=*scene.m_resultDisplayTextRenderer;
        scene.drawResult();
        const auto resultFont=renderer.font;
        for(int selected=0;selected<3;++selected){
            renderer.draws.clear();scene.m_pauseMenuSelection=selected;scene.drawPauseMenu();
            const float width=static_cast<float>(size[0]),height=static_cast<float>(size[1]);
            assert(renderer.fontChanges==1 && renderer.draws.size()==3);
            assert(renderer.font.font==resultFont.font && renderer.font.fontWeight==resultFont.fontWeight);
            assert(renderer.font.fontSize==resultFont.fontSize && renderer.font.Color.value==D2D1::ColorF::White);
            assert(renderer.font.textAlignment==DWRITE_TEXT_ALIGNMENT_CENTER);
            assert(renderer.font.paragraphAlignment==DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            assert(near(renderer.backgroundOpacity,.65f));
            const auto bg=renderer.background;
            assert(bg.left==0 && bg.top==0 && bg.right==width && bg.bottom==height);
            float previousCenter=0,spacing=0;
            for(int option=0;option<3;++option){
                const auto& d=renderer.draws[option];const auto r=d.rect;
                assert(d.text==(option==selected?"> "+labels[option]+" <":labels[option]));
                assert(near((r.left+r.right)*.5f,width*.5f));
                const float center=(r.top+r.bottom)*.5f;
                assert(r.left>=0 && r.right<=width && r.top>=0 && r.bottom<=height);
                assert(r.bottom-r.top>=renderer.font.fontSize*1.2f);
                assert(r.right-r.left>=9*renderer.font.fontSize); // Longest label plus selection marks.
                if(option==1)spacing=center-previousCenter;
                if(option==2)assert(near(center-previousCenter,spacing));
                if(option)assert(renderer.draws[option-1].rect.bottom<r.top);
                previousCenter=center;
                // Actual click helper, including button edges and gaps, at every canvas size.
                for(int hit=0;hit<3;++hit){
                    const auto target=getPauseMenuButtonRect(width,height,hit);
                    assert(containsExitConfirmationButton(target,width*.5f,center)==(hit==option));
                }
                assert(containsExitConfirmationButton(r,r.left,r.top));
                assert(!containsExitConfirmationButton(r,r.left-1,center));
                if(size[0]==1920 && selected==0)std::cout<<d.text<<'\t'<<r.left<<'\t'<<r.top<<'\t'
                    <<r.right<<'\t'<<r.bottom<<'\t'<<renderer.font.fontSize<<'\n';
            }
        }
        renderer.draws.clear();scene.drawResult();assert(renderer.fontChanges==1);
        // The actual exit-confirmation drawing reflects keyboard selection, not a stationary cursor.
        for(bool proceed:{true,false}){
            auto& confirmation=*scene.m_resultTextRenderer;confirmation.draws.clear();
            confirmation.operations.clear();
            scene.m_exitConfirmationProceed=proceed;scene.drawStageExitConfirmation();
            const auto& lines=confirmation.draws;
            assert(confirmation.operations==std::vector<std::string>({"overlay","text","text","text"}));
            assert(near(confirmation.backgroundOpacity,.65f));
            const auto bg=confirmation.background;
            assert(bg.left==0 && bg.top==0 && bg.right==size[0] && bg.bottom==size[1]);
            renderer.draws.clear();scene.drawPauseMenu();
            assert(confirmation.backgroundOpacity==renderer.backgroundOpacity);
            assert(lines.size()==3 && lines[0].text=="地下2階へ進みますか？");
            assert(lines[1].text==(proceed?">【進む】<":"【進む】"));
            assert(lines[2].text==(proceed?"【戻る】":">【戻る】<"));
            for(size_t row=0;row<lines.size();++row){
                const auto r=lines[row].rect;
                assert(near((r.left+r.right)*.5f,static_cast<float>(size[0])*.5f));
                assert(r.top>=0 && r.bottom<=size[1]);
                if(row)assert(lines[row-1].rect.bottom<=r.top);
            }
        }
    }
    WallScene absent;absent.m_resultDisplayTextRenderer.reset();absent.drawPauseMenu();
    absent.m_resultTextRenderer.reset();absent.drawStageExitConfirmation();
}
'''
harness = harness.replace('FUNCTIONS', '\n'.join(block(scene, marker) for marker in (
    'D2D1_RECT_F getPauseMenuButtonRect', 'D2D1_RECT_F getExitConfirmationButtonRect', 'bool containsExitConfirmationButton',
    'void WallScene::drawPauseMenu()', 'void WallScene::drawResult()', 'void WallScene::drawStageExitConfirmation()')))
with tempfile.TemporaryDirectory(prefix='pause-menu-') as temporary:
    directory = Path(temporary)
    source = directory / 'check.cpp'
    source.write_text(harness)
    executable = directory / 'check'
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', str(source), '-o', str(executable)], check=True)
    result = subprocess.run([str(executable)], text=True, capture_output=True, check=True)
    if os.environ.get('PAUSE_LAYOUT_CAPTURE'):
        records = []
        for line in result.stdout.splitlines():
            text, *values = line.split('\t')
            records.append(dict(text=text, rect=list(map(float, values[:4])), fontSize=float(values[4])))
        Path(os.environ['PAUSE_LAYOUT_CAPTURE']).write_text(json.dumps(records, ensure_ascii=False, indent=2))
print('Pause menu passed: update freeze boundary, centered result font, dimming, selection marks, shared hit boxes, confirmation overlay order/opacity and six resolutions.')
