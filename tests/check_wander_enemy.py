"""Compile real WanderEnemy logic; simulate image routes, combat, return and jumps."""
from pathlib import Path
import ast
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from enemy_test_support import enemy_logic, block

root = Path(__file__).resolve().parent.parent
module = ast.parse((root/'tests/check_stage_initialization.py').read_text())
engine = next(ast.literal_eval(n.value) for n in module.body if isinstance(n,ast.Assign)
              and any(isinstance(t,ast.Name) and t.id=='engine' for t in n.targets))
def map_walls(floor):
    source=(root/f'scene/Stage{floor}.cpp').read_text(encoding='utf-8-sig')
    sources=[(block(source,'const std::vector<FixedWallSettings>'),'false'), (block(source,'const std::vector<BreakableWallSettings>'),'true')]
    result=['{{0,-500},0,1004,2,100,false}', '{{0,500},0,1004,2,100,false}',
            '{{-500,0},PI*.5f,1004,2,100,false}', '{{500,0},PI*.5f,1004,2,100,false}']
    pattern=r'Vector3\(([^)]+)\),\s*([^,]+),\s*([^,]+),\s*([^,]+),\s*([^,}]+)'
    for source,jumpable in sources:
        for pos,rot,width,height,depth in re.findall(pattern,source):
            x,_,z=pos.split(',')
            result.append('{{'+x+','+z+'},'+','.join([rot,width,depth,height,jumpable])+'}')
    return 'const std::vector<Wall> floor'+str(floor)+'Walls{'+','.join(result)+'};'

