#include <algorithm>
#include <cmath>
#include "renderer.h"
#include "camera.h"
#include "../application.h"

namespace
{
	// 画面幅の約0.3%を上限に、0.18秒で減衰する被ダメージ演出。
	constexpr uint64_t DAMAGE_SHAKE_DURATION_MICROSECONDS = 180000;
	constexpr float DAMAGE_SHAKE_CLIP_AMPLITUDE = 0.050f;
	// 通常視点と見下ろし視点の高さ・角度・ホイール感度はここで調整する。
	// 見下ろし角度は90度に近いほど真上、数値を下げるほど斜めになる。
	const GameplayCameraSettings GAMEPLAY_CAMERA_SETTINGS
	{
		true,	// startTopDown: trueで見下ろし視点から開始（Cキーで切り替え）
		300.0f,	// followDistance: 通常視点のプレイヤー後方距離
		130.0f,	// followHeight: 通常視点の高さ
		2.5f,	// followTurnResponse: 移動方向への追従の速さ
		65.0f,	// followMaxTurnDegreesPerSecond: 背面カメラの最大旋回速度（度/秒）
		4.0f,	// followWallClearance: カメラと壁の間に残す余裕
		5.0f,	// followDistanceRecovery: 壁がなくなった後、元の距離に戻る速さ
		280.0f,	// topDownHeight: 見下ろし視点の高さ
		85.0f,	// topDownInitialAngleDegrees: ゲーム開始時の初期角度
		50.0f,	// topDownMinimumAngleDegrees: 最も斜めにした角度
		85.0f,	// topDownMaximumAngleDegrees: 最も真上に近づけた角度
		5.0f,	// topDownWheelAngleStepDegrees: ホイール1目盛り当たりの角度変化
		40.0f,	// fieldOfViewDegrees: カメラの画角
		1.0f,	// nearPlane: 最も手前の描画距離
		10000.0f,	// farPlane: 最も遠い描画距離
        0.90f, // firstPersonEyeHeightRatio: 身長に対する目の高さ
        0.0025f, // firstPersonMouseSensitivity: マウス移動量に対する回転角（ラジアン）
        85.0f, // firstPersonMaxPitchDegrees: 上下を見回せる角度
        65.0f // firstPersonFieldOfViewDegrees: 一人称の画角
	};

	float followBlend(float response, float seconds)
	{
		return 1.0f - std::exp(-std::max(response, 0.0f) * seconds);
	}

	// 注視点からカメラまでの線分を、余裕を持たせた回転付き壁に対して判定する。
	bool clipCameraBoom(const Vector3& origin, const Vector3& offset, const CameraWall& wall,
		float clearance, float& enter, float& leave)
	{
		if (wall.width <= 0.0f || wall.height <= 0.0f || wall.depth <= 0.0f) return false;
		const Vector3 start = origin - wall.center;
		const float c = std::cos(wall.rotationY);
		const float s = std::sin(wall.rotationY);
		enter = 0.0f;
		leave = 1.0f;
		const auto clipAxis = [&](float position, float move, float size)
		{
			const float halfExtent = size * 0.5f + clearance;
			if (std::abs(move) < 0.000001f) return std::abs(position) <= halfExtent;
			float first = (-halfExtent - position) / move;
			float last = (halfExtent - position) / move;
			if (first > last) std::swap(first, last);
			enter = std::max(enter, first);
			leave = std::min(leave, last);
			return enter <= leave;
		};
		return clipAxis(start.x * c - start.z * s, offset.x * c - offset.z * s, wall.width) &&
			clipAxis(start.y, offset.y, wall.height) &&
			clipAxis(start.x * s + start.z * c, offset.x * s + offset.z * c, wall.depth);
	}

	struct CameraBoomRange
	{
		float nearest;
		float farthest;
	};

