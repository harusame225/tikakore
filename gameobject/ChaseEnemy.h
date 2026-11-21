#pragma once

#include <array>
#include <optional>
#include <random>
#include "enemy.h"
#include "../system/EnemyNavigation.h"

// 時間と演出の調整値は ChaseEnemy.cpp にまとめる。
struct ChaseEnemyCycleSettings
{
    std::array<uint64_t, 3> chaseSeconds;
    uint64_t hiddenMinMilliseconds;
    uint64_t hiddenMaxMilliseconds;
    uint64_t ascendMilliseconds;
    uint64_t descendMilliseconds;
    float flightHeight;
};

// 地上ではプレイヤーを追い、飛び去って別のマークへ戻る不死の敵。
class ChaseEnemy final : public enemy
{
public:
    int contactDamage() const override;
    float visionRange() const override { return 0.0f; } // 地上の追跡は視界による発見を必要としない。
    const EnemyAttackSettings& attackSettings() const override;
    uint64_t attackSpinDurationMicroseconds() const override { return 0; }
	explicit ChaseEnemy(IScene* scene, uint32_t seed = std::random_device{}())
        : enemy(scene), m_random(seed) {}

    enum class Phase { Chasing, Ascending, Hidden, Descending };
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
    float groundOffset() const override { return m_flightOffset; }
    bool isAirborne() const override { return m_phase == Phase::Ascending || m_phase == Phase::Descending; }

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
    void resetAmbush();
    void updateAmbushExit(uint64_t delta, TransportNavigation::Point start, TransportNavigation::Point player,
        float enemyRadius, float playerRadius, const std::vector<TransportNavigation::Wall>& walls);
    std::mt19937 m_random;
    std::vector<Vector3> m_respawnPositions;
    Phase m_phase{Phase::Chasing};
    uint64_t m_phaseElapsedMicroseconds{};
    uint64_t m_phaseDurationMicroseconds{};
    float m_flightOffset{};
    uint64_t m_appearanceElapsedMicroseconds{};
    bool m_hasLandingWarning{};
    uint64_t m_landingWarningElapsedMicroseconds{};
    Vector3 m_landingWarningPosition{};
	EnemyNavigation::ChaseRoute m_chaseRoute;
    TransportNavigation::Route m_ambushRoute;
    std::optional<TransportNavigation::Point> m_ambushExit;
    std::vector<TransportNavigation::Wall> m_ambushWalls;
    TransportNavigation::Point m_ambushPlayer{};
    float m_ambushEnemyRadius{};
    float m_ambushPlayerRadius{};
    uint64_t m_ambushElapsedMicroseconds{};
};
