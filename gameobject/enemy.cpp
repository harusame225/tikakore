#include	<cstdint>
#include	<cmath>
#include	"enemy.h"
#include	"../scene/Wallscene.h"
#include	"../system/transform.h"
#include	"../system/commontypes.h"

namespace
{
	// 敵の扇形視界の大きさはここで調整する。
	constexpr float ENEMY_VISION_RANGE = 100.0f;
	constexpr float ENEMY_VISION_HALF_ANGLE_DEGREES = 45.0f;
}

float enemy::getVisionRange()
{
	return ENEMY_VISION_RANGE;
}

float enemy::getVisionHalfAngleDegrees()
{
	return ENEMY_VISION_HALF_ANGLE_DEGREES;
}

void enemy::init() {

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
	m_srt.rot.y += diffrot * RATE_ROTATE_MODEL;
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
	) * 0.5f;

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