	CameraBoomRange findCameraBoomRange(const Vector3& origin, const Vector3& offset,
		std::span<const CameraWall> walls, float clearance, float minimumDistance)
	{
		const float length = std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
		const float skin = 0.05f / length;
		float nearest = std::min(minimumDistance / length, 1.0f);
		while (nearest <= 1.0f)
		{
			float farthest = 1.0f;
			float clearAfter = nearest;
			for (const auto& wall : walls)
			{
				float enter{}, leave{};
				if (!clipCameraBoom(origin, offset, wall, clearance, enter, leave) || leave + skin <= nearest)
					continue;
				if (enter - skin <= nearest) clearAfter = std::max(clearAfter, leave + skin);
				else farthest = std::min(farthest, enter - skin);
			}
			// 注視点が壁の余裕に入る場合でも、壁と壁の間の最初の空間まで抜ける。
			if (clearAfter <= nearest) return { nearest, farthest };
			nearest = clearAfter;
		}
		return { 1.0f, 0.0f }; // 線分全体が塞がれている。
	}

}

const GameplayCameraSettings& Camera::getSettings()
{
	return GAMEPLAY_CAMERA_SETTINGS;
}

float Camera::clampTopDownAngle(float angleDegrees)
{
	const float configuredMinimum = std::min(
		GAMEPLAY_CAMERA_SETTINGS.topDownMinimumAngleDegrees,
		GAMEPLAY_CAMERA_SETTINGS.topDownMaximumAngleDegrees);
	const float configuredMaximum = std::max(
		GAMEPLAY_CAMERA_SETTINGS.topDownMinimumAngleDegrees,
		GAMEPLAY_CAMERA_SETTINGS.topDownMaximumAngleDegrees);
	const float minimumAngle = std::clamp(
		configuredMinimum,
		1.0f,
		89.0f);
	const float maximumAngle = std::clamp(
		configuredMaximum,
		minimumAngle,
		89.0f);
	return std::clamp(angleDegrees, minimumAngle, maximumAngle);
}

void Camera::SetFollowHeight(float height)
{
	if (std::isfinite(height)) m_followHeight = std::max(height, 1.0f);
}

void Camera::SetTopDownHeight(float height)
{
	if (std::isfinite(height)) m_topDownHeight = std::max(height, 1.0f);
}

Vector3 Camera::calculateTopDownOffset(float angleDegrees) const
{
	const float height = std::max(m_topDownHeight, 1.0f);
	const float angleRadians =
		clampTopDownAngle(angleDegrees) * PI / 180.0f;
	const float horizontalDistance =
		height / std::tan(angleRadians);

	// -Z側へ傾けることで、画面上方向を従来と同じワールド+Zに保つ。
	return Vector3(0.0f, height, -horizontalDistance);
}

// マップの直線通路は X/Z 軸に沿う。両側の壁の内面間の幅で判定する。
Camera::CorridorAxis Camera::detectCorridor(const Vector3& position, std::span<const CameraWall> walls) const
{
	constexpr float maxWidth = 125.0f;
	const auto passageWidth = [&](Vector3 direction)
	{
		float positive = 2.0f, negative = 2.0f;
		for (const auto& wall : walls)
		{
			float enter{}, leave{};
			if (clipCameraBoom(position, direction, wall, 0.0f, enter, leave))
				positive = std::min(positive, enter);
			if (clipCameraBoom(position, direction * -1.0f, wall, 0.0f, enter, leave))
				negative = std::min(negative, enter);
		}
		return (positive + negative) * maxWidth;
	};
	const bool narrowX = passageWidth({maxWidth, 0, 0}) <= maxWidth;
	const bool narrowZ = passageWidth({0, 0, maxWidth}) <= maxWidth;
	if (narrowX == narrowZ) return CorridorAxis::None;
	return narrowX ? CorridorAxis::Z : CorridorAxis::X;
}

