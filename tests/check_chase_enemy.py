"""Compile ChaseEnemy and real scene lifecycle methods with small engine stubs.

Covers pursuit, swept contacts, stable follower slots, transport after casualties,
reward growth and reset. DirectX rendering and the Windows build are not covered.
Run with ASAN_OPTIONS=detect_leaks=0 where /proc is unavailable.
"""
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from player_test_support import player_capsule_logic, player_capsule_types

root = Path(__file__).resolve().parent.parent
scene = (root / "scene/WallScene.cpp").read_text(encoding="utf-8-sig")
header = (root / "scene/WallScene.h").read_text(encoding="utf-8-sig")
enemy = (root / "gameobject/enemy.cpp").read_text(encoding="utf-8-sig")


def block(source, marker):
    start = source.index(marker)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


engine = r'''
#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
constexpr float PI = 3.14159265359f;
struct Vector3 {
    float x{}, y{}, z{};
    Vector3() = default;
    Vector3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vector3 operator+(Vector3 v) const { return {x+v.x, y+v.y, z+v.z}; }
    Vector3 operator-(Vector3 v) const { return {x-v.x, y-v.y, z-v.z}; }
    Vector3 operator*(float k) const { return {x*k, y*k, z*k}; }
};
struct Color {
    float r{},g{},b{},a{};
    Color()=default;
    Color(float r,float g,float b,float a):r(r),g(g),b(b),a(a){}
    float R()const{return r;} float G()const{return g;}
    float B()const{return b;} float A()const{return a;}
};
struct Vector4 {
    float x{},y{},z{},w{};
    Vector4()=default;
    Vector4(float x,float y,float z,float w):x(x),y(y),z(z),w(w){}
    void Normalize(){float l=std::sqrt(x*x+y*y+z*z+w*w);x/=l;y/=l;z/=l;w/=l;}
};
struct LIGHT { bool Enable{}; Vector4 Direction; Color Diffuse,Ambient; };
struct Renderer { inline static LIGHT light; static void SetLight(LIGHT value){light=value;} };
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
    SRT getSRT() const { return m_srt; }
    void setSRT(const SRT& srt) { m_srt = srt; }
protected:
    SRT m_srt;
    IScene* m_ownerscene;
};
namespace GM31::GE::Collision {
struct BoundingSphere { Vector3 center{}; float radius{}; };
}
using Sphere = GM31::GE::Collision::BoundingSphere;
inline Sphere transformBSphere(const Sphere& local, const SRT& srt) {
    return {srt.pos + local.center * srt.scale.x,
        local.radius * std::max({srt.scale.x, srt.scale.y, srt.scale.z})};
}
'''

