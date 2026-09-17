#include "../system/BranchDetour.h"
#include <cassert>
#include <iostream>
using namespace TransportNavigation;
int main() {
    // T junction: approach from south; player east; wrong road west.
    std::vector<Wall> walls{{{0,-60},0,600,20},{{-175,175},0,250,250},{{175,175},0,250,250}};
    int draws=0;
    auto wrong=[&](){++draws; return 0.0f;};
    EnemyNavigation::BranchDetour detour;
    detour.moved({0,-1});
    Point target=detour.target({0,0},{250,0},10,100,.5f,walls,wrong);
    assert(target.x < -90 && std::abs(target.z)<30 && draws==2);
    assert(isClear({},target,10,walls));
    assert(detour.target({-10,0},{250,0},10,100,.5f,walls,wrong)==target);
    assert(draws==2); // One decision, not a new coin flip every frame.
    assert((detour.target(target,{250,0},10,100,.5f,walls,wrong)==Point{250,0}));
    assert(draws==2); // Resume pursuit, don't choose again at the same junction.
    detour.reset();
    detour.moved({0,-1});
    auto chase=[](){return .5f;};
    assert((detour.target({0,0},{250,0},10,100,.5f,walls,chase)==Point{250,0}));
    for (float roll : {.0f,.1f,.2f,.3f,.4f,.5f,.6f,.7f,.8f,.9f}) {
        detour.reset(); detour.moved({0,-1});
        target=detour.target({0,0},{250,0},10,100,.5f,walls,[&](){return roll;});
        assert((target.x<0)==(roll<.5f));
    }
    detour.reset(); draws=0;
    assert((detour.target({0,0},{250,0},10,100,.5f,{},wrong)==Point{250,0}));
    assert(draws==0); // Open ground is not a junction.
    walls={{{0,-60},0,600,20},{{0,60},0,600,20}};
    assert((detour.target({0,0},{250,0},10,100,.5f,walls,wrong)==Point{250,0}));
    assert(draws==0); // A straight corridor isn't a junction either.
    std::cout << "Branch detour tests passed.\n";
}
