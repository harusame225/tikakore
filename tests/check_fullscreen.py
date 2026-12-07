"""記録用のWin32代替処理を使い、標準の最大化操作と拡大時の座標処理を確認する。

WindowsとDXGIによる実際の画面表示には、Windowsでのビルドが必要。
"""
from pathlib import Path
import subprocess
import tempfile
from enemy_test_support import block

root = Path(__file__).resolve().parent.parent


def read(path):
    data = (root / path).read_bytes()
    try:
        return data.decode('utf-8-sig')
    except UnicodeDecodeError:
        return data.decode('cp932')


application = read('Application.cpp')
debug = read('system/DebugUI.cpp')
mouse = block(read('system/CDirectInput.h'), 'void GetMouseState()')
assert mouse.index('ScreenToClient') < mouse.index('Application::ClientToRenderPoint(m_MousePoint)')
assert 'RenderAtGameResolution(ImGui::GetDrawData())' in debug
assert 'DXGI_MWA_NO_ALT_ENTER' in block(read('system/renderer.cpp'), 'void Renderer::Init()')
init_window = block(application, 'bool Application::InitWnd()')
assert 'const auto style = WS_OVERLAPPEDWINDOW;' in init_window
assert 'AdjustWindowRect(&rc, style, FALSE)' in init_window
assert 'ToggleFullscreen' not in application + read('Application.h')

