#pragma once
#include <memory>
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "../system/SceneClassFactory.h"
#include "../system/IScene.h"
#include "../system/C3DShape.h"
#include "../system/Camera.h"
#include "../system/collision.h"
#include "../system/CollisionParticleSystem.h"
#include "../system/CSprite.h"
#include "../gameobject/player.h"
#include "../gameobject/field.h"
#include "../gameobject/wall.h"
#include "../gameobject/enemy.h"


class WallScene : public IScene
{
public:
	static constexpr uint8_t WALLNUM = 4;
	static constexpr int ENEMYMAX = 10;

	explicit WallScene();
	void update(uint64_t deltatime) override;
	void draw(uint64_t deltatime) override;
	void init() override;
	void dispose() override;

	player* getplayer() {
		return m_player.get();
	}

	Camera* getcamera() {
		return &m_camera;
	}

	void DebugWalls();
	void DebugKnockback();
	void DebugFollowerCars();
	void DebugFreeCamera();
	void DebugField();
	void DebugFieldUnduration();

private:
	bool m_isTitle = true;
	std::unique_ptr<CSprite> m_titleSprite;

	Camera m_camera;									// 固定カメラ
	std::array<std::unique_ptr<Segment>, 3> m_segments;	// ローカル軸表示用線分

	std::unique_ptr<player>	m_player;			//	プレイヤ
	std::unique_ptr<field>	m_field;			//	フィールド
	std::array<std::unique_ptr<wall>, WALLNUM>	m_walls;	//	ｗａｌｌ
	std::vector<std::unique_ptr<enemy>>	m_enemies;
	std::vector<int> m_enemyAvoidSides;				// 敵ごとの壁回避方向（-1:右、0:なし、1:左）
	std::vector<uint8_t> m_playerEnemyCollisionStates;	// 衝突開始時だけ演出を出すための前フレーム状態
	std::array<uint8_t, WALLNUM> m_playerWallCollisionStates{};	// プレイヤーと各壁の前フレーム接触状態

	struct FollowerCarState
	{
		bool isThrown{ false };
		Vector3 throwVelocity{ 0, 0, 0 };
		float throwTime{ 0.0f };
	};

	std::array<FollowerCarState, ENEMYMAX> m_followerCarStates{};
	std::vector<Vector3> m_playerTrail;

	// 追従と投擲の調整値。Debug Follower Carsから実行中に変更できる。
	float m_followSpacing{ 45.0f };
	float m_trailSampleDistance{ 3.0f };
	float m_followSpeed{ 1.2f };
	float m_followCatchUpRate{ 0.025f };
	float m_followMaxSpeed{ 4.0f };
	float m_throwHorizontalSpeed{ 6.0f };
	float m_throwVerticalSpeed{ 5.0f };
	float m_throwGravity{ 0.25f };

	// 衝突で受ける外力。強さと減衰率はデバッグUIから調整できる。
	Vector3 m_playerKnockbackVelocity{ 0, 0, 0 };
	float m_wallKnockbackPower{ 8.0f };
	float m_enemyKnockbackPower{ 12.0f };
	float m_knockbackDamping{ 0.85f };

	CollisionParticleSystem m_collisionParticles;

	GM31::GE::Collision::BoundingSphere m_localbsplayer{};		// BS PLAYER

};

REGISTER_CLASS(WallScene)
