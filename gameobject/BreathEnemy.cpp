#include "BreathEnemy.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
    // ブレスエネミーの調整値。同じ値にする項目は通常敵を初期値として使う。
    constexpr float BREATH_SIZE_MULTIPLIER = 1.0f; // 通常敵の大きさに掛ける倍率
    constexpr int BREATH_HEALTH = 0; // 0なら通常敵と同じ体力。1以上で個別指定
    constexpr int BREATH_REQUIRED_FOLLOWERS = 7;
    constexpr float BREATH_SPEED_MULTIPLIER = 1.0f;
    constexpr float PATROL_ARRIVAL_DISTANCE = 0.01f;
    const BreathAttackSettings BREATH_ATTACK
    {
        120.0f, // range: 水の到達距離・攻撃を開始する半径
        1.0f,   // windupSeconds: 攻撃へ移行してから水を吐くまでの秒数
        1.2f,   // spraySeconds: 水を吐き続ける秒数
        2.0f,   // cooldownSeconds: 次の攻撃までの休止時間
        160.0f, // particlesPerSecond: 1秒あたりの水粒の量（上限384粒）
        180.0f, // particleSpeed: 水粒の速度（単位/秒）
        2.5f,   // particleRadius: 水粒の大きさ・接触半径
        0.20f,  // spreadRadians: 水流が左右へ広がる角度（片側、ラジアン）
        3.0f,   // followerDeathDelaySeconds: 被水から消滅までの秒数
        2.0f    // emissionHeight: 車体原点（地面）からの発射高さ。小さいほど低く飛ぶ
    };

    float lengthXZ(const Vector3& v) { return std::hypot(v.x, v.z); }
}