harness = r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>
using LONG=int32_t;using LPARAM=intptr_t;using WPARAM=uintptr_t;
using UINT=unsigned;using DWORD=unsigned;using BOOL=int;using HWND=void*;using LRESULT=intptr_t;
#define CALLBACK
constexpr BOOL FALSE=0;
constexpr UINT WM_KEYDOWN=0x100,WM_KEYUP=0x101,WM_DESTROY=2,WM_SYSCOMMAND=0x112;
constexpr WPARAM SC_MAXIMIZE=0xf030,SC_RESTORE=0xf120,SC_MINIMIZE=0xf020;
struct POINT {LONG x{},y{};};
struct RECT {LONG left{},top{},right{},bottom{};};
RECT clientRect{0,0,1280,720};
bool minimized{};
int quits{},defaultCalls{};
UINT lastMessage{};WPARAM lastParameter{};
BOOL GetClientRect(HWND window,RECT* value) {
    if(!window)return FALSE;
    *value=minimized?RECT{}:clientRect;return 1;
}
namespace ImGui {
    struct IO {bool WantCaptureKeyboard{};};
    IO io;bool context=true,handled=false;
    void* GetCurrentContext(){return context?&io:nullptr;}
    IO& GetIO(){assert(context);return io;}
}
LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM){return ImGui::handled;}
void PostQuitMessage(int){++quits;}
LRESULT DefWindowProc(HWND,UINT msg,WPARAM wp,LPARAM){
    ++defaultCalls;lastMessage=msg;lastParameter=wp;return 77;
}
struct Application {
    static inline HWND m_hWnd=reinterpret_cast<HWND>(1);
    static inline uint32_t m_Width=1280,m_Height=720;
    static POINT ClientToRenderPoint(POINT point);
    static LRESULT WndProc(HWND,UINT,WPARAM,LPARAM);
    static uint32_t GetWidth(){return m_Width;}
    static uint32_t GetHeight(){return m_Height;}
};
MOUSE
WNDPROC
struct ImVec2 {float x{},y{};ImVec2()=default;ImVec2(float a,float b):x(a),y(b){}};
struct ImVec4 {float x{},y{},z{},w{};};
struct ImDrawVert {ImVec2 pos;};
struct ImDrawCmd {ImVec4 ClipRect;};
struct ImDrawList {std::vector<ImDrawVert> VtxBuffer;std::vector<ImDrawCmd> CmdBuffer;};
struct ImDrawData {
    int CmdListsCount{};std::vector<ImDrawList*> CmdLists;
    ImVec2 DisplayPos{},DisplaySize{},FramebufferScale{1,1};
    void ScaleClipRects(ImVec2 s) {
        for(auto* list:CmdLists)for(auto& command:list->CmdBuffer) {
            command.ClipRect.x*=s.x;command.ClipRect.z*=s.x;
            command.ClipRect.y*=s.y;command.ClipRect.w*=s.y;
        }
    }
};
bool near(float a,float b){return std::abs(a-b)<.002f;}
int renders{};float expectedScaleX=1,expectedScaleY=1;
void ImGui_ImplDX11_RenderDrawData(ImDrawData* data) {
    ++renders;assert(near(data->DisplaySize.x,1280) && near(data->DisplaySize.y,720));
    assert(near(data->DisplayPos.x,10*expectedScaleX) && near(data->DisplayPos.y,20*expectedScaleY));
    assert(data->FramebufferScale.x==1 && data->FramebufferScale.y==1);
    assert(near(data->CmdLists[0]->VtxBuffer[1].pos.x,1000*expectedScaleX));
    assert(near(data->CmdLists[0]->VtxBuffer[1].pos.y,500*expectedScaleY));
    assert(near(data->CmdLists[1]->CmdBuffer[0].ClipRect.z,1200*expectedScaleX));
    assert(near(data->CmdLists[1]->CmdBuffer[0].ClipRect.w,700*expectedScaleY));
}
IMGUI_RENDER
void windows() {
    const HWND handle=Application::m_hWnd;
    Application::m_hWnd=nullptr;
    const auto missing=Application::ClientToRenderPoint({12,34});assert(missing.x==12 && missing.y==34);
    Application::m_hWnd=handle;
    // 最大化・復元・最小化をWindowsの標準処理へ渡す。
    for(WPARAM command:{SC_MAXIMIZE,SC_RESTORE,SC_MINIMIZE}) {
        const int before=defaultCalls;
        assert(Application::WndProc(handle,WM_SYSCOMMAND,command,0)==77);
        assert(defaultCalls==before+1 && lastMessage==WM_SYSCOMMAND && lastParameter==command);
    }
    // Fキーでは表示を切り替えず、通常のキー入力として処理する。
    for(bool context:{false,true}) for(bool capture:{false,true}) {
        ImGui::context=context;ImGui::io.WantCaptureKeyboard=capture;
        for(UINT message:{WM_KEYDOWN,WM_KEYUP}) for(LPARAM repeat:{LPARAM{0},LPARAM{1}<<30}) {
            const int before=defaultCalls;
            assert(Application::WndProc(handle,message,'F',repeat)==77);
            assert(defaultCalls==before+1 && lastMessage==message && lastParameter=='F');
        }
    }
    ImGui::context=true;
    // Windowsが変更したクライアント領域に対し、描画解像度と選択位置を保つ。
    for(const RECT size:std::vector<RECT>{{0,0,1280,720},{0,0,1920,1080},{0,0,3840,2160},
                                        {0,0,2560,1080},{0,0,800,600},{0,0,1280,720}}) {
        clientRect=size;
        const int width=size.right,height=size.bottom;
        const auto center=Application::ClientToRenderPoint({width/2,height/2});assert(center.x==640 && center.y==360);
        const auto last=Application::ClientToRenderPoint({width-1,height-1});
        assert(last.x==(width==800?1278:1279) && last.y==(height==600?718:719));
        const auto outside=Application::ClientToRenderPoint({-1,-1});assert(outside.x<0 && outside.y<0);
        assert(Application::GetWidth()==1280 && Application::GetHeight()==720);
    }
    const auto point=Application::ClientToRenderPoint({321,234});assert(point.x==321 && point.y==234);
    ImGui::handled=true;
    const int before=defaultCalls;
    assert(Application::WndProc(handle,WM_KEYDOWN,'F',0)==1);assert(defaultCalls==before);
    assert(Application::WndProc(handle,WM_KEYDOWN,'A',0)==1);ImGui::handled=false;
    assert(Application::WndProc(handle,WM_KEYDOWN,'A',0)==77);
    minimized=true;const auto zero=Application::ClientToRenderPoint({7,8});assert(zero.x==7 && zero.y==8);minimized=false;
    Application::WndProc(handle,WM_DESTROY,0,0);assert(quits==1);
}
void imgui() {
    for(const ImVec2 size:std::vector<ImVec2>{{1280,720},{1920,1080},{3840,2160},{2560,1080}}) {
        ImDrawList a{{{{0,0}},{{1000,500}}},{{{0,0,1200,700}}}},b=a;
        ImDrawData data;data.CmdLists={&a,&b};data.CmdListsCount=2;
        data.DisplayPos={10,20};data.DisplaySize=size;data.FramebufferScale={2,2};
        expectedScaleX=1280/size.x;expectedScaleY=720/size.y;
        const int before=renders;RenderAtGameResolution(&data);assert(renders==before+1);
        assert(data.DisplayPos.x==10 && data.DisplayPos.y==20 && data.DisplaySize.x==size.x && data.DisplaySize.y==size.y);
        assert(data.FramebufferScale.x==2 && data.FramebufferScale.y==2);
        for(auto* list:data.CmdLists) {
            assert(near(list->VtxBuffer[1].pos.x,1000) && near(list->VtxBuffer[1].pos.y,500));
            assert(near(list->CmdBuffer[0].ClipRect.z,1200) && near(list->CmdBuffer[0].ClipRect.w,700));
        }
    }
    const int before=renders;RenderAtGameResolution(nullptr);ImDrawData zero;RenderAtGameResolution(&zero);assert(renders==before);
}
int main(){windows();imgui();std::cout<<"Window controls: native maximize/restore/minimize, F has no toggle, mouse mapping and ImGui scaling passed.\n";}
'''
for marker, code in {
    'MOUSE': block(application, 'POINT Application::ClientToRenderPoint('),
    'WNDPROC': block(application, 'LRESULT CALLBACK Application::WndProc('),
    'IMGUI_RENDER': block(debug, 'void RenderAtGameResolution('),
}.items():
    harness = harness.replace('\n' + marker + '\n', '\n' + code + '\n')
with tempfile.TemporaryDirectory(prefix='fullscreen-') as temporary:
    directory = Path(temporary)
    source = directory / 'check.cpp'
    source.write_text(harness)
    executable = directory / 'check'
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
                    '-Wno-missing-field-initializers', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                    str(source), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
