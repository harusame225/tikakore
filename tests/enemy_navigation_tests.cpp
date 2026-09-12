#include "../system/EnemyNavigation.h"

#include <cstdlib>
#include <iostream>

using namespace EnemyNavigation;
#include "transport_map_fixture.h"

namespace
{
	void require(bool condition, const char* message)
	{
		if (!condition) { std::cerr << message << '\n'; std::exit(1); }
	}

	Point advance(ChaseRoute& route, Point start, Point target, float radius,
		float targetRadius, float speed, const std::vector<Wall>& walls)
	{
		const Point move = route.nextMove(start, target, radius, targetRadius, speed, walls);
		const Point next{ start.x + move.x, start.z + move.z };
		require(distance({}, move) <= speed + 0.0001f, "Enemy exceeded its speed limit");
		require(isClear(start, next, radius, walls), "Enemy crossed or entered a wall");
		return next;
	}

	void reaches(Point start, Point target, float radius, float targetRadius,
		const std::vector<Wall>& walls)
	{
		ChaseRoute route;
		for (int frame = 0; frame < 20000; ++frame)
		{
			// 30 / 60 / 120fps相当と大きいdtでも、1フレームの距離上限を守る。
			const float speed = (frame % 3 == 0) ? 0.6f : (frame % 3 == 1) ? 0.3f : 0.15f;
			start = advance(route, start, target, radius, targetRadius, speed, walls);
			if (distance(start, target) <= radius + targetRadius + 0.001f &&
				isClear(start, target, 0.0f, walls)) return;
		}
		std::cerr << "Stopped at " << start.x << ',' << start.z << " chasing "
			<< target.x << ',' << target.z << '\n';
		require(false, "Enemy did not reach its target");
	}

	void circularVision()
	{
		const Point center{ 20.0f, -30.0f };
		for (int degrees = 0; degrees < 360; ++degrees)
		{
			const float angle = degrees * 3.14159265359f / 180.0f;
			const auto targetAt = [&](float length)
			{
				return Point{ center.x + std::cos(angle) * length,
					center.z + std::sin(angle) * length };
			};
			require(touchesVision(center, 100.0f, targetAt(99.0f), 0.0f), "Blind spot in circular vision");
			require(touchesVision(center, 100.0f, targetAt(104.9f), 5.0f), "Boundary contact not detected");
			require(!touchesVision(center, 100.0f, targetAt(105.1f), 5.0f), "Target outside vision detected");
		}
		require(touchesVision({}, 100.0f, { 105.0f, 0.0f }, 5.0f), "Exact contact excluded");
		require(!touchesVision({}, 50.0f, { 70.0f, 0.0f }, 5.0f), "Range adjustment ignored");
		require(!touchesVision({}, 0.0f, {}, 5.0f), "Zero range should disable discovery");
		require(!touchesVision({}, -5.0f, {}, 5.0f), "Negative range should disable discovery");
	}

	void stableDetour()
	{
		const std::vector<Wall> walls{ { { 0.0f, 0.0f }, 0.0f, 60.0f, 10.0f } };
		ChaseRoute route;
		Point start{ 0.0f, -50.0f };
		const Point first = advance(route, start, { 0.2f, 50.0f }, 5.0f, 2.0f, 0.3f, walls);
		const float side = first.x > 0.0f ? 1.0f : -1.0f;
		start = first;
		int checked = 0;
		for (int frame = 0; frame < 1000 && start.z < -10.6f; ++frame)
		{
			const Point target{ frame % 2 == 0 ? -0.2f : 0.2f, 50.0f };
			const Point next = advance(route, start, target, 5.0f, 2.0f, 0.3f, walls);
			require((next.x - start.x) * side >= -0.00001f, "Detour flipped sides with a jittering target");
			start = next;
			++checked;
		}
		require(checked > 100 && start.z >= -10.6f, "Detour did not reach the committed corner");
		Point previousMove{};
		bool arrived = false;
		for (int frame = 0; frame < 1000; ++frame)
		{
			const Point target{ frame % 2 == 0 ? -0.2f : 0.2f, 50.0f };
			const Point next = advance(route, start, target, 5.0f, 2.0f, 0.3f, walls);
			const Point move{ next.x - start.x, next.z - start.z };
			if (distance(start, target) > 9.0f && distance({}, previousMove) > 0.001f)
				require(move.x * previousMove.x + move.z * previousMove.z >= -0.0001f,
					"Enemy reversed direction repeatedly while passing a corner");
			previousMove = move;
			start = next;
			if (distance(start, target) <= 7.001f) { arrived = true; break; }
		}
		require(arrived, "Did not complete the detour with a moving target");
		reaches({ 0.0f, -50.0f }, { 0.0f, 50.0f }, 5.0f, 2.0f, walls);
	}

