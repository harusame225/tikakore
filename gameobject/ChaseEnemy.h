#pragma once

#include <array>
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

// 待機車、接続車、プレイヤーの順に追い、別のマークへ戻る不死の敵。
class ChaseEnemy final : public enemy
{
public:
    enum class FollowerPriority { Waiting, Attached };
    struct FollowerTarget
    {
        size_t index;
        GM31::GE::Collision::BoundingSphere sphere;
        FollowerPriority priority;
    };
    static constexpr size_t PLAYER_TARGET = static_cast<size_t>(-1);
    size_t getTargetFollowerIndex() const { return m_targetFollowerIndex; }
    int contactDamage() const override;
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
    Phase getPhase() const { return m_phase; }
    bool isVisible() const { return m_phase != Phase::Hidden; }
    bool canTouchFollowers() const { return m_phase == Phase::Chasing; }
    float groundOffset() const override { return m_flightOffset; }
    bool isAirborne() const override { return m_phase == Phase::Ascending || m_phase == Phase::Descending; }

	static float getSizeMultiplier();
	static const std::vector<Vector3>& getSpawnPositions();

	void init() override;
	void update(uint64_t delta) override;
	void chaseTargets(uint64_t delta,
		const GM31::GE::Collision::BoundingSphere& ownSphere,
		const GM31::GE::Collision::BoundingSphere& playerSphere,
		const std::vector<FollowerTarget>& followers,
		const std::vector<TransportNavigation::Wall>& walls);

	// 移動区間も調べ、投擲車が1フレームで通り抜けても接触を拾う。
	static bool touchesFollower(
		const GM31::GE::Collision::BoundingSphere& movingBefore,
		const GM31::GE::Collision::BoundingSphere& movingAfter,
		const GM31::GE::Collision::BoundingSphere& stationary,
		const std::vector<TransportNavigation::Wall>& walls);

private:
    size_t m_targetFollowerIndex{ PLAYER_TARGET };
    void enterPhase(Phase phase);
    std::mt19937 m_random;
    std::vector<Vector3> m_respawnPositions;
    Phase m_phase{Phase::Chasing};
    uint64_t m_phaseElapsedMicroseconds{};
    uint64_t m_phaseDurationMicroseconds{};
    float m_flightOffset{};
    uint64_t m_appearanceElapsedMicroseconds{};
	EnemyNavigation::ChaseRoute m_chaseRoute;
};
