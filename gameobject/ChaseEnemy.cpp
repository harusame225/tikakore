#include "ChaseEnemy.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
	// 通常敵に対する大きさ。ここを変えると見た目・当たり判定・経路幅に反映する。
	constexpr float CHASE_ENEMY_SIZE_MULTIPLIER = 1.7f;

	constexpr float CHASE_ENEMY_SPEED_MULTIPLIER = 0.9f;

    constexpr uint64_t LANDING_WARNING_LEAD_MICROSECONDS = 3000000;
    constexpr uint64_t LANDING_WARNING_BLINK_MICROSECONDS = 500000;

    // 壁際で体が届かないフォロワーにも使う範囲攻撃。
    const EnemyAttackSettings CHASE_ENEMY_ATTACK_SETTINGS
    {
        1.5f, // intervalSeconds: 攻撃間隔（秒）。1回につき最も近い1台。
        60.0f, // range: 攻撃半径（XZ平面、車の境界球まで届けば命中）。
        60.0f  // detectionRange: 攻撃を開始する検知半径。
    };

    const ChaseEnemyCycleSettings CHASE_ENEMY_CYCLE_SETTINGS
    {
        { 20, 25, 30 }, // chaseSeconds: 出現ごとに選ぶ追跡時間（秒）
        5000,          // hiddenMinMilliseconds: 消えてから再出現までの最短待機（ミリ秒）
        10000,         // hiddenMaxMilliseconds: 最長待機（ミリ秒）
        800,           // ascendMilliseconds: 飛び去る時間（ミリ秒）
        1000,          // descendMilliseconds: 落下する時間（ミリ秒）
        400.0f         // flightHeight: 飛び去る高さ・落下開始の高さ（地面から）
    };

    uint64_t millisecondsToMicroseconds(uint64_t milliseconds)
    {
        return std::clamp<uint64_t>(milliseconds, 1, 86400000) * 1000;
    }

	// 初期位置（X, Y, Z）。行を増減すると出現数も変わる。Yは地面に合わせる。
	const std::vector<Vector3> CHASE_ENEMY_START_POSITIONS
	{
		Vector3(-300.0f, 0.0f, 450.0f)
	};
}

const ChaseEnemyCycleSettings& ChaseEnemy::getCycleSettings()
{
    return CHASE_ENEMY_CYCLE_SETTINGS;
}

void ChaseEnemy::setRespawnPositions(const std::vector<Vector3>& positions)
{
    // マーク未設定の階では現在の初期位置へ戻る。
    m_respawnPositions = positions.empty() ? std::vector<Vector3>{m_srt.pos} : positions;
}

void ChaseEnemy::beginLandingWarning()
{
    m_hasLandingWarning = true;
    m_landingWarningElapsedMicroseconds = 0;
    m_landingWarningPosition = m_respawnPositions.empty() ? m_srt.pos
        : m_respawnPositions[std::uniform_int_distribution<size_t>(
            0, m_respawnPositions.size() - 1)(m_random)];
}

bool ChaseEnemy::isLandingWarningVisible() const
{
    return m_hasLandingWarning &&
        (m_landingWarningElapsedMicroseconds / LANDING_WARNING_BLINK_MICROSECONDS) % 2 == 0;
}

void ChaseEnemy::enterPhase(Phase phase)
{
    const auto& settings = getCycleSettings();
    m_phase = phase;
    m_walkPhase = m_walkStrength = 0;
    // 上昇・再出現をまたいで攻撃の待ち時間を持ち越さない。
    updateFollowerAttack(0, {}, {}, {});
    m_phaseElapsedMicroseconds = 0;
    m_chaseRoute.reset();
    stopMove();
    switch (phase)
    {
    case Phase::Chasing:
        m_hasLandingWarning = false;
        m_landingWarningElapsedMicroseconds = 0;
        m_flightOffset = 0.0f;
        m_phaseDurationMicroseconds = std::clamp<uint64_t>(settings.chaseSeconds[
            std::uniform_int_distribution<size_t>(0, settings.chaseSeconds.size() - 1)(m_random)], 1, 86400) * 1000000;
        break;
    case Phase::Ascending:
        m_flightOffset = 0.0f;
        m_phaseDurationMicroseconds = millisecondsToMicroseconds(settings.ascendMilliseconds);
        break;
    case Phase::Hidden:
        m_flightOffset = 0.0f;
        m_phaseDurationMicroseconds = std::uniform_int_distribution<uint64_t>(
            millisecondsToMicroseconds(std::min(settings.hiddenMinMilliseconds, settings.hiddenMaxMilliseconds)),
            millisecondsToMicroseconds(std::max(settings.hiddenMinMilliseconds, settings.hiddenMaxMilliseconds)))(m_random);
        if (m_phaseDurationMicroseconds <= LANDING_WARNING_LEAD_MICROSECONDS)
            beginLandingWarning();
        break;
    case Phase::Descending:
        m_appearanceElapsedMicroseconds = 0;
        m_srt.pos = m_landingWarningPosition;
        m_flightOffset = std::max(settings.flightHeight, 0.0f);
        m_phaseDurationMicroseconds = millisecondsToMicroseconds(settings.descendMilliseconds);
        break;
    }
}

