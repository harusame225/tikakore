#pragma once

#include <cstdint>
#include "gameobject.h"
#include "../system/IScene.h"
#include "../system/commontypes.h"
#include "../system/collision.h"

class enemy : public gameobject {
	static constexpr float VALUE_MOVE_MODEL = 2.0f;			// 移動量
	static constexpr float VALUE_ROTATE_MODEL = PI * 0.02f;	// 回転量
	static constexpr float RATE_ROTATE_MODEL = 0.4f;		// 回転割合
	static constexpr float RATE_MOVE_MODEL = 0.2f;			// 移動減衰割合
	static constexpr float JUMP_INITIAL_VELOCITY = 6.0f;	// ジャンプ初速
	static constexpr float JUMP_GRAVITY = 0.15f;			// ジャンプ中の重力

public:
	// 扇形視界の大きさは enemy.cpp の定数で調整する。
	static float getVisionRange();
	static float getVisionHalfAngleDegrees();

	// ISceneのポインタを受け取るコンストラクタ
	enemy(IScene* scene)
		: gameobject(scene)
	{
	}

	void update(uint64_t delta) override;
	void draw(uint64_t delta) override;
	void init() override;
	void dispose() override;

	Vector3 getVel() const {
		return m_move;
	}

	void stopMove() {
		m_move = Vector3(0, 0, 0);
	}

	void setMove(const Vector3& move) {
		m_move = move;
	}

	void setWallAvoidSide(int side) {
		m_wallAvoidSide = side;
	}

	int getWallAvoidSide() const {
		return m_wallAvoidSide;
	}

	void setWallHit(bool hit) {
		m_wallHit = hit;
	}

	bool isWallHit() const {
		return m_wallHit;
	}

	// 壁をジャンプで越える敵かどうかを設定する
	void setJumpAvoidEnemy(bool enabled) {
		m_jumpAvoidEnemy = enabled;
	}

	bool isJumpAvoidEnemy() const {
		return m_jumpAvoidEnemy;
	}

	bool isJumping() const {
		return m_isJumping;
	}

	// 壁を検知したときにジャンプを開始する
	bool startWallJump();

	// 1フレーム分のジャンプ処理と着地判定を行う
	void updateJump(float groundHeight);

private:
	Vector3 m_move{ 0, 0, 0 };		// 移動量
	Vector3 m_destrot{ 0, 0, 0 };	// 目標角度

	bool m_wallHit = false;			// 壁に当たっているかどうか
	int m_wallAvoidSide = 0;		// 0: 未選択、1/-1: 壁を回り込む方向

	bool m_jumpAvoidEnemy = false;	// 壁をジャンプで越える敵かどうか
	bool m_isJumping = false;		// ジャンプ中かどうか
	float m_verticalVelocity = 0.0f;	// Y方向の速度
};