#include "WanderEnemy.h"
#include <algorithm>
#include <cmath>

namespace
{
    // WanderEnemyの調整値。通常敵の変更にも追従する倍率は1で同じ値になる。
    constexpr int WANDER_HEALTH = 8;
    constexpr int WANDER_REQUIRED_FOLLOWERS = 3;
    constexpr float WANDER_SPEED_MULTIPLIER = 1.0f;
    constexpr float WANDER_SIZE_MULTIPLIER = 0.8f;
    constexpr float WANDER_VISION_MULTIPLIER = 1.0f;
    constexpr float WANDER_CHASE_RELEASE_DISTANCE = 200.0f;
    constexpr float WANDER_ATTACK_INTERVAL_SECONDS = 1.5f;
    constexpr float WANDER_ATTACK_RANGE_MULTIPLIER = 0.4f;
    constexpr float WANDER_ATTACK_DETECTION_MULTIPLIER = 0.4f;

    constexpr float WANDER_WAYPOINT_TOLERANCE = 0.1f;
    constexpr float WANDER_JUMP_HEIGHT = 140.0f; // 最低の高さ。高い壁では必要な高さまで上げる。
    constexpr float WANDER_JUMP_SECONDS = 0.9f;
    constexpr float WANDER_JUMP_CLEARANCE = 6.0f; // 壁上と着地位置に空ける余白。
    constexpr float WANDER_MAX_JUMP_DISTANCE = 600.0f;
    constexpr float WANDER_LANDING_SEARCH_STEP = 2.0f;
    constexpr float WANDER_JUMP_ASCENT_RATIO = 0.25f;
    constexpr float WANDER_JUMP_DESCENT_START = 0.75f;

    // 各列の先頭が赤い六角形の初期位置。末尾から先頭へ戻る閉じた巡回路。
    // 地下2階: map_4(4).png。2体が同じ白線を別の位置から一周する。
    const std::vector<std::vector<Vector3>> FLOOR2_ROUTES
    {
        {
            {350,0,-350}, {350,0,-450}, {100,0,-450}, {100,0,-250},
            {-350,0,-250}, {-350,0,-50}, {-400,0,-50}, {-400,0,50},
            {-400,0,400}, {350,0,400}
        },
        {
            {-400,0,50}, {-400,0,400}, {350,0,400}, {350,0,-350},
            {350,0,-450}, {100,0,-450}, {100,0,-250}, {-350,0,-250},
            {-350,0,-50}, {-400,0,-50}
        }
    };
    // 地下3階: map_2(5).png。この画像は上側が+Z。
    const std::vector<std::vector<Vector3>> FLOOR3_ROUTES
    {
        {
            {-250,0,350}, {-450,0,350}, {-450,0,100}, {-350,0,100},
            {-350,0,-50}, {-50,0,-50}, {-50,0,-250}, {150,0,-250},
            {150,0,-50}, {100,0,-50}, {100,0,100}, {-250,0,100}
        },
        {
            {250,0,200}, {250,0,150}, {450,0,150}, {450,0,400},
            {300,0,400}, {300,0,450}, {150,0,450}, {150,0,400},
            {-100,0,400}, {-100,0,250}, {250,0,250}
        }
    };
}

const std::vector<std::vector<Vector3>>& WanderEnemy::getPatrolRoutes(int floor)
{
    static const std::vector<std::vector<Vector3>> empty;
    if (floor == 2) return FLOOR2_ROUTES;
    if (floor == 3) return FLOOR3_ROUTES;
    return empty;
}

const EnemySettings& WanderEnemy::settings() const
{
    static const EnemySettings values = [] {
        auto s = enemy::getSettings();
        s.maxHealth = WANDER_HEALTH;
        s.defeatedCollectibleRequiredFollowerCount = WANDER_REQUIRED_FOLLOWERS;
        s.scale *= WANDER_SIZE_MULTIPLIER;
        s.movePerFrame *= WANDER_SPEED_MULTIPLIER;
        // 被弾量・旋回・体力バーの数値もここで変更できる。
        s.thrownCarDamage = 1;
        s.turnRate = 0.4f;
        s.damageBarDelaySeconds = 0.35f;
        s.damageBarDrainPerSecond = 4.0f;
        s.healthBarWidth = 72.0f;
        s.healthBarThickness = 8;
        s.healthBarHeightOffset = 8.0f;
        s.healthBarBorderThickness = 4;
        return s;
    }();
    return values;
}