void Camera::updateFollowHeading(const Vector3& position, float seconds, std::span<const CameraWall> walls)
{
	const Vector3 movement = position - m_previousPosition;
	m_previousPosition = position;
	const auto candidate = detectCorridor(position, walls);
	if (candidate != m_candidateCorridor)
	{
		m_candidateCorridor = candidate;
		m_candidateSeconds = 0.0f;
	}
	m_candidateSeconds += seconds;
	if (candidate != m_corridor && m_candidateSeconds >= (candidate == CorridorAxis::None ? 0.35f : 0.18f))
	{
		m_corridor = candidate;
		m_reverseDistance = 0.0f;
		m_motionAnchor = position;
		if (m_corridor != CorridorAxis::None)
		{
			const bool alongX = m_corridor == CorridorAxis::X;
			float travel = alongX ? movement.x : movement.z;
			if (std::abs(travel) < 0.01f)
				travel = alongX ? -std::sin(m_followYaw) : -std::cos(m_followYaw);
			m_targetYaw = alongX ? (travel > 0 ? -PI * 0.5f : PI * 0.5f) : (travel > 0 ? PI : 0.0f);
		}
	}

	if (m_corridor != CorridorAxis::None)
	{
		// 一歩下がったり横を向いたりしても反転せず、実際に引き返した距離で決める。
		const float backward = movement.x * std::sin(m_targetYaw) + movement.z * std::cos(m_targetYaw);
		m_reverseDistance = std::max(0.0f, m_reverseDistance + backward);
		if (m_reverseDistance >= 28.0f)
		{
			m_targetYaw = std::remainder(m_targetYaw + PI, 2.0f * PI);
			m_reverseDistance = 0.0f;
		}
	}
	else
	{
		if (std::hypot(movement.x, movement.z) < 0.001f)
		{
			m_motionAnchor = position;
			m_targetYaw = m_followYaw;
			return;
		}
		const Vector3 travel = position - m_motionAnchor;
		if (std::hypot(travel.x, travel.z) >= 8.0f)
		{
			m_targetYaw = std::atan2(-travel.x, -travel.z);
			m_motionAnchor = position;
		}
	}

	const auto& settings = GAMEPLAY_CAMERA_SETTINGS;
	const float difference = std::remainder(m_targetYaw - m_followYaw, 2.0f * PI);
	const float maximumStep = settings.followMaxTurnDegreesPerSecond * PI / 180.0f * seconds;
	const float step = difference * followBlend(settings.followTurnResponse, seconds);
	m_followYaw = std::remainder(m_followYaw + std::clamp(step, -maximumStep, maximumStep), 2.0f * PI);
}

