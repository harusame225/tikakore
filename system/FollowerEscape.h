#pragma once
#include <random>
#include "TransportNavigation.h"

// 逃走は方向を保持した直進。方向の乱数は開始時・壁へ衝突した時だけ使う。
namespace FollowerEscape
{
    using TransportNavigation::Point;
    using TransportNavigation::Wall;
    inline Point randomDirection(std::mt19937& random)
    {
        const float angle=std::uniform_real_distribution<float>(0,6.283185307f)(random);
        return {std::cos(angle),std::sin(angle)};
    }
    struct Move { Point position; Point direction; bool bounced{}; };
    inline Move advance(Point start, Point direction, float distance, float radius,
        const std::vector<Wall>& walls, std::mt19937& random)
    {
        using namespace TransportNavigation;
        Move result{start,direction,false};
        distance=std::max(distance,0.0f);radius=std::max(radius,0.0f);
        const float length=std::hypot(direction.x,direction.z);
        if(length<=.000001f || distance==0) return result;
        result.direction={direction.x/length,direction.z/length};
        // 接続車が壁際で水を受けた場合は、最小の押し戻しで外へ出す。
        for(int pass=0;pass<8;++pass) for(const auto& wall:walls)
        {
            auto local=toLocal(result.position,wall);
            const float x=std::abs(wall.width)*.5f+radius+.01f;
            const float z=std::abs(wall.depth)*.5f+radius+.01f;
            if(std::abs(local.x)>=x || std::abs(local.z)>=z) continue;
            if(x-std::abs(local.x)<z-std::abs(local.z)) local.x=local.x>=0 ? x : -x;
            else local.z=local.z>=0 ? z : -z;
            result.position=toWorld(local,wall);
        }
        for(int bounce=0;bounce<16 && distance>.0001f;++bounce)
        {
            const Point end{result.position.x+result.direction.x*distance,
                result.position.z+result.direction.z*distance};
            float fraction=1;
            const Wall* obstacle=nullptr;
            for(const auto& wall:walls)
            {
                if(!intersects(result.position,end,wall,radius)) continue;
                float low=0,high=1;
                for(int step=0;step<22;++step)
                {
                    const float mid=(low+high)*.5f;
                    const Point point{result.position.x+(end.x-result.position.x)*mid,
                        result.position.z+(end.z-result.position.z)*mid};
                    if(intersects(result.position,point,wall,radius)) high=mid;else low=mid;
                }
                if(low<fraction) {fraction=low;obstacle=&wall;}
            }
            if(!obstacle) {result.position=end;break;}
            const float travel=std::max(distance*fraction-.02f,0.0f);
            result.position.x+=result.direction.x*travel;
            result.position.z+=result.direction.z*travel;
            distance-=travel;
            const auto local=toLocal(result.position,*obstacle);
            const float x=std::abs(obstacle->width)*.5f+radius;
            const float z=std::abs(obstacle->depth)*.5f+radius;
            Point normal=std::abs(std::abs(local.x)-x)<std::abs(std::abs(local.z)-z)
                ? Point{local.x>=0?1.0f:-1.0f,0} : Point{0,local.z>=0?1.0f:-1.0f};
            const auto normalEnd=toWorld(normal,*obstacle);
            normal={normalEnd.x-obstacle->center.x,normalEnd.z-obstacle->center.z};
            // 接触面から外へ向かう半球でランダム反射。壁の内側へは向けない。
            const float angle=std::atan2(normal.z,normal.x)+
                std::uniform_real_distribution<float>(-1.15f,1.15f)(random);
            result.direction={std::cos(angle),std::sin(angle)};
            result.bounced=true;
        }
        return result;
    }
}