float WanderEnemy::visionRange() const
{
    return enemy::getVisionRange() * std::max(WANDER_VISION_MULTIPLIER, 0.0f);
}

float WanderEnemy::chaseReleaseDistance() const
{
    return std::max(WANDER_CHASE_RELEASE_DISTANCE, 0.0f);
}

float WanderEnemy::movementDistance(uint64_t delta) const
{
    // 通常敵と同じ時間補正を使い、Wander専用の設定値で移動する。
    const float frameScale = std::clamp(
        static_cast<float>(delta) / (1000.0f / 60.0f), 0.0f, 4.0f);
    return std::max(settings().movePerFrame * settings().chaseSpeedRate, 0.0f) * frameScale;
}

const EnemyAttackSettings& WanderEnemy::attackSettings() const
{
    static const EnemyAttackSettings values{
        WANDER_ATTACK_INTERVAL_SECONDS,
        visionRange() * WANDER_ATTACK_RANGE_MULTIPLIER,
        visionRange() * WANDER_ATTACK_DETECTION_MULTIPLIER
    };
    return values;
}

void WanderEnemy::init()
{
    enemy::init();
    const float scale = settings().scale;
    m_srt.scale = Vector3(scale, scale, scale);
    m_patrolPoints.clear();
    m_nextPoint = 1;
    m_wasChasing = m_jumping = false;
    m_jumpStartPending = false;
    m_jumpElapsed = 0;
    m_jumpOffset = m_jumpPeak = 0;
    stopMove();
}

void WanderEnemy::setPatrolRoute(const std::vector<Vector3>& points)
{
    m_patrolPoints = points;
    m_nextPoint = points.size() > 1 ? 1 : 0;
}

Vector3 WanderEnemy::safeGroundPosition() const
{
    if (!m_jumping) return m_srt.pos;
    // 空中での撃破・呼び戻しでは、壁内へ落とさず近い方の足場に下ろす。
    return m_jumpElapsed < std::max(WANDER_JUMP_SECONDS, 0.01f) * 0.5
        ? m_jumpStart : m_jumpEnd;
}

bool WanderEnemy::consumeJumpStart(Vector3& takeoffPosition)
{
    if (!m_jumpStartPending) return false;
    m_jumpStartPending = false;
    takeoffPosition = m_jumpStart;
    return true;
}

void WanderEnemy::onDefeated()
{
    m_srt.pos = safeGroundPosition();
    m_jumping = false;
    m_jumpStartPending = false;
    m_jumpOffset = 0;
    stopMove();
}

TransportNavigation::Point WanderEnemy::navigate(uint64_t delta,
    const GM31::GE::Collision::BoundingSphere& ownSphere,
    const GM31::GE::Collision::BoundingSphere* target,
    const std::vector<TransportNavigation::Wall>& walls,
    EnemyNavigation::ChaseRoute& chaseRoute)
{
    (void)chaseRoute; // 巡回・追跡とも直進し、途中の壁はジャンプする。
    if (target) m_wasChasing = true;
    else if (m_wasChasing)
    {
        m_wasChasing = false;
        m_nextPoint = m_patrolPoints.size() > 1 ? 1 : 0;
        beginReturnHome();
    }
    if (m_jumping) return advanceJump(delta);
    if (isReturningHome())
    {
        const Vector3 offset = homePosition() - m_srt.pos;
        if (std::hypot(offset.x, offset.z) <= WANDER_WAYPOINT_TOLERANCE)
        {
            finishReturnHome();
            return {offset.x, offset.z};
        }
        return stepOrJump(delta, homePosition(), ownSphere, walls);
    }
    if (target)
    {
        const Vector3 offset = target->center - ownSphere.center;
        const float distance = std::hypot(offset.x, offset.z);
        const float travel = std::max(distance - ownSphere.radius - target->radius, 0.0f);
        if (travel <= WANDER_WAYPOINT_TOLERANCE) return {};
        return stepOrJump(delta, m_srt.pos + offset * (travel / distance), ownSphere, walls);
    }
    // 未発見中は停止せず、登録順に白線の各角をたどる。
    for (size_t i = 0; i < m_patrolPoints.size(); ++i)
    {
        const Vector3 offset = m_patrolPoints[m_nextPoint] - m_srt.pos;
        if (std::hypot(offset.x, offset.z) > WANDER_WAYPOINT_TOLERANCE)
            return stepOrJump(delta, m_patrolPoints[m_nextPoint], ownSphere, walls);
        m_nextPoint = (m_nextPoint + 1) % m_patrolPoints.size();
    }
    return {};
}

