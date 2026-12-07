#include	<cstdint>
#include	<cmath>
#include <algorithm>
#include	<dinput.h>
#include	"player.h"	
#include	"../scene/WallScene.h"	
#include	"../system/commontypes.h"
#include	"../system/Inputmanager.h"	
#include "../system/imgui/imgui.h"
#include "..\system\camera.h"

namespace
{
	// プレイヤーを中心とした赤い投擲可能範囲の半径。
	constexpr float THROW_SELECTION_RADIUS = 70.0f;

    // 水を浴びて逃走する車の通常追従速度に対する倍率。
    constexpr float FOLLOWER_ESCAPE_SPEED_MULTIPLIER = 1.5f;

	// プレイヤーから出る投擲ガイドと、実際に投げる車の設定。
	const PlayerThrowSettings PLAYER_THROW_SETTINGS
	{
		4.5f,	// throwHorizontalSpeed: 大きくするとガイドが長くなり、遠くへ投げられる
		3.5f,	// throwVerticalSpeed: 投げる高さ。滞空時間とガイドの長さにも影響する
		0.25f,	// throwGravity: 投擲中の重力。大きいほど早く落ちる
		1.5f,	// launchOffsetRadiusMultiplier: 投げ始める前方距離（プレイヤー半径の倍率）
		0.75f,	// launchHeightRadiusMultiplier: 投げ始める高さ（プレイヤー半径の倍率）
		3.0f,	// guideHeightOffset: ガイドを地面から浮かせる高さ
		3,		// guideLineWidth: ガイド線の太さ
		5.0f,	// guideMarkerRadius: 着地点マーカーの半径
		Color(1.0f, 0.75f, 0.0f, 0.9f),	// guideLineColor: ガイド線の色
		Color(1.0f, 0.5f, 0.0f, 0.85f),	// guideMarkerColor: 着地点マーカーの色
		0.5f,	// attachedAttackDamageMultiplier: 接続中のダメージ倍率（投擲時の半分）
		0.7f	// attachedAttackIntervalSeconds: 接続した各フォロワーの攻撃間隔（秒）
	};
}

float player::getFollowerEscapeSpeedMultiplier()
{
    return std::max(FOLLOWER_ESCAPE_SPEED_MULTIPLIER, 0.0f);
}

float player::getThrowSelectionRadius()
{
	return THROW_SELECTION_RADIUS;
}

const PlayerThrowSettings& player::getThrowSettings()
{
	return PLAYER_THROW_SETTINGS;
}

const PlayerHealthSettings& player::getHealthSettings()
{
    static const PlayerHealthSettings settings
    {
        10,      // maxHealth: 最大体力
        1000000, // invulnerabilityMicroseconds: 被弾後1秒は連続ダメージを受けない
        50.0f,   // hudRadius: 円形ゲージの半径（ピクセル）
        300.0f,  // hudRightOffset: 画面右端から円の中心まで
        85.0f    // hudBottomOffset: 画面下端から円の中心まで
    };
    return settings;
}

void player::resetHealth()
{
    m_health = std::max(getHealthSettings().maxHealth, 1);
    m_invulnerabilityRemaining = 0;
}

void player::updateHealth(uint64_t deltaMicroseconds)
{
    m_invulnerabilityRemaining -= std::min(m_invulnerabilityRemaining, deltaMicroseconds);
}

bool player::takeContactDamage(int damage)
{
    if (damage <= 0 || isDead() || m_invulnerabilityRemaining > 0) return false;
    m_health -= std::min(m_health, damage);
    m_invulnerabilityRemaining = getHealthSettings().invulnerabilityMicroseconds;
    return true;
}

float player::getHealthRatio() const
{
    return std::clamp(static_cast<float>(m_health) /
        static_cast<float>(std::max(getHealthSettings().maxHealth, 1)), 0.0f, 1.0f);
}

void player::init() {
    m_previousInputX = m_previousInputZ = 0.0f;
    resetHealth();

	m_srt.pos = Vector3(0, 0, 0);
	m_srt.scale = Vector3(1.0f, 1.0f, 1.0f);
	m_srt.rot = Vector3(0, 0, 0);
}

