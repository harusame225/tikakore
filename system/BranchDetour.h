#pragma once
#include "EnemyNavigation.h"

namespace EnemyNavigation {
// Complete routes to the player; no temporary destination that ignores them.
class DetourChaseRoute {
    ChaseRoute direct;
    std::vector<Point> path;
    std::vector<Wall> plannedWalls;
    Point plannedTarget{};
    float plannedRadius{-1};
    size_t next{};
    bool initialized{}, preferLong{};

    static float length(Point start, const std::vector<Point>& route) {
        float result=0;
        for (Point point:route) { result+=distance(start,point); start=point; }
        return result;
    }
public:
    void reset() { *this=DetourChaseRoute{}; }
    static std::vector<Point> longerPath(Point start, Point player, float radius,
        float minimumExtra, const std::vector<Wall>& walls) {
        const auto shortest=TransportNavigation::Route::plan(start,player,radius,walls);
        // No fabricated zigzag in open ground, or detour into an unreachable room.
        if (shortest.size()<2) return {};
        std::vector<Point> blocked(shortest.begin(),shortest.end()-1);
        auto alternative=TransportNavigation::Route::plan(start,player,radius,walls,blocked);
        if (alternative.empty() || length(start,alternative) < length(start,shortest)+std::max(minimumExtra,0.01f))
            return {};
        return alternative;
    }
    template<class Random>
    Point nextMove(Point start, Point player, float radius, float targetRadius,
        float maximumMove, const std::vector<Wall>& walls, float probability,
        float minimumExtra, float replanDistance, Random&& random) {
        if (maximumMove<=0) return {};
        // A player who comes into reach must be pursued immediately, including
        // during a long route. This also handles small players against walls.
        if (isClear(start,player,radius,walls)) {
            path.clear(); initialized=false;
            return direct.nextMove(start,player,radius,targetRadius,maximumMove,walls);
        }
        const bool changed=walls!=plannedWalls || radius!=plannedRadius;
        if (!initialized || changed || distance(player,plannedTarget)>=std::max(replanDistance,1.0f)) {
            // Preserve the chosen preference while reacting to a moving player.
            if (!initialized || changed) preferLong=random()<std::clamp(probability,0.0f,1.0f);
            if (initialized && !changed && next+1<path.size() && isClear(start,path[next],radius,walls)) {
                // Keep the selected side of the obstacle while updating the
                // remaining route to the live player; don't flip sides each frame.
                const Point corner=path[next];
                auto tail=TransportNavigation::Route::plan(corner,player,radius,walls);
                path.clear();
                if (!tail.empty()) {
                    path.push_back(corner);
                    path.insert(path.end(),tail.begin(),tail.end());
                }
            } else {
                path=preferLong ? longerPath(start,player,radius,minimumExtra,walls) : std::vector<Point>{};
            }
            next=0;
            plannedWalls=walls; plannedRadius=radius; plannedTarget=player; initialized=true;
            direct.reset();
        }
        while (next<path.size() && distance(start,path[next])<0.001f) ++next;
        // Final approach always tracks the current player and stops at contact.
        if (next+1>=path.size())
            return direct.nextMove(start,player,radius,targetRadius,maximumMove,walls);
        const Point corner=path[next];
        if (!isClear(start,corner,radius,walls)) {
            path.clear(); initialized=false;
            return direct.nextMove(start,player,radius,targetRadius,maximumMove,walls);
        }
        const float rate=std::min(1.0f,maximumMove/distance(start,corner));
        return {(corner.x-start.x)*rate,(corner.z-start.z)*rate};
    }
};
}
