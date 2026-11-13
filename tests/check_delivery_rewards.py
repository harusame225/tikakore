"""Exercise delivery rewards, collection progress and results without DirectX.

Compiles CollectibleItem/FollowerCar plus the actual WallScene delivery block,
spawn method, state declarations and reset statements with small engine stubs.
Also covers intake, reward launch, the actual progress/result methods, and Timer.
Requires Python 3 and g++; address/undefined sanitizers check vector growth.
Without /proc access, run with ASAN_OPTIONS=detect_leaks=0 to skip LeakSanitizer.
"""
from pathlib import Path
import re
import subprocess
import tempfile
from player_test_support import player_capsule_logic, player_capsule_types, player_health_logic

root = Path(__file__).resolve().parent.parent
scene = (root / "scene/WallScene.cpp").read_text(encoding="utf-8-sig")
header = (root / "scene/WallScene.h").read_text(encoding="utf-8-sig")


def block(source, marker):
    start = source.index(marker)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def declaration(name):
    return re.search(r"[^\n]*\b" + name + r"\b[^;]*;", header)[0]


spawn = block(scene, "void WallScene::spawnFollowerCars")
delivery = scene[scene.index("\t\tconst bool delivered ="):
                 scene.index("\n\t// 投擲中・待機中・収集アイテムへ接続中の車を隊列から除外する。")]
# The final brace closes the surrounding collectible loop, supplied by the harness.
assert delivery.rstrip().endswith("}")
delivery = delivery.rstrip()[:-1]
minimum = re.search(r"const int requiredFollowerCount =[^;]+;", scene)[0]
reset = block(scene, "void WallScene::initializeStage(")
reset_progress = reset[reset.index("{") + 1:reset.index("\n\tconst GameplayCameraSettings&")]
reset_total = re.search(r"m_totalCollectibleItemCount = m_collectibleItems\.size\(\)[^;]+;", reset)[0]
progress_methods = block(scene, "size_t WallScene::getDeliveredItemCount()")
progress_methods += "\n" + block(scene, "bool WallScene::tryFinishGame(")
progress_methods += "\n" + block(scene, "size_t WallScene::getLivingFollowerCount()")
for marker in ("bool WallScene::isStageExitUnlocked()", "bool WallScene::isPlayerTouchingStageExit()", "bool WallScene::startStage(", "void WallScene::resetGame()", "void WallScene::respondToStageExitConfirmation(", "bool WallScene::updatePauseMenu()", "void WallScene::restartCurrentStage()") :
    progress_methods += "\n" + block(scene, marker)
progress_methods += "\n" + player_capsule_logic()
for marker in ("void WallScene::updateRewardLaunches(", "SRT WallScene::getFollowerContactSRT(", "bool WallScene::getFollowerDrawSRT("):
    progress_methods += "\n" + block(scene, marker)
result_title = re.search(r"const char\* resultTitle =[^;]+;", scene)[0]
update = block(scene, "void WallScene::update(")
result_input = block(update, "if (m_isResult)")
title_input = block(update, "if (m_isTitle)")
game_input = update[update.index("\tif (m_stageNumber != 0) m_gameTimer.updateMicroseconds(deltatime);"):
                    update.index("\n\t// Cキーを押した瞬間")]
game_input = "if (updatePauseMenu()) return;\n" + block(update, "if (!ImGui::GetIO().WantCaptureKeyboard)") + "\n" + block(update, "if (m_floorIntro.isActive())") + "\n" + block(update, "if (m_exitConfirmationOpen)") + "\n" + game_input
game_input += "\n" + re.search(r"\bupdateRewardLaunches\(deltatime\);", update)[0]
# Run the same completion check that follows this frame's delivery/reward updates.
finish_update = re.search(r"\n\t(tryFinishGame\(\);)\n}$", update)[1]
reset_growth = "\n".join(re.search(name + r"\.clear\(\);", reset)[0] for name in
                         ("m_followerCars", "m_followerCarStates", "m_followerAvoidSides"))
reset_growth += reset[reset.index("\tconst SRT initialPlayerSrt"):].rstrip()[:-1]

engine = r'''
#pragma once
#include <cstdint>
struct Vector3 {
    float x{}, y{}, z{};
    Vector3() = default;
    Vector3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vector3 operator+(Vector3 v) const { return {x+v.x, y+v.y, z+v.z}; }
    Vector3 operator-(Vector3 v) const { return {x-v.x, y-v.y, z-v.z}; }
    Vector3 operator*(float k) const { return {x*k, y*k, z*k}; }
};
constexpr float PI=3.14159265358979323846f;
struct Color { Color()=default; Color(float,float,float,float){} };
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
struct Sphere { Vector3 center{}; float radius{1}; };
namespace GM31::GE::Collision { using BoundingSphere = Sphere; }
inline Sphere transformBSphere(Sphere local, const SRT& srt) { return {srt.pos + local.center, local.radius * srt.scale.x}; }
'''

