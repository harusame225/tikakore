"""Compile real breath/flee logic, including swept water and randomized wall bounces."""
from pathlib import Path
import ast
import math
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from enemy_test_support import enemy_logic
root=Path(__file__).resolve().parent.parent
module=ast.parse((root/'tests/check_stage_initialization.py').read_text())
engine=next(ast.literal_eval(n.value) for n in module.body if isinstance(n,ast.Assign)
            and any(isinstance(t,ast.Name) and t.id=='engine' for t in n.targets))
scene=(root/'scene/WallScene.cpp').read_text(encoding='utf-8-sig')
update=scene[scene.index('void WallScene::update('):scene.index('size_t WallScene::getDeliveredItemCount()')]
for pause in ('if (updatePauseMenu())', 'if (m_floorIntro.isActive())', 'if (m_exitConfirmationOpen)'):
    assert update.index(pause)<update.index('advanceFollowerEscapeTimers(deltatime);')
assert update.index('advanceFollowerEscapeTimers(deltatime);')<update.index('breathEnemy->updateBreath(')
# WallScene builds every car's collision sphere from car000.x, then applies its scale.
# Use those mesh bounds here instead of invented enemy/follower heights.
mesh=(root/'assets/model/car000.x').read_text()
start=re.search(r'\nMesh\s*\{\s*(\d+);',mesh)
vertices=[tuple(map(float,row)) for row in re.findall(
    r'([-\d.]+);([-\d.]+);([-\d.]+);',mesh[start.end():])[:int(start[1])]]
