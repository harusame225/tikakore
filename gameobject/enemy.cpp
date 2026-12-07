#include	<cstdint>
#include	<cmath>
#include <algorithm>
#include <limits>
#include "../system/EnemyNavigation.h"
#include	"enemy.h"
#include	"../scene/Wallscene.h"
#include	"../system/transform.h"
#include	"../system/commontypes.h"

namespace
{
	// 全敵共通: 倒してから運搬可能になるまでの秒数。0.0fで即時に運搬可能。
	constexpr float ENEMY_DEFEAT_TRANSPORT_DELAY_SECONDS = 1.0f;

	// 扇形視界の半径。表示とプレイヤー・フォロワーの発見判定が同じ数値を使う。
	constexpr float ENEMY_VISION_RANGE = 80.0f;
	constexpr uint64_t ENEMY_IDLE_SCAN_MOVE_US = 8000000;
	constexpr uint64_t ENEMY_IDLE_SCAN_PAUSE_US = 1000000;

	// 通常敵の追跡解除距離。対象との中心間距離（XZ）がこの値を超えると帰還する。
	constexpr float ENEMY_CHASE_RELEASE_DISTANCE = 200.0f;

    // コガネムシが頭を持ち上げ、噛みつき、咀嚼して戻るまでの時間。
    constexpr uint64_t ENEMY_FEEDING_DURATION_US = 650000;

	// 通常敵だけの攻撃設定。3項目をそれぞれ変更できる。
	const EnemyAttackSettings ENEMY_ATTACK_SETTINGS
	{
		1.5f,                         // intervalSeconds: 攻撃間隔（秒）
		ENEMY_VISION_RANGE * 0.4f,     // range: 攻撃が届く半径（現在40）
		ENEMY_VISION_RANGE * 0.4f      // detectionRange: 攻撃を開始する検知半径（現在40）
	};

	// 敵の速度・大きさ・体力・運搬・表示の設定。
	const EnemySettings ENEMY_SETTINGS
	{
		0.7f,	// movePerFrame: 60fps時の基準移動量（従来より10％速い）
		0.4f,	// turnRate: 進行方向へ向きを合わせる速さ（0～1）
		2.0f,	// scale: プレイヤーモデルに対する大きさ
		0.30f,	// chaseSpeedRate: 基準移動量に掛ける追跡速度倍率
		30,		// maxHealth: 最大体力
		1,		// thrownCarDamage: 車の投擲1回で受けるダメージ
		5,		// defeatedCollectibleRequiredFollowerCount: 倒した敵の運搬に必要な台数
		0.35f,	// damageBarDelaySeconds: 減少分を赤く残す時間（秒）
		4.0f,	// damageBarDrainPerSecond: 赤い部分が縮む速さ
		90.0f,	// healthBarWidth: 体力バーの横幅
		8,		// healthBarThickness: 体力バーの太さ
		8.0f,	// healthBarHeightOffset: 敵上端から体力バーまでの高さ
		4,		// healthBarBorderThickness: 背景の太さに加える値
		Color(0.1f, 0.9f, 0.2f, 1.0f),		// healthBarColor: 残り体力の色
		Color(1.0f, 0.1f, 0.1f, 1.0f),		// damageBarColor: 減少分の色
		Color(0.05f, 0.05f, 0.05f, 0.95f),	// healthBarBackgroundColor: 背景の色
		16,		// visionSegments: 視野の円弧の分割数（3以上）
		3,		// visionLineWidth: 視野の線の太さ
		1.5f,	// visionHeightOffset: 視野を地面から浮かせる高さ
		Color(1.0f, 0.45f, 0.0f, 0.9f)	// visionColor: 視野の色
	};

	// 初期位置（X, Y, Z）。行を増減すると敵の数も変わる。Yは地面に合わせる。
	const std::vector<Vector3> ENEMY_START_POSITIONS
	{
		Vector3(-50.0f, 0.0f, -250.0f),
		Vector3(50.0f, 0.0f, -250.0f),
		Vector3(-150.0f, 0.0f, 450.0f)
	};

	// 旧ジャンプ敵用。現在の大型追跡敵には使用しない。
	constexpr float RATE_MOVE_MODEL = 0.2f;
	constexpr float JUMP_INITIAL_VELOCITY = 6.0f;
	constexpr float JUMP_GRAVITY = 0.15f;
}

float enemy::getVisionRange()
{
	return ENEMY_VISION_RANGE;
}

uint64_t enemy::getDefeatTransportDelayMicroseconds()
{
	return static_cast<uint64_t>(
		std::max(ENEMY_DEFEAT_TRANSPORT_DELAY_SECONDS, 0.0f) * 1000000.0 + 0.5);
}

float enemy::getChaseReleaseDistance()
{
	return std::max(ENEMY_CHASE_RELEASE_DISTANCE, 0.0f);
}

