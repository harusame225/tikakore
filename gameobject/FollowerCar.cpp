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
		0.5f		// followMaxSpeed: 追従時の最高速度
	};
}

const FollowerCarSettings& FollowerCar::getSettings()
{
	return FOLLOWER_CAR_SETTINGS;
}

void FollowerCar::init()
{
	m_walkGait.reset();
	m_srt.pos = Vector3(0, 0, 0);
	m_srt.scale = Vector3(1.0f, 1.0f, 1.0f);
	m_srt.rot = Vector3(0, 0, 0);
	m_move = Vector3(0, 0, 0);
	m_wallHit = false;
	m_followRoute.reset();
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

Vector3 FollowerCar::calculateFollowMove(const Vector3& formationTarget, const Vector3& playerPosition,
    float navigationRadius, float frameScale, const std::vector<TransportNavigation::Wall>& walls)
{
    using namespace TransportNavigation;
    const Point start{ m_srt.pos.x, m_srt.pos.z };
    const Point player{ playerPosition.x, playerPosition.z };
    Point target{ formationTarget.x, formationTarget.z };
    // 隊列の割り当て位置が壁の中やプレイヤーと壁を挟んだ側なら、プレイヤーへ合流する。
    if (!isClear(player, target, navigationRadius, walls)) target = player;
    const float remaining = distance(start, target);
    if (remaining <= 1.0f && isClear(start, target, navigationRadius, walls))
    {
        m_followRoute.reset();
        return Vector3(0, 0, 0);
    }
    const auto& settings = getSettings();
    const float speed = std::max(0.0f, std::min(settings.followMaxSpeed,
        settings.followSpeed + remaining * settings.followCatchUpRate));
    // 動く目標にも角までの経路を保持する。壁の破壊時には共有経路処理が再探索する。
    const Point move = m_followRoute.nextMove(start, target, navigationRadius, 0.0f,
        speed * std::max(frameScale, 0.0f), walls, 0.0f);
    return Vector3(move.x, 0.0f, move.z);
}
