"""Exercise real fullscreen and coordinate code using recording Win32 adapters.

Native Windows/DXGI presentation still requires a Windows build.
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
harness = r'''
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>
using LONG=int32_t;using LONG_PTR=intptr_t;using LPARAM=intptr_t;using WPARAM=uintptr_t;
using UINT=unsigned;using DWORD=unsigned;using BOOL=int;using HWND=void*;using LRESULT=intptr_t;
#define CALLBACK
constexpr BOOL FALSE=0;
constexpr DWORD ERROR_SUCCESS=0;
constexpr int GWL_STYLE=-16,GWL_EXSTYLE=-20;
constexpr LONG_PTR WS_CAPTION=0x00c00000,WS_SYSMENU=0x00080000,WS_VISIBLE=0x10000000;
constexpr LONG_PTR WS_OVERLAPPEDWINDOW=0x00cf0000,WS_POPUP=0x80000000;
constexpr LONG_PTR WS_EX_DLGMODALFRAME=1,WS_EX_WINDOWEDGE=0x100,WS_EX_CLIENTEDGE=0x200,WS_EX_STATICEDGE=0x20000;
constexpr UINT SWP_NOSIZE=1,SWP_NOMOVE=2,SWP_NOZORDER=4,SWP_NOACTIVATE=16,SWP_FRAMECHANGED=32,SWP_SHOWWINDOW=64;
constexpr UINT MONITOR_DEFAULTTONEAREST=2,WM_KEYDOWN=0x100,WM_KEYUP=0x101,WM_DESTROY=2;
constexpr HWND HWND_TOP=nullptr;
struct POINT {LONG x{},y{};};
struct RECT {LONG left{},top{},right{},bottom{};};
struct WINDOWPLACEMENT {UINT length{},flags{},showCmd{};POINT ptMinPosition{},ptMaxPosition{};RECT rcNormalPosition{};};
struct MONITORINFO {DWORD cbSize{};RECT rcMonitor{},rcWork{};DWORD dwFlags{};};
RECT windowRect{100,80,1396,839},monitorRect{0,0,1920,1080};
LONG_PTR style=WS_CAPTION|WS_SYSMENU|WS_VISIBLE,extendedStyle=0;
DWORD lastError{};
bool failMonitor{},failGetPlacement{},failSetPlacement{},failPosition{},minimized{};
int failAttribute{},positions{},quits{};
bool same(RECT a,RECT b){return a.left==b.left && a.top==b.top && a.right==b.right && a.bottom==b.bottom;}
void SetLastError(DWORD value){lastError=value;}
DWORD GetLastError(){return lastError;}
LONG_PTR GetWindowLongPtr(HWND,int index){return index==GWL_STYLE?style:extendedStyle;}
LONG_PTR SetWindowLongPtr(HWND,int index,LONG_PTR value) {
    if(failAttribute==index){failAttribute=0;lastError=5;return 0;}
    auto& target=index==GWL_STYLE?style:extendedStyle;const auto before=target;target=value;return before;
}
BOOL GetWindowPlacement(HWND,WINDOWPLACEMENT* value) {
    assert(value->length==sizeof(*value));if(failGetPlacement)return FALSE;
    value->showCmd=1;value->rcNormalPosition=windowRect;return 1;
}
BOOL SetWindowPlacement(HWND,const WINDOWPLACEMENT* value) {
    if(failSetPlacement){failSetPlacement=false;return FALSE;}
    assert(value->length==sizeof(*value));windowRect=value->rcNormalPosition;return 1;
}
BOOL GetWindowRect(HWND,RECT* value){*value=windowRect;return 1;}
int MonitorFromWindow(HWND,UINT flags){assert(flags==MONITOR_DEFAULTTONEAREST);return 1;}
BOOL GetMonitorInfo(int,MONITORINFO* value) {
    assert(value->cbSize==sizeof(*value));if(failMonitor)return FALSE;
    value->rcMonitor=monitorRect;return 1;
}
BOOL SetWindowPos(HWND,HWND after,int x,int y,int width,int height,UINT flags) {
    assert(after==nullptr);++positions;
    if(failPosition){failPosition=false;return FALSE;}
    const LONG w=windowRect.right-windowRect.left,h=windowRect.bottom-windowRect.top;
    if(!(flags&SWP_NOMOVE)){windowRect.left=x;windowRect.top=y;windowRect.right=x+w;windowRect.bottom=y+h;}
    if(!(flags&SWP_NOSIZE)){windowRect.right=windowRect.left+width;windowRect.bottom=windowRect.top+height;}
    assert(flags&SWP_FRAMECHANGED);return 1;
}
BOOL GetClientRect(HWND window,RECT* value) {
    if(!window)return FALSE;
    *value={};if(minimized)return 1;
    value->right=windowRect.right-windowRect.left-((style&WS_CAPTION)?16:0);
    value->bottom=windowRect.bottom-windowRect.top-((style&WS_CAPTION)?39:0);return 1;
}
namespace ImGui {
    struct IO {bool WantCaptureKeyboard{};};
    IO io;bool context=true,handled=false;
    void* GetCurrentContext(){return context?&io:nullptr;}
    IO& GetIO(){assert(context);return io;}
}
LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM){return ImGui::handled;}
void PostQuitMessage(int){++quits;}
LRESULT DefWindowProc(HWND,UINT,WPARAM,LPARAM){return 77;}
struct Application {
    static inline HWND m_hWnd=reinterpret_cast<HWND>(1);
    static inline uint32_t m_Width=1280,m_Height=720;
    static inline bool m_isFullscreen=false;
    static inline LONG_PTR m_windowedStyle{},m_windowedExtendedStyle{};
    static inline WINDOWPLACEMENT m_windowedPlacement{sizeof(WINDOWPLACEMENT)};
    static bool ToggleFullscreen();
    static POINT ClientToRenderPoint(POINT point);
    static LRESULT WndProc(HWND,UINT,WPARAM,LPARAM);
    static uint32_t GetWidth(){return m_Width;}
    static uint32_t GetHeight(){return m_Height;}
};
TOGGLE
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
    Application::m_hWnd=nullptr;assert(!Application::ToggleFullscreen());
    const auto missing=Application::ClientToRenderPoint({12,34});assert(missing.x==12 && missing.y==34);
    Application::m_hWnd=handle;
    for(const RECT monitor:std::vector<RECT>{{0,0,1920,1080},{0,0,3840,2160},{-2560,0,0,1440},{0,-1200,1920,0}}) {
        monitorRect=monitor;
        const RECT original{monitor.left+100,monitor.top+80,monitor.left+1396,monitor.top+839};
        const LONG_PTR originalStyle=WS_CAPTION|WS_SYSMENU|WS_VISIBLE,originalEx=WS_EX_WINDOWEDGE|WS_EX_CLIENTEDGE;
        windowRect=original;style=originalStyle;extendedStyle=originalEx;
        for(int repeat=0;repeat<5;++repeat) {
            assert(Application::WndProc(handle,WM_KEYDOWN,'F',0)==0);
            assert(Application::m_isFullscreen && same(windowRect,monitor));
            assert((style&WS_CAPTION)==0 && (style&WS_POPUP)!=0 && extendedStyle==0);
            const int calls=positions;
            Application::WndProc(handle,WM_KEYDOWN,'F',static_cast<LPARAM>(1)<<30);
            Application::WndProc(handle,WM_KEYUP,'F',0);assert(positions==calls && Application::m_isFullscreen);
            const int width=monitor.right-monitor.left,height=monitor.bottom-monitor.top;
            const auto center=Application::ClientToRenderPoint({width/2,height/2});assert(center.x==640 && center.y==360);
            const auto last=Application::ClientToRenderPoint({width-1,height-1});assert(last.x==1279 && last.y==719);
            const auto outside=Application::ClientToRenderPoint({-1,-1});assert(outside.x<0 && outside.y<0);
            assert(Application::GetWidth()==1280 && Application::GetHeight()==720);
            Application::WndProc(handle,WM_KEYDOWN,'F',0);
            assert(!Application::m_isFullscreen && same(windowRect,original));
            assert(style==originalStyle && extendedStyle==originalEx);
            const auto point=Application::ClientToRenderPoint({321,234});assert(point.x==321 && point.y==234);
        }
    }
    const RECT original=windowRect;const auto oldStyle=style,oldEx=extendedStyle;
    failMonitor=true;assert(!Application::ToggleFullscreen());failMonitor=false;
    failGetPlacement=true;assert(!Application::ToggleFullscreen());failGetPlacement=false;
    failAttribute=GWL_EXSTYLE;assert(!Application::ToggleFullscreen());
    assert(!Application::m_isFullscreen && same(windowRect,original) && style==oldStyle && extendedStyle==oldEx);
    failPosition=true;assert(!Application::ToggleFullscreen());
    assert(!Application::m_isFullscreen && same(windowRect,original) && style==oldStyle && extendedStyle==oldEx);
    assert(Application::ToggleFullscreen());const auto fullStyle=style,fullEx=extendedStyle;
    failSetPlacement=true;assert(!Application::ToggleFullscreen());
    assert(Application::m_isFullscreen && same(windowRect,monitorRect) && style==fullStyle && extendedStyle==fullEx);
    failPosition=true;assert(!Application::ToggleFullscreen());assert(Application::m_isFullscreen && same(windowRect,monitorRect));
    assert(Application::ToggleFullscreen());assert(same(windowRect,original));
    ImGui::io.WantCaptureKeyboard=true;Application::WndProc(handle,WM_KEYDOWN,'F',0);assert(!Application::m_isFullscreen);
    ImGui::io.WantCaptureKeyboard=false;ImGui::context=false;
    Application::WndProc(handle,WM_KEYDOWN,'F',0);assert(Application::m_isFullscreen);
    ImGui::context=true;assert(Application::ToggleFullscreen());
    ImGui::handled=true;assert(Application::WndProc(handle,WM_KEYDOWN,'A',0)==1);ImGui::handled=false;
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
int main(){windows();imgui();std::cout<<"Fullscreen: F/repeat/capture, original window restore, multiple monitors, rollback, mouse mapping and ImGui scaling passed.\n";}
'''
for marker, code in {
    'TOGGLE': block(application, 'bool Application::ToggleFullscreen()'),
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
