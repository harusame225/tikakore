"""Compile real normal-enemy targeting/attacks and scene casualty integration.

Only DirectX and legacy enemy movement/rendering are stubbed. Run with Python 3
and g++; covers microsecond timing, nearest victims, walls, reset and transport.
"""
from pathlib import Path
import ast
import re
import subprocess
import tempfile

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


# Share the existing engine test doubles without executing its test runner.
module = ast.parse((root / 'tests/check_chase_enemy.py').read_text())
engine = next(ast.literal_eval(n.value) for n in module.body
              if isinstance(n, ast.Assign) and any(
                  isinstance(t, ast.Name) and t.id == 'engine' for t in n.targets))
enemy_code = '\n'.join(block(enemy, marker) for marker in (
    'namespace', 'float enemy::getVisionRange', 'const EnemySettings& enemy::getSettings',
    'const EnemyAttackSettings& enemy::getAttackSettings', 'int enemy::selectChaseTarget',
    'int enemy::updateFollowerAttack', 'void enemy::init()'))
names = ('m_enemies', 'm_bossEnemyHealth', 'm_followerCars', 'm_followerCarStates',
         'm_followerAvoidSides', 'm_collectibleItems', 'm_collectibleTransportRoutes',
         'm_enemyChaseRoutes', 'm_bossEnemyTargetIndices', 'm_aimedFollowerIndex', 'm_isAimingThrow')
declarations = re.search(r'[^\n]*BREAKABLE_WALL_COUNT =[^;]+;', header)[0] + '\n'
declarations += block(header, 'struct FollowerCarState') + ';\n'
declarations += '\n'.join(re.search(r'[^\n]*\b' + n + r'[^;]*;', header)[0] for n in names)
a = scene.index('\t\tstd::vector<EnemyFollowerTarget> followerTargets;')
b = scene.index('\n\t\tif (!hasChaseTarget)', a)
combat = scene[a:b]
dead = block(scene, 'if (m_bossEnemyHealth[bossIndex] <= 0)')
methods = '\n'.join(block(scene, m) for m in (
    'void WallScene::removeFollower(', 'size_t WallScene::getLivingFollowerCount()'))