harness = r'''
#include <array>
#include <cassert>
#include <iostream>
#include <memory>
#include <type_traits>
#include "gameobject/ChaseEnemy.h"
#include "gameobject/FollowerCar.h"
#include "gameobject/CollectibleItem.h"
#include "scene/Stage.h"
#include "system/DeliveryRewardNotice.h"
LIGHTING_CODE
ENEMY_CODE
// Only the legacy render/update vtable entries are stubbed; pursuit uses the real class.
void enemy::update(uint64_t) {}
void enemy::draw(uint64_t) {}
void enemy::dispose() {}
struct field { float GetHeight2(Vector3) const { return 0; } };
constexpr int BOSS_TARGET_NONE = -2;
struct WallScene : IScene {
DECLARATIONS
    Sphere m_carLocalSphere{{}, 11.1733f};
    SRT getFollowerContactSRT(size_t followerIndex) const;
    HumanActor m_playerModel;
    GM31::GE::Collision::BoundingCapsule getPlayerCollisionCapsule(const Vector3&, float) const;
    Sphere getPlayerFootprint() const;
    std::unique_ptr<field> m_field = std::make_unique<field>();
    std::unique_ptr<gameobject> m_player = std::make_unique<gameobject>(this);
    void spawnFollowerCars(int, const Vector3&, const Vector3&, bool);
    size_t getLivingFollowerCount() const;
    void removeFollower(size_t);
    bool removeFollowerTouchingChaseEnemy(size_t, const Sphere&, const Sphere&,
        const std::vector<TransportNavigation::Wall>&);
    void resetFollowers() {
        const int m_stageNumber = 3;
        m_followerCars.clear(); m_followerCarStates.clear(); m_followerAvoidSides.clear();
        const auto& followerSettings = FollowerCar::getSettings();
RESET_FOLLOWERS
    }
    void resetChaseEnemies(int m_stageNumber = 3) {
        struct { std::vector<Vector3> chaseEnemies; std::vector<Vector3> chaseRespawnPositions{}; } stageSettings{m_stageNumber == 1 ? std::vector<Vector3>{} : ChaseEnemy::getSpawnPositions()};
RESET_CHASE
    }
    void advanceChase(uint64_t deltatime, const std::vector<TransportNavigation::Wall>& enemyNavigationWalls) {
CHASE_LOOP
    }
};
SCENE_METHODS
MAP_WALLS
CHASE_TUNING

bool near(float a, float b) { return std::abs(a-b) < 0.0002f; }
void pursuit() {
    static_assert(std::is_base_of_v<enemy, ChaseEnemy>);
    ChaseEnemy chase(nullptr);
    chase.init();
    assert(near(chase.getSRT().scale.x, enemy::getSettings().scale * ChaseEnemy::getSizeMultiplier()));
    assert(enemy::getSettings().movePerFrame > 0);
    const Sphere local{{}, 11.1733f};
    const Sphere player{{1000,0,0}, 11.1733f};
    assert(!EnemyNavigation::touchesVision({}, -PI * 0.5f, enemy::getVisionRange(), {1000,0}, player.radius));
    for (uint64_t dt : {0, 1, 16, 33, 1000}) {
        const auto before = chase.getSRT();
        chase.chasePlayer(dt, transformBSphere(local, before), player, {});
        assert(near(chase.getSRT().pos.x - before.pos.x, enemy::getChaseMoveDistance(dt) * CHASE_SPEED_MULTIPLIER));
    }
    const float before = chase.getSRT().pos.x;
    chase.chasePlayer(16, transformBSphere(local, chase.getSRT()), {{-1000,0,0},11}, {});
    assert(chase.getSRT().pos.x < before); // Always follows the current player position.
    chase.init();
    assert(near(chase.getSRT().pos.x, 0) && near(chase.getVel().x, 0));

    // Actual map: the enlarged body can pursue home with gates closed or open.
    for (const auto& walls : {mapWalls, mapClosedWalls})
    for (const auto& spawn : ChaseEnemy::getSpawnPositions()) {
        chase.init();
        auto srt = chase.getSRT(); srt.pos = spawn; chase.setSRT(srt);
        for (int frame = 0; frame < 30000; ++frame) {
            const auto sphere = transformBSphere(local, chase.getSRT());
            if (EnemyNavigation::distance({sphere.center.x,sphere.center.z}, mapBase) <= sphere.radius + 11.18f) break;
            chase.chasePlayer(1000, sphere, {{mapBase.x,0,mapBase.z},11.1733f}, walls);
            const auto next = transformBSphere(local, chase.getSRT());
            const bool clear = TransportNavigation::isClear({sphere.center.x,sphere.center.z},
                {next.center.x,next.center.z}, sphere.radius, walls);
            if (!clear) std::cerr << "Map collision at frame " << frame << ": " << sphere.center.x
                << "," << sphere.center.z << " -> " << next.center.x << "," << next.center.z << '\n';
            assert(clear);
            assert(frame < 29999);
        }
    }
}


void ambushNarrowCorridor() {
    using TransportNavigation::Point;
    using TransportNavigation::Wall;
    const Sphere local{{}, 11.1733f};
    ChaseEnemy chase(nullptr, 42);
    Sphere player{{0, 0, 80}, 10};
    const std::vector<Wall> corridor{{{-50,0},0,50,300}, {{50,0},0,50,300}};
    const auto place = [&](float z) {
        chase.init();
        auto pose = chase.getSRT();
        pose.pos = {0,0,z};
        chase.setSRT(pose);
    };
    const auto waitAt = [&](const std::vector<Wall>& walls, Point exit) {
        for (int frame = 0; frame < 2500; ++frame) {
            const auto before = transformBSphere(local, chase.getSRT());
            chase.chasePlayer(16667, before, player, walls);
            const auto after = transformBSphere(local, chase.getSRT());
            const Point from{before.center.x,before.center.z}, to{after.center.x,after.center.z};
            assert(TransportNavigation::isClear(from,to,before.radius,walls));
            assert(TransportNavigation::distance(from,to) <=
                enemy::getChaseMoveDistance(16667) * CHASE_SPEED_MULTIPLIER + .001f);
            if (from == to && TransportNavigation::distance(to,exit) < .01f) {
                for (int i = 0; i < 20; ++i) chase.chasePlayer(16667, after, player, walls);
                assert(near(chase.getSRT().pos.x,to.x) && near(chase.getSRT().pos.z,to.z));
                const float yaw = std::atan2(to.x-player.center.x, to.z-player.center.z);
                assert(std::cos(chase.getSRT().rot.y-yaw)>.99f);
                return;
            }
        }
        assert(false && "ChaseEnemy did not wait at the expected exit");
    };

    // The player is closer to the far exit even though the enemy starts at the other end.
    place(-220);
    const float size = transformBSphere(local, chase.getSRT()).radius + .5f;
    const Point farExit{0, 150 + size}, nearExit{0, -150 - size};
    waitAt(corridor, farExit);
    player.center.z = -80;
    waitAt(corridor, nearExit);

    // A sealed exit is not a valid shortcut for the player.
    auto capped = corridor;
    capped.push_back({{0,120},0,50,20});
    player.center.z = 80;
    waitAt(capped, nearExit);

    // The player can reach both rooms, but the enemy has no route to the far room.
    auto divided = corridor;
    divided.insert(divided.end(), {{{0,-300},0,600,10}, {{0,300},0,600,10},
        {{-300,0},0,10,600}, {{300,0},0,10,600},
        {{-187.5f,0},0,225,10}, {{187.5f,0},0,225,10}});
    place(-220);
    waitAt(divided, nearExit);

    player.center = {80,0,-235};
    const auto before = chase.getSRT().pos;
    chase.chasePlayer(16667, transformBSphere(local,chase.getSRT()), player, divided);
    assert(chase.getSRT().pos.x > before.x);

    // With staggered wall ends, wait beside the longer wall at the shorter wall's opening.
    auto staggered = corridor;
    staggered[0].center.z = -50;
    staggered[0].depth = 200;
    player.center = {0,0,15};
    place(-220);
    waitAt(staggered, {25 - size, 50 + size});
    std::cout << "Chase corridor exits passed: nearest exit, retargeting, wall changes, reachable alternatives and resumed pursuit.\n";
}

void playerPriority() {
    WallScene scene;scene.resetFollowers();scene.resetChaseEnemies();
    auto& chase=*scene.m_chaseEnemies[0];chase.init();
    const auto place=[&](size_t i,Vector3 position) {
        auto pose=scene.m_followerCars[i]->getSRT();
        pose.pos=position;scene.m_followerCars[i]->setSRT(pose);
    };
    auto playerPose=scene.m_player->getSRT();
    playerPose.pos={1000,0,0};scene.m_player->setSRT(playerPose);
    for(size_t i=0;i<scene.m_followerCars.size();++i)
        place(i,{-200,0,static_cast<float>(i)*20.0f});
    scene.m_followerCarStates[1].isWaitingForRecall=true;
    scene.m_followerCarStates[2].attachedCollectibleIndex=0;
    scene.m_followerCarStates[3].attachedEnemyIndex=0;
    scene.m_followerCarStates[4].attachedBreakableWallSlot=0;
    scene.m_followerCarStates[5].carryingBoardPuzzleIndex=0;

    // A distant player outranks nearby waiting, attached and board-carrying cars.
    for(int frame=0;frame<5;++frame) {
        const auto before=chase.getSRT().pos;
        scene.advanceChase(16,{});
        assert(chase.getSRT().pos.x>before.x && near(chase.getSRT().pos.z,0));
    }
    // Changes to follower states and positions cannot redirect pursuit.
    scene.m_followerCarStates[1].isWaitingForRecall=false;
    scene.m_followerCarStates[2].attachedCollectibleIndex=-1;
    scene.m_followerCarStates[2].isWaitingForRecall=true;
    scene.m_followerCarStates[3].isThrown=true;
    scene.m_followerCarStates[4].rewardLaunchRemainingMicroseconds=1000000;
    place(6,{0,0,-150});scene.m_followerCarStates[6].isWaitingForRecall=true;
    scene.removeFollower(7);
    const auto before=chase.getSRT().pos;
    scene.advanceChase(16,{});
    assert(chase.getSRT().pos.x>before.x && near(chase.getSRT().pos.z,0));
    playerPose.pos={-1000,0,0};scene.m_player->setSRT(playerPose);
    const auto beforeTurn=chase.getSRT().pos;
    scene.advanceChase(16,{});
    assert(chase.getSRT().pos.x<beforeTurn.x && near(chase.getSRT().pos.z,0));

    // A wall-blocked player remains the destination despite an unobstructed waiting car.
    WallScene blocked;blocked.resetFollowers();blocked.resetChaseEnemies();
    auto& routed=*blocked.m_chaseEnemies[0];routed.init();
    playerPose=blocked.m_player->getSRT();playerPose.pos={300,0,0};
    blocked.m_player->setSRT(playerPose);
    for(auto& follower:blocked.m_followerCars) {
        auto pose=follower->getSRT();pose.pos={-200,0,0};follower->setSRT(pose);
    }
    blocked.m_followerCarStates[0].isWaitingForRecall=true;
    const std::vector<TransportNavigation::Wall> barrier{{{100,0},0,30,300}};
    const Sphere local{{},11.1733f};
    for(int frame=0;frame<100;++frame) {
        const auto own=transformBSphere(local,routed.getSRT());
        blocked.advanceChase(16,barrier);
        const auto after=transformBSphere(local,routed.getSRT());
        assert(TransportNavigation::isClear({own.center.x,own.center.z},
            {after.center.x,after.center.z},own.radius,barrier));
    }
    assert(routed.getSRT().pos.x>0);
    assert(blocked.m_followerCars[0]);

    // Cars on the route to the player are still removed on incidental contact.
    for(const bool attached:{false,true})
    for(const bool nearWall:{false,true}) {
        WallScene contactScene;contactScene.resetFollowers();contactScene.resetChaseEnemies();
        auto& contactChase=*contactScene.m_chaseEnemies[0];contactChase.init();
        playerPose=contactScene.m_player->getSRT();playerPose.pos={300,0,0};
        contactScene.m_player->setSRT(playerPose);
        for(size_t i=0;i<contactScene.m_followerCars.size();++i) {
            auto pose=contactScene.m_followerCars[i]->getSRT();
            pose.pos=i==0?Vector3{100,0,0}:Vector3{1000,0,1000};
            contactScene.m_followerCars[i]->setSRT(pose);
        }
        if(attached)contactScene.m_followerCarStates[0].attachedCollectibleIndex=0;
        else contactScene.m_followerCarStates[0].isWaitingForRecall=true;
        const std::vector<TransportNavigation::Wall> walls=nearWall
            ? std::vector<TransportNavigation::Wall>{{{100,75},0,300,25}}
            : std::vector<TransportNavigation::Wall>{};
        for(int frame=0;frame<2000 && contactScene.m_followerCars[0];++frame)
            contactScene.advanceChase(16,walls);
        assert(!contactScene.m_followerCars[0]);
        assert(contactChase.getSRT().pos.x>0 && contactChase.getSRT().pos.x<100);
    }

    // Multiple chases retain safe follower removal while each pursues the player.
    WallScene multiple;multiple.resetFollowers();multiple.resetChaseEnemies();
    multiple.m_chaseEnemies[0]->init();
    playerPose=multiple.m_player->getSRT();playerPose.pos={1000,0,0};
    multiple.m_player->setSRT(playerPose);
    for(size_t i=0;i<multiple.m_followerCars.size();++i) {
        auto pose=multiple.m_followerCars[i]->getSRT();
        pose.pos=i==0?Vector3{}:Vector3{1000,0,1000};
        multiple.m_followerCars[i]->setSRT(pose);
        multiple.m_followerCarStates[i].isWaitingForRecall=true;
    }
    auto second=std::make_unique<ChaseEnemy>(&multiple,42);second->init();
    auto secondPose=second->getSRT();secondPose.pos={200,0,0};second->setSRT(secondPose);
    multiple.m_chaseEnemies.push_back(std::move(second));
    multiple.advanceChase(16,{});
    assert(!multiple.m_followerCars[0] && multiple.m_followerCars[1]);
    assert(multiple.m_chaseEnemies[1]->getSRT().pos.x>200);
    std::cout<<"Chase player priority passed: follower states, distant and moving player, walls and incidental contacts.\n";
}

void contacts() {
    const Sphere target{{0,0,0}, 3};
    assert(ChaseEnemy::touchesFollower({{-20,0,0},1}, {{20,0,0},1}, target, {}));
    assert(!ChaseEnemy::touchesFollower({{-20,5,0},1}, {{20,5,0},1}, target, {}));
    assert(ChaseEnemy::touchesFollower({{4,0,0},1}, {{4,0,0},1}, target, {}));
    assert(!ChaseEnemy::touchesFollower({{4.1f,0,0},1}, {{4.1f,0,0},1}, target, {}));
    assert(!ChaseEnemy::touchesFollower({{0,0,-2},2}, {{0,0,-2},2}, {{0,0,2},2},
        {{{0,0},0,100,1}})); // Contact cannot eat through a wall.
}

void rangedAttacks() {
    ChaseEnemy chase(nullptr,42);chase.init();
    const auto& settings=chase.attackSettings();
    const auto interval=static_cast<uint64_t>(settings.intervalSeconds*1000000.0f);
    assert(interval>0 && settings.range>0 && settings.detectionRange>0);
    const float range=std::min(settings.range,settings.detectionRange);
    const std::vector<EnemyFollowerTarget> targets{{3,{{range-2,0,0},1}},
        {4,{{range-5,0,0},1}}};
    assert(chase.updateFollowerAttack(interval-1,{},targets,{})==-1);
    assert(chase.updateFollowerAttack(1,{},targets,{})==4); // Only the nearest car.
    assert(!chase.isAttackSpinning());
    assert(chase.updateFollowerAttack(0,{},targets,{})==-1);
    assert(chase.updateFollowerAttack(interval,{},{{3,targets[0].sphere}},{})==3);
    chase.init();
    assert(chase.updateFollowerAttack(interval,{},{{0,{{range+10,0,0},1}}},{})==-1);
    const std::vector<TransportNavigation::Wall> separatingWall{{{range*0.5f,0},0,2,100}};
    assert(chase.updateFollowerAttack(interval,{},targets,separatingWall)==-1);
    assert(chase.updateFollowerAttack(interval-1,{},targets,{})==-1); // Blocked time does not charge.
    chase.init();
    assert(chase.updateFollowerAttack(interval-1,{},targets,{})==-1);
    while(chase.canTouchFollowers())chase.advanceCycle(1000000);
    for(int i=0;i<200 && !chase.canTouchFollowers();++i)chase.advanceCycle(100000);
    assert(chase.canTouchFollowers());
    assert(chase.updateFollowerAttack(1,{},targets,{})==-1); // New appearance starts a fresh cooldown.

    // Scene integration: the car is in a 50-wide pocket the enlarged body cannot enter.
    // The unblocked attack ray reaches it; no contact removal or wall crossing is needed.
    for(bool attached : {false,true}) {
        WallScene scene;scene.resetFollowers();scene.resetChaseEnemies();
        auto& edge=*scene.m_chaseEnemies[0];edge.init();
        for(size_t i=0;i<scene.m_followerCars.size();++i) {
            auto pose=scene.m_followerCars[i]->getSRT();
            pose.pos=i==0?Vector3{0,0,60}:Vector3{1000,0,1000};
            scene.m_followerCars[i]->setSRT(pose);
        }
        if(attached)scene.m_followerCarStates[0].attachedCollectibleIndex=0;
        else scene.m_followerCarStates[0].isWaitingForRecall=true;
        const std::vector<TransportNavigation::Wall> walls{
            {{-50,100},0,50,110},{{50,100},0,50,110}};
        const auto start=transformBSphere(scene.m_carLocalSphere,edge.getSRT());
        scene.advanceChase(interval-1,walls);assert(scene.m_followerCars[0]);
        const auto car=transformBSphere(scene.m_carLocalSphere,scene.m_followerCars[0]->getSRT());
        const auto beforeHit=transformBSphere(scene.m_carLocalSphere,edge.getSRT());
        assert(!ChaseEnemy::touchesFollower(start,beforeHit,car,walls));
        scene.advanceChase(1,walls);assert(!scene.m_followerCars[0]);
        const auto end=transformBSphere(scene.m_carLocalSphere,edge.getSRT());
        assert(TransportNavigation::isClear({start.center.x,start.center.z},
            {end.center.x,end.center.z},end.radius,walls));
        // Flight and hidden phases cannot attack, even with an in-range car.
        auto pose=scene.m_followerCars[1]->getSRT();pose.pos={0,0,60};scene.m_followerCars[1]->setSRT(pose);
        while(edge.canTouchFollowers())edge.advanceCycle(1000000);
        scene.advanceChase(1,walls);assert(scene.m_followerCars[1]);
        edge.advanceCycle(ChaseEnemy::getCycleSettings().ascendMilliseconds*1000);
        scene.advanceChase(1,walls);assert(scene.m_followerCars[1]);
    }
    std::cout<<"Chase ranged attacks passed: cooldown, nearest victim, walls, narrow pocket, reset and inactive phases.\n";
}

void casualties() {
    WallScene scene;
    scene.m_enemies.push_back(std::make_unique<enemy>(&scene));
    scene.m_bossEnemyTargetIndices = {4};
    scene.m_enemyChaseRoutes.resize(1);
    scene.resetFollowers();
    scene.resetChaseEnemies();
    assert(!scene.m_chaseEnemies.empty());
    scene.resetChaseEnemies(1);
    assert(scene.m_chaseEnemies.empty()); // Stage 1 never spawns a ChaseEnemy.
    scene.resetChaseEnemies(3);
    assert(scene.m_chaseEnemies.size() == ChaseEnemy::getSpawnPositions().size());
    assert(scene.getLivingFollowerCount() == 20);
    auto cargo = std::make_unique<CollectibleItem>(&scene, 3);
    cargo->init();
    SRT cargoSrt; cargoSrt.pos = {150,0,0}; cargo->setSRT(cargoSrt);
    for (size_t i : {2,4,8,11}) {
        cargo->tryAttachFollower(i);
        scene.m_followerCarStates[i].attachedCollectibleIndex = 0;
    }
    scene.m_collectibleItems.push_back(std::move(cargo));
    scene.m_collectibleTransportRoutes.resize(1);
    auto& item = *scene.m_collectibleItems[0];
    auto* survivor = scene.m_followerCars[11].get();
    scene.m_aimedFollowerIndex = 4;
    scene.m_isAimingThrow = true;
    scene.removeFollower(4);
    assert(scene.m_deliveryRewardNotice.isFollowerLoss() && scene.m_deliveryRewardNotice.followers()==1);
    assert(scene.getLivingFollowerCount() == 19 && !scene.m_followerCars[4]);
    assert(item.isTransporting() && item.getAttachedFollowerCount() == 3);
    assert(scene.m_bossEnemyTargetIndices[0] == -2);
    assert(scene.m_aimedFollowerIndex == -1 && !scene.m_isAimingThrow);
    assert(scene.m_followerCars[11].get() == survivor);
    assert(scene.m_followerCarStates[11].attachedCollectibleIndex == 0);
    scene.removeFollower(8);
    assert(!item.isTransporting() && item.getAttachedFollowerCount() == 2);
    assert(!item.updateTransport({}, {-150,0,0}) && near(item.getSRT().pos.x,150));
    assert(item.tryAttachFollower(12) && item.isTransporting());
    scene.m_followerCarStates[12].attachedCollectibleIndex = 0;
    scene.removeFollower(4); scene.removeFollower(10000); // Repeated/out-of-range removal is safe.
    assert(scene.getLivingFollowerCount() == 18);
    assert(scene.m_deliveryRewardNotice.isFollowerLoss() && scene.m_deliveryRewardNotice.followers()==2);
    scene.spawnFollowerCars(3, {}, {}, true);
    assert(scene.getLivingFollowerCount() == 21 && scene.m_followerCars.size() == 23);
    assert(!scene.m_followerCars[4] && !scene.m_followerCars[8]); // No stale ID reuse.
    assert(scene.m_followerCars[11].get() == survivor);

    scene.resetFollowers();
    assert(scene.getLivingFollowerCount() == 20);
    scene.m_collectibleItems.clear();
    scene.m_bossEnemyTargetIndices[0] = -2;
    scene.m_chaseEnemies[0]->init();
    for (size_t i = 0; i < scene.m_followerCars.size(); ++i) {
        SRT srt = scene.m_followerCars[i]->getSRT();
        srt.pos = {200 + static_cast<float>(i),0,0}; scene.m_followerCars[i]->setSRT(srt);
    }
    // Following, waiting, thrown, and attached states all disappear on actual contact.
    for (int state = 0; state < 4; ++state) {
        auto& carState = scene.m_followerCarStates[state];
        carState.isWaitingForRecall = state == 1;
        carState.isThrown = state == 2;
        carState.attachedCollectibleIndex = state == 3 ? 0 : -1;
        assert(scene.removeFollowerTouchingChaseEnemy(state, {{-80,0,0},4}, {{80,0,0},4}, {}));
    }
    assert(scene.getLivingFollowerCount() == 16 && scene.m_chaseEnemies.size() == 1);
    // Enemy movement also consumes waiting cars; nearby survivors keep their identities.
    auto& touched = scene.m_followerCars[7];
    auto srt = touched->getSRT(); srt.pos = {0,0,0}; touched->setSRT(srt);
    auto playerSrt = scene.m_player->getSRT(); playerSrt.pos = {1000,0,0}; scene.m_player->setSRT(playerSrt);
    scene.advanceChase(16, {});
    assert(!scene.m_followerCars[7] && scene.m_followerCars[9]);
    assert(scene.m_chaseEnemies[0]->getSRT().pos.x > 0); // Following cars do not become pursuit targets.
    for (size_t i = 0; i < scene.m_followerCars.size(); ++i) scene.removeFollower(i);
    assert(scene.getLivingFollowerCount() == 0);
    scene.advanceChase(16, {}); // Still chases the player with no followers left.
    scene.resetFollowers(); scene.resetChaseEnemies();
    assert(scene.getLivingFollowerCount() == 20);
    assert(near(scene.m_chaseEnemies[0]->getSRT().pos.z, ChaseEnemy::getSpawnPositions()[0].z));
}


void appearanceLighting() {
    ChaseEnemy chase(nullptr,42);chase.init();
    const uint64_t interval=CHASE_APPEARANCE_BLINK_INTERVAL_US;
    assert(interval>0);
    for(int step=0;step<6;++step){
        const bool expected=step<4 && step%2==0;
        assert(chase.isAppearanceLightDim(interval)==expected);
        applySceneLighting(chase.isAppearanceLightDim(interval));
        const float brightness=expected?CHASE_APPEARANCE_DIM_BRIGHTNESS:1.0f;
        assert(Renderer::light.Enable);
        assert(near(Renderer::light.Diffuse.R(),SCENE_LIGHTING_SETTINGS.diffuseColor.R()*brightness));
        assert(near(Renderer::light.Ambient.B(),SCENE_LIGHTING_SETTINGS.ambientColor.B()*brightness));
        assert(Renderer::light.Diffuse.A()==1 && Renderer::light.Ambient.A()==1);
        chase.advanceCycle(interval-1);
        assert(chase.isAppearanceLightDim(interval)==expected);
        chase.advanceCycle(1);
    }
    assert(!chase.isAppearanceLightDim(0));
    chase.init();assert(chase.isAppearanceLightDim(interval));
    chase.advanceCycle(0);assert(chase.isAppearanceLightDim(interval));
    applySceneLighting(false);assert(Renderer::light.Diffuse.R()==SCENE_LIGHTING_SETTINGS.diffuseColor.R());
}


void landingWarning() {
    using Phase=ChaseEnemy::Phase;
    const auto& settings=ChaseEnemy::getCycleSettings();
    const std::vector<Vector3> marks{{-100,0,0},{100,0,0},{0,0,100}};
    for(uint32_t seed:{42U,123U}) {
        // Match the seeded phase durations to exercise exact microsecond boundaries.
        std::mt19937 expected(seed);
        const uint64_t chaseDuration=std::clamp<uint64_t>(
            settings.chaseSeconds[std::uniform_int_distribution<size_t>(
                0,settings.chaseSeconds.size()-1)(expected)],1,86400)*1000000;
        const uint64_t hiddenDuration=std::uniform_int_distribution<uint64_t>(
            settings.hiddenMinMilliseconds*1000,settings.hiddenMaxMilliseconds*1000)(expected);
        const uint64_t beforeWarning=chaseDuration+settings.ascendMilliseconds*1000+
            hiddenDuration-3000000;
        ChaseEnemy chase(nullptr,seed);chase.init();chase.setRespawnPositions(marks);
        assert(!chase.hasLandingWarning() && !chase.isLandingWarningVisible());
        chase.advanceCycle(beforeWarning-1);
        assert(chase.getPhase()==Phase::Hidden && !chase.hasLandingWarning());
        chase.advanceCycle(1);
        assert(chase.hasLandingWarning() && chase.isLandingWarningVisible());
        assert(!chase.isVisible() && !chase.canTouchFollowers());
        const Vector3 announced=chase.getLandingWarningPosition();
        assert(std::any_of(marks.begin(),marks.end(),[&](const Vector3& mark) {
            return mark.x==announced.x && mark.y==announced.y && mark.z==announced.z;
        }));
        chase.advanceCycle(0);
        assert(chase.isLandingWarningVisible());
        // Once announced, changing candidate positions cannot redirect this fall.
        chase.setRespawnPositions({{900,0,900}});
        for(int halfSecond=0;halfSecond<6;++halfSecond) {
            const bool visible=halfSecond%2==0;
            chase.advanceCycle(499999);
            assert(chase.hasLandingWarning() && chase.isLandingWarningVisible()==visible);
            assert(chase.getPhase()==Phase::Hidden);
            chase.advanceCycle(1);
            assert(chase.isLandingWarningVisible()!=visible);
        }
        assert(chase.getPhase()==Phase::Descending && chase.hasLandingWarning());
        assert(chase.getSRT().pos.x==announced.x && chase.getSRT().pos.z==announced.z);
        const auto descent=settings.descendMilliseconds*1000;
        chase.advanceCycle(descent-1);
        assert(chase.hasLandingWarning() && !chase.canTouchFollowers());
        chase.advanceCycle(1);
        assert(chase.getPhase()==Phase::Chasing && !chase.hasLandingWarning());
        assert(!chase.isLandingWarningVisible());

        // A large frame crossing the warning boundary matches many small frames.
        ChaseEnemy large(nullptr,seed),small(nullptr,seed);large.init();small.init();
        large.setRespawnPositions(marks);small.setRespawnPositions(marks);
        const uint64_t elapsed=beforeWarning+1234567;
        large.advanceCycle(elapsed);
        uint64_t remaining=elapsed;
        while(remaining>0) {
            const uint64_t step=std::min<uint64_t>(remaining,16667);
            small.advanceCycle(step);remaining-=step;
        }
        assert(large.hasLandingWarning() && small.hasLandingWarning());
        assert(large.isLandingWarningVisible()==small.isLandingWarningVisible());
        assert(large.getLandingWarningPosition().x==small.getLandingWarningPosition().x &&
            large.getLandingWarningPosition().z==small.getLandingWarningPosition().z);
        small.init();
        assert(!small.hasLandingWarning() && !small.isLandingWarningVisible());
    }
    std::cout<<"Chase landing warning passed: 3-second lead, half-second blink, fixed destination, descent, reset and frame partitioning.\n";
}

void appearanceCycle() {
    using Phase=ChaseEnemy::Phase;
    const auto& settings=ChaseEnemy::getCycleSettings();
    const auto longestChase=*std::max_element(settings.chaseSeconds.begin(),settings.chaseSeconds.end());
    assert(settings.hiddenMinMilliseconds==5000 && settings.hiddenMaxMilliseconds==10000);
    const std::vector<Vector3> marks{{-100,0,0},{100,0,0},{0,0,100}};
    std::array<bool,3> seenDuration{},seenSpawn{};
    ChaseEnemy chase(nullptr,42);chase.init();chase.setRespawnPositions(marks);
    for(int cycle=0;cycle<100;++cycle) {
        assert(chase.getPhase()==Phase::Chasing && chase.canTouchFollowers() && chase.isVisible());
        assert(chase.groundOffset()==0);
        uint64_t chaseSeconds=0;
        while(chase.getPhase()==Phase::Chasing && chaseSeconds<=longestChase){chase.advanceCycle(1000000);++chaseSeconds;}
        const auto duration=std::find(settings.chaseSeconds.begin(),settings.chaseSeconds.end(),chaseSeconds);
        assert(duration!=settings.chaseSeconds.end());
        seenDuration[duration-settings.chaseSeconds.begin()]=true;
        assert(chase.getPhase()==Phase::Ascending && !chase.canTouchFollowers() && chase.isVisible());
        assert(!chase.isAppearanceLightDim(CHASE_APPEARANCE_BLINK_INTERVAL_US));
        const auto pose=chase.getSRT();
        chase.chasePlayer(16667,transformBSphere({{},11.1733f},pose),{{500,0,500},11},{});
        assert(chase.getSRT().pos.x==pose.pos.x && chase.getSRT().pos.z==pose.pos.z);
        const auto rise=settings.ascendMilliseconds*1000;
        chase.advanceCycle(rise/2);
        const float risingHeight=chase.groundOffset();assert(risingHeight>0 && risingHeight<settings.flightHeight);
        chase.advanceCycle(0);assert(chase.groundOffset()==risingHeight);
        chase.advanceCycle(rise-rise/2-1);assert(chase.groundOffset()>risingHeight && chase.isVisible());
        chase.advanceCycle(1);assert(chase.getPhase()==Phase::Hidden && !chase.isVisible() && !chase.canTouchFollowers());
        chase.advanceCycle(4999999);assert(chase.getPhase()==Phase::Hidden);
        uint64_t waiting=4999999;
        while(chase.getPhase()==Phase::Hidden && waiting<10099999){chase.advanceCycle(100000);waiting+=100000;}
        assert(chase.getPhase()==Phase::Descending && waiting>=5000000 && waiting<10100000);
        assert(chase.isAppearanceLightDim(CHASE_APPEARANCE_BLINK_INTERVAL_US));
        assert(chase.isVisible() && !chase.canTouchFollowers() && chase.groundOffset()>0);
        bool matched=false;
        for(size_t i=0;i<marks.size();++i)if(chase.getSRT().pos.x==marks[i].x && chase.getSRT().pos.z==marks[i].z){seenSpawn[i]=true;matched=true;}
        assert(matched);
        float previous=chase.groundOffset();
        for(int i=0;i<1000 && chase.getPhase()==Phase::Descending;++i){
            chase.advanceCycle(1000);assert(chase.groundOffset()<=previous);previous=chase.groundOffset();
        }
        assert(chase.getPhase()==Phase::Chasing && chase.canTouchFollowers() && chase.groundOffset()==0);
        assert(!chase.isAppearanceLightDim(CHASE_APPEARANCE_BLINK_INTERVAL_US));
        chase.init();chase.setRespawnPositions(marks); // Also exercises floor/retry reset with a continuing RNG stream.
    }
    for(bool v:seenDuration)assert(v);
    for(bool v:seenSpawn)assert(v);
    // Large deltas crossing phase boundaries match many small deltas, including spawn selection.
    ChaseEnemy large(nullptr,123),small(nullptr,123);large.init();small.init();
    large.setRespawnPositions(marks);small.setRespawnPositions(marks);
    large.advanceCycle(73456789);
    for(int i=0;i<7345;++i)small.advanceCycle(10000);
    small.advanceCycle(6789);
    assert(large.getPhase()==small.getPhase() && near(large.groundOffset(),small.groundOffset()));
    assert(large.getSRT().pos.x==small.getSRT().pos.x && large.getSRT().pos.z==small.getSRT().pos.z);
    assert(large.hasLandingWarning()==small.hasLandingWarning());
    assert(large.isLandingWarningVisible()==small.isLandingWarningVisible());
    // The real scene must not consume followers during flight or across a teleport.
    WallScene scene;scene.resetFollowers();scene.resetChaseEnemies();
    auto& enemy=*scene.m_chaseEnemies[0];enemy.init();enemy.setRespawnPositions({{200,0,0}});
    for(auto& car:scene.m_followerCars){auto srt=car->getSRT();srt.pos={100,0,0};car->setSRT(srt);}
    while(enemy.canTouchFollowers())enemy.advanceCycle(1000000);
    assert(!scene.removeFollowerTouchingChaseEnemy(0,{{-80,0,0},4},{{80,0,0},4},{}));
    scene.advanceChase(settings.ascendMilliseconds*1000,{});
    assert(enemy.getPhase()==Phase::Hidden && scene.getLivingFollowerCount()==20);
    for(int i=0;i<120 && enemy.getPhase()!=Phase::Chasing;++i)scene.advanceChase(100000,{});
    assert(enemy.getPhase()==Phase::Chasing && scene.getLivingFollowerCount()==20);
    assert(enemy.getSRT().pos.x>190); // A teleport must never sweep through x=100.
}

int main() {
    pursuit(); ambushNarrowCorridor(); playerPriority(); contacts(); rangedAttacks(); casualties(); landingWarning(); appearanceCycle(); appearanceLighting();
    std::cout << "ChaseEnemy checks passed: inheritance, size/speed, global player pursuit, map routes, "
        "swept contacts, casualties, transport stop/resume, stable IDs, growth, reset, timed reappearance and two lighting blinks\n";
}
'''