void Camera::FollowPlayer(const Vector3& playerPosition, float playerYaw,
	bool topDown, float angleDegrees, uint64_t deltaMicroseconds,
	std::span<const CameraWall> walls, bool snap)
{
	m_firstPersonActive = false;
	// ポーズ中は追従更新されないため、揺れの時間も停止する。
	// ステージ開始・再開時は、前のステージの揺れを持ち越さない。
	m_damageShakeRemaining = snap ? 0 :
		m_damageShakeRemaining - std::min(m_damageShakeRemaining, deltaMicroseconds);
	if (topDown)
	{
		m_position = playerPosition + calculateTopDownOffset(angleDegrees);
		m_rearFollowActive = false;
	}
	else
	{
		const auto& settings = GAMEPLAY_CAMERA_SETTINGS;
		// 処理落ちしたフレームでも、カメラだけが一気に回り込まないようにする。
		const float seconds = std::min(static_cast<float>(deltaMicroseconds) * 0.000001f, 0.1f);
		const bool initialize = snap || !m_rearFollowActive;
		m_rearFollowActive = true;
		if (initialize)
		{
			m_followYaw = m_targetYaw = playerYaw;
			m_previousPosition = m_motionAnchor = playerPosition;
			m_corridor = m_candidateCorridor = CorridorAxis::None;
			m_candidateSeconds = m_reverseDistance = m_corridorBlend = 0.0f;
			m_followDistanceFraction = 1.0f;
		}
		else
		{
			updateFollowHeading(playerPosition, seconds, walls);
		}

		const float corridorTarget = m_corridor == CorridorAxis::None ? 0.0f : 1.0f;
		m_corridorBlend += (corridorTarget - m_corridorBlend) * followBlend(4.0f, seconds);

		// 旋回角は位置とは別に保持し、移動や壁の押し出しで変わらないようにする。
		const float distance = std::max(settings.followDistance, 1.0f);
		const Vector3 back(std::sin(m_followYaw), 0.0f, std::cos(m_followYaw));
		const Vector3 offset = back * distance + Vector3(0.0f, m_followHeight + 30.0f * m_corridorBlend, 0.0f);
		const float clearance = std::max(settings.followWallClearance, 0.0f);
		const auto range = findCameraBoomRange(playerPosition, offset, walls, clearance,
			std::max(settings.nearPlane, 0.01f) + 0.05f);
		if (range.nearest <= range.farthest)
		{
			// 壁に当たるとすぐ縮め、空いた方向へは時間をかけて戻す。
			m_followDistanceFraction += (range.farthest - m_followDistanceFraction) *
				followBlend(settings.followDistanceRecovery, seconds);
			m_followDistanceFraction = std::clamp(m_followDistanceFraction, range.nearest, range.farthest);
			m_position = playerPosition + offset * m_followDistanceFraction;
		}
		else
		{
			// 密着して後方に空間がない場合は、壁の上に退避する。
			m_position = playerPosition + back + Vector3(0.0f, std::max(m_followHeight, 1.0f), 0.0f);
			for (const auto& wall : walls)
			{
				if (wall.width > 0.0f && wall.height > 0.0f && wall.depth > 0.0f)
					m_position.y = std::max(m_position.y, wall.center.y + wall.height * 0.5f + clearance + 0.05f);
			}
			m_followDistanceFraction = 0.0f;
		}
	}
	m_lookat = playerPosition;
	m_up = Vector3(0.0f, 1.0f, 0.0f);
	// 開始直後も、移動入力・マウス照準が現在のカメラ行列を使えるようにする。
	Update();
}

void Camera::SetFirstPersonView(bool enabled, float playerYaw)
{
    if (enabled && !m_firstPersonActive)
    {
        m_firstPersonYaw = std::isfinite(playerYaw) ? playerYaw : 0.0f;
        m_firstPersonPitch = 0.0f;
    }
    m_firstPersonActive = enabled;
    m_rearFollowActive = false;
}

void Camera::ApplyFirstPersonLook(float deltaX, float deltaY)
{
    if (!m_firstPersonActive || !std::isfinite(deltaX) || !std::isfinite(deltaY)) return;
    const float sensitivity = std::max(GAMEPLAY_CAMERA_SETTINGS.firstPersonMouseSensitivity, 0.0f);
    m_firstPersonYaw = std::remainder(m_firstPersonYaw + deltaX * sensitivity, 2.0f * PI);
    const float limit = std::clamp(GAMEPLAY_CAMERA_SETTINGS.firstPersonMaxPitchDegrees, 1.0f, 89.0f) * PI / 180.0f;
    m_firstPersonPitch = std::clamp(m_firstPersonPitch - deltaY * sensitivity, -limit, limit);
}

void Camera::FollowFirstPerson(const Vector3& feet, float standingHeight,
    uint64_t deltaMicroseconds, bool snap)
{
    m_damageShakeRemaining = snap ? 0 :
        m_damageShakeRemaining - std::min(m_damageShakeRemaining, deltaMicroseconds);
    m_firstPersonActive = true;
    m_rearFollowActive = false;
    // 水平位置はプレイヤーの当たり判定の中心に置き、壁を越えて前へ出さない。
    const float height = std::max(standingHeight * GAMEPLAY_CAMERA_SETTINGS.firstPersonEyeHeightRatio,
        GAMEPLAY_CAMERA_SETTINGS.nearPlane + 0.1f);
    m_position = feet + Vector3(0.0f, height, 0.0f);
    const float horizontal = std::cos(m_firstPersonPitch);
    const Vector3 forward(-std::sin(m_firstPersonYaw) * horizontal,
        std::sin(m_firstPersonPitch), -std::cos(m_firstPersonYaw) * horizontal);
    m_lookat = m_position + forward * 100.0f;
    m_up = Vector3(0.0f, 1.0f, 0.0f);
    Update();
}

