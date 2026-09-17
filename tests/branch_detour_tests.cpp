#include "../system/BranchDetour.h"
#include <cassert>
#include <iostream>
using namespace TransportNavigation;
float length(Point start,const std::vector<Point>& path) {
    float result=0;
    for(auto p:path) {result+=distance(start,p);start=p;}
    return result;
}
int main() {
    const Point start{-150,0}, goal{150,70};
    const std::vector<Wall> walls{{{0,0},0,40,160}};
    const auto shortest=Route::plan(start,goal,5,walls);
    const auto longer=EnemyNavigation::DetourChaseRoute::longerPath(start,goal,5,25,walls);
    assert(!longer.empty() && longer.back()==goal);
    assert(length(start,longer)>=length(start,shortest)+25);
    Point previous=start;
    for(auto p:longer) {assert(isClear(previous,p,5,walls));previous=p;}
    for(float roll:{.0f,.1f,.2f,.3f,.4f,.5f,.6f,.7f,.8f,.9f}) {
        EnemyNavigation::DetourChaseRoute route;
        int draws=0;
        auto random=[&](){++draws;return roll;};
        Point position=start;
        auto move=route.nextMove(position,goal,5,3,1,walls,.5f,25,25,random);
        assert((move.z<0)==(roll<.5f));
        position={position.x+move.x,position.z+move.z};
        for(int frame=0;frame<2000 && distance(position,goal)>8.001f;++frame) {
            move=route.nextMove(position,goal,5,3,1,walls,.5f,25,25,random);
            Point after{position.x+move.x,position.z+move.z};
            assert(distance({},move)<=1.00001f && isClear(position,after,5,walls));
            position=after;
        }
        assert(distance(position,goal)<=8.001f && draws==1);
    }
    EnemyNavigation::DetourChaseRoute route;
    auto random=[](){return .0f;};
    assert(route.nextMove(start,goal,5,3,1,walls,1,25,25,random).z<0);
    // Occluded moving player: update the full route, retain the original coin flip.
    assert(route.nextMove(start,{150,-70},5,3,1,walls,1,25,25,random).z<0);
    // Moving player now stands behind the enemy: stop the old route immediately.
    assert(route.nextMove(start,{-200,0},5,3,1,walls,1,25,25,random).x<0);
    route.reset();
    assert(route.nextMove(start,goal,5,3,0,walls,1,25,25,random)==Point{});
    // A single corridor gives no alternate complete route.
    const std::vector<Wall> corridor{{{0,-20},0,500,10},{{0,20},0,500,10}};
    assert(EnemyNavigation::DetourChaseRoute::longerPath({-100,0},{100,0},5,25,corridor).empty());
    assert(EnemyNavigation::DetourChaseRoute::longerPath(start,goal,5,25,{}).empty());
    // Closed room cannot be reached; don't wander toward a random waypoint.
    const std::vector<Wall> closed{{{0,0},0,20,400},{{200,0},0,20,400},
                                 {{100,-200},0,200,20},{{100,200},0,200,20}};
    assert(EnemyNavigation::DetourChaseRoute::longerPath(start,goal,5,25,closed).empty());
    // Removing the wall invalidates the detour and immediately restores pursuit.
    route.reset();
    route.nextMove(start,goal,5,3,1,walls,1,25,25,random);
    assert(route.nextMove(start,goal,5,3,1,{},1,25,25,random).z>0);
    std::cout << "Long-route pursuit passed: 50% choice, full reachable route, speed/walls, moving player, fallback and reset.\n";
}