state_names = ("m_deliveryRewardNotice", "m_stageReflection", "m_stageStartingFollowerCount", "m_enemies", "m_chaseEnemies", "m_followerCars", "m_followerCarStates", "m_followerAvoidSides",
               "m_collectibleItems", "m_collectibleTransportRoutes", "m_bridgeReservedBoards", "m_boardRoutes", "m_enemyChaseRoutes",
               "m_bossEnemyTargetIndices", "m_aimedFollowerIndex", "m_isAimingThrow",
               "m_throwingFollowerIndex", "m_heldFollowerPosition", "m_committedThrowAim",
               "DEFAULT_PLAYER_MODEL_SCALE", "m_playerCollisionScale")
declarations = re.search(r"[^\n]*BREAKABLE_WALL_COUNT =[^;]+;", header)[0] + "\n"
declarations += re.search(r"[^\n]*FOLLOWER_CAR_INITIAL_COUNT[^;]+;", header)[0] + "\n"
declarations += re.search(r"[^\n]*FOLLOWER_CAR_MAX_COUNT[^;]+;", header)[0] + "\n"
declarations += block(header, "struct FollowerCarState") + ";\n"
declarations += "\n".join(re.search(r"[^\n]*\b" + name + r"[^;]*;", header)[0] for name in state_names)
reset = block(scene, "void WallScene::initializeStage(")
reset_followers = reset[reset.index("\tconst SRT initialPlayerSrt"):].rstrip()[:-1]
reset_chase = reset[reset.index("\tm_chaseEnemies.clear();"):reset.index("\n\t// 各マップの黄色い星")]
assert reset_chase and "std::make_unique<ChaseEnemy>" in reset_chase
chase_loop = re.search(r"const auto chasePlayerSphere =[^;]+;", scene)[0] + "\n" + block(scene,"for (auto& chaseEnemy : m_chaseEnemies)")
methods = "\n".join(block(scene, marker) for marker in ("void WallScene::spawnFollowerCars",
    "size_t WallScene::getLivingFollowerCount", "void WallScene::removeFollower(",
    "bool WallScene::removeFollowerTouchingChaseEnemy", "SRT WallScene::getFollowerContactSRT("))
