"""DirectXの実行環境なしで、実際の設定ブロックとカメラのコードをコンパイルする。

最小限の計算と描画のスタブで、カメラの位置と投影の引数を確認する。
Visual Studioでのビルドや、描画したゲーム画面の確認を代替するものではない。
"""
from pathlib import Path
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent


def read(path):
    data = (root / path).read_bytes()
    try:
        return data.decode("utf-8-sig")
    except UnicodeDecodeError:
        return data.decode("cp932")


def block(source, marker):
    start = source.index(marker)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def without_includes(source):
    return re.sub(r"^\s*#(?:include|pragma)[^\n]*", "", source, flags=re.M)


scene = read("scene/WallScene.cpp")
scene_header = read("scene/WallScene.h")
player = read("gameobject/player.cpp")
enemy = read("gameobject/enemy.cpp")
camera = read("system/camera.cpp")
player_header = read("gameobject/player.h")
enemy_header = read("gameobject/enemy.h")

# 呼び戻しと実際の投擲を含め、すべての利用箇所で共通の設定元を使う。
assert "followerSettings.throw" not in scene
assert scene.count("throwSettings.throwHorizontalSpeed") == 3
assert "throwSettings.throwGravity * frameScale" in scene
assert "throwSettings.guideMarkerRadius" in scene
assert "BOSS_ENEMY_SETTINGS" not in scene and "ENEMYMAX" not in scene_header
assert "m_isTopDownCamera = cameraSettings.startTopDown;" in scene
assert "m_isTopDownCamera = !m_isTopDownCamera;" in scene
assert "FirstPerson" not in scene
assert "m_camera.AdjustHeightWithWheel(cameraWheelSteps, m_isTopDownCamera);" in scene
wheel_update = scene[scene.index("const float cameraWheelSteps"):scene.index("updateRewardLaunches(deltatime);")]
assert "WantCaptureMouse" in wheel_update and "m_pendingCameraWheelSteps = 0.0f;" in wheel_update
assert "m_topDownCameraAngleDegrees =" not in wheel_update
assert scene.count("m_camera.FollowPlayer(") == 1  # 共通の壁の参照処理を使う。
assert "updateGameplayCamera(deltatime);" in block(scene, "void WallScene::update(")
assert "updateGameplayCamera(0, true);" in block(scene, "void WallScene::initializeStage(")
assert scene.count("hasDamagedBossThisThrow.assign(") == 2  # 生成時と新しい投擲の開始時に初期化する。