void enemy::beginReturnHome()
{
	if (m_returningHome) return;
	m_returningHome = true;
	m_returnRoute.reset();
	m_attackElapsedSeconds = 0.0;
	stopMove();
}

TransportNavigation::Point enemy::getReturnHomeMove(uint64_t delta,
	const GM31::GE::Collision::BoundingSphere& ownSphere,
	const std::vector<TransportNavigation::Wall>& walls)
{
	if (!m_returningHome) return {};
	const Vector3 offset = m_homePosition - m_srt.pos;
	if (offset.x * offset.x + offset.z * offset.z <= 0.00000001f)
	{
		m_returningHome = false;
		m_returnRoute.reset();
		stopMove();
		return {};
	}
	// 球の中心とモデル原点の差を保ち、元の配置位置まで戻る。
	const TransportNavigation::Point start{ownSphere.center.x, ownSphere.center.z};
	return m_returnRoute.nextMove(start, {start.x + offset.x, start.z + offset.z},
		ownSphere.radius, movementDistance(delta), walls);
}

TransportNavigation::Point enemy::navigate(uint64_t delta,
	const GM31::GE::Collision::BoundingSphere& ownSphere,
	const GM31::GE::Collision::BoundingSphere* target,
	const std::vector<TransportNavigation::Wall>& walls,
	EnemyNavigation::ChaseRoute& chaseRoute)
{
	if (target)
		return chaseRoute.nextMove({ownSphere.center.x, ownSphere.center.z},
			{target->center.x, target->center.z}, ownSphere.radius, target->radius,
			movementDistance(delta), walls);
	beginReturnHome();
	return getReturnHomeMove(delta, ownSphere, walls);
}

const EnemySettings& enemy::getSettings()
{
	return ENEMY_SETTINGS;
}

const EnemyAttackSettings& enemy::getAttackSettings()
{
	return ENEMY_ATTACK_SETTINGS;
}

float enemy::updateIdleScan(uint64_t deltaMicroseconds, float yaw, bool idle)
{
	if (!idle)
	{
		m_idleScanElapsedMicroseconds = 0;
		return yaw;
	}
	if (m_idleScanElapsedMicroseconds == 0) m_idleScanCenter = yaw;
	constexpr uint64_t cycle = ENEMY_IDLE_SCAN_MOVE_US + 2 * ENEMY_IDLE_SCAN_PAUSE_US;
	m_idleScanElapsedMicroseconds = (m_idleScanElapsedMicroseconds +
		deltaMicroseconds % cycle) % cycle;

	// 正弦波の両端で回転の時間だけを止め、待機の前後で元の回転速度を保つ。
	constexpr uint64_t firstTurn = ENEMY_IDLE_SCAN_MOVE_US / 4;
	constexpr uint64_t secondTurn = ENEMY_IDLE_SCAN_MOVE_US * 3 / 4 + ENEMY_IDLE_SCAN_PAUSE_US;
	const auto pausedTime = [&](uint64_t turn)
	{
		return std::clamp(m_idleScanElapsedMicroseconds, turn, turn + ENEMY_IDLE_SCAN_PAUSE_US) - turn;
	};
	const uint64_t movingTime = m_idleScanElapsedMicroseconds - pausedTime(firstTurn) - pausedTime(secondTurn);
	const float phase = 2.0f * PI * static_cast<float>(movingTime) / ENEMY_IDLE_SCAN_MOVE_US;
	const float sweep = PI - EnemyNavigation::VISION_HALF_ANGLE;
	return std::remainder(m_idleScanCenter + sweep * std::sin(phase), 2.0f * PI);
}

int enemy::selectChaseTarget(int currentTarget, const Vector3& center, float yaw,
	const GM31::GE::Collision::BoundingSphere& playerSphere,
	const std::vector<EnemyFollowerTarget>& followers, float vision, float releaseDistance)
{
	int nearest = -2;
	bool currentFollowerExists = false;
	float nearestDistanceSquared = std::numeric_limits<float>::max();
	releaseDistance = std::max(releaseDistance, 0.0f);
	for (const auto& follower : followers)
	{
		const Vector3 offset = follower.sphere.center - center;
		const float distanceSquared = offset.x * offset.x + offset.z * offset.z;
		if (distanceSquared > releaseDistance * releaseDistance) continue;
		// 視野内の最寄りを毎回選び直し、消去後も次の車へ切り替える。
		if (follower.index == currentTarget) currentFollowerExists = true;
		if (!EnemyNavigation::touchesVision({ center.x, center.z }, yaw, vision,
			{ follower.sphere.center.x, follower.sphere.center.z }, follower.sphere.radius)) continue;
		if (distanceSquared < nearestDistanceSquared)
		{
			nearest = follower.index;
			nearestDistanceSquared = distanceSquared;
		}
	}
	// プレイヤーを追跡中でも、視野にフォロワーが入ればそちらを優先する。
	if (nearest >= 0) return nearest;
	// 視野の外でも、解除距離内にいる発見済みの車なら追跡を継続する。
	if (currentFollowerExists) return currentTarget;
	const Vector3 toPlayer = playerSphere.center - center;
	if (toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z <= releaseDistance * releaseDistance &&
		(currentTarget == -1 || EnemyNavigation::touchesVision(
			{ center.x, center.z }, yaw, vision,
			{ playerSphere.center.x, playerSphere.center.z }, playerSphere.radius))) return -1;
	return -2;
}

