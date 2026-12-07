#pragma once

#include <cstdint>
#include "gameobject.h"
#include "../system/IScene.h"
#include "../system/commontypes.h"
#include "../system/EnemyNavigation.h"
#include "../system/InsectWalk.h"

// フォロワーの追従パラメータ。投擲ガイドと投擲は player.cpp で調整する。
// 実際の数値は FollowerCar.cpp の FOLLOWER_CAR_SETTINGS で設定する。
struct FollowerCarSettings
{
	float followDistance;
	float followGroupRadius;
	float followerScale;
	float followSpeed;
	float followCatchUpRate;
	float followMaxSpeed;
};

class FollowerCar : public gameobject
{
public:
	static const FollowerCarSettings& getSettings();
	InsectWalk::Gait& walkGait() { return m_walkGait; }
	const InsectWalk::Gait& walkGait() const { return m_walkGait; }

	explicit FollowerCar(IScene* scene)
		: gameobject(scene)
	{
	}

	// 可視グラフ＋Dijkstra。移動量だけを返し、座標の適用はWallSceneが行う。
	Vector3 calculateFollowMove(const Vector3& formationTarget, const Vector3& playerPosition,
		float navigationRadius, float frameScale, const std::vector<TransportNavigation::Wall>& walls);

	void update(uint64_t delta) override;
	void draw(uint64_t delta) override;
	void init() override;
	void dispose() override;

	Vector3 getVel() const
	{
		return m_move;
	}

	void setMove(const Vector3& move)
	{
		m_move = move;
	}

	void stopMove()
	{
		m_move = Vector3(0, 0, 0);
		m_followRoute.reset();
	}

	void setWallHit(bool hit)
	{
		m_wallHit = hit;
	}

	bool isWallHit() const
	{
		return m_wallHit;
	}

private:
	InsectWalk::Gait m_walkGait;
	EnemyNavigation::ChaseRoute m_followRoute;
	Vector3 m_move{ 0, 0, 0 };
	bool m_wallHit{ false };
};
