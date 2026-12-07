#pragma once

#include	<cstdint>
#include	"gameobject.h"
#include	"../system/IScene.h"
#include	"../system/commontypes.h"

// 数値は player.cpp の PLAYER_THROW_SETTINGS で調整する。
// ガイド・青サークルの到達距離・実際の投擲は同じ投擲設定を参照する。
struct PlayerThrowSettings
{
	float throwHorizontalSpeed;
	float throwVerticalSpeed;
	float throwGravity;
	float launchOffsetRadiusMultiplier;
	float launchHeightRadiusMultiplier;
	float guideHeightOffset;
	int guideLineWidth;
	float guideMarkerRadius;
	Color guideLineColor;
	Color guideMarkerColor;
	float attachedAttackDamageMultiplier;
	float attachedAttackIntervalSeconds;
};

// プレイヤーの体力・被弾間隔・HUDの配置。値はplayer.cppで調整する。
struct PlayerHealthSettings
{
    int maxHealth;
    uint64_t invulnerabilityMicroseconds;
    float hudRadius;
    float hudRightOffset;
    float hudBottomOffset;
};

class player : public gameobject {
	//
	/* 本来のコード
	static constexpr float VALUE_MOVE_MODEL = 2.0f;				// 移動量
	static constexpr float VALUE_ROTATE_MODEL = PI * 0.02f;		// 回転量
	static constexpr float RATE_ROTATE_MODEL = 0.4f;			// 回転割合
	static constexpr float RATE_MOVE_MODEL = 0.2f;					// 移動減衰割合
	*/
	// デバッグ用
public:
	inline static float VALUE_MOVE_MODEL = 0.5f;				// 移動量
	inline static float VALUE_ROTATE_MODEL = PI * 0.002f;		// 回転量
	inline static float RATE_ROTATE_MODEL = 0.4f;				// 回転割合
	inline static float RATE_MOVE_MODEL = 0.2f;					// 移動減衰割合

public:
	// 投擲可能範囲の半径。数値は player.cpp で設定する。
    static const PlayerHealthSettings& getHealthSettings();
    void resetHealth();
    void updateHealth(uint64_t deltaMicroseconds);
    bool takeContactDamage(int damage);
    int getHealth() const { return m_health; }
    bool isDead() const { return m_health <= 0; }
    float getHealthRatio() const;
	static float getThrowSelectionRadius();
    static float getFollowerEscapeSpeedMultiplier();
	static const PlayerThrowSettings& getThrowSettings();

	// ISceneのポインタを受け取るコンストラクタを追加
	player(IScene* scene) :gameobject(scene) {}

	void update(uint64_t delta) override;
	void draw(uint64_t delta) override;
	void init() override;
	void dispose() override;

	Vector3 getVel() const {
		return m_move;
	}

	Vector3 getPos() const {
		return m_srt.pos;
	}

	float m_previousInputX{};
	float m_previousInputZ{};
	float m_heldMoveYaw{};
	float m_spaceHoldTime = 0.0f;
	float m_boostTime = 0.0f;
	bool m_isBoosting = false;

private:
    int m_health{};
    uint64_t m_invulnerabilityRemaining{};
	Vector3 m_move{0,0,0};				// 移動量
	Vector3 m_destrot{0,0,0};			// 目標姿勢

};