uint64_t enemy::attackSpinDurationMicroseconds() const
{
    return ENEMY_FEEDING_DURATION_US;
}

void enemy::updateAttackAnimation(uint64_t deltaMicroseconds)
{
    if (!isAttackSpinning()) return;
    m_attackSpinElapsed += std::min(deltaMicroseconds, m_attackSpinDuration - m_attackSpinElapsed);
    if (m_attackSpinElapsed == m_attackSpinDuration)
        m_attackSpinDuration = m_attackSpinElapsed = 0;
}

float enemy::attackSpinAngle() const
{
    if (!isAttackSpinning() || usesFeedingAttack()) return 0.0f;
    return PI * 2.0f * static_cast<float>(m_attackSpinElapsed) /
        static_cast<float>(m_attackSpinDuration);
}

float enemy::attackHeadPitch() const
{
    if (!isAttackSpinning() || !usesFeedingAttack()) return 0.0f;
    const float progress = static_cast<float>(m_attackSpinElapsed) /
        static_cast<float>(m_attackSpinDuration);
    // 正の角度で頭を上げ、負の角度で口元を下げる。単位はラジアン。
    // 大きく噛みついた後は、小さな上下動を2回繰り返して捕食を表す。
    constexpr float keys[][2] = {
        {0.00f, 0.00f}, {0.12f, 0.18f}, {0.32f, -0.40f}, {0.50f, -0.20f},
        {0.64f, -0.34f}, {0.78f, -0.18f}, {0.88f, -0.30f}, {1.00f, 0.00f}
    };
    for (std::size_t i = 1; i < sizeof(keys) / sizeof(keys[0]); ++i)
    {
        if (progress > keys[i][0]) continue;
        const float t = std::clamp((progress - keys[i - 1][0]) /
            (keys[i][0] - keys[i - 1][0]), 0.0f, 1.0f);
        const float blend = t * t * (3.0f - 2.0f * t);
        return keys[i - 1][1] + (keys[i][1] - keys[i - 1][1]) * blend;
    }
    return 0.0f;
}

int enemy::updateFollowerAttack(uint64_t deltaMicroseconds, const Vector3& center,
	const std::vector<EnemyFollowerTarget>& followers,
	const std::vector<TransportNavigation::Wall>& walls)
{
	if (m_returningHome || isAirborne()) { m_attackElapsedSeconds = 0.0; return -1; }
	const auto& settings = attackSettings();
	bool detected = false;
	int victim = -1;
	float nearestDistanceSquared = std::numeric_limits<float>::max();
	for (const auto& follower : followers)
	{
		const TransportNavigation::Point target{ follower.sphere.center.x, follower.sphere.center.z };
		// 固定壁・壊れる前の壁を挟んだ車には攻撃しない。
		if (!TransportNavigation::isClear({ center.x, center.z }, target, 0.0f, walls)) continue;
		detected = detected || EnemyNavigation::touchesRadius(
			{ center.x, center.z }, settings.detectionRange, target, follower.sphere.radius);
		if (!EnemyNavigation::touchesRadius(
			{ center.x, center.z }, settings.range, target, follower.sphere.radius)) continue;
		const Vector3 offset = follower.sphere.center - center;
		const float distanceSquared = offset.x * offset.x + offset.z * offset.z;
		if (distanceSquared < nearestDistanceSquared)
		{
			victim = follower.index;
			nearestDistanceSquared = distanceSquared;
		}
	}
	if (!detected)
	{
		m_attackElapsedSeconds = 0.0;
		return -1;
	}
	m_attackElapsedSeconds += static_cast<double>(deltaMicroseconds) / 1000000.0;
	if (m_attackElapsedSeconds + 1.0e-9 < std::max(settings.intervalSeconds, 0.0f)) return -1;
	// 大きなdeltaでも連続消去をせず、次の攻撃まで改めて間隔を空ける。
	m_attackElapsedSeconds = 0.0;
    // 命中した台数ではなく、攻撃判定を出した瞬間に1回だけモーションを開始する。
    m_attackSpinDuration = attackSpinDurationMicroseconds();
    m_attackSpinElapsed = 0;
	return victim;
}

