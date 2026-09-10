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
		// Use the actual scene settings, including the newly added cross-wall.
		assert(mapFixedWalls.size() == 11); // Four perimeter walls + seven internal walls.
		assert(mapBreakableWalls.size() == 3);
		assert(!isClear({ 94, -110 }, { 94, -30 }, 0, mapFixedWalls));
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
		std::vector<Wall> closed = mapFixedWalls;
		closed.insert(closed.end(), mapBreakableWalls.begin(), mapBreakableWalls.end());
		Route blockedRoute;
		for (int i = 0; i < 60; ++i)
			assert(distance({}, blockedRoute.nextMove(mapItems[1], mapBase, 25, 0.25f, closed)) == 0);
		// Destroy only the gate to home: resume the saved item automatically.
		closed.pop_back();
		walk(blockedRoute, mapItems[1], mapBase, 25, 0.25f, closed);
		// The top-left item is still sealed by its own destructible wall.
		Route pocket;
		assert(distance({}, pocket.nextMove(mapItems[0], mapBase, 25, 0.5f, closed)) == 0);
		closed.erase(closed.begin() + static_cast<std::ptrdiff_t>(mapFixedWalls.size()));
		walk(pocket, mapItems[0], mapBase, 25, 0.5f, closed);
	}
	std::cout << "Transport navigation checks passed: detours, corridors, wall changes, recall reset, speed bounds, overlap recovery, and actual map.\n";
}
