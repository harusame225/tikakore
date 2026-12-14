#include "WanderEnemy.h"
#include <algorithm>
#include <cmath>

namespace
{
    // WanderEnemyの調整値。通常敵の変更にも追従する倍率は1で同じ値になる。
    constexpr int WANDER_HEALTH = 15;
    constexpr int WANDER_REQUIRED_FOLLOWERS = 3;
    constexpr float WANDER_SPEED_MULTIPLIER = 1.0f;
    constexpr float WANDER_SIZE_MULTIPLIER = 0.8f;
    constexpr float WANDER_VISION_MULTIPLIER = 0.8f;
    constexpr float WANDER_CHASE_RELEASE_DISTANCE = 200.0f;
    constexpr uint64_t WANDER_ATTACK_SPIN_DURATION_US = 350000; // 1回転に0.35秒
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

    // 固定壁を避ける可視グラフ。破壊壁は辺を遮らないが、経由地点には選ばない。
    // 固定壁の角が破壊壁に埋まる配置でも、安全な着地点を結んで帰還できる。
    std::vector<TransportNavigation::Point> planHomePath(
        TransportNavigation::Point start, TransportNavigation::Point home, float radius,
        const std::vector<TransportNavigation::Wall>& walls)
    {
        using namespace TransportNavigation;
        std::vector<Wall> fixedWalls;
        for (const auto& wall : walls)
            if (!wall.jumpable) fixedWalls.push_back(wall);
        if (!isClear(start, start, radius, walls) || !isClear(home, home, radius, walls)) return {};
        if (isClear(start, home, radius, fixedWalls)) return {home};
        std::vector<Point> points{start, home};
        const float margin = radius + std::max(WANDER_JUMP_CLEARANCE, 0.0f) + WANDER_WAYPOINT_TOLERANCE;
        for (const auto& wall : walls)
        {
            const float halfWidth = std::abs(wall.width) * 0.5f + margin;
            const float halfDepth = std::abs(wall.depth) * 0.5f + margin;
            // 壁の両端に加え、外周・固定壁に挟まれた破壊壁を越える入口と出口も候補にする。
            const Point localPoints[] = {{-halfWidth,-halfDepth},{-halfWidth,halfDepth},
                {halfWidth,-halfDepth},{halfWidth,halfDepth},
                {-halfWidth,0},{halfWidth,0},{0,-halfDepth},{0,halfDepth}};
            for (const Point local : localPoints)
            {
                const Point point = toWorld(local, wall);
                if (isClear(point, point, margin - WANDER_WAYPOINT_TOLERANCE, walls)) points.push_back(point);
            }
        }
        const size_t count = points.size();
        std::vector<float> costs(count, std::numeric_limits<float>::max());
        std::vector<size_t> previous(count, count);
        std::vector<bool> visited(count, false);
        costs[0] = 0;
        for (size_t iteration = 0; iteration < count; ++iteration)
        {
            size_t current = count;
            for (size_t i = 0; i < count; ++i)
                if (!visited[i] && costs[i] < std::numeric_limits<float>::max() &&
                    (current == count || costs[i] < costs[current])) current = i;
            if (current == count) return {};
            if (current == 1) break;
            visited[current] = true;
            for (size_t next = 0; next < count; ++next)
            {
                const float cost = costs[current] + distance(points[current], points[next]);
                if (!visited[next] && cost < costs[next] && isClear(points[current], points[next], radius, fixedWalls))
                {
                    costs[next] = cost;
                    previous[next] = current;
                }
            }
        }
        std::vector<Point> path;
        for (size_t i = 1; i != 0; i = previous[i])
        {
            if (i >= count) return {};
            path.push_back(points[i]);
        }
        std::reverse(path.begin(), path.end());
        return path;
    }

    // 各列の先頭が赤い六角形の初期位置。末尾から先頭へ戻る閉じた巡回路。
    // 地下5階: map_5.webp。2体が同じ白線を別の位置から一周する。
    const std::vector<std::vector<Vector3>> FLOOR5_ROUTES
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
    // 地下6階: map_6.webp。この画像は上側が+Z。
    const std::vector<std::vector<Vector3>> FLOOR6_ROUTES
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
    if (floor == 5) return FLOOR5_ROUTES;
    if (floor == 6) return FLOOR6_ROUTES;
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

uint64_t WanderEnemy::attackSpinDurationMicroseconds() const
{
    return WANDER_ATTACK_SPIN_DURATION_US;
}

void WanderEnemy::init()
{
    enemy::init();
    const float scale = settings().scale;
    m_srt.scale = Vector3(scale, scale, scale);
    m_patrolPoints.clear();
    m_nextPoint = 1;
    m_homePath.clear();
    m_homeWalls.clear();
    m_homePathPlanned = false;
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

float WanderEnemy::jumpPhase() const
{
    return m_jumping ? static_cast<float>(m_jumpElapsed / std::max(WANDER_JUMP_SECONDS, 0.01f)) : 0.0f;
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
    enemy::onDefeated();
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
    (void)chaseRoute; // 帰還経路は巡回・追跡用と分けて保持する。
    if (target) m_wasChasing = true;
    else if (m_wasChasing)
    {
        m_wasChasing = false;
        m_nextPoint = m_patrolPoints.size() > 1 ? 1 : 0;
        beginReturnHome();
        m_homePathPlanned = false;
    }
    if (m_jumping) return advanceJump(delta);
    if (isReturningHome())
    {
        const Vector3 offset = homePosition() - m_srt.pos;
        if (std::hypot(offset.x, offset.z) <= WANDER_WAYPOINT_TOLERANCE)
        {
            finishReturnHome();
            m_homePath.clear();
            m_homePathPlanned = false;
            return {offset.x, offset.z};
        }
        const TransportNavigation::Point start{ownSphere.center.x, ownSphere.center.z};
        const TransportNavigation::Point home{homePosition().x, homePosition().z};
        if (!m_homePathPlanned || walls != m_homeWalls)
        {
            m_homePath = planHomePath(start, home, ownSphere.radius, walls);
            m_homeWalls = walls;
            m_homePathPlanned = true;
        }
        while (!m_homePath.empty() &&
            TransportNavigation::distance(start, m_homePath.front()) <= WANDER_WAYPOINT_TOLERANCE)
            m_homePath.erase(m_homePath.begin());
        if (m_homePath.empty()) return {};
        const auto waypoint = m_homePath.front();
        const auto move = stepOrJump(delta, {waypoint.x, m_srt.pos.y, waypoint.z}, ownSphere, walls);
        if (move.x != 0 || move.z != 0 || m_jumping || movementDistance(delta) <= 0) return move;

        // 曲がり角が破壊壁の中など、安全な着地点がない区間だけ地上経路へ切り替える。
        m_homePath = TransportNavigation::Route::plan(start, home, ownSphere.radius, walls);
        if (m_homePath.empty()) m_homePathPlanned = false;
        return {};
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

// プレイヤーへの接触ダメージ。フォロワーの攻撃間隔・判定とは独立。
int WanderEnemy::contactDamage() const
{
    return 1;
}

