#include "FollowerCar.h"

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
