#pragma once
#include <array>
#include <random>
#include "enemy.h"

struct BreathAttackSettings
{
    float range;
    float windupSeconds;
    float spraySeconds;
    float cooldownSeconds;
    float particlesPerSecond;
    float particleSpeed;
    float particleRadius;
    float spreadRadians;
    float followerDeathDelaySeconds;
    float emissionHeight; // 車体原点（地面）からの発射高さ
};

// 水に触れた車を逃走させる敵。通常敵の即死範囲攻撃は使わない。
class BreathEnemy final : public enemy
{
public:
    explicit BreathEnemy(IScene* scene) : enemy(scene) {}
    static const BreathAttackSettings& getBreathSettings();
    static uint64_t getFollowerDeathDelayMicroseconds();
    const EnemySettings& settings() const override;
    const EnemyAttackSettings& attackSettings() const override;
    const char* meshId() const override { return "breath_frog.obj"; }
    float visionRange() const override;
    float movementDistance(uint64_t delta) const override;
    uint64_t attackSpinDurationMicroseconds() const override { return 0; }
    void init() override;
    void onDefeated() override;
    void setPatrolDestinations(const std::vector<Vector3>& destinations);
    int selectFollowerTarget(int current, const Vector3& center,
        const std::vector<EnemyFollowerTarget>& followers) const;
    std::vector<int> updateBreath(uint64_t deltaMicroseconds,
        const GM31::GE::Collision::BoundingSphere& ownSphere,
        const std::vector<EnemyFollowerTarget>& followers,
        const std::vector<TransportNavigation::Wall>& walls, int preferredFollower = -1);
    TransportNavigation::Point navigate(uint64_t delta,
        const GM31::GE::Collision::BoundingSphere& ownSphere,
        const GM31::GE::Collision::BoundingSphere* target,
        const std::vector<TransportNavigation::Wall>& walls,
        EnemyNavigation::ChaseRoute& chaseRoute) override;

    enum class Phase { Seeking, Windup, Spraying, Cooldown };
    Phase phase() const { return m_phase; }
    struct WaterParticle
    {
        Vector3 position{};
        Vector3 velocity{};
        float life{};
        float initialLife{};
        bool active{};
    };
    const auto& waterParticles() const { return m_water; }

private:
    void advanceWater(float seconds, const std::vector<EnemyFollowerTarget>& followers,
        const std::vector<TransportNavigation::Wall>& walls, std::vector<int>& hit);
    void emitWater(const GM31::GE::Collision::BoundingSphere& ownSphere);
    std::vector<Vector3> m_patrolDestinations;
    TransportNavigation::Route m_patrolRoute;
    size_t m_nextPatrolDestination{};
    bool m_patrolHeadingHome{};
    bool m_pursuingFollower{};
    Phase m_phase{Phase::Seeking};
    double m_phaseSeconds{};
    double m_emissionRemainder{};
    Vector3 m_direction{0, 0, -1};
    // 固定プール。画面の停止中は更新せず、撃破・再入場で破棄する。
    std::array<WaterParticle, 384> m_water{};
    size_t m_nextWater{};
    std::mt19937 m_waterRandom{std::random_device{}()};
};
