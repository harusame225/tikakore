"""描画と地形のスタブを使い、実際の各階の初期化処理をコンパイルする。

階を繰り返し移動し、マップの選択、空きを含む壁の枠、敵、出現位置、
フォロワーの引き継ぎを確認する。納品処理はcheck_delivery_rewards.py、
実際の経路はcheck_transport_navigation.pyで確認する。
"""
from pathlib import Path
import re
import subprocess
import tempfile
from player_test_support import player_capsule_logic, player_capsule_types, player_health_logic
from enemy_test_support import enemy_logic

root = Path(__file__).resolve().parent.parent
def read(path):
    data = (root / path).read_bytes()
    try:
        return data.decode("utf-8-sig")
    except UnicodeDecodeError:
        return data.decode("cp932")
def block(source, marker):
    start = source.index(marker)
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]
scene, header = read("scene/WallScene.cpp"), read("scene/WallScene.h")
update = block(scene, "void WallScene::update(")
timer_update = update.index("if (collectible) collectible->update(deltatime);")
assert update.index("if (m_floorIntro.isActive())") < timer_update
assert update.index("if (m_exitConfirmationOpen)") < timer_update
assert timer_update < update.index("updateAttachedFollowerAttacks(deltatime);")
assert timer_update < update.index("damageEnemy(bossIndex,")
assert update.index("removeFollowersOnBlackFloor();") < update.index("updateAttachedFollowerAttacks(deltatime);")
assert "followerState.returningBoardPuzzleIndex = puzzleNumber;" in update
assert "bridge.boardPilePosition" in update
assert "const bool returningHere =" in update
assert "followerState.attachedPressureGateIndex >= 0" in update
assert update.rindex("removeFollowersOnBlackFloor();") < update.rindex("tryFinishGame();")
disband_input = "if (!ImGui::GetIO().WantCaptureKeyboard && CInputManager::GetInstance().IsKeyTriggered(DIK_Q))"
assert timer_update < update.index(disband_input) < update.index("updateFollowerThrow(deltatime,")
assert "disbandFollowers(throwSelectionRadius);" in block(update, disband_input)
throw_step = block(update, "if (followerState.isThrown)")
assert throw_step.index("removeFollowerOnBlackFloor(followerIndex, followerSrt.pos)") < throw_step.index("tryAttachFollower(followerIndex)")
assert throw_step.index("findWallTopLanding(") < throw_step.index("const float groundHeight")
throw_wall_step = throw_step[throw_step.index("{") + 1:throw_step.index("\n\t\t\tif (hitWall)")]
throw_surface_step = throw_step[throw_step.index("followerSrt.pos.x += resolvedMove.x;"):
    throw_step.index("follower->setMove(followerState.throwVelocity);") + len("follower->setMove(followerState.throwVelocity);")]
enemy_source, enemy_header = read("gameobject/enemy.cpp"), read("gameobject/enemy.h")
chase_source = read("gameobject/ChaseEnemy.cpp")
def declaration(name):
    return re.search(r"[^\n]*\b" + name + r"\b[^;]*;", header)[0]