	void movingTargetAndReset()
	{
		std::vector<Wall> walls{ { { 0.0f, 0.0f }, 0.0f, 60.0f, 10.0f } };
		ChaseRoute route;
		Point start{ 0.0f, -50.0f };
		for (int frame = 0; frame < 30; ++frame)
			start = advance(route, start, { 0.0f, 50.0f }, 5.0f, 2.0f, 0.3f, walls);
		// 標的がこちら側へ回り込めば、古い壁角へ向かい続けない。
		const Point nearbyTarget{ 0.0f, -80.0f };
		const Point next = advance(route, start, nearbyTarget, 5.0f, 2.0f, 0.3f, walls);
		require(next.z < start.z, "Did not resume direct chase when the target moved");
		// 壁が壊れたときは、保持していた回り込みを解除する。
		walls.clear();
		const Point direct = advance(route, next, { 0.0f, 50.0f }, 5.0f, 2.0f, 0.3f, walls);
		require(direct.z > next.z, "Removed wall left a stale detour");
		route.reset(); // 未発見・死亡・シーン再開始時と同じリセット。
		require(distance({}, route.nextMove({}, { 50.0f, 0.0f }, 5.0f, 2.0f, 0.0f, walls)) == 0.0f,
			"Paused enemy moved");
	}

	void wallEdgeTargetsAndOverlap()
	{
		const std::vector<Wall> walls{ { { 0.0f, 0.0f }, 0.0f, 100.0f, 10.0f } };
		// 標的の中心が大型敵の半径では入れない壁際でも、触れられる位置へ進む。
		reaches({ 0.0f, 50.0f }, { 0.0f, 7.0f }, 5.0f, 2.0f, walls);
		reaches({ 0.0f, -50.0f }, { 0.0f, 7.0f }, 5.0f, 2.0f, walls);
		reaches({ 0.0f, -50.0f }, { 0.0f, 5.5f }, 5.0f, 0.5f, walls);
		ChaseRoute route;
		Point start{ 0.0f, 8.0f };
		for (int frame = 0; frame < 30; ++frame)
		{
			const Point move = route.nextMove(start, { 0.0f, -50.0f }, 5.0f, 2.0f, 0.15f, walls);
			require(distance({}, move) <= 0.1501f, "Overlap recovery teleported");
			start = { start.x + move.x, start.z + move.z };
			require(start.z >= 8.0f, "Overlap recovery crossed to the other side");
			if (isClear(start, start, 5.0f, walls)) return;
		}
		require(false, "Overlap recovery remained stuck");
	}

	void actualMap()
	{
		// 実マップのU字壁・連結壁・通路を敵の実際の大きさ相当で確認。
		for (Point spawn : mapEnemies)
		{
			for (Point target : mapItems) reaches(spawn, target, 28.0f, 11.0f, mapFixedWalls);
			reaches(spawn, mapBase, 28.0f, 11.0f, mapFixedWalls);
		}
		auto closedWalls = mapFixedWalls;
		closedWalls.insert(closedWalls.end(), mapBreakableWalls.begin(), mapBreakableWalls.end());
		ChaseRoute route;
		// The enemy at (250, 200) is across the closed right-side gates.
		const Point spawn = mapEnemies[2];
		for (int frame = 0; frame < 30; ++frame)
			require(distance({}, route.nextMove(spawn, mapBase, 28.0f, 11.0f, 0.3f, closedWalls)) == 0.0f,
				"Enemy crossed a sealed gate");
		// Open only the horizontal right gate at X=250..350, Z=0..50.
		closedWalls.erase(closedWalls.begin() +
			static_cast<std::ptrdiff_t>(mapFixedWalls.size() + 7));
		const Point move = route.nextMove(spawn, mapBase, 28.0f, 11.0f, 0.3f, closedWalls);
		require(distance({}, move) > 0.0f, "Enemy did not resume after the gate opened");
		reaches(spawn, mapBase, 28.0f, 11.0f, closedWalls);
		reaches({ -40.0f, -40.0f }, { 40.0f, 40.0f }, 5.0f, 2.0f,
			{ { { 0.0f, 0.0f }, 0.6f, 70.0f, 5.0f } });
	}
}

int main()
{
	circularVision();
	stableDetour();
	movingTargetAndReset();
	wallEdgeTargetsAndOverlap();
	actualMap();
	std::cout << "Enemy navigation checks passed: 360-degree vision, stable detours, moving targets, "
		"wall-edge targets, speed limits, map routes, gate changes and reset\n";
}