TransportNavigation::Point WanderEnemy::advanceJump(uint64_t delta)
{
    const double duration = std::max(WANDER_JUMP_SECONDS, 0.01f);
    m_jumpElapsed = std::min(m_jumpElapsed + static_cast<double>(delta) / 1000000.0, duration);
    const float phase = static_cast<float>(m_jumpElapsed / duration);
    const float ascent = std::clamp(WANDER_JUMP_ASCENT_RATIO, 0.01f, 0.49f);
    const float descent = std::clamp(WANDER_JUMP_DESCENT_START, 0.51f, 0.99f);
    const float horizontal = std::clamp((phase - ascent) / (descent - ascent), 0.0f, 1.0f);
    // 上昇→壁より高い位置で横移動→着地。壁の途中で下降しない。
    const float vertical = phase < ascent ? std::sin(PI * 0.5f * phase / ascent)
        : phase > descent ? std::cos(PI * 0.5f * (phase - descent) / (1.0f - descent)) : 1.0f;
    m_jumpOffset = std::max(vertical, 0.0f) * m_jumpPeak;
    const Vector3 position = m_jumpStart + (m_jumpEnd - m_jumpStart) * horizontal;
    if (m_jumpElapsed >= duration) { m_jumping = false; m_jumpOffset = 0; }
    return {position.x - m_srt.pos.x, position.z - m_srt.pos.z};
}

TransportNavigation::Point WanderEnemy::stepOrJump(uint64_t delta, Vector3 goal,
    const GM31::GE::Collision::BoundingSphere& ownSphere,
    const std::vector<TransportNavigation::Wall>& walls)
{
    const Vector3 offset = goal - m_srt.pos;
    const float distance = std::hypot(offset.x, offset.z);
    const float step = std::min(distance, movementDistance(delta));
    if (step <= 0 || distance <= WANDER_WAYPOINT_TOLERANCE) return {};
    const TransportNavigation::Point start{ownSphere.center.x, ownSphere.center.z};
    const TransportNavigation::Point direction{offset.x / distance, offset.z / distance};
    const TransportNavigation::Point next{start.x + direction.x * step, start.z + direction.z * step};
    if (TransportNavigation::isClear(start, next, ownSphere.radius, walls))
        return {direction.x * step, direction.z * step};

    // 白線上で最初に着地できる場所を探す。壊せる壁だけ飛び越える。
    const float maximum = std::min(distance, std::max(WANDER_MAX_JUMP_DISTANCE, 0.0f));
    const float stride = std::max(WANDER_LANDING_SEARCH_STEP, 0.1f);
    const float clearance = std::max(WANDER_JUMP_CLEARANCE, 0.0f);
    for (float length = std::min(std::max(stride, step), maximum); length > 0; length = std::min(length + stride, maximum))
    {
        const TransportNavigation::Point landing{start.x + direction.x * length, start.z + direction.z * length};
        if (TransportNavigation::isClear(landing, landing, ownSphere.radius + clearance, walls))
        {
            float wallHeight = 0;
            bool allowed = true;
            for (const auto& wall : walls)
            {
                if (!TransportNavigation::intersects(start, landing, wall, ownSphere.radius)) continue;
                if (!wall.jumpable) { allowed = false; break; }
                wallHeight = std::max(wallHeight, wall.height);
            }
            if (!allowed) return {};
            m_jumpStart = m_srt.pos;
            m_jumpEnd = m_srt.pos + Vector3(direction.x * length, 0, direction.z * length);
            m_jumpPeak = std::max(WANDER_JUMP_HEIGHT, wallHeight + ownSphere.radius + clearance);
            m_jumpElapsed = 0;
            m_jumping = true;
            // 同一フレームで着地しても離陸地点で接続を解除できるよう保持する。
            m_jumpStartPending = true;
            return advanceJump(delta);
        }
        if (length >= maximum) break;
    }
    return {}; // 着地点が確保できないときは、壁の手前で待つ。
}