harness=r'''
#include <cassert>
#include <iostream>
#include <limits>
#include <type_traits>
#include "gameobject/WanderEnemy.h"
using Wall=TransportNavigation::Wall;
using Point=TransportNavigation::Point;
ENEMY_CODE
void enemy::update(uint64_t) {}
void enemy::draw(uint64_t) {}
void enemy::dispose() {}
MAPS
float length(Vector3 v) { return std::hypot(v.x,v.z); }
bool near(float a,float b) { return std::abs(a-b)<.001f; }
Sphere sphere(const WanderEnemy& w) { return {w.getSRT().pos,11.1733f*w.getSRT().scale.x}; }
void spawn(WanderEnemy& w,const std::vector<Vector3>& route) {
    w.init();w.setPatrolRoute(route);
    auto p=w.getSRT();p.pos=route.front();w.setSRT(p);w.setHomePosition(p.pos);
}
Point tick(WanderEnemy& w,const std::vector<Wall>& walls,const Sphere* target=nullptr,uint64_t dt=16667) {
    EnemyNavigation::ChaseRoute route;
    const auto move=w.navigate(dt,sphere(w),target,walls,route);
    auto p=w.getSRT();p.pos.x+=move.x;p.pos.z+=move.z;p.pos.y=w.groundOffset();w.setSRT(p);
    assert(std::isfinite(p.pos.x) && std::isfinite(p.pos.z) && p.pos.y>=0);
    for(const auto& wall:walls)
        if(TransportNavigation::intersects({p.pos.x,p.pos.z},{p.pos.x,p.pos.z},wall,sphere(w).radius))
            assert(w.isAirborne() && p.pos.y-sphere(w).radius>=wall.height-.001f);
    return move;
}
void attackAnimation() {
    WanderEnemy w(nullptr);w.init();
    assert(w.updateFollowerAttack(1500000,{},{{0,{{10,0,0},0}}},{})==0);
    assert(w.isAttackSpinning());
    w.updateAttackAnimation(w.attackSpinDurationMicroseconds()/2);
    assert(std::abs(w.attackSpinAngle()-PI)<.0001f);
    w.onDefeated();assert(!w.isAttackSpinning());
    w.init();assert(!w.isAttackSpinning());
}
void patrols() {
    int totalJumps=0;
    for(int floor:{3,4}) {
        const auto& walls=floor==3 ? floor3Walls : floor4Walls;
        const auto& routes=WanderEnemy::getPatrolRoutes(floor);
        assert(routes.size()==2);
        for(const auto& route:routes) {
            WanderEnemy w(nullptr);spawn(w,route);
            size_t next=1;int laps=0,jumps=0;
            for(int frame=0;frame<20000 && laps<2;++frame) {
                const bool beforeAir=w.isAirborne();
                const auto before=w.getSRT();
                const auto move=tick(w,walls);
                if(!beforeAir && w.isAirborne()) ++jumps;
                if(!beforeAir && !w.isAirborne())
                    assert(TransportNavigation::distance({},move)<=enemy::getChaseMoveDistance(16667)+.001f);
                assert(!w.isReturningHome());
                if(length(w.getSRT().pos-route[next])<.11f && !w.isAirborne()) {
                    next=(next+1)%route.size();
                    if(next==1) ++laps;
                }
                // Every movement stays on the currently drawn segment, including the jump.
                const auto a=route[(next+route.size()-1)%route.size()], b=route[next];
                const auto p=w.getSRT().pos;
                const float segment=length(b-a);
                if(segment>0) assert(std::abs((b.x-a.x)*(p.z-a.z)-(b.z-a.z)*(p.x-a.x))/segment<.12f);
                (void)before;
            }
            if(laps!=2) std::cerr<<"Incomplete route: floor "<<floor<<" spawn "<<route[0].x<<","<<route[0].z<<" at "<<w.getSRT().pos.x<<","<<w.getSRT().pos.z<<" next "<<next<<"\n";
            assert(laps==2 && jumps>0);
            totalJumps+=jumps;
        }
    }
    assert(totalJumps>=8);
}
void pursuitAndReturn() {
    WanderEnemy w(nullptr);spawn(w,{{0,0,0},{100,0,0},{100,0,100},{0,0,100}});
    enemy* base=&w;
    assert(base->settings().maxHealth==DEFAULT_WANDER_HEALTH && base->settings().defeatedCollectibleRequiredFollowerCount==3);
    assert(near(w.getSRT().scale.x,enemy::getSettings().scale*.8f));
    assert(near(base->movementDistance(16667),enemy::getChaseMoveDistance(16667)));
    assert(near(base->visionRange(),enemy::getVisionRange()*DEFAULT_VISION_MULTIPLIER));
    for(int i=0;i<20;++i) tick(w,{});
    const Sphere player{{500,0,500},5};
    const std::vector<EnemyFollowerTarget> followers{{1,{{10,0,30},5}},{2,{{10,0,40},5}}};
    assert(enemy::selectChaseTarget(-1,{},PI,player,followers,w.visionRange(),w.chaseReleaseDistance())==1);
    const Sphere target{{50,0,100},5};
    for(int i=0;i<40;++i) tick(w,{},&target);
    assert(!w.isReturningHome());
    const float release=w.chaseReleaseDistance();
    assert(enemy::selectChaseTarget(-1,{},-PI*.5f,{{release+.01f,0,0},0},{},w.visionRange(),release)==-2);
    tick(w,{});assert(w.isReturningHome());
    for(int i=0;i<300 && w.isReturningHome();++i) {
        assert(w.updateFollowerAttack(2000000,w.getSRT().pos,{{0,{w.getSRT().pos,5}}},{})==-1);
        tick(w,{});
    }
    assert(!w.isReturningHome() && length(w.getSRT().pos)<.11f);
    tick(w,{});assert(w.getSRT().pos.x>0 && near(w.getSRT().pos.z,0));
    assert(w.updateFollowerAttack(1499999,{},{{0,{{20,0,0},5}}},{})==-1);
    assert(w.updateFollowerAttack(1,{},{{0,{{20,0,0},5}}},{})==0);
    w.init();assert(!w.isReturningHome() && !w.isAirborne() && w.groundOffset()==0);
}
void returnAroundWalls() {
    for(bool gate:{false,true}) {
        const std::vector<Wall> walls = gate ? std::vector<Wall>{
            {{0,0},0,50,180,100,false},{{-90,0},0,25,500,100,true}}
            : std::vector<Wall>{{{0,0},0,50,180,100,false}};
        WanderEnemy w(nullptr);spawn(w,{{-180,0,0},{-180,0,150}});
        auto p=w.getSRT();p.pos={180,0,0};w.setSRT(p);
        w.beginReturnHome();
        bool jumped=false,detoured=false;
        for(int i=0;i<2000 && w.isReturningHome();++i) {
            tick(w,walls);
            jumped |= w.isAirborne();detoured |= std::abs(w.getSRT().pos.z)>100;
            assert(!TransportNavigation::intersects({w.getSRT().pos.x,w.getSRT().pos.z},
                {w.getSRT().pos.x,w.getSRT().pos.z},walls[0],sphere(w).radius));
        }
        assert(!w.isReturningHome() && length(w.getSRT().pos-Vector3(-180,0,0))<.11f);
        assert(detoured && jumped==gate);
        tick(w,walls);assert(w.getSRT().pos.z>0); // Resume patrol.
    }
    // The narrow gate between the outer boundary and a fixed wall is the short return route.
    {
        WanderEnemy w(nullptr);spawn(w,WanderEnemy::getPatrolRoutes(3).front());
        auto p=w.getSRT();p.pos={100,0,-450};w.setSRT(p);w.beginReturnHome();
        bool jumped=false;float travelled=0;
        for(int i=0;i<2000 && w.isReturningHome();++i) {
            const auto move=tick(w,floor3Walls);travelled+=std::hypot(move.x,move.z);jumped|=w.isAirborne();
        }
        assert(!w.isReturningHome() && jumped && travelled<350);
    }
    // Actual floors: return from every patrol corner with intact breakable walls.
    for(int floor:{3,4}) for(const auto& route:WanderEnemy::getPatrolRoutes(floor)) {
        const auto& walls=floor==3 ? floor3Walls:floor4Walls;
        for(size_t point=1;point<route.size();++point) {
            WanderEnemy w(nullptr);spawn(w,route);
            auto p=w.getSRT();p.pos=route[point];w.setSRT(p);w.beginReturnHome();
            for(int i=0;i<8000 && w.isReturningHome();++i) tick(w,walls);
            if(w.isReturningHome()) std::cerr<<"Stuck floor "<<floor<<" point "<<point<<" at "<<w.getSRT().pos.x<<","<<w.getSRT().pos.z<<"\n";
            assert(!w.isReturningHome() && length(w.getSRT().pos-route.front())<.11f);
        }
    }
    std::cout<<"Wander return: fixed-wall detours, breakable-wall jumps, patrol resume and both real floors passed.\n";
}
void jumpEdges() {
    for(float height:{100.0f,230.0f}) {
        std::vector<Wall> walls{{{0,0},PI*.2f,30,130,height,true}};
        WanderEnemy w(nullptr);spawn(w,{{-150,0,0},{150,0,0}});
        bool jumped=false;float peak=0;
        for(int i=0;i<800 && w.getSRT().pos.x<149.9f;++i) {
            tick(w,walls);
            if(w.isAirborne()) {
                jumped=true;peak=std::max(peak,w.groundOffset());
                const auto before=w.getSRT();const float y=w.groundOffset();
                tick(w,walls,nullptr,0);assert(near(length(w.getSRT().pos-before.pos),0) && near(y,w.groundOffset()));
                assert(w.updateFollowerAttack(2000000,w.getSRT().pos,{{0,{w.getSRT().pos,1}}},{})==-1);
            }
        }
        assert(jumped && peak>height && w.getSRT().pos.x>149.9f && !w.isAirborne());
        spawn(w,{{-150,0,0},{150,0,0}});
        for(int i=0;i<800 && !w.isAirborne();++i) tick(w,walls);
        assert(w.isAirborne());
        assert(TransportNavigation::isClear({w.safeGroundPosition().x,w.safeGroundPosition().z},
            {w.safeGroundPosition().x,w.safeGroundPosition().z},sphere(w).radius,walls));
        w.onDefeated();assert(!w.isAirborne() && w.groundOffset()==0);
    }
    WanderEnemy w(nullptr);spawn(w,{{-100,0,0},{100,0,0}});
    const std::vector<Wall> boundary{{{0,0},0,2,1000,100,false}};
    for(int i=0;i<300;++i) { tick(w,boundary);assert(!w.isAirborne()); }
    assert(w.getSRT().pos.x<0);
    // An interior fixed wall and a fixed wall behind a breakable gate both forbid jumping.
    for(const std::vector<Wall>& walls : std::vector<std::vector<Wall>>{
        {{{0,0},0,50,150,100,false}},
        {{{-30,0},0,25,150,100,true},{{0,0},0,25,150,100,false}}}) {
        spawn(w,{{-100,0,0},{100,0,0}});
        for(int i=0;i<300;++i) { tick(w,walls);assert(!w.isAirborne()); }
        assert(w.getSRT().pos.x<0);
        Vector3 takeoff;assert(!w.consumeJumpStart(takeoff));
    }
    w.setPatrolRoute({});tick(w,{}); // Empty route is safe.
}
int main(int argc,char**) {
    if(argc>1) {
        WanderEnemy w(nullptr);w.init();enemy* e=&w;
        assert(e->settings().maxHealth==12 && e->settings().defeatedCollectibleRequiredFollowerCount==4);
        assert(near(e->getSRT().scale.x,enemy::getSettings().scale*.6f));
        assert(near(e->movementDistance(16667),enemy::getChaseMoveDistance(16667)*2));
        assert(near(e->visionRange(),enemy::getVisionRange()*.5f));
        assert(near(e->chaseReleaseDistance(),75));
        assert(near(e->attackSettings().intervalSeconds,.3f));
        assert(e->attackSpinDurationMicroseconds()==700000);
        assert(near(e->attackSettings().range,e->visionRange()*.3f));
        std::cout<<"WanderEnemy independent cpp settings passed.\n";
    } else {
        static_assert(std::is_base_of_v<enemy,WanderEnemy>);
        attackAnimation();pursuitAndReturn();patrols();jumpEdges();returnAroundWalls();
        std::cout<<"WanderEnemy: all four image routes loop twice, pursuit/return, jumps, boundary safety and resets passed.\n";
    }
}
'''
harness=harness.replace('DEFAULT_WANDER_HEALTH',re.search(r'WANDER_HEALTH = ([^;]+);',(root/'gameobject/WanderEnemy.cpp').read_text())[1])
vision_multiplier=re.search(r'WANDER_VISION_MULTIPLIER = ([^;]+);',(root/'gameobject/WanderEnemy.cpp').read_text())[1]
harness=harness.replace('DEFAULT_VISION_MULTIPLIER',vision_multiplier)
harness=harness.replace('ENEMY_CODE',enemy_logic()).replace('MAPS',map_walls(3)+'\n'+map_walls(4))
for project in root.glob('*.vcxproj*'):
    entries=[n.attrib.get('Include') for n in ET.parse(project).iter()]
    assert entries.count('gameobject\\WanderEnemy.cpp')==1 and entries.count('gameobject\\WanderEnemy.h')==1