center=tuple((min(v[a] for v in vertices)+max(v[a] for v in vertices))/2 for a in range(3))
radius=max(math.dist(center,v) for v in vertices)
model_sphere='const Sphere modelSphere{{'+','.join(f'{v:.9f}f' for v in center)+'},'+f'{radius:.9f}f'+'};'
harness=r'''
#include <cassert>
#include <iostream>
#include <string>
#include <type_traits>
#include "gameobject/BreathEnemy.h"
#include "gameobject/FollowerCar.h"
#include "system/FollowerEscape.h"
ENEMY_CODE
void enemy::update(uint64_t) {}
void enemy::draw(uint64_t) {}
void enemy::dispose() {}
using Wall=TransportNavigation::Wall;
using Point=TransportNavigation::Point;
using Phase=BreathEnemy::Phase;
bool near(float a,float b) {return std::abs(a-b)<.001f;}
size_t count(const BreathEnemy& e) {size_t n=0;for(const auto& p:e.waterParticles()) n+=p.active;return n;}
float emissionY(const BreathEnemy& e) {return e.getSRT().pos.y+std::max(BreathEnemy::getBreathSettings().emissionHeight,0.0f);}
void face(BreathEnemy& e, Point direction = {1,0}) {
    auto pose = e.getSRT();
    pose.rot.y = std::atan2(-direction.x,-direction.z);
    e.setSRT(pose);
}
void water() {
    static_assert(std::is_base_of_v<enemy,BreathEnemy>);
    BreathEnemy e(nullptr);e.init();
    const Sphere own{{0,9,0},10};
    const std::vector<EnemyFollowerTarget> targets{{7,{{50,3,0},4}}, {8,{{50,3,0},4}}};
    assert(e.settings().maxHealth==enemy::getSettings().maxHealth);
    assert(e.settings().scale==enemy::getSettings().scale);
    assert(e.settings().defeatedCollectibleRequiredFollowerCount==7);
    assert(e.movementDistance(16667)==enemy::getChaseMoveDistance(16667));
    assert(e.attackSpinDurationMicroseconds()==0 && std::string(e.meshId())=="car_white.x");
    assert(BreathEnemy::getFollowerDeathDelayMicroseconds()>0);
    assert(e.selectFollowerTarget(-2,{}, {})==-2); // No fallback to the player.
    assert(e.selectFollowerTarget(-2,{},targets)==-2);
    assert(e.updateBreath(2000000,own,targets,{}).empty() && e.phase()==Phase::Seeking);
    face(e);
    assert(e.selectFollowerTarget(-2,{},targets)==7);
    EnemyNavigation::ChaseRoute route;
    assert(e.navigate(16667,own,&targets[0].sphere,{},route).x>0);
    e.init();face(e);
    assert(e.updateBreath(0,own,targets,{}).empty() && e.phase()==Phase::Windup);
    assert(e.navigate(16667,own,&targets[0].sphere,{},route)==Point{});
    assert(e.updateBreath(999999,own,targets,{}).empty());
    assert(e.phase()==Phase::Windup && count(e)==0);
    e.updateBreath(1,own,targets,{});
    assert(e.phase()==Phase::Spraying && count(e)==0);
    const auto hits=e.updateBreath(400000,own,targets,{});
    assert(hits.size()==2 && count(e)>0);
    assert(!e.isAttackSpinning());
    float life=0;for(const auto& p:e.waterParticles()) if(p.active) life+=p.life;
    e.updateBreath(0,own,targets,{});
    float frozenLife=0;for(const auto& p:e.waterParticles()) if(p.active) frozenLife+=p.life;
    assert(life==frozenLife);
    e.updateBreath(800000,own,targets,{});
    assert(e.phase()==Phase::Cooldown);
    e.updateBreath(2000000,own,{},{});
    assert(e.phase()==Phase::Seeking && count(e)==0);
    e.updateBreath(0,own,targets,{});e.updateBreath(1200000,own,targets,{});
    assert(count(e)>0);e.onDefeated();assert(count(e)==0 && e.phase()==Phase::Seeking);
    // Walls prevent attack acquisition; a new wall also stops water already in flight.
    const std::vector<Wall> walls{{{30,0},0,2,100,100,false}};
    e.init();face(e);assert(e.updateBreath(3000000,own,targets,walls).empty());
    assert(e.phase()==Phase::Seeking && count(e)==0);
    e.updateBreath(0,own,targets,{});e.updateBreath(1000000,own,targets,{});
    assert(e.updateBreath(600000,own,targets,walls).empty());
    for(const auto& p:e.waterParticles()) if(p.active) assert(p.position.x<30);
    // A distant or elevated car outside the real water path is not touched.
    e.init();face(e);e.updateBreath(0,own,targets,{});e.updateBreath(1000000,own,targets,{});
    const std::vector<EnemyFollowerTarget> elsewhere{{0,{{200,3,0},4}}, {1,{{50,100,0},4}}};
    assert(e.updateBreath(1200000,own,elsewhere,{}).empty());
    // Swept tests work at 5 fps, without tunnelling through a small target.
    e.init();face(e);e.updateBreath(0,own,targets,{});e.updateBreath(1000000,own,targets,{});
    bool touched=false;
    for(int i=0;i<6;++i) touched=touched || !e.updateBreath(200000,own,targets,{}).empty();
    assert(touched);
    e.init();assert(count(e)==0);
}
void horizontalWater() {
    const Sphere own{{30,9,-20},10};
    // Different mesh heights must not tilt the stream, even with overlapping XZ centers.
    for (float distance : {0.0f, .00005f, 12.0f, 40.0f, 110.0f}) {
        for (float height : {0.0f, 3.0f, 9.0f, 20.0f}) {
            for (const Point direction : {Point{1,0}, Point{-1,0}, Point{0,1}, Point{0,-1}, Point{.6f,.8f}}) {
                BreathEnemy e(nullptr);e.init();face(e,direction);
                const std::vector<EnemyFollowerTarget> targets{{7,{{own.center.x+direction.x*distance,
                    height,own.center.z+direction.z*distance},4}}};
                e.updateBreath(0,own,targets,{});
                e.updateBreath(1000000,own,targets,{});
                e.updateBreath(16667,own,targets,{});
                assert(count(e)>0);
                const Point aim=distance>.0001f ? direction : Point{0,-1};
                for (const auto& p:e.waterParticles()) if (p.active) {
                    assert(std::isfinite(p.position.x) && std::isfinite(p.position.z));
                    assert(near(p.position.y,emissionY(e)) && p.velocity.y==0.0f);
                    assert(near(std::hypot(p.velocity.x,p.velocity.z),BreathEnemy::getBreathSettings().particleSpeed));
                    // Only the configured horizontal spread may change the direction.
                    assert((p.velocity.x*aim.x+p.velocity.z*aim.z) /
                        BreathEnemy::getBreathSettings().particleSpeed >=
                        std::cos(BreathEnemy::getBreathSettings().spreadRadians)-.0001f);
                }
            }
        }
    }
    // A lower grounded follower is still touched at close, medium and long distances.
    for (float distance : {12.0f, 40.0f, 110.0f}) {
        BreathEnemy e(nullptr);e.init();face(e);
        const std::vector<EnemyFollowerTarget> targets{{7,{{own.center.x+distance,3,own.center.z},4}}};
        e.updateBreath(0,own,targets,{});e.updateBreath(1000000,own,targets,{});
        bool touched=false;
        for (int i=0;i<120;++i) {
            const auto hit=e.updateBreath(10000,own,targets,{});
            touched=touched || std::find(hit.begin(),hit.end(),7)!=hit.end();
            for (const auto& p:e.waterParticles()) if (p.active) {
                assert(p.velocity.y==0.0f && near(p.position.y,emissionY(e)));
            }
        }
        assert(touched);
    }
}
void patrolBetweenAttacks() {
    BreathEnemy e(nullptr);e.init();face(e);
    e.setPatrolDestinations({{0,0,-100}});
    EnemyNavigation::ChaseRoute route;
    const Sphere own{{0,9,0},10};
    const std::vector<EnemyFollowerTarget> followers{{7,{{60,3,0},4}}};
    assert(e.navigate(16667,own,nullptr,{},route).z<0);
    e.updateBreath(0,own,followers,{});
    assert(e.phase()==Phase::Windup && e.navigate(16667,own,nullptr,{},route)==Point{});
    e.updateBreath(1000000,own,followers,{});
    assert(e.phase()==Phase::Spraying && e.navigate(16667,own,&followers[0].sphere,{},route)==Point{});
    e.updateBreath(1200000,own,followers,{});
    assert(e.phase()==Phase::Cooldown && e.navigate(16667,own,nullptr,{},route).z<0);
    const auto chase = e.navigate(16667,own,&followers[0].sphere,{},route);
    assert(chase.x>0);
    auto pose=e.getSRT();pose.pos.x+=chase.x;e.setSRT(pose);
    const Sphere displaced{{chase.x,9,0},10};
    const auto returnMove = e.navigate(16667,displaced,nullptr,{},route);
    assert(e.isReturningHome() && near(returnMove.x,-chase.x));
    pose.pos.x+=returnMove.x;e.setSRT(pose);
    e.navigate(16667,own,nullptr,{},route);
    assert(!e.isReturningHome() && e.navigate(16667,own,nullptr,{},route).z<0);
}
void groundedFollowerWater() {
    MODEL_SPHERE
    const float followerScale=FollowerCar::getSettings().followerScale;
    // The actual 2.0-scale enemy must reach the much smaller 0.4-scale follower.
    // Also check that emission height follows terrain/vehicle Y, not world Y=2.
    for (float ground : {0.0f, 30.0f, -15.0f}) {
        for (float distance : {26.0f, 60.0f, 110.0f}) {
            BreathEnemy e(nullptr);e.init();
            auto pose=e.getSRT();pose.pos={20,ground,-40};pose.rot.y=-PI*.5f;
            pose.scale={e.settings().scale,e.settings().scale,e.settings().scale};e.setSRT(pose);
            const Sphere own{pose.pos+modelSphere.center*pose.scale.x,modelSphere.radius*pose.scale.x};
            const Vector3 followerPosition=pose.pos+Vector3(distance,0,0);
            const Sphere follower{followerPosition+modelSphere.center*followerScale,modelSphere.radius*followerScale};
            const std::vector<EnemyFollowerTarget> targets{{7,follower}};
            e.updateBreath(0,own,targets,{});e.updateBreath(1000000,own,targets,{});
            bool touched=false;
            for (int i=0;i<120;++i) {
                const auto hit=e.updateBreath(10000,own,targets,{});
                touched=touched || std::find(hit.begin(),hit.end(),7)!=hit.end();
                for (const auto& p:e.waterParticles()) if (p.active) {
                    assert(near(p.position.y,emissionY(e)) && p.velocity.y==0.0f);
                }
            }
            assert(touched);
            // The same grounded follower remains protected by a wall.
            e.init();e.setSRT(pose);
            const std::vector<Wall> walls{{{pose.pos.x+(own.radius+distance)*.5f,pose.pos.z},0,1,100,100,false}};
            e.updateBreath(0,own,targets,{});e.updateBreath(1000000,own,targets,{});
            assert(e.updateBreath(1200000,own,targets,walls).empty());
        }
    }
}
void fleeing() {
    std::mt19937 random(7);
    const Point dir=FollowerEscape::randomDirection(random);
    assert(near(std::hypot(dir.x,dir.z),1));
    auto move=FollowerEscape::advance({},dir,10,2,{},random);
    assert(near(move.position.x,dir.x*10) && near(move.position.z,dir.z*10) && !move.bounced);
    auto next=FollowerEscape::advance(move.position,move.direction,10,2,{},random);
    assert(near(next.direction.x,dir.x) && near(next.direction.z,dir.z));
    const std::vector<Wall> wall{{{0,0},0,1,1000,100,false}};
    move=FollowerEscape::advance({-20,0},{1,0},100,2,wall,random);
    assert(move.bounced && move.position.x< -2.5f && move.direction.x<0);
    assert(TransportNavigation::isClear(move.position,move.position,2,wall));
    // Start touching/overlapping a wall as an attached car may do.
    for(float x:{-2.5f,-2.49f,0.0f,2.49f,2.5f}) {
        move=FollowerEscape::advance({x,0},{1,0},4,2,wall,random);
        assert(TransportNavigation::isClear(move.position,move.position,2,wall));
    }
    const std::vector<Wall> room{{{-50,0},0,1,101},{{50,0},0,1,101},
        {{0,-50},0,101,1},{{0,50},0,101,1}};
    for(int seed=0;seed<20;++seed) {
        std::mt19937 rng(seed);move={{},FollowerEscape::randomDirection(rng),false};
        int bounces=0;
        for(int i=0;i<500;++i) {
            const auto previous=move;
            move=FollowerEscape::advance(move.position,move.direction,3,2,room,rng);
            assert(TransportNavigation::isClear(move.position,move.position,2,room));
            if(!move.bounced) assert(near(move.direction.x,previous.direction.x) && near(move.direction.z,previous.direction.z));
            else ++bounces;
        }
        assert(bounces>5);
    }
    // Diagonal walls use their rotated normal; the speed/distance stays bounded.
    const std::vector<Wall> diagonal{{{0,0},.7f,2,200}};
    move=FollowerEscape::advance({-70,0},{1,0},100,2,diagonal,random);
    assert(move.bounced && TransportNavigation::isClear(move.position,move.position,2,diagonal));
    assert(TransportNavigation::distance({-70,0},move.position)<=100.01f);
}
int main() { water();horizontalWater();patrolBetweenAttacks();groundedFollowerWater();fleeing();std::cout<<"BreathEnemy: water, patrol and combat transitions, terrain, walls, resets and fleeing passed.\n"; }
'''.replace('ENEMY_CODE',enemy_logic()).replace('MODEL_SPHERE',model_sphere)
for project in root.glob('*.vcxproj*'):
    entries=[n.attrib.get('Include') for n in ET.parse(project).iter()]
    for name in ('gameobject\\BreathEnemy.cpp','gameobject\\BreathEnemy.h','system\\FollowerEscape.h'):
        assert entries.count(name)==1,(project,name)
