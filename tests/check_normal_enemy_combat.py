"""実際の通常敵の対象選択と攻撃、およびシーン内の被害処理をコンパイルする。

DirectXと従来の敵の移動・描画だけをスタブ化する。Python 3とg++で実行し、
マイクロ秒単位の時間、最も近い被害車、壁、初期化、運搬を確認する。
"""
from pathlib import Path
import ast
import re
import subprocess
import tempfile
from player_test_support import player_capsule_logic, player_capsule_types

root = Path(__file__).resolve().parent.parent
scene = (root / 'scene/WallScene.cpp').read_text(encoding='utf-8-sig')
header = (root / 'scene/WallScene.h').read_text(encoding='utf-8-sig')
enemy = (root / 'gameobject/enemy.cpp').read_text(encoding='utf-8-sig')


def block(source, marker):
    start = source.index(marker)
    opening = source.index('{', start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


# 既存のエンジン用テストダブルを、そのテスト本体を実行せずに共有する。
module = ast.parse((root / 'tests/check_chase_enemy.py').read_text())
engine = next(ast.literal_eval(n.value) for n in module.body
              if isinstance(n, ast.Assign) and any(
                  isinstance(t, ast.Name) and t.id == 'engine' for t in n.targets))
from enemy_test_support import enemy_logic
enemy_code = enemy_logic()
names = ('m_deliveryRewardNotice', 'm_enemies', 'm_bossEnemyHealth', 'm_followerCars', 'm_followerCarStates',
         'm_followerAvoidSides', 'm_collectibleItems', 'm_collectibleTransportRoutes',
         'm_bridgeReservedBoards', 'm_boardRoutes',
         'm_enemyChaseRoutes', 'm_bossEnemyTargetIndices', 'm_aimedFollowerIndex', 'm_isAimingThrow',
         'DEFAULT_PLAYER_MODEL_SCALE', 'm_playerCollisionScale',
         'm_throwingFollowerIndex', 'm_heldFollowerPosition', 'm_committedThrowAim')
declarations = re.search(r'[^\n]*BREAKABLE_WALL_COUNT =[^;]+;', header)[0] + '\n'
declarations += block(header, 'struct FollowerCarState') + ';\n'
declarations += '\n'.join(re.search(r'[^\n]*\b' + n + r'[^;]*;', header)[0] for n in names)
a = scene.index('\t\tstd::vector<EnemyFollowerTarget> followerTargets;')
b = scene.index('\n\t\tif (!hasChaseTarget)', a)
combat = scene[a:b]
return_start = block(scene[b:], 'if (!hasChaseTarget)')
start = scene.index('SRT afterBossSrt = beforeBossSrt;', b)
navigation = scene[start:scene.index('Vector3 jumpStartPosition;', start)]
start = scene.index('const Vector3 facingDirection =', start)
facing = scene[start:scene.index('afterBossSrt.pos.x =', start)]
direction_helpers = '\n'.join(block(scene, m) for m in ('float lengthXZ(', 'Vector3 normalizeXZ('))
dead = block(scene, 'if (m_bossEnemyHealth[bossIndex] <= 0)')
methods = '\n'.join(block(scene, m) for m in (
    'void WallScene::removeFollower(', 'size_t WallScene::getLivingFollowerCount()',
    'SRT WallScene::getFollowerContactSRT(')) + '\n' + player_capsule_logic()
harness = r'''
#include <array>
#include <cassert>
#include <iostream>
#include <memory>
#include <limits>
#include "gameobject/enemy.h"
#include "gameobject/BreathEnemy.h"
#include "system/DeliveryRewardNotice.h"
#include "gameobject/FollowerCar.h"
#include "gameobject/CollectibleItem.h"
#include "system/EnemyNavigation.h"
ENEMY_CODE
DIRECTION_HELPERS
void enemy::update(uint64_t) {}
void enemy::draw(uint64_t) {}
void enemy::dispose() {}
constexpr int BOSS_TARGET_NONE = -2;
struct WallScene : IScene {
DECLARATIONS
    Sphere m_carLocalSphere{{}, 1};
    std::unique_ptr<gameobject> m_player = std::make_unique<gameobject>(this);
    HumanActor m_playerModel;
    GM31::GE::Collision::BoundingCapsule getPlayerCollisionCapsule(const Vector3&, float) const;
    Sphere getPlayerFootprint() const;
    SRT getFollowerContactSRT(size_t followerIndex) const;
    void removeFollower(size_t);
    void startFollowerEscape(size_t i) {m_followerCarStates[i].isFleeing=true;}
    size_t getLivingFollowerCount() const;
    void combat(uint64_t deltatime, const std::vector<TransportNavigation::Wall>& enemyNavigationWalls = {}) {
        const auto chasePlayerSphere = getPlayerFootprint();
        for (size_t bossIndex = 0; bossIndex < m_enemies.size(); ++bossIndex) {
            auto& bossEnemy = m_enemies[bossIndex];
            auto* breathEnemy = dynamic_cast<BreathEnemy*>(bossEnemy.get());
DEAD
ANIMATION_UPDATE
            const auto& enemySettings = bossEnemy->settings();
            const SRT beforeBossSrt = bossEnemy->getSRT();
            const Sphere beforeBossSphere = transformBSphere(m_carLocalSphere, beforeBossSrt);
            int& targetIndex = m_bossEnemyTargetIndices[bossIndex];
            bool hasChaseTarget = false;
            Sphere chaseTargetSphere{};
            Vector3 chaseTargetPosition{};
            auto loadChaseTarget = [&](int index) {
                if (index==-1) chaseTargetSphere=chasePlayerSphere;
                else if(index>=0 && size_t(index)<m_followerCars.size() && m_followerCars[index])
                    chaseTargetSphere=transformBSphere(m_carLocalSphere,getFollowerContactSRT(static_cast<size_t>(index)));
                else return false;
                chaseTargetPosition=chaseTargetSphere.center;
                return true;
            };
COMBAT
            assert(hasChaseTarget || targetIndex == -2);
RETURN_START
NAVIGATION
            const Vector3 bossMove(routeMove.x,0,routeMove.z);
FACING
            afterBossSrt.pos.x+=routeMove.x; afterBossSrt.pos.z+=routeMove.z;
            bossEnemy->setSRT(afterBossSrt);
        }
    }
};
METHODS
using Targets = std::vector<EnemyFollowerTarget>;
const Sphere player{{1,0,0}, 1};
void targeting() {
    const float vision = enemy::getVisionRange();
    Targets cars{{3,{{vision * .7f,0,0},0}}, {8,{{vision * .6f,0,0},0}}};
    assert(enemy::selectChaseTarget(-2, {}, -PI*.5f, player, cars) == 8);
    assert(enemy::selectChaseTarget(-1, {}, -PI*.5f, player, cars) == 8); // より近いプレイヤーよりも優先する。
    assert(enemy::selectChaseTarget(3, {}, -PI*.5f, player, cars) == 8); // より近いフォロワーに切り替える。
    cars[0].sphere.center.x = 1000;
    assert(enemy::selectChaseTarget(3, {}, -PI*.5f, player, cars) == 8);
    assert(enemy::selectChaseTarget(99, {}, -PI*.5f, player, cars) == 8); // 対象が削除されている。
    cars.erase(cars.begin()+1);
    cars[0].sphere.center.x=(vision + enemy::getChaseReleaseDistance())*.5f;
    assert(enemy::selectChaseTarget(3, {}, -PI*.5f, player, cars) == 3); // 視野外でも、把握済みの対象を維持する。
    assert(enemy::selectChaseTarget(8, {}, -PI*.5f, player, cars) == -1); // 視野内に生存車がいない。
    assert(enemy::selectChaseTarget(-2, {}, -PI*.5f, player, {}) == -1);
    assert(enemy::selectChaseTarget(-2, {}, -PI*.5f, {{1000,0,0},0}, {}) == -2);
    assert(enemy::selectChaseTarget(-1, {}, -PI*.5f, {{1000,0,0},0}, {}) == -2);
    const float release=enemy::getChaseReleaseDistance();
    assert(enemy::selectChaseTarget(-1,{}, -PI*.5f, {{release,0,0},0},{})==-1);
    assert(enemy::selectChaseTarget(-1,{}, -PI*.5f, {{release+.01f,0,0},0},{})==-2);
    cars[0].sphere.center.x=release;
    assert(enemy::selectChaseTarget(3,{}, -PI*.5f, {{1000,0,0},0},cars)==3);
    cars[0].sphere.center.x=release+.01f;
    assert(enemy::selectChaseTarget(3,{}, -PI*.5f, {{1000,0,0},0},cars)==-2);
}
void attacks() {
    enemy boss(nullptr), other(nullptr);
    boss.init(); other.init();
    const auto settings = enemy::getAttackSettings();
    assert(settings.intervalSeconds == 1.5f);
    assert(settings.range > 0);
    assert(settings.detectionRange > 0);
    Targets cars{{0,{{30,0,0},0}}, {7,{{10,0,0},0}}, {9,{{20,0,0},0}}};
    assert(boss.updateFollowerAttack(1499999, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(1, {}, cars, {}) == 7);
    assert(other.updateFollowerAttack(1, {}, cars, {}) == -1); // タイマーは敵ごとに独立する。
    cars.erase(cars.begin()+1);
    assert(boss.updateFollowerAttack(1499999, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(1, {}, cars, {}) == 9);
    assert(boss.updateFollowerAttack(0, {}, cars, {}) == -1);
    boss.init();
    for (int frame=0; frame<89; ++frame) assert(boss.updateFollowerAttack(16667, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(16667, {}, cars, {}) == 9);
    assert(boss.updateFollowerAttack(1000000, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(1000000, {}, {}, {}) == -1); // 範囲外に出たら、攻撃前の待ち時間をリセットする。
    assert(boss.updateFollowerAttack(1499999, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(1, {}, cars, {}) == 9);
    assert(boss.updateFollowerAttack(100000000, {}, cars, {}) == 9); // 1回の更新で最大1台とする。
    assert(boss.updateFollowerAttack(0, {}, cars, {}) == -1);
    boss.updateFollowerAttack(1000000, {}, cars, {});
    boss.init();
    assert(boss.updateFollowerAttack(500000, {}, cars, {}) == -1);
    boss.init();
    Targets edge{{4,{{settings.range+2,0,0},2}}};
    assert(boss.updateFollowerAttack(1500000, {}, edge, {}) == 4); // 車体が範囲の境界に触れている。
    edge[0].sphere.center.x += .01f;
    assert(boss.updateFollowerAttack(1500000, {}, edge, {}) == -1);
    std::vector<TransportNavigation::Wall> walls{{{5,0}, PI*.5f, 100, 2}};
    assert(boss.updateFollowerAttack(1500000, {}, cars, walls) == -1);
    assert(boss.updateFollowerAttack(1500000, {}, cars, {}) == 9); // 壁が破壊されている。
}
void attackAnimation() {
    enemy boss(nullptr);boss.init();
    const Targets cars{{3,{{10,0,0},0}}};
    const auto pose=boss.getSRT();
    assert(!boss.isAttackSpinning() && boss.attackSpinAngle()==0);
    assert(boss.updateFollowerAttack(1499999,{},cars,{})==-1);
    assert(!boss.isAttackSpinning());
    assert(boss.updateFollowerAttack(1,{},cars,{})==3);
    assert(boss.isAttackSpinning() && boss.attackSpinAngle()==0);
    const auto duration=boss.attackSpinDurationMicroseconds();
    assert(duration==650000);
    assert(boss.usesFeedingAttack() && boss.attackHeadPitch()==0);
    boss.updateAttackAnimation(duration*12/100);
    assert(std::abs(boss.attackHeadPitch()-.18f)<.0001f && boss.attackSpinAngle()==0);
    boss.updateAttackAnimation(0);
    assert(std::abs(boss.attackHeadPitch()-.18f)<.0001f);
    boss.beginReturnHome(); // 捕食中に対象が消えても、モーションを最後まで再生する。
    boss.updateAttackAnimation(duration*20/100);
    assert(std::abs(boss.attackHeadPitch()+.40f)<.0001f);
    boss.updateAttackAnimation(duration*18/100);
    assert(std::abs(boss.attackHeadPitch()+.20f)<.0001f);
    boss.updateAttackAnimation(duration*14/100);
    assert(std::abs(boss.attackHeadPitch()+.34f)<.0001f);
    boss.updateAttackAnimation(duration*14/100);
    assert(std::abs(boss.attackHeadPitch()+.18f)<.0001f);
    boss.updateAttackAnimation(duration*10/100);
    assert(std::abs(boss.attackHeadPitch()+.30f)<.0001f);
    boss.updateAttackAnimation(duration*12/100);
    assert(!boss.isAttackSpinning() && boss.attackSpinAngle()==0 && boss.attackHeadPitch()==0);
    assert(boss.getSRT().pos.x==pose.pos.x && boss.getSRT().rot.y==pose.rot.y);
    boss.init();boss.updateFollowerAttack(1500000,{},cars,{});
    boss.updateAttackAnimation(UINT64_MAX);assert(!boss.isAttackSpinning());
    boss.updateFollowerAttack(1500000,{},cars,{});assert(boss.isAttackSpinning());
    boss.onDefeated();assert(!boss.isAttackSpinning());
    boss.init();boss.updateFollowerAttack(1500000,{},cars,{});boss.init();
    assert(!boss.isAttackSpinning());
    boss.updateFollowerAttack(1500000,{},cars,{{{5,0},PI*.5f,100,2}});
    assert(!boss.isAttackSpinning()); // 壁で攻撃の検知とアニメーションの開始を遮る。
    struct MissEnemy : enemy {
        using enemy::enemy;
        const EnemyAttackSettings& attackSettings()const override {
            static const EnemyAttackSettings settings{1.5f,5,40};return settings;
        }
    } miss(nullptr);
    miss.init();assert(miss.updateFollowerAttack(1500000,{},cars,{})==-1);
    assert(miss.isAttackSpinning()); // ダメージ範囲にフォロワーがいなくても、攻撃は発動している。
}
void integration() {
    WallScene s;
    s.m_enemies.push_back(std::make_unique<enemy>(&s)); s.m_enemies[0]->init();
    s.m_bossEnemyHealth={5}; s.m_bossEnemyTargetIndices={-1}; s.m_enemyChaseRoutes.resize(1);
    s.m_followerCarStates.resize(4); s.m_followerAvoidSides.resize(4);
    for (int i=0;i<4;++i) {
        auto car=std::make_unique<FollowerCar>(&s); car->init();
        auto pose=car->getSRT(); pose.pos={0,0,-30.0f+i*5.0f}; car->setSRT(pose);
        s.m_followerCars.push_back(std::move(car));
    }
    auto item=std::make_unique<CollectibleItem>(&s,3); item->init();
    for (int i=0;i<4;++i) {
        item->tryAttachFollower(i); s.m_followerCarStates[i].attachedCollectibleIndex=0;
    }
    s.m_collectibleItems.push_back(std::move(item)); s.m_collectibleTransportRoutes.resize(1);
    s.m_aimedFollowerIndex=3; s.m_isAimingThrow=true;
    s.combat(1499999);
    assert(s.getLivingFollowerCount()==4 && s.m_bossEnemyTargetIndices[0]==3);
    s.combat(1);
    assert(s.getLivingFollowerCount()==3 && !s.m_followerCars[3]);
    assert(s.m_enemies[0]->isAttackSpinning());
    assert(s.m_bossEnemyTargetIndices[0]==2 && s.m_aimedFollowerIndex==-1);
    assert(s.m_collectibleItems[0]->isTransporting());
    s.combat(1500000);
    assert(s.getLivingFollowerCount()==2 && !s.m_followerCars[2]);
    assert(!s.m_collectibleItems[0]->isTransporting());
    s.m_bossEnemyHealth[0]=0; s.combat(1500000);
    assert(s.getLivingFollowerCount()==2 && s.m_bossEnemyTargetIndices[0]==-2);
    s.m_bossEnemyHealth[0]=5; s.m_enemies[0]->init();
    s.combat(1500000); s.combat(1500000);
    assert(s.getLivingFollowerCount()==0); // 既存のリザルト処理で、この数を使用する。
    s.combat(1500000); // 削除済みの対象へアクセスしない。
}
void returning() {
    enemy boss(nullptr); boss.init();
    boss.setHomePosition({120,0,0});
    auto pose=boss.getSRT(); pose.pos={-120,0,0}; boss.setSRT(pose);
    const std::vector<TransportNavigation::Wall> walls{{{0,0},0,40,120}};
    boss.beginReturnHome();
    for(int frame=0;frame<2000 && boss.isReturningHome();++frame) {
        const auto before=boss.getSRT();
        const auto move=boss.getReturnHomeMove(16667,{before.pos,5},walls);
        assert(TransportNavigation::distance({},move)<=enemy::getChaseMoveDistance(16667)+.0001f);
        assert(TransportNavigation::isClear({before.pos.x,before.pos.z},
            {before.pos.x+move.x,before.pos.z+move.z},5,walls));
        pose=before; pose.pos.x+=move.x;pose.pos.z+=move.z;boss.setSRT(pose);
        if(boss.isReturningHome()) assert(boss.updateFollowerAttack(2000000,pose.pos,{{0,{pose.pos,1}}},{})==-1);
    }
    assert(!boss.isReturningHome());
    assert(std::abs(boss.getSRT().pos.x-120)<.001f && std::abs(boss.getSRT().pos.z)<.001f);
    boss.beginReturnHome(); boss.init(); assert(!boss.isReturningHome());

    WallScene s;
    s.m_enemies.push_back(std::make_unique<enemy>(&s)); s.m_enemies[0]->init();
    s.m_enemies[0]->setHomePosition({0,0,0});
    pose=s.m_enemies[0]->getSRT();pose.pos={50,0,0};s.m_enemies[0]->setSRT(pose);
    pose.pos={1000,0,0};s.m_player->setSRT(pose);
    s.m_bossEnemyHealth={5};s.m_bossEnemyTargetIndices={-1};s.m_enemyChaseRoutes.resize(1);
    s.combat(16667);
    assert(s.m_enemies[0]->isReturningHome() && s.m_bossEnemyTargetIndices[0]==-2);
    assert(s.m_enemies[0]->getSRT().pos.x<50);
    pose.pos={51,0,0};s.m_player->setSRT(pose);
    s.combat(16667); // 近くにプレイヤーがいても、帰還を中断しない。
    assert(s.m_bossEnemyTargetIndices[0]==-2);
    for(int frame=0;frame<200 && s.m_enemies[0]->isReturningHome();++frame) s.combat(16667);
    assert(!s.m_enemies[0]->isReturningHome() && std::abs(s.m_enemies[0]->getSRT().pos.x)<.001f);
    pose.pos={-51,0,0};s.m_player->setSRT(pose);
    s.combat(16667);
    assert(s.m_bossEnemyTargetIndices[0]==-1); // 元の位置に戻ると、視野の検知を再開する。
    s.m_enemies[0]->beginReturnHome();s.m_bossEnemyHealth[0]=0;
    const auto deadPosition=s.m_enemies[0]->getSRT().pos;
    s.combat(16667);assert(s.m_enemies[0]->getSRT().pos.x==deadPosition.x);
}
void breathCombatDispatch() {
    WallScene s;s.m_enemies.push_back(std::make_unique<BreathEnemy>(&s));s.m_enemies[0]->init();
    s.m_bossEnemyHealth={30};s.m_bossEnemyTargetIndices={-1};s.m_enemyChaseRoutes.resize(1);
    s.m_followerCarStates.resize(1);s.m_followerAvoidSides.resize(1);
    auto follower=std::make_unique<FollowerCar>(&s);follower->init();
    auto pose=follower->getSRT();pose.pos={0,0,-30};follower->setSRT(pose);
    s.m_followerCars.push_back(std::move(follower));
    s.combat(0);assert(s.m_bossEnemyTargetIndices[0]==0);
    s.combat(999999);assert(!s.m_followerCarStates[0].isFleeing && s.getLivingFollowerCount()==1);
    s.combat(1);s.combat(300000);
    assert(s.m_followerCarStates[0].isFleeing && s.getLivingFollowerCount()==1);
    assert(!s.m_enemies[0]->isAttackSpinning());
    // 全フォロワーが逃げても、この敵は引き続きプレイヤーを追跡しない。
    s.combat(0);assert(s.m_bossEnemyTargetIndices[0]==-2);
}
void attachedFollowerFacing(bool breath) {
    WallScene s;
    if (breath) s.m_enemies.push_back(std::make_unique<BreathEnemy>(&s));
    else s.m_enemies.push_back(std::make_unique<enemy>(&s));
    auto& boss = *s.m_enemies[0];
    boss.init();
    s.m_bossEnemyHealth={30}; s.m_bossEnemyTargetIndices={0}; s.m_enemyChaseRoutes.resize(1);
    s.m_followerCarStates.resize(3); s.m_followerAvoidSides.resize(3);
    const Vector3 offsets[] = {{0,0,8}, {6,0,-12}, {0,0,-4}};
    for (int i=0;i<3;++i) {
        auto car=std::make_unique<FollowerCar>(&s); car->init();
        auto pose=car->getSRT(); pose.pos=offsets[i]; car->setSRT(pose);
        s.m_followerCars.push_back(std::move(car));
        s.m_followerCarStates[i].attachedEnemyIndex=i<2 ? 0 : -1;
        s.m_followerCarStates[i].combatAttachmentOffset=offsets[i];
    }

    const float frontYaw=std::atan2(-6.0f,12.0f);
    float previousError=std::abs(frontYaw);
    for (int frame=0;frame<45;++frame) {
        // 距離の順位が入れ替わっても、選択した接続車と敵の位置を維持する。
        auto rear=s.m_followerCars[0]->getSRT(); rear.pos.z=frame%2 ? 8.0f : 16.0f;
        s.m_followerCars[0]->setSRT(rear);
        s.combat(16667);
        const auto pose=boss.getSRT();
        assert(s.m_bossEnemyTargetIndices[0]==1 && pose.pos.x==0 && pose.pos.z==0);
        const float error=std::abs(pose.rot.y-frontYaw);
        assert(error<=previousError+.0001f);
        previousError=error;
    }
    assert(previousError<.0001f);
    if (breath) {
        assert(static_cast<BreathEnemy&>(boss).phase()==BreathEnemy::Phase::Windup);
    } else {
        s.removeFollower(1);
        // ジャンプ中に中心へ接続した車を、方向を持つ接続車より優先しない。
        s.m_followerCarStates[2].attachedEnemyIndex=0;
        s.m_followerCarStates[2].combatAttachmentOffset={};
        auto center=s.m_followerCars[2]->getSRT(); center.pos={};
        s.m_followerCars[2]->setSRT(center);
        s.combat(16667);
        assert(s.m_bossEnemyTargetIndices[0]==0 && boss.getSRT().pos.z==0);
        // 接続車が1台だけになると、通常の追跡を再開する。
        s.removeFollower(2);
        s.combat(16667);
        assert(s.m_bossEnemyTargetIndices[0]==0 && boss.getSRT().pos.z>0);
    }
}
void idleScan() {
    WallScene s;
    s.m_enemies.push_back(std::make_unique<enemy>(&s));
    auto& boss = *s.m_enemies[0];
    boss.init();
    s.m_bossEnemyHealth={30};s.m_bossEnemyTargetIndices={-2};s.m_enemyChaseRoutes.resize(1);
    auto playerPose = s.m_player->getSRT();
    playerPose.pos = {0,0,60};
    s.m_player->setSRT(playerPose);
    s.combat(0);
    assert(s.m_bossEnemyTargetIndices[0]==-2);
    s.combat(500000);
    const auto idle = boss.getSRT();
    assert(idle.rot.y>0 && idle.pos.x==0 && idle.pos.z==0);
    for(int frame=0;frame<210 && s.m_bossEnemyTargetIndices[0]==-2;++frame) s.combat(16667);
    assert(s.m_bossEnemyTargetIndices[0]==-1 && boss.getSRT().pos.z>0);
    boss.init();
    const float left = boss.updateIdleScan(2000000, 0, true);
    assert(boss.updateIdleScan(500000, left, true)==left);
    assert(boss.updateIdleScan(500000, left, true)==left);
    const float afterLeft = boss.updateIdleScan(500000, left, true);
    const float sweep = PI - EnemyNavigation::VISION_HALF_ANGLE;
    assert(std::abs(afterLeft - sweep * std::sin(2.0f*PI*2.5f/8.0f))<.0001f);
    const float right = boss.updateIdleScan(3500000, afterLeft, true);
    assert(left>PI/2 && right < -PI/2);
    assert(boss.updateIdleScan(500000, right, true)==right);
    assert(boss.updateIdleScan(500000, right, true)==right);
    const float afterRight = boss.updateIdleScan(500000, right, true);
    assert(std::abs(afterRight - sweep * std::sin(2.0f*PI*6.5f/8.0f))<.0001f);
    assert(boss.updateIdleScan(1500000, afterRight, true)==0.0f);
    assert(boss.updateIdleScan(16667, 0.4f, false)==0.4f);
    assert(boss.updateIdleScan(0, 0.4f, true)==0.4f);
}
int main() { breathCombatDispatch(); targeting(); attacks(); attackAnimation(); integration(); returning(); idleScan();
    attachedFollowerFacing(false); attachedFollowerFacing(true);
    std::cout << "Normal enemy combat passed: follower priority, attacks, release distance, wall-safe return, reacquisition, reset, death, transport casualties and feeding head animation\n";
}
'''
for marker, value in {'ANIMATION_UPDATE':re.search(r'bossEnemy->updateAttackAnimation\(deltatime\);',scene)[0], 'ENEMY_CODE':enemy_code, 'DECLARATIONS':declarations, 'DEAD':dead,
                      'DIRECTION_HELPERS':direction_helpers, 'COMBAT':combat, 'METHODS':methods,
                      'RETURN_START':return_start, 'NAVIGATION':navigation, 'FACING':facing}.items():
    harness = harness.replace('\n'+marker+'\n', '\n'+value+'\n')
draw=block(scene, 'void WallScene::draw(')
assert 'attackSrt.rot.y += m_enemies[bossIndex]->attackSpinAngle();' in draw
assert 'forEachBeetleDrawPose(attackSrt' in draw and 'm_enemies[bossIndex]->attackHeadPitch()' in draw
shadow=block(scene, 'void WallScene::forEachStaticShadowCaster(')
assert 'forEachBeetleDrawPose(pose' in shadow and 'm_enemies[i]->attackHeadPitch()' in shadow
chase_draw=block(draw, 'for (const auto& chaseEnemy : m_chaseEnemies)')
assert 'attackSpin' not in chase_draw and 'forEachMoleDrawPose(chaseEnemy->getSRT()' in chase_draw
with tempfile.TemporaryDirectory(prefix='normal-enemy-combat-') as temp:
    directory=Path(temp)
    (directory/'gameobject').mkdir(); (directory/'system').mkdir()
    (directory/'gameobject/gameobject.h').write_text(engine + player_capsule_types())
    for name in ('IScene.h','commontypes.h','collision.h'):
        (directory/'system'/name).write_text('#pragma once\n#include "../gameobject/gameobject.h"\n')
    for name in ('enemy.h','BreathEnemy.h','BreathEnemy.cpp','FollowerCar.h','FollowerCar.cpp','CollectibleItem.h','CollectibleItem.cpp'):
        (directory/'gameobject'/name).write_bytes((root/'gameobject'/name).read_bytes())
    for name in ('EnemyNavigation.h','TransportNavigation.h','DeliveryRewardNotice.h','InsectWalk.h'):
        (directory/'system'/name).write_bytes((root/'system'/name).read_bytes())
    (directory/'check.cpp').write_text(harness)
    executable=directory/'check'
    command=['g++','-std=c++20','-Wall','-Wextra','-Werror','-Wno-unused-parameter',
             '-fsanitize=address,undefined','-fno-omit-frame-pointer','-g','-O1','-I',temp,
             str(directory/'check.cpp'),str(directory/'gameobject/FollowerCar.cpp'),
             str(directory/'gameobject/CollectibleItem.cpp'),str(directory/'gameobject/BreathEnemy.cpp'),'-o',str(executable)]
    subprocess.run(command,check=True)
    subprocess.run([str(executable)],check=True)
    # cppの調整値だけを変更し、検知半径とダメージ半径が独立していることを確認する。
    configured = re.sub(r'const EnemyAttackSettings ENEMY_ATTACK_SETTINGS\s*\{[^}]+\}',
                        'const EnemyAttackSettings ENEMY_ATTACK_SETTINGS {0.25f, 20.0f, 60.0f}',
                        harness, count=1)
    configured = configured.replace('ENEMY_CHASE_RELEASE_DISTANCE = 200.0f', 'ENEMY_CHASE_RELEASE_DISTANCE = 60.0f')
    configured = configured[:configured.index('int main()')] + r'''
int main() {
    enemy boss(nullptr); boss.init();
    assert(enemy::getChaseReleaseDistance()==60.0f);
    assert(enemy::selectChaseTarget(-1,{}, -PI*.5f, {{61,0,0},0},{})==-2);
    const auto settings = enemy::getAttackSettings();
    assert(settings.intervalSeconds == .25f && settings.range == 20 && settings.detectionRange == 60);
    Targets cars{{0,{{50,0,0},0}}};
    assert(boss.updateFollowerAttack(250000, {}, cars, {}) == -1); // 検知されるが、ダメージ半径の外側にいる。
    cars[0].sphere.center.x = 10;
    assert(boss.updateFollowerAttack(249999, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(1, {}, cars, {}) == 0);
    cars[0].sphere.center.x = 61;
    assert(boss.updateFollowerAttack(250000, {}, cars, {}) == -1);
    std::cout << "Independent cpp interval, attack range, detection range and chase release distance passed\n";
}
'''
    (directory/'check.cpp').write_text(configured)
    subprocess.run(command,check=True)
    subprocess.run([str(executable)],check=True)
