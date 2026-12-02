"""Exercise shared Perlin+jitter settings and the real Stage1 layouts."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parent.parent
engine=r'''
#pragma once
#include <cmath>
constexpr float PI=3.14159265358979323846f;
struct Vector3 {
    float x{},y{},z{};
    Vector3()=default;
    Vector3(float a,float b,float c):x(a),y(b),z(c){}
};
'''
code=r'''
#include "scene/Stage1.h"
#include "scene/StageFloorMask.h"
#include "system/GrassPlacement.h"
#include <cassert>
#include <iostream>
#include <set>
#include <fstream>
int main(int argc,char** argv) {
    (void)argc;
    using namespace GrassPlacement;
    static_assert(CELL_SIZE==25);
    static_assert(WHITE_FLOWER_RATIO==0.4f);
    for (size_t count : {0u,1u,2u,5u,10u,17u,100u,1600u}) {
        std::vector<Instance> sample(count);
        for (size_t i=0;i<count;++i) sample[i]={float(i),float(i+1),0.7f,16,1};
        const auto before=sample;
        assignKinds(sample);
        auto again=before;
        assignKinds(again);
        size_t flowers=0;
        for (size_t i=0;i<count;++i) {
            const auto& p=sample[i];
            assert(p.x==before[i].x && p.z==before[i].z && p.yaw==before[i].yaw &&
                p.height==before[i].height && p.tint==before[i].tint);
            assert(p.kind==again[i].kind);
            flowers += p.kind==Kind::WhiteFlower;
        }
        assert(flowers==size_t(std::round(count*WHITE_FLOWER_RATIO)));
    }
    assert(generate(1,[](float,float,float){return false;}).empty());
    const auto all=generate(1,[](float,float,float){return true;});
    const auto repeated=generate(1,[](float,float,float){return true;});
    assert(!all.empty() && all.size()<=1600 && all.size()==repeated.size());
    for (int stage=0;stage<=6;++stage) {
        const auto other=generate(stage,[](float,float,float){return true;});
        assert(other.size()==all.size());
        for (size_t i=0;i<all.size();++i)
            assert(other[i].x==all[i].x && other[i].z==all[i].z && other[i].height==all[i].height && other[i].kind==all[i].kind);
    }
    std::set<std::pair<int,int>> cells;
    for(size_t i=0;i<all.size();++i) {
        const auto& p=all[i];
        assert(p.x==repeated[i].x && p.z==repeated[i].z);
        assert(p.height>=GRASS_MIN_HEIGHT && p.height<=GRASS_MAX_HEIGHT && p.yaw>=0 && p.yaw<2*PI);
        assert(cells.insert({int((p.x+500)/25),int((p.z+500)/25)}).second);
    }
    assert(std::abs(perlin(-1.00001f,0.45f)-perlin(-0.99999f,0.45f))<0.001);
    Stage1 stage;
    for(int reflection=0;reflection<4;++reflection) {
        const auto r=static_cast<StageReflection>(reflection);
        const auto settings=reflectStageSettings(stage.getSettings(),r);
        std::vector<TransportNavigation::Wall> fixed, walls;
        for(const auto& w:settings.fixedWalls)
            fixed.push_back({{w.position.x,w.position.z},w.rotationY,w.width,w.depth});
        walls=fixed;
        for(const auto& w:settings.breakableWalls)
            walls.push_back({{w.position.x,w.position.z},w.rotationY,w.width,w.depth});
        StageFloorMask floor;
        floor.rebuild(1000,1000,{settings.playerStartPosition.x,settings.playerStartPosition.z},fixed);
        const auto allowed=[&](float x,float z,float radius) {
            const auto p=reflectStagePosition({x,0,z},r);
            for(float dx:{-radius,0.0f,radius}) for(float dz:{-radius,0.0f,radius})
                if(floor.isRestricted({p.x+dx,p.z+dz})) return false;
            if(!TransportNavigation::isClear({p.x,p.z},{p.x,p.z},radius,walls)) return false;
            const auto away=[&](Vector3 c,float distance) {
                return std::hypot(p.x-c.x,p.z-c.z)>distance;
            };
            if(!away(settings.playerStartPosition,38) || !away(settings.exitPosition,settings.exitRadius+10)) return false;
            for(const auto& item:settings.collectibles) if(!away(item,22)) return false;
            return true;
        };
        const auto plants=generate(1,allowed);
        assert(!plants.empty());
        const auto flowers=std::count_if(plants.begin(),plants.end(),[](const auto& p){return p.kind==Kind::WhiteFlower;});
        assert(size_t(flowers)==size_t(std::round(plants.size()*WHITE_FLOWER_RATIO)));
        std::cout<<"Stage1 reflection "<<reflection<<": "<<plants.size()<<" plants\n";
        for(const auto& p:plants) assert(allowed(p.x,p.z,CLEARANCE));
        if(reflection==0 && argv[1][0]) {
            std::ofstream out(argv[1]);
            for(const auto& p:plants) out<<p.x<<','<<p.z<<','<<p.height<<'\n';
        }
    }
}
'''
with tempfile.TemporaryDirectory() as temp:
    dest=Path(temp)
    for path in ("scene/Stage1.h","scene/Stage1.cpp","scene/Stage.h","scene/StageFloorMask.h",
                 "system/FloorIntro.h","system/TransportNavigation.h","system/GrassPlacement.h"):
        target=dest/path;target.parent.mkdir(parents=True,exist_ok=True);shutil.copyfile(root/path,target)
    (dest/"system/commontypes.h").write_text(engine)
    (dest/"check.cpp").write_text(code)
    exe=dest/"check"
    subprocess.run(["g++","-std=c++20","-Wall","-Wextra","-Werror","-I",str(dest),str(dest/"check.cpp"),str(dest/"scene/Stage1.cpp"),"-o",str(exe)],check=True)
    subprocess.run([str(exe),sys.argv[1] if len(sys.argv)>1 else ""],check=True)
print("Grass placement passed: shared settings on stages 0-6, 25-unit cells, reproducibility, Perlin continuity, wall/floor/landmark clearance.")
