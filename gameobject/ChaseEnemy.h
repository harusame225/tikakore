#pragma once

#include "enemy.h"
#include "../system/EnemyNavigation.h"

// 基本的にプレイヤーを追うが、分岐では一定確率で別の道へ誤進行する敵。
// 体力と運搬アイテム化は持たない。
class ChaseEnemy final : public enemy
{
public:
	explicit ChaseEnemy(IScene* scene) : enemy(scene) {}

	static float getSizeMultiplier();
	static const std::vector<Vector3>& getSpawnPositions();

	void init() override;
	void update(uint64_t delta) override;
	void chasePlayer(uint64_t delta,
		const GM31::GE::Collision::BoundingSphere& ownSphere,
		const GM31::GE::Collision::BoundingSphere& playerSphere,
		const std::vector<TransportNavigation::Wall>& walls);

	// 移動区間も調べ、投擲車が1フレームで通り抜けても接触を拾う。
	static bool touchesFollower(
		const GM31::GE::Collision::BoundingSphere& movingBefore,
		const GM31::GE::Collision::BoundingSphere& movingAfter,
		const GM31::GE::Collision::BoundingSphere& stationary,
		const std::vector<TransportNavigation::Wall>& walls);

private:
	EnemyNavigation::ChaseRoute m_chaseRoute;

	// 分岐でプレイヤーと違う道を選んだとき、その方向へ一定距離だけ進む。
	bool m_isWrongTurnActive{ false };
	Vector3 m_wrongTurnDirection{ 0.0f, 0.0f, 0.0f };
	float m_wrongTurnRemainingDistance{ 0.0f };

	// 同じ分岐で毎フレーム抽選しないためのロック。
	bool m_branchDecisionLocked{ false };
	Vector3 m_lastBranchDecisionPosition{ 0.0f, 0.0f, 0.0f };
};