harness = r'''
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <random>
#include <vector>
#include "gameobject/player.h"
PLAYER_HEALTH_CODE
#include "gameobject/CollectibleItem.h"
#include "gameobject/FollowerCar.h"
#include "system/Timer.h"
#include "system/DeliveryRewardNotice.h"
#include "system/FloorIntro.h"
struct enemy {};
struct field { float GetHeight2(Vector3) const { return 7.0f; } };
struct RewardParticles {
    int bursts{};
    Vector3 position{};
    void EmitDeliveryReward(Vector3 origin) { ++bursts; position = origin; }
};
struct Application { static int GetWidth(){return 1280;} static int GetHeight(){return 720;} };
struct D2D1_RECT_F { float left,top,right,bottom; };
namespace D2D1 { D2D1_RECT_F RectF(float l,float t,float r,float b){return {l,t,r,b};} }
CONFIRM_BUTTON_RECT
namespace ImGui { struct IO {bool WantCaptureKeyboard{},WantCaptureMouse{};}; IO& GetIO(){static IO io;return io;} }
constexpr int DIK_0=11;
constexpr int DIK_1=2;
constexpr int DIK_RETURN = 28;
constexpr int DIK_N = 49;
constexpr int DIK_G = 34;
constexpr int DIK_ESCAPE=1, DIK_W=17, DIK_S=31;
struct CInputManager {
    bool down{}, triggered{}, cancel{};
    bool escape{},up{},next{};
    bool gDown{}, gTriggered{};
    int digitDown{-1}, digitTriggered{-1};
    void setDigit(int digit) {digitTriggered = digit!=digitDown ? digit:-1;digitDown=digit;}
    bool mouseDown{}, mouseTriggered{};
    int mouseX{}, mouseY{};
    static constexpr int MOUSE_LEFT=0;
    void setMouse(bool pressed,int x,int y) { mouseTriggered=pressed && !mouseDown; mouseDown=pressed;mouseX=x;mouseY=y; }
    bool IsMouseTriggered(int button) const {return button==MOUSE_LEFT && mouseTriggered;}
    int GetMouseX() const {return mouseX;}
    int GetMouseY() const {return mouseY;}
    static CInputManager& GetInstance() { static CInputManager input; return input; }
    void setEnter(bool pressed) { triggered = pressed && !down; down = pressed; }
    void setG(bool pressed) { gTriggered=pressed && !gDown;gDown=pressed; }
    bool IsKeyTriggered(int key) const { return (key==DIK_ESCAPE && escape) || (key==DIK_W && up) || (key==DIK_S && next) || (key == DIK_RETURN && triggered) || (key == DIK_N && cancel) || (key == DIK_G && gTriggered) || (digitTriggered>=0 && digitTriggered<=5 && key==(digitTriggered==0 ? DIK_0 : DIK_1+digitTriggered-1)); }
};
const Vector3 STAGE1_EXIT_POSITION(150,0,-250);
const Vector3 STAGE2_EXIT_POSITION(0,0,-450);
const Vector3 STAGE3_EXIT_POSITION(-50,0,-450);
const Vector3 STAGE4_EXIT_POSITION(450,0,-450);
const Vector3 STAGE5_EXIT_POSITION(-350,0,-450);
#include "scene/Stage.h"
struct TestStage : Stage {
    StageSettings settings{};
    TestStage(int number,Vector3 exit) {settings.number=number;settings.exitPosition=exit;settings.exitRadius=32;}
    const StageSettings& getSettings() const override {return settings;}
};
struct WallScene : IScene {
DECLARATIONS
    std::unique_ptr<field> m_field = std::make_unique<field>();
    std::unique_ptr<player> m_player = std::make_unique<player>(this);
    Vector3 m_playerRespawnPosition{-250,7,-250};
    RewardParticles m_collisionParticles;
    void spawnFollowerCars(int count, const Vector3& center,
                           const Vector3& rotation, bool waitingForRecall);
    void updateRewardLaunches(uint64_t deltaMicroseconds);
    SRT getFollowerContactSRT(size_t followerIndex) const;
    bool getFollowerDrawSRT(size_t followerIndex, SRT& pose) const;
    Sphere m_carLocalSphere{};
    HumanActor m_playerModel;
    GM31::GE::Collision::BoundingCapsule getPlayerCollisionCapsule(const Vector3&, float) const;
    Sphere getPlayerFootprint() const;
    bool isStageExitUnlocked() const;
    bool isPlayerTouchingStageExit() const;
    bool startStage(int stageNumber, bool carryFollowers = false);
    size_t getDeliveredItemCount() const;
    size_t getLivingFollowerCount() const;
    bool tryFinishGame(bool requestedByPlayer = false);
    void respondToStageExitConfirmation(bool);
    void resetGame();
    bool updatePauseMenu();
    void restartCurrentStage();
    void initializeStage(std::unique_ptr<Stage> stage,bool chooseReflection=true) {
        const int number=stage->getSettings().number;
        const size_t items[]{0,1,4,6,7,4}, enemies[]{1,1,0,6,5,6};
        resetProgress(items[number],enemies[number],number,chooseReflection);
    }
    void initializeStage4() { resetProgress(7, 5, 4); }
    void initializeStage5() { resetProgress(4, 6, 5); }
    // Rendering is stubbed; actual lifecycle methods and per-stage object counts are exercised.
    void initializeStage0() { resetProgress(0, 1, 0); }
    void initializeStage1() { resetProgress(1, 1, 1); }
    void initializeStage2() { resetProgress(4, 0, 2); }
    void initializeStage3() { resetProgress(6, 6, 3); }
    void updateControls(uint64_t deltatime) {
RESULT_INPUT
TITLE_INPUT
GAME_INPUT
    }
    const char* getResultTitle() const {
RESULT_TITLE
        return resultTitle;
    }
    void checkAfterGameplay() {
FINISH_UPDATE
    }
    void resetProgress(size_t normalCount, size_t enemyCount, int stageNumber = 5,bool chooseReflection=true) {
        auto stage = std::make_unique<TestStage>(stageNumber, stageNumber == 1 ? STAGE1_EXIT_POSITION : (stageNumber == 2 ? STAGE2_EXIT_POSITION : (stageNumber == 3 ? STAGE3_EXIT_POSITION : (stageNumber == 4 ? STAGE4_EXIT_POSITION : STAGE5_EXIT_POSITION))));
RESET_PROGRESS
        m_player->resetHealth();
        m_collectibleItems.clear();
        m_enemies.clear();
        m_enemies.resize(enemyCount);
        for (size_t i = 0; i < normalCount; ++i) addCargo(0);
RESET_TOTAL
        auto resetPose = m_player->getSRT(); resetPose.pos = m_playerRespawnPosition; m_player->setSRT(resetPose);
        resetFollowers();
    }
    void addCargo(int required) {
        auto item = std::make_unique<CollectibleItem>(this, required, required == 0
            ? CollectibleItem::VisualType::Humanoid : CollectibleItem::VisualType::DefeatedEnemy);
        item->init();
        SRT srt;
        srt.pos = m_playerRespawnPosition + Vector3(100,0,0);
        item->setSRT(srt);
        m_collectibleItems.push_back(std::move(item));
    }
    void resetFollowers() {
        const auto& followerSettings = FollowerCar::getSettings();
RESET
    }
    void deliver(CollectibleItem& item, const Vector3& resolvedTransportMove) {
        // Attachment geometry is unchanged and independent of the reward count.
        const auto getCollectibleAttachmentRadius = [](const CollectibleItem&) { return 20.0f; };
        for (auto* collectible : { &item }) {
MINIMUM
DELIVERY
        }
FINISH_UPDATE
    }
};
SPAWN
PROGRESS_METHODS

void matchingSizes(const WallScene& scene) {
    assert(scene.m_followerCars.size() == scene.m_followerCarStates.size());
    assert(scene.m_followerCars.size() == scene.m_followerAvoidSides.size());
}

void completeDelivery(WallScene& scene, int required, int attached) {
    CollectibleItem item(&scene, required, required == 0
        ? CollectibleItem::VisualType::Humanoid : CollectibleItem::VisualType::DefeatedEnemy);
    item.init();
    SRT transform;
    transform.pos = scene.m_playerRespawnPosition + Vector3(100,0,0);
    item.setSRT(transform);
    const auto before = scene.m_followerCars.size();
    std::vector<FollowerCar*> originalCars;
    for (const auto& car : scene.m_followerCars) originalCars.push_back(car.get());
    for (int i = 0; i < attached; ++i) {
        assert(item.tryAttachFollower(static_cast<size_t>(i)));
        scene.m_followerCarStates[i].attachedCollectibleIndex = 0;
        scene.m_followerCarStates[i].isWaitingForRecall = false;
    }
    const auto totalAddedBefore=scene.m_totalFollowersAdded;
    const auto noticeFollowersBefore=scene.m_deliveryRewardNotice.followers();
    const auto noticeSecondsBefore=scene.m_deliveryRewardNotice.seconds();
    const auto timerBefore=scene.m_gameTimer.getRemainingMilliseconds();
    const size_t reward = std::min(static_cast<size_t>(item.getRequiredFollowerCount()),
        static_cast<size_t>(WallScene::FOLLOWER_CAR_MAX_COUNT)-scene.getLivingFollowerCount());
    assert(item.isTransporting());
    scene.deliver(item, {});
    assert(scene.m_followerCars.size() == before); // Still away from home.
    scene.deliver(item, {-100,0,0});
    assert(item.isDelivered());
    assert(scene.m_followerCars.size() == before + reward);
    matchingSizes(scene);
    for (size_t i = 0; i < before; ++i) assert(scene.m_followerCars[i].get() == originalCars[i]);
    for (int i = 0; i < attached; ++i) {
        assert(scene.m_followerCarStates[i].attachedCollectibleIndex == -1);
        assert(scene.m_followerCarStates[i].isWaitingForRecall);
    }
    for (size_t i = before; i < scene.m_followerCars.size(); ++i) {
        const auto& state = scene.m_followerCarStates[i];
        assert(!state.isThrown && state.isWaitingForRecall && state.attachedCollectibleIndex == -1);
        assert(state.throwTime == 0 && state.throwVelocity.x == 0 && state.throwVelocity.y == 0);
        assert(state.hasDamagedBossThisThrow.size() == scene.m_enemies.size());
        for (bool hit : state.hasDamagedBossThisThrow) assert(!hit);
        for (bool hit : state.hasDamagedBreakableWallThisThrow) assert(!hit);
        assert(scene.m_followerAvoidSides[i] == 0);
        const auto srt = scene.m_followerCars[i]->getSRT();
        assert(srt.pos.y == 7.0f);
        assert(std::hypot(srt.pos.x + 250, srt.pos.z + 250) <= FollowerCar::getSettings().followGroupRadius + 0.001f);
        assert(srt.scale.x == FollowerCar::getSettings().followerScale);
        // Added indices remain valid for attachments and per-enemy hit bookkeeping.
        CollectibleItem next(&scene, 1);
        next.init();
        assert(next.tryAttachFollower(i));
        assert(next.getAttachedFollowerIndices().front() == i);
        auto released = next.cancelTransportAndReleaseFollowers();
        assert(released.size() == 1 && released.front() == i);
        scene.m_followerCarStates[i].isWaitingForRecall = false;
        scene.m_followerCarStates[i].isThrown = true;
        scene.m_followerCarStates[i].hasDamagedBossThisThrow.back() = true;
    }
    for (int frame = 0; frame < 120; ++frame) scene.deliver(item, {});
    assert(scene.m_followerCars.size() == before + reward); // Reward only once.
    assert(scene.m_totalFollowersAdded==totalAddedBefore+reward);
    assert(scene.m_deliveryRewardNotice.followers()==noticeFollowersBefore+reward);
    assert(scene.m_deliveryRewardNotice.seconds()==noticeSecondsBefore+
        (scene.m_gameTimer.getRemainingMilliseconds()-timerBefore)/1000);
    assert(scene.m_deliveryRewardNotice.opacity()==1);
}

void attachMinimum(CollectibleItem& item, int extra = 0) {
    for (int i = 0; i < item.getRequiredFollowerCount() + extra; ++i) assert(item.tryAttachFollower(i));
}

void checkDeliveryEffects() {
    WallScene scene;
    assert(scene.startStage(0));
    scene.addCargo(3);
    auto& item = *scene.m_collectibleItems.back();
    const Vector3 base = scene.m_playerRespawnPosition;
    auto cargo = item.getSRT();
    cargo.pos = base + Vector3(100, 0, 4);
    cargo.scale = {2, 3, 4};
    item.setSRT(cargo);
    attachMinimum(item);
    const auto firstReward = scene.m_followerCars.size();
    scene.deliver(item, {-92,0,0});
    assert(scene.getDeliveredItemCount() == 1 && scene.getLivingFollowerCount() == firstReward + 3);
    assert(item.getSRT().pos.x == base.x && item.getSRT().pos.z == base.z);

    SRT pose;
    assert(item.getDrawSRT(pose) && pose.pos.x == base.x + 8 && pose.pos.z == base.z + 4);
    assert(pose.scale.x == 2 && pose.scale.y == 3 && pose.scale.z == 4);
    constexpr auto absorb = CollectibleItem::DELIVERY_ABSORB_DURATION_MICROSECONDS;
    scene.m_isPaused = true;
    scene.updateControls(absorb);
    assert(item.getDrawSRT(pose) && pose.pos.x == base.x + 8 && pose.scale.x == 2);
    scene.m_isPaused = false;
    scene.updateControls(absorb / 2);
    assert(item.getDrawSRT(pose) && base.x < pose.pos.x && pose.pos.x < base.x + 8);
    assert(base.z < pose.pos.z && pose.pos.z < base.z + 4 && 0 < pose.scale.x && pose.scale.x < 2);
    scene.updateControls(absorb - absorb / 2 - 1);
    assert(item.getDrawSRT(pose) && scene.m_collisionParticles.bursts == 0);
    for (size_t i = firstReward; i < scene.m_followerCars.size(); ++i)
        assert(!scene.getFollowerDrawSRT(i, pose));

    scene.updateControls(1);
    assert(!item.getDrawSRT(pose) && scene.m_collisionParticles.bursts == 1);
    assert(scene.m_collisionParticles.position.x == base.x && scene.m_collisionParticles.position.z == base.z);
    for (size_t i = firstReward; i < scene.m_followerCars.size(); ++i)
        assert(scene.getFollowerDrawSRT(i, pose) && pose.pos.x == base.x && pose.pos.y == base.y && pose.pos.z == base.z);
    constexpr auto launch = WallScene::REWARD_LAUNCH_DURATION_MICROSECONDS;
    const auto landing = scene.m_followerCars[firstReward]->getSRT();
    scene.updateControls(launch / 2);
    assert(scene.getFollowerDrawSRT(firstReward, pose) && pose.pos.y > landing.pos.y);
    const auto radialDistance = [&](Vector3 p) { return std::hypot(p.x - base.x, p.z - base.z); };
    assert(0 < radialDistance(pose.pos) && radialDistance(pose.pos) < radialDistance(landing.pos));
    scene.updateControls(launch - launch / 2);
    assert(scene.getFollowerDrawSRT(firstReward, pose));
    assert(pose.pos.x == landing.pos.x && pose.pos.y == landing.pos.y && pose.pos.z == landing.pos.z);
    assert(pose.scale.x == landing.scale.x && !scene.m_followerCarStates[firstReward].isLaunchingReward());
    assert(scene.m_collisionParticles.bursts == 1);
    std::cout << "Delivery effects passed: intake, paused timing, center launch, landing, and one burst.\n";
}

void checkFollowerCap() {
    static_assert(WallScene::FOLLOWER_CAR_MAX_COUNT==50);
    WallScene capped;capped.resetProgress(0,1);
    capped.m_isTitle=false;capped.m_gameTimer.start();
    capped.spawnFollowerCars(29,capped.m_playerRespawnPosition,{},true);
    assert(capped.getLivingFollowerCount()==49 && capped.m_totalFollowersAdded==0);
    // Every living state counts, including cars away from the player's formation.
    capped.m_followerCarStates[12].isWaitingForRecall=true;
    capped.m_followerCarStates[13].attachedCollectibleIndex=0;
    capped.m_followerCarStates[14].attachedEnemyIndex=0;
    capped.m_followerCarStates[15].isThrown=true;
    capped.m_followerCarStates[16].isFleeing=true;
    auto* original=capped.m_followerCars[14].get();
    completeDelivery(capped,3,4);
    assert(capped.getLivingFollowerCount()==50 && capped.m_deliveryRewardNotice.followers()==1);
    assert(capped.m_totalFollowersAdded==1);
    capped.updateRewardLaunches(std::numeric_limits<uint64_t>::max());
    assert(capped.m_collisionParticles.bursts==1);
    capped.m_deliveryRewardNotice.reset();
    const auto timeBefore=capped.m_gameTimer.getRemainingMilliseconds();
    completeDelivery(capped,7,10);
    assert(capped.getLivingFollowerCount()==50 && capped.m_followerCars.size()==50);
    assert(capped.m_deliveryRewardNotice.followers()==0 && capped.m_deliveryRewardNotice.followerOpacity()==0);
    assert(capped.m_totalFollowersAdded==1);
    assert(capped.m_gameTimer.getRemainingMilliseconds()==timeBefore+Timer::getSettings().deliveryBonusSeconds*1000);
    capped.updateRewardLaunches(std::numeric_limits<uint64_t>::max());
    assert(capped.m_collisionParticles.bursts==1); // A full cap emits no additional burst.
    // Dead slots are kept for stable IDs, but they no longer consume the living cap.
    for(int i:{20,35,48}) capped.m_followerCars[i].reset();
    assert(capped.getLivingFollowerCount()==47 && capped.m_totalFollowersAdded==1);
    completeDelivery(capped,7,10);
    assert(capped.getLivingFollowerCount()==50 && capped.m_followerCars.size()==53);
    assert(capped.m_deliveryRewardNotice.followers()==3 && capped.m_totalFollowersAdded==4);
    for(int i:{20,35,48}) assert(!capped.m_followerCars[i]);
    assert(capped.m_followerCars[14].get()==original);
    assert(capped.m_followerCarStates[12].isWaitingForRecall);
    assert(capped.m_followerCarStates[13].attachedCollectibleIndex==0);
    assert(capped.m_followerCarStates[14].attachedEnemyIndex==0);
    assert(capped.m_followerCarStates[15].isThrown && capped.m_followerCarStates[16].isFleeing);
    // Carry-over compacts dead slots and keeps all 50 survivors; new games start at 20.
    assert(capped.startStage(5,true));
    assert(capped.getLivingFollowerCount()==50 && capped.m_followerCars.size()==50);
    assert(capped.m_totalFollowersAdded==4);
    capped.resetGame();assert(capped.getLivingFollowerCount()==20 && capped.m_totalFollowersAdded==0);
    // Even a large direct spawn request is bounded before reserving memory.
    capped.spawnFollowerCars(std::numeric_limits<int>::max(),{}, {},false);
    assert(capped.getLivingFollowerCount()==50 && capped.m_followerCars.size()==50);
    for(int amount:{0,-1,3}) capped.spawnFollowerCars(amount,{}, {},false);
    assert(capped.getLivingFollowerCount()==50 && capped.m_followerCars.size()==50);
    std::cout<<"Follower cap passed: 49+3=50, full-cap delivery/timer, casualties/refill, stable IDs, all states, carry-over and reset.\n";
}
void checkGClear() {
    auto& input=CInputManager::GetInstance();
    input.setEnter(false);input.setDigit(-1);input.setMouse(false,0,0);
    for(int floor=0;floor<=WallScene::FINAL_STAGE_NUMBER;++floor) for(int phase=0;phase<3;++phase) {
        WallScene scene;input.setG(false);assert(scene.startStage(floor));scene.m_floorIntro.reset();
        scene.addCargo(1);++scene.m_totalCollectibleItemCount;
        auto& cargo=*scene.m_collectibleItems.back();attachMinimum(cargo);scene.deliver(cargo,{-100,0,0});
        assert(scene.getDeliveredItemCount()==1 && !scene.m_isResult);
        if(phase==1) scene.m_floorIntro.start(scene.m_stageSettings.intro);
        if(phase==2) scene.m_exitConfirmationOpen=true;
        const auto time=scene.m_gameTimer.getRemainingMilliseconds();
        input.setG(true);scene.updateControls(1000000);
        assert(scene.m_isResult && scene.m_isClear && !scene.m_isTitle);
        assert(std::string(scene.getResultTitle())==EXPECTED_CLEAR && scene.m_resultCollectedItemCount==1);
        assert(!scene.m_floorIntro.isActive() && !scene.m_exitConfirmationOpen);
        assert(scene.m_stageNumber==floor && scene.m_gameTimer.getRemainingMilliseconds()==time);
        input.setG(true);scene.updateControls(1000000);
        assert(scene.m_isResult && scene.m_isClear && scene.m_resultCollectedItemCount==1);
        assert(scene.m_gameTimer.getRemainingMilliseconds()==time);
    }
    WallScene scene;scene.resetGame();input.setG(false);input.setG(true);scene.updateControls(0);
    assert(scene.m_isTitle && !scene.m_isResult); // Title ignores G.
    input.setG(false);scene.startStage(1);scene.m_floorIntro.reset();
    ImGui::GetIO().WantCaptureKeyboard=true;input.setG(true);scene.updateControls(0);
    assert(!scene.m_isResult); // Editing debug UI must not trigger the shortcut.
    ImGui::GetIO().WantCaptureKeyboard=false;input.setG(true);scene.updateControls(0);
    assert(!scene.m_isResult); // Holding a previously captured G does not count as a new press.
    input.setG(false);input.setEnter(true);scene.updateControls(0);
    assert(scene.m_isResult && !scene.m_isClear);
    input.setEnter(false);input.setG(true);scene.updateControls(0);
    assert(scene.m_isResult && !scene.m_isClear); // An existing result is not overwritten.
    input.setG(false);
    std::cout<<"G clear shortcut passed: all floors, paused overlays, partial collection, held key, title/result guards and UI capture.\n";
}
int main() {
    // Pause on every floor (including the test floor), in the intro and at the exit.
    auto& pauseInput=CInputManager::GetInstance();
    for(int floor=0;floor<=WallScene::FINAL_STAGE_NUMBER;++floor) {
        WallScene paused;paused.startStage(floor);paused.m_floorIntro.reset();
        paused.m_gameTimer.updateMicroseconds(20000000);
        const auto remaining=paused.m_gameTimer.getRemainingMilliseconds();
        paused.m_deliveryRewardNotice.add(3,10000);
        pauseInput.escape=true;paused.updateControls(5000000);pauseInput.escape=false;
        assert(paused.m_isPaused && paused.m_pauseMenuSelection==0);
        paused.m_pendingTopDownCameraWheelSteps=3;
        pauseInput.setG(true);pauseInput.setDigit(5);paused.updateControls(60000000);
        assert(paused.m_isPaused && !paused.m_isResult && paused.m_stageNumber==floor);
        assert(paused.m_gameTimer.getRemainingMilliseconds()==remaining);
        assert(paused.m_pendingTopDownCameraWheelSteps==0);
        assert(!paused.tryFinishGame(true));
        pauseInput.setG(false);pauseInput.setDigit(-1);
        // Stationary cursor over Continue must not overwrite keyboard selection.
        pauseInput.setMouse(false,640,266);paused.updateControls(0);
        pauseInput.next=true;paused.updateControls(0);pauseInput.next=false;
        assert(paused.m_pauseMenuSelection==1);
        paused.updateControls(0);assert(paused.m_pauseMenuSelection==1);
        pauseInput.up=true;paused.updateControls(0);pauseInput.up=false;
        assert(paused.m_pauseMenuSelection==0);
        pauseInput.up=true;paused.updateControls(0);pauseInput.up=false;
        assert(paused.m_pauseMenuSelection==2); // W wraps upward.
        pauseInput.next=true;paused.updateControls(0);pauseInput.next=false;
        assert(paused.m_pauseMenuSelection==0); // S wraps downward.
        pauseInput.setEnter(true);paused.updateControls(5000000);pauseInput.setEnter(false);
        assert(!paused.m_isPaused && !paused.m_isResult);
        assert(paused.m_gameTimer.getRemainingMilliseconds()==remaining); // Resume frame consumed.
        // Mouse hover and click share the rendered rectangles. Outside clicks do nothing.
        pauseInput.escape=true;paused.updateControls(0);pauseInput.escape=false;
        pauseInput.setMouse(true,10,10);paused.updateControls(0);
        assert(paused.m_isPaused);
        pauseInput.setMouse(false,640,526);paused.updateControls(0);
        assert(paused.m_pauseMenuSelection==2);
        ImGui::GetIO().WantCaptureMouse=true;
        pauseInput.setMouse(true,640,526);paused.updateControls(0);
        assert(paused.m_isPaused && !paused.m_isTitle);
        ImGui::GetIO().WantCaptureMouse=false;
        pauseInput.setMouse(false,640,266);paused.updateControls(0);
        pauseInput.setMouse(true,640,266);paused.updateControls(0);
        assert(!paused.m_isPaused && !paused.m_isResult);
        pauseInput.setMouse(false,0,0);
        // Esc resumes without advancing time or releasing the pending game action.
        pauseInput.escape=true;paused.updateControls(0);paused.updateControls(0);pauseInput.escape=false;
        assert(!paused.m_isPaused);
        // Debug text editing does not open the menu.
        ImGui::GetIO().WantCaptureKeyboard=true;pauseInput.escape=true;paused.updateControls(0);
        pauseInput.escape=false;ImGui::GetIO().WantCaptureKeyboard=false;
        assert(!paused.m_isPaused);
    }
    {
        WallScene paused;paused.startStage(3);paused.m_floorIntro.reset();
        paused.spawnFollowerCars(7,{}, {},false);paused.m_totalFollowersAdded=7;
        paused.startStage(4,true);
        assert(paused.m_stageStartingFollowerCount==27 && paused.m_stageStartingFollowersAdded==7);
        const auto reflection=paused.m_stageReflection;
        paused.m_floorIntro.reset();paused.spawnFollowerCars(5,{}, {},true);
        paused.m_followerCars[0].reset();paused.m_totalFollowersAdded=12;
        paused.m_gameTimer.updateMicroseconds(99000000);
        pauseInput.escape=true;paused.updateControls(0);pauseInput.escape=false;
        pauseInput.next=true;paused.updateControls(0);pauseInput.next=false;
        pauseInput.setEnter(true);paused.updateControls(90000000);pauseInput.setEnter(false);
        assert(!paused.m_isPaused && !paused.m_isTitle && !paused.m_isResult && paused.m_stageNumber==4);
        assert(paused.getLivingFollowerCount()==27 && paused.m_totalFollowersAdded==7);
        assert(paused.m_stageReflection==reflection && paused.getDeliveredItemCount()==0);
        assert(paused.m_floorIntro.isActive() && paused.m_gameTimer.getRemainingMilliseconds()==300000);
        // Intro stays frozen underneath the pause; Esc restores it.
        pauseInput.escape=true;paused.updateControls(10000000);pauseInput.escape=false;
        const auto opacity=paused.m_floorIntro.opacity();paused.updateControls(10000000);
        assert(paused.m_floorIntro.isActive() && paused.m_floorIntro.opacity()==opacity);
        pauseInput.escape=true;paused.updateControls(0);pauseInput.escape=false;
        assert(!paused.m_isPaused && paused.m_floorIntro.isActive());
        paused.m_floorIntro.reset();paused.m_exitConfirmationOpen=true;
        pauseInput.escape=true;paused.updateControls(0);pauseInput.escape=false;
        paused.updateControls(10000000);assert(paused.m_exitConfirmationOpen && paused.m_isPaused);
        // Mouse title action resets the whole run and cannot also start gameplay.
        pauseInput.setMouse(true,640,526);paused.updateControls(10000000);pauseInput.setMouse(false,0,0);
        assert(paused.m_isTitle && !paused.m_isPaused && paused.m_stageNumber==1);
        assert(paused.getLivingFollowerCount()==20 && paused.m_totalFollowersAdded==0);
        pauseInput.escape=true;paused.updateControls(0);pauseInput.escape=false;
        assert(paused.m_isTitle && !paused.m_isPaused);
        paused.m_isTitle=false;paused.m_isResult=true;
        pauseInput.escape=true;paused.updateControls(0);pauseInput.escape=false;
        assert(paused.m_isResult && !paused.m_isPaused);
    }

    checkGClear();
    checkDeliveryEffects();
    checkFollowerCap();
    {
        WallScene healthScene;healthScene.startStage(1);healthScene.m_floorIntro.reset();
        healthScene.m_player->takeContactDamage(10);
        assert(healthScene.tryFinishGame() && healthScene.m_isResult && !healthScene.m_isClear);
        assert(std::string(healthScene.getResultTitle())==EXPECTED_GAME_OVER);
        healthScene.resetGame();assert(healthScene.m_player->getHealth()==10);
    }
    const int normalRequired = CollectibleItem::getSettings().requiredFollowerCount;
    const int enemyRequired = ENEMY_REQUIRED;
    const size_t fullMapFollowers = std::min(WallScene::FOLLOWER_CAR_MAX_COUNT,
        WallScene::FOLLOWER_CAR_INITIAL_COUNT + 7 * normalRequired + 5 * enemyRequired);
    WallScene scene;
    scene.m_enemies.resize(5);
    scene.resetFollowers();
    assert(scene.m_followerCars.size() == WallScene::FOLLOWER_CAR_INITIAL_COUNT);
    matchingSizes(scene);
    // Protect an unrelated follower's active state across vector reallocations.
    scene.m_followerCarStates[15].isThrown = true;
    scene.m_followerCarStates[15].throwTime = 9.0f;
    scene.m_followerCarStates[15].hasDamagedBossThisThrow[0] = true;
    scene.m_followerAvoidSides[15] = -1;
    completeDelivery(scene, 3, 3);
    completeDelivery(scene, 3, 4); // User example: four carriers still award three.
    completeDelivery(scene, 3, 6);
    completeDelivery(scene, 0, normalRequired); // Normal item uses the current configured minimum.
    completeDelivery(scene, 0, normalRequired * 2);
    completeDelivery(scene, 7, 10); // Reads the minimum rather than hard-coding 2/3.
    assert(scene.m_followerCarStates[15].isThrown && scene.m_followerCarStates[15].throwTime == 9.0f);
    assert(scene.m_followerCarStates[15].hasDamagedBossThisThrow[0]);
    assert(scene.m_followerAvoidSides[15] == -1);

    const auto before = scene.m_followerCars.size();
    CollectibleItem cancelled(&scene, 3);
    cancelled.init();
    for (size_t i = 0; i < 3; ++i) assert(cancelled.tryAttachFollower(i));
    cancelled.cancelTransportAndReleaseFollowers();
    scene.deliver(cancelled, scene.m_playerRespawnPosition);
    assert(scene.m_followerCars.size() == before);
    for (size_t i = 0; i < 3; ++i) assert(cancelled.tryAttachFollower(i));
    auto cargoSrt = cancelled.getSRT();
    cargoSrt.pos = scene.m_playerRespawnPosition; // Already inside the arrival circle.
    cancelled.setSRT(cargoSrt);
    scene.deliver(cancelled, {});
    assert(scene.m_followerCars.size() == before + 3);
    scene.deliver(cancelled, {});
    assert(scene.m_followerCars.size() == before + 3);

    // A casualty leaves a stable empty slot; delivery still adds only the minimum.
    scene.m_followerCars[19].reset();
    const auto livingBefore = std::count_if(scene.m_followerCars.begin(), scene.m_followerCars.end(),
        [](const auto& car) { return car != nullptr; });
    completeDelivery(scene, 3, 4);
    assert(!scene.m_followerCars[19]);
    assert(std::count_if(scene.m_followerCars.begin(), scene.m_followerCars.end(),
        [](const auto& car) { return car != nullptr; }) == livingBefore + 3);

    // A new game discards rewards and all old throw/attachment/collision states.
    scene.resetFollowers();
    assert(scene.m_followerCars.size() == WallScene::FOLLOWER_CAR_INITIAL_COUNT);
    matchingSizes(scene);
    for (const auto& state : scene.m_followerCarStates) {
        assert(!state.isThrown && !state.isWaitingForRecall && state.attachedCollectibleIndex == -1);
        for (bool hit : state.hasDamagedBossThisThrow) assert(!hit);
    }
    // Collect the current map using both configurable cargo requirements.
    for (int i = 0; i < 7; ++i) completeDelivery(scene, 0, normalRequired);
    for (int i = 0; i < 5; ++i) completeDelivery(scene, enemyRequired, enemyRequired + 1);
    assert(scene.m_followerCars.size() == fullMapFollowers);
    matchingSizes(scene);
    // Fade and gameplay resumption use the real scene update path; floor changes clear notices.
    scene.startStage(2);scene.m_floorIntro.reset();
    scene.m_deliveryRewardNotice.add(3,10);
    scene.updateControls(1250000);
    assert(scene.m_deliveryRewardNotice.opacity()==.5f);
    scene.updateControls(750000);
    assert(scene.m_deliveryRewardNotice.opacity()==0);
    scene.m_deliveryRewardNotice.add(3,10);scene.startStage(3);
    assert(scene.m_deliveryRewardNotice.opacity()==0);

    // The denominator includes future cargo from enemies from the start.
    scene.resetProgress(7, 5);
    assert(scene.m_totalCollectibleItemCount == 12 && scene.getDeliveredItemCount() == 0);
    assert(scene.m_isTitle && !scene.m_isResult && !scene.tryFinishGame());
    scene.m_isTitle = false;
    scene.m_gameTimer.start();
    scene.m_gameTimer.updateMicroseconds(1000000);
    const auto beforeDeliveries = scene.m_gameTimer.getRemainingMilliseconds();
    const auto bonusMilliseconds = Timer::getSettings().deliveryBonusSeconds * 1000;
    assert(scene.m_deliveryRewardNotice.opacity()==0);
    auto lockedPose = scene.m_player->getSRT();
    lockedPose.pos = scene.m_stageExitPosition;
    scene.m_player->setSRT(lockedPose);
    assert(scene.isPlayerTouchingStageExit() && !scene.tryFinishGame());
    lockedPose.pos = scene.m_playerRespawnPosition;
    scene.m_player->setSRT(lockedPose);
    auto& first = *scene.m_collectibleItems.front();
    assert(first.tryAttachFollower(0));
    scene.deliver(first, {-100,0,0}); // Too few carriers: still 0/12.
    assert(scene.getDeliveredItemCount() == 0 && !scene.m_isResult);
    for (int f = 1; f < first.getRequiredFollowerCount(); ++f) assert(first.tryAttachFollower(f));
    scene.deliver(first, {}); // Transport started, but not home yet.
    assert(scene.getDeliveredItemCount() == 0);
    first.cancelTransportAndReleaseFollowers();
    scene.deliver(first, {-100,0,0}); // Cancellation must not count as delivery.
    assert(scene.getDeliveredItemCount() == 0);

    assert(scene.m_gameTimer.getRemainingMilliseconds() == beforeDeliveries);
    for (size_t i = 0; i < 7; ++i) {
        auto& item = *scene.m_collectibleItems[i];
        attachMinimum(item, 1);
        scene.deliver(item, {-100,0,0});
        assert(scene.getDeliveredItemCount() == i + 1 && !scene.m_isResult);
        scene.deliver(item, {}); // Repeated frames must not increment progress again.
        assert(scene.getDeliveredItemCount() == i + 1);
        assert(scene.m_gameTimer.getRemainingMilliseconds() == beforeDeliveries + (i + 1) * bonusMilliseconds);
        assert(scene.m_deliveryRewardNotice.seconds()==(i+1)*Timer::getSettings().deliveryBonusSeconds);
        assert(scene.m_deliveryRewardNotice.followers()==(i+1)*normalRequired);
    }
    assert(scene.getDeliveredItemCount() == 7 && !scene.tryFinishGame());
    for (int i = 0; i < 5; ++i) {
        scene.addCargo(enemyRequired); // Defeat spawns cargo; total stays 12.
        assert(scene.m_totalCollectibleItemCount == 12);
        assert(scene.getDeliveredItemCount() == static_cast<size_t>(7 + i));
        assert(!scene.tryFinishGame()); // Defeating the final enemy alone is not clear.
        auto& item = *scene.m_collectibleItems.back();
        attachMinimum(item, 1);
        scene.deliver(item, {-100,0,0});
        assert(scene.getDeliveredItemCount() == static_cast<size_t>(8 + i));
        assert(!scene.m_isResult); // Full delivery only unlocks the exit.
    }
    assert(scene.isStageExitUnlocked() && !scene.tryFinishGame());
    const auto finalStagePose = scene.m_player->getSRT();
    auto exitPose = finalStagePose; exitPose.pos = scene.m_stageExitPosition;
    const float playerRadius = scene.getPlayerFootprint().radius;
    exitPose.pos.x += scene.m_stageExitRadius + playerRadius + .02f;
    scene.m_player->setSRT(exitPose);
    assert(!scene.isPlayerTouchingStageExit() && !scene.tryFinishGame());
    scene.m_playerCollisionScale=WallScene::DEFAULT_PLAYER_MODEL_SCALE*1.5f;
    assert(scene.isPlayerTouchingStageExit());
    scene.m_playerCollisionScale=WallScene::DEFAULT_PLAYER_MODEL_SCALE;
    exitPose.pos.x -= .03f;
    scene.m_player->setSRT(exitPose);
    assert(scene.isPlayerTouchingStageExit() && scene.tryFinishGame());
    assert(scene.m_isClear && scene.m_resultCollectedItemCount == 12);
    assert(scene.m_gameTimer.getRemainingMilliseconds() == beforeDeliveries + 12 * bonusMilliseconds);
    assert(std::string(scene.getResultTitle()) == EXPECTED_CLEAR);
    assert(!scene.m_gameTimer.hasExpired()); // Full collection ends the game early.
    assert(scene.m_followerCars.size() == fullMapFollowers); // Last delivery's reward was applied.
    const auto resultCount = scene.m_resultCollectedItemCount;
    assert(scene.tryFinishGame() && scene.m_resultCollectedItemCount == resultCount);

    // All five floors: collection unlocks the goal; only floor 5 finishes the run.
    WallScene nextStage;
    assert(!nextStage.startStage(-1) && !nextStage.startStage(6));
    auto& controls=CInputManager::GetInstance();
    const size_t itemCounts[]{1,4,6,7,4}, enemyCounts[]{1,0,6,5,6};
    for(const int casualties:{0,2}) {
        nextStage.resetGame();assert(nextStage.m_isTitle);
        assert(nextStage.startStage(1));
        size_t living=20, addedTotal=0;
        for(int floor=1;floor<=WallScene::FINAL_STAGE_NUMBER;++floor) {
            assert(nextStage.m_stageNumber==floor && !nextStage.m_isResult);
            assert(nextStage.getLivingFollowerCount()==living && nextStage.m_totalFollowersAdded==addedTotal);
            assert(nextStage.getDeliveredItemCount()==0);
            assert(nextStage.m_totalCollectibleItemCount==itemCounts[floor-1]+enemyCounts[floor-1]);
            assert(nextStage.m_gameTimer.getRemainingMilliseconds()==300000);
            assert(nextStage.m_floorIntro.isActive());
            controls.setEnter(false);nextStage.updateControls(2200000);
            assert(!nextStage.m_floorIntro.isActive());
            auto pose=nextStage.m_player->getSRT();pose.pos=nextStage.m_stageExitPosition;nextStage.m_player->setSRT(pose);
            assert(!nextStage.tryFinishGame());
            pose.pos=nextStage.m_playerRespawnPosition;nextStage.m_player->setSRT(pose);
            const auto livingBeforeDeliveries=living;
            for(size_t i=0;i<itemCounts[floor-1];++i) {
                auto& cargo=*nextStage.m_collectibleItems[i];attachMinimum(cargo);nextStage.deliver(cargo,{-100,0,0});
            }
            for(size_t i=0;i<enemyCounts[floor-1];++i) {
                nextStage.m_enemies[i].reset();nextStage.addCargo(enemyRequired);
                auto& cargo=*nextStage.m_collectibleItems.back();attachMinimum(cargo);nextStage.deliver(cargo,{-100,0,0});
            }
            living=std::min(static_cast<size_t>(WallScene::FOLLOWER_CAR_MAX_COUNT),
                living+itemCounts[floor-1]*normalRequired+enemyCounts[floor-1]*enemyRequired);
            addedTotal+=living-livingBeforeDeliveries;
            assert(nextStage.getLivingFollowerCount()==living && nextStage.isStageExitUnlocked());
            assert(nextStage.m_totalFollowersAdded==addedTotal);
            assert(nextStage.m_gameTimer.getRemainingMilliseconds()==300000+
                (itemCounts[floor-1]+enemyCounts[floor-1])*bonusMilliseconds);
            assert(!nextStage.tryFinishGame()); // Collection alone never advances a floor.
            for(int i=0;i<casualties;++i) nextStage.m_followerCars[i*2].reset();
            living-=casualties;
            pose.pos=nextStage.m_stageExitPosition;nextStage.m_player->setSRT(pose);
            assert(nextStage.tryFinishGame());
            if(floor==WallScene::FINAL_STAGE_NUMBER) {assert(nextStage.m_isClear && nextStage.m_isResult);break;}
            assert(nextStage.m_exitConfirmationOpen && !nextStage.m_isResult);
            const auto remaining=nextStage.m_gameTimer.getRemainingMilliseconds();
            controls.setMouse(true,10,10);nextStage.updateControls(1000000);
            assert(nextStage.m_exitConfirmationOpen && nextStage.m_gameTimer.getRemainingMilliseconds()==remaining);
            if(casualties==0) {
                controls.setMouse(false,640,480);controls.setMouse(true,640,480);
            } else {
                controls.setMouse(false,10,10);controls.next=true;nextStage.updateControls(1000000);controls.next=false;
                assert(!nextStage.m_exitConfirmationProceed && nextStage.m_exitConfirmationOpen);
                controls.setEnter(true);
            }
            nextStage.updateControls(1000000);controls.setEnter(false);controls.setMouse(false,640,480);
            assert(!nextStage.m_exitConfirmationOpen && nextStage.m_stageNumber==floor);
            assert(!nextStage.tryFinishGame());
            pose.pos=nextStage.m_playerRespawnPosition;nextStage.m_player->setSRT(pose);nextStage.tryFinishGame();
            pose.pos=nextStage.m_stageExitPosition;nextStage.m_player->setSRT(pose);assert(nextStage.tryFinishGame());
            if(casualties==0) controls.setMouse(true,640,360); else controls.setEnter(true);
            nextStage.updateControls(1000000);
            controls.setMouse(false,640,360);controls.setEnter(casualties!=0);
            nextStage.updateControls(0); // Holding confirmation cannot end the new floor.
            controls.setEnter(false);
            assert(nextStage.m_stageNumber==floor+1 && nextStage.getLivingFollowerCount()==living);
            assert(!nextStage.m_exitConfirmationOpen && !nextStage.m_exitConfirmationDismissed);
        }
    }
    // Exit confirmation uses W/S selection + Enter, keeps mouse support and freezes the game.
    for(int floor=1;floor<WallScene::FINAL_STAGE_NUMBER;++floor) {
        WallScene confirm;confirm.startStage(floor);confirm.m_floorIntro.reset();
        confirm.m_totalCollectibleItemCount=1;confirm.m_enemies.clear();confirm.m_collectibleItems.clear();
        confirm.addCargo(0);auto& item=*confirm.m_collectibleItems.back();attachMinimum(item);
        confirm.deliver(item,{-100,0,0});
        auto pose=confirm.m_player->getSRT();pose.pos=confirm.m_stageExitPosition;confirm.m_player->setSRT(pose);
        controls.setEnter(false);controls.setMouse(false,640,360);
        assert(confirm.tryFinishGame() && confirm.m_exitConfirmationOpen && confirm.m_exitConfirmationProceed);
        const auto remaining=confirm.m_gameTimer.getRemainingMilliseconds();
        controls.cancel=true;confirm.updateControls(1000000);controls.cancel=false;
        assert(confirm.m_exitConfirmationOpen && confirm.m_exitConfirmationProceed); // N no longer dismisses.
        controls.next=true;confirm.updateControls(1000000);controls.next=false;
        assert(!confirm.m_exitConfirmationProceed);
        confirm.updateControls(1000000); // Stationary pointer over Proceed cannot override keyboard selection.
        assert(!confirm.m_exitConfirmationProceed && confirm.m_gameTimer.getRemainingMilliseconds()==remaining);
        controls.up=true;confirm.updateControls(0);controls.up=false;
        assert(confirm.m_exitConfirmationProceed);
        controls.up=true;confirm.updateControls(0);controls.up=false;
        assert(!confirm.m_exitConfirmationProceed); // W wraps between the two choices.
        ImGui::GetIO().WantCaptureKeyboard=true;
        controls.next=true;controls.setEnter(true);confirm.updateControls(1000000);
        controls.next=false;controls.setEnter(false);ImGui::GetIO().WantCaptureKeyboard=false;
        assert(confirm.m_exitConfirmationOpen && !confirm.m_exitConfirmationProceed);
        ImGui::GetIO().WantCaptureMouse=true;
        controls.setMouse(true,640,360);confirm.updateControls(1000000);
        assert(confirm.m_exitConfirmationOpen && !confirm.m_exitConfirmationProceed);
        controls.setMouse(false,640,360);ImGui::GetIO().WantCaptureMouse=false;
        controls.setEnter(true);confirm.updateControls(1000000);controls.setEnter(false);
        assert(!confirm.m_exitConfirmationOpen && confirm.m_stageNumber==floor && !confirm.m_isResult);
        assert(!confirm.tryFinishGame()); // Remain on the circle after selecting Back.
        pose.pos=confirm.m_playerRespawnPosition;confirm.m_player->setSRT(pose);confirm.tryFinishGame();
        pose.pos=confirm.m_stageExitPosition;confirm.m_player->setSRT(pose);assert(confirm.tryFinishGame());
        assert(confirm.m_exitConfirmationProceed); // Every fresh confirmation starts on Proceed.
        controls.setMouse(false,640,480);confirm.updateControls(0);assert(!confirm.m_exitConfirmationProceed);
        controls.setMouse(false,640,360);confirm.updateControls(0);assert(confirm.m_exitConfirmationProceed);
        const auto living=confirm.getLivingFollowerCount();
        controls.setEnter(true);confirm.updateControls(1000000);
        assert(confirm.m_stageNumber==floor+1 && confirm.getLivingFollowerCount()==living);
        controls.setEnter(true);confirm.updateControls(0);controls.setEnter(false);
        assert(confirm.m_floorIntro.isActive() && !confirm.m_isResult);
    }
    std::cout<<"Exit confirmation passed: W/S wrap, selected Enter action, mouse, N removal, UI capture, pause and all floor transitions.\n";
    // Debug digits are edge-triggered, reset stage state, and are ignored by title/result/UI input.
    nextStage.resetGame();controls.setDigit(3);nextStage.updateControls(0);
    assert(nextStage.m_isTitle && nextStage.m_stageNumber==1);
    controls.setDigit(-1);nextStage.startStage(1);
    controls.setDigit(0);nextStage.updateControls(0);
    assert(nextStage.m_stageNumber==0 && !nextStage.m_floorIntro.isActive());
    assert(nextStage.getLivingFollowerCount()==20 && !nextStage.m_isResult);
    assert(!nextStage.isStageExitUnlocked());
    const auto testTime=nextStage.m_gameTimer.getRemainingMilliseconds();
    controls.setDigit(-1);nextStage.updateControls(600000000);
    assert(!nextStage.m_isResult && !nextStage.m_exitConfirmationOpen);
    assert(nextStage.m_gameTimer.getRemainingMilliseconds()==testTime);
    // Explicit Enter still opens the result; a restart returns to normal floor 1.
    controls.setEnter(true);nextStage.updateControls(0);assert(nextStage.m_isResult);
    controls.setEnter(false);nextStage.resetGame();nextStage.startStage(1);
    for(int digit:{5,4,2,3,1,2}) {
        nextStage.m_exitConfirmationOpen=true;
        nextStage.m_followerCars[0].reset();nextStage.m_gameTimer.updateMicroseconds(10000000);
        controls.setDigit(digit);nextStage.updateControls(0);
        assert(nextStage.m_stageNumber==digit && nextStage.m_floorIntro.isActive());
        assert(nextStage.getLivingFollowerCount()==20 && nextStage.getDeliveredItemCount()==0);
        assert(!nextStage.m_exitConfirmationOpen && nextStage.m_gameTimer.getRemainingMilliseconds()==300000);
        controls.setDigit(digit);nextStage.updateControls(2200000);
        assert(!nextStage.m_floorIntro.isActive()); // Held digit does not restart introduction.
        controls.setDigit(-1);
    }
    ImGui::GetIO().WantCaptureKeyboard=true;controls.setDigit(5);nextStage.updateControls(0);
    assert(nextStage.m_stageNumber==2);
    ImGui::GetIO().WantCaptureKeyboard=false;controls.setDigit(-1);controls.setDigit(6);nextStage.updateControls(0);
    assert(nextStage.m_stageNumber==2);
    controls.setDigit(-1);nextStage.m_isResult=true;controls.setDigit(1);nextStage.updateControls(0);
    assert(nextStage.m_stageNumber==2 && nextStage.m_isResult);
    controls.setDigit(-1);
    nextStage.resetGame();
    assert(nextStage.m_stageNumber == 1 && nextStage.getLivingFollowerCount() == 20);
    assert(nextStage.m_totalCollectibleItemCount == 2 && nextStage.getDeliveredItemCount() == 0);
    // Full collection does not protect the player from time running out en route to the exit.
    nextStage.resetProgress(1, 0); nextStage.m_isTitle = false; nextStage.m_gameTimer.start();
    auto& lateCargo = *nextStage.m_collectibleItems.front();
    attachMinimum(lateCargo);
    nextStage.deliver(lateCargo, {-100,0,0});
    assert(nextStage.isStageExitUnlocked() && !nextStage.m_isResult);
    nextStage.m_gameTimer.updateMicroseconds(nextStage.m_gameTimer.getRemainingMilliseconds() * 1000);
    auto latePose = nextStage.m_player->getSRT(); latePose.pos = nextStage.m_stageExitPosition;
    nextStage.m_player->setSRT(latePose);
    assert(nextStage.tryFinishGame() && !nextStage.m_isClear);
    assert(std::string(nextStage.getResultTitle()) == EXPECTED_TIME_UP);

    // Restart clears progress/outcome as well as rewards and the timer.
    scene.resetProgress(7, 5);
    assert(scene.m_isTitle && !scene.m_isResult && !scene.m_isClear);
    assert(!scene.m_floorIntro.isActive());
    assert(scene.m_resultCollectedItemCount == 0 && scene.getDeliveredItemCount() == 0);
    assert(scene.m_totalCollectibleItemCount == 12 && scene.m_gameTimer.getDisplayText() == Timer().getDisplayText());
    assert(scene.m_followerCars.size() == WallScene::FOLLOWER_CAR_INITIAL_COUNT);
    scene.m_isTitle = false;
    scene.m_gameTimer.start();
    auto& timeoutCargo = *scene.m_collectibleItems.front();
    attachMinimum(timeoutCargo);
    scene.deliver(timeoutCargo, {-100,0,0});
    scene.m_gameTimer.updateMicroseconds(scene.m_gameTimer.getRemainingMilliseconds() * 1000);
    assert(scene.tryFinishGame() && scene.m_isResult && !scene.m_isClear);
    assert(scene.m_resultCollectedItemCount == 1 && scene.m_totalCollectibleItemCount == 12);
    assert(std::string(scene.getResultTitle()) == EXPECTED_TIME_UP);

    // Title remains idle even when no followers are present yet.
    scene.resetProgress(7, 5);
    for (auto& car : scene.m_followerCars) car.reset();
    scene.checkAfterGameplay();
    assert(!scene.m_isResult);

    // Finish a delivery, then lose every car including those earned as rewards.
    scene.resetProgress(7, 5);
    scene.m_isTitle = false;
    scene.m_gameTimer.start();
    auto& wipeoutCargo = *scene.m_collectibleItems.front();
    attachMinimum(wipeoutCargo);
    scene.deliver(wipeoutCargo, {-100,0,0});
    assert(scene.getLivingFollowerCount() == size_t(20 + normalRequired) && scene.getDeliveredItemCount() == 1);
    for (size_t i = 0; i + 1 < scene.m_followerCars.size(); ++i) scene.m_followerCars[i].reset();
    // A waiting, thrown or attached survivor still counts as alive.
    for (int mode = 0; mode < 3; ++mode) {
        auto& survivor = scene.m_followerCarStates.back();
        survivor.isWaitingForRecall = mode == 0;
        survivor.isThrown = mode == 1;
        survivor.attachedCollectibleIndex = mode == 2 ? 1 : -1;
        scene.checkAfterGameplay();
        assert(scene.getLivingFollowerCount() == 1 && !scene.m_isResult);
    }
    scene.m_followerCars.back().reset();
    scene.checkAfterGameplay(); // Same completion call as the end of WallScene::update.
    assert(scene.getLivingFollowerCount() == 0 && !scene.m_followerCars.empty());
    assert(scene.m_isResult && !scene.m_isClear && !scene.m_gameTimer.hasExpired());
    assert(std::string(scene.getResultTitle()) == EXPECTED_GAME_OVER);
    assert(scene.m_resultCollectedItemCount == 1 && scene.m_totalCollectibleItemCount == 12);
    assert(scene.tryFinishGame() && scene.m_resultCollectedItemCount == 1);

    scene.resetProgress(7, 5);
    assert(scene.getLivingFollowerCount() == 20 && !scene.m_isResult && !scene.m_isClear);
    assert(scene.m_gameTimer.getDisplayText() == Timer().getDisplayText() && scene.getDeliveredItemCount() == 0);

    // An empty/uninitialized map must not immediately clear with 0/0.
    scene.resetProgress(0, 0);
    scene.m_isTitle = false;
    scene.m_gameTimer.start();
    assert(!scene.tryFinishGame());
    scene.m_gameTimer.updateMicroseconds(scene.m_gameTimer.getRemainingMilliseconds() * 1000);
    assert(scene.tryFinishGame() && !scene.m_isClear);

    // A fresh left click skips each phase on every floor without advancing gameplay that frame.
    {
        auto& skipInput=CInputManager::GetInstance();
        skipInput.setEnter(false);skipInput.setDigit(-1);
        for(int floor=1;floor<=WallScene::FINAL_STAGE_NUMBER;++floor) for(uint64_t elapsed:{0ULL,800000ULL,1800000ULL}) {
            skipInput.setMouse(true,100,100); // Button already held when entering the floor.
            scene.startStage(floor);
            skipInput.setMouse(true,100,100);
            scene.updateControls(elapsed);
            assert(scene.m_floorIntro.isActive()); // Holding never auto-skips a new introduction.
            skipInput.setMouse(false,100,100);
            skipInput.setMouse(true,100,100);
            scene.updateControls(500000);
            assert(!scene.m_floorIntro.isActive() && scene.m_floorIntro.opacity()==0);
            assert(!scene.m_isResult && !scene.m_isTitle && scene.m_gameTimer.getRemainingMilliseconds()==300000);
            skipInput.setMouse(true,100,100);
            scene.updateControls(1000000);
            assert(scene.m_gameTimer.getRemainingMilliseconds()==299000);
            skipInput.setMouse(false,100,100);
        }
        // Entering the first floor from the title uses the same skip behavior.
        scene.resetGame();skipInput.setEnter(true);scene.updateControls(0);skipInput.setEnter(false);
        assert(scene.m_floorIntro.isActive());
        skipInput.setMouse(true,100,100);scene.updateControls(16667);
        assert(!scene.m_floorIntro.isActive() && !scene.m_isResult);
        skipInput.setMouse(false,100,100);
    }

    // Run the real title/result guards and gameplay completion block with edge-triggered Enter.
    scene.resetGame();
    auto& input = CInputManager::GetInstance();
    input.setEnter(true);
    scene.updateControls(16667);
    assert(!scene.m_isTitle && !scene.m_isResult); // Starting Enter must not also end the game.
    input.setEnter(true);
    scene.updateControls(16667);
    assert(!scene.m_isResult); // Holding the starting Enter continues gameplay.
    input.setEnter(false);
    scene.updateControls(16667);
    assert(scene.m_floorIntro.isActive());
    assert(scene.m_gameTimer.getRemainingMilliseconds()==300000);
    input.setEnter(true); // Ignore a fresh Enter during the intro too.
    scene.updateControls(16667);
    assert(!scene.m_isResult && scene.m_floorIntro.isActive());
    input.setEnter(false);
    scene.updateControls(2200000);
    assert(!scene.m_floorIntro.isActive() && !scene.m_isResult);
    assert(scene.m_gameTimer.getRemainingMilliseconds()==300000);
    auto& manualCargo = *scene.m_collectibleItems.front();
    attachMinimum(manualCargo);
    scene.deliver(manualCargo, {-100,0,0});
    input.setEnter(true);
    scene.updateControls(16667);
    assert(scene.m_isResult && !scene.m_isClear && !scene.m_gameTimer.hasExpired());
    assert(scene.m_resultCollectedItemCount == 1 && scene.m_totalCollectibleItemCount == 2);
    assert(std::string(scene.getResultTitle()) == "FINISHED");
    const auto stoppedTime = scene.m_gameTimer.getRemainingMilliseconds();
    for (int frame = 0; frame < 3; ++frame) {
        input.setEnter(true);
        scene.updateControls(1000000);
        assert(scene.m_isResult && !scene.m_isTitle);
        assert(scene.m_gameTimer.getRemainingMilliseconds() == stoppedTime);
    }
    input.setEnter(false);
    scene.updateControls(16667);
    assert(scene.m_isResult);
    input.setEnter(true);
    scene.updateControls(16667);
    assert(scene.m_isTitle && !scene.m_isResult && !scene.m_isClear);
    assert(!scene.m_floorIntro.isActive());
    assert(scene.getLivingFollowerCount() == 20 && scene.getDeliveredItemCount() == 0);
    assert(scene.m_gameTimer.getDisplayText() == Timer().getDisplayText());
    input.setEnter(true);
    scene.updateControls(1000000);
    assert(scene.m_isTitle && !scene.m_isResult); // Returning Enter must not restart immediately.
    input.setEnter(false);
    scene.updateControls(16667);
    input.setEnter(true);
    scene.updateControls(16667);
    assert(!scene.m_isTitle && !scene.m_isResult);


    // Corpse activation uses only gameplay time; title, intro, confirmation and results all pause it.
    {
        WallScene paused;paused.resetProgress(0,0);
        auto corpse=std::make_unique<CollectibleItem>(&paused,3,CollectibleItem::VisualType::DefeatedEnemy,1000000);
        corpse->init();auto& delayed=*corpse;paused.m_collectibleItems.push_back(std::move(corpse));
        paused.m_totalCollectibleItemCount=1;
        input.setEnter(false);input.setDigit(-1);input.setMouse(false,0,0);
        paused.updateControls(5000000);assert(delayed.isTransportLocked());
        input.setEnter(true);paused.updateControls(0);input.setEnter(false);
        paused.updateControls(5000000);assert(delayed.isTransportLocked() && !paused.m_floorIntro.isActive());
        paused.m_exitConfirmationOpen=true;paused.updateControls(5000000);assert(delayed.isTransportLocked());
        paused.m_exitConfirmationOpen=false;
        paused.updateControls(999999);assert(delayed.isTransportLocked() && !delayed.tryAttachFollower(0));
        paused.m_isResult=true;paused.updateControls(5000000);assert(delayed.isTransportLocked());
        paused.m_isResult=false;paused.updateControls(1);assert(delayed.isAcceptingFollowers());
    }

    std::cout << "Delivery/progress checks passed: minimum counts, overstaffing, one-time rewards, "
                 "cancel/reconnect, growth using configured rewards, preserved states, base spawns and restart.\n";
    std::cout << "Collection results passed: fixed 12-item total, 0/12 through 12/12, "
                 "unlocked exit contact, timeout, last-follower game over, manual Enter finish, held keys, "
                 "result labels, restart and empty-map guard.\n";
}
'''