harness = r'''
#include <array>
#include <cassert>
#include <iostream>
#include <memory>
#include <limits>
#include "gameobject/enemy.h"
#include "gameobject/FollowerCar.h"
#include "gameobject/CollectibleItem.h"
#include "system/EnemyNavigation.h"
ENEMY_CODE
void enemy::update(uint64_t) {}
void enemy::draw(uint64_t) {}
void enemy::dispose() {}
constexpr int BOSS_TARGET_NONE = -2;
struct WallScene : IScene {
DECLARATIONS
    Sphere m_localbsplayer{{}, 1};
    std::unique_ptr<gameobject> m_player = std::make_unique<gameobject>(this);
    void removeFollower(size_t);
    size_t getLivingFollowerCount() const;
    void combat(uint64_t deltatime, const std::vector<TransportNavigation::Wall>& enemyNavigationWalls = {}) {
        for (size_t bossIndex = 0; bossIndex < m_enemies.size(); ++bossIndex) {
            auto& bossEnemy = m_enemies[bossIndex];
DEAD
            const Sphere beforeBossSphere = transformBSphere(m_localbsplayer, bossEnemy->getSRT());
            int& targetIndex = m_bossEnemyTargetIndices[bossIndex];
            bool hasChaseTarget = false;
            auto loadChaseTarget = [&](int index) {
                return index == -1 || (index >= 0 && m_followerCars.at(index) != nullptr);
            };
COMBAT
            assert(hasChaseTarget || targetIndex == -2);
        }
    }
};
METHODS
using Targets = std::vector<EnemyFollowerTarget>;
const Sphere player{{1,0,0}, 1};
void targeting() {
    const float vision = enemy::getVisionRange();
    Targets cars{{3,{{vision * .7f,0,0},0}}, {8,{{vision * .6f,0,0},0}}};
    assert(enemy::selectChaseTarget(-2, {}, player, cars) == 8);
    assert(enemy::selectChaseTarget(-1, {}, player, cars) == 8); // Preempt nearer player.
    assert(enemy::selectChaseTarget(3, {}, player, cars) == 8); // Switch to nearer follower.
    cars[0].sphere.center.x = 1000;
    assert(enemy::selectChaseTarget(3, {}, player, cars) == 8);
    assert(enemy::selectChaseTarget(99, {}, player, cars) == 8); // Deleted target.
    cars.erase(cars.begin()+1);
    assert(enemy::selectChaseTarget(3, {}, player, cars) == 3); // Keep known target outside vision.
    assert(enemy::selectChaseTarget(8, {}, player, cars) == -1); // No visible survivor.
    assert(enemy::selectChaseTarget(-2, {}, player, {}) == -1);
    assert(enemy::selectChaseTarget(-2, {}, {{1000,0,0},0}, {}) == -2);
    assert(enemy::selectChaseTarget(-1, {}, {{1000,0,0},0}, {}) == -1);
}
void attacks() {
    enemy boss(nullptr), other(nullptr);
    boss.init(); other.init();
    const auto settings = enemy::getAttackSettings();
    assert(settings.intervalSeconds == 1.5f);
    assert(settings.range == enemy::getVisionRange() * .5f);
    assert(settings.detectionRange == settings.range);
    Targets cars{{0,{{30,0,0},0}}, {7,{{10,0,0},0}}, {9,{{20,0,0},0}}};
    assert(boss.updateFollowerAttack(1499999, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(1, {}, cars, {}) == 7);
    assert(other.updateFollowerAttack(1, {}, cars, {}) == -1); // Timers are per enemy.
    cars.erase(cars.begin()+1);
    assert(boss.updateFollowerAttack(1499999, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(1, {}, cars, {}) == 9);
    assert(boss.updateFollowerAttack(0, {}, cars, {}) == -1);
    boss.init();
    for (int frame=0; frame<89; ++frame) assert(boss.updateFollowerAttack(16667, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(16667, {}, cars, {}) == 9);
    assert(boss.updateFollowerAttack(1000000, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(1000000, {}, {}, {}) == -1); // Leaving resets windup.
    assert(boss.updateFollowerAttack(1499999, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(1, {}, cars, {}) == 9);
    assert(boss.updateFollowerAttack(100000000, {}, cars, {}) == 9); // Max one per update.
    assert(boss.updateFollowerAttack(0, {}, cars, {}) == -1);
    boss.updateFollowerAttack(1000000, {}, cars, {});
    boss.init();
    assert(boss.updateFollowerAttack(500000, {}, cars, {}) == -1);
    boss.init();
    Targets edge{{4,{{settings.range+2,0,0},2}}};
    assert(boss.updateFollowerAttack(1500000, {}, edge, {}) == 4); // Body touches boundary.
    edge[0].sphere.center.x += .01f;
    assert(boss.updateFollowerAttack(1500000, {}, edge, {}) == -1);
    std::vector<TransportNavigation::Wall> walls{{{5,0}, PI*.5f, 100, 2}};
    assert(boss.updateFollowerAttack(1500000, {}, cars, walls) == -1);
    assert(boss.updateFollowerAttack(1500000, {}, cars, {}) == 9); // Wall destroyed.
}
void integration() {
    WallScene s;
    s.m_enemies.push_back(std::make_unique<enemy>(&s)); s.m_enemies[0]->init();
    s.m_bossEnemyHealth={5}; s.m_bossEnemyTargetIndices={-1}; s.m_enemyChaseRoutes.resize(1);
    s.m_followerCarStates.resize(4); s.m_followerAvoidSides.resize(4);
    for (int i=0;i<4;++i) {
        auto car=std::make_unique<FollowerCar>(&s); car->init();
        auto pose=car->getSRT(); pose.pos={30.0f-i*5.0f,0,0}; car->setSRT(pose);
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
    assert(s.m_bossEnemyTargetIndices[0]==2 && s.m_aimedFollowerIndex==-1);
    assert(s.m_collectibleItems[0]->isTransporting());
    s.combat(1500000);
    assert(s.getLivingFollowerCount()==2 && !s.m_followerCars[2]);
    assert(!s.m_collectibleItems[0]->isTransporting());
    s.m_bossEnemyHealth[0]=0; s.combat(1500000);
    assert(s.getLivingFollowerCount()==2 && s.m_bossEnemyTargetIndices[0]==-2);
    s.m_bossEnemyHealth[0]=5; s.m_enemies[0]->init();
    s.combat(1500000); s.combat(1500000);
    assert(s.getLivingFollowerCount()==0); // Existing result logic consumes this count.
    s.combat(1500000); // No stale target access.
}
int main() { targeting(); attacks(); integration();
    std::cout << "Normal enemy combat passed: follower priority, 1.5-second timing, nearest victim, walls, reset, death and transport casualties\n";
}
'''
for marker, value in {'ENEMY_CODE':enemy_code, 'DECLARATIONS':declarations, 'DEAD':dead,
                      'COMBAT':combat, 'METHODS':methods}.items():
    harness = harness.replace('\n'+marker+'\n', '\n'+value+'\n')