engine = r'''
#pragma once
#include <cmath>
#include <cstdint>
constexpr float PI = 3.14159265358979323846f;
struct Vector3 {
    float x{}, y{}, z{};
    Vector3() = default;
    Vector3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vector3 operator+(Vector3 v) const { return {x+v.x, y+v.y, z+v.z}; }
    Vector3 operator-(Vector3 v) const { return {x-v.x, y-v.y, z-v.z}; }
    Vector3 operator*(float k) const { return {x*k, y*k, z*k}; }
    float Dot(Vector3 v) const { return x*v.x+y*v.y+z*v.z; }
    float Length() const { return std::sqrt(Dot(*this)); }
};
struct Color { float r{},g{},b{},a{}; Color()=default; Color(float w,float x,float y,float z):r(w),g(x),b(y),a(z){} };
struct SRT { Vector3 pos{}, rot{}, scale{1,1,1}; };
struct IScene {};
class gameobject {
public:
    explicit gameobject(IScene* scene) : m_ownerscene(scene) {}
    virtual ~gameobject() = default;
    virtual void init() {}
    virtual void update(uint64_t) {}
    virtual void draw(uint64_t) {}
    virtual void dispose() {}
    void stopMove() {}
    void setWallAvoidSide(int) {}
    void setWallHit(bool) {}
    SRT getSRT() const { return m_srt; }
    void setSRT(const SRT& srt) { m_srt = srt; }
protected:
    SRT m_srt;
    IScene* m_ownerscene;
};
namespace GM31::GE::Collision { struct BoundingSphere { Vector3 center{}; float radius{11.1733f}; }; }
using Sphere = GM31::GE::Collision::BoundingSphere;
'''
stubs = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <memory>
#include <random>
#include <span>
#include <set>
#include <map>
#include <utility>
#include "gameobject/gameobject.h"
struct Renderer { static void SetClearColor(Color) {} };
namespace {
struct { Color backgroundColor{}; } SCENE_LIGHTING_SETTINGS;
void applySceneLighting(bool) {}
}
#include "system/FollowerAttack.h"
#include <vector>
#include <iostream>
#include "gameobject/CollectibleItem.h"
#include "gameobject/FollowerCar.h"
#include "system/Timer.h"
#include "system/DeliveryRewardNotice.h"
#include "system/EnemyNavigation.h"
#include "gameobject/WanderEnemy.h"
#include "gameobject/ChaseEnemy.h"
#include "gameobject/BreathEnemy.h"
#include "system/FollowerEscape.h"
#include "scene/Stage0.h"
#include "scene/Stage1.h"
#include "scene/Stage2.h"
#include "scene/Stage5.h"
#include "scene/Stage6.h"
#include "scene/Stage3.h"
#include "scene/Stage4.h"
#include "scene/StageFloorMask.h"
#include "system/GrassPlacement.h"
float lengthXZ(Vector3 v) { return std::hypot(v.x, v.z); }
Sphere transformBSphere(const Sphere& local,const SRT& srt) {
    return {srt.pos+local.center*srt.scale.x,local.radius*srt.scale.x};
}
#include "gameobject/player.h"
struct TestWallPlane;
class wall : public gameobject {
    float width{1}, height{1};
public:
    using gameobject::gameobject;
    void setwidth(float v) { width=v; }
    void setheight(float v) { height=v; }
    float getwidth() const { return width; }
    float getheight() const { return height; }
    TestWallPlane getEquation() const;
    void calcEqation() { assert(width > 0 && height > 0); }
};
COLLISION_GEOMETRY
class field : public gameobject {
public:
    using gameobject::gameobject;
    std::vector<uint8_t> sealedFloor;
    int maskUpdates{};
    void setsize(float, float) {}
    void setRaisedFloorAreas(std::span<const RaisedFloorArea>) {}
    float GetHeight2(Vector3) const { return 0; }
    bool setSealedFloorMask(std::span<const uint8_t> texels, uint32_t width, uint32_t height) {
        ++maskUpdates;
        assert(texels.empty() || texels.size() == static_cast<size_t>(width) * height);
        sealedFloor.assign(texels.begin(), texels.end());
        return true;
    }
};
CAMERA_WALL
struct GameplayCameraSettings { bool startTopDown{false}; float topDownInitialAngleDegrees{70}; };
struct CInputManager {
    static CInputManager& GetInstance() { static CInputManager input; return input; }
    void SetMouseLookEnabled(bool) {}
};
struct Camera {
    static inline GameplayCameraSettings settings;
    std::vector<CameraWall> walls;
    bool snap{};
    uint64_t delta{};
    static const GameplayCameraSettings& getSettings() { return settings; }
    static float clampTopDownAngle(float v) { return v; }
    int damageShakeStarts{};
    void StartDamageShake() { ++damageShakeStarts; }
    void Init() { damageShakeStarts=0; }
    void FollowPlayer(Vector3,float,bool,float,uint64_t dt,std::span<const CameraWall> geometry,bool initialize) {
        walls.assign(geometry.begin(),geometry.end());snap=initialize;delta=dt;
    }
};
struct Particles {
    uint64_t hits{}, defeatBursts{};
    Vector3 lastDefeat;
    void Clear() { hits=0;defeatBursts=0; }
    void EmitEnemyDefeat(const Vector3& p) { ++defeatBursts;lastDefeat=p; }
    void Emit(const Vector3&, const Vector3&) {}
    void EmitAttachedAttack(const Vector3& p,const Vector3& direction,uint64_t count) {
        assert(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
        assert(std::isfinite(direction.x) && std::isfinite(direction.z));
        assert(count>0);hits+=count;
    }
};
struct GrassBatch {
    static inline int builds{}, draws{};
    std::vector<GrassPlacement::Instance> plants;
    template<class Ground>
    bool create(const std::vector<GrassPlacement::Instance>& values, Ground ground) {
        plants=values;
        for (const auto& p : plants) assert(std::isfinite(ground(p.x,p.z)));
        ++builds;
        return !plants.empty();
    }
    void draw() { ++draws; }
};
struct WallScene : IScene {
DECLARATIONS
    std::unique_ptr<player> m_player;
    std::unique_ptr<field> m_field;
    void drawStageGrass();
    Sphere m_carLocalSphere{}, m_localbscollectible{};
    HumanActor m_playerModel;
    GM31::GE::Collision::BoundingCapsule getPlayerCollisionCapsule(const Vector3&, float) const;
    Sphere getPlayerFootprint() const;
    SRT getFollowerContactSRT(size_t followerIndex) const;
    Camera m_camera;
    Particles m_collisionParticles;
    struct { void Clear() {} } m_dustParticles;
    void syncAttachedEnemies(const std::vector<TransportNavigation::Wall>& enemyNavigationWalls) {
        for (size_t followerIndex=0;followerIndex<m_followerCars.size();++followerIndex) {
            auto& follower=m_followerCars[followerIndex];
            if(!follower) continue;
            auto& followerState=m_followerCarStates[followerIndex];
            auto followerSrt=follower->getSRT();
            const auto followerSphere=transformBSphere(m_carLocalSphere,followerSrt);
ATTACHED_POSE
            follower->setSRT(followerSrt);
        }
    }
    void moveEnemy(size_t bossIndex,uint64_t delta,const std::vector<TransportNavigation::Wall>& walls) {
        auto& bossEnemy=m_enemies[bossIndex];
        auto pose=bossEnemy->getSRT();
        const auto move=bossEnemy->navigate(delta,transformBSphere(m_carLocalSphere,pose),nullptr,walls,m_enemyChaseRoutes[bossIndex]);
        Vector3 jumpStartPosition;
JUMP_RELEASE
        pose.pos.x+=move.x;pose.pos.z+=move.z;pose.pos.y=bossEnemy->groundOffset();bossEnemy->setSRT(pose);
    }
    void releaseCombatFollower(size_t,bool);
    void startFollowerEscape(size_t);
    void advanceFollowerEscapeTimers(uint64_t);
    void updateAttachedFollowerAttacks(uint64_t);
    void damageEnemy(size_t,float);
    void advanceCollectibleTimers(uint64_t deltatime) {
COLLECTIBLE_TIMER_UPDATE
    }
    void damageBreakableWall(size_t,float);
    bool canThrowFollower(int) const;
    void disbandFollowers(float recallRadius);
    std::vector<WallData> getActiveWalls() const;
    std::vector<TransportNavigation::Wall> transportWallsForTest() const;
    void attachWaitingFollowersToCombatTargets(std::vector<WallData>&,
        const std::vector<TransportNavigation::Wall>&);
    void attachFollowerToBreakableWall(size_t, int, SRT, bool);
    void connectWaitingFollowers(std::vector<WallData>&, const std::vector<TransportNavigation::Wall>&);
    void stepThrowLanding(size_t followerIndex, const Vector3& move, std::vector<WallData>& walldatas,
        const std::vector<TransportNavigation::Wall>& enemyNavigationWalls);
    void removeFollower(size_t);
    bool removeFollowerOnBlackFloor(size_t, const Vector3&);
    void removeFollowersOnBlackFloor();
    bool removeFollowerTouchingChaseEnemy(size_t, const Sphere&, const Sphere&,
        const std::vector<TransportNavigation::Wall>&);
    void recall(const Vector3&,float,bool);
    void updatePlayerContactDamage(const GM31::GE::Collision::BoundingCapsule&,
        const std::vector<TransportNavigation::Wall>&);
    void onEnter();
    void startFloorIntroAndTimer();
    void initializeStage0();
    void initializeStage1();
    void initializeStage2();
    void initializeStage5();
    void initializeStage6();
    void initializeStage3();
    void initializeStage4();
    void initializeStage(std::unique_ptr<Stage>, bool rerollTreasures=true);
    void rebuildStageFloor(bool refreshGrass=true);
    void stepBridgeFollowers(float frameScale=1.0f);
    RaisedFloorArea getPressureSwitchSurface(size_t) const;
    float getFollowerSupportHeight(const Vector3&) const;
    void updatePressureGates();
    void restartCurrentStage();
    void updateGameplayCamera(uint64_t, bool snap=false);
    bool startStage(int, bool carryFollowers = false);
    size_t getLivingFollowerCount() const;
    void spawnFollowerCars(int, const Vector3&, const Vector3&, bool);
};
CONFIGURATION
METHODS


// シーンの乱数だけにシードを設定し、実際の初期化処理で各乱数結果を確認する。
Vector3 expectedPosition(const WallScene& scene, Vector3 original) {
    assert(scene.m_stageReflection==StageReflection::Original);
    return original;
}
void sameXZ(Vector3 a,Vector3 b) {
    assert(std::abs(a.x-b.x)<.001f && std::abs(a.z-b.z)<.001f);
}
void checkPosition(const WallScene& scene,Vector3 actual,Vector3 original) {
    sameXZ(actual,expectedPosition(scene,original));
}
void checkOriginalInitialization(const WallScene& scene) {
    assert(scene.m_stageReflection==StageReflection::Original);
    const auto& original=scene.m_stage->getSettings();
    const auto& config=scene.m_stageSettings;
    const auto checkPositions=[&](const auto& before,const auto& after) {
        assert(before.size()==after.size());
        for(size_t i=0;i<before.size();++i) {
            checkPosition(scene,after[i],before[i]);assert(after[i].y==before[i].y);
        }
    };
    checkPosition(scene,scene.m_player->getSRT().pos,original.playerStartPosition);
    checkPosition(scene,scene.m_playerRespawnPosition,original.playerStartPosition);
    checkPosition(scene,scene.m_stageExitPosition,original.exitPosition);
    assert(config.number==original.number && config.exitRadius==original.exitRadius);
    checkPositions(original.collectibles,config.collectibles);
    checkPositions(original.enemies,config.enemies);
    checkPositions(original.chaseEnemies,config.chaseEnemies);
    checkPositions(original.chaseRespawnPositions,config.chaseRespawnPositions);
    assert(original.breathEnemies.size()==config.breathEnemies.size());
    for(size_t i=0;i<original.breathEnemies.size();++i) {
        checkPosition(scene,config.breathEnemies[i].spawnPosition,original.breathEnemies[i].spawnPosition);
        checkPositions(original.breathEnemies[i].patrolDestinations,config.breathEnemies[i].patrolDestinations);
    }
    assert(original.wanderRoutes.size()==config.wanderRoutes.size());
    for(size_t i=0;i<original.wanderRoutes.size();++i)
        checkPositions(original.wanderRoutes[i],config.wanderRoutes[i]);
    std::vector<TransportNavigation::Wall> fixedWalls;
    for(int i=0;i<WallScene::BOUNDARY_WALL_COUNT;++i) {
        const auto& boundary=scene.m_walls[i];
        if (config.number==1 || config.number==3) {
            assert(!boundary);
            continue;
        }
        assert(boundary);
        const auto& object=*boundary;
        assert(object.getwidth()>0 && object.getheight()>0);
        const auto pose=object.getSRT();
        fixedWalls.push_back({{pose.pos.x,pose.pos.z},pose.rot.y,object.getwidth(),getWallDepth(i,config)});
    }
    const auto checkWalls=[&](const auto& before,const auto& after,int first,bool fixed) {
        assert(before.size()==after.size());
        for(size_t i=0;i<before.size();++i) {
            const auto& a=before[i];const auto& b=after[i];
            checkPosition(scene,b.position,a.position);
            assert(a.position.y==b.position.y && a.width==b.width && a.depth==b.depth && a.height==b.height);
            const auto& object=*scene.m_walls[first+i];
            sameXZ(object.getSRT().pos,b.position);
            assert(object.getwidth()==b.width && object.getheight()==b.height);
            assert(getWallDepth(first+static_cast<int>(i),config)==b.depth);
            TransportNavigation::Wall oldWall{{a.position.x,a.position.z},a.rotationY,a.width,a.depth};
            TransportNavigation::Wall newWall{{object.getSRT().pos.x,object.getSRT().pos.z},object.getSRT().rot.y,object.getwidth(),b.depth};
            // 斜めの壁も含め、初期配置のすべての角が実際の当たり判定の長方形と一致することを確認する。
            for(float x:{-a.width*.5f,a.width*.5f}) for(float z:{-a.depth*.5f,a.depth*.5f}) {
                const auto oldCorner=TransportNavigation::toWorld({x,z},oldWall);
                const auto expected=expectedPosition(scene,{oldCorner.x,0,oldCorner.z});
                const auto local=TransportNavigation::toLocal({expected.x,expected.z},newWall);
                assert(std::abs(std::abs(local.x)-a.width*.5f)<.001f);
                assert(std::abs(std::abs(local.z)-a.depth*.5f)<.001f);
            }
            if(fixed && std::none_of(config.pressureGates.begin(), config.pressureGates.end(),
                [&](const auto& gate){return static_cast<size_t>(gate.fixedWallSlot)==i;}))
                fixedWalls.push_back(newWall);
        }
    };
    checkWalls(original.fixedWalls,config.fixedWalls,WallScene::BOUNDARY_WALL_COUNT,true);
    checkWalls(original.breakableWalls,config.breakableWalls,WallScene::BREAKABLE_WALL_FIRST_INDEX,false);
    if(config.number==5 || config.number==6) {
        std::map<std::string,int> expected;
        if(config.number==5) expected={{"steak.glb",5},{"negima.glb",3},{"octopus_wiener.glb",2},
            {"bacon.glb",3},{"fried_chicken.glb",4},{"hamburg.glb",5}};
        else expected={{"apple.glb",5},{"strawberry.glb",2},{"banana.glb",4},{"watermelon.glb",20},
            {"grapes.glb",5},{"peach.glb",4},{"cherries.glb",1}};
        assert(scene.m_collectibleItems.size()==expected.size() && config.collectibles.size()==expected.size());
        for(size_t i=0;i<config.collectibles.size();++i) {
            const auto& item=*scene.m_collectibleItems[i];
            assert(item.treasure() && expected.at(item.meshId())==item.getRequiredFollowerCount());
            expected.erase(item.meshId());
            sameXZ(item.getSRT().pos,config.collectibles[i]);
            assert(item.getSRT().pos.y==config.collectibles[i].y);
            assert(item.getSRT().scale.x==item.treasure()->scale);
        }
        assert(expected.empty());
    } else if(config.number>=1 && config.number<=4) {
        std::vector<std::string> names;
        size_t index=0;
        for(const auto& spot:config.collectibles) {
            const auto& first=*scene.m_collectibleItems.at(index);
            const std::string mesh=first.meshId();
            const int count=config.number==1?3:((mesh=="cherry_tomato.glb" || mesh=="marshmallow.glb" || mesh=="tuna_nigiri.glb")?2:1);
            const int weight=config.number==4
                ? (mesh=="daikon.glb"?10:mesh=="carrot.glb"?5:mesh=="cherry_tomato.glb"?2:3)
                : config.number==3
                ? (mesh=="salmon_cut.glb"?5:(mesh=="curled_shrimp.glb"?2:3))
                : (count>1?1:(mesh=="chocolate.glb"?4:2));
            Vector3 center{};
            for(int k=0;k<count;++k) {
                const auto& item=*scene.m_collectibleItems.at(index++);
                assert(item.treasure() && item.meshId()==mesh && item.getRequiredFollowerCount()==weight);
                assert(item.getSRT().scale.x==item.treasure()->scale);
                if(config.number==4) assert(item.getSRT().pos.y==std::max(spot.y,scene.m_field->GetHeight2(item.getSRT().pos)));
                center=center+item.getSRT().pos*(1.f/count);
                for(int j=1;j<=k;++j) {
                    auto diff=item.getSRT().pos-scene.m_collectibleItems[index-j-1]->getSRT().pos;
                    assert(std::hypot(diff.x,diff.z)>2*item.treasure()->connectionRadius);
                }
            }
            sameXZ(center,spot);
            names.push_back(mesh);
        }
        assert(index==scene.m_collectibleItems.size());
        std::sort(names.begin(),names.end());
        if(config.number==1) assert(names.size()==1 && names.front()=="sugar_cube.glb");
        else if(config.number==4) assert((names==std::vector<std::string>{"carrot.glb","cherry_tomato.glb","corn_slice.glb","daikon.glb","green_pepper.glb"}));
        else if(config.number==3) assert((names==std::vector<std::string>{"curled_shrimp.glb","hamaguri_v2.glb","salmon_cut.glb","tuna_nigiri.glb"}));
        else assert((names==std::vector<std::string>{"biscuit.glb","chocolate.glb","cookie.glb","marshmallow.glb"}));
    } else for(size_t i=0;i<config.collectibles.size();++i)
        sameXZ(scene.m_collectibleItems[i]->getSRT().pos,config.collectibles[i]);
    for(size_t i=0;i<scene.m_enemies.size();++i)
        sameXZ(scene.m_enemies[i]->getSRT().pos,i<config.enemies.size()?config.enemies[i]:
            (i<config.enemies.size()+config.wanderRoutes.size()?config.wanderRoutes[i-config.enemies.size()].front():
                config.breathEnemies[i-config.enemies.size()-config.wanderRoutes.size()].spawnPosition));
    for(size_t i=0;i<scene.m_chaseEnemies.size();++i)
        sameXZ(scene.m_chaseEnemies[i]->getSRT().pos,config.chaseEnemies[i]);
    // ゲートを破壊した後、固定壁を横切らずに拠点と出口へ到達できることを確認する。
    const auto checkRoute=[&](Vector3 from,Vector3 to,float radius) {
        TransportNavigation::Point current{from.x,from.z},goal{to.x,to.z};
        auto routeWalls=fixedWalls;
        for(const auto& area:config.raisedFloorAreas)
            if(from.y>=area.height-1.0f && area.contains(from))
                std::erase_if(routeWalls,[&](const auto& w){return area.matchesFootprint(w.center.x,w.center.z,w.width,w.depth);});
        const auto route=TransportNavigation::Route::plan(current,goal,radius,routeWalls);
        if(route.empty()) std::cerr<<"No transport route, floor "<<config.number<<" from "<<from.x<<","<<from.z<<"\n";
        assert(!route.empty());
        for(const auto next:route) {
            assert(TransportNavigation::isClear(current,next,radius,routeWalls));current=next;
        }
        assert(TransportNavigation::distance(current,goal)<.001f);
    };
    // 仕掛けを配置した階では、橋とゲートを開通するまで経路が塞がる。
    if(config.playableFloorAreas.empty()) for(float radius:{25.0f,40.0f}) {
        // 元のスポットは大型の荷物でも通れることを引き続き確認する。
        for(const auto& spot:config.collectibles)
            checkRoute(spot,config.playerStartPosition,radius);
        for(const auto& enemy:scene.m_enemies)
            checkRoute(enemy->getSRT().pos,config.playerStartPosition,radius);
    }
    // 分散配置した各個体は、ゲームと同じアリを含む運搬半径で検証する。
    if(config.playableFloorAreas.empty()) for(const auto& item:scene.m_collectibleItems)
        if(const auto* t=item->treasure()) {
            float extent=t->round?std::max(t->halfWidth,t->halfDepth):std::hypot(t->halfWidth,t->halfDepth);
            checkRoute(item->getSRT().pos,config.playerStartPosition,std::max(t->hitRadius*t->scale,extent*t->scale+t->antGap+
                (scene.m_carLocalSphere.radius+lengthXZ(scene.m_carLocalSphere.center))*FollowerCar::getSettings().followerScale));
        }
    if(config.playableFloorAreas.empty())
        checkRoute(config.playerStartPosition,config.exitPosition,scene.getPlayerFootprint().radius);
    // 初期配置とIDごとに比較し、フォロワーが壁に入らないことを確認する。
    struct SourceStage : Stage {
        StageSettings settings;
        explicit SourceStage(const StageSettings& source):settings(source){}
        const StageSettings& getSettings() const override {return settings;}
    };
    WallScene reference;reference.m_stageRandom.seed(0);
    reference.m_stageStartingFollowerCount=static_cast<int>(scene.m_followerCars.size());
    reference.initializeStage(std::make_unique<SourceStage>(original));
    assert(scene.m_followerCars.size()==reference.m_followerCars.size());
    for(size_t i=0;i<scene.m_followerCars.size();++i)
        checkPosition(scene,scene.m_followerCars[i]->getSRT().pos,reference.m_followerCars[i]->getSRT().pos);

    const auto blackFloor = [&](Vector3 point) { return scene.m_stageFloor.isRestricted({point.x, point.z}); };
    assert(scene.m_field->sealedFloor == scene.m_stageFloor.texels());
    assert(!blackFloor(config.playerStartPosition) && !blackFloor(config.exitPosition));
    for (const auto& item : scene.m_collectibleItems) assert(!blackFloor(item->getSRT().pos));
    for (const auto& enemy : scene.m_enemies) assert(!blackFloor(enemy->getSRT().pos));
    for (const auto& follower : scene.m_followerCars) assert(!blackFloor(follower->getSRT().pos));
    assert(blackFloor({500.1f, 0.0f, 0.0f}) && blackFloor({0.0f, 0.0f, -500.1f}));
    if (config.number == 1) assert(blackFloor(expectedPosition(scene, {-450, 0, -450})));
    if (config.number == 2) {
        for (Vector3 cell : {Vector3(-275, 0, -250), Vector3(275, 0, -250),
                Vector3(-250, 0, 300), Vector3(250, 0, 300)})
            assert(blackFloor(expectedPosition(scene, cell)));
    }
}

void checkSealedFloorAndCasualties() {
    using TransportNavigation::Wall;
    StageFloorMask mask;
    const Wall rotation{{}, PI * 0.25f};
    // 角が重なる回転した部屋を密閉として扱い、1辺を取り除くと開くことを確認する。
    std::vector<Wall> ring{
        {TransportNavigation::toWorld({0, 15}, rotation), rotation.rotationY, 34, 2},
        {TransportNavigation::toWorld({0, -15}, rotation), rotation.rotationY, 34, 2},
        {TransportNavigation::toWorld({15, 0}, rotation), rotation.rotationY + PI * 0.5f, 34, 2},
        {TransportNavigation::toWorld({-15, 0}, rotation), rotation.rotationY + PI * 0.5f, 34, 2},
    };
    mask.rebuild(100, 100, {-40, -40}, ring);
    assert(mask.isRestricted({0, 0}) && !mask.isRestricted({-40, -40}));
    assert(!mask.isRestricted(ring[0].center)); // 壁に触れる場合は、壁の衝突処理に任せる。
    ring.pop_back();
    mask.rebuild(100, 100, {-40, -40}, ring);
    assert(!mask.isRestricted({0, 0}) && mask.texels().empty());
    assert(!mask.isRestricted({50, 0}) && mask.isRestricted({50.001f, 0}));

    WallScene scene;
    scene.m_stageRandom.seed(0);
    assert(scene.startStage(2));
    const auto placeFollower = [&](size_t index, Vector3 position) {
        auto pose = scene.m_followerCars[index]->getSRT();
        pose.pos = position;
        scene.m_followerCars[index]->setSRT(pose);
    };
    placeFollower(0, {-275, 0, -250}); // 密閉された部屋。
    placeFollower(1, {510, 60, 0}); // 外周の外を空中で移動している。
    placeFollower(2, {-375, 0, -225}); // 壁の占有範囲は、既存の衝突処理で扱う。
    assert(scene.m_collectibleItems[0]->tryAttachFollower(0));
    scene.m_followerCarStates[0].attachedCollectibleIndex = 0;
    scene.m_followerCarStates[1].isThrown = true;
    scene.m_aimedFollowerIndex = 0;
    scene.m_isAimingThrow = true;

    scene.removeFollowersOnBlackFloor();
    // 奈落上でも空中のフォロワーは生存し、密閉された部屋で接地している車は消滅する。
    assert(scene.getLivingFollowerCount() == 19 && !scene.m_followerCars[0] && scene.m_followerCars[1]);
    assert(scene.m_followerCars[2] && scene.m_collectibleItems[0]->getAttachedFollowerCount() == 0);
    assert(scene.m_aimedFollowerIndex == -1 && !scene.m_isAimingThrow);
    assert(scene.m_deliveryRewardNotice.isFollowerLoss() && scene.m_deliveryRewardNotice.followers() == 1);
    placeFollower(1, {510, 0, 0}); // 投げた車が、ついに奈落の高さに到達する。
    scene.removeFollowersOnBlackFloor();
    assert(scene.getLivingFollowerCount() == 18 && !scene.m_followerCars[1]);
    assert(scene.m_deliveryRewardNotice.followers() == 2);

    assert(scene.startStage(0));
    assert(!scene.m_stageFloor.texels().empty() && scene.m_field->sealedFloor==scene.m_stageFloor.texels());
    assert(!scene.m_stageFloor.isRestricted({-300, 400}) &&
           scene.m_stageFloor.isRestricted({-325, 250}) &&
           scene.m_stageFloor.isRestricted({510, 0}));
    std::cout << "Black floor passed: sealed rooms, rotated walls, perimeter, rebuilds and normal follower loss.\n";
}

void checkFollowerDisband() {
    WallScene scene;
    scene.m_stageRandom.seed(0);
    assert(scene.startStage(1));
    const auto place = [&](size_t index, Vector3 position) {
        auto pose = scene.m_followerCars[index]->getSRT();
        pose.pos = position;
        scene.m_followerCars[index]->setSRT(pose);
    };
    auto& states = scene.m_followerCarStates;
    auto& item = *scene.m_collectibleItems[0];
    auto& gate = *scene.m_walls[WallScene::BREAKABLE_WALL_FIRST_INDEX];
    const auto gatePose = gate.getSRT();
    const float gateDepth = scene.m_stageSettings.breakableWalls.front().depth;
    const auto enemySphere = transformBSphere(scene.m_carLocalSphere, scene.m_enemies.front()->getSRT());
    const float followerRadius = transformBSphere(scene.m_carLocalSphere, scene.m_followerCars[0]->getSRT()).radius;
    const float enemyDistance = enemySphere.radius + followerRadius + 5.0f;
    const auto home = scene.m_playerRespawnPosition;
    place(0, home);
    place(1, {gatePose.pos.x + 35, 0, gatePose.pos.z + gateDepth * 0.5f + followerRadius + 5});
    place(2, {enemySphere.center.x + enemyDistance, 0, enemySphere.center.z});
    place(3, item.getSRT().pos + Vector3(20, 0, 0));
    place(11, home);
    place(13, {enemySphere.center.x - enemyDistance, 0, enemySphere.center.z});
    place(14, item.getSRT().pos - Vector3(0, 0, 20));
    scene.m_followerCars[0]->setMove({2, 0, 0});
    scene.m_throwingFollowerIndex = 4;
    scene.m_aimedFollowerIndex = 0;
    scene.m_isAimingThrow = scene.m_hasQueuedThrow = true;
    states[5].isThrown = true;
    states[6].rewardLaunchRemainingMicroseconds = 1;
    assert(item.tryAttachFollower(7));
    states[7].attachedCollectibleIndex = 0;
    states[8].attachedEnemyIndex = 0;
    states[9].attachedBreakableWallSlot = 0;
    states[10].isFleeing = true;
    states[11].isWaitingForRecall = true;
    scene.m_followerCars[12].reset();

    scene.disbandFollowers(player::getThrowSelectionRadius());
    assert(scene.m_throwingFollowerIndex == 4 && scene.m_aimedFollowerIndex == -1);
    assert(!scene.m_isAimingThrow && !scene.m_hasQueuedThrow);
    for (size_t i = 0; i < states.size(); ++i)
        assert(states[i].wasDisbanded() == (i < 4 || i >= 13));
    assert(states[5].isThrown && states[6].isLaunchingReward() && states[10].isFleeing);
    assert(states[7].attachedCollectibleIndex == 0 && states[8].attachedEnemyIndex == 0 &&
        states[9].attachedBreakableWallSlot == 0);
    assert(scene.m_followerCars[0]->getVel().Length() == 0);
    sameXZ(scene.m_followerCars[0]->getSRT().pos, home);

    const auto itemPosition = item.getSRT().pos;
    std::vector<WallData> walls{{gatePose.pos, gatePose.rot, gate.getheight(), gate.getwidth(), gateDepth}};
    walls.front().pwallobj = &gate;
    walls.front().breakableSlot = 0;
    std::vector<TransportNavigation::Wall> navigationWalls{
        {{gatePose.pos.x, gatePose.pos.z}, gatePose.rot.y, gate.getwidth(), gateDepth},
        {{enemySphere.center.x - enemyDistance * 0.5f, enemySphere.center.z}, PI * 0.5f, 20, 2},
        {{itemPosition.x, itemPosition.z - 10}, 0, 20, 2}};
    scene.connectWaitingFollowers(walls, navigationWalls);
    assert(states[1].attachedBreakableWallSlot == 0 && !states[1].isWaitingForRecall);
    assert(states[2].attachedEnemyIndex == 0 && !states[2].isWaitingForRecall);
    assert(states[3].attachedCollectibleIndex == 0 && item.getAttachmentSlot(3) >= 0);
    assert(states[13].isWaitingForRecall && states[14].isWaitingForRecall);

    scene.recall(home, 10, false);
    assert(states[0].isWaitingForRecall && !states[11].isWaitingForRecall);
    scene.recall(home, 10, true);
    assert(!states[0].isWaitingForRecall && !states[0].wasDisbanded());

    const auto gateHealth = scene.m_breakableWallHealth[0];
    const auto enemyHealth = scene.m_bossEnemyHealth[0];
    scene.updateAttachedFollowerAttacks(700000);
    assert(scene.m_breakableWallHealth[0] < gateHealth && scene.m_bossEnemyHealth[0] < enemyHealth);
    scene.damageBreakableWall(0, gateHealth);
    assert(states[1].isWaitingForRecall && states[1].wasDisbanded() && states[1].attachedBreakableWallSlot < 0);

    // 角砂糖の定員は2匹。壁を除く前に1枠を空け、14番の接続を検証する。
    assert(item.hasMaximumFollowerCount() && item.detachFollower(7));
    states[7].attachedCollectibleIndex = -1;
    navigationWalls.erase(navigationWalls.begin() + 1, navigationWalls.end());
    scene.connectWaitingFollowers(walls, navigationWalls);
    assert(states[13].attachedEnemyIndex == 0 && states[14].attachedCollectibleIndex == 0);
    scene.recall(scene.m_followerCars[2]->getSRT().pos, 1, true);
    assert(states[2].attachedEnemyIndex < 0 && !states[2].wasDisbanded());
    std::cout << "Q disband passed: formation, manual recall, waiting, nearby attachments and wall occlusion.\n";
}

void checkDisbandRecallRange() {
    WallScene scene;
    assert(scene.startStage(0));
    const float radius = player::getThrowSelectionRadius();
    const auto home = scene.m_player->getSRT().pos;
    const auto place = [&](size_t index, float offset) {
        auto pose = scene.m_followerCars[index]->getSRT();
        pose.pos = home + Vector3(offset, 0, 0);
        scene.m_followerCars[index]->setSRT(pose);
    };
    const auto autoRecallAt = [&](float offset) {
        auto pose = scene.m_player->getSRT();
        pose.pos = home + Vector3(offset, 0, 0);
        scene.m_player->setSRT(pose);
        scene.recall(pose.pos, radius, false);
    };
    auto& states = scene.m_followerCarStates;
    using DisbandRecall = WallScene::FollowerCarState::DisbandRecall;

    place(0, 0);
    place(1, radius);
    place(2, radius + 10);
    place(3, 0);
    scene.disbandFollowers(radius);
    states[3].isWaitingForRecall = false;
    states[3].attachedEnemyIndex = 0;

    autoRecallAt(0);
    assert(states[0].isWaitingForRecall && states[1].isWaitingForRecall && states[2].isWaitingForRecall);
    autoRecallAt(radius);
    assert(states[0].isWaitingForRecall && states[1].isWaitingForRecall && !states[2].isWaitingForRecall);
    autoRecallAt(-1);
    assert(states[1].isWaitingForRecall && states[1].disbandRecall == DisbandRecall::Ready);
    autoRecallAt(0);
    assert(states[0].isWaitingForRecall && !states[1].isWaitingForRecall);
    autoRecallAt(radius + 1);
    assert(states[0].isWaitingForRecall && states[0].disbandRecall == DisbandRecall::Ready);
    assert(states[3].attachedEnemyIndex == 0 && states[3].disbandRecall == DisbandRecall::Ready);
    autoRecallAt(radius);
    assert(!states[0].isWaitingForRecall && !states[0].wasDisbanded());
    assert(states[3].attachedEnemyIndex == 0);
    scene.releaseCombatFollower(3, true);
    autoRecallAt(radius);
    assert(!states[3].isWaitingForRecall && !states[3].wasDisbanded());

    scene.disbandFollowers(radius);
    autoRecallAt(radius);
    assert(states[0].isWaitingForRecall && states[0].disbandRecall == DisbandRecall::BlockedUntilOutside);
    std::cout << "Q recall passed: range exit and re-entry, per-car boundary, attachments and repeated disband.\n";
}

void checkBreakableWallConnections() {
    WallScene scene;
    scene.m_stageRandom.seed(0);
    assert(scene.startStage(1));
    const int index = WallScene::BREAKABLE_WALL_FIRST_INDEX;
    auto& gate = *scene.m_walls[index];
    SRT pose = gate.getSRT();
    pose.pos.x = 150.0f;
    pose.pos.z = 25.0f;
    pose.rot.y = 0.55f;
    gate.setSRT(pose);
    gate.calcEqation();
    const auto geometry = makeWallData(gate, index, scene.m_stageSettings);
    const auto footprint = wallFootprint(geometry);
    const float depth = geometry.depth;
    const float top = wallTopY(pose.pos.y, geometry.height);
    const auto world = [&](float x, float y, float z) {
        const auto point = TransportNavigation::toWorld({x, z}, footprint);
        return Vector3(point.x, y, point.z);
    };
    const auto place = [&](size_t i, Vector3 position, bool waiting) {
        auto car = scene.m_followerCars[i]->getSRT();
        car.pos = position;
        scene.m_followerCars[i]->setSRT(car);
        scene.m_followerCarStates[i].isWaitingForRecall = waiting;
        scene.m_followerCarStates[i].isThrown = !waiting;
    };
    auto walls = scene.getActiveWalls();
    std::vector<TransportNavigation::Wall> navigationWalls;
    for (const auto& data : walls) navigationWalls.push_back(wallFootprint(data));

    // 回転した壁では、各辺をその面から奥行きの半分だけ外側へ広げる。
    place(0, world(10, 0, depth - 0.1f), true);
    place(1, world(-10, 0, -depth + 0.1f), true);
    place(2, world(0, 0, depth + 0.1f), true);
    place(3, world(geometry.width * 0.5f + 0.1f, 0, depth * 0.75f), true);
    place(4, world(0, top + 1, 0), true);
    place(5, world(0, top + WALL_TOP_CONNECTION_HEIGHT + 0.1f, 0), true);
    scene.connectWaitingFollowers(walls, navigationWalls);
    auto& states = scene.m_followerCarStates;
    assert(states[0].attachedBreakableWallSlot == 0 && !states[0].attachedOnWallTop);
    assert(states[1].attachedBreakableWallSlot == 0 && !states[1].attachedOnWallTop);
    assert(states[2].isWaitingForRecall && states[3].isWaitingForRecall && states[5].isWaitingForRecall);
    assert(states[4].attachedOnWallTop && scene.m_followerCars[4]->getSRT().pos.y == top);
    scene.recall(scene.m_followerCars[4]->getSRT().pos, 1, true);
    const auto recalled = scene.m_followerCars[4]->getSRT();
    const auto recalledSphere = transformBSphere(scene.m_carLocalSphere, recalled);
    assert(!states[4].attachedOnWallTop && !states[4].isWaitingForRecall && recalled.pos.y == 0);
    assert(!hasWallCollisionExact(walls, recalledSphere.radius, recalledSphere.center));

    // フレーム末尾では、薄い天板と壁の占有範囲の両方から外れている。
    // 実際の上面を下降中に横切った瞬間の車の位置を使う。
    const auto from = world(0, top + 10, depth);
    const auto to = world(0, top - 10, -depth);
    place(6, from, false);
    scene.stepThrowLanding(6, to - from, walls, navigationWalls);
    assert(states[6].attachedBreakableWallSlot == 0 && states[6].attachedOnWallTop && !states[6].isThrown);
    assert(scene.m_breakableWallHealth[0] == 29.0f);
    const auto landed = scene.m_followerCars[6]->getSRT().pos;
    sameXZ(landed, world(0, top, 0));
    assert(landed.y == top);

    place(7, world(0, top + 3, depth), false);
    scene.stepThrowLanding(7, world(0, top + 1, 0) - scene.m_followerCars[7]->getSRT().pos,
        walls, navigationWalls);
    assert(states[7].isThrown && states[7].attachedBreakableWallSlot < 0);
    assert(scene.m_breakableWallHealth[0] == 29.0f);
    assert(findWallTopLanding(walls, to, from - to).slot < 0);

    place(8, world(0, 8, depth + 15), false);
    scene.stepThrowLanding(8, world(0, 7, 0) - scene.m_followerCars[8]->getSRT().pos,
        walls, navigationWalls);
    assert(states[8].attachedBreakableWallSlot == 0 && !states[8].attachedOnWallTop);
    assert(scene.m_breakableWallHealth[0] == 28.0f);

    scene.damageBreakableWall(0, 10);
    const float lowerTop = wallTopY(gate.getSRT().pos.y, gate.getheight());
    assert(lowerTop < top && scene.m_followerCars[6]->getSRT().pos.y == lowerTop);
    scene.damageBreakableWall(0, 30);
    assert(states[6].isWaitingForRecall && !states[6].attachedOnWallTop && states[6].attachedBreakableWallSlot < 0);
    assert(scene.m_followerCars[6]->getSRT().pos.y == 0);
    assert(findWallTopLanding(scene.getActiveWalls(), from, to - from).slot < 0);
    std::cout << "Wall connections passed: rotated front/back range, swept top landing, recall, shrink and destruction.\n";
}

void checkStage3Map() {
    const Stage3 stage;
    const auto& config=stage.getSettings();
    const char* expected[]{
        ".#GG#...............",
        ".#GG###############.",
        ".#BB#GGGGGGGGGGGGG#.",
        ".#GG#GGGGGGGGGGGGG#.",
        ".#GG#GG#########GG#.",
        ".#GG#GG#GGGGGGG#GG#.",
        ".#GG#GG#GGGGGGG#GG#.",
        ".#GG#GG#GG###GG#GG#.",
        ".#GGBGGBGGGGBGGBGG#.",
        ".#GGBGGBGGGGBGGBGG#.",
        ".#GG#GG#GGGG#GG#GG#.",
        ".#GG#GG#GGGG#GG#GG#.",
        ".#GG#GG##BB##GG#GG#.",
        ".#GG#GGGGGGGGGG#GG#.",
        ".#GG#GGGGGGGGGG#GG#.",
        ".#GG#####BB#####GG#.",
        ".#GGGGGGGGGGGGGGGG#.",
        ".#GGGGGGGGGGGGGGGG#.",
        ".##################.",
        "....................",
    };
    std::vector<TransportNavigation::Wall> solid, gates;
    for(const auto& w:config.fixedWalls) solid.push_back({{w.position.x,w.position.z},w.rotationY,w.width,w.depth});
    for(const auto& w:config.breakableWalls) gates.push_back({{w.position.x,w.position.z},w.rotationY,w.width,w.depth});
    for(int row=0;row<20;++row) for(int col=0;col<20;++col) {
        const TransportNavigation::Point p{-475.0f+col*50,-475.0f+row*50};
        const bool fixed=expected[row][col]=='#' || expected[row][col]=='.';
        assert(!TransportNavigation::isClear(p,p,0,solid)==fixed);
        assert(!TransportNavigation::isClear(p,p,0,gates)==(expected[row][col]=='B'));
    }
    assert(config.fixedWalls.size()<=WallScene::FIXED_INTERIOR_WALL_COUNT);
    assert(config.breakableWalls.size()<=WallScene::BREAKABLE_WALL_COUNT);
}
void checkRespawnMarks(WallScene&,std::vector<Vector3>);
void checkStage4Map() {
    const std::array<const char*,20> expected{{
        "###########GGGGGHGGG",
        "GGGGGGGGGG#GGGGPHGGG",
        "G########G#BB#####GG",
        "G##GPHHH#G#GG#...#GG",
        "G##GGHHH#G#TG#...#GG",
        "G##BB#HH#G#GG#...#GG",
        "G##GG#HH#G#SS#####TT",
        "G##GGGGGGGGGGGGGGGGG",
        "GGGGGGGGGGGGGGGGGGGG",
        "G##SS####GG##G####GG",
        "G#GGGG###SS##G####GG",
        "G#GGGG##GGGG#GGGGGGG",
        "G#GGGG##GGGG######GG",
        "G#GGGG##GGGG##HH##GG",
        "G##BB###GGGG##HH##GG",
        "G##BB####TT###GG##GG",
        "G#GGGG##GGGG#GGGG#GG",
        "GGGGGGGGGGGGGGGGGGGG",
        "##GGGGGGGGGGGGGGGGGG",
        ".#PGGG##GGGT#GGGG###"
    }};
    for(int seed=0;seed<4;++seed) {
        WallScene scene;scene.m_stageRandom.seed(seed);
        assert(scene.startStage(4) && dynamic_cast<Stage4*>(scene.m_stage.get()));
        checkOriginalInitialization(scene);
        const auto& config=scene.m_stageSettings;
        assert(config.fixedWalls.size()==37 && config.breakableWalls.size()==3);
        assert(config.raisedFloorAreas.size()==4 && config.bridgePuzzles.size()==3);
        assert(config.pressureGates.size()==2 && config.collectibles.size()==5);
        assert(scene.m_totalCollectibleItemCount==8 && scene.m_chaseEnemies.size()==1);
        assert(scene.m_enemies.size()==2 && scene.m_floorIntro.isActive());
        checkPosition(scene,scene.m_playerRespawnPosition,{250,0,400});
        checkPosition(scene,scene.m_stageExitPosition,{440,0,-445});
        checkPosition(scene,scene.m_chaseEnemies[0]->getSRT().pos,{0,0,-100});
        checkRespawnMarks(scene,{{0,0,-100},{450,0,-50},{-300,0,400}});

        for(int row=0;row<20;++row) for(int col=0;col<20;++col) {
            const Vector3 point=expectedPosition(scene,{-475.0f+col*50,0,-475.0f+row*50});
            const char material=expected[row][col];
            const bool abyss=material=='#' || material=='.' || material=='B';
            assert(scene.m_stageFloor.isRestricted({point.x,point.z})==abyss);
            int covering=0;
            for(size_t i=2;i<config.fixedWalls.size();++i) {
                const auto& wall=config.fixedWalls[i];
                if(std::abs(point.x-wall.position.x)<wall.width*.5f &&
                    std::abs(point.z-wall.position.z)<wall.depth*.5f) ++covering;
            }
            assert(covering==((material=='#' || material=='H')?1:0));
        }
        for(const auto& wall:config.breakableWalls)
            assert(wall.depth==25 && wall.durability==15);

        const auto checkRoute=[&](Vector3 from,Vector3 to,float radius,
            const std::vector<TransportNavigation::Wall>& walls) {
            auto current=TransportNavigation::Point{from.x,from.z};
            const auto goal=TransportNavigation::Point{to.x,to.z};
            const auto route=TransportNavigation::Route::plan(current,goal,radius,walls);
            if(route.empty()) std::cerr<<"Stage 6 route blocked: "<<from.x<<","<<from.z
                <<" -> "<<to.x<<","<<to.z<<", radius "<<radius<<"\n";
            assert(!route.empty());
            for(const auto next:route) {
                assert(std::abs(current.x)+radius<=500 && std::abs(current.z)+radius<=500);
                assert(std::abs(next.x)+radius<=500 && std::abs(next.z)+radius<=500);
                assert(TransportNavigation::isClear(current,next,radius,walls));
                current=next;
            }
            assert(TransportNavigation::distance(current,goal)<.001f);
        };
        const auto initialWalls=scene.transportWallsForTest();
        for(const auto& bridge:config.bridgePuzzles) {
            checkRoute(bridge.boardPilePosition,bridge.deliveryPosition,10.0f,initialWalls);
            checkRoute(bridge.deliveryPosition,bridge.boardPilePosition,10.0f,initialWalls);
        }
        // 北側の島は、マップ外周を含めて橋3によって分断される。
        const auto northItem=expectedPosition(scene,{100,0,-450});
        assert(TransportNavigation::Route::plan({northItem.x,northItem.z},
            {config.playerStartPosition.x,config.playerStartPosition.z},25.0f,initialWalls).empty());

        // 各番号の板置き場は、対応する橋の4分割区画に必要な分だけを独立して供給する。
        std::array<bool,4> ids{};
        for(size_t i=0;i<config.bridgePuzzles.size();++i) {
            const auto& bridge=config.bridgePuzzles[i];
            assert(bridge.id>=1 && bridge.id<=3 && !ids[bridge.id]);
            ids[bridge.id]=true;
            const int boards=static_cast<int>(bridge.bridgeTiles.size())*bridge.boardsPerTile;
            assert(boards==(bridge.id==1?16:8));
            const auto center=bridge.bridgeTiles.back();
            assert(scene.m_stageFloor.isRestricted({center.x,center.z}));
            scene.m_bridgeDeliveredBoards[i]=boards;
            scene.rebuildStageFloor();
            assert(!scene.m_stageFloor.isRestricted({center.x,center.z}));
        }

        // 1つのスイッチを満たすと対応する壁だけが開き、もう一方は閉じたままとなる。
        for(size_t gateIndex=0;gateIndex<config.pressureGates.size();++gateIndex) {
            const auto& gate=config.pressureGates[gateIndex];
            assert(gate.requiredFollowers==5 && config.fixedWalls[gate.fixedWallSlot].depth==25);
            const auto wallIndex=WallScene::BOUNDARY_WALL_COUNT+gate.fixedWallSlot;
            assert(scene.m_walls[wallIndex]->getheight()>0);
            for(size_t car=0;car<5;++car) {
                const size_t followerIndex=gateIndex*5+car;
                auto pose=scene.m_followerCars[followerIndex]->getSRT();
                pose.pos=gate.switchPosition;
                scene.m_followerCars[followerIndex]->setSRT(pose);
                scene.m_followerCarStates[followerIndex].isWaitingForRecall=true;
            }
            scene.updatePressureGates();
            assert(scene.m_pressureGateCounts[gateIndex]==5);
            assert(scene.m_walls[wallIndex]->getheight()==0);
            const float top = scene.getPressureSwitchSurface(gateIndex).height;
            for(size_t car=0;car<5;++car)
                assert(scene.m_followerCars[gateIndex*5+car]->getSRT().pos.y==top);
            if(gateIndex==0) {
                const int other=config.pressureGates[1].fixedWallSlot;
                assert(scene.m_walls[WallScene::BOUNDARY_WALL_COUNT+other]->getheight()>0);
            }
        }
        for(size_t slot=0;slot<config.breakableWalls.size();++slot)
            scene.damageBreakableWall(slot,1000.0f);
        // ゲート2が開くと、プレイヤーは東側の通路からゴールへ到達できる。
        const auto exitWallGeometry=scene.transportWallsForTest();
        const auto eastTurn=expectedPosition(scene,{440,0,400});
        const auto& base=config.playerStartPosition;
        const auto& exit=config.exitPosition;
        const auto playerRadius=scene.getPlayerFootprint().radius;
        assert(TransportNavigation::isClear({base.x,base.z},{eastTurn.x,eastTurn.z},playerRadius,exitWallGeometry));
        assert(TransportNavigation::isClear({eastTurn.x,eastTurn.z},{exit.x,exit.z},playerRadius,exitWallGeometry));
        const auto checkCargo=[&](Vector3 collectible,float radius) {
            const auto& transportSrtPosition=collectible;
            auto itemWalls=scene.transportWallsForTest();
            for(const auto& area:config.raisedFloorAreas)
                if(transportSrtPosition.y>=area.height-1.0f && area.contains(transportSrtPosition))
                    std::erase_if(itemWalls,[&](const TransportNavigation::Wall& wall) {
                        return area.matchesFootprint(wall.center.x,wall.center.z,wall.width,wall.depth);
                    });
            checkRoute(collectible,config.playerStartPosition,radius,itemWalls);
        };
        for(const auto& spot:config.collectibles) for(float radius:{25.0f,40.0f}) checkCargo(spot,radius);
        // 橋完成・ゲート開放後、全スポットで全種類を運搬可能か調べる。トマトは左右両方を確認。
        for(const auto& spot:config.collectibles) for(const auto& item:scene.m_collectibleItems) {
            const auto& t=*item->treasure();
            const float extent=t.round?std::max(t.halfWidth,t.halfDepth):std::hypot(t.halfWidth,t.halfDepth);
            const float radius=std::max(t.hitRadius*t.scale,extent*t.scale+t.antGap+
                (scene.m_carLocalSphere.radius+lengthXZ(scene.m_carLocalSphere.center))*FollowerCar::getSettings().followerScale);
            if(std::string(t.mesh)=="cherry_tomato.glb") {
                for(float dx:{-18.f,18.f}) checkCargo(spot+Vector3(dx,0,0),radius);
            } else checkCargo(spot,radius);
        }
    }
    std::cout<<"Stage 4 passed: exact map, fixed orientation, six treasures at five spots, three independent bridges, two gates and Chase marks.\n";
}

// 開通後の全スポットに全種類を置き、アリを含む半径で納品地点まで経路を確認する。
void checkFoodRoutes(WallScene& scene) {
    const auto& stage=scene.m_stageSettings;
    const auto& home=stage.playerStartPosition;
    for(const auto& spot:stage.collectibles) {
        auto walls=scene.transportWallsForTest();
        for(const auto& area:stage.raisedFloorAreas) if(area.contains(spot) && spot.y>=area.height-1)
            std::erase_if(walls,[&](const auto& w){return area.matchesFootprint(w.center.x,w.center.z,w.width,w.depth);});
        for(const auto& item:scene.m_collectibleItems) {
            const auto& t=*item->treasure();
            const float extent=t.round?std::max(t.halfWidth,t.halfDepth):std::hypot(t.halfWidth,t.halfDepth);
            const float radius=std::max(t.hitRadius*t.scale,extent*t.scale+t.antGap+
                (scene.m_carLocalSphere.radius+lengthXZ(scene.m_carLocalSphere.center))*FollowerCar::getSettings().followerScale);
            TransportNavigation::Point start{spot.x,spot.z},goal{home.x,home.z};
            assert(TransportNavigation::isClear(start,start,radius,walls));
            assert(!TransportNavigation::Route::plan(start,goal,radius,walls).empty());
        }
    }
}

void checkReorderedPuzzles() {
    for(int seed=0;seed<4;++seed) {
        WallScene scene;scene.m_stageRandom.seed(seed);assert(scene.startStage(5));
        const auto& stage=scene.m_stageSettings;
        assert(stage.bridgePuzzles.size()==3 && stage.raisedFloorAreas.size()==2);
        assert(stage.enemies.size()==2 && stage.wanderRoutes.size()==2 && stage.breathEnemies.size()==2);
        const std::vector<Vector3> piles{{-25,0,475},{125,0,175},{225,0,-225}};
        auto initial=scene.transportWallsForTest();
        for(size_t i=0;i<stage.bridgePuzzles.size();++i) {
            const auto& bridge=stage.bridgePuzzles[i];
            assert(bridge.id==static_cast<int>(i)+1 && bridge.bridgeTiles.size()==4 && bridge.boardsPerTile==4);
            checkPosition(scene,bridge.boardPilePosition,piles[i]);
            const auto& a=bridge.boardPilePosition;const auto& b=bridge.deliveryPosition;
            const auto path=TransportNavigation::Route::plan({a.x,a.z},{b.x,b.z},10,initial);
            assert(!path.empty());
            for(const auto& tile:bridge.bridgeTiles) assert(scene.m_stageFloor.isRestricted({tile.x,tile.z}));
            scene.m_bridgeDeliveredBoards[i]=16;scene.rebuildStageFloor();
            for(const auto& tile:bridge.bridgeTiles) assert(!scene.m_stageFloor.isRestricted({tile.x,tile.z}));
        }
        for(size_t i=0;i<stage.breakableWalls.size();++i)scene.damageBreakableWall(i,1000);
        for(const auto& item:stage.collectibles) {
            auto walls=scene.transportWallsForTest();
            for(const auto& area:stage.raisedFloorAreas)if(area.contains(item) && item.y>=area.height-1)
                std::erase_if(walls,[&](const auto& w){return area.matchesFootprint(w.center.x,w.center.z,w.width,w.depth);});
            const auto& home=stage.playerStartPosition;
            for(float radius:{25.0f,40.0f})
                assert(!TransportNavigation::Route::plan({item.x,item.z},{home.x,home.z},radius,walls).empty());
        }
        if(seed==0) checkFoodRoutes(scene);
        scene.m_stageRandom.seed(seed);assert(scene.startStage(6));
        const auto& config=scene.m_stageSettings;
        assert(config.fixedWalls.size()==38 && config.breakableWalls.size()==9);
        assert(config.pressureGates.size()==3 && config.raisedFloorAreas.size()==4);
        assert(config.enemies.size()==2 && config.wanderRoutes.size()==2 && config.breathEnemies.size()==1);
        for(size_t i=0;i<config.pressureGates.size();++i) {
            const auto& plate=config.pressureGates[i];
            const auto surface=plate.switchFootprint();
            assert(surface.width==plate.switchSize && surface.depth==plate.switchSize);
            const auto put=[&](size_t car) {
                auto pose=scene.m_followerCars[car]->getSRT();pose.pos=plate.switchPosition;
                scene.m_followerCars[car]->setSRT(pose);scene.m_followerCarStates[car].isWaitingForRecall=true;
            };
            for(size_t car=0;car<4;++car)put(car);
            scene.updatePressureGates();
            for(const auto& gate:config.pressureGates)
                assert(scene.m_walls[WallScene::BOUNDARY_WALL_COUNT+gate.fixedWallSlot]->getheight()>0);
            put(4);scene.updatePressureGates();
            for(const auto& gate:config.pressureGates) {
                const auto slot=gate.fixedWallSlot;
                assert(config.fixedWalls[slot].depth==25);
                assert((scene.m_walls[WallScene::BOUNDARY_WALL_COUNT+slot]->getheight()==0)==(gate.id==plate.id));
            }
            // 車を置いたままの次のフレームでも、開いた状態を維持する。
            scene.updatePressureGates();
            assert(scene.m_walls[WallScene::BOUNDARY_WALL_COUNT+plate.fixedWallSlot]->getheight()==0);
            for(size_t car=0;car<5;++car) {
                scene.releaseCombatFollower(car,false);
                auto pose=scene.m_followerCars[car]->getSRT();pose.pos=config.playerStartPosition;
                scene.m_followerCars[car]->setSRT(pose);
            }
            scene.updatePressureGates();
            for(const auto& gate:config.pressureGates)
                assert(scene.m_walls[WallScene::BOUNDARY_WALL_COUNT+gate.fixedWallSlot]->getheight()>0);
        }
        if(seed==0) {
            for(size_t i=0;i<config.breakableWalls.size();++i) scene.damageBreakableWall(i,1000);
            for(size_t i=0;i<config.pressureGates.size();++i) for(size_t j=0;j<5;++j) {
                const auto index=5*i+j;
                auto pose=scene.m_followerCars[index]->getSRT();
                pose.pos=config.pressureGates[i].switchPosition;
                scene.m_followerCars[index]->setSRT(pose);
                scene.m_followerCarStates[index].isWaitingForRecall=true;
            }
            scene.updatePressureGates();
            checkFoodRoutes(scene);
        }
    }
    std::cout<<"Reordered puzzles passed: three 16-board bridges, transport, three switches, paired shutters and fixed orientation.\n";
}

void checkFutureLayout() {
    struct Stage7 : Stage {
        StageSettings settings{};
        Stage7() {
            settings.number=7;settings.playerStartPosition={10,4,20};settings.exitPosition={-30,7,40};
            settings.exitRadius=19;
            settings.fixedWalls.push_back({{140,2,130},.37f,50,70,20});
            settings.breakableWalls.push_back({{-110,5,180},-.81f,80,90,25,30,10});
            settings.collectibles.push_back({-60,8,-30});
            settings.enemies.push_back({15,9,-75});settings.chaseEnemies.push_back({90,3,40});
            settings.chaseRespawnPositions={{-70,6,100},{120,2,-90}};
            settings.wanderRoutes={{{-130,0,-170},{-100,0,-190}}};
            settings.breathEnemies={{{60,0,-120}}};
        }
        const StageSettings& getSettings() const override {return settings;}
    };
    for(int seed=0;seed<4;++seed) {
        WallScene scene;scene.m_stageRandom.seed(seed);scene.initializeStage(std::make_unique<Stage7>());
        checkOriginalInitialization(scene);
        const auto& original=scene.m_stage->getSettings();
        assert(original.playerStartPosition.x==10 && original.playerStartPosition.z==20);
        checkPosition(scene,scene.m_playerRespawnPosition,original.playerStartPosition);
        checkPosition(scene,scene.m_stageExitPosition,original.exitPosition);
        const auto& walls=scene.m_stageSettings;
        assert(walls.exitRadius==19 && walls.breakableWalls[0].durability==30 && walls.breakableWalls[0].hitsPerHeightStage==10);
        assert(walls.breakableWalls[0].position.y==5);
        assert(walls.fixedWalls[0].rotationY==.37f && walls.breakableWalls[0].rotationY==-.81f);
        checkPosition(scene,walls.wanderRoutes[0][1],{-100,0,-190});
        checkPosition(scene,walls.chaseRespawnPositions[1],{120,2,-90});
        // 元の配置へ何度適用しても、反転が累積しない。
        const auto again=reflectStageSettings(original,scene.m_stageReflection);
        sameXZ(again.exitPosition,walls.exitPosition);
    }
}

void checkRespawnMarks(WallScene& scene,std::vector<Vector3> expected) {
    for(auto& position:expected) position=expectedPosition(scene,position);
    const auto& config=scene.m_stageSettings;
    assert(config.chaseRespawnPositions.size()==expected.size() && scene.m_chaseEnemies.size()==1);
    std::vector<TransportNavigation::Wall> walls;
    for(const auto& w:config.fixedWalls)walls.push_back({{w.position.x,w.position.z},w.rotationY,w.width,w.depth});
    for(const auto& w:config.breakableWalls)walls.push_back({{w.position.x,w.position.z},w.rotationY,w.width,w.depth});
    const auto radius=transformBSphere(scene.m_carLocalSphere,scene.m_chaseEnemies[0]->getSRT()).radius;
    for(size_t i=0;i<expected.size();++i) {
        const auto p=config.chaseRespawnPositions[i];
        assert(p.x==expected[i].x && p.z==expected[i].z);
        assert(TransportNavigation::isClear({p.x,p.z},{p.x,p.z},radius,walls));
        assert(std::abs(p.x)+radius<499 && std::abs(p.z)+radius<499);
    }
    auto& chase=*scene.m_chaseEnemies[0];
    assert(chase.getPhase()==ChaseEnemy::Phase::Emerging && chase.groundOffset()<0);
    chase.advanceCycle(ChaseEnemy::getCycleSettings().emergeMilliseconds*1000);
    assert(chase.getPhase()==ChaseEnemy::Phase::Chasing && chase.groundOffset()==0);
    for(int i=0;i<50 && chase.getPhase()!=ChaseEnemy::Phase::Emerging;++i)chase.advanceCycle(1000000);
    assert(chase.getPhase()==ChaseEnemy::Phase::Emerging && !chase.canTouchFollowers());
    bool found=false;
    for(const auto p:expected)if(p.x==chase.getSRT().pos.x && p.z==chase.getSRT().pos.z)found=true;
    assert(found);
}
void checkDefeatParticles() {
    WallScene scene;scene.startStage(1);
    scene.damageEnemy(0,1);assert(scene.m_collisionParticles.defeatBursts==0);
    const auto center=transformBSphere(scene.m_carLocalSphere,scene.m_enemies[0]->getSRT()).center;
    scene.damageEnemy(0,100);assert(scene.m_collisionParticles.defeatBursts==static_cast<uint64_t>(ENEMY_DEFEAT_EFFECT_ENABLED));
    if (ENEMY_DEFEAT_EFFECT_ENABLED)
        assert(scene.m_collisionParticles.lastDefeat.x==center.x && scene.m_collisionParticles.lastDefeat.y==center.y);
    scene.damageEnemy(0,100);assert(scene.m_collisionParticles.defeatBursts==static_cast<uint64_t>(ENEMY_DEFEAT_EFFECT_ENABLED));
    scene.startStage(5);assert(scene.m_collisionParticles.defeatBursts==0);
    bool found=false;
    for(size_t i=0;i<scene.m_enemies.size();++i)if(dynamic_cast<WanderEnemy*>(scene.m_enemies[i].get())) {
        scene.damageEnemy(i,100);found=true;break;
    }
    assert(found && scene.m_collisionParticles.defeatBursts==static_cast<uint64_t>(ENEMY_DEFEAT_EFFECT_ENABLED));
    scene.onEnter();assert(scene.m_collisionParticles.defeatBursts==0);
    std::cout<<"Defeat effect setting passed: normal and WanderEnemy, optional emission and stage reset.\n";
}


void checkDefeatTransportDelay() {
    const auto delay=enemy::getDefeatTransportDelayMicroseconds();
    assert(delay==1000000);
    for(int floor:{1,5}) {
        WallScene scene;scene.startStage(floor);
        const size_t index=floor==1?0:2; // 通常敵と徘徊敵は、まったく同じ撃破処理を使う。
        assert((dynamic_cast<WanderEnemy*>(scene.m_enemies[index].get())!=nullptr)==(floor==5));
        assert(scene.m_collectibleItems.front()->isAcceptingFollowers()); // マップに最初から置いた収集物は、即座に運搬できる。
        const auto count=scene.m_collectibleItems.size();
        const auto total=scene.m_totalCollectibleItemCount;
        scene.m_followerCarStates[0].attachedEnemyIndex=static_cast<int>(index);
        scene.damageEnemy(index,100);
        assert(scene.m_collectibleItems.size()==count+1 && scene.m_totalCollectibleItemCount==total);
        assert(scene.m_followerCarStates[0].isWaitingForRecall && scene.m_followerCarStates[0].attachedEnemyIndex==-1);
        auto& item=*scene.m_collectibleItems.back();
        const auto pos=item.getSRT().pos;
        assert(item.isTransportLocked() && !item.isAcceptingFollowers() && !item.isTransporting() && !item.isDelivered());
        for(size_t i=0;i<20;++i) assert(!item.tryAttachFollower(i));
        assert(!item.updateTransport(pos,{100,0,0}));sameXZ(item.getSRT().pos,pos);
        assert(item.cancelTransportAndReleaseFollowers().empty() && !item.detachFollower(0));
        scene.advanceCollectibleTimers(0);assert(item.isTransportLocked());
        scene.advanceCollectibleTimers(delay-1);assert(item.isTransportLocked() && !item.tryAttachFollower(0));
        // 繰り返しダメージを与えても、別の収集物を作ったり待機時間をリセットしたりしない。
        scene.damageEnemy(index,100);assert(scene.m_collectibleItems.size()==count+1);
        scene.advanceCollectibleTimers(1);assert(!item.isTransportLocked() && item.isAcceptingFollowers());
        for(int i=0;i<item.getRequiredFollowerCount();++i) assert(item.tryAttachFollower(static_cast<size_t>(i)));
        assert(item.isTransporting());
        scene.advanceCollectibleTimers(UINT64_MAX);assert(item.isTransporting());
        assert(item.updateTransport(pos,{}));assert(item.isDelivered() && !item.tryAttachFollower(50));
        // 待機時間は倒した敵ごとに持ち、現在のフレームのタイマー更新後に計測を始める。
        if(floor==5) {
            scene.damageEnemy(0,100);auto& first=*scene.m_collectibleItems.back();
            scene.advanceCollectibleTimers(delay/2);
            scene.damageEnemy(1,100);auto& second=*scene.m_collectibleItems.back();
            scene.advanceCollectibleTimers(delay/2);
            assert(first.isAcceptingFollowers() && second.isTransportLocked());
            scene.advanceCollectibleTimers(delay/2);assert(second.isAcceptingFollowers());
        }
        scene.onEnter();assert(scene.m_collectibleItems.size()==3 && !scene.m_collectibleItems[0]->isTransportLocked());
    }
    for(uint64_t configured:{0ULL,2500000ULL}) {
        CollectibleItem custom(nullptr,3,CollectibleItem::VisualType::DefeatedEnemy,configured);
        custom.init();assert(custom.isTransportLocked()==(configured>0));
        if(configured>0) {custom.update(configured-1);assert(!custom.tryAttachFollower(0));custom.update(1);}
        assert(custom.tryAttachFollower(0));custom.init();
        assert(custom.getAttachedFollowerCount()==0 && custom.isTransportLocked()==(configured>0));
        custom.dispose();assert(custom.isDelivered() && !custom.tryAttachFollower(0));
        custom.update(UINT64_MAX);assert(custom.isDelivered());
    }
    std::cout<<"Defeat delay passed: normal/Wander, 999999/1000000 us boundary, independent timers, zero/custom delay, attachment, reset and delivery.\n";
}

void checkPlayerHealth() {
    WallScene scene;scene.startStage(1);scene.m_chaseEnemies.clear();
    scene.m_enemies.clear();scene.m_bossEnemyHealth.clear();
    auto& p=*scene.m_player;p.setSRT(SRT{});
    assert(p.getHealth()==10 && p.getHealthRatio()==1 && !p.isDead());
    const auto hit=[&](){
        const int previousHealth=p.getHealth(), previousShakes=scene.m_camera.damageShakeStarts;
        scene.updatePlayerContactDamage(
            scene.getPlayerCollisionCapsule(p.getSRT().pos, scene.m_playerCollisionScale),{});
        // 実際に体力が減ったときだけ1回発生し、無敵中・非接触では発生しない。
        assert(scene.m_camera.damageShakeStarts==previousShakes+(p.getHealth()<previousHealth ? 1 : 0));
    };
    scene.m_enemies.push_back(std::make_unique<enemy>(&scene));
    scene.m_enemies[0]->init();scene.m_enemies[0]->setSRT(SRT{});scene.m_bossEnemyHealth.push_back(10);
    const auto followers=scene.getLivingFollowerCount();
    hit();assert(p.getHealth()==8 && p.getHealthRatio()==.8f);
    assert(scene.getLivingFollowerCount()==followers); // 接触しても、フォロワーの攻撃間隔を無視しない。
    hit();assert(p.getHealth()==8);
    p.updateHealth(999999);hit();assert(p.getHealth()==8);
    p.updateHealth(1);hit();assert(p.getHealth()==6);
    p.resetHealth();scene.m_enemies[0]=std::make_unique<WanderEnemy>(&scene);
    scene.m_enemies[0]->init();scene.m_enemies[0]->setSRT(SRT{});hit();assert(p.getHealth()==9);
    p.resetHealth();scene.m_chaseEnemies.push_back(std::make_unique<ChaseEnemy>(&scene,42));
    auto& chase=*scene.m_chaseEnemies[0];chase.init();chase.setSRT(SRT{});
    hit();assert(p.getHealth()==6); // 同じフレームで複数に重なった場合は、最も大きなダメージだけを受ける。
    p.resetHealth();scene.m_bossEnemyHealth[0]=0;
    while(chase.canTouchFollowers())chase.advanceCycle(1000000);
    hit();assert(p.getHealth()==10); // 飛行中と非表示中のチェイス敵は、プレイヤーにダメージを与えない。
    chase.advanceCycle(800000);hit();assert(p.getHealth()==10);
    while(chase.getPhase()==ChaseEnemy::Phase::Hidden)chase.advanceCycle(100000);
    hit();assert(p.getHealth()==10);
    scene.m_chaseEnemies.clear();hit();assert(p.getHealth()==10); // 倒した敵はダメージを与えない。
    scene.m_bossEnemyHealth[0]=8;
    auto pose=scene.m_enemies[0]->getSRT();pose.pos={200,0,0};scene.m_enemies[0]->setSRT(pose);
    hit();assert(p.getHealth()==10); // 接触していなければ、ダメージを受けない。
    pose.pos={0,0,0};scene.m_enemies[0]->setSRT(pose);
    scene.m_carLocalSphere.center.y = 4.377325f;
    const auto target = transformBSphere(scene.m_carLocalSphere, pose);
    const float originalScale = scene.m_playerCollisionScale;
    const float touchingDistance = target.radius + scene.getPlayerFootprint().radius;
    pose.pos={-touchingDistance+0.25f,0,0};p.setSRT(pose);
    const auto besideWall = scene.getPlayerCollisionCapsule(pose.pos, originalScale);
    scene.updatePlayerContactDamage(besideWall, {{{-2,0},PI*.5f,100,2}});
    assert(p.getHealth()==10); // 壁の反対側にあるカプセルへの接触は、壁で遮る。
    pose.pos.x = -touchingDistance-0.5f; p.setSRT(pose);
    hit();assert(p.getHealth()==10);
    scene.m_playerCollisionScale=originalScale*1.5f;
    hit();assert(p.getHealth()==9);
    assert(scene.m_carLocalSphere.radius==11.1733f);
    p.resetHealth();
    p.setSRT(SRT{});
    assert(p.takeContactDamage(1000) && p.isDead() && p.getHealth()==0 && p.getHealthRatio()==0);
    assert(!p.takeContactDamage(1));
    scene.startStage(2,true);assert(scene.m_player->getHealth()==10);
    assert(scene.m_camera.damageShakeStarts==0);
    assert(std::abs(scene.getPlayerFootprint().radius - HumanActor::bodyRadius()*originalScale*1.5f)<.001f);
    assert(!scene.m_player->takeContactDamage(0) && !scene.m_player->takeContactDamage(-1));
    scene.m_player->takeContactDamage(4);scene.onEnter();assert(scene.m_player->getHealth()==10);
    std::cout << "Player health/contact checks passed: 10 HP, damage 2/1/4, immunity, death, resets and follower isolation.\n";
}

void checkPlayerCapsule() {
    using namespace GM31::GE::Collision;
    WallScene scene;
    assert(scene.m_playerModelScale==HumanActor::DEFAULT_MODEL_SCALE &&
        scene.m_playerCollisionScale==HumanActor::DEFAULT_MODEL_SCALE);
    // 幾何形状の比較は固定した倍率で行い、ゲーム側の初期サイズの調整と分離する。
    scene.m_playerModelScale=scene.m_playerCollisionScale=.6f;
    const auto capsule = scene.getPlayerCollisionCapsule({0,0,0}, scene.m_playerCollisionScale);
    const auto larger = scene.getPlayerCollisionCapsule({0,0,0}, .9f);
    assert(capsule.startpoint.y-capsule.radius==0);
    assert(std::abs(capsule.endpoint.y+capsule.radius-scene.m_playerModel.standingHeight()*.6f)<.001f);
    assert(std::abs(larger.radius-capsule.radius*1.5f)<.001f);

    const Sphere atHead{{0,capsule.endpoint.y+capsule.radius-.1f,0},.25f};
    const Sphere aboveHead{{0,capsule.endpoint.y+capsule.radius+.5f,0},.25f};
    assert(touchesPlayerCapsule(capsule,capsule,atHead,{}));
    assert(!touchesPlayerCapsule(capsule,capsule,aboveHead,{}));
    const auto left = scene.getPlayerCollisionCapsule({-10,0,0}, .6f);
    const auto right = scene.getPlayerCollisionCapsule({10,0,0}, .6f);
    assert(!touchesPlayerCapsule(left,left,atHead,{}) && !touchesPlayerCapsule(right,right,atHead,{}));
    assert(touchesPlayerCapsule(left,right,atHead,{}));

    const float headHeight = capsule.endpoint.y;
    std::vector<WallData> walls{{{5,headHeight,0},{0,PI*.5f,0},1,100,.2f}};
    assert(!hasWallCollisionExact(walls,capsule.radius,capsule.startpoint));
    assert(resolvePlayerCollisionScale(walls,larger,.6f,.9f)==.6f);
    assert(resolvePlayerCollisionScale(walls,capsule,.9f,.6f)==.6f);
    assert(resolvePlayerCollisionScale({},larger,.6f,.9f)==.9f);
    std::vector<WallCollision> contacts;
    const auto slide = calculatePlayerWallMove(walls,capsule,{12,0,9},contacts);
    assert(!contacts.empty() && slide.x<5.0f && slide.z>7.0f);
    assert(!hasWallCollisionExact(walls,capsule.radius,capsule.startpoint+slide,
        capsule.endpoint.y-capsule.startpoint.y));

    walls[0].pos.y = capsule.endpoint.y+capsule.radius+2;
    contacts.clear();
    const auto below = calculatePlayerWallMove(walls,capsule,{12,0,0},contacts);
    assert(contacts.empty() && std::abs(below.x-12.0f)<.001f);
    std::cout << "Player capsule: body dimensions, head contact, swept movement, wall slide, clearance and resizing passed.\n";
}

void checkStage0Puzzles() {
    WallScene scene;
    assert(scene.startStage(0));
    assert(scene.m_stageReflection==StageReflection::Original);
    const std::array<Vector3,4> perimeterCenters{{
        {-300,50,500}, {0,50,500}, {250,50,500}, {500,50,150}
    }};
    for (size_t i=0;i<perimeterCenters.size();++i) {
        const auto& boundary=*scene.m_walls[i];
        const auto pose=boundary.getSRT();
        sameXZ(pose.pos,perimeterCenters[i]);
        assert(pose.pos.y==50 && boundary.getheight()==100);
        assert(boundary.getwidth()==(i==3 ? 600 : 200));
        assert(pose.rot.y==(i==3 ? PI*0.5f : 0.0f));
    }

    Vector3 aim;
    assert(intersectStageAimSurface(scene.m_stageSettings,{250,100,120},{0,-1,1},0,aim));
    sameXZ(aim,{250,28,192});
    assert(aim.y==28);
    assert(intersectStageAimSurface(scene.m_stageSettings,{380,100,120},{0,-1,1},0,aim));
    sameXZ(aim,{380,0,220});
    assert(aim.y==0);
    assert(!intersectStageAimSurface(scene.m_stageSettings,{250,100,120},{0,1,1},0,aim));

    assert(scene.m_stageSettings.bridgePuzzles.size()==2);
    for(int id=1;id<=2;++id) {
        assert(scene.m_stageSettings.bridgePuzzles[id-1].id==id);
        assert(scene.m_stageSettings.bridgePuzzles[id-1].bridgeTiles.size()==(id==1 ? 4 : 2));
    }
    assert(scene.m_stageSettings.raisedFloorAreas.size()==3);
    assert(scene.m_stageSettings.breakableWalls.size()==2);
    for (int slot=0;slot<2;++slot)
        assert(getWallDepth(WallScene::BREAKABLE_WALL_FIRST_INDEX+slot,scene.m_stageSettings)==25.0f);
    assert(scene.m_stageSettings.collectibles.size()==4);
    assert(scene.m_stageSettings.fixedWalls.size()==28); // 黒い長方形23個、高台3個、ゲート、石壁
    assert(scene.m_stageSettings.pressureGates.size()==1 &&
        scene.m_stageSettings.pressureGates[0].id==1);
    assert(scene.m_stageSettings.pressureGates[0].requiredFollowers==5);
    const auto& fixedWalls=scene.m_stageSettings.fixedWalls;
    const auto stone=std::find_if(fixedWalls.begin(),fixedWalls.end(),[](const auto& w){return w.stoneTexture;});
    assert(stone!=fixedWalls.end() && std::count_if(fixedWalls.begin(),fixedWalls.end(),[](const auto& w){return w.stoneTexture;})==1);
    const int stoneIndex=WallScene::BOUNDARY_WALL_COUNT+static_cast<int>(stone-fixedWalls.begin());
    const auto& stoneWall=*scene.m_walls[stoneIndex];
    sameXZ(stoneWall.getSRT().pos,{188,0,489});
    assert(stoneWall.getwidth()==76 && stoneWall.getheight()==54 && getWallDepth(stoneIndex,scene.m_stageSettings)==20);
    // マップの凡例：#は固定壁、Hは高台、Sは壊せる壁、Pは板置き場、
    // Bは未完成の橋、Tは感圧ゲートまたはスイッチ。
    const std::array<const char*,20> mapRows = {
        "....................", "....................",
        "..#######...........", "..#GPHHH#...........",
        "..#GGHHH#...........", "..#BB#HH#...........",
        "..#GG#HH############", "..#GGGGGGGGGGGGGGGGG",
        "..#GGGGGGGGGGGGGGGGG", ".##SS####GG#######GG",
        ".#GGGG###SS##....#GG", ".#GGGG##GGGG#....#GG",
        ".#GGGG##GGGG######GG", ".#GGGG##GGGG##HH##GG",
        ".##BB###GGGG##HH##GG", ".##BB####TT###GG##GG",
        ".#GGGG##GGGG#GGGG#GG", ".#GGGGGGGGGGGGGGGGGG",
        ".#GGGGGGGGGGGGGGGGGG", ".#PGGG##GGGT#GGGG###"
    };
    for(int r=0;r<20;++r) for(int c=0;c<20;++c) {
        const float x=-475.0f+c*50.0f;
        const float z=-475.0f+r*50.0f;
        int covering=0;
        for(size_t w=1;w<scene.m_stageSettings.fixedWalls.size();++w) {
            const auto& wall=scene.m_stageSettings.fixedWalls[w];
            bool platform=false;
            for(const auto& raised:scene.m_stageSettings.raisedFloorAreas)
                if(raised.center.x==wall.position.x &&
                   raised.center.z==wall.position.z) platform=true;
            if(platform || wall.stoneTexture) continue;
            assert(wall.height==80.0f);
            if(std::abs(x-wall.position.x)<wall.width*0.5f &&
               std::abs(z-wall.position.z)<wall.depth*0.5f) ++covering;
        }
        assert(covering==(mapRows[r][c]=='#'?1:0));
    }

    // 板の運搬車が、新しく追加した黒い壁を横切らずに橋の岸へ到達し、
    // 自分の板置き場へ帰還できることを確認する。
    std::vector<TransportNavigation::Wall> puzzleWalls;
    for(const auto& fixed:scene.m_stageSettings.fixedWalls)
        puzzleWalls.push_back({{fixed.position.x,fixed.position.z},
            fixed.rotationY,fixed.width,fixed.depth});
    for(const auto& blue:scene.m_stageSettings.bridgePuzzles)
        for(auto [from,to]:std::array<std::pair<Vector3,Vector3>,2>{
            std::pair{blue.boardPilePosition,blue.deliveryPosition},
            std::pair{blue.deliveryPosition,blue.boardPilePosition}}) {
            const auto route=TransportNavigation::Route::plan(
                {from.x,from.z},{to.x,to.z},10.0f,puzzleWalls);
            assert(!route.empty());
        }

    auto inAbyss=[&](float x,float z) {
        return scene.m_stageFloor.isRestricted({x,z});
    };
    // 建設前は、橋タイルの両半分を奈落として扱う。
    assert(inAbyss(-337.5f,287.5f) && inAbyss(-312.5f,287.5f));
    assert(!inAbyss(-375.0f,475.0f) && !inAbyss(-325.0f,320.0f));
    scene.m_bridgeDeliveredBoards[0]=1;
    scene.rebuildStageFloor();
    assert(!inAbyss(-337.5f,287.5f) && inAbyss(-312.5f,287.5f));
    scene.m_bridgeDeliveredBoards[0]=4;
    scene.rebuildStageFloor();
    assert(!inAbyss(-312.5f,262.5f) && inAbyss(-275.0f,275.0f));
    scene.m_bridgeDeliveredBoards[0]=16;
    scene.rebuildStageFloor();
    for(float z:{225.0f,275.0f}) for(float x:{-325.0f,-275.0f})
        assert(!inAbyss(x,z));
    // 橋2は1列分とし、従来の2列目を歩ける南岸にする。
    assert(inAbyss(-325.0f,-225.0f) && inAbyss(-275.0f,-225.0f));
    assert(!inAbyss(-325.0f,-175.0f) && !inAbyss(-275.0f,-175.0f));
    scene.m_bridgeDeliveredBoards[1]=7;
    scene.rebuildStageFloor();
    assert(inAbyss(-312.5f,-237.5f));
    scene.m_bridgeDeliveredBoards[1]=8;
    scene.rebuildStageFloor();
    assert(!inAbyss(-312.5f,-237.5f));
    assert(scene.m_field->sealedFloor==scene.m_stageFloor.texels());

    auto carOnStep=scene.m_followerCars[6]->getSRT();
    carOnStep.pos={250.0f,28.0f,200.0f};
    scene.m_followerCars[6]->setSRT(carOnStep);
    scene.m_followerCarStates[6].isWaitingForRecall=true;
    scene.recall({250.0f,0.0f,250.0f},70.0f,true);
    assert(!scene.m_followerCarStates[6].isWaitingForRecall);
    assert(scene.m_followerCars[6]->getSRT().pos.y==28.0f);

    // 運搬車が倒されたら、予約中の板を元の置き場へ戻す。
    scene.m_bridgeReservedBoards[0]=1;
    scene.m_followerCarStates[0].carryingBoardPuzzleIndex=0;
    scene.removeFollower(0);
    assert(scene.m_bridgeReservedBoards[0]==0 &&
        scene.m_bridgeDeliveredBoards[0]==16);

    const auto& plate=scene.m_stageSettings.pressureGates[0];
    auto& gate=*scene.m_walls[WallScene::BOUNDARY_WALL_COUNT];
    assert(gate.getwidth()==100 && gate.getheight()==80);
    const auto unpressed = scene.getPressureSwitchSurface(0);
    assert(unpressed.center.y >= scene.m_field->GetHeight2(plate.switchPosition));
    assert(unpressed.height - unpressed.center.y > 0 && unpressed.height - unpressed.center.y < 5);
    auto switchWalls = scene.getActiveWalls();
    const auto navigationWalls = scene.transportWallsForTest();
    const auto throwCar = [&](size_t index, Vector3 offset, Vector3 move) {
        auto pose = scene.m_followerCars[index]->getSRT();
        pose.pos = Vector3(plate.switchPosition.x, unpressed.height, plate.switchPosition.z) + offset;
        pose.rot.x = pose.rot.z = 0.25f;
        scene.m_followerCars[index]->setSRT(pose);
        scene.m_followerCarStates[index].isThrown = true;
        scene.stepThrowLanding(index, move, switchWalls, navigationWalls);
    };
    // このフレームの途中で、スイッチを通り越す前に車が上面を横切る。
    throwCar(1, {-30,8,0}, {60,-16,0});
    const auto landed = scene.m_followerCars[1]->getSRT();
    sameXZ(landed.pos,plate.switchPosition);
    assert(landed.pos.y==unpressed.height && landed.rot.x==0 && landed.rot.z==0);
    assert(!scene.m_followerCarStates[1].isThrown && scene.m_followerCarStates[1].isWaitingForRecall);
    throwCar(6, {-26,5,0}, {0,-12,0});
    assert(scene.m_followerCars[6]->getSRT().pos.y==0);
    throwCar(7, {0,10,0}, {0,-5,0});
    assert(scene.m_followerCarStates[7].isThrown && scene.m_followerCars[7]->getSRT().pos.y>unpressed.height);
    scene.updatePressureGates();
    assert(scene.m_pressureGateCounts[0]==1 && scene.m_followerCarStates[6].attachedPressureGateIndex<0);
    assert(scene.m_followerCars[1]->getSRT().pos.y==unpressed.height);
    for(int i=2;i<=5;++i) {
        auto pose=scene.m_followerCars[i]->getSRT();
        pose.pos=plate.switchPosition+Vector3((i-1)*5.0f,0,0);
        scene.m_followerCars[i]->setSRT(pose);
        scene.m_followerCarStates[i].isWaitingForRecall=true;
    }
    scene.updatePressureGates();
    assert(scene.m_pressureGateCounts[0]==5);
    const auto pressed = scene.getPressureSwitchSurface(0);
    assert(pressed.center.y==unpressed.center.y && pressed.height<unpressed.height);
    for(int i=1;i<=5;++i) {
        assert(scene.m_followerCarStates[i].attachedPressureGateIndex==0 &&
            !scene.m_followerCarStates[i].isWaitingForRecall);
        assert(scene.m_followerCars[i]->getSRT().pos.y==pressed.height);
    }
    assert(!scene.canThrowFollower(1)); // 接続中で、隊列には参加していない。
    assert(gate.getwidth()==0 && gate.getheight()==0);
    scene.updatePressureGates();
    assert(scene.m_pressureGateCounts[0]==5); // 呼び戻されておらず、接続を維持している。
    scene.recall(plate.switchPosition,1,true);
    assert(scene.m_followerCarStates[1].attachedPressureGateIndex<0);
    assert(scene.m_followerCars[1]->getSRT().pos.y==pressed.height);
    scene.updatePressureGates();
    assert(scene.m_pressureGateCounts[0]==4);
    assert(gate.getwidth()==100 && gate.getheight()==80);
    for(int i=1;i<=5;++i) assert(scene.m_followerCars[i]->getSRT().pos.y==unpressed.height);
    std::cout<<"Stage 0 puzzle passed: exact black wall tiles, bridge quarters, cargo and switch attachments.\\n";
}

// 敵の初期化・終了処理のテストでは、専用の空のステージ0を使う。
void startBreathTestStage(WallScene& scene) {
    struct BreathTestStage : Stage {
        StageSettings settings{};
        BreathTestStage() {
            settings.number=0;
            settings.playerStartPosition={0,0,0};
            settings.exitPosition={0,0,0};
            settings.breathEnemies={{{120,0,0}}};
        }
        const StageSettings& getSettings() const override {return settings;}
    };
    scene.initializeStage(std::make_unique<BreathTestStage>());
}

void checkWaterEscapeLifecycle() {
    assert(player::getFollowerEscapeSpeedMultiplier()==1.5f);
    WallScene scene;startBreathTestStage(scene);
    assert(scene.getLivingFollowerCount()==20);
    assert(scene.m_enemies[0]->settings().maxHealth==enemy::getSettings().maxHealth);
    assert(scene.m_enemies[0]->settings().scale==enemy::getSettings().scale);
    assert(scene.m_enemies[0]->movementDistance(16667)==enemy::getChaseMoveDistance(16667));
    assert(std::string(scene.m_enemies[0]->meshId())=="breath_frog.obj");
    const auto deathDelay = BreathEnemy::getFollowerDeathDelayMicroseconds();
    assert(deathDelay > 1);
    // ほかの運搬車を失ったり、車が直ちに消滅したりせずに、すべての接続を解除する。
    auto item=std::make_unique<CollectibleItem>(&scene,2);item->init();
    assert(item->tryAttachFollower(0) && item->tryAttachFollower(1));
    scene.m_collectibleItems.push_back(std::move(item));
    scene.m_followerCarStates[0].attachedCollectibleIndex=0;
    scene.m_followerCarStates[2].attachedEnemyIndex=0;
    scene.m_followerCarStates[3].attachedBreakableWallSlot=0;
    scene.m_followerCarStates[4].isThrown=true;
    for(size_t i:{0,2,3,4}) {
        scene.m_followerCarStates[i].attackElapsedMicroseconds=699999;
        scene.startFollowerEscape(i);
        const auto& state=scene.m_followerCarStates[i];
        assert(state.isFleeing && !state.isThrown && !state.isWaitingForRecall);
        assert(state.attachedCollectibleIndex==-1 && state.attachedEnemyIndex==-1 && state.attachedBreakableWallSlot==-1);
        assert(state.attackElapsedMicroseconds==0 && state.fleeRemainingMicroseconds==deathDelay);
        assert(std::abs(std::hypot(state.fleeDirection.x,state.fleeDirection.z)-1)<.001f);
    }
    assert(scene.getLivingFollowerCount()==20 && scene.m_deliveryRewardNotice.followers()==0);
    assert(scene.m_collectibleItems[0]->getAttachedFollowerCount()==1);
    // 赤い円の自動呼び戻しと繰り返しの被水では、消滅を解除または延期できない。
    scene.recall(scene.m_followerCars[0]->getSRT().pos,1000,false);
    assert(scene.m_followerCarStates[0].isFleeing);
    const auto firstStep = deathDelay / 2 - 1;
    scene.advanceFollowerEscapeTimers(firstStep);
    scene.startFollowerEscape(0);
    assert(scene.m_followerCarStates[0].fleeRemainingMicroseconds==deathDelay-firstStep);
    scene.startFollowerEscape(5); // 最初に命中した時刻が異なるため、消滅までの時間も独立する。
    scene.advanceFollowerEscapeTimers(deathDelay-firstStep-1);
    assert(scene.getLivingFollowerCount()==20);
    scene.advanceFollowerEscapeTimers(1);
    assert(scene.getLivingFollowerCount()==16 && scene.m_followerCars[5]);
    assert(scene.m_deliveryRewardNotice.isFollowerLoss() && scene.m_deliveryRewardNotice.followers()==4);
    scene.advanceFollowerEscapeTimers(firstStep);assert(scene.getLivingFollowerCount()==15);

    // 青い円は車体の端でも救助判定を行い、期限の直前でも救助できる。
    WallScene rescued;startBreathTestStage(rescued);rescued.startFollowerEscape(0);
    rescued.advanceFollowerEscapeTimers(deathDelay-1);
    rescued.m_carLocalSphere.center={2,0,-3}; // モデルの原点は、車の中心と一致するとは限らない。
    const auto car = transformBSphere(rescued.m_carLocalSphere,rescued.m_followerCars[0]->getSRT());
    rescued.recall(car.center,1000,false);
    assert(rescued.m_followerCarStates[0].isFleeing &&
        rescued.m_followerCarStates[0].fleeRemainingMicroseconds==1);
    const float blueRadius=10;
    rescued.recall(car.center+Vector3(car.radius+blueRadius+.01f,0,0),blueRadius,true);
    assert(rescued.m_followerCarStates[0].isFleeing); // 車体全体が青い円の外側にある。
    rescued.recall(car.center+Vector3(car.radius+blueRadius-.01f,0,0),blueRadius,true);
    const auto& saved = rescued.m_followerCarStates[0];
    assert(!saved.isFleeing && saved.fleeRemainingMicroseconds==0);
    assert(saved.fleeDirection.x==0 && saved.fleeDirection.z==0);
    assert(!saved.isWaitingForRecall && !saved.isThrown);
    assert(saved.attachedCollectibleIndex==-1 && saved.attachedEnemyIndex==-1 && saved.attachedBreakableWallSlot==-1);
    rescued.advanceFollowerEscapeTimers(deathDelay+1);
    assert(rescued.getLivingFollowerCount()==20 && rescued.m_followerCars[0]);
    assert(rescued.m_deliveryRewardNotice.followers()==0);
    // 救助後に再び命中すると、前の計測とは独立して、設定時間から新しく計測する。
    rescued.startFollowerEscape(0);
    assert(rescued.m_followerCarStates[0].fleeRemainingMicroseconds==deathDelay);
    rescued.advanceFollowerEscapeTimers(deathDelay-1);assert(rescued.m_followerCars[0]);
    rescued.advanceFollowerEscapeTimers(1);assert(!rescued.m_followerCars[0]);
    startBreathTestStage(scene);assert(scene.getLivingFollowerCount()==20);
    for(const auto& state:scene.m_followerCarStates) assert(!state.isFleeing && state.fleeRemainingMicroseconds==0);
    // 手に持った車に水が当たったら、手の位置で車を解放する。
    scene.m_throwingFollowerIndex = 0;
    scene.m_heldFollowerPosition = {25,35,-30};
    scene.startFollowerEscape(0);
    assert(scene.m_followerCarStates[0].isFleeing);
    const auto dropped = scene.m_followerCars[0]->getSRT().pos;
    sameXZ(dropped, scene.m_heldFollowerPosition);
    assert(dropped.y == scene.m_field->GetHeight2(dropped));
    scene.m_hasQueuedThrow = true;
    startBreathTestStage(scene);
    assert(scene.m_throwingFollowerIndex == -1 && !scene.m_hasQueuedThrow);
    scene.damageEnemy(0,1000);
    assert(scene.m_collectibleItems.back()->getRequiredFollowerCount()==7);
    assert(std::string(scene.m_collectibleItems.back()->getDefeatedEnemyMeshId())=="breath_frog.obj");
    assert(scene.m_collectibleItems.back()->isTransportLocked());
    std::cout<<"BreathEnemy scene integration: Stage0 spawn, seven carriers, frog corpse, detach, timed death, blue-circle rescue, HUD loss and resets passed.\n";
}

void checkTreasureGroups(int floor, const std::vector<Vector3>& spots) {
    std::mt19937 rng(42);
    std::set<std::string> orders;
    size_t permutations=1;
    for(size_t i=2;i<=spots.size();++i) permutations*=i;
    for(size_t n=0;n<permutations*24 && orders.size()<permutations;++n) {
        auto spawns=makeTreasureSpawns(floor,spots,rng);
        assert(spawns.size()==spots.size()+(floor<=4?1:0));
        std::string order;
        for(const auto& spawn:spawns) {
            const auto& t=*spawn.settings;
            order+=t.mesh;
            if(n>0) continue; // 接続間隔は各モデルにつき一度確認する。
            CollectibleItem item(nullptr,t);
            item.init();
            auto pose=item.getSRT();
            pose.scale={t.scale,t.scale,t.scale};
            pose.rot.y=1.57079633f;
            item.setSRT(pose);
            for(int k=0;k<2*t.weight;++k) {
                assert(item.tryAttachFollower(k));
                assert(item.isTransporting()==(k+1>=t.weight));
                if(std::string(t.mesh)=="watermelon.glb") {
                    assert(t.scale==78.f && t.weight==20);
                    const float inner=t.halfWidth*t.scale+t.antGap;
                    const float offset=item.getOuterRingOffset();
                    assert((offset>0.f)==(k>=30));
                    for(int i=0;i<=k;++i) {
                        const float radius=lengthXZ(item.getAttachmentPosition(i,0)-pose.pos);
                        assert(std::abs(radius-inner-(i>=30?offset:0.f))<.001f);
                    }
                }
                if(floor>=3) for(int a=0;a<=k;++a) for(int b=0;b<a;++b) {
                    auto diff=item.getAttachmentPosition(a,0)-item.getAttachmentPosition(b,0);
                    assert(lengthXZ(diff)>2*11.1733f*FollowerCar::getSettings().followerScale);
                }
            }
            assert(!item.tryAttachFollower(99));
            auto pos=item.getAttachmentPosition(0,0);
            assert(std::abs(pos.x)<.001f && std::abs(pos.z+t.halfWidth*t.scale+t.antGap)<.001f);
        }
        orders.insert(order);
    }
    assert(orders.size()==permutations);
}

void checkBridgeCompletionReturn() {
    for (int floor : {0, 4, 5})
      for (int puzzleIndex=0;puzzleIndex<(floor==0 ? 2 : 3);++puzzleIndex) {
        WallScene scene;
        assert(scene.startStage(floor));
        scene.m_carLocalSphere={{},10.0f};
        scene.drawStageGrass();
        const int grassBuilds=GrassBatch::builds;
        const auto bridge=scene.m_stageSettings.bridgePuzzles[puzzleIndex];
        const int total=int(bridge.bridgeTiles.size())*bridge.boardsPerTile;
        scene.m_bridgeDeliveredBoards[puzzleIndex]=total-3;
        scene.m_bridgeReservedBoards[puzzleIndex]=3;
        scene.rebuildStageFloor(false);
        for (size_t i=0;i<4;++i) {
            auto pose=scene.m_followerCars[i]->getSRT();
            pose.pos=bridge.deliveryPosition;
            scene.m_followerCars[i]->setSRT(pose);
            auto& state=scene.m_followerCarStates[i];
            state.isWaitingForRecall=false;
            if(i<3) state.carryingBoardPuzzleIndex=puzzleIndex;
            else state.returningBoardPuzzleIndex=puzzleIndex;
        }
        const int updates=scene.m_field->maskUpdates;
        scene.stepBridgeFollowers();
        assert(scene.m_bridgeDeliveredBoards[puzzleIndex]==total && scene.m_bridgeReservedBoards[puzzleIndex]==0);
        assert(scene.m_field->maskUpdates==updates+1);
        scene.drawStageGrass();
        assert(GrassBatch::builds==grassBuilds);
        for(size_t i=0;i<4;++i) {
            const auto& state=scene.m_followerCarStates[i];
            assert(state.carryingBoardPuzzleIndex==-1 && state.returningBoardPuzzleIndex==puzzleIndex);
            assert(!state.isWaitingForRecall);
        }
        bool arrived=false;
        for(int frame=0;frame<10000;++frame) {
            scene.stepBridgeFollowers();
            arrived=true;
            for(size_t i=0;i<4;++i) {
                assert(scene.m_followerCars[i]);
                arrived &= scene.m_followerCarStates[i].isWaitingForRecall;
            }
            if(arrived) break;
        }
        assert(arrived);
        for(size_t i=0;i<4;++i) {
            assert(scene.m_followerCarStates[i].returningBoardPuzzleIndex==-1);
            assert(lengthXZ(scene.m_followerCars[i]->getSRT().pos-bridge.boardPilePosition)<=10.01f);
        }
        scene.stepBridgeFollowers();
        assert(scene.m_field->maskUpdates==updates+1);
        scene.drawStageGrass();
        assert(GrassBatch::builds==grassBuilds);
    }
    std::cout<<"Bridge completion passed: grouped floor update, cached grass, final carrier and returning workers return to their pile on stages 0, 4 and 5.\n";
}

int main() {
    checkBridgeCompletionReturn();
    checkTreasureGroups(2,Stage2().getSettings().collectibles);
    checkTreasureGroups(3,Stage3().getSettings().collectibles);
    checkTreasureGroups(4,Stage4().getSettings().collectibles);
    checkTreasureGroups(5,Stage5().getSettings().collectibles);
    checkTreasureGroups(6,Stage6().getSettings().collectibles);
    // 実際の草配置処理を全ステージ・複数の乱数シードで実行し、生成とキャッシュ更新を確認する。
    for (int seed=0;seed<4;++seed) {
        WallScene scene;
        for (int stage=0;stage<=6;++stage) {
            if (stage>0) scene.m_stageRandom.seed(seed);
            assert(scene.startStage(stage));
            const int before=GrassBatch::builds;
            scene.drawStageGrass();
            assert(GrassBatch::builds==before+1 && scene.m_grass);
            const auto first=scene.m_grass->plants;
            assert(!first.empty());
            const auto flowers=std::count_if(first.begin(),first.end(),[](const auto& p) {
                return p.kind==GrassPlacement::Kind::WhiteFlower;
            });
            assert(size_t(flowers)==size_t(std::round(first.size()*GrassPlacement::WHITE_FLOWER_RATIO)));
            const auto walls=scene.getActiveWalls();
            for (const auto& p : first) {
                for (float dx : {-GrassPlacement::CLEARANCE,0.0f,GrassPlacement::CLEARANCE})
                    for (float dz : {-GrassPlacement::CLEARANCE,0.0f,GrassPlacement::CLEARANCE})
                        assert(!scene.m_stageFloor.isRestricted({p.x+dx,p.z+dz}));
                assert(!hasWallCollisionExact(walls,GrassPlacement::CLEARANCE,{p.x,0,p.z}));
                assert(p.height>=GrassPlacement::GRASS_MIN_HEIGHT && p.height<=GrassPlacement::GRASS_MAX_HEIGHT);
            }
            scene.drawStageGrass();
            assert(GrassBatch::builds==before+1);
            scene.rebuildStageFloor();
            scene.drawStageGrass();
            assert(GrassBatch::builds==before+2 && scene.m_grass->plants.size()==first.size());
            std::cout<<"Grass/flower stage "<<stage<<" seed "<<seed<<": "
                <<first.size()-flowers<<" grass + "<<flowers<<" white flowers\n";
        }
    }
    checkSealedFloorAndCasualties();
    checkStage0Puzzles();
    checkFollowerDisband();
    checkDisbandRecallRange();
    checkBreakableWallConnections();
    checkPlayerCapsule();
    // 実際の壁の参照処理は、初期化後の高さを使い、破壊済みの壁を除外する。
    {
        WallScene scene;
        Camera::settings.startTopDown=false;
        assert(scene.startStage(1));
        Camera::settings.startTopDown=true;
        auto& camera=scene.m_camera;
        const size_t expected=scene.m_stageSettings.fixedWalls.size()+1;
        assert(camera.snap && camera.delta==0 && camera.walls.size()==expected);
        const auto& firstWall=scene.m_stageSettings.fixedWalls.front();
        assert(camera.walls.front().height==firstWall.height && camera.walls.front().depth==firstWall.depth);
        const auto initialGate=camera.walls.back();
        assert(initialGate.depth==scene.m_stageSettings.breakableWalls[0].depth);
        scene.damageBreakableWall(0,10);
        scene.updateGameplayCamera(16667);
        assert(!camera.snap && camera.delta==16667 && camera.walls.size()==expected);
        assert(camera.walls.back().height<initialGate.height && camera.walls.back().center.y<initialGate.center.y);
        scene.damageBreakableWall(0,100);
        scene.updateGameplayCamera(16667);
        assert(camera.walls.size()==expected-1);
        scene.m_isTopDownCamera=true;scene.updateGameplayCamera(16667);
        assert(camera.walls.size()==expected-1);
        assert(scene.startStage(0));scene.m_isTopDownCamera=false;scene.updateGameplayCamera(16667);
        assert(camera.walls.size()==WallScene::BOUNDARY_WALL_COUNT+
            scene.m_stageSettings.fixedWalls.size()+scene.m_stageSettings.breakableWalls.size());
    }

    // すべての階と乱数シードで実際の初期化をやり直し、階に入った時点の状態を保持する。
    for(int floor=0;floor<=WallScene::FINAL_STAGE_NUMBER;++floor) for(int seed=0;seed<4;++seed) {
        WallScene retry;retry.m_stageRandom.seed(seed);assert(retry.startStage(floor));
        const auto& dome = retry.m_stageSettings.playerShadowDomePosition;
        const auto& authored = retry.m_stage->getSettings();
        assert(dome && authored.playerShadowDomePosition);
        const auto placed = *authored.playerShadowDomePosition;
        sameXZ(*dome, reflectStagePosition(placed, retry.m_stageReflection));
        assert(dome->y == placed.y && dome->y > retry.m_playerRespawnPosition.y);
        assert(retry.m_stageSettings.playerShadowDomeIntensity == authored.playerShadowDomeIntensity);
        assert(authored.playerShadowDomeIntensity > 0.0f);
        retry.m_stageStartingFollowerCount=31;retry.m_stageStartingFollowersAdded=11;
        retry.m_totalFollowersAdded=18;retry.m_isPaused=true;
        retry.m_followerCars[0].reset();
        const auto position=retry.m_playerRespawnPosition;
        const auto random=retry.m_stageRandom;
        std::vector<std::string> meshes;
        for(const auto& item:retry.m_collectibleItems) meshes.push_back(item->meshId());
        retry.restartCurrentStage();
        assert(meshes.size()==retry.m_collectibleItems.size());
        for(size_t i=0;i<meshes.size();++i) assert(meshes[i]==retry.m_collectibleItems[i]->meshId());
        assert(retry.m_stageNumber==floor && !retry.m_isPaused);
        assert(retry.m_stageReflection==StageReflection::Original && retry.m_stageRandom==random);
        sameXZ(position,retry.m_playerRespawnPosition);
        assert(retry.getLivingFollowerCount()==(floor==0?20:31));
        assert(retry.m_totalFollowersAdded==11);
        assert(retry.m_floorIntro.isActive()==(floor!=0));
        checkOriginalInitialization(retry);
    }

    checkWaterEscapeLifecycle();
    // 多数のオブジェクトがある階から、ステージ0の仕掛けを含む全配置を初期化する。
    for (int previous=1;previous<=WallScene::FINAL_STAGE_NUMBER;++previous) {
        WallScene test;test.startStage(previous);
        auto& overlays = test.m_debugOverlays;
        overlays.followers.objects.resize(1);
        overlays.followers.objects[0].collision = true;
        overlays.enemies.defaults.attack = true;
        test.m_longRecallRadius = 105.0f;
        assert(test.startStage(0));
        assert(dynamic_cast<Stage0*>(test.m_stage.get()));
        assert(test.m_stageNumber==0);
        assert(test.m_enemies.empty() && test.m_chaseEnemies.empty());
        assert(test.m_collectibleItems.size()==4 && test.m_totalCollectibleItemCount==4);
        assert(test.m_stageSettings.bridgePuzzles.size()==2 &&
               test.m_stageSettings.pressureGates.size()==1);
        assert(test.m_abyssTransportWalls.size()>0);
        assert(test.getLivingFollowerCount()==20 && test.m_followerCarStates.size()==20);
        assert(!test.m_floorIntro.isActive() && !test.m_isRecallAiming);
        assert(test.m_longRecallRadius == 0.0f);
        assert(!overlays.followers.forIndex(0).collision && overlays.enemies.forIndex(0).attack);
        sameXZ(test.m_playerRespawnPosition,{250,0,400});
        test.m_followerCars[0].reset();assert(test.startStage(0,true));
        assert(test.getLivingFollowerCount()==20);
        sameXZ(test.m_player->getSRT().pos,{250,0,400});
        assert(test.m_stageSettings.fixedWalls.size()==28); // 拠点の石壁も含む。
        for(size_t i=0;i<test.m_walls.size();++i) {
            const bool active = i<WallScene::BOUNDARY_WALL_COUNT+test.m_stageSettings.fixedWalls.size() ||
                (i>=WallScene::BREAKABLE_WALL_FIRST_INDEX &&
                 i<WallScene::BREAKABLE_WALL_FIRST_INDEX+test.m_stageSettings.breakableWalls.size());
            if(active) assert(test.m_walls[i]->getwidth()>0 && test.m_walls[i]->getheight()>0);
            else assert(test.m_walls[i]->getwidth()==0 && test.m_walls[i]->getheight()==0);
        }
        assert(test.startStage(previous));
        assert(test.getLivingFollowerCount()==20 && test.m_floorIntro.isActive());
        assert(static_cast<bool>(test.m_walls[0])==(previous!=1 && previous!=3));
    }
    checkDefeatTransportDelay();
    checkFutureLayout();
    checkStage3Map();
    checkStage4Map();
    checkReorderedPuzzles();
    checkPlayerHealth();
    checkDefeatParticles();
    WallScene scene;
    for (int cycle=0; cycle<4; ++cycle) {
        scene.m_stageRandom.seed(cycle);scene.onEnter();
        checkOriginalInitialization(scene);
        assert(scene.m_stageNumber == 1 && scene.m_floorIntro.isActive());
        assert(dynamic_cast<Stage1*>(scene.m_stage.get()));
        assert(scene.getLivingFollowerCount() == 20 && scene.m_totalCollectibleItemCount == 4);
        checkPosition(scene,scene.m_playerRespawnPosition,{-200,0,250});
        checkPosition(scene,scene.m_stageExitPosition,{150,0,-250});
        assert(scene.m_enemies.size() == 1 && scene.m_chaseEnemies.empty());
        checkPosition(scene,scene.m_enemies[0]->getSRT().pos,{150,0,-50});
        checkPosition(scene,scene.m_stageSettings.collectibles[0],{150,0,250});
        assert(scene.m_bossEnemyHealth[0] == enemy::getSettings().maxHealth);
        int solid=0, gates=0;
        for (int i=WallScene::BOUNDARY_WALL_COUNT; i<WallScene::WALLNUM; ++i) {
            const auto& w=*scene.m_walls[i];
            if (w.getwidth() <= 0 || w.getheight() <= 0) {
                assert(getWallDepth(i,scene.m_stageSettings) == 0);
                const int slot=getBreakableWallSlot(i);
                if (slot>=0) assert(scene.m_breakableWallHealth[slot] == 0);
                continue;
            }
            if (getBreakableWallSlot(i)<0) { ++solid; assert(getWallDepth(i,scene.m_stageSettings)==50); }
            else { ++gates; assert(getWallDepth(i,scene.m_stageSettings)==25); }
        }
        assert(solid==12 && gates==1);
        scene.m_followerCars[2].reset();
        scene.m_followerCars[11].reset();
        scene.m_stageRandom.seed(cycle);assert(scene.startStage(2,true));
        checkOriginalInitialization(scene);
        assert(dynamic_cast<Stage2*>(scene.m_stage.get()));
        assert(scene.m_stageNumber==2 && scene.m_totalCollectibleItemCount==5);
        assert(scene.m_enemies.empty() && scene.m_collectibleItems.size()==5 && scene.m_chaseEnemies.size()==1);
        checkPosition(scene,scene.m_chaseEnemies[0]->getSRT().pos,{450,0,-50});
        assert(scene.getLivingFollowerCount()==18 && scene.m_gameTimer.getRemainingMilliseconds()==300000);
        checkPosition(scene,scene.m_playerRespawnPosition,{0,0,400});
        checkPosition(scene,scene.m_stageExitPosition,{0,0,-450});
        const auto& stage2=scene.m_stageSettings;
        assert(stage2.fixedWalls.size()==24 && stage2.breakableWalls.size()==9 && stage2.wanderRoutes.empty());
        checkRespawnMarks(scene,{{450,0,-50},{-100,0,-300},{-450,0,150}});
        for(const auto& wall:stage2.breakableWalls) assert(wall.depth==25 && wall.durability==30);
        for(const auto& state:scene.m_followerCarStates) assert(state.hasDamagedBossThisThrow.empty());
        scene.m_stageRandom.seed(cycle);assert(scene.startStage(5,true));
        checkOriginalInitialization(scene);
        assert(dynamic_cast<Stage5*>(scene.m_stage.get()));
        assert(scene.m_stageNumber==5 && scene.m_totalCollectibleItemCount==12);
        assert(scene.m_enemies.size()==6 && scene.m_collectibleItems.size()==6 && scene.m_chaseEnemies.size()==1);
        assert(scene.getLivingFollowerCount()==18 && scene.m_gameTimer.getRemainingMilliseconds()==300000);
        checkPosition(scene,scene.m_playerRespawnPosition,{0,0,50});
        checkPosition(scene,scene.m_stageExitPosition,{-50,0,-450});
        const auto& stage5 = scene.m_stageSettings;
        assert(stage5.fixedWalls.size()==26 && stage5.breakableWalls.size()==6);
        checkRespawnMarks(scene,{{450,0,450},{-450,0,-350},{450,0,-50},{-450,0,450}});
        for (size_t i=0;i<stage5.breakableWalls.size();++i) {
            assert(stage5.breakableWalls[i].depth==25 && scene.m_breakableWallHealth[i]==stage5.breakableWalls[i].durability);
        }
        for (const auto& follower : scene.m_followerCarStates) assert(follower.hasDamagedBossThisThrow.size()==6);
        for (size_t i=0; i<scene.m_enemies.size(); ++i) {
            const auto* wander=dynamic_cast<WanderEnemy*>(scene.m_enemies[i].get());
            assert((wander!=nullptr)==(i>=2 && i<4));
            assert(scene.m_bossEnemyHealth[i]==scene.m_enemies[i]->settings().maxHealth);
        }
        checkPosition(scene,scene.m_enemies[2]->getSRT().pos,{350,0,-350});
        checkPosition(scene,scene.m_enemies[3]->getSRT().pos,{-400,0,50});
        scene.damageEnemy(2,scene.m_enemies[2]->settings().maxHealth-1); assert(scene.m_bossEnemyHealth[2]==1);
        scene.damageEnemy(2,.5f); scene.damageEnemy(2,.5f);
        assert(scene.m_collectibleItems.back()->getRequiredFollowerCount()==3);
        assert(scene.m_totalCollectibleItemCount==12 && scene.m_collectibleItems.size()==7);
        scene.damageEnemy(2,10); assert(scene.m_collectibleItems.size()==7);
        scene.m_followerCars[3].reset();
        scene.m_stageRandom.seed(cycle);assert(scene.startStage(6,true));
        checkOriginalInitialization(scene);
        assert(dynamic_cast<Stage6*>(scene.m_stage.get()));
        assert(scene.getLivingFollowerCount()==17 && scene.m_followerCars.size()==17);
        assert(scene.m_stageNumber==6 && scene.m_totalCollectibleItemCount==12);
        assert(scene.m_enemies.size()==5 && scene.m_bossEnemyHealth.size()==5);
        assert(scene.m_chaseEnemies.size()==ChaseEnemy::getSpawnPositions().size());
        assert(!scene.m_chaseEnemies.empty());
        checkPosition(scene,scene.m_chaseEnemies[0]->getSRT().pos,{-300,0,450});
        checkRespawnMarks(scene,{{-300,0,450},{300,0,400},{100,0,250},{100,0,100},{300,0,-450}});
        for (size_t i=0;i<scene.m_enemies.size();++i) {
            const auto* wander=dynamic_cast<WanderEnemy*>(scene.m_enemies[i].get());
            assert((wander!=nullptr)==(i>=2 && i<4));
            assert(scene.m_bossEnemyHealth[i]==scene.m_enemies[i]->settings().maxHealth);
        }
        checkPosition(scene,scene.m_enemies[2]->getSRT().pos,{-250,0,350});
        checkPosition(scene,scene.m_enemies[3]->getSRT().pos,{250,0,200});
        checkPosition(scene,scene.m_enemies[4]->getSRT().pos,{-150,0,450});
        checkPosition(scene,scene.m_playerRespawnPosition,{-250,0,-250});
        checkPosition(scene,scene.m_stageExitPosition,{450,0,-450});
        assert(scene.m_gameTimer.getRemainingMilliseconds()==300000);
        for (int i=WallScene::BOUNDARY_WALL_COUNT;i<WallScene::WALLNUM;++i) {
            const bool active=static_cast<size_t>(i)<WallScene::BOUNDARY_WALL_COUNT+scene.m_stageSettings.fixedWalls.size() ||
                (i>=WallScene::BREAKABLE_WALL_FIRST_INDEX &&
                 static_cast<size_t>(i)<WallScene::BREAKABLE_WALL_FIRST_INDEX+scene.m_stageSettings.breakableWalls.size());
            assert((scene.m_walls[i]->getheight()>0 && scene.m_walls[i]->getwidth()>0)==active);
        }
        scene.m_followerCars[1].reset();
        scene.m_stageRandom.seed(cycle);assert(scene.startStage(3,true));
        checkOriginalInitialization(scene);
        assert(dynamic_cast<Stage3*>(scene.m_stage.get()));
        assert(scene.m_stageNumber==3 && scene.m_totalCollectibleItemCount==11);
        assert(scene.getLivingFollowerCount()==16 && scene.m_gameTimer.getRemainingMilliseconds()==300000);
        assert(scene.m_enemies.size()==6 && scene.m_collectibleItems.size()==5 && scene.m_chaseEnemies.size()==1);
        assert(scene.m_stageSettings.fixedWalls.size()==18 && scene.m_stageSettings.breakableWalls.size()==7);
        checkPosition(scene,scene.m_playerRespawnPosition,{0,0,0});
        checkPosition(scene,scene.m_stageExitPosition,{-350,0,-450});
        checkRespawnMarks(scene,{{-100,0,-350},{350,0,-250},{-350,0,250}});
        for(const auto& wall:scene.m_stageSettings.breakableWalls) assert(wall.depth==25 && wall.durability==30);
        const std::vector<Vector3> breathSpawns{{200,0,-200},{-200,0,-50},{350,0,50},{-100,0,350}};
        const std::vector<std::vector<Vector3>> arrows{
            {{100,0,-200},{200,0,-100}}, {{-200,0,-150}}, {{350,0,-50}}, {{-200,0,350},{0,0,350}}
        };
        std::vector<TransportNavigation::Wall> patrolWalls;
        for(const auto& wall:scene.getActiveWalls()) patrolWalls.push_back(wallFootprint(wall));
        // ゴール円を塞がず、開口部全幅の場外への移動を固定壁で遮る（複数の乱数シード）。
        const auto exit=scene.m_stageExitPosition;
        const TransportNavigation::Point goal{exit.x,exit.z};
        assert(TransportNavigation::isClear(goal,goal,scene.m_stageExitRadius,patrolWalls));
        for(int x=-399;x<=-301;++x) {
            const auto inside=expectedPosition(scene,{static_cast<float>(x),0,-475});
            const auto outside=expectedPosition(scene,{static_cast<float>(x),0,-501});
            assert(!TransportNavigation::isClear({inside.x,inside.z},
                {outside.x,outside.z},0,patrolWalls));
        }
        for(size_t i=0;i<scene.m_enemies.size();++i) {
            const auto* breath=dynamic_cast<BreathEnemy*>(scene.m_enemies[i].get());
            assert((breath!=nullptr)==(i>=2));
            assert(scene.m_bossEnemyHealth[i]==scene.m_enemies[i]->settings().maxHealth);
            if(breath) {
                checkPosition(scene,breath->getSRT().pos,breathSpawns[i-2]);
                assert(breath->settings().defeatedCollectibleRequiredFollowerCount==7);
                const auto reach = [&](Vector3 originalGoal) {
                    const Vector3 goal = expectedPosition(scene, originalGoal);
                    for(int frame=0;frame<200;++frame) {
                        const auto before = transformBSphere(scene.m_carLocalSphere,breath->getSRT());
                        scene.moveEnemy(i,16667,patrolWalls);
                        const auto after = transformBSphere(scene.m_carLocalSphere,breath->getSRT());
                        assert(TransportNavigation::isClear({before.center.x,before.center.z},
                            {after.center.x,after.center.z},before.radius,patrolWalls));
                        if(lengthXZ(breath->getSRT().pos-goal)<.02f) return;
                    }
                    assert(false && "BreathEnemy did not reach its patrol waypoint");
                };
                for(int lap=0;lap<2;++lap) {
                    for(const auto& arrow:arrows[i-2]) {
                        reach(arrow);
                        reach(breathSpawns[i-2]);
                    }
                }
            }
        }
        // 敵6体をすべて倒すと収集物が6個増えるが、総数の11個は変わらない。
        for(size_t i=0;i<scene.m_enemies.size();++i) scene.damageEnemy(i,1000);
        assert(scene.m_collectibleItems.size()==11 && scene.m_totalCollectibleItemCount==11);
        for(size_t i=7;i<11;++i) {
            assert(scene.m_collectibleItems[i]->getRequiredFollowerCount()==7);
            assert(std::string(scene.m_collectibleItems[i]->getDefeatedEnemyMeshId())=="breath_frog.obj");
            assert(scene.m_collectibleItems[i]->isTransportLocked());
        }
    }
    // 1フレームでジャンプが完了する場合も含め、離陸時にすべての接続車を解放する。
    for(uint64_t delta:{16667ULL,1000000ULL}) {
        assert(scene.startStage(5));
        auto* wander=dynamic_cast<WanderEnemy*>(scene.m_enemies[2].get());
        assert(wander);
        wander->init();wander->setPatrolRoute({{-70,0,0},{70,0,0}});
        auto pose=wander->getSRT();pose.pos={-70,0,0};wander->setSRT(pose);wander->setHomePosition(pose.pos);
        const std::vector<TransportNavigation::Wall> walls{{{0,0},0,25,100,100,true}};
        const auto count=scene.getLivingFollowerCount();
        for(int i=0;i<2;++i) {
            scene.m_followerCarStates[i].attachedEnemyIndex=2;
            scene.m_followerCarStates[i].attackElapsedMicroseconds=699999;
            auto follower=scene.m_followerCars[i]->getSRT();follower.pos=pose.pos;scene.m_followerCars[i]->setSRT(follower);
        }
        scene.m_followerCarStates[2].attachedEnemyIndex=0;
        auto other=scene.m_followerCars[2]->getSRT();other.pos=scene.m_enemies[0]->getSRT().pos;scene.m_followerCars[2]->setSRT(other);
        Vector3 takeoff;
        bool detached=false;
        for(int frame=0;frame<500;++frame) {
            takeoff=wander->getSRT().pos;
            scene.moveEnemy(2,delta,walls);
            scene.syncAttachedEnemies(walls);
            if(scene.m_followerCarStates[0].attachedEnemyIndex<0) {detached=true;break;}
        }
        assert(detached && wander->isAirborne()==(delta==16667));
        Vector3 consumed;assert(!wander->consumeJumpStart(consumed));
        assert(scene.getLivingFollowerCount()==count);
        assert(scene.m_followerCarStates[2].attachedEnemyIndex==0);
        scene.updateAttachedFollowerAttacks(700000);
        assert(scene.m_bossEnemyHealth[2]==scene.m_enemies[2]->settings().maxHealth);
        for(int frame=0;frame<150;++frame) {
            for(int i=0;i<2;++i) {
                const auto& state=scene.m_followerCarStates[i];
                assert(state.attachedEnemyIndex==-1 && state.attachedBreakableWallSlot==-1);
                assert(state.isWaitingForRecall && !state.isThrown && state.attackElapsedMicroseconds==0);
                const auto pos=scene.m_followerCars[i]->getSRT().pos;
                assert(std::hypot(pos.x-takeoff.x,pos.z-takeoff.z)<.001f && pos.y==0);
            }
            scene.moveEnemy(2,16667,walls);scene.syncAttachedEnemies(walls);
        }
        scene.recall({takeoff.x,0,takeoff.z},1,false);
        assert(!scene.m_followerCarStates[0].isWaitingForRecall && !scene.m_followerCarStates[1].isWaitingForRecall);
    }
    scene.onEnter();
    scene.m_followerCarStates[0].attachedEnemyIndex=0;
    scene.m_followerCarStates[1].attachedEnemyIndex=0;
    scene.damageEnemy(0,1);
    assert(scene.m_bossEnemyHealth[0]==enemy::getSettings().maxHealth-1);
    scene.updateAttachedFollowerAttacks(699999);
    assert(scene.m_bossEnemyHealth[0]==enemy::getSettings().maxHealth-1 && scene.m_collisionParticles.hits==0);
    scene.updateAttachedFollowerAttacks(1);
    assert(scene.m_bossEnemyHealth[0]==enemy::getSettings().maxHealth-2 && scene.m_collisionParticles.hits==2); // 半分のダメージを、独立して2回与える。
    const auto attackPosition=scene.m_followerCars[0]->getSRT().pos;
    scene.recall(attackPosition,0.01f,false);
    assert(scene.m_followerCarStates[0].attachedEnemyIndex==0);
    scene.recall(attackPosition,0.01f,true);
    assert(scene.m_followerCarStates[0].attachedEnemyIndex==-1);
    assert(!scene.m_followerCarStates[0].isWaitingForRecall);
    assert(scene.m_followerCarStates[0].attackElapsedMicroseconds==0);
    scene.updateAttachedFollowerAttacks(700000);
    assert(scene.m_bossEnemyHealth[0]==enemy::getSettings().maxHealth-2.5f && scene.m_collisionParticles.hits==3);
    scene.removeFollower(1);
    assert(scene.m_deliveryRewardNotice.isFollowerLoss() && scene.m_deliveryRewardNotice.followers()==1);
    scene.updateAttachedFollowerAttacks(700000);
    assert(scene.m_bossEnemyHealth[0]==enemy::getSettings().maxHealth-2.5f && scene.m_collisionParticles.hits==3);
    scene.m_followerCarStates[2].attachedEnemyIndex=0;
    scene.m_followerCarStates[3].attachedEnemyIndex=0;
    scene.m_bossEnemyHealth[0]=0.5f;
    const auto items=scene.m_collectibleItems.size();
    scene.updateAttachedFollowerAttacks(700000);
    assert(scene.m_bossEnemyHealth[0]==0 && scene.m_collectibleItems.size()==items+1);
    assert(scene.m_followerCarStates[2].attachedEnemyIndex==-1);
    assert(scene.m_followerCarStates[3].isWaitingForRecall);
    scene.updateAttachedFollowerAttacks(700000);
    assert(scene.m_collectibleItems.size()==items+1 && scene.m_collisionParticles.hits==4);
    assert(scene.m_collisionParticles.defeatBursts==static_cast<uint64_t>(ENEMY_DEFEAT_EFFECT_ENABLED));
    scene.m_followerCarStates[4].attachedBreakableWallSlot=0;
    const float initialWallHealth=scene.m_breakableWallHealth[0];
    scene.damageBreakableWall(0,4);
    scene.updateAttachedFollowerAttacks(700000);
    assert(scene.m_breakableWallHealth[0]==initialWallHealth-4.5f && scene.m_collisionParticles.hits==5);
    auto& wall=*scene.m_walls[WallScene::BREAKABLE_WALL_FIRST_INDEX];
    const float fullHeight=wall.getheight();
    scene.updateAttachedFollowerAttacks(700000);
    assert(scene.m_breakableWallHealth[0]==initialWallHealth-5 && scene.m_collisionParticles.hits==6);
    scene.updateAttachedFollowerAttacks(static_cast<uint64_t>(scene.m_stageSettings.breakableWalls[0].hitsPerHeightStage)*2*700000);
    assert(wall.getheight()<fullHeight);
    scene.updateAttachedFollowerAttacks(static_cast<uint64_t>(scene.m_breakableWallHealth[0]*2)*700000);
    assert(scene.m_breakableWallHealth[0]==0 && wall.getheight()==0);
    assert(scene.m_followerCarStates[4].attachedBreakableWallSlot==-1);
    const auto hitsAfterDestruction=scene.m_collisionParticles.hits;
    scene.updateAttachedFollowerAttacks(700000);
    assert(scene.m_collisionParticles.hits==hitsAfterDestruction);
    scene.m_followerCarStates[5].attachedEnemyIndex=0;
    scene.startStage(5,true);
    assert(scene.m_deliveryRewardNotice.opacity()==0);
    for (const auto& state:scene.m_followerCarStates) {
        assert(state.attachedEnemyIndex==-1 && state.attachedBreakableWallSlot==-1);
        assert(state.attackElapsedMicroseconds==0);
    }
    assert(scene.m_collisionParticles.hits==0);
    uint64_t remainder=0, hits=0;
    assert(FollowerAttack::damageForElapsed(1000000,remainder,.25f,2,.25f,&hits)==2);
    assert(remainder==0 && hits==4);
    assert(FollowerAttack::damageForElapsed(0,remainder,.25f,2,.25f,&hits)==0 && hits==0);
    assert(FollowerAttack::damageForElapsed(1000000,remainder,.25f,0,.25f,&hits)==0 && hits==0);
    std::cout << "Attached attack integration passed.\n";
    std::cout << "Stage initializers passed: fixed floor layouts across seeds, geometry, routes, spawns, carry-over, future stage and restart.\n";
}
'''
names = ("BOUNDARY_WALL_COUNT", "FIXED_INTERIOR_WALL_COUNT", "BREAKABLE_WALL_COUNT",
         "BREAKABLE_WALL_FIRST_INDEX", "WALLNUM", "FOLLOWER_CAR_INITIAL_COUNT", "FOLLOWER_CAR_MAX_COUNT", "COLLECTIBLE_ITEM_COUNT",
         "START_STAGE_NUMBER", "FINAL_STAGE_NUMBER", "s_selectedStage", "m_stage", "m_stageSettings", "m_stageReflection", "m_stageRandom", "m_treasureSeed", "m_stageNumber", "m_stageStartingFollowerCount", "m_stageStartingFollowersAdded", "m_isPaused", "m_pauseMenuSelection", "m_pauseMouseX", "m_pauseMouseY",
         "m_grass", "m_grassReflection", "m_stageExitPosition", "m_stageExitRadius", "m_exitConfirmationOpen", "m_exitConfirmationDismissed", "m_exitConfirmationProceed", "m_exitConfirmationMouseX", "m_exitConfirmationMouseY", "m_gameTimer", "m_deliveryRewardNotice", "m_floorIntro",
         "m_totalCollectibleItemCount", "m_totalFollowersAdded", "m_isTopDownCamera",
         "m_pendingCameraWheelSteps", "m_topDownCameraAngleDegrees", "m_playerRespawnPosition",
         "m_walls", "m_breakableWallHealth", "m_enemies", "m_chaseEnemies", "m_enemyChaseRoutes",
         "m_playerEnemyCollisionStates", "m_bossEnemyHealth", "m_bossEnemyDamageBarHealth",
         "m_bossEnemyDamageBarDelay", "m_bossEnemyTargetIndices", "m_collectibleItems",
         "m_collectibleTransportRoutes", "m_abyssTransportWalls", "m_bridgeDeliveredBoards", "m_bridgeReservedBoards",
          "m_pressureGateCounts", "m_boardRoutes", "m_followerCars", "m_followerCarStates", "m_followerAvoidSides",
         "m_playerWallCollisionStates", "m_isAimingThrow",
         "m_isRecallAiming", "m_aimedFollowerIndex", "m_debugOverlays", "m_stageFloor",
         "DEFAULT_PLAYER_MODEL_SCALE", "m_playerModelScale", "m_playerCollisionScale",
         "m_throwAimPosition", "m_recallAimPosition", "m_longRecallRadius", "m_throwingFollowerIndex", "m_hasQueuedThrow",
         "m_heldFollowerPosition", "m_committedThrowAim")
declarations = block(header, "struct FollowerCarState") + ";\n"
declarations += "\n".join(block(header, f"struct {name}") + ";" for name in
    ("DebugObjectOverlays", "DebugOverlayGroup", "DebugOverlaySettings")) + "\n"
# FollowerCarStateの定義には、先に壁の最大数の定数が必要。
declarations = declaration("BREAKABLE_WALL_COUNT") + "\n" + declarations
declarations += "\n".join(declaration(n) for n in names if n != "BREAKABLE_WALL_COUNT")
declarations += "\nusing StageInitializer = void (WallScene::*)();\n" + declaration("m_stageInitializers")
configuration = scene[scene.index("namespace {"):scene.index("\n\t// 底面")] + "\n}\n"
configuration += enemy_logic() + "\n" + player_health_logic()
configuration += "void enemy::update(uint64_t) {}\nvoid enemy::draw(uint64_t) {}\nvoid enemy::dispose() {}\n"
configuration += "\n" + "\n".join(re.sub(r"^#include[^\n]*", "", read(f"scene/Stage{n}.cpp"), flags=re.M) for n in (0,1,2,3,4,5,6))
configuration += "\n" + block(scene, "bool intersectStageAimSurface(")
configuration += "\n" + block(scene, "void updateBreakableWallHeight")
configuration += "\n" + block(read("gameobject/player.cpp"), "namespace")
configuration += "\n" + block(read("gameobject/player.cpp"), "float player::getThrowSelectionRadius")
configuration += "\n" + block(read("gameobject/player.cpp"), "const PlayerThrowSettings& player::getThrowSettings")
configuration += "\n" + block(read("gameobject/player.cpp"), "float player::getFollowerEscapeSpeedMultiplier")
collision_source = read("system/collision.cpp")
collision_header = read("system/collision.h")
collision_geometry = r'''
struct PLANEINFO { struct { float a,b,c,d; } plane; };
struct TestWallPlane {
    PLANEINFO value;
    PLANEINFO GetPlaneInfo() const { return value; }
};
struct WallData {
    Vector3 pos, rot;
    float height, width, depth;
    TestWallPlane plane{{std::sin(rot.y), 0.0f, std::cos(rot.y),
        -std::sin(rot.y)*pos.x - std::cos(rot.y)*pos.z}};
    wall* pwallobj{};
    bool hitflag{};
    int breakableSlot{-1};
};
TestWallPlane wall::getEquation() const {
    const auto pose = getSRT();
    const float s = std::sin(pose.rot.y), c = std::cos(pose.rot.y);
    return {{s, 0.0f, c, -s * pose.pos.x - c * pose.pos.z}};
}
namespace GM31::GE::Collision {
struct BoundingBoxOBB {
    Vector3 worldcenter, axisX, axisY, axisZ;
    float lengthx, lengthy, lengthz;
};
BoundingBoxOBB SetOBB(Vector3 rot, Vector3 pos, float width, float height, float depth) {
    const float c = std::cos(rot.y), s = std::sin(rot.y);
    return {pos, {c,0,-s}, {0,1,0}, {s,0,c}, width,height,depth};
}
'''
collision_geometry += block(collision_header, "struct Segment") + ";\n"
collision_geometry += "\n".join(block(collision_source, marker) for marker in (
    "void ClosestPtPointOBB(", "float DistPointOBB(", "bool CollisionSphereOBB(", "float ClosestPtSegmentSegment(")) + "\n}\n"
configuration += "\n" + block(scene, "struct WallCollision") + ";\n"
configuration += "\n".join(block(scene, marker) for marker in (
    "Vector3 wallCollisionAxisPoint(", "std::vector<WallCollision> checkWallCollision(",
    "bool hasWallCollision(", "bool hasWallCollisionExact(", "float resolvePlayerCollisionScale(",
    "Vector3 normalizeXZ(", "Vector3 calculateWallDepenetrationMove(", "Vector3 calculateWallSlidingMove(",
    "Vector3 calculatePlayerWallMove(", "bool touchesPlayerCapsule(", "bool calculateSweptWallMove("))
methods = "\n".join(block(scene, marker) for marker in
    ("void WallScene::drawStageGrass()", "void WallScene::updatePlayerContactDamage", "void WallScene::onEnter()", "void WallScene::startFloorIntroAndTimer()", "void WallScene::initializeStage0()", "void WallScene::initializeStage1()", "void WallScene::initializeStage2()", "void WallScene::initializeStage5()", "void WallScene::initializeStage6()", "void WallScene::initializeStage3()", "void WallScene::initializeStage4()",
     "void WallScene::initializeStage(", "void WallScene::updateGameplayCamera(", "void WallScene::restartCurrentStage()", "bool WallScene::startStage(", "size_t WallScene::getLivingFollowerCount()",
     "void WallScene::startFollowerEscape", "SRT WallScene::getFollowerContactSRT(", "void WallScene::advanceFollowerEscapeTimers", "void WallScene::spawnFollowerCars", "void WallScene::releaseCombatFollower", "void WallScene::damageEnemy",
     "void WallScene::damageBreakableWall", "void WallScene::updateAttachedFollowerAttacks", "void WallScene::removeFollower(",
     "void WallScene::rebuildStageFloor(", "RaisedFloorArea WallScene::getPressureSwitchSurface(",
     "float WallScene::getFollowerSupportHeight(", "void WallScene::updatePressureGates(",
     "bool WallScene::removeFollowerOnBlackFloor(", "void WallScene::removeFollowersOnBlackFloor(",
     "bool WallScene::canThrowFollower(", "void WallScene::disbandFollowers(", "std::vector<WallData> WallScene::getActiveWalls(",
     "void WallScene::attachWaitingFollowersToCombatTargets(", "void WallScene::attachFollowerToBreakableWall(",
     "bool WallScene::removeFollowerTouchingChaseEnemy("))
methods += r'''
std::vector<TransportNavigation::Wall> WallScene::transportWallsForTest() const {
    const auto walldatas=getActiveWalls();
''' + update[
    update.index("std::vector<TransportNavigation::Wall> transportWalls;"):
    update.index("m_collectibleTransportRoutes.resize(m_collectibleItems.size());")
] + "\nreturn transportWalls;\n}\n"
methods += r'''
void WallScene::stepBridgeFollowers(float frameScale) {
    auto walldatas=getActiveWalls();
    const auto transportWalls=transportWallsForTest();
    const auto enemyNavigationWalls=transportWalls;
    const auto& followerSettings=FollowerCar::getSettings();
    bool bridgeFloorChanged=false;
    m_boardRoutes.resize(m_followerCars.size());
    for(size_t followerIndex=0;followerIndex<m_followerCars.size();++followerIndex) {
        auto& follower=m_followerCars[followerIndex];
        if(!follower) continue;
        auto& followerState=m_followerCarStates[followerIndex];
        auto followerSrt=follower->getSRT();
        const auto followerSphere=transformBSphere(m_carLocalSphere,followerSrt);
''' + block(update, 'if (followerState.carryingBoardPuzzleIndex >= 0 ||') + r'''
    }
''' + next(line for line in update.splitlines() if 'if (bridgeFloorChanged)' in line) + r'''
}
'''
methods += r'''
void WallScene::connectWaitingFollowers(std::vector<WallData>& walldatas,
    const std::vector<TransportNavigation::Wall>& enemyNavigationWalls) {
    const auto& followerSettings = FollowerCar::getSettings();
    const auto& collectibleSettings = CollectibleItem::getSettings();
    const float collectibleAttachmentRadius = m_carLocalSphere.radius * collectibleSettings.attachmentRadiusMultiplier;
    const float collectibleConnectionRadius = m_carLocalSphere.radius * collectibleSettings.connectionRadiusMultiplier;
''' + block(update, "auto getCollectibleAttachmentRadius =") + ";\n" + update[
    update.index("\tfor (size_t collectibleIndex", update.index("// 黄色サークル内")):
    update.index("\n\t// 指定した中心と範囲内で待機している車をまとめて追従状態へ戻す。")
] + "\n}\n"
methods += r'''
void WallScene::stepThrowLanding(size_t followerIndex, const Vector3& move, std::vector<WallData>& walldatas,
    const std::vector<TransportNavigation::Wall>& enemyNavigationWalls) {
    auto& follower = m_followerCars[followerIndex];
    auto& followerState = m_followerCarStates[followerIndex];
    followerState.throwVelocity = move;
    const uint64_t deltatime = 16667;
    const auto& throwSettings = player::getThrowSettings();
    const float frameScale = 1.0f;
    auto followerSrt = follower->getSRT();
    const auto followerSphere = transformBSphere(m_carLocalSphere, followerSrt);
    for (int frame = 0; frame < 1; ++frame) {
''' + throw_wall_step + throw_surface_step + "\n    }\n}\n"
methods += "\n" + player_capsule_logic()
methods += "\nvoid WallScene::recall(const Vector3& center,float radius,bool combat) {\n" + block(scene,"auto recallWaitingFollowersInRange =") + ";\nrecallWaitingFollowersInRange(center,radius,combat);\n}"
for marker, code in {
    "COLLECTIBLE_TIMER_UPDATE": block(block(scene,"void WallScene::update("),"for (auto& collectible : m_collectibleItems)"),
    "JUMP_RELEASE": block(scene,"if (bossEnemy->consumeJumpStart(jumpStartPosition))"),
    "ATTACHED_POSE": block(scene[scene.index("if (followerState.attachedEnemyIndex >= 0 || followerState.attachedBreakableWallSlot >= 0)"):], "if (followerState.attachedEnemyIndex >= 0)"),
    "PLAYER_TYPES": block(read("gameobject/player.h"), "struct PlayerThrowSettings")+";",
    "ENEMY_TYPES": block(enemy_header,"struct EnemySettings")+";\n"+block(enemy_header,"struct EnemyAttackSettings")+";",
    "CAMERA_WALL": block(read("system/camera.h"), "struct CameraWall") + ";",
    "DECLARATIONS": declarations, "CONFIGURATION": configuration, "METHODS": methods,
    "COLLISION_GEOMETRY": collision_geometry
}.items():
    stubs=stubs.replace("\n"+marker+"\n", "\n"+code+"\n")

with tempfile.TemporaryDirectory(prefix="stage-initializers-") as temporary:
    directory=Path(temporary)
    for folder in ("gameobject","system","scene"): (directory/folder).mkdir()
    (directory/"gameobject/gameobject.h").write_text(engine + player_capsule_types())
    for name in ("IScene.h","commontypes.h","collision.h"):
        (directory/"system"/name).write_text('#pragma once\n#include "../gameobject/gameobject.h"\n')
    for name in ("player.h","CollectibleItem.cpp","CollectibleItem.h","FollowerCar.cpp","FollowerCar.h","enemy.h","WanderEnemy.h","WanderEnemy.cpp","ChaseEnemy.h","ChaseEnemy.cpp","BreathEnemy.h","BreathEnemy.cpp"):
        (directory/"gameobject"/name).write_bytes((root/"gameobject"/name).read_bytes())
    for name in ("MoleWalk.h","MoleModelParts.h","GrassPlacement.h","DeliveryRewardNotice.h","Timer.cpp","Timer.h","TransportNavigation.h","EnemyNavigation.h","FollowerAttack.h","FollowerEscape.h","FloorIntro.h","InsectWalk.h"):
        (directory/"system"/name).write_bytes((root/"system"/name).read_bytes())
    for name in ("Stage.h","Stage0.h","Stage1.h","Stage2.h","Stage5.h","Stage6.h","Stage3.h","Stage4.h","StageFloorMask.h"):
        (directory/"scene"/name).write_bytes((root/"scene"/name).read_bytes())
    (directory/"check.cpp").write_text(stubs)
    executable=directory/"check"
    subprocess.run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-Wno-unused-parameter",
        "-Wno-unused-function","-Wno-unused-const-variable","-fsanitize=address,undefined",
        "-fno-omit-frame-pointer","-g","-I",temporary,str(directory/"check.cpp"),
        str(directory/"gameobject/CollectibleItem.cpp"),str(directory/"gameobject/FollowerCar.cpp"),
        str(directory/"system/Timer.cpp"),str(directory/"gameobject/WanderEnemy.cpp"),str(directory/"gameobject/ChaseEnemy.cpp"),str(directory/"gameobject/BreathEnemy.cpp"),"-o",str(executable)],check=True)
    subprocess.run([str(executable)],check=True)


