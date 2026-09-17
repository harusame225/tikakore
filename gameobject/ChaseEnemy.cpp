#include "ChaseEnemy.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace
{
	// 分岐でプレイヤーと別の道を選ぶ確率と、道を調べる距離。
	constexpr float WRONG_BRANCH_CHANCE = 0.5f;
	constexpr float BRANCH_PROBE_DISTANCE = 75.0f;
	constexpr float WRONG_BRANCH_TRAVEL_DISTANCE = 100.0f;
	constexpr float BRANCH_DECISION_UNLOCK_DISTANCE = 125.0f;
	constexpr float BRANCH_WALL_MARGIN = 0.5f;
	float branchRandom()
	{
		static std::mt19937 generator(std::random_device{}());
		return std::generate_canonical<float, 24>(generator);
	}

	// 通常敵に対する大きさ。ここを変えると見た目・当たり判定・経路幅に反映する。
	constexpr float CHASE_ENEMY_SIZE_MULTIPLIER = 1.7f;

	// 初期位置（X, Y, Z）。行を増減すると出現数も変わる。Yは地面に合わせる。
	const std::vector<Vector3> CHASE_ENEMY_START_POSITIONS
	{
		Vector3(0.0f, 0.0f, 400.0f)
	};
}

float ChaseEnemy::getSizeMultiplier()
{
	return CHASE_ENEMY_SIZE_MULTIPLIER;
}

const std::vector<Vector3>& ChaseEnemy::getSpawnPositions()
{
	return CHASE_ENEMY_START_POSITIONS;
}

void ChaseEnemy::init()
{
	enemy::init();
	const float scale = enemy::getSettings().scale * getSizeMultiplier();
	m_srt.scale = Vector3(scale, scale, scale);
	m_chaseRoute.reset();
	m_branchDetour.reset();
	stopMove();
	setWallHit(false);
	setWallAvoidSide(0);
	setJumpAvoidEnemy(false);
}

void ChaseEnemy::update(uint64_t delta)
{
	// 壁と境界球が必要なので、WallSceneからchasePlayerを呼んで更新する。
	// 基底の旧移動処理を呼ばず、二重移動と壁のすり抜けを防ぐ。
	(void)delta;
}

void ChaseEnemy::chasePlayer(uint64_t delta,
	const GM31::GE::Collision::BoundingSphere& ownSphere,
	const GM31::GE::Collision::BoundingSphere& playerSphere,
	const std::vector<TransportNavigation::Wall>& walls)
{
	// 分岐ごとに一度だけ抽選し、寄り道の間は選んだ道を維持する。
	const TransportNavigation::Point start{ownSphere.center.x, ownSphere.center.z};
	const TransportNavigation::Point playerTarget{playerSphere.center.x, playerSphere.center.z};
	const auto target = m_branchDetour.target(start, playerTarget, ownSphere.radius + BRANCH_WALL_MARGIN,
		BRANCH_PROBE_DISTANCE, WRONG_BRANCH_CHANCE, walls, branchRandom,
		WRONG_BRANCH_TRAVEL_DISTANCE, BRANCH_DECISION_UNLOCK_DISTANCE);
	const bool detouring = !(target == playerTarget);
	const auto move = detouring
		? TransportNavigation::Route{}.nextMove(start, target, ownSphere.radius, enemy::getChaseMoveDistance(delta), walls)
		: m_chaseRoute.nextMove(
		{ ownSphere.center.x, ownSphere.center.z },
		target,
		ownSphere.radius, detouring ? 0.0f : playerSphere.radius,
		enemy::getChaseMoveDistance(delta), walls);
	m_branchDetour.moved(move);
	setMove(Vector3(move.x, 0.0f, move.z));
	m_srt.pos.x += move.x;
	m_srt.pos.z += move.z;
	if (move.x * move.x + move.z * move.z > 0.00000001f)
	{
		const float frameScale = std::clamp(
			static_cast<float>(delta) / (1000.0f / 60.0f), 0.0f, 4.0f);
		const float turnRate = 1.0f - std::pow(
			1.0f - std::clamp(enemy::getSettings().turnRate, 0.0f, 1.0f), frameScale);
		const float difference = std::remainder(
			std::atan2(-move.x, -move.z) - m_srt.rot.y, PI * 2.0f);
		m_srt.rot.y = std::remainder(m_srt.rot.y + difference * turnRate, PI * 2.0f);
	}
}

bool ChaseEnemy::touchesFollower(
	const GM31::GE::Collision::BoundingSphere& movingBefore,
	const GM31::GE::Collision::BoundingSphere& movingAfter,
	const GM31::GE::Collision::BoundingSphere& stationary,
	const std::vector<TransportNavigation::Wall>& walls)
{
	const Vector3 move = movingAfter.center - movingBefore.center;
	const Vector3 toTarget = stationary.center - movingBefore.center;
	const float lengthSquared = move.x * move.x + move.y * move.y + move.z * move.z;
	const float rate = lengthSquared > 0.00000001f
		? std::clamp((toTarget.x * move.x + toTarget.y * move.y + toTarget.z * move.z) /
			lengthSquared, 0.0f, 1.0f) : 0.0f;
	const Vector3 nearest = movingBefore.center + move * rate;
	const Vector3 difference = stationary.center - nearest;
	const float radius = std::max(movingBefore.radius, movingAfter.radius) + stationary.radius;
	return difference.x * difference.x + difference.y * difference.y +
		difference.z * difference.z <= radius * radius &&
		TransportNavigation::isClear({ nearest.x, nearest.z },
			{ stationary.center.x, stationary.center.z }, 0.0f, walls);
}
