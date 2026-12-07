#pragma once

#include <cstdint>
#include <span>

#include	"commontypes.h"
#include	"renderer.h"
#include	"CPolar3D.h"
#include	"../application.h"

// 数値は camera.cpp の GAMEPLAY_CAMERA_SETTINGS で調整する。
struct GameplayCameraSettings
{
	bool startTopDown;
	float followDistance;
	float followHeight;
	float followTurnResponse;
	float followMaxTurnDegreesPerSecond;
	float followWallClearance;
	float followDistanceRecovery;
	float topDownHeight;
	float topDownInitialAngleDegrees;
	float topDownMinimumAngleDegrees;
	float topDownMaximumAngleDegrees;
	float topDownWheelAngleStepDegrees;
	float fieldOfViewDegrees;
	float nearPlane;
	float farPlane;
	float firstPersonEyeHeightRatio;
	float firstPersonMouseSensitivity;
	float firstPersonMaxPitchDegrees;
	float firstPersonFieldOfViewDegrees;
};

// 壁の中心と実寸。高さが変わる破壊壁にも現在の形状を使う。
struct CameraWall
{
	Vector3 center;
	float rotationY;
	float width;
	float height;
	float depth;
};

class Camera {
	// プレイ中の調整値。ステージ初期化では初期値に戻さない。
	float m_followHeight{getSettings().followHeight};
	float m_topDownHeight{getSettings().topDownHeight};
	enum class CorridorAxis { None, X, Z };
	CorridorAxis detectCorridor(const Vector3& position, std::span<const CameraWall> walls) const;
	void updateFollowHeading(const Vector3& position, float seconds, std::span<const CameraWall> walls);
	float m_followYaw{};
	float m_targetYaw{};
	Vector3 m_previousPosition{};
	Vector3 m_motionAnchor{};
	CorridorAxis m_corridor{CorridorAxis::None};
	CorridorAxis m_candidateCorridor{CorridorAxis::None};
	float m_candidateSeconds{};
	float m_corridorBlend{};
	float m_reverseDistance{};
	float m_followDistanceFraction{1.0f};
	bool m_rearFollowActive{};
	uint64_t m_damageShakeRemaining{};
	bool m_firstPersonActive{};
	float m_firstPersonYaw{};
	float m_firstPersonPitch{};

protected:
	Vector3	m_position{};	// カメラ位置

	Vector3		m_lookat{0,0,0};				// 注視点
	Vector3		m_up = { 0,1,0 };		// アップベクトル			
	Matrix4x4	m_viewmtx{};			// ビュー変換行列
	Matrix4x4   m_projmtx{};			// プロジェクション行列

public:
	virtual ~Camera(){}
	Camera() = default;

	Camera(Vector3 pos, Vector3 lookat,Vector3 up)
		:m_position(pos),m_lookat(lookat),m_up(up) {}

	static const GameplayCameraSettings& getSettings();
	static float clampTopDownAngle(float angleDegrees);
	Vector3 calculateTopDownOffset(float angleDegrees) const;
	float GetFollowHeight() const { return m_followHeight; }
	float GetTopDownHeight() const { return m_topDownHeight; }
	void SetFollowHeight(float height);
	void SetTopDownHeight(float height);
	void FollowPlayer(const Vector3& playerPosition, float playerYaw,
		bool topDown, float angleDegrees, uint64_t deltaMicroseconds,
		std::span<const CameraWall> walls = {}, bool snap = false);

	// 一人称の向きは移動方向から分離し、横移動しても視線を回さない。
	void SetFirstPersonView(bool enabled, float playerYaw);
	bool IsRearFollow() const { return m_rearFollowActive; }
	bool IsFirstPerson() const { return m_firstPersonActive; }
	float GetFirstPersonYaw() const { return m_firstPersonYaw; }
	void ApplyFirstPersonLook(float deltaX, float deltaY);
	void FollowFirstPerson(const Vector3& feet, float standingHeight,
		uint64_t deltaMicroseconds, bool snap = false);

	// 被ダメージ時の短い揺れ。照準用の行列を変えず、描画時だけ適用する。
	void StartDamageShake();

	void Init();
	void Dispose();
	void Update();
	void Draw();
	void SetPosition(const Vector3& position) { m_position = position; }
	void SetLookat(const Vector3& position) { m_lookat = position; }
	void SetUP(const Vector3& up) { m_up = up; }

	void Draw2D() {
		Renderer::SetWorldViewProjection2D();
	}

	Matrix4x4 GetViewMatrix() const { return m_viewmtx; }
	Matrix4x4 GetProjMatrix() const { return m_projmtx; }
	// 3Dに追従するラベルには、描画と同じ揺れを反映する。
	Matrix4x4 GetRenderProjMatrix() const;

	Vector3 GetPosition() const{
		return m_position;
	}
	Vector3 GetLookat() const{
		return m_lookat;
	}
	Vector3 GetUP() const {
		return m_up;
	}
};