enemy_source = (root / "gameobject/enemy.cpp").read_text(encoding="utf-8-sig")
enemy_required = re.search(r"(\d+),\s*// defeatedCollectibleRequiredFollowerCount:", enemy_source)[1]
harness = harness.replace("ENEMY_REQUIRED", enemy_required)
labels = re.findall(r'"(?:[^"\\]|\\.)*"', result_title)
for marker, value in zip(("EXPECTED_CLEAR", "EXPECTED_GAME_OVER", "EXPECTED_TIME_UP"), labels):
    harness = harness.replace(marker, value)

state_declarations = "\n".join(declaration(name) for name in
    ("BREAKABLE_WALL_COUNT", "FOLLOWER_CAR_INITIAL_COUNT", "FOLLOWER_CAR_MAX_COUNT", "START_STAGE_NUMBER", "FINAL_STAGE_NUMBER", "REWARD_LAUNCH_DURATION_MICROSECONDS",
     "m_stage", "m_stageSettings", "m_stageReflection", "m_stageRandom", "m_stageNumber", "m_stageStartingFollowerCount", "m_stageStartingFollowersAdded", "m_isPaused", "m_pauseMenuSelection", "m_pauseMouseX", "m_pauseMouseY", "m_pendingTopDownCameraWheelSteps", "m_stageExitPosition", "m_stageExitRadius", "m_exitConfirmationOpen", "m_exitConfirmationDismissed", "m_exitConfirmationProceed", "m_exitConfirmationMouseX", "m_exitConfirmationMouseY", "m_followerCars", "m_enemies",
     "m_throwingFollowerIndex", "m_heldFollowerPosition", "m_committedThrowAim",
     "DEFAULT_PLAYER_MODEL_SCALE", "m_playerCollisionScale",
     "m_collectibleItems", "m_isTitle", "m_isResult", "m_isClear", "m_gameTimer", "m_deliveryRewardNotice", "m_floorIntro",
     "m_totalCollectibleItemCount", "m_resultCollectedItemCount", "m_totalFollowersAdded"))
