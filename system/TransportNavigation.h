#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

// 運搬専用のXZ平面経路。壁を運搬集団の半径だけ広げて、
// 通行可能な角同士を結ぶ。描画・DirectXに依存しない。
namespace TransportNavigation
{
	struct Point
	{
		float x{};
		float z{};
		bool operator==(const Point& other) const
		{
			return x == other.x && z == other.z;
		}
	};

	struct Wall
	{
		Point center;
		float rotationY{};
		float width{};
		float depth{};
		// XZ経路には影響せず、WanderEnemyのジャンプで使う。
		float height{};
		bool jumpable{false};
		bool operator==(const Wall& other) const
		{
			return center == other.center && rotationY == other.rotationY &&
				width == other.width && depth == other.depth;
		}
	};

	inline Point subtract(Point a, Point b) { return { a.x - b.x, a.z - b.z }; }
	inline float distance(Point a, Point b)
	{
		const Point delta = subtract(a, b);
		return std::sqrt(delta.x * delta.x + delta.z * delta.z);
	}
	inline Point toLocal(Point point, const Wall& wall)
	{
		const Point delta = subtract(point, wall.center);
		const float c = std::cos(wall.rotationY), s = std::sin(wall.rotationY);
		return { delta.x * c - delta.z * s, delta.x * s + delta.z * c };
	}
	inline Point toWorld(Point point, const Wall& wall)
	{
		const float c = std::cos(wall.rotationY), s = std::sin(wall.rotationY);
		return { wall.center.x + point.x * c + point.z * s,
			wall.center.z - point.x * s + point.z * c };
	}

	// 線分と膨張した壁矩形の連続判定。薄い壁もサンプル間を通り抜けない。
	inline bool intersectionInterval(Point from, Point to, const Wall& wall, float radius, float& first, float& last)
	{
		const Point start = toLocal(from, wall);
		const Point delta = subtract(toLocal(to, wall), start);
		first = 0.0f;
		last = 1.0f;
		auto clipAxis = [&](float position, float move, float extent)
		{
			if (std::abs(move) <= 0.000001f)
			{
				return std::abs(position) <= extent;
			}
			float enter = (-extent - position) / move;
			float leave = (extent - position) / move;
			if (enter > leave) std::swap(enter, leave);
			first = std::max(first, enter);
			last = std::min(last, leave);
			return first <= last;
		};
		return clipAxis(start.x, delta.x, std::abs(wall.width) * 0.5f + radius) &&
			clipAxis(start.z, delta.z, std::abs(wall.depth) * 0.5f + radius);
	}

	inline bool intersects(Point from, Point to, const Wall& wall, float radius)
	{
		float first, last;
		return intersectionInterval(from, to, wall, radius, first, last);
	}

	inline bool isClear(Point from, Point to, float radius,
		const std::vector<Wall>& walls)
	{
		for (const auto& wall : walls)
		{
			if (intersects(from, to, wall, radius)) return false;
		}
		return true;
	}

	class Route
	{
	public:
		// 敵の追跡でも同じ壁形状を使う。運搬ルートの状態は変更しない。
		static std::vector<Point> plan(Point start, Point goal, float radius,
			const std::vector<Wall>& walls)
		{
			Route planner;
			planner.m_radius = std::max(radius, 0.0f);
			planner.m_walls = walls;
			return planner.findPath(start, goal);
		}

