#pragma once

#include "TransportNavigation.h"

// 敵の視界・範囲攻撃と追跡。描画・DirectXには依存しない。
namespace EnemyNavigation
{
	using TransportNavigation::Point;
	using TransportNavigation::Wall;
	using TransportNavigation::distance;
	using TransportNavigation::isClear;

	inline constexpr float VISION_HALF_ANGLE = 1.0471975512f; // 左右60度。

	inline Point facingDirection(float yaw)
	{
		return { -std::sin(yaw), -std::cos(yaw) };
	}

	inline bool touchesRadius(Point center, float range, Point target, float targetRadius)
	{
		if (range <= 0.0f) return false;
		const Point delta = TransportNavigation::subtract(target, center);
		const float touchingRange = range + std::max(targetRadius, 0.0f);
		return delta.x * delta.x + delta.z * delta.z <= touchingRange * touchingRange;
	}

	inline bool touchesVision(Point center, float yaw, float range, Point target, float targetRadius)
	{
		const float radius = std::max(targetRadius, 0.0f);
		if (!touchesRadius(center, range, target, radius)) return false;
		const Point delta = TransportNavigation::subtract(target, center);
		const Point facing = facingDirection(yaw);
		const float forward = delta.x * facing.x + delta.z * facing.z;
		const float lateral = std::abs(delta.x * facing.z - delta.z * facing.x);
		const float edgeCos = std::cos(VISION_HALF_ANGLE);
		const float edgeSin = std::sin(VISION_HALF_ANGLE);
		if (forward >= std::hypot(forward, lateral) * edgeCos) return true;

		// 中心が扇形の外でも、対象の円が近い側の辺やその端に触れれば見える。
		const float projection = std::clamp(forward * edgeCos + lateral * edgeSin, 0.0f, range);
		const float dx = forward - projection * edgeCos;
		const float dz = lateral - projection * edgeSin;
		return dx * dx + dz * dz <= radius * radius;
	}

	class ChaseRoute
	{
	public:
		void reset()
		{
			m_hasCorner = false;
			m_hasFailedTarget = false;
			m_walls.clear();
			m_radius = -1.0f;
		}

		Point nextMove(Point start, Point target, float radius, float targetRadius,
			float maximumDistance, const std::vector<Wall>& walls, float arrivalDistance = -1.0f)
		{
			if (maximumDistance <= 0.0f) return {};
			radius = std::max(radius, 0.0f);
			targetRadius = std::max(targetRadius, 0.0f);
			if (walls != m_walls || radius != m_radius)
			{
				reset();
				m_walls = walls;
				m_radius = radius;
			}

			if (!isClear(start, start, radius, walls))
			{
				// 重なって開始した場合も押し出しで瞬間移動せず、通常速度で離れる。
				m_hasCorner = false;
				m_hasFailedTarget = false;
				TransportNavigation::Route recovery;
				return recovery.nextMove(start, target, radius, maximumDistance, walls);
			}

			// 敵は接触位置、フォロワーの隊列追従は指定位置で停止する。
			const float stopDistance = arrivalDistance < 0.0f ? radius + targetRadius : arrivalDistance;
			const float targetDistance = distance(start, target);
			const bool targetOnSameSide = isClear(start, target, 0.0f, walls);
			if (targetOnSameSide && targetDistance <= stopDistance + 0.0001f)
			{
				m_hasCorner = false;
				m_hasFailedTarget = false;
				return {};
			}
			const Point contact = stepToward(start, target,
				std::max(targetDistance - stopDistance, 0.0f));
			const Point contactPosition{ start.x + contact.x, start.z + contact.z };

			// 前方の短い区間ではなく、標的の手前まで安全に直進できたときだけ
			// 回り込みを解除する。角のすれすれでは小さな余白を残す。
			if (targetOnSameSide &&
				isClear(start, contactPosition, radius + DIRECT_PATH_MARGIN, walls))
			{
				m_hasCorner = false;
				m_hasFailedTarget = false;
				return stepToward(start, contactPosition, maximumDistance);
			}

			// 標的が少し動いても、選んだ壁角までは同じ経路を維持する。
			// 左右回避を毎フレーム選び直さないので、対称な壁の前でも振動しない。
			if (m_hasCorner && distance(start, m_corner) > 0.0001f &&
				isClear(start, m_corner, radius, walls))
			{
				return stepToward(start, m_corner, maximumDistance);
			}
			m_hasCorner = false;

			if (m_hasFailedTarget && start == m_failedStart && target == m_failedTarget &&
				targetRadius == m_failedTargetRadius) return {};
			const auto path = pathToTarget(start, target, contactPosition, radius, targetRadius, walls);
			if (path.empty())
			{
				m_hasFailedTarget = true;
				m_failedStart = start;
				m_failedTarget = target;
				m_failedTargetRadius = targetRadius;
				return {};
			}
			m_hasFailedTarget = false;
			m_corner = path.front();
			m_hasCorner = path.size() > 1;
			// 最後の直進でも対象の中心へ重ならず、境界球が触れる位置で止まる。
			if (!m_hasCorner && m_corner == target) m_corner = contactPosition;
			return stepToward(start, m_corner, maximumDistance);
		}

	private:
		static constexpr float DIRECT_PATH_MARGIN = 0.25f;
		static constexpr int CONTACT_SAMPLES = 16;
		bool m_hasCorner{ false }, m_hasFailedTarget{ false };
		Point m_corner{}, m_failedStart{}, m_failedTarget{};
		float m_radius{ -1.0f }, m_failedTargetRadius{};
		std::vector<Wall> m_walls;

		static Point stepToward(Point start, Point target, float maximumDistance)
		{
			const float length = distance(start, target);
			if (length <= 0.00001f) return {};
			const float rate = std::min(1.0f, maximumDistance / length);
			return { (target.x - start.x) * rate, (target.z - start.z) * rate };
		}

		static std::vector<Point> pathToTarget(Point start, Point target, Point contact,
			float radius, float targetRadius, const std::vector<Wall>& walls)
		{
			if (isClear(target, target, radius, walls))
				return TransportNavigation::Route::plan(start, target, radius, walls);

			// 小さいプレイヤーやフォロワーが壁際にいる場合、敵の中心は同じ位置へ
			// 入れない。標的に接触でき、壁の同じ側にある地点を目的地にする。
			std::vector<Point> candidates{ contact };
			for (int i = 0; i < CONTACT_SAMPLES; ++i)
			{
				const float angle = 6.28318530718f * static_cast<float>(i) / CONTACT_SAMPLES;
				candidates.push_back({ target.x + std::cos(angle) * (radius + targetRadius),
					target.z + std::sin(angle) * (radius + targetRadius) });
			}
			std::vector<Point> bestPath;
			float bestLength = std::numeric_limits<float>::max();
			for (const Point candidate : candidates)
			{
				if (!isClear(candidate, candidate, radius, walls) ||
					!isClear(candidate, target, 0.0f, walls)) continue;
				const auto path = TransportNavigation::Route::plan(start, candidate, radius, walls);
				if (path.empty()) continue;
				float length = 0.0f;
				Point previous = start;
				for (const Point point : path)
				{
					length += distance(previous, point);
					previous = point;
				}
				if (length < bestLength) { bestLength = length; bestPath = path; }
			}
			return bestPath;
		}
	};
}