void Camera::StartDamageShake()
{
	// 連続被弾でも強さを加算せず、控えめな揺れを最初から再生する。
	m_damageShakeRemaining = DAMAGE_SHAKE_DURATION_MICROSECONDS;
}

void Camera::Init()
{
	FollowPlayer(Vector3(0.0f, 0.0f, 0.0f), 0.0f,
		GAMEPLAY_CAMERA_SETTINGS.startTopDown,
		GAMEPLAY_CAMERA_SETTINGS.topDownInitialAngleDegrees, 0, {}, true);
}

void Camera::Dispose()
{

}


void Camera::Update()
{
	// ビュー変換後列作成
	m_viewmtx = 
		DirectX::XMMatrixLookAtLH(
			m_position, 
			m_lookat, 
			m_up);				// 左手系にした　20230511 by suzuki.tomoki

	// DIRECTXTKのメソッドは右手系　20230511 by suzuki.tomoki
	// 右手系にすると３角形頂点が反時計回りになるので描画されなくなるので注意
	// このコードは確認テストのために残す
	//	m_ViewMatrix = m_ViewMatrix.CreateLookAt(m_Position, m_Target, up);					


	//プロジェクション行列の生成
	const float fieldOfView = DirectX::XMConvertToRadians(
		std::clamp(m_firstPersonActive ? GAMEPLAY_CAMERA_SETTINGS.firstPersonFieldOfViewDegrees :
            GAMEPLAY_CAMERA_SETTINGS.fieldOfViewDegrees, 1.0f, 179.0f));
	
	const float aspectRatio = static_cast<float>(Application::GetWidth()) /
		std::max(static_cast<float>(Application::GetHeight()), 1.0f); // アスペクト比
	const float nearPlane = std::max(GAMEPLAY_CAMERA_SETTINGS.nearPlane, 0.001f);
	const float farPlane = std::max(GAMEPLAY_CAMERA_SETTINGS.farPlane, nearPlane + 1.0f);

	//プロジェクション行列の生成
	m_projmtx =
		DirectX::XMMatrixPerspectiveFovLH(
			fieldOfView, 
			aspectRatio, 
			nearPlane, 
			farPlane);	// 左手系にした　20230511 by suzuki.tomoki

	// DIRECTXTKのメソッドは右手系　20230511 by suzuki.tomoki
	// 右手系にすると３角形頂点が反時計回りになるので描画されなくなるので注意
	// このコードは確認テストのために残す
//	projectionMatrix = DirectX::SimpleMath::Matrix::CreatePerspectiveFieldOfView(fieldOfView, aspectRatio, nearPlane, farPlane);

}

Matrix4x4 Camera::GetRenderProjMatrix() const
{
	// 描画用の射影行列だけをずらし、壁回避・移動・マウス照準には影響させない。
	Matrix4x4 renderProjection = m_projmtx;
	if (m_damageShakeRemaining > 0)
	{
		const float remaining = static_cast<float>(m_damageShakeRemaining) /
			static_cast<float>(DAMAGE_SHAKE_DURATION_MICROSECONDS);
		const float elapsedSeconds = static_cast<float>(
			DAMAGE_SHAKE_DURATION_MICROSECONDS - m_damageShakeRemaining) * 0.000001f;
		const float amplitude = DAMAGE_SHAKE_CLIP_AMPLITUDE * remaining * remaining;
		const float phase = elapsedSeconds * 32.0f * 2.0f * PI;
		renderProjection._31 += std::sin(phase) * amplitude;
		renderProjection._32 += std::cos(phase * 1.3f) * amplitude * 0.65f;
	}
	return renderProjection;
}

void Camera::Draw()
{
	Update();
	Renderer::SetViewMatrix(&m_viewmtx);
	Matrix4x4 renderProjection = GetRenderProjMatrix();
	Renderer::SetProjectionMatrix(&renderProjection);
}