with tempfile.TemporaryDirectory(prefix='normal-enemy-combat-') as temp:
    directory=Path(temp)
    (directory/'gameobject').mkdir(); (directory/'system').mkdir()
    (directory/'gameobject/gameobject.h').write_text(engine)
    for name in ('IScene.h','commontypes.h','collision.h'):
        (directory/'system'/name).write_text('#pragma once\n#include "../gameobject/gameobject.h"\n')
    for name in ('enemy.h','FollowerCar.h','FollowerCar.cpp','CollectibleItem.h','CollectibleItem.cpp'):
        (directory/'gameobject'/name).write_bytes((root/'gameobject'/name).read_bytes())
    for name in ('EnemyNavigation.h','TransportNavigation.h'):
        (directory/'system'/name).write_bytes((root/'system'/name).read_bytes())
    (directory/'check.cpp').write_text(harness)
    executable=directory/'check'
    command=['g++','-std=c++20','-Wall','-Wextra','-Werror','-Wno-unused-parameter',
             '-fsanitize=address,undefined','-fno-omit-frame-pointer','-g','-O1','-I',temp,
             str(directory/'check.cpp'),str(directory/'gameobject/FollowerCar.cpp'),
             str(directory/'gameobject/CollectibleItem.cpp'),'-o',str(executable)]
    subprocess.run(command,check=True)
    subprocess.run([str(executable)],check=True)
    # Change just the cpp tuning values: detection and damage radii must remain independent.
    configured = harness.replace('1.5f,                         // intervalSeconds',
                                 '0.25f,                        // intervalSeconds')
    configured = configured.replace('ENEMY_VISION_RANGE * 0.5f,     // range',
                                    '20.0f,                       // range')
    configured = configured.replace('ENEMY_VISION_RANGE * 0.5f      // detectionRange',
                                    '60.0f                        // detectionRange')
    configured = configured[:configured.index('int main()')] + r'''
int main() {
    enemy boss(nullptr); boss.init();
    const auto settings = enemy::getAttackSettings();
    assert(settings.intervalSeconds == .25f && settings.range == 20 && settings.detectionRange == 60);
    Targets cars{{0,{{50,0,0},0}}};
    assert(boss.updateFollowerAttack(250000, {}, cars, {}) == -1); // Detected, out of damage radius.
    cars[0].sphere.center.x = 10;
    assert(boss.updateFollowerAttack(249999, {}, cars, {}) == -1);
    assert(boss.updateFollowerAttack(1, {}, cars, {}) == 0);
    cars[0].sphere.center.x = 61;
    assert(boss.updateFollowerAttack(250000, {}, cars, {}) == -1);
    std::cout << "Independent cpp interval, attack range and detection range passed\n";
}
'''
    (directory/'check.cpp').write_text(configured)
    subprocess.run(command,check=True)
    subprocess.run([str(executable)],check=True)