model=(root/'assets/model/car_white.x').read_text()
assert '0.950000;0.950000;0.950000;1.000000;;' in model
with tempfile.TemporaryDirectory(prefix='breath-enemy-') as temp:
    d=Path(temp)
    for folder in ('gameobject','system'): (d/folder).mkdir()
    (d/'gameobject/gameobject.h').write_text(engine)
    for name in ('IScene.h','commontypes.h','collision.h'):
        (d/'system'/name).write_text('#pragma once\n#include "../gameobject/gameobject.h"\n')
    for name in ('enemy.h','BreathEnemy.h','BreathEnemy.cpp','FollowerCar.h','FollowerCar.cpp'):
        (d/'gameobject'/name).write_bytes((root/'gameobject'/name).read_bytes())
    for name in ('EnemyNavigation.h','TransportNavigation.h','FollowerEscape.h'):
        (d/'system'/name).write_bytes((root/'system'/name).read_bytes())
    (d/'check.cpp').write_text(harness)
    subprocess.run(['g++','-std=c++20','-Wall','-Wextra','-Werror','-Wno-unused-parameter','-Wno-unused-const-variable',
        '-fsanitize=address,undefined','-fno-omit-frame-pointer','-I',temp,str(d/'check.cpp'),
        str(d/'gameobject/BreathEnemy.cpp'),str(d/'gameobject/FollowerCar.cpp'),'-o',str(d/'check')],check=True)
    subprocess.run([str(d/'check')],check=True)
