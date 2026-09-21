#include "../system/TransportNavigation.h"

#include <cassert>
#include <iostream>

using namespace TransportNavigation;
#include "transport_map_fixture.h"

namespace
{
	constexpr float PI = 3.14159265358979323846f;

	// Validate the actual circular footprint independently of the planner's
	// expanded-rectangle segment test, including every part of a long step.
	bool footprintClear(Point point, float radius, const std::vector<Wall>& walls)
	{
		for (const auto& wall : walls)
		{
			const double dx = point.x - wall.center.x, dz = point.z - wall.center.z;
			const double c = std::cos(wall.rotationY), s = std::sin(wall.rotationY);
			const double x = std::max(0.0, std::abs(dx * c - dz * s) - std::abs(wall.width) * 0.5);
			const double z = std::max(0.0, std::abs(dx * s + dz * c) - std::abs(wall.depth) * 0.5);
			if (std::hypot(x, z) < radius - 0.0001) return false;
		}
		return true;
	}

	struct WalkResult { Point end; float smallestZ; int frames; };
	WalkResult walk(Route& route, Point start, Point goal, float radius,
		float speed, const std::vector<Wall>& walls)
	{
		Point position = start;
		float smallestZ = start.z;
		int stoppedFrames = 0;
		assert(footprintClear(position, radius, walls));
		for (int frame = 0; frame < 24000; ++frame)
		{
			if (distance(position, goal) < 0.001f) return { position, smallestZ, frame };
			const Point move = route.nextMove(position, goal, radius, speed, walls);
			assert(std::isfinite(move.x) && std::isfinite(move.z));
			const float step = distance({}, move);
			assert(step <= speed + 0.0001f);
			stoppedFrames = step < 0.00001f ? stoppedFrames + 1 : 0;
			if (stoppedFrames > 2)
			{
				std::cerr << "Stopped at " << position.x << "," << position.z
					<< " radius=" << radius << " goal=" << goal.x << "," << goal.z << '\n';
				assert(false);
			}
			const int samples = std::max(1, static_cast<int>(std::ceil(step / 0.25f)));
			for (int i = 1; i <= samples; ++i)
			{
				const float ratio = static_cast<float>(i) / samples;
				assert(footprintClear({ position.x + move.x * ratio,
					position.z + move.z * ratio }, radius, walls));
			}
			position = { position.x + move.x, position.z + move.z };
			smallestZ = std::min(smallestZ, position.z);
		}
		std::cerr << "Failed to arrive from " << start.x << "," << start.z << '\n';
		assert(false);
		return {};
	}
}