		// 同じ出発点から複数の地点を比べるときは、壁角までの経路を一度だけ調べる。
		static std::vector<float> distancesFrom(Point start, const std::vector<Point>& goals,
			float radius, const std::vector<Wall>& walls)
		{
			const float unreachable = std::numeric_limits<float>::max();
			std::vector<float> distances(goals.size(), unreachable);
			radius = std::max(radius, 0.0f);
			if (!isClear(start, start, radius, walls)) return distances;

			std::vector<std::size_t> detours;
			for (std::size_t i = 0; i < goals.size(); ++i)
			{
				if (isClear(start, goals[i], radius, walls))
					distances[i] = distance(start, goals[i]);
				else if (isClear(goals[i], goals[i], radius, walls))
					detours.push_back(i);
			}
			if (detours.empty()) return distances;

			Route planner;
			planner.m_radius = radius;
			planner.m_walls = walls;
			auto points = planner.cornerPoints();
			points.insert(points.begin(), start);
			const auto search = planner.searchPaths(points, points.size());
			for (const std::size_t goal : detours)
			{
				for (std::size_t i = 1; i < points.size(); ++i)
				{
					const float length = search.costs[i] + distance(points[i], goals[goal]);
					if (length < distances[goal] && isClear(points[i], goals[goal], radius, walls))
						distances[goal] = length;
				}
			}
			return distances;
		}

		void reset()
		{
			m_initialized = false;
			m_waypoints.clear();
			m_next = 0;
		}

		Point nextMove(Point start, Point goal, float radius, float maximumDistance,
			const std::vector<Wall>& walls)
		{
			if (maximumDistance <= 0.0f) return {};
			radius = std::max(radius, 0.0f);
			if (!m_initialized || radius != m_radius || !(goal == m_goal) ||
				walls != m_walls || distance(start, m_expectedPosition) > 0.01f)
			{
				m_walls = walls;
				m_radius = radius;
				m_goal = goal;
				m_waypoints = findPath(start, goal);
				m_next = 0;
				m_initialized = true;
			}
			m_expectedPosition = start;

			// 接続開始時だけ集団が壁へ重なる場合も、通常速度以内で同じ側へ離す。
			if (!isClear(start, start, radius, walls))
			{
				reset();
				return escapeMove(start, maximumDistance);
			}
			if (m_next >= m_waypoints.size()) return {};

			// 次の角を安全に省略できる場合だけ経路を短縮する。
			while (m_next + 1 < m_waypoints.size() &&
				isClear(start, m_waypoints[m_next + 1], radius, walls))
			{
				++m_next;
			}
			const Point target = m_waypoints[m_next];
			const float remaining = distance(start, target);
			const Point move = stepToward(start, target, maximumDistance);
			m_expectedPosition = { start.x + move.x, start.z + move.z };
			if (remaining <= maximumDistance) ++m_next;
			// 1フレームで曲がり角を飛び越さず、速度の上限も守る。
			return move;
		}

	private:
		// 壁の角から離す余白。運搬速度はCollectibleItem.cppで調整する。
		static constexpr float CORNER_MARGIN = 0.5f;
		bool m_initialized{ false };
		float m_radius{};
		Point m_goal{}, m_expectedPosition{};
		std::vector<Wall> m_walls;
		std::vector<Point> m_waypoints;
		std::size_t m_next{};

		static Point stepToward(Point start, Point target, float maximumDistance)
		{
			const float length = distance(start, target);
			if (length <= 0.00001f) return {};
			const float rate = std::min(1.0f, maximumDistance / length);
			return { (target.x - start.x) * rate, (target.z - start.z) * rate };
		}

		std::vector<Point> cornerPoints() const
		{
			std::vector<Point> points;
			points.reserve(m_walls.size() * 4);
			for (const auto& wall : m_walls)
			{
				const float halfWidth = std::abs(wall.width) * 0.5f + m_radius + CORNER_MARGIN;
				const float halfDepth = std::abs(wall.depth) * 0.5f + m_radius + CORNER_MARGIN;
				for (float x : { -halfWidth, halfWidth })
				{
					for (float z : { -halfDepth, halfDepth })
					{
						const Point candidate = toWorld({ x, z }, wall);
						if (isClear(candidate, candidate, m_radius, m_walls))
							points.push_back(candidate);
					}
				}
			}
			return points;
		}

		struct PathSearch
		{
			std::vector<float> costs;
			std::vector<std::size_t> parents;
		};