state_declarations += "\n    using StageInitializer = void (WallScene::*)();\n" + declaration("m_stageInitializers")
state_declarations += "\n" + block(header, "struct FollowerCarState") + ";\n"
state_declarations += "\n".join(declaration(name) for name in ("m_followerCarStates", "m_followerAvoidSides"))
for marker, code in {"PLAYER_HEALTH_CODE": player_health_logic(), "CONFIRM_BUTTON_RECT": block(scene,"D2D1_RECT_F getExitConfirmationButtonRect") + "\n" + block(scene,"bool containsExitConfirmationButton") + "\n" + block(scene,"D2D1_RECT_F getPauseMenuButtonRect"), "DECLARATIONS": state_declarations, "RESET": reset_growth,
                     "MINIMUM": minimum, "DELIVERY": delivery, "SPAWN": spawn,
                     "RESET_PROGRESS": reset_progress, "RESET_TOTAL": reset_total,
                     "FINISH_UPDATE": finish_update, "PROGRESS_METHODS": progress_methods,
                     "RESULT_TITLE": result_title, "RESULT_INPUT": result_input,
                     "TITLE_INPUT": title_input, "GAME_INPUT": game_input}.items():
    harness = harness.replace("\n" + marker + "\n", "\n" + code + "\n")

with tempfile.TemporaryDirectory(prefix="delivery-rewards-") as temporary:
    directory = Path(temporary)
    (directory / "gameobject").mkdir()
    (directory / "system").mkdir()
    (directory / "scene").mkdir()
    (directory / "scene/Stage.h").write_bytes((root / "scene/Stage.h").read_bytes())
    (directory / "gameobject/gameobject.h").write_text(engine + player_capsule_types())
    for name in ("IScene.h", "commontypes.h"):
        (directory / "system" / name).write_text('#pragma once\n#include "../gameobject/gameobject.h"\n')
    for name in ("player.h", "CollectibleItem.cpp", "CollectibleItem.h", "FollowerCar.cpp", "FollowerCar.h"):
        (directory / "gameobject" / name).write_bytes((root / "gameobject" / name).read_bytes())
    for name in ("DeliveryRewardNotice.h", "Timer.cpp", "Timer.h", "FloorIntro.h", "EnemyNavigation.h", "TransportNavigation.h"):
        (directory / "system" / name).write_bytes((root / "system" / name).read_bytes())
    source = directory / "check.cpp"
    source.write_text(harness)
    executable = directory / "check"
    subprocess.run(["g++", "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
        "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-g", "-I", temporary,
        str(source), str(directory / "gameobject/CollectibleItem.cpp"),
        str(directory / "gameobject/FollowerCar.cpp"), str(directory / "system/Timer.cpp"),
        "-o", str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
