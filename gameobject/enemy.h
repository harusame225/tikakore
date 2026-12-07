#pragma once

#include <cstdint>
#include <vector>
#include "gameobject.h"
#include "../system/IScene.h"
#include "../system/commontypes.h"
#include "../system/collision.h"
#include "../system/TransportNavigation.h"
#include "../system/EnemyNavigation.h"
#include "../system/InsectWalk.h"

// 敵の数値は enemy.cpp の ENEMY_SETTINGS / ENEMY_VISION_RANGE で調整する。
struct EnemySettings
{
	float movePerFrame;
	float turnRate;
	float scale;
	float chaseSpeedRate;
	int maxHealth;
	int thrownCarDamage;
	int defeatedCollectibleRequiredFollowerCount;
	float damageBarDelaySeconds;
	float damageBarDrainPerSecond;
	float healthBarWidth;
	int healthBarThickness;
	float healthBarHeightOffset;
	int healthBarBorderThickness;
	Color healthBarColor;
	Color damageBarColor;
	Color healthBarBackgroundColor;
	int visionSegments;
	int visionLineWidth;
	float visionHeightOffset;
	Color visionColor;
};

// 通常敵の攻撃設定。範囲は敵を中心とするXZ平面上の半径。
struct EnemyAttackSettings
{
	float intervalSeconds;
	float range;
	float detectionRange;
};

struct EnemyFollowerTarget
{
	int index;
	GM31::GE::Collision::BoundingSphere sphere;
};

class enemy : public gameobject {

public:
    InsectWalk::Gait& insectGait() { return m_insectGait; }
    const InsectWalk::Gait& insectGait() const { return m_insectGait; }
    virtual int contactDamage() const;
    virtual const char* meshId() const { return "normal_beetle.obj"; }
	// 扇形の視界の距離は enemy.cpp の ENEMY_VISION_RANGE で調整する。
	static float getVisionRange();
	// 追跡対象の中心からこの距離を超えると追跡を解除する（XZ平面）。
	static float getChaseReleaseDistance();
	void setHomePosition(const Vector3& position) { m_homePosition = position; }
	bool isReturningHome() const { return m_returningHome; }
	void beginReturnHome();
	TransportNavigation::Point getReturnHomeMove(uint64_t delta,
		const GM31::GE::Collision::BoundingSphere& ownSphere,
		const std::vector<TransportNavigation::Wall>& walls);
	static const EnemySettings& getSettings();
	// 全敵共通の撃破後の運搬待ち時間。秒数はenemy.cppで調整する。
	static uint64_t getDefeatTransportDelayMicroseconds();
	static const EnemyAttackSettings& getAttackSettings();
	// 派生敵も同じ戦闘・運搬処理を使い、数値と移動だけを差し替える。
	virtual const EnemySettings& settings() const { return getSettings(); }
	virtual const EnemyAttackSettings& attackSettings() const { return getAttackSettings(); }
    virtual uint64_t attackSpinDurationMicroseconds() const;
    // 既存の攻撃タイマーを共用し、コガネムシは頭部、徘徊敵は回転を動かす。
    virtual bool usesFeedingAttack() const { return true; }
    void updateAttackAnimation(uint64_t deltaMicroseconds);
    float attackSpinAngle() const;
    float attackHeadPitch() const;
    bool isAttackSpinning() const { return m_attackSpinDuration > 0; }
	virtual float visionRange() const { return getVisionRange(); }
	float updateIdleScan(uint64_t deltaMicroseconds, float yaw, bool idle);
	virtual float chaseReleaseDistance() const { return getChaseReleaseDistance(); }
	virtual float movementDistance(uint64_t delta) const { return getChaseMoveDistance(delta); }
	virtual float groundOffset() const { return 0.0f; }
	virtual bool isAirborne() const { return false; }
	virtual bool consumeJumpStart(Vector3&) { return false; }
	virtual Vector3 safeGroundPosition() const { return m_srt.pos; }
	virtual void onDefeated() { stopMove(); m_attackSpinDuration = m_attackSpinElapsed = 0; }
	virtual TransportNavigation::Point navigate(uint64_t delta,
		const GM31::GE::Collision::BoundingSphere& ownSphere,
		const GM31::GE::Collision::BoundingSphere* target,
		const std::vector<TransportNavigation::Wall>& walls,
		EnemyNavigation::ChaseRoute& chaseRoute);
	// 戻り値: フォロワーの番号、-1はプレイヤー、-2は未発見。
	static int selectChaseTarget(int currentTarget, const Vector3& center, float yaw,
		const GM31::GE::Collision::BoundingSphere& playerSphere,
		const std::vector<EnemyFollowerTarget>& followers,
		float vision = getVisionRange(), float releaseDistance = getChaseReleaseDistance());
	// deltaMicrosecondsはゲーム更新と同じマイクロ秒。1回につき最大1台。
	int updateFollowerAttack(uint64_t deltaMicroseconds, const Vector3& center,
		const std::vector<EnemyFollowerTarget>& followers,
		const std::vector<TransportNavigation::Wall>& walls);

	// 通常敵とChaseEnemyで共有する、フレーム時間を反映した追跡移動量。
	static float getChaseMoveDistance(uint64_t delta);
	// 初期位置の行を増減すると、敵の数も変わる。
	static const std::vector<Vector3>& getSpawnPositions();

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

protected:
	const Vector3& homePosition() const { return m_homePosition; }
	void finishReturnHome() { m_returningHome = false; m_returnRoute.reset(); stopMove(); }

private:
	InsectWalk::Gait m_insectGait;
	Vector3 m_homePosition{0, 0, 0};
	bool m_returningHome{false};
	TransportNavigation::Route m_returnRoute;
	uint64_t m_idleScanElapsedMicroseconds{};
	float m_idleScanCenter{};
	double m_attackElapsedSeconds = 0.0;
    uint64_t m_attackSpinDuration = 0;
    uint64_t m_attackSpinElapsed = 0;
	Vector3 m_move{ 0, 0, 0 };		// 移動量
	Vector3 m_destrot{ 0, 0, 0 };	// 目標角度

	bool m_wallHit = false;			// 壁に当たっているかどうか
	int m_wallAvoidSide = 0;		// 0: 未選択、1/-1: 壁を回り込む方向

	bool m_jumpAvoidEnemy = false;	// 壁をジャンプで越える敵かどうか
	bool m_isJumping = false;		// ジャンプ中かどうか
	float m_verticalVelocity = 0.0f;	// Y方向の速度
};
