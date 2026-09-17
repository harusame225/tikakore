#include "ChaseEnemy.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace
{
	// 通常敵に対する大きさ。ここを変えると見た目・当たり判定・経路幅に反映する。
	constexpr float CHASE_ENEMY_SIZE_MULTIPLIER = 1.7f;

	// 分岐でプレイヤーと違う道を選ぶ確率。
	constexpr float WRONG_BRANCH_CHANCE = 0.5f;
	// 分岐があるか調べる距離。
	constexpr float BRANCH_PROBE_DISTANCE = 75.0f;
	// 間違った道を選んだあと、プレイヤーを無視して進む距離。
	constexpr float WRONG_BRANCH_TRAVEL_DISTANCE = 100.0f;
	// 同じ分岐で何度も抽選しないため、判断地点からこの距離以上離れたら再抽選を許可する。
	constexpr float BRANCH_DECISION_UNLOCK_DISTANCE = 125.0f;
	// 壁ぎりぎりを分岐として扱わないための余白。
	constexpr float BRANCH_WALL_MARGIN = 0.5f;

	// 初期位置（X, Y, Z）。行を増減すると出現数も変わる。Yは地面に合わせる。
	const std::vector<Vector3> CHASE_ENEMY_START_POSITIONS
	{
		Vector3(0.0f, 0.0f, 400.0f)
	};

	float lengthXZ(float x, float z)
	{
		return std::sqrt(x * x + z * z);
	}

	bool canMoveDirection(
		const TransportNavigation::Point& start,
		float dirX, float dirZ,
		float distance,
		float radius,
		const std::vector<TransportNavigation::Wall>& walls)
	{
		return TransportNavigation::isClear(
			start,
			{ start.x + dirX * distance, start.z + dirZ * distance },
			radius + BRANCH_WALL_MARGIN,
			walls);
	}

	bool fiftyPercentChance()
	{
		static std::mt19937 randomEngine(std::random_device{}());
		static std::bernoulli_distribution distribution(WRONG_BRANCH_CHANCE);
		return distribution(randomEngine);
	}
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
	m_isWrongTurnActive = false;
	m_wrongTurnDirection = Vector3(0.0f, 0.0f, 0.0f);
	m_wrongTurnRemainingDistance = 0.0f;
	m_branchDecisionLocked = false;
	m_lastBranchDecisionPosition = Vector3(0.0f, 0.0f, 0.0f);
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
	const TransportNavigation::Point start{ ownSphere.center.x, ownSphere.center.z };
	const float maximumMoveDistance = enemy::getChaseMoveDistance(delta);

	// 分岐判断地点から十分離れたら、次の分岐で再び50%抽選できるようにする。
	if (m_branchDecisionLocked)
	{
		const float dx = ownSphere.center.x - m_lastBranchDecisionPosition.x;
		const float dz = ownSphere.center.z - m_lastBranchDecisionPosition.z;
		if (lengthXZ(dx, dz) >= BRANCH_DECISION_UNLOCK_DISTANCE)
		{
			m_branchDecisionLocked = false;
		}
	}

	Vector3 finalMove(0.0f, 0.0f, 0.0f);

	// 間違った道を選択中はプレイヤー位置を無視し、その方向へ一定距離進む。
	if (m_isWrongTurnActive && maximumMoveDistance > 0.0f)
	{
		const float requestedDistance =
			std::min(maximumMoveDistance, m_wrongTurnRemainingDistance);

		if (requestedDistance > 0.0f &&
			canMoveDirection(start,
				m_wrongTurnDirection.x, m_wrongTurnDirection.z,
				requestedDistance, ownSphere.radius, walls))
		{
			finalMove = Vector3(
				m_wrongTurnDirection.x * requestedDistance,
				0.0f,
				m_wrongTurnDirection.z * requestedDistance);
			m_wrongTurnRemainingDistance -= requestedDistance;
		}
		else
		{
			// 行き止まりや壁まで来たら、そこで誤進行を終了して再追跡する。
			m_wrongTurnRemainingDistance = 0.0f;
		}

		if (m_wrongTurnRemainingDistance <= 0.0001f)
		{
			m_isWrongTurnActive = false;
			m_wrongTurnDirection = Vector3(0.0f, 0.0f, 0.0f);
			m_chaseRoute.reset();
		}
	}

	if (!m_isWrongTurnActive &&
		finalMove.x * finalMove.x + finalMove.z * finalMove.z <= 0.00000001f)
	{
		// まず通常どおり、プレイヤーへ向かう追跡方向を求める。
		const auto normalMove = m_chaseRoute.nextMove(
			start,
			{ playerSphere.center.x, playerSphere.center.z },
			ownSphere.radius, playerSphere.radius,
			maximumMoveDistance, walls);

		finalMove = Vector3(normalMove.x, 0.0f, normalMove.z);

		const float normalLength = lengthXZ(normalMove.x, normalMove.z);
		if (!m_branchDecisionLocked && normalLength > 0.00001f)
		{
			// 通常追跡方向に対して左右90度を調べる。
			// 廊下では前後しか開いていないので反応せず、T字路や十字路でのみ候補が出る。
			const float forwardX = normalMove.x / normalLength;
			const float forwardZ = normalMove.z / normalLength;
			const float leftX = -forwardZ;
			const float leftZ = forwardX;
			const float rightX = forwardZ;
			const float rightZ = -forwardX;

			const bool leftOpen = canMoveDirection(
				start, leftX, leftZ,
				BRANCH_PROBE_DISTANCE, ownSphere.radius, walls);
			const bool rightOpen = canMoveDirection(
				start, rightX, rightZ,
				BRANCH_PROBE_DISTANCE, ownSphere.radius, walls);

			if (leftOpen || rightOpen)
			{
				// 分岐に入った時点で1回だけ判定する。
				m_branchDecisionLocked = true;
				m_lastBranchDecisionPosition = ownSphere.center;

				if (fiftyPercentChance())
				{
					float wrongX = 0.0f;
					float wrongZ = 0.0f;

					// 左右どちらも別ルートなら、その2本からランダムで選択する。
					if (leftOpen && rightOpen)
					{
						if (fiftyPercentChance())
						{
							wrongX = leftX;
							wrongZ = leftZ;
						}
						else
						{
							wrongX = rightX;
							wrongZ = rightZ;
						}
					}
					else if (leftOpen)
					{
						wrongX = leftX;
						wrongZ = leftZ;
					}
					else
					{
						wrongX = rightX;
						wrongZ = rightZ;
					}

					m_isWrongTurnActive = true;
					m_wrongTurnDirection = Vector3(wrongX, 0.0f, wrongZ);
					m_wrongTurnRemainingDistance = WRONG_BRANCH_TRAVEL_DISTANCE;
					m_chaseRoute.reset();

					const float firstMoveDistance =
						std::min(maximumMoveDistance, m_wrongTurnRemainingDistance);
					if (firstMoveDistance > 0.0f)
					{
						finalMove = Vector3(
							wrongX * firstMoveDistance,
							0.0f,
							wrongZ * firstMoveDistance);
						m_wrongTurnRemainingDistance -= firstMoveDistance;
					}
				}
			}
		}
	}

	setMove(finalMove);
	m_srt.pos.x += finalMove.x;
	m_srt.pos.z += finalMove.z;

	if (finalMove.x * finalMove.x + finalMove.z * finalMove.z > 0.00000001f)
	{
		const float frameScale = std::clamp(
			static_cast<float>(delta) / (1000.0f / 60.0f), 0.0f, 4.0f);
		const float turnRate = 1.0f - std::pow(
			1.0f - std::clamp(enemy::getSettings().turnRate, 0.0f, 1.0f), frameScale);
		const float difference = std::remainder(
			std::atan2(-finalMove.x, -finalMove.z) - m_srt.rot.y, PI * 2.0f);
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