		PathSearch searchPaths(const std::vector<Point>& points, std::size_t goal) const
		{
			const std::size_t count = points.size();
			PathSearch search{ std::vector<float>(count, std::numeric_limits<float>::max()),
				std::vector<std::size_t>(count, count) };
			std::vector<bool> visited(count, false);
			search.costs[0] = 0.0f;

			// 少数の壁角から、自陣までつながる最短経路をDijkstra法で選ぶ。
			for (std::size_t iteration = 0; iteration < count; ++iteration)
			{
				std::size_t current = count;
				float bestCost = std::numeric_limits<float>::max();
				for (std::size_t i = 0; i < count; ++i)
				{
					if (!visited[i] && search.costs[i] < bestCost)
					{
						current = i;
						bestCost = search.costs[i];
					}
				}
				if (current == count || current == goal) break;
				visited[current] = true;
				for (std::size_t next = 0; next < count; ++next)
				{
					if (visited[next]) continue;
					const float candidateCost = bestCost + distance(points[current], points[next]);
					if (candidateCost < search.costs[next] &&
						isClear(points[current], points[next], m_radius, m_walls))
					{
						search.costs[next] = candidateCost;
						search.parents[next] = current;
					}
				}
			}
			return search;
		}

		std::vector<Point> findPath(Point start, Point goal) const
		{
			if (isClear(start, goal, m_radius, m_walls)) return { goal };
			if (!isClear(start, start, m_radius, m_walls) ||
				!isClear(goal, goal, m_radius, m_walls)) return {};

			std::vector<Point> points{ start, goal };
			const auto corners = cornerPoints();
			points.insert(points.end(), corners.begin(), corners.end());
			const auto search = searchPaths(points, 1);

			std::vector<Point> result;
			for (std::size_t index = 1; index != 0; index = search.parents[index])
			{
				if (index >= points.size()) return {};
				result.push_back(points[index]);
			}
			std::reverse(result.begin(), result.end());
			return result;
		}

		Point escapeMove(Point start, float maximumDistance) const
		{
			// 現在重なっている壁から離れる候補を作る。他の壁の向こうへは移さない。
			std::vector<Point> candidates = cornerPoints();
			for (const auto& wall : m_walls)
			{
				if (!intersects(start, start, wall, m_radius)) continue;
				const Point local = toLocal(start, wall);
				const float x = std::abs(wall.width) * 0.5f + m_radius + CORNER_MARGIN;
				const float z = std::abs(wall.depth) * 0.5f + m_radius + CORNER_MARGIN;
				candidates.push_back(toWorld({ std::copysign(x, local.x), local.z }, wall));
				candidates.push_back(toWorld({ local.x, std::copysign(z, local.z) }, wall));
			}
			Point best = start;
			float bestDistance = std::numeric_limits<float>::max();
			for (Point candidate : candidates)
			{
				const float length = distance(start, candidate);
				if (length >= bestDistance || !isClear(candidate, candidate, m_radius, m_walls)) continue;
				bool safe = true;
				for (const auto& wall : m_walls)
				{
					if (!intersects(start, start, wall, m_radius))
					{
						if (intersects(start, candidate, wall, m_radius)) safe = false;
						continue;
					}
					const Point local = toLocal(start, wall);
					const Point delta = subtract(toLocal(candidate, wall), local);
					const Point outward{
						local.x - std::clamp(local.x, -std::abs(wall.width) * 0.5f, std::abs(wall.width) * 0.5f),
						local.z - std::clamp(local.z, -std::abs(wall.depth) * 0.5f, std::abs(wall.depth) * 0.5f) };
					// 凸な壁への距離が増える方向だけ許可し、逆側への押し出しを防ぐ。
					if (outward.x * delta.x + outward.z * delta.z <= 0.00001f) safe = false;
				}
				if (safe) { best = candidate; bestDistance = length; }
			}
			return stepToward(start, best, maximumDistance);
		}
	};
}
