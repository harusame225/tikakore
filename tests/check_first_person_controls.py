"""本体のマウス制御とプレイヤー更新をコンパイルし、捕捉・解放・横移動を検証する。"""
from pathlib import Path
import subprocess
import tempfile

from enemy_test_support import block

root = Path(__file__).resolve().parent.parent
scene = (root / "scene/WallScene.cpp").read_text(encoding="utf-8-sig")
player_source = (root / "gameobject/player.cpp").read_text(encoding="utf-8-sig")
scene_manager = (root / "system/scenemanager.cpp").read_text(encoding="utf-8-sig")
assert "m_currentScene->onExit();" in block(scene_manager, "void SceneManager::applySceneChange()")
assert "SetMouseLookEnabled(false)" in block(scene, "void WallScene::onExit()")
assert "if (!m_isFirstPersonCamera) m_playerModel.draw(" in block(scene, "void WallScene::draw(")
aim = block(scene, "bool calculateMouseAimPosition(")
assert "camera.IsFirstPerson() ? width * 0.5f" in aim
assert "camera.IsFirstPerson() ? height * 0.5f" in aim
toggle = block(scene[scene.index("// Cキーを押した瞬間"):], "if (")
toggle_body = toggle[toggle.index("{") + 1:-1]

win32 = r'''
#pragma once
#include <cassert>
#include <cstdint>
using DWORD=unsigned long;using HWND=void*;using BOOL=int;
constexpr BOOL TRUE=1,FALSE=0;
struct POINT {long x{},y{};};
struct RECT {long left{},top{},right{},bottom{};};
inline HWND window=reinterpret_cast<HWND>(1), foreground=window;
inline bool minimized{}, clipped{};
inline RECT client{0,0,800,600},clip{};
inline POINT cursor{250,200};
inline int visibility=2,warps{},hideCalls{},showCalls{};
inline DWORD GetTickCount(){return 100;}
inline HWND GetForegroundWindow(){return foreground;}
inline BOOL IsIconic(HWND){return minimized;}
inline BOOL GetClientRect(HWND,RECT* value){*value=client;return TRUE;}
inline BOOL ClientToScreen(HWND,POINT* p){p->x+=100;p->y+=70;return TRUE;}
inline BOOL GetCursorPos(POINT* p){*p=cursor;return TRUE;}
inline BOOL SetCursorPos(int x,int y){cursor={x,y};++warps;return TRUE;}
inline BOOL ClipCursor(const RECT* p){clipped=p!=nullptr;if(p)clip=*p;return TRUE;}
inline int ShowCursor(BOOL show){if(show){++showCalls;return ++visibility;}++hideCalls;return --visibility;}
'''
direct_input = r'''
#pragma once
#include "windows.h"
#include <array>
struct Application { static HWND GetWindow(){return window;} };
struct CDirectInput {
    std::array<bool,256> keys{};
    int dx{},dy{};
    static CDirectInput& GetInstance(){static CDirectInput input;return input;}
    void GetKeyBuffer(){}
    void GetMouseState(){}
    bool CheckKeyBuffer(int key){return keys[key];}
    bool GetMouseLButtonCheck(){return false;}
    bool GetMouseRButtonCheck(){return false;}
    bool GetMouseCButtonCheck(){return false;}
    int GetMouseDeltaX(){return dx;}
    int GetMouseDeltaY(){return dy;}
    int GetMousePosX(){return 0;}
    int GetMousePosY(){return 0;}
};
'''
engine = r'''
#include <algorithm>
#include <cmath>
#include <iostream>
#include "Inputmanager.h"
constexpr float PI=3.14159265359f;
constexpr int DIK_W=17,DIK_A=30,DIK_S=31,DIK_D=32,DIK_SPACE=57,DIK_RIGHT=205,DIK_LEFT=203;
namespace std {using ::sinf;using ::cosf;}
namespace ImGui {struct IO{bool WantCaptureKeyboard{};};IO& GetIO(){static IO io;return io;}}
struct Vector3 {
    float x{},y{},z{};
    Vector3 operator+(Vector3 b)const{return {x+b.x,y+b.y,z+b.z};}
    Vector3 operator-()const{return {-x,-y,-z};}
    Vector3 operator*(float k)const{return {x*k,y*k,z*k};}
    Vector3& operator+=(Vector3 b){x+=b.x;y+=b.y;z+=b.z;return *this;}
};
struct SRT {Vector3 pos{},rot{};};
struct Matrix {float _13{},_33{1};};
struct Camera {
    bool firstPerson{}, rear{};
    bool IsRearFollow()const{return rear;}
    float yaw{};
    bool IsFirstPerson()const{return firstPerson;}
    float GetFirstPersonYaw()const{return yaw;}
    Matrix GetViewMatrix()const{return {std::sin(yaw),std::cos(yaw)};}
    void SetFirstPersonView(bool enabled,float value){firstPerson=enabled;if(enabled)yaw=value;}
};
struct IScene {virtual ~IScene()=default;};
class player;
struct WallScene : IScene {
    Camera camera;
    player* m_player{};
    Camera& m_camera=camera;
    bool m_isTopDownCamera=true,m_isFirstPersonCamera{};
    Camera* getcamera(){return &camera;}
    void cycle();
};
struct player {
    static constexpr float VALUE_MOVE_MODEL=.5f,VALUE_ROTATE_MODEL=PI*.002f,RATE_ROTATE_MODEL=.4f,RATE_MOVE_MODEL=.2f;
    IScene* m_ownerscene{};
    SRT m_srt;
    Vector3 m_move{},m_destrot{};
    float m_previousInputX{},m_previousInputZ{},m_heldMoveYaw{};
    float m_spaceHoldTime{},m_boostTime{};
    bool m_isBoosting{};
    SRT getSRT()const{return m_srt;}
    void update(uint64_t);
};
'''
checks = r'''
bool near(float a,float b){return std::abs(a-b)<.0001f;}
int main(){
    auto& input=CInputManager::GetInstance();auto& device=CDirectInput::GetInstance();
    const auto original=cursor;
    input.SetMouseLookEnabled(true);
    assert(input.IsMouseLookEnabled() && clipped && visibility<0);
    assert(clip.left==100 && clip.top==70 && clip.right==900 && clip.bottom==670);
    const int hidden=hideCalls,initialWarps=warps;
    input.SetMouseLookEnabled(true);
    assert(hideCalls==hidden && warps==initialWarps);
    device.dx=300;device.dy=-200;input.Update();
    assert(input.GetMouseDeltaX()==0 && input.GetMouseDeltaY()==0);
    device.dx=7;device.dy=-4;input.Update();
    assert(input.GetMouseDeltaX()==7 && input.GetMouseDeltaY()==-4);
    client={0,0,1920,1080};input.Update();assert(clip.right==2020 && clip.bottom==1150);
    input.SetMouseLookEnabled(false);
    assert(!input.IsMouseLookEnabled() && !clipped && visibility==2);
    assert(cursor.x==original.x && cursor.y==original.y && showCalls==hideCalls);
    input.SetMouseLookEnabled(true);foreground=nullptr;const int beforeFocusWarps=warps;input.Update();
    assert(!input.IsMouseLookEnabled() && !clipped && visibility==2 && warps==beforeFocusWarps);
    input.SetMouseLookEnabled(true);assert(!input.IsMouseLookEnabled());
    foreground=window;input.SetMouseLookEnabled(true);input.Update();
    assert(input.GetMouseDeltaX()==0);
    minimized=true;input.Update();assert(!input.IsMouseLookEnabled() && !clipped);
    minimized=false;
    WallScene scene;player model;scene.m_player=&model;model.m_ownerscene=&scene;
    scene.cycle();assert(!scene.m_isTopDownCamera && !scene.m_isFirstPersonCamera);
    scene.cycle();assert(scene.m_isFirstPersonCamera && scene.camera.IsFirstPerson());
    scene.cycle();assert(scene.m_isTopDownCamera && !scene.m_isFirstPersonCamera && !scene.camera.IsFirstPerson());
    // 通路で引き返す途中にカメラが半回転しても、押し続けたキーの移動方向を保つ。
    scene.camera.rear=true;
    device.keys[DIK_S]=true;input.Update();model.update(16667);
    assert(model.m_move.z<0);
    scene.camera.yaw=PI;model.m_move={};model.update(16667);
    assert(model.m_move.z<0);
    device.keys.fill(false);input.Update();model.update(16667);
    device.keys[DIK_S]=true;input.Update();model.m_move={};model.update(16667);
    assert(model.m_move.z>0);
    scene.camera.rear=false;
    scene.camera.firstPerson=true;
    // マウスで向いた方向へ前進し、後退・横移動では視線を変えない。
    for(float yaw:{0.0f,PI*.5f,-PI*.5f}) for(int key:{DIK_W,DIK_S,DIK_A,DIK_D}){
        device.keys.fill(false);device.keys[key]=true;input.Update();
        model.m_srt={};model.m_move={};scene.camera.yaw=yaw;model.update(16667);
        assert(near(model.m_srt.rot.y,yaw));
        const Vector3 forward{-std::sin(yaw),0,-std::cos(yaw)};
        const Vector3 right{-std::cos(yaw),0,std::sin(yaw)};
        const float forwardMove=model.m_move.x*forward.x+model.m_move.z*forward.z;
        const float sideMove=model.m_move.x*right.x+model.m_move.z*right.z;
        if(key==DIK_W)assert(forwardMove>0 && near(sideMove,0));
        if(key==DIK_S)assert(forwardMove<0 && near(sideMove,0));
        if(key==DIK_A)assert(sideMove<0 && near(forwardMove,0));
        if(key==DIK_D)assert(sideMove>0 && near(forwardMove,0));
    }
    device.keys.fill(false);device.keys[DIK_W]=true;input.Update();
    ImGui::GetIO().WantCaptureKeyboard=true;model.m_move={};model.m_srt={};model.update(16667);
    assert(near(model.m_srt.pos.x,0) && near(model.m_srt.pos.z,0));
    input.SetMouseLookEnabled(false);
    std::cout<<"Mouse capture/release, focus/fullscreen, camera cycling and first person movement passed\n";
}
'''

with tempfile.TemporaryDirectory(prefix="first-person-controls-") as temporary:
    directory = Path(temporary)
    (directory / "windows.h").write_text(win32)
    (directory / "CDirectInput.h").write_text(direct_input)
    (directory / "Inputmanager.h").write_bytes((root / "system/Inputmanager.h").read_bytes())
    (directory / "check.cpp").write_text(engine + block(player_source, "void player::update(") +
        "\nvoid WallScene::cycle(){" + toggle_body + "}\n" + checks)
    executable = directory / "check"
    subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-I", temporary,
                    str(directory / "check.cpp"), "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