with tempfile.TemporaryDirectory(prefix='wander-enemy-') as temp:
    directory=Path(temp)
    for name in ['gameobject','system']: (directory/name).mkdir()
    (directory/'gameobject/gameobject.h').write_text(engine)
    for name in ['IScene.h','commontypes.h','collision.h']:
        (directory/'system'/name).write_text('#pragma once\n#include "../gameobject/gameobject.h"\n')
    for name in ['enemy.h','WanderEnemy.h','WanderEnemy.cpp']:
        (directory/'gameobject'/name).write_bytes((root/'gameobject'/name).read_bytes())
    for name in ['EnemyNavigation.h','TransportNavigation.h']:
        (directory/'system'/name).write_bytes((root/'system'/name).read_bytes())
    (directory/'check.cpp').write_text(harness)
    command=['g++','-std=c++20','-Wall','-Wextra','-Werror','-Wno-unused-parameter','-O1',
             '-fsanitize=address,undefined','-fno-omit-frame-pointer','-I',temp,
             str(directory/'check.cpp'),str(directory/'gameobject/WanderEnemy.cpp'),'-o',str(directory/'check')]
    subprocess.run(command,check=True);subprocess.run([str(directory/'check')],check=True)
    source=(directory/'gameobject/WanderEnemy.cpp').read_text()
    for name,value in [('WANDER_HEALTH','12'),('WANDER_REQUIRED_FOLLOWERS','4'),('WANDER_SPEED_MULTIPLIER','2.0f'),
                       ('WANDER_SIZE_MULTIPLIER','.6f'),('WANDER_VISION_MULTIPLIER','.5f'),
                       ('WANDER_CHASE_RELEASE_DISTANCE','75.0f'),('WANDER_ATTACK_INTERVAL_SECONDS','.3f'),
                       ('WANDER_ATTACK_RANGE_MULTIPLIER','.3f'),('WANDER_ATTACK_SPIN_DURATION_US','700000')]:
        source=re.sub(r'('+name+r' = )[^;]+;',r'\g<1>'+value+';',source,count=1)
    (directory/'gameobject/WanderEnemy.cpp').write_text(source)
    subprocess.run(command,check=True);subprocess.run([str(directory/'check'),'tuned'],check=True)