stubs = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <span>
#include <tuple>
#include <vector>
#include "system/EnemyNavigation.h"
constexpr float PI = 3.14159265359f;
struct Vector3 {
    float x{}, y{}, z{};
    Vector3() = default;
    Vector3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vector3 operator+(Vector3 b) const { return {x+b.x, y+b.y, z+b.z}; }
    Vector3 operator-(Vector3 b) const { return {x-b.x, y-b.y, z-b.z}; }
    Vector3 operator*(float k) const { return {x*k, y*k, z*k}; }
};
struct Color { float r,g,b,a; Color(float w,float x,float y,float z):r(w),g(x),b(y),a(z){} };
struct Matrix4x4 { float first{}, second{}, third{}, fourth{}; float _31{}, _32{}; };
namespace DirectX {
    float XMConvertToRadians(float value) { return value * PI / 180.0f; }
    Matrix4x4 XMMatrixLookAtLH(Vector3 eye, Vector3 focus, Vector3) {
        assert(std::isfinite(eye.x) && std::isfinite(eye.y) && std::isfinite(eye.z));
        assert(std::hypot(eye.x-focus.x,eye.z-focus.z)>0.0001f);
        return {eye.x, eye.y, eye.z, 1};
    }
    Matrix4x4 XMMatrixPerspectiveFovLH(float fov,float aspect,float nearPlane,float farPlane) {
        assert(std::isfinite(fov) && aspect > 0 && nearPlane > 0 && farPlane > nearPlane);
        return {fov,aspect,nearPlane,farPlane};
    }
}
struct Application { static int GetWidth(){return 1920;} static int GetHeight(){return 1080;} };
struct Renderer {
    static void SetViewMatrix(const Matrix4x4*){}
    static inline Matrix4x4 projection;
    static void SetProjectionMatrix(const Matrix4x4* matrix){projection=*matrix;}
    static void SetWorldViewProjection2D(){}
};
'''
types = block(player_header, "struct PlayerThrowSettings") + ";\n"
types += block(enemy_header, "struct EnemySettings") + ";\n"
types += block(enemy_header, "struct EnemyAttackSettings") + ";\n"
types += "class player { public: static float getThrowSelectionRadius(); static const PlayerThrowSettings& getThrowSettings(); };\n"
types += "class enemy { public: static float getVisionRange(); static const EnemySettings& getSettings(); static const std::vector<Vector3>& getSpawnPositions(); };\n"
types += without_includes(read("system/camera.h"))
player_code = block(player, "namespace") + "\n"
for marker in ("float player::getThrowSelectionRadius", "const PlayerThrowSettings& player::getThrowSettings"):
    player_code += block(player, marker) + "\n"
player_code += block(scene, "float calculateMaximumThrowDistance") + "\n"
enemy_code = block(enemy, "namespace") + "\n"
for marker in ("float enemy::getVisionRange", "const EnemySettings& enemy::getSettings", "const std::vector<Vector3>& enemy::getSpawnPositions"):
    enemy_code += block(enemy, marker) + "\n"

# 実際の可変数の敵の状態宣言と、確保処理をコンパイルする。
state_names = ("m_enemies", "m_enemyChaseRoutes", "m_playerEnemyCollisionStates", "m_bossEnemyHealth",
               "m_bossEnemyDamageBarHealth", "m_bossEnemyDamageBarDelay", "m_bossEnemyTargetIndices")
declarations = "\n".join(re.search(r"[^\n]*\b" + name + r"[{}]*;", scene_header)[0] for name in state_names)
allocation = scene[scene.index("const auto& enemyStartPositions ="):scene.index("\n\tfor (size_t bossIndex = 0; bossIndex < enemyCount;")]
enemy_state = "constexpr int BOSS_TARGET_NONE = -2;\nstruct EnemyState {\n" + declarations
enemy_state += "\nvoid init(){ struct { const std::vector<Vector3>& enemies; std::vector<std::vector<Vector3>> wanderRoutes{}; std::vector<Vector3> breathEnemies{}; } stageSettings{enemy::getSpawnPositions()};\n" + allocation + "}\n};\n"
access_checks = "\n".join(
    f"std::ignore = {kind}::{getter}().{field};"
    for prefix, kind, getter in (("throwSettings", "player", "getThrowSettings"),
                                 ("enemySettings", "enemy", "getSettings"),
                                 ("cameraSettings", "Camera", "getSettings"))
    for field in sorted(set(re.findall(prefix + r"\.([a-zA-Z0-9_]+)", scene)))
)
checks = r'''
bool near(float a, float b) { return std::abs(a-b) < 0.001f; }
void checkWheelHeight() {
    const auto& settings=Camera::getSettings();
    assert(near(settings.followHeight,250) && near(settings.topDownHeight,300));
    assert(near(settings.minimumHeight,100) && near(settings.maximumHeight,450));
    for(bool topDown:{false,true}){
        Camera camera;
        const Vector3 base{10,7,20};
        const float angle=settings.topDownInitialAngleDegrees;
        auto height=[&](){return topDown ? camera.GetTopDownHeight() : camera.GetFollowHeight();};
        camera.FollowPlayer(base,0,topDown,angle,0,{},true);
        const float initial=topDown ? settings.topDownHeight : settings.followHeight;
        assert(near(camera.GetPosition().y,base.y+initial));
        camera.AdjustHeightWithWheel(-1,topDown);assert(near(height(),initial-25));
        camera.AdjustHeightWithWheel(1,topDown);assert(near(height(),initial));
        camera.AdjustHeightWithWheel(.5f,topDown);assert(near(height(),initial+12.5f));
        camera.AdjustHeightWithWheel(100,topDown);assert(near(height(),450));
        camera.AdjustHeightWithWheel(0,topDown);assert(near(height(),450));
        camera.AdjustHeightWithWheel(std::numeric_limits<float>::quiet_NaN(),topDown);
        assert(near(height(),450));
        camera.FollowPlayer(base,0,topDown,angle,16667);
        assert(near(camera.GetPosition().y,457));
        camera.Init();
        assert(near(height(),450)); // ステージ初期化後も調整値を保つ。
        camera.AdjustHeightWithWheel(-100,topDown);assert(near(height(),settings.minimumHeight));
        camera.SetFollowHeight(1000);assert(near(camera.GetFollowHeight(),450));
        camera.SetTopDownHeight(-1000);assert(near(camera.GetTopDownHeight(),settings.minimumHeight));
    }
}
void checkRearCamera() {
    const auto& settings=Camera::getSettings();
    const float d=settings.followDistance, h=settings.followHeight;
    const float angle=settings.topDownInitialAngleDegrees;
    const Vector3 focus{10,5,20};
    Camera camera;
    camera.FollowPlayer(focus,0,false,angle,0,{},true);
    assert(near(camera.GetPosition().z,focus.z+d) && near(camera.GetPosition().y,focus.y+h));

    // 遠い壁が先に並んでいても、近い回転した壁を優先する。
    const std::array<CameraWall,2> walls{{
        {{focus.x,focus.y+h/2,focus.z+d*.7f},0,100,h,2},
        {{focus.x,focus.y+h/2,focus.z+d*.3f},PI*.5f,2,h,100},
    }};
    camera.FollowPlayer(focus,0,false,angle,0,walls);
    const auto pushed=camera.GetPosition();
    assert(pushed.z>focus.z && pushed.z<focus.z+d*.3f-1);
    assert(pushed.y<focus.y+h && near(pushed.x,focus.x));
    std::array<CameraWall,2> reversed{walls[1],walls[0]};
    camera.FollowPlayer(focus,0,false,angle,0,reversed, true);
    assert(near(camera.GetPosition().z,pushed.z));

    // このフレームで壁が壊れたら、遮蔽を解除し、カメラを徐々に復帰させる。
    camera.FollowPlayer(focus,0,false,angle,16667);
    assert(camera.GetPosition().z>pushed.z && camera.GetPosition().z<focus.z+d);
    for(int frame=0;frame<90;++frame)camera.FollowPlayer(focus,0,false,angle,16667);
    assert(camera.GetPosition().z>focus.z+d*.99f);

    // 低い壁と空の壁の枠は、その上を通るカメラを遮らない。
    const std::array<CameraWall,2> lowWalls{{
        {{focus.x,focus.y+h*.05f,focus.z+d*.7f},0,100,h*.1f,2},
        {{focus.x,focus.y,focus.z+d*.1f},0,100,0,2},
    }};
    camera.FollowPlayer(focus,0,false,angle,0,lowWalls,true);
    assert(near(camera.GetPosition().z,focus.z+d));
    // 対象が交差する複数の壁の内側にいても、カメラを壁の中に配置しない。
    const std::array<CameraWall,2> overlapping{{
        {{focus.x,focus.y,focus.z},0,100,h,d*.2f},
        {{focus.x,focus.y,focus.z+d*.12f},0,100,h,d*.2f},
    }};
    camera.FollowPlayer(focus,0,false,angle,0,walls,true);
    camera.FollowPlayer(focus,0,false,angle,0,overlapping);
    assert(camera.GetPosition().z>focus.z+d*.22f);
    const std::array<CameraWall,1> sealed{{{focus,0,d*4,h*4,d*4}}};
    camera.FollowPlayer(focus,0,false,angle,0,sealed);
    assert(camera.GetPosition().y>focus.y+h*2);

    // その場の旋回・小さな左右の往復で視点は回らない。
    auto yaw=[&](Vector3 position){const auto delta=camera.GetPosition()-position;return std::atan2(delta.x,delta.z);};
    camera.FollowPlayer(focus,0,false,angle,0,{},true);
    for(int frame=0;frame<90;++frame){
        const Vector3 pos=focus+Vector3(frame%2,0,0);
        camera.FollowPlayer(pos,PI*.5f,false,angle,16667);
        assert(near(yaw(pos),0));
    }
    // 広場では長距離の横移動・後退・方向転換でもカメラの向きを固定する。
    Vector3 pos=focus;
    float lastYaw=0;
    for(int frame=0;frame<220;++frame){
        pos.x-=2;
        camera.FollowPlayer(pos,0,false,angle,16667);
        assert(std::abs(yaw(pos)-lastYaw)<=DirectX::XMConvertToRadians(settings.followMaxTurnDegreesPerSecond)*.016667f+.0001f);
        lastYaw=yaw(pos);
    }
    assert(near(lastYaw,0));

    // Z方向の通路で横移動、短い後退、引き返し、壁の消失を順に確認する。
    pos=focus;
    const std::array<CameraWall,2> corridor{{
        {{pos.x-55,pos.y,pos.z},0,10,100,2000},
        {{pos.x+55,pos.y,pos.z},PI*.5f,2000,100,10}
    }};
    camera.FollowPlayer(pos,0,false,angle,0,corridor,true);
    for(int frame=0;frame<100;++frame){
        pos.z-=1;
        camera.FollowPlayer(pos,PI,false,angle,16667,corridor);
    }
    const float raised=camera.GetPosition().y;
    assert(near(raised,focus.y+h));
    for(int frame=0;frame<20;++frame){
        pos.x+=1;
        pos.z+=1;
        camera.FollowPlayer(pos,PI*.5f,false,angle,16667,corridor);
        assert(near(yaw(pos),0));
    }
    for(int frame=0;frame<300;++frame){
        pos.z+=1;
        camera.FollowPlayer(pos,0,false,angle,16667,corridor);
    }
    assert(near(yaw(pos),0));
    for(int frame=0;frame<10;++frame) camera.FollowPlayer(pos,0,false,angle,16667);
    assert(near(camera.GetPosition().y,focus.y+h));
    for(int frame=0;frame<180;++frame) camera.FollowPlayer(pos,0,false,angle,16667);
    assert(near(camera.GetPosition().y,focus.y+h));

    // X方向の通路で設定に応じた向きになり、広場へ出てもその向きを保つ。
    pos=focus;
    const std::array<CameraWall,2> crossCorridor{{
        {{pos.x,pos.y,pos.z-55},0,2000,100,10},
        {{pos.x,pos.y,pos.z+55},0,2000,100,10}
    }};
    camera.FollowPlayer(pos,0,false,angle,0,{},true);
    lastYaw=0;
    for(int frame=0;frame<240;++frame){
        pos.x+=1;
        camera.FollowPlayer(pos,PI,false,angle,16667,crossCorridor);
        const float currentYaw=yaw(pos);
        assert(std::abs(currentYaw-lastYaw)<=DirectX::XMConvertToRadians(settings.followMaxTurnDegreesPerSecond)*.016667f+.0001f);
        lastYaw=currentYaw;
    }
    const float expectedYaw=ENABLE_CORRIDOR_AUTO_ROTATION ? -PI*.5f : 0.f;
    assert(std::abs(lastYaw-expectedYaw)<.01f);
    for(int frame=0;frame<180;++frame){
        pos.z+=1;
        camera.FollowPlayer(pos,0,false,angle,16667);
    }
    assert(std::abs(yaw(pos)-expectedYaw)<.01f);
    // 見下ろしから戻しても、体の向きで固定方向をリセットしない。
    camera.FollowPlayer(pos,0,true,angle,16667);
    camera.FollowPlayer(pos,0,false,angle,16667);
    assert(std::abs(yaw(pos)-expectedYaw)<.01f);

    // ステージ初期化後も、見下ろしから戻した時に壁の判定を行う。
    camera.FollowPlayer(focus,0,false,angle,0,{},true);
    camera.FollowPlayer(focus,0,true,angle,16667,sealed);
    const auto topDown=focus+camera.calculateTopDownOffset(angle);
    assert(near(camera.GetPosition().y,topDown.y) && near(camera.GetPosition().z,topDown.z));
    camera.FollowPlayer(focus,0,false,angle,16667,walls);
    assert(near(camera.GetPosition().z,pushed.z));

    // 背面視点の高さを変えると、壁との間隔を保ちながら視点を更新する。
    const float rearHeight=h*1.25f;
    camera.SetFollowHeight(rearHeight);
    camera.FollowPlayer(focus,0,false,angle,16667,walls);
    assert(camera.GetPosition().y>pushed.y && near(camera.GetPosition().z,pushed.z));

    // 階のやり直しや視点の切り替えでも両方の高さを保持し、見下ろし視点の傾きを変えない。
    const float overheadHeight=settings.topDownHeight+100;
    camera.SetTopDownHeight(overheadHeight);
    camera.Init();
    camera.FollowPlayer(focus,0,true,angle,16667);
    assert(near(camera.GetPosition().y,focus.y+overheadHeight));
    const float overheadDistance=(topDown.z-focus.z)*overheadHeight/settings.topDownHeight;
    assert(near(camera.GetPosition().z,focus.z-overheadDistance));
    camera.FollowPlayer(focus,0,false,angle,16667);
    assert(near(camera.GetPosition().y,focus.y+rearHeight));
}
void checkCorridorEntry() {
    const float angle=Camera::getSettings().topDownInitialAngleDegrees;
    for(bool topDown:{false,true}) for(bool gate:{false,true})
    for(float sign:{-1.f,1.f}) for(float step:{1.f,8.f}) {
        Camera camera;
        Vector3 pos{-sign,0,0};
        const std::array<CameraWall,3> walls{{
            {{sign*100,0,-55},0,200,100,10},
            {{sign*100,0,55},0,200,100,10},
            {{sign*25,0,0},0,25,100,100,false}
        }};
        const std::span<const CameraWall> view(walls.data(),gate?3:2);
        camera.FollowPlayer(pos,0,topDown,angle,0,view,true);
        auto offsetX=[&](){return camera.GetPosition().x-pos.x;};
        // 入口で立ち止まっても、途中で引き返しても回転しない。
        for(float x:{0.f,16.f,8.f,0.f}) {
            pos.x=sign*x;
            for(int i=0;i<60;++i) {
                camera.FollowPlayer(pos,0,topDown,angle,16667,view);
                assert(near(offsetX(),0));
            }
        }
        for(float x=step;x<=24;x+=step) {
            pos.x=sign*x;
            camera.FollowPlayer(pos,0,topDown,angle,16667,view);
            assert(near(offsetX(),0));
        }
        pos.x=sign*25;
        camera.FollowPlayer(pos,0,topDown,angle,16667,view);
        if (ENABLE_CORRIDOR_AUTO_ROTATION) assert(offsetX()*sign<-.001f);
        else assert(near(offsetX(),0));
    }
}
void checkTopDownCorridors() {
    const auto& settings=Camera::getSettings();
    const float angle=settings.topDownInitialAngleDegrees;
    for(bool alongX:{false,true}) for(float sign:{-1.0f,1.0f}) {
        Camera camera;
        Vector3 pos{0,0,0};
        const std::array<CameraWall,2> walls = alongX ?
            std::array<CameraWall,2>{{{{0,0,-55},0,2000,100,10},{{0,0,55},0,2000,100,10}}} :
            std::array<CameraWall,2>{{{{-55,0,0},PI*.5f,2000,100,10},{{55,0,0},0,10,100,2000}}};
        auto yaw=[&](){
            const auto offset=camera.GetPosition()-pos;
            return std::atan2(offset.x,offset.z);
        };
        camera.FollowPlayer(pos,0,true,angle,0,{},true);
        assert(camera.IsFollowingPlayer());
        assert(camera.GetPosition().z<pos.z);
        float previous=yaw();
        for(int frame=0;frame<300;++frame) {
            if(alongX) pos.x+=sign;
            else pos.z+=sign;
            camera.FollowPlayer(pos,PI*.25f,true,angle,16667,walls);
            const float current=yaw();
            assert(std::abs(std::remainder(current-previous,2*PI))<=
                DirectX::XMConvertToRadians(settings.followMaxTurnDegreesPerSecond)*.016667f+.0001f);
            previous=current;
        }
        const float expected=!ENABLE_CORRIDOR_AUTO_ROTATION ? PI : alongX ? -sign*PI*.5f : (sign>0 ? PI : 0.0f);
        assert(std::abs(std::remainder(yaw()-expected,2*PI))<.01f);
        // 停止・後退中も通路方向を保つ。
        for(int frame=0;frame<100;++frame) {
            camera.FollowPlayer(pos,frame*.1f,true,angle,16667,walls);
            assert(std::abs(std::remainder(yaw()-expected,2*PI))<.01f);
        }
        for(int frame=0;frame<100;++frame) {
            if(alongX) pos.x-=sign;
            else pos.z-=sign;
            camera.FollowPlayer(pos,0,true,angle,16667,walls);
            assert(std::abs(std::remainder(yaw()-expected,2*PI))<.01f);
        }
        // 壁が消えて広場になっても向きは維持し、高さと見下ろし角を調整できる。
        for(int frame=0;frame<100;++frame) camera.FollowPlayer(pos,0,true,angle,16667);
        camera.AdjustHeightWithWheel(100,true);
        camera.FollowPlayer(pos,0,true,angle,16667);
        auto offset=camera.GetPosition()-pos;
        assert(near(offset.y,450));
        assert(near(std::hypot(offset.x,offset.z),offset.y/std::tan(angle*PI/180)));
        assert(std::abs(std::remainder(yaw()-expected,2*PI))<.01f);
        camera.AdjustHeightWithWheel(-100,true);
        camera.FollowPlayer(pos,0,true,angle,16667);
        assert(near(camera.GetPosition().y-pos.y,settings.minimumHeight));
        // Cキーで往復しても水平の向きを引き継ぐ。
        camera.FollowPlayer(pos,0,false,angle,0);
        assert(std::abs(std::remainder(yaw()-expected,2*PI))<.01f);
        camera.FollowPlayer(pos,0,true,angle,0);
        assert(std::abs(std::remainder(yaw()-expected,2*PI))<.01f);
    }
}
void checkDamageShake() {
    const Vector3 focus{10,5,20};
    for (bool topDown : {false,true}) {
        Camera camera;
        camera.FollowPlayer(focus,0,topDown,70,0,{},true);
        const auto basePosition=camera.GetPosition(), baseLookat=camera.GetLookat();
        const auto baseView=camera.GetViewMatrix();
        camera.Draw();
        assert(Renderer::projection._31==0 && Renderer::projection._32==0);
        camera.StartDamageShake();camera.Draw();
        const auto initial=Renderer::projection;
        assert(std::hypot(initial._31,initial._32)>0);
        // 描画を繰り返しても時間が進まず、ポーズ中は揺れを保持する。
        camera.Draw();
        assert(Renderer::projection._31==initial._31 && Renderer::projection._32==initial._32);
        for (int frame=1;frame<=18;++frame) {
            camera.FollowPlayer(focus,0,topDown,70,10000);camera.Draw();
            const auto render=Renderer::projection;
            const auto labelProjection=camera.GetRenderProjMatrix();
            assert(render._31==labelProjection._31 && render._32==labelProjection._32);
            const float remaining=std::max(0.0f,1.0f-frame/18.0f);
            assert(std::abs(render._31)<=DAMAGE_SHAKE_CLIP_AMPLITUDE*remaining*remaining+.000001f);
            assert(std::abs(render._32)<=DAMAGE_SHAKE_CLIP_AMPLITUDE*.65f*remaining*remaining+.000001f);
            assert(camera.GetProjMatrix()._31==0 && camera.GetProjMatrix()._32==0);
            assert(near(camera.GetViewMatrix().first,baseView.first));
            assert(near(camera.GetViewMatrix().second,baseView.second));
            assert(near(camera.GetPosition().x,basePosition.x) && near(camera.GetPosition().y,basePosition.y));
            assert(near(camera.GetLookat().x,baseLookat.x) && near(camera.GetLookat().y,baseLookat.y));
        }
        assert(Renderer::projection._31==0 && Renderer::projection._32==0);
        camera.StartDamageShake();camera.FollowPlayer(focus,0,topDown,70,90000);camera.Draw();
        const auto halfway=Renderer::projection;
        camera.StartDamageShake();camera.StartDamageShake();camera.Draw();
        assert(Renderer::projection._31==initial._31 && Renderer::projection._32==initial._32);
        // 同じ経過時間ならフレーム数によって揺れが変わらない。
        for (int frame=0;frame<9;++frame) camera.FollowPlayer(focus,0,topDown,70,10000);
        camera.Draw();
        assert(near(Renderer::projection._31,halfway._31) && near(Renderer::projection._32,halfway._32));
        camera.FollowPlayer(focus,0,!topDown,70,10000);camera.Draw();
        assert(std::hypot(Renderer::projection._31,Renderer::projection._32)>0);
        camera.FollowPlayer(focus,0,topDown,70,0,{},true);camera.Draw();
        assert(Renderer::projection._31==0 && Renderer::projection._32==0);
        camera.StartDamageShake();camera.Init();camera.Draw();
        assert(Renderer::projection._31==0 && Renderer::projection._32==0);
        camera.StartDamageShake();camera.FollowPlayer(focus,0,topDown,70,UINT64_MAX);camera.Draw();
        assert(Renderer::projection._31==0 && Renderer::projection._32==0);
    }
    std::cout << "Damage shake passed: both camera modes, render-only offset, decay, expiry, pause, retrigger and reset.\n";
}
int main() {
    ACCESS_CHECKS
    checkDamageShake();
    checkCorridorEntry();
    checkRearCamera();
    checkTopDownCorridors();
    checkWheelHeight();
    const auto& throwSettings = player::getThrowSettings();
    const float radius = 11.1733f;
    const float flight = calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed,
        throwSettings.throwVerticalSpeed, throwSettings.throwGravity,
        radius * throwSettings.launchHeightRadiusMultiplier);
    const float twiceFlight = calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed * 2,
        throwSettings.throwVerticalSpeed, throwSettings.throwGravity,
        radius * throwSettings.launchHeightRadiusMultiplier);
    assert(flight > 0 && near(twiceFlight, flight * 2));
    const float launchHeight = radius * throwSettings.launchHeightRadiusMultiplier;
    const float elevatedFlight = calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed,
        throwSettings.throwVerticalSpeed, throwSettings.throwGravity, launchHeight - 28.0f);
    assert(elevatedFlight > 0 && elevatedFlight < flight);
    assert(calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed,
        throwSettings.throwVerticalSpeed, throwSettings.throwGravity, launchHeight - 100.0f) == 0.0f);
    assert(player::getThrowSelectionRadius() > 0);
    const auto& cameraSettings = Camera::getSettings();
    Camera camera;
    camera.Init();
    Vector3 base{ -380, 7, 375 };
    const float angle = Camera::clampTopDownAngle(cameraSettings.topDownInitialAngleDegrees);
    bool topDown = cameraSettings.startTopDown;
    camera.FollowPlayer(base, 0, topDown, angle, 0, {}, true);
    const float expectedHeight = topDown ? cameraSettings.topDownHeight : cameraSettings.followHeight;
    assert(near(camera.GetPosition().y, base.y + expectedHeight));
    assert(near(camera.GetLookat().z, base.z));
    assert(near(camera.GetViewMatrix().second, camera.GetPosition().y)); // 描画前に初期化されている。
    topDown = !topDown;
    camera.FollowPlayer(base, PI * 0.5f, topDown, angle, 16667);
    assert(near(camera.GetPosition().y, base.y + (topDown ? cameraSettings.topDownHeight : cameraSettings.followHeight)));
    camera.FollowPlayer(base, 0, true, angle, 16667);
    camera.AdjustHeightWithWheel(1,true);
    camera.FollowPlayer(base,0,true,angle,16667);
    assert(near(camera.GetPosition().y,base.y+cameraSettings.topDownHeight+cameraSettings.wheelHeightStep));
    const auto wheelOffset=camera.GetPosition()-base;
    assert(near(std::hypot(wheelOffset.x,wheelOffset.z),wheelOffset.y/std::tan(angle*PI/180)));
    assert(Camera::clampTopDownAngle(-1000) >= 1 && Camera::clampTopDownAngle(1000) <= 89);
    camera.Draw();
    assert(near(camera.GetProjMatrix().first, DirectX::XMConvertToRadians(cameraSettings.fieldOfViewDegrees)));
    EnemyState state;
    state.init();
    const auto count = enemy::getSpawnPositions().size();
    assert(state.m_bossEnemyHealth.size() == count && state.m_enemyChaseRoutes.size() == count);
    assert(state.m_bossEnemyDamageBarHealth.size() == count && state.m_bossEnemyDamageBarDelay.size() == count);
    assert(state.m_bossEnemyTargetIndices.size() == count && state.m_playerEnemyCollisionStates.size() == count);
    state.m_bossEnemyHealth.push_back(-1);
    state.init();
    assert(state.m_bossEnemyHealth.size() == count);
    assert(enemy::getSettings().maxHealth > 0 && enemy::getVisionRange() > 0);
    std::cout << "Gameplay settings and camera checks passed: wall clearance, recovery, corridor rotation=" << ENABLE_CORRIDOR_AUTO_ROTATION << ", adjustable heights, camera modes (enemies: " << count << ")\n";
}
'''.replace("ACCESS_CHECKS", access_checks)

with tempfile.TemporaryDirectory(prefix="gameplay-settings-") as temporary:
    directory = Path(temporary)
    for count in (None, 0, 3):
        changed_enemy = enemy_code
        changed_camera = camera
        if count is not None:
            if count == 3:
                changed_camera = changed_camera.replace("ENABLE_CORRIDOR_AUTO_ROTATION = false", "ENABLE_CORRIDOR_AUTO_ROTATION = true")
            positions = block(changed_enemy, "const std::vector<Vector3> ENEMY_START_POSITIONS")
            replacement = "const std::vector<Vector3> ENEMY_START_POSITIONS {" + ",".join(
                f"Vector3({i * 100}.0f, 0.0f, 0.0f)" for i in range(count)) + "}"
            changed_enemy = changed_enemy.replace(positions, replacement)
            changed_camera = changed_camera.replace("true,\t// startTopDown", "false,\t// startTopDown")
            changed_camera = changed_camera.replace("300.0f,\t// topDownHeight", "150.0f,\t// topDownHeight")
        source = directory / "check.cpp"
        source.write_text(stubs + types + player_code + changed_enemy + without_includes(changed_camera) + enemy_state + checks)
        executable = directory / "check"
        subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-unused-const-variable",
                        "-I", str(root), str(source), "-o", str(executable)], check=True)
        subprocess.run([str(executable)], check=True)