void ChaseEnemy::advanceCycle(uint64_t deltaMicroseconds)
{
    if (m_phaseDurationMicroseconds == 0) enterPhase(Phase::Chasing);
    // 端数を次の状態へ渡し、フレームレートで追跡・待機時間を変えない。
    while (deltaMicroseconds > 0)
    {
        uint64_t elapsed = std::min(deltaMicroseconds,
            m_phaseDurationMicroseconds - m_phaseElapsedMicroseconds);
        const uint64_t warningStart = m_phaseDurationMicroseconds -
            std::min(m_phaseDurationMicroseconds, LANDING_WARNING_LEAD_MICROSECONDS);
        if (m_phase == Phase::Hidden && !m_hasLandingWarning)
            elapsed = std::min(elapsed, warningStart - m_phaseElapsedMicroseconds);
        if (m_hasLandingWarning)
            m_landingWarningElapsedMicroseconds += elapsed;
        // 状態をまたぐフレームでも、実際の出現時点から点滅時間を計る。
        m_appearanceElapsedMicroseconds += std::min(elapsed,
            (std::numeric_limits<uint64_t>::max)() - m_appearanceElapsedMicroseconds);
        m_phaseElapsedMicroseconds += elapsed;
        deltaMicroseconds -= elapsed;
        if (m_phase == Phase::Hidden && !m_hasLandingWarning &&
            m_phaseElapsedMicroseconds == warningStart)
            beginLandingWarning();
        const float progress = static_cast<float>(m_phaseElapsedMicroseconds) /
            static_cast<float>(m_phaseDurationMicroseconds);
        const float height = std::max(getCycleSettings().flightHeight, 0.0f);
        if (m_phase == Phase::Ascending) m_flightOffset = height * progress * progress;
        if (m_phase == Phase::Descending) m_flightOffset = height * (1.0f - progress * progress);
        if (m_phaseElapsedMicroseconds == m_phaseDurationMicroseconds)
        {
            switch (m_phase)
            {
            case Phase::Chasing: enterPhase(Phase::Ascending); break;
            case Phase::Ascending: enterPhase(Phase::Hidden); break;
            case Phase::Hidden: enterPhase(Phase::Descending); break;
            case Phase::Descending: enterPhase(Phase::Chasing); break;
            }
        }
    }
}

bool ChaseEnemy::isAppearanceLightDim(uint64_t intervalMicroseconds) const
{
    if (intervalMicroseconds == 0 || !isVisible()) return false;
    const uint64_t step = m_appearanceElapsedMicroseconds / intervalMicroseconds;
    return step < 4 && step % 2 == 0;
}

float ChaseEnemy::getSizeMultiplier()
{
	return CHASE_ENEMY_SIZE_MULTIPLIER;
}

const std::vector<Vector3>& ChaseEnemy::getSpawnPositions()
{
	return CHASE_ENEMY_START_POSITIONS;
}

void ChaseEnemy::init()
{
	enemy::init();
	const float scale = enemy::getSettings().scale * getSizeMultiplier();
	m_srt.scale = Vector3(scale, scale, scale);
	m_chaseRoute.reset();
	stopMove();
	setWallHit(false);
	setWallAvoidSide(0);
	setJumpAvoidEnemy(false);
    m_respawnPositions.clear();
    m_appearanceElapsedMicroseconds = 0;
    m_landingWarningPosition = Vector3(0.0f, 0.0f, 0.0f);
    enterPhase(Phase::Chasing);
}

