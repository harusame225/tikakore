#include "FollowerCar.h"

namespace
{
	// フォロワーの詳細設定はここで変更する。
	const FollowerCarSettings FOLLOWER_CAR_SETTINGS
	{
		30.0f,		// followDistance: プレイヤー後方の集団中心までの距離
		30.0f,		// followGroupRadius: フォロワーが固まる範囲
		0.4f,		// followerScale: フォロワー車の大きさ
		2.0f,		// followSpeed: 通常の追従速度
		0.025f,		// followCatchUpRate: 距離に応じた加速率
		0.5f,		// followMaxSpeed: 追従時の最高速度
		4.0f,		// throwHorizontalSpeed: 投擲の最大水平速度
		3.5f,		// throwVerticalSpeed: 投擲の上向き速度
		0.25f,		// throwGravity: 投擲中の重力
		200.0f,		// enemyVisionRange: 敵の扇形視界の距離
		45.0f		// enemyVisionHalfAngleDegrees: 敵の正面から片側への角度（全体は90度）
	};
}

const FollowerCarSettings& FollowerCar::getSettings()
{
	return FOLLOWER_CAR_SETTINGS;
}

void FollowerCar::init()
{
	m_srt.pos = Vector3(0, 0, 0);
	m_srt.scale = Vector3(1.0f, 1.0f, 1.0f);
	m_srt.rot = Vector3(0, 0, 0);
	m_move = Vector3(0, 0, 0);
	m_wallHit = false;
}

void FollowerCar::update(uint64_t delta)
{
	// 追従と投擲の移動計算はWallSceneが管理する。
}

void FollowerCar::draw(uint64_t delta)
{
	// 車モデルの描画はWallSceneが色別に行う。
}

void FollowerCar::dispose()
{
}