float enemy::getChaseMoveDistance(uint64_t delta)
{
	const float frameScale = std::clamp(
		static_cast<float>(delta) / (1000.0f / 60.0f), 0.0f, 4.0f);
	return ENEMY_SETTINGS.movePerFrame * ENEMY_SETTINGS.chaseSpeedRate * frameScale;
}

const std::vector<Vector3>& enemy::getSpawnPositions()
{
	return ENEMY_START_POSITIONS;
}

void enemy::init() {
    m_insectGait.reset();
    m_attackSpinDuration = m_attackSpinElapsed = 0;
	m_idleScanElapsedMicroseconds = 0;
	m_returningHome = false;
	m_returnRoute.reset();
	m_homePosition = Vector3(0, 0, 0);
	m_attackElapsedSeconds = 0.0;

	m_srt.pos = Vector3(0, 0, 0);
	m_srt.scale = Vector3(1.0f, 1.0f, 1.0f);
	m_srt.rot = Vector3(0, 0, 0);
	m_isJumping = false;
	m_verticalVelocity = 0.0f;
}

void enemy::update(uint64_t dt) {

	WallScene* nowscene = (WallScene*)m_ownerscene;

	SRT psrt = nowscene->getplayer()->getSRT();

	float diffz = psrt.pos.z - m_srt.pos.z;
	float diffx = psrt.pos.x - m_srt.pos.x;

	m_destrot.y = std::atan2(-diffx, -diffz);

	// 目標角度と現在角度との差を求める
	float diffrot = m_destrot.y - m_srt.rot.y;
	if (diffrot > PI)
	{
		diffrot -= PI * 2.0f;
	}
	if (diffrot < -PI)
	{
		diffrot += PI * 2.0f;
	}

	// 回転割合を使って滑らかに回転する
	m_srt.rot.y += diffrot * ENEMY_SETTINGS.turnRate;
	if (m_srt.rot.y > PI)
	{
		m_srt.rot.y -= PI * 2.0f;
	}
	if (m_srt.rot.y < -PI)
	{
		m_srt.rot.y += PI * 2.0f;
	}

	m_move = Vector3(
		-std::sinf(m_srt.rot.y),
		0,
		-std::cosf(m_srt.rot.y)
	) * ENEMY_SETTINGS.movePerFrame;

	// 位置を移動する
	m_srt.pos += m_move;

	// 移動量に減衰をかける
	m_move += -m_move * RATE_MOVE_MODEL;
}

bool enemy::startWallJump() {

	if (!m_jumpAvoidEnemy || m_isJumping)
	{
		return false;
	}

	m_isJumping = true;
	m_verticalVelocity = JUMP_INITIAL_VELOCITY;
	return true;
}

void enemy::updateJump(float groundHeight) {

	if (!m_isJumping)
	{
		// 通常の敵は地形の高さに追従する
		m_srt.pos.y = groundHeight;
		return;
	}

	// ジャンプ中はY座標を上昇速度と重力で更新する
	m_srt.pos.y += m_verticalVelocity;
	m_verticalVelocity -= JUMP_GRAVITY;

	// 下降中に地面へ到達したら着地する
	if (m_verticalVelocity <= 0.0f && m_srt.pos.y <= groundHeight)
	{
		m_srt.pos.y = groundHeight;
		m_verticalVelocity = 0.0f;
		m_isJumping = false;
	}
}

void enemy::draw(uint64_t dt) {

	// 平行移動
	Matrix4x4 tmtx;
	tmtx = Matrix4x4::CreateTranslation(
		m_srt.pos.x,
		m_srt.pos.y,
		0
	);

	// Z軸回転
	Matrix4x4 rmtx;
	rmtx = Matrix4x4::CreateRotationZ(m_srt.rot.z);

	// ピボット位置の調整
	Matrix4x4 pivotmtx1;
	Matrix4x4 pivotmtx2;
	pivotmtx1 = Matrix4x4::CreateTranslation(
		-m_srt.pivot.x,
		-m_srt.pivot.y,
		0
	);
	pivotmtx2 = Matrix4x4::CreateTranslation(
		m_srt.pivot.x,
		m_srt.pivot.y,
		0
	);

	// 拡大縮小
	Matrix4x4 smtx;
	smtx = Matrix4x4::CreateScale(
		m_srt.scale.x,
		m_srt.scale.y,
		m_srt.scale.z
	);

	// 行列を合成する
	Matrix4x4 mtx =
		smtx *
		pivotmtx1 *
		rmtx *
		pivotmtx2 *
		tmtx;
}

void enemy::dispose() {

}

// プレイヤーへの接触ダメージ。フォロワーの攻撃間隔・判定とは独立。
int enemy::contactDamage() const
{
    return 2;
}