void ChaseEnemy::update(uint64_t delta)
{
	// 壁・境界球・フォロワー状態が必要なので、WallSceneからchasePlayerを呼ぶ。
	// 基底の旧移動処理を呼ばず、二重移動と壁のすり抜けを防ぐ。
	(void)delta;
}

void ChaseEnemy::chasePlayer(uint64_t delta,
	const GM31::GE::Collision::BoundingSphere& ownSphere,
	const GM31::GE::Collision::BoundingSphere& playerSphere,
	const std::vector<TransportNavigation::Wall>& walls)
{
    if (!canTouchFollowers()) { stopMove(); return; }
    // 視野・距離制限なし。待機車や接続車の位置にかかわらずプレイヤーを追う。
	const auto move = m_chaseRoute.nextMove(
		{ ownSphere.center.x, ownSphere.center.z },
		{ playerSphere.center.x, playerSphere.center.z },
		ownSphere.radius, playerSphere.radius,
		enemy::getChaseMoveDistance(delta) * CHASE_ENEMY_SPEED_MULTIPLIER, walls);
	setMove(Vector3(move.x, 0.0f, move.z));
	m_srt.pos.x += move.x;
	m_srt.pos.z += move.z;
    updateWalk(delta, std::hypot(move.x, move.z));
	if (move.x * move.x + move.z * move.z > 0.00000001f)
	{
		const float frameScale = std::clamp(
			static_cast<float>(delta) / (1000.0f / 60.0f), 0.0f, 4.0f);
		const float turnRate = 1.0f - std::pow(
			1.0f - std::clamp(enemy::getSettings().turnRate, 0.0f, 1.0f), frameScale);
		const float difference = std::remainder(
			std::atan2(-move.x, -move.z) - m_srt.rot.y, PI * 2.0f);
		m_srt.rot.y = std::remainder(m_srt.rot.y + difference * turnRate, PI * 2.0f);
	}
}

void ChaseEnemy::updateWalk(uint64_t delta, float distance)
{
    if (delta == 0) return;
    const float seconds = static_cast<float>(delta) / 1000000.0f;
    const float target = distance > 0.0001f ? 1.0f : 0.0f;
    m_walkStrength += (target - m_walkStrength) * (1.0f - std::exp(-seconds * 18.0f));
    const float modelDistance = distance / std::max(std::abs(m_srt.scale.x), 0.001f);
    m_walkPhase = std::remainder(m_walkPhase + modelDistance * 0.9f, PI * 2.0f);
}

bool ChaseEnemy::touchesFollower(
	const GM31::GE::Collision::BoundingSphere& movingBefore,
	const GM31::GE::Collision::BoundingSphere& movingAfter,
	const GM31::GE::Collision::BoundingSphere& stationary,
	const std::vector<TransportNavigation::Wall>& walls)
{
	const Vector3 move = movingAfter.center - movingBefore.center;
	const Vector3 toTarget = stationary.center - movingBefore.center;
	const float lengthSquared = move.x * move.x + move.y * move.y + move.z * move.z;
	const float rate = lengthSquared > 0.00000001f
		? std::clamp((toTarget.x * move.x + toTarget.y * move.y + toTarget.z * move.z) /
			lengthSquared, 0.0f, 1.0f) : 0.0f;
	const Vector3 nearest = movingBefore.center + move * rate;
	const Vector3 difference = stationary.center - nearest;
	const float radius = std::max(movingBefore.radius, movingAfter.radius) + stationary.radius;
	return difference.x * difference.x + difference.y * difference.y +
		difference.z * difference.z <= radius * radius &&
		TransportNavigation::isClear({ nearest.x, nearest.z },
			{ stationary.center.x, stationary.center.z }, 0.0f, walls);
}

// プレイヤーへの接触ダメージ。フォロワーの攻撃間隔・判定とは独立。
int ChaseEnemy::contactDamage() const
{
    return 4;
}

const EnemyAttackSettings& ChaseEnemy::attackSettings() const
{
    return CHASE_ENEMY_ATTACK_SETTINGS;
}