int main()
{
    {
        assert(stage2FixedWalls.size()==28 && stage2BreakableWalls.size()==9 && stage2Items.size()==4);
        auto closed=stage2FixedWalls;
        closed.insert(closed.end(),stage2BreakableWalls.begin(),stage2BreakableWalls.end());
        for(float radius:{25.0f,40.0f}) for(auto item:stage2Items) {
            Route route;walk(route,item,stage2Base,radius,.5f,closed);
        }
        Route goal;
        assert(distance({},goal.nextMove(stage2Base,stage2Exit,12,.5f,closed))==0);
        walk(goal,stage2Base,stage2Exit,12,.5f,stage2FixedWalls);
        // Only the central gate needs to be opened to reach the exit.
        closed.erase(closed.begin()+stage2FixedWalls.size()+2);
        Route opened;walk(opened,stage2Base,stage2Exit,12,.5f,closed);
    }

    {
        assert(stage3FixedWalls.size()==28 && stage3BreakableWalls.size()==8);
        assert(stage3Items.size()==6 && stage3Enemies.size()==6);
        for (const auto& wall:stage3BreakableWalls) assert(wall.depth==25);
        for (float radius:{25.0f,40.0f}) {
            for (auto point:stage3Items) { Route r; walk(r,point,stage3Base,radius,0.5f,stage3FixedWalls); }
            for (auto point:stage3Enemies) { Route r; walk(r,point,stage3Base,radius,0.5f,stage3FixedWalls); }
        }
        auto closed=stage3FixedWalls;
        closed.insert(closed.end(),stage3BreakableWalls.begin(),stage3BreakableWalls.end());
        Route goal;
        for(int frame=0;frame<60;++frame)
            assert(distance({},goal.nextMove(stage3Base,stage3Exit,12,0.5f,closed))==0);
        walk(goal,stage3Base,stage3Exit,12,0.5f,stage3FixedWalls);
    }
    {
        assert(stage1FixedWalls.size() == 16 && stage1BreakableWalls.size() == 1);
        assert(stage1Items.size() == 1 && stage1Enemies.size() == 1);
        assert(stage1BreakableWalls[0].depth == 25);
        auto closed = stage1FixedWalls;
        closed.insert(closed.end(), stage1BreakableWalls.begin(), stage1BreakableWalls.end());
        for (float radius : {25.0f, 40.0f}) {
            Route star, defeated;
            walk(star, stage1Items[0], stage1Base, radius, 0.5f, closed);
            walk(defeated, stage1Enemies[0], stage1Base, radius, 0.5f, closed);
        }
        Route exit;
        for (int frame = 0; frame < 60; ++frame)
            assert(distance({}, exit.nextMove(stage1Base, stage1Exit, 12, 0.5f, closed)) == 0);
        // Destroying the single gate invalidates the blocked route and opens the goal.
        walk(exit, stage1Base, stage1Exit, 12, 0.5f, stage1FixedWalls);
    }
	{
		Route route;
		walk(route, { 0, 0 }, { 120, 80 }, 25, 0.25f, {});
		// The U opens away from home. Reaching home requires first moving back.
		const std::vector<Wall> walls{
			{ { -60, 15 }, PI * 0.5f, 130, 10 },
			{ { 60, 15 }, PI * 0.5f, 130, 10 },
			{ { 0, 80 }, 0, 120, 10 } };
		const auto result = walk(route, { 0, 0 }, { 0, 200 }, 20, 0.5f, walls);
		assert(result.smallestZ < -70);
		// Even a large frame step cannot cut diagonally across a wall corner.
		route.reset();
		walk(route, { 0, 0 }, { 0, 200 }, 20, 70.0f, walls);
	}
	{
		// A 70-unit opening must pass the 50-unit-wide transport group.
		const std::vector<Wall> walls{
			{ { -117.5f, 0 }, 0, 165, 20 }, { { 117.5f, 0 }, 0, 165, 20 } };
		Route route;
		walk(route, { -60, -150 }, { 60, 150 }, 25, 0.5f, walls);
	}
	{
		// A changed wall layout and a larger carried object both invalidate a route.
		Route route;
		Point current{};
		for (int i = 0; i < 30; ++i)
		{
			const Point move = route.nextMove(current, { 200, 0 }, 10, 1, {});
			current = { current.x + move.x, current.z + move.z };
		}
		const std::vector<Wall> walls{ { { 110, 0 }, PI * 0.3f, 100, 2 } };
		walk(route, current, { 200, 0 }, 20, 1, walls);
		route.reset(); // Recall/drop and reconnect at another location.
		walk(route, { 180, -100 }, { -100, -80 }, 12, 0.5f, walls);
	}
	{
		// Initial carrier overlap is corrected gradually, without crossing a wall.
		Route route;
		const std::vector<Wall> walls{ { { 0, 0 }, 0, 400, 20 } };
		Point current{ 0, 30 };
		for (int i = 0; i < 30; ++i)
		{
			const Point move = route.nextMove(current, { 0, 150 }, 25, 0.25f, walls);
			assert(distance({}, move) <= 0.2501f && move.z >= 0);
			current = { current.x + move.x, current.z + move.z };
		}
		assert(footprintClear(current, 25, walls));
		walk(route, current, { 0, 150 }, 25, 0.25f, walls);
	}
	{
		// The 20x20 reference map: 31 solid blocks and twelve two-cell gates.
		assert(mapFixedWalls.size() == 35); // Four perimeter walls + 31 blocks.
		assert(mapBreakableWalls.size() == 12);
		assert(mapItems.size() == 7 && mapEnemies.size() == 5);
		// Round up the current normal (24.59) and defeated-enemy (37.99)
		// carrier radii, retaining clearance for the complete attached group.
		for (float radius : { 25.0f, 40.0f })
		{
			for (Point start : mapItems)
			{
				Route route;
				walk(route, start, mapBase, radius, 0.5f, mapFixedWalls);
			}
			for (Point start : mapEnemies)
			{
				Route route;
				walk(route, start, mapBase, radius, 0.5f, mapFixedWalls);
			}
		}
		// After opening the walls, the player can reach the stage-3 exit from home.
		Route exitRoute;
		walk(exitRoute, mapBase, mapExit, 12.0f, 0.5f, mapFixedWalls);
		std::vector<Wall> closed = mapFixedWalls;
		closed.insert(closed.end(), mapBreakableWalls.begin(), mapBreakableWalls.end());
		for (float radius : { 25.0f, 40.0f })
		{
			// Upper pockets and the right middle area must wait for a gate.
			const std::size_t gateForItem[]{ 0, 3, 2, 9 };
			for (std::size_t item = 0; item < 4; ++item)
			{
				Route blockedRoute;
				for (int frame = 0; frame < 60; ++frame)
					assert(distance({}, blockedRoute.nextMove(
						mapItems[item], mapBase, radius, 0.5f, closed)) == 0);
				// Open just the relevant gate; the saved route resumes and all
				// other gates remain collidable throughout the full journey.
				auto opened = closed;
				opened.erase(opened.begin() + static_cast<std::ptrdiff_t>(
					mapFixedWalls.size() + gateForItem[item]));
				walk(blockedRoute, mapItems[item], mapBase, radius, 0.5f, opened);
			}
			// The three lower items have a longer route even with all gates intact.
			for (std::size_t item = 4; item < mapItems.size(); ++item)
			{
				Route route;
				walk(route, mapItems[item], mapBase, radius, 0.5f, closed);
			}
			// Each two-cell gate blocks its opening until destroyed, then the
			// full carrier footprint passes without entering adjacent blocks.
			for (std::size_t gate = 0; gate < mapBreakableWalls.size(); ++gate)
			{
				const auto& wall = mapBreakableWalls[gate];
				const float offset = wall.depth * 0.5f + radius + 5.0f;
				const Point from = toWorld({ 0.0f, -offset }, wall);
				const Point to = toWorld({ 0.0f, offset }, wall);
				assert(!isClear(from, to, radius, closed));
				auto opened = closed;
				opened.erase(opened.begin() + static_cast<std::ptrdiff_t>(
					mapFixedWalls.size() + gate));
				assert(isClear(from, to, radius, opened));
				Route route;
				walk(route, from, to, radius, 0.5f, opened);
			}
		}
	}
	std::cout << "Transport navigation checks passed: detours, corridors, wall changes, recall reset, speed bounds, overlap recovery, and actual map.\n";
}
