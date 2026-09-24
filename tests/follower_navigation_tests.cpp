#include "gameobject/FollowerCar.h"
#include <cassert>
#include <iostream>
using namespace TransportNavigation;
#include "transport_map_fixture.h"

Vector3 vector(Point p) { return Vector3(p.x, 0, p.z); }
Point position(const FollowerCar& car) { return { car.getSRT().pos.x, car.getSRT().pos.z }; }
void place(FollowerCar& car, Point p) { auto s=car.getSRT(); s.pos=vector(p); car.setSRT(s); }
Point advance(FollowerCar& car, Point formation, Point player, const std::vector<Wall>& walls, float dt=1)
{
    const Point start=position(car);
    const auto v=car.calculateFollowMove(vector(formation),vector(player),5,dt,walls);
    const Point next{start.x+v.x,start.z+v.z};
    assert(std::isfinite(v.x) && std::isfinite(v.z));
    assert(distance(start,next)<=FollowerCar::getSettings().followMaxSpeed*dt+.001f);
    assert(isClear(start,next,5,walls));
    place(car,next);return next;
}
void reaches(Point start, Point goal, const std::vector<Wall>& walls)
{
    FollowerCar car(nullptr);car.init();place(car,start);
    for(int i=0;i<20000 && distance(position(car),goal)>1.001f;++i)
        advance(car,goal,goal,walls,i%3==0?2.0f:i%3==1?1.0f:.5f);
    if(distance(position(car),goal)>1.001f) {
        std::cerr<<"Follower stuck at "<<position(car).x<<","<<position(car).z<<" toward "<<goal.x<<","<<goal.z<<"\n";
        assert(false);
    }
}
int main()
{
    // U-shaped dead end requires moving away from the player to reach the opening.
    const std::vector<Wall> u{{{0,30},0,100,10},{{-50,0},0,10,70},{{50,0},0,10,70}};
    reaches({0,0},{0,70},u);
    reaches({-80,0},{80,0},{{{0,0},.6f,15,100}});
    // A moving player must not flip the chosen side of a symmetrical obstacle.
    const std::vector<Wall> barrier{{{0,0},0,100,10}};
    FollowerCar moving(nullptr);moving.init();place(moving,{0,-60});
    float side=0;
    for(int i=0;i<2000;++i) {
        const Point before=position(moving),goal{i%2==0?-.2f:.2f,60};
        const Point after=advance(moving,goal,goal,barrier);
        if(i==0)side=after.x>0?1.0f:-1.0f;
        if(before.z<-11)assert((after.x-before.x)*side>=-.001f);
    }
    assert(distance(position(moving),{0,60})<2);
    // Invalid formation slots (inside or behind a wall) fall back to the player.
    for(Point slot: {Point{0,0},Point{0,20}}) {
        FollowerCar car(nullptr);car.init();place(car,{0,-80});
        for(int i=0;i<400;++i)advance(car,slot,{0,-30},barrier);
        assert(distance(position(car),{0,-30})<1.001f);
    }
    // A closed breakable gate blocks followers too; destroying it invalidates the route.
    std::vector<Wall> enclosure{{{0,-50},0,110,10},{{-50,0},0,10,100},{{50,0},0,10,100},{{0,50},0,110,10}};
    enclosure.back().jumpable=true;
    FollowerCar gated(nullptr);gated.init();place(gated,{0,0});
    for(int i=0;i<10;++i)assert(distance(advance(gated,{0,90},{0,90},enclosure),{})==0);
    enclosure.pop_back();
    for(int i=0;i<400;++i)advance(gated,{0,90},{0,90},enclosure);
    assert(distance(position(gated),{0,90})<1.001f);
    // stopMove clears the cached corner before recall / attachment release.
    FollowerCar reused(nullptr);reused.init();place(reused,{0,-60});
    advance(reused,{0,60},{0,60},barrier);reused.stopMove();
    FollowerCar fresh(nullptr);fresh.init();place(fresh,position(reused));
    const auto a=reused.calculateFollowMove(vector({-80,60}),vector({-80,60}),5,1,barrier);
    const auto b=fresh.calculateFollowMove(vector({-80,60}),vector({-80,60}),5,1,barrier);
    assert(a.x==b.x && a.z==b.z);
    const auto paused=reused.calculateFollowMove(vector({-80,60}),vector({-80,60}),5,0,barrier);
    assert(paused.x==0 && paused.z==0);
    // All four real floor layouts: followers can return from every cargo spawn after gates open.
    for(Point p:stage1Items)reaches(p,stage1Base,stage1FixedWalls);
    for(Point p:stage2Items)reaches(p,stage2Base,stage2FixedWalls);
    for(Point p:stage3Items)reaches(p,stage3Base,stage3FixedWalls);
    for(Point p:mapItems)reaches(p,mapBase,mapFixedWalls);
    std::cout<<"Follower navigation: U-turn, moving target, rotated walls, formation fallback, gates, reset and four floors passed.\n";
}
