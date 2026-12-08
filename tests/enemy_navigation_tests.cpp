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

	void circularAttack()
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
			require(touchesRadius(center, 100.0f, targetAt(99.0f), 0.0f), "Blind spot in circular attack");
			require(touchesRadius(center, 100.0f, targetAt(104.9f), 5.0f), "Boundary contact not detected");
			require(!touchesRadius(center, 100.0f, targetAt(105.1f), 5.0f), "Target outside vision detected");
		}
		require(touchesRadius({}, 100.0f, { 105.0f, 0.0f }, 5.0f), "Exact contact excluded");
		require(!touchesRadius({}, 50.0f, { 70.0f, 0.0f }, 5.0f), "Range adjustment ignored");
		require(!touchesRadius({}, 0.0f, {}, 5.0f), "Zero range should disable discovery");
		require(!touchesRadius({}, -5.0f, {}, 5.0f), "Negative range should disable discovery");
	}

	void directionalVision()
	{
		const Point center{ 20.0f, -30.0f };
		for (const float yaw : { -3.12f, -1.57f, 0.0f, 1.57f, 3.12f })
		{
			const auto forward = facingDirection(yaw);
			const auto point = [&](float depth, float side)
			{
				return Point{ center.x + depth * forward.x - side * forward.z,
					center.z + depth * forward.z + side * forward.x };
			};
			require(touchesVision(center, yaw, 100.0f, point(102, 0), 3), "Arc contact missed");
			require(!touchesVision(center, yaw, 100.0f, point(104, 0), 3), "Target beyond arc detected");
			require(!touchesVision(center, yaw, 100.0f, point(-30, 0), 2), "Behind target detected");
			require(!touchesVision(center, yaw, 100.0f, point(0, 30), 2), "Target beside enemy detected");
			for (const float side : { -1.0f, 1.0f })
			{
				require(!touchesVision(center, yaw, 100.0f, point(30, side * 54), 0), "Sight edge too wide");
				require(touchesVision(center, yaw, 100.0f, point(30, side * 54), 2), "Sight edge contact missed");
				require(!touchesVision(center, yaw, 100.0f, point(48, side * 90), 3), "Beyond corner detected");
				require(touchesVision(center, yaw, 100.0f, point(48, side * 90), 5), "Sight corner contact missed");
			}
		}
		require(!touchesVision({}, 0.0f, 0.0f, {}, 5), "Disabled sight detected a target");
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
		// 修正した右側の通路では、ゲートがすべて残っていても敵が拠点へ到達できる。
		// 両端の壁を回り込む経路を確認する。
		const Point spawn{250.0f, 200.0f}; // 同じ右側通路の経路検証。
		reaches(spawn, mapBase, 28.0f, 11.0f, closedWalls);
		reaches({ -40.0f, -40.0f }, { 40.0f, 40.0f }, 5.0f, 2.0f,
			{ { { 0.0f, 0.0f }, 0.6f, 70.0f, 5.0f } });
	}

	void sharedTargetSearch()
	{
		// 別々に探索した最短経路と比較し、壁際の複数候補をまとめても結果を保つ。
		const std::vector<Wall> walls{
			{{0, 0}, 0, 60, 10}, {{65, 25}, 0.4f, 35, 8}
		};
		const Point start{0, -50};
		const std::vector<Point> goals{{0, 50}, {45, 30}, {-45, 25}, {0, 0}};
		const auto pathLength = [&](const std::vector<Point>& path)
		{
			float length = 0;
			Point previous = start;
			for (Point point : path) { length += distance(previous, point); previous = point; }
			return length;
		};
		float best = std::numeric_limits<float>::max();
		for (Point goal : goals)
		{
			const auto path = TransportNavigation::Route::plan(start, goal, 5, walls);
			if (!path.empty()) best = std::min(best, pathLength(path));
		}
		const auto combined = TransportNavigation::Route::planToAny(start, goals, 5, walls);
		require(!combined.empty(), "Shared target search lost reachable goals");
		require(std::abs(pathLength(combined) - best) < 0.001f, "Shared search did not select the shortest goal");
		Point previous = start;
		for (Point point : combined)
		{
			require(isClear(previous, point, 5, walls), "Shared search cut through a wall");
			previous = point;
		}
		require(TransportNavigation::Route::planToAny(start, {}, 5, walls).empty(), "Empty goals produced a path");
		require(TransportNavigation::Route::planToAny(start, {{0, 0}}, 5, walls).empty(), "Blocked goal produced a path");
		const std::vector<Wall> barrier{{{0, 0}, 0, 200, 10},
			{{-100, 0}, 0, 10, 200}, {{100, 0}, 0, 10, 200}, {{0, 100}, 0, 200, 10}};
		require(TransportNavigation::Route::planToAny(start, {{0, 30}, {20, 50}}, 5, barrier).empty(),
			"Closed enclosure produced a path");
	}
}

int main()
{
	circularAttack(); directionalVision();
	stableDetour();
	movingTargetAndReset();
	wallEdgeTargetsAndOverlap();
	actualMap();
	sharedTargetSearch();
	std::cout << "Enemy navigation checks passed: directional vision, circular attacks, stable detours, moving targets, "
		"wall-edge targets, speed limits, map routes, gate changes and reset\n";
}