const BreathAttackSettings& BreathEnemy::getBreathSettings() { return BREATH_ATTACK; }
uint64_t BreathEnemy::getFollowerDeathDelayMicroseconds()
{
    return static_cast<uint64_t>(std::max(BREATH_ATTACK.followerDeathDelaySeconds, 0.0f) * 1000000.0 + 0.5);
}
const EnemySettings& BreathEnemy::settings() const
{
    static const EnemySettings value = []
    {
        auto result = enemy::getSettings();
        result.scale *= std::max(BREATH_SIZE_MULTIPLIER, 0.0f);
        if (BREATH_HEALTH > 0) result.maxHealth = BREATH_HEALTH;
        result.defeatedCollectibleRequiredFollowerCount = BREATH_REQUIRED_FOLLOWERS;
        return result;
    }();
    return value;
}
const EnemyAttackSettings& BreathEnemy::attackSettings() const
{
    static const EnemyAttackSettings value{BREATH_ATTACK.cooldownSeconds, BREATH_ATTACK.range, BREATH_ATTACK.range};
    return value;
}
float BreathEnemy::visionRange() const
{
    return getBreathSettings().range;
}
float BreathEnemy::movementDistance(uint64_t delta) const
{
    return enemy::getChaseMoveDistance(delta) * std::max(BREATH_SPEED_MULTIPLIER, 0.0f);
}
void BreathEnemy::init()
{
    enemy::init();
    setPatrolDestinations({});
    m_phase = Phase::Seeking;
    m_phaseSeconds = m_emissionRemainder = 0;
    m_direction = Vector3(0, 0, -1);
    m_water = {};
    m_nextWater = 0;
}
void BreathEnemy::setPatrolDestinations(const std::vector<Vector3>& destinations)
{
    m_patrolDestinations = destinations;
    m_patrolRoute.reset();
    m_nextPatrolDestination = 0;
    m_patrolHeadingHome = false;
    m_pursuingFollower = false;
}
void BreathEnemy::onDefeated()
{
    enemy::onDefeated();
    m_water = {};
    m_phase = Phase::Seeking;
    m_phaseSeconds = m_emissionRemainder = 0;
}
int BreathEnemy::selectFollowerTarget(int current, const Vector3& center,
    const std::vector<EnemyFollowerTarget>& followers) const
{
    // プレイヤーを候補へ入れない。発見後は通常敵と同じ解除距離まで追う。
    GM31::GE::Collision::BoundingSphere absentPlayer{};
    absentPlayer.center = center + Vector3(1000000.0f, 0, 1000000.0f);
    return enemy::selectChaseTarget(current >= 0 ? current : -2, center, m_srt.rot.y,
        absentPlayer, followers, visionRange(), chaseReleaseDistance());
}
TransportNavigation::Point BreathEnemy::navigate(uint64_t delta,
    const GM31::GE::Collision::BoundingSphere& ownSphere,
    const GM31::GE::Collision::BoundingSphere* target,
    const std::vector<TransportNavigation::Wall>& walls, EnemyNavigation::ChaseRoute& route)
{
    if (m_phase == Phase::Windup || m_phase == Phase::Spraying)
    {
        stopMove();
        return {};
    }
    if (m_patrolDestinations.empty())
        return enemy::navigate(delta, ownSphere, target, walls, route);
    if (target)
    {
        m_pursuingFollower = true;
        return enemy::navigate(delta, ownSphere, target, walls, route);
    }
    if (m_pursuingFollower)
    {
        m_pursuingFollower = false;
        m_patrolRoute.reset();
        beginReturnHome();
    }
    if (isReturningHome()) return getReturnHomeMove(delta, ownSphere, walls);

    // 矢印を1つ訪れるたび、出現位置を経由して次の矢印へ向かう。
    for (size_t leg = 0; leg < m_patrolDestinations.size() * 2; ++leg)
    {
        const Vector3& goal = m_patrolHeadingHome
            ? homePosition() : m_patrolDestinations[m_nextPatrolDestination];
        const Vector3 offset = goal - m_srt.pos;
        if (lengthXZ(offset) > PATROL_ARRIVAL_DISTANCE)
        {
            const TransportNavigation::Point start{ownSphere.center.x, ownSphere.center.z};
            return m_patrolRoute.nextMove(start, {start.x + offset.x, start.z + offset.z},
                ownSphere.radius, movementDistance(delta), walls);
        }
        if (m_patrolHeadingHome)
            m_nextPatrolDestination = (m_nextPatrolDestination + 1) % m_patrolDestinations.size();
        m_patrolHeadingHome = !m_patrolHeadingHome;
    }
    return {};
}
void BreathEnemy::emitWater(const GM31::GE::Collision::BoundingSphere& ownSphere)
{
    const auto& config = getBreathSettings();
    auto& particle = m_water[m_nextWater];
    m_nextWater = (m_nextWater + 1) % m_water.size();
    const float spread = std::max(config.spreadRadians, 0.0f);
    const float angle = std::atan2(m_direction.z, m_direction.x) +
        std::uniform_real_distribution<float>(-spread, spread)(m_waterRandom);
    const float speed = std::max(config.particleSpeed, 0.0f);
    // 車体前方の低い位置から水平に噴射。接触判定も同じ水粒の移動線分を使う。
    particle.position = ownSphere.center + m_direction * ownSphere.radius;
    particle.position.y = m_srt.pos.y + std::max(config.emissionHeight, 0.0f);
    particle.velocity = Vector3(std::cos(angle) * speed, 0.0f, std::sin(angle) * speed);
    particle.life = speed > 0 ? std::max(config.range - ownSphere.radius, 0.0f) / speed : 0;
    particle.initialLife = particle.life;
    particle.active = particle.life > 0;
}
void BreathEnemy::advanceWater(float seconds, const std::vector<EnemyFollowerTarget>& followers,
    const std::vector<TransportNavigation::Wall>& walls, std::vector<int>& hit)
{
    using namespace TransportNavigation;
    const float radius = std::max(getBreathSettings().particleRadius, 0.0f);
    for (auto& p : m_water)
    {
        if (!p.active) continue;
        const float travel = std::min(seconds, p.life);
        const Vector3 next = p.position + p.velocity * travel;
        const Point from{p.position.x, p.position.z}, to{next.x, next.z};
        // 壁に当たる最初の位置までに限定し、壁の奥の車には当てない。
        float fraction = 1.0f;
        for (const auto& wall : walls)
        {
            if (!intersects(from, to, wall, radius)) continue;
            float low = 0, high = 1;
            for (int i=0;i<18;++i)
            {
                const float mid=(low+high)*.5f;
                const Point end{from.x+(to.x-from.x)*mid,from.z+(to.z-from.z)*mid};
                if (intersects(from,end,wall,radius)) high=mid; else low=mid;
            }
            fraction=std::min(fraction,low);
        }
        const Point end{from.x+(to.x-from.x)*fraction,from.z+(to.z-from.z)*fraction};
        const float dx=end.x-from.x, dy=(next.y-p.position.y)*fraction, dz=end.z-from.z;
        const float distanceSquared=dx*dx+dy*dy+dz*dz;
        for (const auto& target : followers)
        {
            const auto& sphere=target.sphere;
            const float t=distanceSquared>0 ? std::clamp(((sphere.center.x-from.x)*dx+
                (sphere.center.z-from.z)*dz+(sphere.center.y-p.position.y)*dy)/distanceSquared,0.0f,1.0f) : 0;
            const float x=from.x+dx*t-sphere.center.x, z=from.z+dz*t-sphere.center.z;
            const float y=p.position.y+dy*t-sphere.center.y;
            const float touch=radius+sphere.radius;
            if (x*x+y*y+z*z>touch*touch ||
                !isClear(from,{sphere.center.x,sphere.center.z},0.0f,walls)) continue;
            if (std::find(hit.begin(),hit.end(),target.index)==hit.end()) hit.push_back(target.index);
        }
        p.position = p.position + p.velocity * (travel * fraction);
        p.life -= seconds;
        if (p.life<=0 || fraction<1) p.active=false;
    }
}
std::vector<int> BreathEnemy::updateBreath(uint64_t delta,
    const GM31::GE::Collision::BoundingSphere& ownSphere,
    const std::vector<EnemyFollowerTarget>& followers,
    const std::vector<TransportNavigation::Wall>& walls, int preferredFollower)
{
    std::vector<int> hit;
    const auto& config=getBreathSettings();
    if (m_phase==Phase::Seeking && !isReturningHome())
    {
        const EnemyFollowerTarget* nearest=nullptr;
        float best=std::numeric_limits<float>::max();
        for (const auto& target:followers)
        {
            if (preferredFollower >= 0 && target.index != preferredFollower) continue;
            const auto offset=target.sphere.center-ownSphere.center;
            const float distance=lengthXZ(offset);
            if (distance>config.range+target.sphere.radius || distance>=best ||
                !TransportNavigation::isClear({ownSphere.center.x,ownSphere.center.z},
                    {target.sphere.center.x,target.sphere.center.z},0,walls)) continue;
            if (preferredFollower < 0 && !EnemyNavigation::touchesVision(
                {ownSphere.center.x, ownSphere.center.z}, m_srt.rot.y, visionRange(),
                {target.sphere.center.x, target.sphere.center.z}, target.sphere.radius)) continue;
            best=distance;nearest=&target;
        }
        if (nearest)
        {
            const auto offset=nearest->sphere.center-ownSphere.center;
            const float length=lengthXZ(offset);
            // 高低差は狙いに含めず、近距離でも車体前方へ水平に噴射する。
            m_direction=length>.0001f ? Vector3(offset.x/length,0.0f,offset.z/length) : Vector3(0,0,-1);
            m_srt.rot.y=std::atan2(-m_direction.x,-m_direction.z);
            m_phase=Phase::Windup;m_phaseSeconds=0;
            // このフレームで攻撃へ移行。移行前の経過時間は待機1秒へ加えない。
            advanceWater(static_cast<float>(delta)/1000000.0f,followers,walls,hit);
            return hit;
        }
    }
    // 大きいdeltaでもフェーズ境界と水粒の発生時刻を守る。通常は1〜2ステップ。
    double remaining=static_cast<double>(delta)/1000000.0;
    while (remaining>0)
    {
        double duration=0;
        if(m_phase==Phase::Windup) duration=std::max(config.windupSeconds,0.0f);
        else if(m_phase==Phase::Spraying) duration=std::max(config.spraySeconds,0.0f);
        else if(m_phase==Phase::Cooldown) duration=std::max(config.cooldownSeconds,0.0f);
        else { advanceWater(static_cast<float>(remaining),followers,walls,hit);break; }
        // float設定値の誤差で1.2秒が1.200000047秒にならないよう、ゲームの単位へ丸める。
        duration=std::round(duration*1000000.0)/1000000.0;
        const double until=std::max(duration-m_phaseSeconds,0.0);
        // 60Hz以下の刻みで噴射を分配し、低FPSでも列状の粒を作る。
        const double step=std::min({remaining,until,1.0/60.0});
        if(m_phase==Phase::Spraying && step>0)
        {
            m_emissionRemainder+=step*std::clamp(config.particlesPerSecond,0.0f,10000.0f);
            const int count=static_cast<int>(m_emissionRemainder);
            m_emissionRemainder-=count;
            for(int i=0;i<count;++i) emitWater(ownSphere);
        }
        advanceWater(static_cast<float>(step),followers,walls,hit);
        remaining-=step;m_phaseSeconds+=step;
        if(m_phaseSeconds+1e-9>=duration)
        {
            m_phaseSeconds=0;
            if(m_phase==Phase::Windup) {m_phase=Phase::Spraying;m_emissionRemainder=0;}
            else if(m_phase==Phase::Spraying) m_phase=Phase::Cooldown;
            else {m_phase=Phase::Seeking;break;}
        }
    }
    return hit;
}
