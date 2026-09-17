#pragma once
#include "EnemyNavigation.h"

namespace EnemyNavigation {
// Detect separate corridor mouths, not individual open rays in an open room.
class BranchDetour {
    bool active{};
    bool latched{};
    Point junction{}, destination{}, previousMove{};
public:
    void reset() { *this = BranchDetour{}; }
    template<class Random>
    Point target(Point start, Point player, float radius, float probe,
        float probability, const std::vector<Wall>& walls, Random&& random,
        float travel = 100.0f, float unlockDistance = 125.0f) {
        if (active) {
            if (distance(start, destination) > 2.0f && isClear(start, destination, radius, walls))
                return destination;
            active = false;
        }
        if (latched) {
            if (distance(start, junction) < unlockDistance) return player;
            latched = false;
        }
        constexpr int samples = 32;
        bool open[samples]{};
        Point ends[samples]{};
        int closed = -1;
        for (int i=0; i<samples; ++i) {
            const float angle = 6.28318530718f * i / samples;
            ends[i] = {start.x + std::cos(angle)*probe, start.z + std::sin(angle)*probe};
            open[i] = isClear(start, ends[i], radius, walls);
            if (!open[i]) closed=i;
        }
        if (closed<0) return player;
        std::vector<Point> exits;
        for (int step=1; step<=samples; ++step) {
            const int begin=step;
            while (step<=samples && open[(closed+step)%samples]) ++step;
            if (step>begin) exits.push_back(ends[(closed+(begin+step-1)/2)%samples]);
        }
        if (exits.size()<3) return player;
        // The route direction identifies the player's road even behind a wall.
        ChaseRoute route;
        const Point toward = route.nextMove(start, player, radius, 0, 1, walls);
        const float towardLength = distance({}, toward);
        if (towardLength < 0.00001f) return player;
        int playerExit=0, backExit=-1;
        float best=-2, backBest=-2;
        for (size_t i=0; i<exits.size(); ++i) {
            const Point dir{(exits[i].x-start.x)/probe,(exits[i].z-start.z)/probe};
            const float score=(dir.x*toward.x+dir.z*toward.z)/towardLength;
            if (score>best) { best=score; playerExit=static_cast<int>(i); }
            const float back=-(dir.x*previousMove.x+dir.z*previousMove.z);
            if (back>backBest) { backBest=back; backExit=static_cast<int>(i); }
        }
        std::vector<Point> alternatives;
        for (size_t i=0; i<exits.size(); ++i)
            if (static_cast<int>(i)!=playerExit &&
                !(backBest>0.5f && static_cast<int>(i)==backExit)) alternatives.push_back(exits[i]);
        if (alternatives.empty()) return player;
        latched=true;
        junction=start;
        if (random() >= std::clamp(probability,0.0f,1.0f)) return player;
        const size_t chosen=std::min(alternatives.size()-1,
            static_cast<size_t>(random()*alternatives.size()));
        destination=alternatives[chosen];
        // Extend into the chosen road only as far as the body can safely fit.
        const Point extended{start.x+(destination.x-start.x)*travel/probe,
                             start.z+(destination.z-start.z)*travel/probe};
        if (isClear(start,extended,radius,walls)) destination=extended;
        active=true;
        return destination;
    }
    void moved(Point move) {
        const float length=distance({},move);
        if (length>0.00001f) previousMove={move.x/length,move.z/length};
    }
};
}
