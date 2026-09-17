#pragma once

#include "enemy.h"
#include "../system/EnemyNavigation.h"
#include "../system/BranchDetour.h"

// プレイヤーを追い、分岐では一定確率で別の道へ進む無敵の敵。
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
	EnemyNavigation::BranchDetour m_branchDetour;
};