methods += "\n" + player_capsule_logic()
from enemy_test_support import enemy_logic
enemy_code = enemy_logic()

stage4 = (root / "scene/Stage4.cpp").read_text(encoding="utf-8-sig")
# Real fixed-wall geometry; breakable gates have been opened for this route check.
settings = block(stage4, "const std::vector<FixedWallSettings>")
map_walls = []
for pos, yaw, width, height, depth in re.findall(r"Vector3\(([^)]+)\),\s*([^,]+),\s*([^,]+),\s*([^,]+),\s*([^,}]+)", settings):
    x, _, z = pos.split(",")
    map_walls.append(f"{{{{{x},{z}}},{yaw},{width},{depth}}}")
map_walls.extend(("{{0,-500},0,1004,2}", "{{0,500},0,1004,2}",
                  "{{-500,0},PI*0.5f,1004,2}", "{{500,0},PI*0.5f,1004,2}"))
base = re.search(r"4, Vector3\(([^)]+)\)", stage4)[1].split(",")
map_code = "const std::vector<TransportNavigation::Wall> mapWalls{" + ",".join(map_walls) + "};\n"
broken_settings = block(stage4, "const std::vector<BreakableWallSettings>")
broken_walls = []
for pos, yaw, width, height, depth in re.findall(r"Vector3\(([^)]+)\),\s*([^,]+),\s*([^,]+),\s*([^,]+),\s*([^,}]+)", broken_settings):
    x, _, z = pos.split(",")
    broken_walls.append(f"{{{{{x},{z}}},{yaw},{width},{depth}}}")
