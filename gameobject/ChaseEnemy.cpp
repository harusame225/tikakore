#include "ChaseEnemy.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace
{
	// =========================================================
	// ChaseEnemy 分岐設定
	// =========================================================

	// 分岐でプレイヤーとは違う道へ進む確率。
	// 0.5f = 50%
	constexpr float WRONG_BRANCH_CHANCE = 0.5f;

	// 前後左右に道があるか調べる距離。
	// 大きくすると、少し遠くの分岐も検知しやすくなる。
	constexpr float BRANCH_PROBE_DISTANCE = 100.0f;

	// 間違った道を選んだあと、その方向へ進み続ける距離。
	// 大きくすると長時間プレイヤーを無視する。
	constexpr float WRONG_BRANCH_TRAVEL_DISTANCE = 100.0f;

	// 一度分岐を判定したあと、次の分岐判定を許可するまでの移動距離。
	// 同じ分岐で何度も抽選するのを防ぐ。
	constexpr float BRANCH_DECISION_UNLOCK_DISTANCE = 125.0f;

	// 分岐判定時に壁との間へ追加する余白。
	// 壁ギリギリの道を「通れる」と誤判定しにくくする。
	constexpr float BRANCH_WALL_MARGIN = 0.5f;

	// 0.0～1.0未満のランダム値を返す。
	// 分岐で間違った道へ進むかどうかの抽選に使用。
	float branchRandom()
	{
		static std::mt19937 generator(std::random_device{}());
		return std::generate_canonical<float, 24>(generator);
	}


	// =========================================================
	// ChaseEnemy 本体設定
	// =========================================================

	// 通常敵に対する大きさ倍率。
	// 見た目だけでなく、当たり判定や通れる道幅にも影響する。
	constexpr float CHASE_ENEMY_SIZE_MULTIPLIER = 1.7f;

	// デフォルトのChaseEnemy出現位置。
	// Stage側で別の出現位置を設定している場合はそちらが使用される。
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

	// 通常敵のサイズ × ChaseEnemy専用倍率。
	const float scale = enemy::getSettings().scale * getSizeMultiplier();
	m_srt.scale = Vector3(scale, scale, scale);

	// 追跡経路を初期化。
	m_chaseRoute.reset();

	// 分岐での寄り道状態を初期化。
	m_branchDetour.reset();

	stopMove();
	setWallHit(false);
	setWallAvoidSide(0);
	setJumpAvoidEnemy(false);
}


void ChaseEnemy::update(uint64_t delta)
{
	// 壁とプレイヤーの当たり判定情報が必要なため、
	// 実際の移動処理はWallSceneからchasePlayer()を呼んで行う。
	(void)delta;
}


void ChaseEnemy::chasePlayer(uint64_t delta,
	const GM31::GE::Collision::BoundingSphere& ownSphere,
	const GM31::GE::Collision::BoundingSphere& playerSphere,
	const std::vector<TransportNavigation::Wall>& walls)
{
	// ChaseEnemy現在位置。
	const TransportNavigation::Point start{
		ownSphere.center.x,
		ownSphere.center.z
	};

	// 本来追いかけるプレイヤー位置。
	const TransportNavigation::Point playerTarget{
		playerSphere.center.x,
		playerSphere.center.z
	};

	// 分岐を検出し、
	// 50%の確率でプレイヤーとは別方向の一時的な目的地を取得する。
	const auto target = m_branchDetour.target(
		start,
		playerTarget,
		ownSphere.radius + BRANCH_WALL_MARGIN,
		BRANCH_PROBE_DISTANCE,
		WRONG_BRANCH_CHANCE,
		walls,
		branchRandom,
		WRONG_BRANCH_TRAVEL_DISTANCE,
		BRANCH_DECISION_UNLOCK_DISTANCE
	);

	// targetがプレイヤー位置でなければ、現在は寄り道中。
	const bool detouring = !(target == playerTarget);

	// 寄り道中は一時目的地へ移動。
	// 通常時は既存の追跡経路でプレイヤーを追う。
	const auto move = detouring
		? TransportNavigation::Route{}.nextMove(
			start,
			target,
			ownSphere.radius,
			enemy::getChaseMoveDistance(delta),
			walls)
		: m_chaseRoute.nextMove(
			start,
			target,
			ownSphere.radius,
			playerSphere.radius,
			enemy::getChaseMoveDistance(delta),
			walls
		);

	// 寄り道中にどれだけ進んだかを記録する。
	m_branchDetour.moved(move);

	// 実際に移動。
	setMove(Vector3(move.x, 0.0f, move.z));
	m_srt.pos.x += move.x;
	m_srt.pos.z += move.z;


	// 移動方向に車体を向ける。
	if (move.x * move.x + move.z * move.z > 0.00000001f)
	{
		// フレームレートによって旋回速度が変わらないよう補正。
		const float frameScale = std::clamp(
			static_cast<float>(delta) / (1000.0f / 60.0f),
			0.0f,
			4.0f
		);

		// 通常敵と共通の旋回速度。
		const float turnRate = 1.0f - std::pow(
			1.0f - std::clamp(
				enemy::getSettings().turnRate,
				0.0f,
				1.0f),
			frameScale
		);

		// 移動方向と現在向いている方向との差。
		const float difference = std::remainder(
			std::atan2(-move.x, -move.z) - m_srt.rot.y,
			PI * 2.0f
		);

		// 徐々に進行方向へ旋回。
		m_srt.rot.y = std::remainder(
			m_srt.rot.y + difference * turnRate,
			PI * 2.0f
		);
	}
}


bool ChaseEnemy::touchesFollower(
	const GM31::GE::Collision::BoundingSphere& movingBefore,
	const GM31::GE::Collision::BoundingSphere& movingAfter,
	const GM31::GE::Collision::BoundingSphere& stationary,
	const std::vector<TransportNavigation::Wall>& walls)
{
	// ChaseEnemyが1フレームで移動した距離。
	const Vector3 move =
		movingAfter.center - movingBefore.center;

	// フォロワーまでの方向。
	const Vector3 toTarget =
		stationary.center - movingBefore.center;

	const float lengthSquared =
		move.x * move.x +
		move.y * move.y +
		move.z * move.z;

	// 移動線分上でフォロワーに最も近い位置を求める。
	const float rate = lengthSquared > 0.00000001f
		? std::clamp(
			(toTarget.x * move.x +
				toTarget.y * move.y +
				toTarget.z * move.z) /
			lengthSquared,
			0.0f,
			1.0f)
		: 0.0f;

	const Vector3 nearest =
		movingBefore.center + move * rate;

	const Vector3 difference =
		stationary.center - nearest;

	// ChaseEnemyとフォロワーの当たり判定半径を合計。
	const float radius =
		std::max(movingBefore.radius, movingAfter.radius)
		+ stationary.radius;

	// 移動途中で触れていないかも判定する。
	// 壁越しの場合は接触扱いにしない。
	return
		difference.x * difference.x +
		difference.y * difference.y +
		difference.z * difference.z
		<= radius * radius
		&&
		TransportNavigation::isClear(
			{ nearest.x, nearest.z },
			{ stationary.center.x, stationary.center.z },
			0.0f,
			walls
		);
}