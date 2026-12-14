#pragma once
#include "enemy.h"

// 白線の巡回路を歩き、発見時は通常敵と同じ戦闘処理を使う敵。
class WanderEnemy final : public enemy
{
public:
    const char* meshId() const override { return "wander_locust.obj"; }
    int contactDamage() const override;
    explicit WanderEnemy(IScene* scene) : enemy(scene) {}
    static const std::vector<std::vector<Vector3>>& getPatrolRoutes(int floor);
    void setPatrolRoute(const std::vector<Vector3>& points);
    void init() override;
    void update(uint64_t) override {} // 移動はWallSceneからnavigateを一度だけ呼ぶ。
    const EnemySettings& settings() const override;
    const EnemyAttackSettings& attackSettings() const override;
    uint64_t attackSpinDurationMicroseconds() const override;
    bool usesFeedingAttack() const override { return false; }
    float visionRange() const override;
    float chaseReleaseDistance() const override;
    float movementDistance(uint64_t delta) const override;
    float groundOffset() const override { return m_jumpOffset; }
    bool isAirborne() const override { return m_jumping; }
    float jumpPhase() const;
    bool consumeJumpStart(Vector3& takeoffPosition) override;
    Vector3 safeGroundPosition() const override;
    void onDefeated() override;
    TransportNavigation::Point navigate(uint64_t delta,
        const GM31::GE::Collision::BoundingSphere& ownSphere,
        const GM31::GE::Collision::BoundingSphere* target,
        const std::vector<TransportNavigation::Wall>& walls,
        EnemyNavigation::ChaseRoute& chaseRoute) override;

private:
    std::vector<Vector3> m_patrolPoints;
    size_t m_nextPoint{1};
    std::vector<TransportNavigation::Point> m_homePath;
    std::vector<TransportNavigation::Wall> m_homeWalls;
    bool m_homePathPlanned{false};
    bool m_wasChasing{false};
    bool m_jumping{false};
    bool m_jumpStartPending{false};
    double m_jumpElapsed{};
    float m_jumpOffset{}, m_jumpPeak{};
    Vector3 m_jumpStart{}, m_jumpEnd{};
    TransportNavigation::Point stepOrJump(uint64_t delta, Vector3 goal,
        const GM31::GE::Collision::BoundingSphere& ownSphere,
        const std::vector<TransportNavigation::Wall>& walls);
    TransportNavigation::Point advanceJump(uint64_t delta);
};