map_code += "const std::vector<TransportNavigation::Wall> mapClosedWalls{" + ",".join(map_walls + broken_walls) + "};\n"
map_code += f"const TransportNavigation::Point mapBase{{{base[0]},{base[2]}}};"
for marker, code in {"LIGHTING_CODE": scene[scene.index("struct SceneLightingSettings"):scene.index("const Color MAP_FIXED_WALL_COLOR")],
                     "DECLARATIONS": declarations, "ENEMY_CODE": enemy_code, "SCENE_METHODS": methods,
                     "RESET_FOLLOWERS": reset_followers, "RESET_CHASE": reset_chase,
                     "CHASE_LOOP": chase_loop, "MAP_WALLS": map_code,
                     "CHASE_TUNING": "constexpr float CHASE_SPEED_MULTIPLIER = " + re.search(r"CHASE_ENEMY_SPEED_MULTIPLIER = ([^;]+)", (root/'gameobject/ChaseEnemy.cpp').read_text())[1] + ";"}.items():
    harness = harness.replace("\n" + marker + "\n", "\n" + code + "\n")

draw=block(scene, "void WallScene::draw(")
assert draw.index("applySceneLighting(dim);") < draw.index("m_field->draw(deltatime);")
assert "chaseEnemy->isAppearanceLightDim(CHASE_APPEARANCE_BLINK_INTERVAL_US)" in draw
assert "!m_floorIntro.isActive() &&" in draw