void player::update(uint64_t dt) {

    auto& input = CInputManager::GetInstance();
    const bool useKeyboard = !ImGui::GetIO().WantCaptureKeyboard;
    const bool braking = useKeyboard && input.IsKeyPressed(DIK_SPACE);
    Camera* cam = static_cast<WallScene*>(m_ownerscene)->getcamera();
    const bool firstPerson = cam->IsFirstPerson();
    if (firstPerson) m_srt.rot.y = m_destrot.y = cam->GetFirstPersonYaw();

    // 1. キー入力から移動ベクトル（ローカル）を決定
    float inputX = 0.0f;
    float inputZ = 0.0f;

    if (useKeyboard && input.IsKeyPressed(DIK_W)) inputZ += 1.0f; // 前
    if (useKeyboard && input.IsKeyPressed(DIK_S)) inputZ -= 1.0f; // 後
    if (useKeyboard && input.IsKeyPressed(DIK_A)) inputX -= 1.0f; // 左
    if (useKeyboard && input.IsKeyPressed(DIK_D)) inputX += 1.0f; // 右

    const bool holdDirection = cam->IsRearFollow();
    // 移動入力がある場合のみ処理する
    if (inputX != 0.0f || inputZ != 0.0f) {

        float localRadian = std::atan2(-inputX, -inputZ);

        // 一人称は上下の視線に影響されず、水平な向きを基準に移動する。

        auto viewMatrix = cam->GetViewMatrix();

        float cameraForwardX = viewMatrix._13;
        float cameraForwardZ = viewMatrix._33;

        float cameraRotY = firstPerson ? cam->GetFirstPersonYaw() + PI :
            std::atan2(cameraForwardX, cameraForwardZ);

        float worldRadian = localRadian + cameraRotY;

        // 背面カメラが回り込んでも、押し続けたキーで進む方向を保つ。
        if (holdDirection) {
            if (inputX != m_previousInputX || inputZ != m_previousInputZ)
                m_heldMoveYaw = worldRadian;
            worldRadian = m_heldMoveYaw;
        }

        // 目標角度をセット
        if (!firstPerson) m_destrot.y = worldRadian;
        if (!braking)
        {
            m_move.x -= std::sinf(worldRadian) * VALUE_MOVE_MODEL;
            m_move.z -= std::cosf(worldRadian) * VALUE_MOVE_MODEL;
        }
    }


    m_previousInputX = holdDirection ? inputX : 0.0f;
    m_previousInputZ = holdDirection ? inputZ : 0.0f;

    if (!firstPerson && useKeyboard && input.IsKeyPressed(DIK_RIGHT)) {
        // 左回転
        m_destrot.y = m_srt.rot.y - VALUE_ROTATE_MODEL;
        if (m_destrot.y < -PI) {
            m_destrot.y += PI * 2.0f;
        }
    }

    if (!firstPerson && useKeyboard && input.IsKeyPressed(DIK_LEFT)) {
        // 右回転
        m_destrot.y = m_srt.rot.y + VALUE_ROTATE_MODEL;
        if (m_destrot.y > PI) {
            m_destrot.y -= PI * 2.0f;
        }
    }

    float diffrot = m_destrot.y - m_srt.rot.y;
    if (diffrot > PI) {
        diffrot -= PI * 2.0f;
    }
    if (diffrot < -PI) {
        diffrot += PI * 2.0f;
    }

    m_srt.rot.y += diffrot * RATE_ROTATE_MODEL;
    if (m_srt.rot.y > PI) {
        m_srt.rot.y -= PI * 2.0f;
    }
    if (m_srt.rot.y < -PI) {
        m_srt.rot.y += PI * 2.0f;
    }

    // スペースを押している間
    if (braking)
    {
        m_spaceHoldTime += static_cast<float>(dt) / 1000.0f;

        //// 3秒押し続けたらブースト開始
        //if (!m_isBoosting && m_spaceHoldTime >= 2.0f)
        //{
        //    m_isBoosting = true;
        //    m_boostTime = 0.0f;
        //}

        if (m_isBoosting)
        {
            //// ブースト時間を計測
            //m_boostTime += static_cast<float>(dt) / 1000.0f;

            // プレイヤーの向いている方向へ速度2.0
            m_move.x = -std::sinf(m_srt.rot.y) * 2.0f;
            m_move.z = -std::cosf(m_srt.rot.y) * 2.0f;

            // 1秒経過したら終了
            if (m_boostTime >= 1.0f)
            {
                m_isBoosting = false;
                m_spaceHoldTime = 0.0f;
                m_boostTime = 0.0f;
            }
        }
        else
        {
            // ブースト前はブレーキ
            m_move += -m_move * 0.5f;
        }
    }
    else
    {
        // スペースを離したらリセット
        m_spaceHoldTime = 0.0f;
        m_boostTime = 0.0f;
        m_isBoosting = false;

        // 通常の減速
        m_move += -m_move * RATE_MOVE_MODEL;
    }
    // 最後に移動
    m_srt.pos += m_move;
}

void player::draw(uint64_t dt) {

	// 平行移動
	Matrix4x4 tmtx;
	tmtx = Matrix4x4::CreateTranslation(m_srt.pos.x, m_srt.pos.y, 0);

	// Z軸回転
	Matrix4x4 rmtx;
	rmtx = Matrix4x4::CreateRotationZ(m_srt.rot.z);

	// ピボット処理
	Matrix4x4 pivotmtx1;
	Matrix4x4 pivotmtx2;
	pivotmtx1 = Matrix4x4::CreateTranslation(-m_srt.pivot.x, -m_srt.pivot.y, 0);
	pivotmtx2 = Matrix4x4::CreateTranslation(m_srt.pivot.x, m_srt.pivot.y, 0);

	// 拡大縮小
	Matrix4x4 smtx;
	smtx = Matrix4x4::CreateScale(m_srt.scale.x, m_srt.scale.y, m_srt.scale.z);

	// 行列
	Matrix4x4 mtx = smtx * pivotmtx1 * rmtx * pivotmtx2 * tmtx;

}

void player::dispose() {

}
