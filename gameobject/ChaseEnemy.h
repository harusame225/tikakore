#pragma once

#include <array>
#include <random>
#include "enemy.h"
#include "../system/EnemyNavigation.h"
#include "../system/MoleWalk.h"

// 時間と演出の調整値は ChaseEnemy.cpp にまとめる。
struct ChaseEnemyCycleSettings
{
    std::array<uint64_t, 3> chaseSeconds;
    uint64_t hiddenMinMilliseconds;
    uint64_t hiddenMaxMilliseconds;
    uint64_t burrowMilliseconds;
    uint64_t emergeMilliseconds;
    float burrowDepth;
};

// 地上ではプレイヤーを追い、地中を通って巣穴から再出現する不死の敵。
class ChaseEnemy final : public enemy
{
public:
    const char* meshId() const override { return "chase_mole_body.obj"; }
    const MoleWalk::Gait& walkGait() const { return m_walkGait; }
    int contactDamage() const override;
    float visionRange() const override { return 0.0f; } // 地上の追跡は視界による発見を必要としない。
    const EnemyAttackSettings& attackSettings() const override;
    uint64_t attackSpinDurationMicroseconds() const override { return 0; }
	explicit ChaseEnemy(IScene* scene, uint32_t seed = std::random_device{}())
        : enemy(scene), m_random(seed) {}

    enum class Phase { Chasing, Burrowing, Hidden, Emerging };
    static const ChaseEnemyCycleSettings& getCycleSettings();
    void setRespawnPositions(const std::vector<Vector3>& positions);
    void advanceCycle(uint64_t deltaMicroseconds);
    // 出現から「暗い→通常」を2回。0を指定すると点滅しない。
    bool isAppearanceLightDim(uint64_t intervalMicroseconds) const;
    bool hasLandingWarning() const { return m_hasLandingWarning; }
    bool isLandingWarningVisible() const;
    const Vector3& getLandingWarningPosition() const { return m_landingWarningPosition; }
    Phase getPhase() const { return m_phase; }
    bool isVisible() const { return m_phase != Phase::Hidden; }
    bool canTouchFollowers() const { return m_phase == Phase::Chasing; }
    float groundOffset() const override { return m_groundOffset; }
    void emergeAtSpawn();
    // 片手のひとかきにつき4回。状態をまたぐときは今の動作分だけ数える。
    unsigned digTick(uint64_t lookback = 0) const
    {
        if (!isDigging() || lookback >= m_phaseElapsedMicroseconds) return 0;
        return static_cast<unsigned>((m_phaseElapsedMicroseconds - lookback) * 24 / m_phaseDurationMicroseconds);
    }
    bool isDigging() const { return m_phase == Phase::Burrowing || m_phase == Phase::Emerging; }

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
    void enterPhase(Phase phase);
    void beginLandingWarning();
    std::mt19937 m_random;
    std::vector<Vector3> m_respawnPositions;
    Phase m_phase{Phase::Chasing};
    uint64_t m_phaseElapsedMicroseconds{};
    uint64_t m_phaseDurationMicroseconds{};
    float m_groundOffset{};
    uint64_t m_appearanceElapsedMicroseconds{};
    bool m_hasLandingWarning{};
    uint64_t m_landingWarningElapsedMicroseconds{};
    Vector3 m_landingWarningPosition{};
	EnemyNavigation::ChaseRoute m_chaseRoute;
    MoleWalk::Gait m_walkGait;
};