# Project registration and the actual completion total must exclude the immortal enemy.
for project in root.glob("*.vcxproj*"):
    tree = ET.parse(project)
    entries = [node.attrib.get("Include") for node in tree.iter()]
    assert entries.count("gameobject\\ChaseEnemy.cpp") == 1
    assert entries.count("gameobject\\ChaseEnemy.h") == 1
assert "m_totalCollectibleItemCount = m_collectibleItems.size() + m_enemies.size();" in reset
assert "std::to_string(getLivingFollowerCount())" in scene

with tempfile.TemporaryDirectory(prefix="chase-enemy-") as temporary:
    directory = Path(temporary)
    (directory / "gameobject").mkdir()
    (directory / "system").mkdir()
    (directory / "scene").mkdir()
    (directory / "scene/Stage.h").write_bytes((root / "scene/Stage.h").read_bytes())
    (directory / "gameobject/gameobject.h").write_text(engine + player_capsule_types())
    for name in ("IScene.h", "commontypes.h", "collision.h"):
        (directory / "system" / name).write_text('#pragma once\n#include "../gameobject/gameobject.h"\n')
    for name in ("enemy.h", "ChaseEnemy.cpp", "ChaseEnemy.h", "FollowerCar.cpp", "FollowerCar.h",
                 "CollectibleItem.cpp", "CollectibleItem.h"):
        (directory / "gameobject" / name).write_bytes((root / "gameobject" / name).read_bytes())
    for name in ("EnemyNavigation.h", "TransportNavigation.h", "FloorIntro.h", "DeliveryRewardNotice.h"):
        (directory / "system" / name).write_bytes((root / "system" / name).read_bytes())
    (directory / "check.cpp").write_text(harness)
    executable = directory / "check"
    subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
                    "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-g", "-O1", "-I", temporary,
                    str(directory / "check.cpp"), str(directory / "gameobject/ChaseEnemy.cpp"),
                    str(directory / "gameobject/FollowerCar.cpp"), str(directory / "gameobject/CollectibleItem.cpp"),
                    "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
