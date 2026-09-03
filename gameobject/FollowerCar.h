#pragma once

#include <cstdint>
#include "gameobject.h"
#include "../system/IScene.h"
#include "../system/commontypes.h"

class FollowerCar : public gameobject
{
public:
	explicit FollowerCar(IScene* scene)
		: gameobject(scene)
	{
	}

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
	Vector3 m_move{ 0, 0, 0 };
	bool m_wallHit{ false };
};
