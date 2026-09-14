#include <algorithm>
#include <cmath>
#include "renderer.h"
#include "camera.h"
#include "../application.h"

namespace
{
	// 通常視点と見下ろし視点の高さ・角度・ホイール感度はここで調整する。
	// 見下ろし角度は90度に近いほど真上、数値を下げるほど斜めになる。
	const GameplayCameraSettings GAMEPLAY_CAMERA_SETTINGS
	{
		true,	// startTopDown: trueで見下ろし視点から開始（Cキーで切り替え）
		300.0f,	// followDistance: 通常視点のプレイヤー後方距離
		100.0f,	// followHeight: 通常視点の高さ
		0.05f,	// followRotateSpeed: 通常視点が旋回する速さ
		350.0f,	// topDownHeight: 見下ろし視点の高さ
		85.0f,	// topDownInitialAngleDegrees: ゲーム開始時の初期角度
		50.0f,	// topDownMinimumAngleDegrees: 最も斜めにした角度
		85.0f,	// topDownMaximumAngleDegrees: 最も真上に近づけた角度
		5.0f,	// topDownWheelAngleStepDegrees: ホイール1目盛り当たりの角度変化
		40.0f,	// fieldOfViewDegrees: カメラの画角
		1.0f,	// nearPlane: 最も手前の描画距離
		10000.0f	// farPlane: 最も遠い描画距離
	};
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

Vector3 Camera::calculateTopDownOffset(float angleDegrees)
{
	const float height = std::max(
		GAMEPLAY_CAMERA_SETTINGS.topDownHeight,
		1.0f);
	const float angleRadians =
		clampTopDownAngle(angleDegrees) * PI / 180.0f;
	const float horizontalDistance =
		height / std::tan(angleRadians);

	// -Z側へ傾けることで、画面上方向を従来と同じワールド+Zに保つ。
	return Vector3(0.0f, height, -horizontalDistance);
}

void Camera::FollowPlayer(const Vector3& playerPosition, float playerYaw,
	bool topDown, float angleDegrees, bool snap)
{
	if (topDown)
	{
		m_position = playerPosition + calculateTopDownOffset(angleDegrees);
	}
	else
	{
		const float targetRot = playerYaw + PI;
		const Vector3 offset = m_position - playerPosition;
		float currentRot = snap ? targetRot : std::atan2(-offset.x, -offset.z);
		const float angleDiff = std::remainder(targetRot - currentRot, PI * 2.0f);
		currentRot += angleDiff * GAMEPLAY_CAMERA_SETTINGS.followRotateSpeed;
		m_position = playerPosition + Vector3(
			-std::sin(currentRot) * GAMEPLAY_CAMERA_SETTINGS.followDistance,
			GAMEPLAY_CAMERA_SETTINGS.followHeight,
			-std::cos(currentRot) * GAMEPLAY_CAMERA_SETTINGS.followDistance);
	}
	m_lookat = playerPosition;
	m_up = Vector3(0.0f, 1.0f, 0.0f);
	// 開始直後も、移動入力・マウス照準が現在のカメラ行列を使えるようにする。
	Update();
}

void Camera::Init()
{
	FollowPlayer(Vector3(0.0f, 0.0f, 0.0f), 0.0f,
		GAMEPLAY_CAMERA_SETTINGS.startTopDown,
		GAMEPLAY_CAMERA_SETTINGS.topDownInitialAngleDegrees, true);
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
		std::clamp(GAMEPLAY_CAMERA_SETTINGS.fieldOfViewDegrees, 1.0f, 179.0f));
	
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

void Camera::Draw()
{
	Update();
	Renderer::SetViewMatrix(&m_viewmtx);
	Renderer::SetProjectionMatrix(&m_projmtx);
}