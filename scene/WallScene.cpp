#include    <memory>
#include	<string>
#include	<array>
#include	<cstdint>
#include	<filesystem>
#include	<string_view>
#include	<utility>
#include	<vector>
#include	<cmath>
#include	"WallScene.h"
#include "Stage0.h"
#include "Stage1.h"
#include "Stage2.h"
#include "../system/FollowerAttack.h"
#include "Stage3.h"
#include "Stage4.h"
#include "Stage5.h"
#include "../gameobject/WanderEnemy.h"
#include	"../system/CShader.h"
#include	"../system/MeshManager.h"
#include	"../system/CStaticMesh.h"
#include	"../system/CStaticMeshRenderer.h"
#include	"../system/renderer.h"
#include	"../system/transform.h"
#include	"../system/C3DShape.h"
#include	"../system/commontypes.h"
#include	"../system/PlaneDrawer.h"
#include	"../system/imgui/imgui.h"
#include	"../system/DebugUI.h"
#include	"../system/CPlane.h"
#include	"../system/collision.h"
#include	"../system/SphereDrawer.h"
#include	"../system/CPolar3D.h"
#include	"../Application.h"
#include	"../gameobject/player.h"
#include	"../gameobject/field.h"
#include	"../gameobject/wall.h"
#include <algorithm>
#include <limits>

#include <dinput.h>
#include "../system/Inputmanager.h"

// 無名名前空間
namespace {

	constexpr int BOSS_TARGET_NONE = -2;
	constexpr int BOSS_TARGET_PLAYER = -1;
    // 敵撃破時の虹色パーティクル。
    constexpr bool ENEMY_DEFEAT_EFFECT_ENABLED = true;
	// マップ台紙とゲーム内の床で共有するフィールドサイズ。
	constexpr float MAP_FIELD_SIZE_X = 1000.0f;
	constexpr float MAP_FIELD_SIZE_Z = 1000.0f;

	constexpr float WALL_COLLISION_DEPTH = 2.0f;

	int getBreakableWallSlot(int wallIndex)
	{
		const int slot = wallIndex - WallScene::BREAKABLE_WALL_FIRST_INDEX;
		return slot >= 0 && slot < WallScene::BREAKABLE_WALL_COUNT
			? slot : -1;
	}

	float getWallDepth(int wallIndex, const StageSettings& stage)
	{
		const int fixedWallSlot =
			wallIndex - WallScene::BOUNDARY_WALL_COUNT;
		if (fixedWallSlot >= 0 &&
			fixedWallSlot < WallScene::FIXED_INTERIOR_WALL_COUNT)
		{
			return static_cast<size_t>(fixedWallSlot) < stage.fixedWalls.size()
				? stage.fixedWalls[fixedWallSlot].depth : 0.0f;
		}

		const int breakableWallSlot = getBreakableWallSlot(wallIndex);
		if (breakableWallSlot >= 0)
		{
			return static_cast<size_t>(breakableWallSlot) < stage.breakableWalls.size()
				? stage.breakableWalls[breakableWallSlot].depth : 0.0f;
		}

		return WALL_COLLISION_DEPTH;
	}

	// 底面を地面に固定し、15～11で全高、10～6で2/3、5～1で1/3、0で高さ0にする。
	void updateBreakableWallHeight(
		wall& targetWall,
		float health,
		const BreakableWallSettings& settings)
	{
		const int maximumHealth = std::max(settings.durability, 1);
		const int hitsPerStage = std::max(settings.hitsPerHeightStage, 1);
		const float remainingHealth = std::clamp(health, 0.0f, static_cast<float>(maximumHealth));
		const int totalStages = 1 + (maximumHealth - 1) / hitsPerStage;
		const int remainingStages = remainingHealth > 0
			? static_cast<int>(std::ceil(remainingHealth / hitsPerStage)) : 0;
		const float newHeight = settings.height *
			static_cast<float>(remainingStages) / static_cast<float>(totalStages);

		SRT wallSrt = targetWall.getSRT();
		const float bottomY = wallSrt.pos.y - targetWall.getheight() * 0.5f;
		wallSrt.pos.y = bottomY + newHeight * 0.5f;
		targetWall.setheight(newHeight);
		targetWall.setSRT(wallSrt);
		if (newHeight > 0.0f)
		{
			targetWall.calcEqation();
		}
	}

	struct SceneLightingSettings
	{
		Vector4 direction;
		Color diffuseColor;
		Color ambientColor;
		Color backgroundColor;
	};

	// 通常時の薄暗いライト設定。明るさや色はここで調整する。
	const SceneLightingSettings SCENE_LIGHTING_SETTINGS
	{
		Vector4(0.35f, -1.0f, 0.25f, 0.0f),	// ライトの向き
		Color(0.60f, 0.52f, 0.38f, 1.0f),		// 直接光の色と強さ
		Color(0.10f, 0.11f, 0.14f, 1.0f),		// 環境光の色と強さ
		Color(0.015f, 0.020f, 0.035f, 1.0f)	// 背景色

		
	};

    // ChaseEnemy出現時の点滅。暗い→通常→暗い→通常の2回。
    constexpr uint64_t CHASE_APPEARANCE_BLINK_INTERVAL_US = 100000; // 1区間0.1秒
    constexpr float CHASE_APPEARANCE_DIM_BRIGHTNESS = 0.15f; // 通常の15%の明るさ

    void applySceneLighting(bool dim)
    {
        const float brightness = dim
            ? std::clamp(CHASE_APPEARANCE_DIM_BRIGHTNESS, 0.0f, 1.0f) : 1.0f;
        const auto scaleColor = [brightness](const Color& color)
        {
            return Color(color.R() * brightness, color.G() * brightness,
                color.B() * brightness, color.A());
        };
        LIGHT light{};
        // Enable=falseではライティング自体が無効になるので、光量を下げる。
        light.Enable = true;
        light.Direction = SCENE_LIGHTING_SETTINGS.direction;
        light.Direction.Normalize();
        light.Diffuse = scaleColor(SCENE_LIGHTING_SETTINGS.diffuseColor);
        light.Ambient = scaleColor(SCENE_LIGHTING_SETTINGS.ambientColor);
        Renderer::SetLight(light);
    }

	struct FloorGridSettings
	{
		bool visible;
		float smallCellSize;
		int majorLineEverySmallCells;
		float heightOffset;
		float minorLineWidth;
		float majorLineWidth;
		float centerLineWidth;
		Color minorLineColor;
		Color majorLineColor;
		Color centerLineColor;
	};

	// ゲーム内の床マス目。台紙と同じく小マス50、太線100にしている。
	// 1マスの大きさ・線の太さ・色・床からの高さはここで調整する。
	const FloorGridSettings FLOOR_GRID_SETTINGS
	{
		true,	// visible: falseで床のマス目を非表示
		50.0f,	// smallCellSize: 細い線1マスのワールド座標上の大きさ
		2,		// majorLineEverySmallCells: 2マスごとに太線（50 * 2 = 100）
		0.6f,	// heightOffset: 床との重なりによるちらつきを防ぐ高さ
		1.0f,	// minorLineWidth: 50間隔の線の太さ
		2.5f,	// majorLineWidth: 100間隔の線の太さ
		3.5f,	// centerLineWidth: X=0、Z=0の線の太さ
		Color(0.22f, 0.28f, 0.32f, 0.55f),	// 50間隔の線の色
		Color(0.78f, 0.82f, 0.86f, 0.85f),	// 100間隔の線の色
		Color(0.15f, 0.45f, 1.0f, 0.95f)	// X=0、Z=0の中心線の色
	};

	void drawFloorGrid(field& mapField)
	{
		if (!FLOOR_GRID_SETTINGS.visible)
		{
			return;
		}

		const float cellSize =
			std::max(FLOOR_GRID_SETTINGS.smallCellSize, 1.0f);
		const int majorInterval =
			std::max(FLOOR_GRID_SETTINGS.majorLineEverySmallCells, 1);
		const int xCellCount =
			std::max(static_cast<int>(std::floor(MAP_FIELD_SIZE_X / cellSize)), 1);
		const int zCellCount =
			std::max(static_cast<int>(std::floor(MAP_FIELD_SIZE_Z / cellSize)), 1);
		const float halfSizeX = MAP_FIELD_SIZE_X * 0.5f;
		const float halfSizeZ = MAP_FIELD_SIZE_Z * 0.5f;
		const Matrix4x4 identityMtx = Matrix4x4::Identity;

		auto drawGridLine =
			[&](Vector3 start, Vector3 end, int lineIndex, float coordinate)
		{
			start.y = mapField.GetHeight2(start) +
				FLOOR_GRID_SETTINGS.heightOffset;
			end.y = mapField.GetHeight2(end) +
				FLOOR_GRID_SETTINGS.heightOffset;

			const bool isCenterLine = std::abs(coordinate) < 0.001f;
			const bool isMajorLine = lineIndex % majorInterval == 0;
			const float lineWidth = isCenterLine
				? FLOOR_GRID_SETTINGS.centerLineWidth
				: (isMajorLine
					? FLOOR_GRID_SETTINGS.majorLineWidth
					: FLOOR_GRID_SETTINGS.minorLineWidth);
			const Color lineColor = isCenterLine
				? FLOOR_GRID_SETTINGS.centerLineColor
				: (isMajorLine
					? FLOOR_GRID_SETTINGS.majorLineColor
					: FLOOR_GRID_SETTINGS.minorLineColor);

			Segment gridLine(start, end);
			gridLine.SetWidth(std::max(lineWidth, 1.0f));
			gridLine.Draw(identityMtx, lineColor);
		};

		for (int xIndex = 0; xIndex <= xCellCount; ++xIndex)
		{
			const float x = -halfSizeX +
				cellSize * static_cast<float>(xIndex);
			drawGridLine(
				Vector3(x, 0.0f, -halfSizeZ),
				Vector3(x, 0.0f, halfSizeZ),
				xIndex,
				x);
		}

		for (int zIndex = 0; zIndex <= zCellCount; ++zIndex)
		{
			const float z = -halfSizeZ +
				cellSize * static_cast<float>(zIndex);
			drawGridLine(
				Vector3(-halfSizeX, 0.0f, z),
				Vector3(halfSizeX, 0.0f, z),
				zIndex,
				z);
		}
	}

	// 右クリックを長押ししたと判定するまでの時間。
	constexpr uint32_t FOLLOWER_RECALL_HOLD_TIME_MS = 0;
	// 青サークルが開始半径から最大半径まで広がる時間。
	constexpr uint32_t LONG_RECALL_EXPAND_TIME_MS = 300;
	// 青サークルの最小半径は、プレイヤーの境界球半径にこの倍率を掛ける。
	constexpr float LONG_RECALL_MIN_RADIUS_MULTIPLIER = 1.0f;
	// 遠距離呼び戻しの最大半径は、赤いサークルの半径にこの倍率を掛ける。
	constexpr float LONG_RECALL_RADIUS_MULTIPLIER = 1.5f;

	float calculateExpandingRecallRadius(
		uint32_t holdTimeMs,
		float startRadius,
		float maximumRadius)
	{
		if (LONG_RECALL_EXPAND_TIME_MS == 0)
		{
			return maximumRadius;
		}

		const float expansionRatio =
			std::min(
				static_cast<float>(holdTimeMs) /
					static_cast<float>(LONG_RECALL_EXPAND_TIME_MS),
				1.0f);
		return
			startRadius +
			(maximumRadius - startRadius) * expansionRatio;
	}
	// 自陣を示す白いサークルは、赤いサークルの半径にこの倍率を掛ける。
	constexpr float BASE_CIRCLE_RADIUS_MULTIPLIER = 0.5f;

	struct Load3DInfo {
		std::string meshid{};
		std::string filename;
		std::string texdirectoryname;
		Load3DInfo(std::string id, std::string p1, std::string p2) {
			meshid = id;
			filename = p1;
			texdirectoryname = p2;
		}
	};

	std::string getfilename(std::string_view filestring) {
		auto u8name = std::filesystem::path(filestring).filename().u8string();
		return { reinterpret_cast<const char*>(u8name.data()), u8name.size() };
	}

	constexpr char CAVE_WALL_MESH_ID[] = "template-wall.glb";
	constexpr char CAVE_WALL_SHADER_ID[] = "CaveWall";

	std::array<Load3DInfo, 6> g_loadmodel =
	{
			Load3DInfo(
				"car000.x",
				"assets/model/car000.x",			// モデル名
				"assets/model/"),					// テクスチャのパス

			Load3DInfo(
				"car001.x",
				"assets/model/car001.x",			// モデル名
				"assets/model/"),					// テクスチャのパス

			Load3DInfo(
				"car002.x",
				"assets/model/car002.x",			// モデル名
				"assets/model/"),					// テクスチャのパス

			Load3DInfo("car_white.x", "assets/model/car_white.x", "assets/model/"),

			Load3DInfo(
				"man.fbx",
				"assets/model/man/man.fbx",		// 収集アイテム用の人型モデル
				"assets/model/man/"),				// テクスチャのパス
			Load3DInfo(CAVE_WALL_MESH_ID, "assets/model/kenney-cave/template-wall.glb",
				"assets/model/kenney-cave"),
	};

	// 壁データ
	struct WallData {
		Vector3 pos{ 0,0,0 };             // 位置
		Vector3 rot{ 0,0,0 };             // 姿勢
		float height{ 0 };                 // 高さ
		float width{ 0 };                  // 幅
		float depth{ WALL_COLLISION_DEPTH }; // 描画に対応する厚み
		CPlane plane{};                    // 平面方程式
		wall* pwallobj{ nullptr };         // WALL obj
		bool hitflag{ false };             // 衝突中か
	};

	// 固定壁・破壊壁は6面を描き、当たり判定と同じ厚みを持たせる。
	void drawSolidWall(const WallData& wallData, const Color& color)
	{
		const float yaw = wallData.rot.y;
		const Vector3 right(std::cos(yaw), 0.0f, -std::sin(yaw));
		const Vector3 forward(std::sin(yaw), 0.0f, std::cos(yaw));
		auto drawFace = [&](const Vector3& offset, const Vector3& rotation,
			float width, float height)
		{
			const Vector3 center = wallData.pos + offset;
			PlaneDrawerDraw(rotation, width, height, color,
				center.x, center.y, center.z);
		};

		for (const float side : { -1.0f, 1.0f })
		{
			drawFace(forward * (side * wallData.depth * 0.5f),
				Vector3(0.0f, yaw, 0.0f), wallData.width, wallData.height);
			drawFace(right * (side * wallData.width * 0.5f),
				Vector3(0.0f, yaw + PI * 0.5f, 0.0f),
				wallData.depth, wallData.height);
			drawFace(Vector3(0.0f, side * wallData.height * 0.5f, 0.0f),
				Vector3(PI * 0.5f, yaw, 0.0f), wallData.width, wallData.depth);
		}
	}

	void drawCaveWall(const WallData& wallData)
	{
		struct MeshBounds
		{
			Vector3 center{};
			Vector3 extent{};
		};
		// 読み込み時に座標系が変わるため、実際に描画する頂点から範囲を求める。
		static const MeshBounds bounds = [] {
			const auto& vertices = MeshManager::getMesh<CStaticMesh>(CAVE_WALL_MESH_ID)->GetVertices();
			if (vertices.empty()) return MeshBounds{};
			Vector3 minimum = vertices.front().Position;
			Vector3 maximum = minimum;
			for (const auto& vertex : vertices)
			{
				const auto& p = vertex.Position;
				minimum = Vector3(std::min(minimum.x, p.x), std::min(minimum.y, p.y), std::min(minimum.z, p.z));
				maximum = Vector3(std::max(maximum.x, p.x), std::max(maximum.y, p.y), std::max(maximum.z, p.z));
			}
			return MeshBounds{ (minimum + maximum) * 0.5f, maximum - minimum };
		}();

		const Color baseColor(0.13f, 0.13f, 0.13f, 1.0f);
		if (bounds.extent.x <= 0.0f || bounds.extent.y <= 0.0f || bounds.extent.z <= 0.0f)
		{
			drawSolidWall(wallData, baseColor);
			return;
		}

		// 岩肌の凹みからも、通れない範囲が分かるように薄い土台を描く。
		WallData base = wallData;
		base.height = std::min(wallData.height, 7.0f);
		base.pos.y -= (wallData.height - base.height) * 0.5f;
		drawSolidWall(base, baseColor);
		const float rockHeight = wallData.height - base.height;
		if (rockHeight <= 0.0f) return;

		constexpr float TARGET_SEGMENT_WIDTH = 100.0f;
		const int segmentCount = std::max(1, static_cast<int>(std::ceil(wallData.width / TARGET_SEGMENT_WIDTH)));
		const float segmentWidth = wallData.width / segmentCount;
		const float yaw = wallData.rot.y;
		const Vector3 right(std::cos(yaw), 0.0f, -std::sin(yaw));
		const Matrix4x4 fit = Matrix4x4::CreateTranslation(-bounds.center.x, -bounds.center.y, -bounds.center.z) *
			Matrix4x4::CreateScale(segmentWidth / bounds.extent.x, rockHeight / bounds.extent.y,
				wallData.depth / bounds.extent.z) * Matrix4x4::CreateRotationY(yaw);

		auto* renderer = MeshManager::getRenderer<CStaticMeshRenderer>(CAVE_WALL_MESH_ID);
		ShaderManager::Get<CShader>(CAVE_WALL_SHADER_ID)->SetGPU();
		for (int segment = 0; segment < segmentCount; ++segment)
		{
			const float offset = (segment + 0.5f) * segmentWidth - wallData.width * 0.5f;
			Vector3 center = wallData.pos + right * offset;
			center.y += base.height * 0.5f;
			Matrix4x4 world = fit * Matrix4x4::CreateTranslation(center.x, center.y, center.z);
			Renderer::SetWorldMatrix(&world);
			renderer->Draw();
		}
	}

	// 衝突した壁データ
	struct WallCollision {
		WallData walldata;                 // 壁データ
		Vector3 penetration;               // 侵入ベクトル
		Vector3 sliding;                   // 壁摺りベクトル
		Vector3 intersectionPoint;         // 交点（最近接点）
	};

	// 壁群と球の当たり判定を行う
	std::vector<WallCollision> checkWallCollision(
		std::vector<WallData>& walldatas,
		float radius,
		Vector3 pos,
		Vector3 velocity)
	{
		std::vector<WallCollision> hitwalls{};
		hitwalls.reserve(4);
		Vector3 nextpos = pos + velocity;

		for (auto& wall : walldatas)
		{
			wall.hitflag = false;

			PLANEINFO pi = wall.plane.GetPlaneInfo();
			float lng = pi.plane.a * nextpos.x
				+ pi.plane.b * nextpos.y
				+ pi.plane.c * nextpos.z
				+ pi.plane.d;

			if (fabs(lng) < radius + wall.depth * 0.5f)
			{
				GM31::GE::Collision::BoundingBoxOBB obb =
					GM31::GE::Collision::SetOBB(
						wall.rot, wall.pos, wall.width, wall.height, wall.depth);

				GM31::GE::Collision::BoundingSphere sphere(nextpos, radius);

				bool sts = GM31::GE::Collision::CollisionSphereOBB(sphere, obb);

				if (sts)
				{
					wall.hitflag = true;

					WallCollision wallcollision;
					wallcollision.walldata = wall;
					wallcollision.penetration = Vector3(0, 0, 0);
					wallcollision.sliding = Vector3(0, 0, 0);

					// 壁OBB上で球の中心に最も近い点を取得
					ClosestPtPointOBB(
						sphere.center,
						obb,
						wallcollision.intersectionPoint);

					hitwalls.push_back(wallcollision);
				}
			}
		}

		return hitwalls;
	}

	// 壁との衝突有無だけを調べる軽量版
	// WallDataのコピーや衝突結果vectorの確保を行わない
	bool hasWallCollision(
		const std::vector<WallData>& walldatas,
		float radius,
		const Vector3& pos,
		const Vector3& velocity)
	{
		const Vector3 nextpos = pos + velocity;
		GM31::GE::Collision::BoundingSphere sphere(nextpos, radius);

		for (const auto& wall : walldatas)
		{
			PLANEINFO pi = wall.plane.GetPlaneInfo();
			float distance =
				pi.plane.a * nextpos.x +
				pi.plane.b * nextpos.y +
				pi.plane.c * nextpos.z +
				pi.plane.d;

			if (std::fabs(distance) >= radius + wall.depth * 0.5f)
			{
				continue;
			}

			GM31::GE::Collision::BoundingBoxOBB obb =
				GM31::GE::Collision::SetOBB(
					wall.rot,
					wall.pos,
					wall.width,
					wall.height,
					wall.depth);

			if (GM31::GE::Collision::CollisionSphereOBB(sphere, obb))
			{
				return true;
			}
		}

		return false;
	}


	// 壁との衝突を事前の平面距離判定なしで確認する
	// 埋まり解除処理では確実性を優先してこちらを使う
	bool hasWallCollisionExact(
		const std::vector<WallData>& walldatas,
		float radius,
		const Vector3& pos)
	{
		GM31::GE::Collision::BoundingSphere sphere(pos, radius);

		for (const auto& wall : walldatas)
		{
			GM31::GE::Collision::BoundingBoxOBB obb =
				GM31::GE::Collision::SetOBB(
					wall.rot,
					wall.pos,
					wall.width,
					wall.height,
					wall.depth);

			if (GM31::GE::Collision::CollisionSphereOBB(sphere, obb))
			{
				return true;
			}
		}

		return false;
	}

	// XZ平面上のベクトルの長さを取得する
	float lengthXZ(const Vector3& v)
	{
		return std::sqrt(v.x * v.x + v.z * v.z);
	}

	// XZ平面上で正規化する
	Vector3 normalizeXZ(const Vector3& v)
	{
		float length = lengthXZ(v);
		if (length <= 0.0001f)
		{
			return Vector3(0, 0, 0);
		}

		return Vector3(v.x / length, 0, v.z / length);
	}

	// 現在の投擲パラメータで、元の投擲より遠くならない最大水平距離を求める。
	float calculateMaximumThrowDistance(
		float horizontalSpeed,
		float verticalSpeed,
		float gravity,
		float launchHeight)
	{
		const float safeHorizontalSpeed =
			std::max(horizontalSpeed, 0.0f);
		const float safeVerticalSpeed =
			std::max(verticalSpeed, 0.0f);
		const float safeGravity = std::max(gravity, 0.0001f);
		const float safeLaunchHeight =
			std::max(launchHeight, 0.0f);

		// 更新順が「位置へ速度を加算→重力を減算」なので、
		// 半フレーム分の重力を足した二次方程式で飛行時間を近似する。
		const float adjustedVerticalSpeed =
			safeVerticalSpeed + safeGravity * 0.5f;
		const float flightFrameCount =
			(adjustedVerticalSpeed +
				std::sqrt(
					adjustedVerticalSpeed * adjustedVerticalSpeed +
					2.0f * safeGravity * safeLaunchHeight)) /
			safeGravity;

		return safeHorizontalSpeed * flightFrameCount;
	}

	// マウスの画面座標から、プレイヤーと同じ高さの水平面上の位置を求める。
	bool calculateMouseGroundPosition(
		const CInputManager& input,
		const Camera& camera,
		float groundHeight,
		Vector3& resultPosition)
	{
		const float viewportWidth =
			static_cast<float>(Application::GetWidth());
		const float viewportHeight =
			static_cast<float>(Application::GetHeight());

		if (viewportWidth <= 1.0f || viewportHeight <= 1.0f)
		{
			return false;
		}

		const float mouseX = std::clamp(
			static_cast<float>(input.GetMouseX()),
			0.0f,
			viewportWidth - 1.0f);
		const float mouseY = std::clamp(
			static_cast<float>(input.GetMouseY()),
			0.0f,
			viewportHeight - 1.0f);

		const Vector3 cameraPosition = camera.GetPosition();
		const Vector3 cameraLookat = camera.GetLookat();
		const Vector3 cameraUp = camera.GetUP();

		const DirectX::XMMATRIX viewMatrix =
			DirectX::XMMatrixLookAtLH(
				DirectX::XMVectorSet(
					cameraPosition.x,
					cameraPosition.y,
					cameraPosition.z,
					1.0f),
				DirectX::XMVectorSet(
					cameraLookat.x,
					cameraLookat.y,
					cameraLookat.z,
					1.0f),
				DirectX::XMVectorSet(
					cameraUp.x,
					cameraUp.y,
					cameraUp.z,
					0.0f));
		const DirectX::XMMATRIX projectionMatrix =
			DirectX::XMMatrixPerspectiveFovLH(
				DirectX::XMConvertToRadians(45.0f),
				viewportWidth / viewportHeight,
				1.0f,
				10000.0f);
		const DirectX::XMMATRIX worldMatrix =
			DirectX::XMMatrixIdentity();

		const DirectX::XMVECTOR nearWorldVector =
			DirectX::XMVector3Unproject(
				DirectX::XMVectorSet(mouseX, mouseY, 0.0f, 1.0f),
				0.0f,
				0.0f,
				viewportWidth,
				viewportHeight,
				0.0f,
				1.0f,
				projectionMatrix,
				viewMatrix,
				worldMatrix);
		const DirectX::XMVECTOR farWorldVector =
			DirectX::XMVector3Unproject(
				DirectX::XMVectorSet(mouseX, mouseY, 1.0f, 1.0f),
				0.0f,
				0.0f,
				viewportWidth,
				viewportHeight,
				0.0f,
				1.0f,
				projectionMatrix,
				viewMatrix,
				worldMatrix);

		DirectX::XMFLOAT3 nearWorldData{};
		DirectX::XMFLOAT3 farWorldData{};
		DirectX::XMStoreFloat3(&nearWorldData, nearWorldVector);
		DirectX::XMStoreFloat3(&farWorldData, farWorldVector);

		const Vector3 nearWorld(
			nearWorldData.x,
			nearWorldData.y,
			nearWorldData.z);
		const Vector3 farWorld(
			farWorldData.x,
			farWorldData.y,
			farWorldData.z);
		Vector3 rayDirection = farWorld - nearWorld;
		const float rayLength = std::sqrt(
			rayDirection.x * rayDirection.x +
			rayDirection.y * rayDirection.y +
			rayDirection.z * rayDirection.z);

		if (rayLength <= 0.0001f)
		{
			return false;
		}

		rayDirection = rayDirection * (1.0f / rayLength);
		if (std::fabs(rayDirection.y) <= 0.0001f)
		{
			return false;
		}

		const float intersectionDistance =
			(groundHeight - nearWorld.y) / rayDirection.y;
		if (intersectionDistance < 0.0f)
		{
			return false;
		}

		resultPosition =
			nearWorld + rayDirection * intersectionDistance;
		resultPosition.y = groundHeight;
		return true;
	}

	// 高速で投げた球が薄い壁を1フレームで飛び越えないよう、
	// 移動経路を球の半径より短い間隔に分けて最初の衝突まで進める。
	bool calculateSweptWallMove(
		std::vector<WallData>& walldatas,
		float radius,
		const Vector3& pos,
		const Vector3& desiredMove,
		Vector3& resolvedMove,
		WallCollision& firstCollision)
	{
		resolvedMove = Vector3(0, 0, 0);

		const float moveLength = lengthXZ(desiredMove);
		if (moveLength <= 0.0001f)
		{
			return false;
		}

		const float maximumStepDistance =
			std::max(radius * 0.5f, 0.5f);
		const int stepCount = std::max(
			1,
			static_cast<int>(std::ceil(
				moveLength / maximumStepDistance)));
		const Vector3 stepMove =
			desiredMove * (1.0f / static_cast<float>(stepCount));
		Vector3 currentPosition = pos;

		for (int stepIndex = 0; stepIndex < stepCount; ++stepIndex)
		{
			std::vector<WallCollision> collisions =
				checkWallCollision(
					walldatas,
					radius,
					currentPosition,
					stepMove);

			if (!collisions.empty())
			{
				firstCollision = collisions.front();
				resolvedMove = currentPosition - pos;
				return true;
			}

			currentPosition = currentPosition + stepMove;
		}

		resolvedMove = currentPosition - pos;
		return false;
	}


	// 壁の内側に入ってしまった球を、壁の外側へ押し戻す
	// 戻り値は現在位置へ加算する補正移動量
	Vector3 calculateWallDepenetrationMove(
		const std::vector<WallData>& walldatas,
		float radius,
		const Vector3& pos)
	{
		const Vector3 zeroMove(0, 0, 0);

		// 現在位置が壁と重なっていなければ補正しない
		if (!hasWallCollisionExact(walldatas, radius, pos))
		{
			return zeroMove;
		}

		Vector3 correctedPos = pos;
		constexpr float pushOutMargin = 0.5f;
		constexpr int correctionIterationCount = 8;

		// まずはOBB上の最近接点から離れる方向へ押し出す。
		// 球の中心がOBB内部にある場合は最近接点と中心が一致することがあるため、
		// その場合は後段の周囲探索へ移る。
		for (int iteration = 0;
			iteration < correctionIterationCount;
			++iteration)
		{
			bool moved = false;

			for (const auto& wall : walldatas)
			{
				GM31::GE::Collision::BoundingBoxOBB obb =
					GM31::GE::Collision::SetOBB(
						wall.rot,
						wall.pos,
						wall.width,
						wall.height,
						wall.depth);

				GM31::GE::Collision::BoundingSphere sphere(
					correctedPos,
					radius);

				if (!GM31::GE::Collision::CollisionSphereOBB(
					sphere,
					obb))
				{
					continue;
				}

				Vector3 closestPoint;
				ClosestPtPointOBB(
					correctedPos,
					obb,
					closestPoint);

				Vector3 pushDirection = correctedPos - closestPoint;
				pushDirection.y = 0.0f;

				float distance = lengthXZ(pushDirection);
				if (distance <= 0.0001f)
				{
					continue;
				}

				pushDirection = pushDirection * (1.0f / distance);

				// 球表面がOBBから少し離れる位置まで押し出す
				float pushDistance =
					std::max(radius - distance + pushOutMargin, pushOutMargin);

				correctedPos =
					correctedPos +
					pushDirection * pushDistance;

				moved = true;
			}

			if (!hasWallCollisionExact(
				walldatas,
				radius,
				correctedPos))
			{
				return correctedPos - pos;
			}

			if (!moved)
			{
				break;
			}
		}

		// 最近接点による補正で抜けられない場合は、
		// 周囲を円状に探索して最も近い非衝突位置へ移動する。
		// 壁の内部・端・複数壁の交差部分でも脱出できるようにする。
		constexpr int searchDirectionCount = 32;
		const float searchStep = std::max(radius * 0.2f, 1.0f);
		const float maxSearchDistance = std::max(
			radius * 4.0f + WALL_COLLISION_DEPTH * 2.0f,
			30.0f);

		for (float distance = searchStep;
			distance <= maxSearchDistance;
			distance += searchStep)
		{
			for (int directionIndex = 0;
				directionIndex < searchDirectionCount;
				++directionIndex)
			{
				float angle =
					PI * 2.0f *
					static_cast<float>(directionIndex) /
					static_cast<float>(searchDirectionCount);

				Vector3 candidatePos =
					correctedPos +
					Vector3(
						std::cos(angle) * distance,
						0.0f,
						std::sin(angle) * distance);

				if (!hasWallCollisionExact(
					walldatas,
					radius,
					candidatePos))
				{
					return candidatePos - pos;
				}
			}
		}

		// 通常はここまで来ない。
		// 探索範囲内に空きがない場合は補正なしとする。
		return zeroMove;
	}

	// XZ平面上でベクトルを回転する
	Vector3 rotateXZ(const Vector3& v, float angle)
	{
		float cosAngle = std::cos(angle);
		float sinAngle = std::sin(angle);

		return Vector3(
			v.x * cosAngle - v.z * sinAngle,
			0,
			v.x * sinAngle + v.z * cosAngle);
	}

	// 始点から終点までを分割して、途中に壁がないか確認する
	// checkWallCollisionは終点だけを判定するため、長い先読みでは分割して調べる
	bool isWallPathBlocked(
		const std::vector<WallData>& walldatas,
		float radius,
		const Vector3& pos,
		const Vector3& move,
		int division = 6)
	{
		for (int i = 1; i <= division; ++i)
		{
			float rate = static_cast<float>(i) / static_cast<float>(division);
			Vector3 checkMove = move * rate;

			if (hasWallCollision(walldatas, radius, pos, checkMove))
			{
				return true;
			}
		}

		return false;
	}

	// 壁へ斜めに当たったとき、壁方向の移動だけを除いて壁沿いに滑らせる
	Vector3 calculateWallSlidingMove(
		const std::vector<WallData>& walldatas,
		float radius,
		const Vector3& pos,
		const Vector3& desiredMove)
	{
		Vector3 resolvedMove = desiredMove;
		resolvedMove.y = 0.0f;

		// 呼び出し時点ですでに壁へ埋まっている場合は、
		// 壁滑りより先に非衝突位置へ脱出させる。
		Vector3 escapeMove = calculateWallDepenetrationMove(
			walldatas,
			radius,
			pos);

		if (lengthXZ(escapeMove) > 0.0001f)
		{
			Vector3 escapedPos = pos + escapeMove;

			// 脱出後に本来の移動も可能なら、同じフレームで移動を続ける
			if (!hasWallCollision(
				walldatas,
				radius,
				escapedPos,
				resolvedMove))
			{
				return escapeMove + resolvedMove;
			}

			return escapeMove;
		}

		if (lengthXZ(resolvedMove) <= 0.0001f)
		{
			return Vector3(0, 0, 0);
		}

		// 通常時は動的配列を作らず、衝突有無だけを調べる
		if (!hasWallCollision(walldatas, radius, pos, resolvedMove))
		{
			return resolvedMove;
		}

		// 実際に衝突した場合だけ、壁法線計算に必要な詳細情報を取得する
		std::vector<WallData> firstCheckWalls = walldatas;
		std::vector<WallCollision> firstHits = checkWallCollision(
			firstCheckWalls, radius, pos, resolvedMove);

		constexpr float contactMargin = 0.05f;

		// 角で複数の壁に当たる場合があるため数回補正する
		for (int iteration = 0; iteration < 4; ++iteration)
		{
			std::vector<WallData> checkWalls = walldatas;
			std::vector<WallCollision> hits = checkWallCollision(
				checkWalls, radius, pos, resolvedMove);

			if (hits.empty())
			{
				return resolvedMove;
			}

			Vector3 nextPos = pos + resolvedMove;

			for (const auto& hit : hits)
			{
				// 壁上の最近接点から球中心へ向かう方向を壁の外向き法線として使う
				Vector3 wallNormal = nextPos - hit.intersectionPoint;
				wallNormal.y = 0.0f;

				if (lengthXZ(wallNormal) <= 0.0001f)
				{
					PLANEINFO planeInfo = hit.walldata.plane.GetPlaneInfo();
					wallNormal = Vector3(
						planeInfo.plane.a,
						0.0f,
						planeInfo.plane.c);

					// 現在いる側へ法線を向ける
					float signedDistance =
						planeInfo.plane.a * pos.x +
						planeInfo.plane.b * pos.y +
						planeInfo.plane.c * pos.z +
						planeInfo.plane.d;

					if (signedDistance < 0.0f)
					{
						wallNormal = wallNormal * -1.0f;
					}
				}

				wallNormal = normalizeXZ(wallNormal);
				if (lengthXZ(wallNormal) <= 0.0001f)
				{
					continue;
				}

				// 法線方向成分を除去し、接触面から少しだけ外側へ離す
				float normalComponent =
					resolvedMove.x * wallNormal.x +
					resolvedMove.z * wallNormal.z;

				resolvedMove = resolvedMove - wallNormal * normalComponent;
				resolvedMove = resolvedMove + wallNormal * contactMargin;
				nextPos = pos + resolvedMove;
			}
		}

		// 最終候補が通れるなら採用する
		if (!hasWallCollision(walldatas, radius, pos, resolvedMove))
		{
			return resolvedMove;
		}

		// 念のため、各壁の接線方向だけでも移動できるか試す
		Vector3 bestMove(0, 0, 0);
		float bestLength = 0.0f;

		for (const auto& hit : firstHits)
		{
			PLANEINFO planeInfo = hit.walldata.plane.GetPlaneInfo();
			Vector3 wallNormal(
				planeInfo.plane.a, 0.0f, planeInfo.plane.c);
			wallNormal = normalizeXZ(wallNormal);

			if (lengthXZ(wallNormal) <= 0.0001f)
			{
				continue;
			}

			Vector3 tangent(-wallNormal.z, 0.0f, wallNormal.x);
			float tangentAmount =
				desiredMove.x * tangent.x + desiredMove.z * tangent.z;
			Vector3 candidateMove = tangent * tangentAmount;

			if (!hasWallCollision(
				walldatas, radius, pos, candidateMove))
			{
				float candidateLength = lengthXZ(candidateMove);
				if (candidateLength > bestLength)
				{
					bestLength = candidateLength;
					bestMove = candidateMove;
				}
			}
		}

		return bestMove;
	}

	// 指定した左右方向へ回り込める移動方向を探す
	bool findAvoidMove(
		const std::vector<WallData>& walldatas,
		float radius,
		const Vector3& pos,
		const Vector3& baseMove,
		float lookAheadDistance,
		int side,
		Vector3& resultMove)
	{
		const float moveLength = lengthXZ(baseMove);
		if (moveLength <= 0.0001f)
		{
			resultMove = Vector3(0, 0, 0);
			return false;
		}

		const Vector3 baseDirection = normalizeXZ(baseMove);
		const float avoidAngles[] =
		{
			PI * 0.25f,       // 45度
			PI * 0.375f,      // 67.5度
			PI * 0.5f,        // 90度
			PI * 0.625f,      // 112.5度
			PI * 0.75f        // 135度
		};

		// まずは少し先まで壁がない方向を探す
		for (float angle : avoidAngles)
		{
			Vector3 direction = rotateXZ(
				baseDirection, angle * static_cast<float>(side));

			Vector3 candidateMove = direction * moveLength;
			Vector3 candidateProbe = direction * (lookAheadDistance * 0.75f);

			if (!isWallPathBlocked(
				walldatas, radius, pos, candidateMove, 2) &&
				!isWallPathBlocked(
					walldatas, radius, pos, candidateProbe, 3))
			{
				resultMove = candidateMove;
				return true;
			}
		}

		// 曲がり角などで先読み判定が厳しすぎる場合は、
		// 今フレームに衝突しない方向を採用して停止しにくくする
		for (float angle : avoidAngles)
		{
			Vector3 direction = rotateXZ(
				baseDirection, angle * static_cast<float>(side));
			Vector3 candidateMove = direction * moveLength;

			if (!isWallPathBlocked(
				walldatas, radius, pos, candidateMove, 2))
			{
				resultMove = candidateMove;
				return true;
			}
		}

		resultMove = Vector3(0, 0, 0);
		return false;
	}

	// フォロワーと追跡中の敵で共有する、前方の壁を左右へ避ける処理。
	Vector3 calculateFollowerStyleAvoidMove(
		const std::vector<WallData>& walldatas,
		float radius,
		const Vector3& pos,
		const Vector3& requestedMove,
		float lookAheadDistance,
		int defaultSide,
		int& avoidSide)
	{
		Vector3 avoidingMove = requestedMove;
		const Vector3 requestedDirection = normalizeXZ(requestedMove);
		const bool wallAhead =
			lengthXZ(requestedDirection) > 0.0001f &&
			isWallPathBlocked(
				walldatas,
				radius,
				pos,
				requestedDirection * lookAheadDistance,
				4);

		if (wallAhead)
		{
			if (avoidSide == 0)
			{
				avoidSide = (defaultSide < 0) ? -1 : 1;
			}

			Vector3 avoidMove(0, 0, 0);
			bool foundAvoidMove = findAvoidMove(
				walldatas,
				radius,
				pos,
				requestedMove,
				lookAheadDistance,
				avoidSide,
				avoidMove);

			// 選んだ側が塞がっていれば、フォロワーと同じく反対側を試す。
			if (!foundAvoidMove)
			{
				avoidSide *= -1;
				foundAvoidMove = findAvoidMove(
					walldatas,
					radius,
					pos,
					requestedMove,
					lookAheadDistance,
					avoidSide,
					avoidMove);
			}

			if (foundAvoidMove)
			{
				avoidingMove = avoidMove;
			}
		}
		else
		{
			// 壁が前方から外れた時点で、回避方向をすぐ解除する。
			avoidSide = 0;
		}

		return avoidingMove;
	}

	// ローカルBSをワールドBSにする
	GM31::GE::Collision::BoundingSphere transformBSphere(
		const GM31::GE::Collision::BoundingSphere& localSphere,
		const SRT& transform)
	{
		GM31::GE::Collision::BoundingSphere worldSphere;
		worldSphere.center = Vector3::Transform(
			localSphere.center, transform.GetMatrix());

		float maxScale = std::max({
			transform.scale.x,
			transform.scale.y,
			transform.scale.z
			});

		worldSphere.radius = localSphere.radius * maxScale;
		return worldSphere;
	}

	// 人型アイテムと倒した敵アイテムで、描画モデルに対応した境界球を選ぶ。
	const GM31::GE::Collision::BoundingSphere& getCollectibleLocalSphere(
		const CollectibleItem& collectible,
		const GM31::GE::Collision::BoundingSphere& humanoidSphere,
		const GM31::GE::Collision::BoundingSphere& playerCarSphere)
	{
		return
			(collectible.getVisualType() ==
				CollectibleItem::VisualType::DefeatedEnemy)
			? playerCarSphere
			: humanoidSphere;
	}

	// 描画とクリックで同じ矩形を使い、ウィンドウサイズにも追従する。
	D2D1_RECT_F getExitConfirmationButtonRect(float width, float height, bool proceed)
	{
		const float buttonWidth = std::min(560.0f, width * 0.8f);
		const float top = height * (proceed ? 0.46f : 0.64f);
		return D2D1::RectF((width - buttonWidth) * 0.5f, top,
			(width + buttonWidth) * 0.5f, top + std::min(80.0f, height * 0.14f));
	}

	bool containsExitConfirmationButton(const D2D1_RECT_F& rect, float x, float y)
	{
		return x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom;
	}

	// リザルトと同じ48サイズ。描画とマウス判定で中央揃えの矩形を共有する。
	D2D1_RECT_F getPauseMenuButtonRect(float width, float height, int selection)
	{
		const float centerY = height * (0.37f + 0.18f * static_cast<float>(selection));
		return D2D1::RectF(width * 0.25f, centerY - height * 0.06f,
			width * 0.75f, centerY + height * 0.06f);
	}

}

WallScene::WallScene()
{
	PlaneDrawerInit();
}

void WallScene::update(uint64_t deltatime)
{
	// リザルト中はEnterだけ受け付け、初期配置を復元してタイトルへ戻す。
	if (m_isResult)
	{
		if (CInputManager::GetInstance().IsKeyTriggered(DIK_RETURN))
		{
			resetGame();
		}
		return;
	}

	const PlayerThrowSettings& throwSettings = player::getThrowSettings();
	const GameplayCameraSettings& cameraSettings = Camera::getSettings();
	const FollowerCarSettings& followerSettings =
		FollowerCar::getSettings();
	const CollectibleItemSettings& collectibleSettings =
		CollectibleItem::getSettings();
	const float collectibleAttachmentRadius =
		m_localbsplayer.radius *
		collectibleSettings.attachmentRadiusMultiplier;
	// 大型の敵アイテムでは、接続車がモデルへ埋まらない半径まで外側へ広げる。
	auto getCollectibleAttachmentRadius =
		[&](const CollectibleItem& collectible)
	{
		if (collectible.getVisualType() !=
			CollectibleItem::VisualType::DefeatedEnemy)
		{
			return collectibleAttachmentRadius;
		}

		const GM31::GE::Collision::BoundingSphere itemSphere =
			transformBSphere(m_localbsplayer, collectible.getSRT());
		const float followerRadius =
			m_localbsplayer.radius * followerSettings.followerScale;
		return std::max(
			collectibleAttachmentRadius,
			itemSphere.radius + followerRadius * 1.25f);
	};
	const float collectibleConnectionRadius =
		m_localbsplayer.radius *
		collectibleSettings.connectionRadiusMultiplier;
	const float throwSelectionRadius =
		player::getThrowSelectionRadius();

	// =========================
   // タイトル画面
   // =========================
	if (m_isTitle)
	{
		auto& input = CInputManager::GetInstance();

		// 押した瞬間だけ開始。リザルトからのEnter長押しで再開させない。
		if (input.IsKeyTriggered(DIK_RETURN))
		{
			m_isTitle = false;
			m_floorIntro.start(m_stageSettings.intro);
			m_gameTimer.start();
		}

		// タイトル中はゲームを更新しない
		return;
	}

	// 開閉・決定したフレームもゲームへ入力を渡さず、全てのゲーム更新より先に止める。
	if (updatePauseMenu()) return;

	// デバッグ移動。0はテスト空間、1〜5は各階を初期状態から開始（タイトル・リザルトでは無効）。
	if (!ImGui::GetIO().WantCaptureKeyboard)
	{
		// Gを押した瞬間に、現在の回収数でクリア画面へ切り替える。
		if (CInputManager::GetInstance().IsKeyTriggered(DIK_G))
		{
			m_floorIntro.reset();
			m_exitConfirmationOpen = false;
			m_isResult = true;
			m_isClear = true;
			m_resultCollectedItemCount = getDeliveredItemCount();
			return;
		}
		for (int stageNumber = 0; stageNumber <= FINAL_STAGE_NUMBER; ++stageNumber)
		{
			if (CInputManager::GetInstance().IsKeyTriggered(stageNumber == 0 ? DIK_0 : DIK_1 + stageNumber - 1))
			{
				startStage(stageNumber);
				return;
			}
		}
	}

	// 開始演出だけ更新し、タイマー・移動・戦闘・入力による終了を停止する。
	if (m_floorIntro.isActive())
	{
		if (CInputManager::GetInstance().IsMouseTriggered(CInputManager::MOUSE_LEFT))
		{
			m_floorIntro.reset();
		}
		else
		{
			m_floorIntro.updateMicroseconds(deltatime);
		}
		// スキップに使ったクリックを投擲などのゲーム操作へ渡さない。
		return;
	}

	// 確認中は時間・戦闘・移動を停止し、Enterを通常の終了操作へ渡さない。
	if (m_exitConfirmationOpen)
	{
		auto& input = CInputManager::GetInstance();
		const auto& io = ImGui::GetIO();
		const int mouseX = input.GetMouseX();
		const int mouseY = input.GetMouseY();
		const bool mouseMoved = mouseX != m_exitConfirmationMouseX || mouseY != m_exitConfirmationMouseY;
		m_exitConfirmationMouseX = mouseX;
		m_exitConfirmationMouseY = mouseY;
		const bool clicked = !io.WantCaptureMouse && input.IsMouseTriggered(CInputManager::MOUSE_LEFT);
		bool clickedButton = false;
		// マウスを動かしたときだけ選択を変え、W/Sの選択を静止カーソルで上書きしない。
		if (!io.WantCaptureMouse && (mouseMoved || clicked))
		{
			const float width = static_cast<float>(Application::GetWidth());
			const float height = static_cast<float>(Application::GetHeight());
			for (bool proceed : {true, false})
			{
				if (containsExitConfirmationButton(getExitConfirmationButtonRect(width, height, proceed),
					static_cast<float>(mouseX), static_cast<float>(mouseY)))
				{
					m_exitConfirmationProceed = proceed;
					clickedButton = clicked;
					break;
				}
			}
		}
		if (!io.WantCaptureKeyboard && !clickedButton &&
			(input.IsKeyTriggered(DIK_W) || input.IsKeyTriggered(DIK_S)))
		{
			m_exitConfirmationProceed = !m_exitConfirmationProceed;
		}
		if (clickedButton || (!io.WantCaptureKeyboard && input.IsKeyTriggered(DIK_RETURN)))
		{
			respondToStageExitConfirmation(m_exitConfirmationProceed);
		}
		return;
	}

	// 制限時間はゲーム中だけ進める。Enterを押した瞬間もリザルトへ切り替える。
	if (m_stageNumber != 0) m_gameTimer.updateMicroseconds(deltatime);
	m_deliveryRewardNotice.updateMicroseconds(deltatime);
	if (tryFinishGame(CInputManager::GetInstance().IsKeyTriggered(DIK_RETURN)))
	{
		return;
	}

	// 撃破処理より先に更新し、このフレームで倒した敵の待ち時間を先に減らさない。
	for (auto& collectible : m_collectibleItems)
	{
		if (collectible) collectible->update(deltatime);
	}

	// Cキーを押した瞬間に、通常追従と見下ろし視点を切り替える。
	// デバッグUIへ文字入力中は誤操作を防ぐため切り替えない。
	if (!ImGui::GetIO().WantCaptureKeyboard &&
		CInputManager::GetInstance().IsKeyTriggered(DIK_C))
	{
		m_isTopDownCamera = !m_isTopDownCamera;
	}

	// 見下ろし中だけホイールで傾きを変える。上回転で真上、下回転で斜めへ動かす。
	const float cameraWheelSteps = m_pendingTopDownCameraWheelSteps;
	m_pendingTopDownCameraWheelSteps = 0.0f;
	if (m_isTopDownCamera &&
		!ImGui::GetIO().WantCaptureMouse &&
		std::abs(cameraWheelSteps) > 0.0001f)
	{
		m_topDownCameraAngleDegrees = Camera::clampTopDownAngle(
			m_topDownCameraAngleDegrees +
			cameraWheelSteps *
				cameraSettings.topDownWheelAngleStepDegrees);
	}

	updateRewardLaunches(deltatime);
	updateAttachedFollowerAttacks(deltatime);

	// 壁データを作る
	std::vector<WallData> walldatas{};
	std::vector<bool> wallJumpable;
	wallJumpable.reserve(WALLNUM);
	walldatas.reserve(WALLNUM);
	for (int wcnt = 0; wcnt < WALLNUM; ++wcnt)
	{
		const int breakableWallSlot = getBreakableWallSlot(wcnt);
		if (breakableWallSlot >= 0 &&
			m_breakableWallHealth[breakableWallSlot] <= 0)
		{
			continue;
		}

		if (m_walls[wcnt]->getwidth() <= 0.0f ||
			m_walls[wcnt]->getheight() <= 0.0f) continue;

		WallData wd;
		wd.depth = getWallDepth(wcnt, m_stageSettings);
		wd.height = m_walls[wcnt]->getheight();
		wd.width = m_walls[wcnt]->getwidth();
		wd.plane = m_walls[wcnt]->getEquation();
		wd.pos = m_walls[wcnt]->getSRT().pos;
		wd.rot = m_walls[wcnt]->getSRT().rot;
		wd.pwallobj = m_walls[wcnt].get();
		walldatas.push_back(wd);
		wallJumpable.push_back(breakableWallSlot >= 0);
	}

	// プレイヤー更新前の状態
	SRT beforePlayerSrt = m_player->getSRT();
	GM31::GE::Collision::BoundingSphere beforePlayerSphere =
		transformBSphere(m_localbsplayer, beforePlayerSrt);

	// 通常更新
	m_player->update(deltatime);

	// 更新後の移動量
	SRT afterPlayerSrt = m_player->getSRT();
	GM31::GE::Collision::BoundingSphere afterPlayerSphere =
		transformBSphere(m_localbsplayer, afterPlayerSrt);

	const Vector3 playerMove = afterPlayerSphere.center - beforePlayerSphere.center;

	// 壁滑りで位置を補正する前に、プレイヤーが実際に当たろうとした壁を取得する。
	// 接触開始時だけ火花を出し、壁へ押し続けても毎フレーム増殖しないようにする。
	std::vector<WallData> playerWallCheckData = walldatas;
	std::vector<WallCollision> playerWallCollisions =
		checkWallCollision(
			playerWallCheckData,
			beforePlayerSphere.radius,
			beforePlayerSphere.center,
			playerMove);

	std::array<uint8_t, WALLNUM> currentPlayerWallCollisionStates{};

	for (const WallCollision& collision : playerWallCollisions)
	{
		for (size_t wallIndex = 0;
			wallIndex < m_walls.size();
			++wallIndex)
		{
			if (collision.walldata.pwallobj != m_walls[wallIndex].get())
			{
				continue;
			}

			currentPlayerWallCollisionStates[wallIndex] = 1;

			if (!m_playerWallCollisionStates[wallIndex])
			{
				Vector3 sparkPosition = collision.intersectionPoint;
				Vector3 wallToPlayer =
					beforePlayerSphere.center - collision.intersectionPoint;

				// 壁面と完全に同じ位置を避け、火花を見えやすくする。
				sparkPosition.y += beforePlayerSphere.radius * 0.15f;
				m_collisionParticles.Emit(sparkPosition, wallToPlayer);
			}

			break;
		}
	}

	m_playerWallCollisionStates = currentPlayerWallCollisionStates;

	// 壁へ斜めに当たった場合は完全停止せず、壁に沿う方向へ滑らせる
	Vector3 playerSlidingMove = calculateWallSlidingMove(
		walldatas,
		beforePlayerSphere.radius,
		beforePlayerSphere.center,
		playerMove);

	SRT resolvedPlayerSrt = afterPlayerSrt;
	resolvedPlayerSrt.pos.x = beforePlayerSrt.pos.x + playerSlidingMove.x;
	resolvedPlayerSrt.pos.z = beforePlayerSrt.pos.z + playerSlidingMove.z;
	m_player->setSRT(resolvedPlayerSrt);

	// 9側の地形追従を残す
	{
		GM31::GE::Collision::BoundingSphere playerSphere =
			transformBSphere(m_localbsplayer, m_player->getSRT());

		SRT playerSrt = m_player->getSRT();
		playerSrt.pos.y = m_field->GetHeight2(playerSphere.center);
		m_player->setSRT(playerSrt);
	}


	// 生存中の敵専用の経路探索用データ。運搬経路の状態とは共有しない。
	std::vector<TransportNavigation::Wall> enemyNavigationWalls;
	enemyNavigationWalls.reserve(walldatas.size());
	for (size_t wallIndex = 0; wallIndex < walldatas.size(); ++wallIndex)
	{
		const auto& wallData = walldatas[wallIndex];
		enemyNavigationWalls.push_back({
			{ wallData.pos.x, wallData.pos.z },
			wallData.rot.y, wallData.width, wallData.depth, wallData.height,
			wallJumpable[wallIndex] }); // 除外済みの壁データと同じ順序。壊せる壁のみ。
	}

	m_player->updateHealth(deltatime);
    // 被水したフレームより後のゲーム時間だけを数える。ポーズ中は進まない。
    advanceFollowerEscapeTimers(deltatime);

	// ChaseEnemyは地上で追跡し、時間で上昇・非表示・再出現・落下を繰り返す。
	// 通常敵が標的を読む前に接触車を消し、消えた標的への参照を残さない。
	const auto chasePlayerSphere = transformBSphere(m_localbsplayer, m_player->getSRT());
	for (auto& chaseEnemy : m_chaseEnemies)
	{
        chaseEnemy->advanceCycle(deltatime);
        SRT cycleSrt = chaseEnemy->getSRT();
        cycleSrt.pos.y = m_field->GetHeight2(cycleSrt.pos) + chaseEnemy->groundOffset();
        chaseEnemy->setSRT(cycleSrt);
        // 再出現前後の地点を結んで接触判定しない。着地後の位置を移動の始点にする。
        if (!chaseEnemy->canTouchFollowers()) continue;
		const auto beforeSphere = transformBSphere(m_localbsplayer, chaseEnemy->getSRT());
		// 各ChaseEnemyの直前に作り直し、先の敵が消した車を対象へ残さない。
		std::vector<ChaseEnemy::FollowerTarget> chaseFollowers;
		chaseFollowers.reserve(m_followerCars.size());
		for (size_t followerIndex = 0; followerIndex < m_followerCars.size(); ++followerIndex)
		{
			if (!m_followerCars[followerIndex]) continue;
			const auto& state = m_followerCarStates[followerIndex];
			if (state.isThrown || state.isLaunchingReward()) continue;
			const bool attached = state.attachedCollectibleIndex >= 0 ||
				state.attachedEnemyIndex >= 0 || state.attachedBreakableWallSlot >= 0;
			if (!attached && !state.isWaitingForRecall) continue;
			chaseFollowers.push_back({ followerIndex,
				transformBSphere(m_localbsplayer, m_followerCars[followerIndex]->getSRT()),
				attached ? ChaseEnemy::FollowerPriority::Attached : ChaseEnemy::FollowerPriority::Waiting });
		}
		chaseEnemy->chaseTargets(deltatime, beforeSphere, chasePlayerSphere, chaseFollowers, enemyNavigationWalls);
		SRT chaseSrt = chaseEnemy->getSRT();
		chaseSrt.pos.y = m_field->GetHeight2(chaseSrt.pos);
		chaseEnemy->setSRT(chaseSrt);
		const auto afterSphere = transformBSphere(m_localbsplayer, chaseSrt);
		for (size_t followerIndex = 0; followerIndex < m_followerCars.size(); ++followerIndex)
		{
			if (!m_followerCars[followerIndex] || m_followerCarStates[followerIndex].isLaunchingReward()) continue;
			const auto followerSphere = transformBSphere(m_localbsplayer,
				m_followerCars[followerIndex]->getSRT());
			if (ChaseEnemy::touchesFollower(beforeSphere, afterSphere, followerSphere,
				enemyNavigationWalls)) removeFollower(followerIndex);
		}
        // 接触で消えた車を除外してから範囲攻撃する。壁を挟む車には届かない。
        std::vector<EnemyFollowerTarget> rangedTargets;
        rangedTargets.reserve(m_followerCars.size());
        for (size_t followerIndex = 0; followerIndex < m_followerCars.size(); ++followerIndex)
        {
            if (!m_followerCars[followerIndex] || m_followerCarStates[followerIndex].isLaunchingReward()) continue;
            rangedTargets.push_back({ static_cast<int>(followerIndex),
                transformBSphere(m_localbsplayer, m_followerCars[followerIndex]->getSRT()) });
        }
        const int attackedFollower = chaseEnemy->updateFollowerAttack(
            deltatime, afterSphere.center, rangedTargets, enemyNavigationWalls);
        if (attackedFollower >= 0) removeFollower(static_cast<size_t>(attackedFollower));
	}

	// 通常敵は待機、WanderEnemyは巡回し、全方向の視界へ入った対象を追跡する。
	const size_t bossCount = m_enemies.size();
	for (size_t bossIndex = 0; bossIndex < bossCount; ++bossIndex)
	{
		auto& bossEnemy = m_enemies[bossIndex];
        auto* breathEnemy = dynamic_cast<BreathEnemy*>(bossEnemy.get());
		const auto& enemySettings = bossEnemy->settings();
		if (m_bossEnemyHealth[bossIndex] <= 0)
		{
			// アイテム化後は敵AIも敵側の壁回避も更新しない。
			m_bossEnemyTargetIndices[bossIndex] = BOSS_TARGET_NONE;
			m_enemyChaseRoutes[bossIndex].reset();
			bossEnemy->stopMove();
			continue;
		}

        // 生存中の通常敵・WanderEnemyだけ更新。ポーズ中はここへ到達しない。
        bossEnemy->updateAttackAnimation(deltatime);
		const SRT beforeBossSrt = bossEnemy->getSRT();
		const GM31::GE::Collision::BoundingSphere beforeBossSphere =
			transformBSphere(m_localbsplayer, beforeBossSrt);
		int& targetIndex = m_bossEnemyTargetIndices[bossIndex];
		GM31::GE::Collision::BoundingSphere chaseTargetSphere{};
		bool hasChaseTarget = false;

		// 選択した対象の現在位置を読み込む。フォロワーを優先する選択は下で行う。
		auto loadChaseTarget =
			[&](int encodedTargetIndex)
		{
			if (encodedTargetIndex == BOSS_TARGET_PLAYER)
			{
				chaseTargetSphere =
					transformBSphere(m_localbsplayer, m_player->getSRT());
				return true;
			}

			if (encodedTargetIndex >= 0 &&
				encodedTargetIndex <
				static_cast<int>(m_followerCars.size()) &&
				m_followerCars[encodedTargetIndex])
			{
				chaseTargetSphere = transformBSphere(
					m_localbsplayer,
					m_followerCars[encodedTargetIndex]->getSRT());
				return true;
			}

			return false;
		};

		std::vector<EnemyFollowerTarget> followerTargets;
		followerTargets.reserve(m_followerCars.size());
		for (size_t followerIndex = 0; followerIndex < m_followerCars.size(); ++followerIndex)
		{
			if (!m_followerCars[followerIndex] || m_followerCarStates[followerIndex].isLaunchingReward()) continue;
            if (breathEnemy && m_followerCarStates[followerIndex].isFleeing) continue;
			followerTargets.push_back({ static_cast<int>(followerIndex),
				transformBSphere(m_localbsplayer, m_followerCars[followerIndex]->getSRT()) });
		}
		// 接続位置はワールド座標で固定されるので、現在の正面に最も近い車を選ぶ。
		const auto selectAttachedTarget = [&]()
		{
			if (bossEnemy->isAirborne()) return BOSS_TARGET_NONE;
			const float forwardX = -std::sin(beforeBossSrt.rot.y);
			const float forwardZ = -std::cos(beforeBossSrt.rot.y);
			float bestAlignment = -2.0f;
			int selected = BOSS_TARGET_NONE;
			int attachedCount = 0;
			for (const auto& target : followerTargets)
			{
				const auto& state = m_followerCarStates[target.index];
				if (state.attachedEnemyIndex != static_cast<int>(bossIndex)) continue;
				++attachedCount;
				const Vector3 direction = normalizeXZ(state.combatAttachmentOffset);
				// ジャンプ中に車体の中心へ重なった接続車には向きがない。
				if (direction.x == 0.0f && direction.z == 0.0f) continue;
				const float alignment = direction.x * forwardX + direction.z * forwardZ;
				if (alignment > bestAlignment)
				{
					bestAlignment = alignment;
					selected = target.index;
				}
			}
			return attachedCount >= 2 ? selected : BOSS_TARGET_NONE;
		};
		int attachedTarget = BOSS_TARGET_NONE;
		if (!bossEnemy->isReturningHome())
		{
            const int attackedFollower = breathEnemy ? -1 : bossEnemy->updateFollowerAttack(
                deltatime, beforeBossSphere.center, followerTargets, enemyNavigationWalls);
			if (attackedFollower >= 0)
			{
				removeFollower(static_cast<size_t>(attackedFollower));
				followerTargets.erase(std::remove_if(followerTargets.begin(), followerTargets.end(),
					[&](const EnemyFollowerTarget& target) { return target.index == attackedFollower; }),
					followerTargets.end());
			}
			attachedTarget = selectAttachedTarget();
			if (breathEnemy)
			{
				const auto hits = breathEnemy->updateBreath(deltatime, beforeBossSphere,
					followerTargets, enemyNavigationWalls, attachedTarget);
				if (!hits.empty())
				{
					for (int hit : hits) startFollowerEscape(static_cast<size_t>(hit));
					followerTargets.erase(std::remove_if(followerTargets.begin(), followerTargets.end(),
						[&](const EnemyFollowerTarget& target) {
							return m_followerCarStates[target.index].isFleeing;
						}), followerTargets.end());
					attachedTarget = selectAttachedTarget();
				}
			}
			const int nextTarget = attachedTarget >= 0 ? attachedTarget : (breathEnemy
				? breathEnemy->selectFollowerTarget(targetIndex, beforeBossSphere.center, followerTargets)
				: enemy::selectChaseTarget(targetIndex, beforeBossSphere.center,
					transformBSphere(m_localbsplayer, m_player->getSRT()), followerTargets,
					bossEnemy->visionRange(), bossEnemy->chaseReleaseDistance()));
			if (nextTarget != targetIndex) m_enemyChaseRoutes[bossIndex].reset();
			targetIndex = nextTarget;
			hasChaseTarget = loadChaseTarget(targetIndex);
		}
		else
		{
            if (breathEnemy)
                for (int hit : breathEnemy->updateBreath(deltatime, beforeBossSphere,
                    followerTargets, enemyNavigationWalls)) startFollowerEscape(static_cast<size_t>(hit));
			targetIndex = BOSS_TARGET_NONE;
		}

		if (!hasChaseTarget)
		{
			// 対象が解除距離外・消滅したら初期位置へ帰還する。
			m_enemyChaseRoutes[bossIndex].reset();
			bossEnemy->setWallAvoidSide(0);
		}

		SRT afterBossSrt = beforeBossSrt;
        if (breathEnemy) afterBossSrt.rot.y = breathEnemy->getSRT().rot.y;
		const float bossFrameScale = std::clamp(
			static_cast<float>(deltatime) / (1000.0f / 60.0f),
			0.0f,
			4.0f);
		// 接続車は敵と一緒に移動するため、複数接続中はその場を追跡の到着点にする。
		const auto* navigationTarget = attachedTarget >= 0 ? &beforeBossSphere :
			(hasChaseTarget ? &chaseTargetSphere : nullptr);
		const TransportNavigation::Point routeMove = bossEnemy->navigate(
			deltatime, beforeBossSphere, navigationTarget,
			enemyNavigationWalls, m_enemyChaseRoutes[bossIndex]);
		Vector3 jumpStartPosition;
		if (bossEnemy->consumeJumpStart(jumpStartPosition))
		{
			// 接続車は離陸地点で呼び戻し待ちにし、継続攻撃も解除する。
			for (size_t followerIndex = 0; followerIndex < m_followerCars.size(); ++followerIndex)
			{
				if (!m_followerCars[followerIndex] ||
					m_followerCarStates[followerIndex].attachedEnemyIndex != static_cast<int>(bossIndex)) continue;
				releaseCombatFollower(followerIndex, true);
				auto waitingSrt = m_followerCars[followerIndex]->getSRT();
				waitingSrt.pos = jumpStartPosition;
				waitingSrt.pos.y = m_field->GetHeight2(waitingSrt.pos);
				m_followerCars[followerIndex]->setSRT(waitingSrt);
			}
		}
		const Vector3 bossMove(routeMove.x, 0.0f, routeMove.z);

		// 壁角の経由地点まで進む。見た目の回転を移動へ戻さず、左右の揺れを防ぐ。
		// 接触時の火花は残すが、追加の壁押し出し・回避回転は行わない。
		const bool wasBossWallHit = bossEnemy->isWallHit();
		std::vector<WallCollision> bossWallCollisions =
			checkWallCollision(
				walldatas,
				beforeBossSphere.radius,
				beforeBossSphere.center,
				bossMove);
		const bool bossHitWall = !bossWallCollisions.empty();

		if (bossHitWall && !wasBossWallHit)
		{
			const WallCollision& bossWallCollision =
				bossWallCollisions.front();
			Vector3 wallToBoss =
				beforeBossSphere.center -
				bossWallCollision.intersectionPoint;
			wallToBoss.y = 0.0f;

			if (lengthXZ(wallToBoss) <= 0.0001f)
			{
				wallToBoss = bossMove * -1.0f;
			}

			Vector3 sparkPosition =
				bossWallCollision.intersectionPoint;
			sparkPosition.y += beforeBossSphere.radius * 0.15f;
			m_collisionParticles.Emit(
				sparkPosition,
				wallToBoss);
		}

		const Vector3 facingDirection = attachedTarget >= 0
			? m_followerCarStates[attachedTarget].combatAttachmentOffset : bossMove;
		const bool breathAimLocked = breathEnemy &&
			(breathEnemy->phase() == BreathEnemy::Phase::Windup ||
				breathEnemy->phase() == BreathEnemy::Phase::Spraying);
		if (!breathAimLocked && lengthXZ(facingDirection) > 0.0001f)
		{
			const float targetRotation =
				std::atan2(-facingDirection.x, -facingDirection.z);
			float rotationDifference =
				targetRotation - afterBossSrt.rot.y;
			while (rotationDifference > PI)
			{
				rotationDifference -= PI * 2.0f;
			}
			while (rotationDifference < -PI)
			{
				rotationDifference += PI * 2.0f;
			}

			// 複数接続中は正面の接続車、それ以外は移動方向へ回転する。
			const float turnRate = 1.0f -
				std::pow(1.0f - std::clamp(enemySettings.turnRate, 0.0f, 1.0f), bossFrameScale);
			afterBossSrt.rot.y = std::remainder(
				afterBossSrt.rot.y + rotationDifference * turnRate,
				PI * 2.0f);
		}

		afterBossSrt.pos.x = beforeBossSrt.pos.x + bossMove.x;
		afterBossSrt.pos.z = beforeBossSrt.pos.z + bossMove.z;
		afterBossSrt.pos.y = m_field->GetHeight2(afterBossSrt.pos) + bossEnemy->groundOffset();
		bossEnemy->setMove(bossMove);
		bossEnemy->setSRT(afterBossSrt);

		const GM31::GE::Collision::BoundingSphere updatedBossSphere =
			transformBSphere(m_localbsplayer, afterBossSrt);
		bossEnemy->setWallHit(
			bossHitWall ||
			hasWallCollision(
				walldatas,
				updatedBossSphere.radius,
				updatedBossSphere.center,
				Vector3(0, 0, 0)));
	}

    updatePlayerContactDamage(beforePlayerSphere, enemyNavigationWalls);
    if (m_player->isDead() && m_stageNumber != 0) { tryFinishGame(); return; }

	// プレイヤー後方に、10台が固まって集まる中心位置を作る。
	const float frameScale = std::clamp(
		static_cast<float>(deltatime) / (1000.0f / 60.0f),
		0.0f,
		4.0f);
	const SRT currentPlayerSrt = m_player->getSRT();
	const Vector3 currentPlayerPosition = currentPlayerSrt.pos;
	const Vector3 playerBackDirection(
		std::sin(currentPlayerSrt.rot.y),
		0.0f,
		std::cos(currentPlayerSrt.rot.y));
	const Vector3 followGroupCenter =
		currentPlayerPosition +
		playerBackDirection * followerSettings.followDistance;

	// 赤い投擲・自動呼び戻し範囲は常時表示する。
	auto& gameplayInput = CInputManager::GetInstance();
	const bool isGameplayMouseInput = !ImGui::GetIO().WantCaptureMouse;
	m_isThrowRangeVisible = true;
	m_isRecallRangeVisible =
		isGameplayMouseInput &&
		(gameplayInput.IsMouseTriggered(CInputManager::MOUSE_RIGHT) ||
			gameplayInput.IsMousePressed(CInputManager::MOUSE_RIGHT));

	// 青い遠距離呼び戻しサークルの中心をマウス位置へ合わせる。
	// プレイヤーから中心までの距離は、投擲ガイドと同じ最大距離に制限する。
	m_recallAimPosition = currentPlayerPosition;
	if (m_isRecallRangeVisible)
	{
		const GM31::GE::Collision::BoundingSphere playerSphere =
			transformBSphere(m_localbsplayer, currentPlayerSrt);
		const float launchOffsetDistance =
			playerSphere.radius * throwSettings.launchOffsetRadiusMultiplier;
		const float maximumFlightDistance =
			calculateMaximumThrowDistance(
				throwSettings.throwHorizontalSpeed,
				throwSettings.throwVerticalSpeed,
				throwSettings.throwGravity,
				playerSphere.radius * throwSettings.launchHeightRadiusMultiplier);
		const float maximumThrowDistance =
			launchOffsetDistance + maximumFlightDistance;

		Vector3 mouseGroundPosition;
		if (calculateMouseGroundPosition(
			gameplayInput,
			m_camera,
			currentPlayerPosition.y,
			mouseGroundPosition))
		{
			Vector3 playerToRecall =
				mouseGroundPosition - currentPlayerPosition;
			playerToRecall.y = 0.0f;
			const float requestedDistance = lengthXZ(playerToRecall);
			const float limitedDistance = std::min(
				requestedDistance,
				maximumThrowDistance);
			const Vector3 recallDirection = normalizeXZ(playerToRecall);

			if (lengthXZ(recallDirection) > 0.0001f)
			{
				m_recallAimPosition =
					currentPlayerPosition +
					recallDirection * limitedDistance;
			}
		}

		m_recallAimPosition.y =
			m_field->GetHeight2(m_recallAimPosition);
	}

	// 左ボタンを押した瞬間に、範囲内の追従車から最も近い1台を固定する。
	if (gameplayInput.IsMouseTriggered(CInputManager::MOUSE_LEFT) &&
		isGameplayMouseInput)
	{
		m_isAimingThrow = false;
		m_aimedFollowerIndex = -1;

		size_t nearestFollowerIndex = m_followerCars.size();
		float nearestDistanceSquared =
			std::numeric_limits<float>::max();
		const float throwSelectionRadiusSquared =
			throwSelectionRadius * throwSelectionRadius;

		for (size_t followerIndex = 0;
			followerIndex < m_followerCars.size();
			++followerIndex)
		{
			if (!m_followerCars[followerIndex]) continue;
			if (m_followerCarStates[followerIndex].isFleeing ||
                m_followerCarStates[followerIndex].isThrown ||
				m_followerCarStates[followerIndex].isWaitingForRecall ||
				m_followerCarStates[followerIndex].attachedCollectibleIndex >= 0 ||
				m_followerCarStates[followerIndex].attachedEnemyIndex >= 0 ||
				m_followerCarStates[followerIndex].attachedBreakableWallSlot >= 0)
			{
				continue;
			}

			Vector3 playerToFollower =
				m_followerCars[followerIndex]->getSRT().pos -
				currentPlayerPosition;
			playerToFollower.y = 0.0f;

			const float distanceSquared =
				playerToFollower.x * playerToFollower.x +
				playerToFollower.z * playerToFollower.z;

			// 赤い円の外側にいるフォロワーは投擲候補にしない。
			if (distanceSquared > throwSelectionRadiusSquared)
			{
				continue;
			}

			if (distanceSquared < nearestDistanceSquared)
			{
				nearestDistanceSquared = distanceSquared;
				nearestFollowerIndex = followerIndex;
			}
		}

		if (nearestFollowerIndex < m_followerCars.size())
		{
			m_isAimingThrow = true;
			m_aimedFollowerIndex =
				static_cast<int>(nearestFollowerIndex);

			const GM31::GE::Collision::BoundingSphere playerSphere =
				transformBSphere(m_localbsplayer, currentPlayerSrt);
			const float launchOffsetDistance =
				playerSphere.radius * throwSettings.launchOffsetRadiusMultiplier;
			const float maximumFlightDistance =
				calculateMaximumThrowDistance(
					throwSettings.throwHorizontalSpeed,
					throwSettings.throwVerticalSpeed,
					throwSettings.throwGravity,
					playerSphere.radius * throwSettings.launchHeightRadiusMultiplier);
			const float maximumThrowDistance =
				launchOffsetDistance + maximumFlightDistance;
			const Vector3 playerForward = normalizeXZ(Vector3(
				-std::sin(currentPlayerSrt.rot.y),
				0.0f,
				-std::cos(currentPlayerSrt.rot.y)));

			// マウス位置を取得できない場合も、従来と同じ最大距離を初期値にする。
			m_throwAimPosition =
				currentPlayerPosition +
				playerForward * maximumThrowDistance;
			m_throwAimPosition.y =
				m_field->GetHeight2(m_throwAimPosition);
		}
	}

	// 未押下時も投擲ガイドを表示できるよう、マウスが示す地面上の位置を常時更新する。
	if (isGameplayMouseInput)
	{
		const SRT aimingPlayerSrt = m_player->getSRT();
		const GM31::GE::Collision::BoundingSphere playerSphere =
			transformBSphere(m_localbsplayer, aimingPlayerSrt);
		const float launchOffsetDistance =
			playerSphere.radius * throwSettings.launchOffsetRadiusMultiplier;
		const float maximumFlightDistance =
			calculateMaximumThrowDistance(
				throwSettings.throwHorizontalSpeed,
				throwSettings.throwVerticalSpeed,
				throwSettings.throwGravity,
				playerSphere.radius * throwSettings.launchHeightRadiusMultiplier);
		const float maximumThrowDistance =
			launchOffsetDistance + maximumFlightDistance;
		const Vector3 playerForward = normalizeXZ(Vector3(
			-std::sin(aimingPlayerSrt.rot.y),
			0.0f,
			-std::cos(aimingPlayerSrt.rot.y)));

		// マウス位置を取得できない場合は、プレイヤー正面の最大距離を表示する。
		m_throwAimPosition =
			aimingPlayerSrt.pos + playerForward * maximumThrowDistance;
		m_throwAimPosition.y =
			m_field->GetHeight2(m_throwAimPosition);

		Vector3 mouseGroundPosition;
		if (calculateMouseGroundPosition(
			gameplayInput,
			m_camera,
			aimingPlayerSrt.pos.y,
			mouseGroundPosition))
		{
			Vector3 playerToAim =
				mouseGroundPosition - aimingPlayerSrt.pos;
			playerToAim.y = 0.0f;
			const float requestedDistance = lengthXZ(playerToAim);
			const float limitedDistance = std::min(
				requestedDistance,
				maximumThrowDistance);
			Vector3 aimDirection = normalizeXZ(playerToAim);

			if (lengthXZ(aimDirection) <= 0.0001f)
			{
				aimDirection = normalizeXZ(Vector3(
					-std::sin(aimingPlayerSrt.rot.y),
					0.0f,
					-std::cos(aimingPlayerSrt.rot.y)));
			}

			m_throwAimPosition =
				aimingPlayerSrt.pos +
				aimDirection * limitedDistance;
			m_throwAimPosition.y =
				m_field->GetHeight2(m_throwAimPosition);
		}
	}

	// 左ボタンを離した瞬間に、選んだ距離に合わせて水平速度を弱めて投げる。
	if (m_isAimingThrow &&
		gameplayInput.IsMouseReleased(CInputManager::MOUSE_LEFT))
	{
		const int aimedFollowerIndex = m_aimedFollowerIndex;
		const bool canThrow =
			aimedFollowerIndex >= 0 &&
			aimedFollowerIndex < static_cast<int>(m_followerCars.size()) &&
			m_followerCars[aimedFollowerIndex] &&
			!m_followerCarStates[aimedFollowerIndex].isThrown &&
            !m_followerCarStates[aimedFollowerIndex].isFleeing &&
			!m_followerCarStates[aimedFollowerIndex].isWaitingForRecall &&
			m_followerCarStates[aimedFollowerIndex].attachedCollectibleIndex < 0 &&
			m_followerCarStates[aimedFollowerIndex].attachedEnemyIndex < 0 &&
			m_followerCarStates[aimedFollowerIndex].attachedBreakableWallSlot < 0 &&
			!ImGui::GetIO().WantCaptureMouse;

		if (canThrow)
		{
			SRT playerSrt = m_player->getSRT();
			GM31::GE::Collision::BoundingSphere playerSphere =
				transformBSphere(m_localbsplayer, playerSrt);
			const float launchOffsetDistance =
				playerSphere.radius * throwSettings.launchOffsetRadiusMultiplier;
			const float maximumFlightDistance =
				calculateMaximumThrowDistance(
					throwSettings.throwHorizontalSpeed,
					throwSettings.throwVerticalSpeed,
					throwSettings.throwGravity,
					playerSphere.radius * throwSettings.launchHeightRadiusMultiplier);
			const float maximumThrowDistance =
				launchOffsetDistance + maximumFlightDistance;

			Vector3 playerToAim =
				m_throwAimPosition - playerSrt.pos;
			playerToAim.y = 0.0f;
			const float selectedThrowDistance = std::min(
				lengthXZ(playerToAim),
				maximumThrowDistance);
			Vector3 throwDirection = normalizeXZ(playerToAim);

			if (lengthXZ(throwDirection) <= 0.0001f)
			{
				throwDirection = normalizeXZ(Vector3(
					-std::sin(playerSrt.rot.y),
					0.0f,
					-std::cos(playerSrt.rot.y)));
			}

			// 目標までの距離から持ち上げ位置を引き、実際の飛行距離だけで初速を決める。
			const float selectedLaunchDistance = std::min(
				launchOffsetDistance,
				selectedThrowDistance);
			const float selectedFlightDistance = std::max(
				selectedThrowDistance - selectedLaunchDistance,
				0.0f);
			const float distanceRate =
				(maximumFlightDistance > 0.0001f)
				? std::clamp(
					selectedFlightDistance / maximumFlightDistance,
					0.0f,
					1.0f)
				: 0.0f;

			FollowerCarState& followerState =
				m_followerCarStates[aimedFollowerIndex];
			followerState.isThrown = true;
			followerState.isWaitingForRecall = false;
			followerState.attachedCollectibleIndex = -1;
			followerState.hasDamagedBossThisThrow.assign(m_enemies.size(), false);
			followerState.hasDamagedBreakableWallThisThrow.fill(false);
			followerState.throwTime = 0.0f;
			m_followerAvoidSides[aimedFollowerIndex] = 0;
			followerState.throwVelocity =
				throwDirection *
				(throwSettings.throwHorizontalSpeed * distanceRate);
			followerState.throwVelocity.y =
				throwSettings.throwVerticalSpeed;

			// 手前を選んだ場合は持ち上げ位置も縮め、照準地点と着地点を合わせる。
			Vector3 launchMove =
				throwDirection * selectedLaunchDistance;
			launchMove = calculateWallSlidingMove(
				walldatas,
				playerSphere.radius,
				playerSphere.center,
				launchMove);

			SRT thrownCarSrt =
				m_followerCars[aimedFollowerIndex]->getSRT();
			thrownCarSrt.pos.x = playerSrt.pos.x + launchMove.x;
			thrownCarSrt.pos.z = playerSrt.pos.z + launchMove.z;
			thrownCarSrt.pos.y =
				playerSrt.pos.y + playerSphere.radius * throwSettings.launchHeightRadiusMultiplier;
			thrownCarSrt.rot = playerSrt.rot;
			m_followerCars[aimedFollowerIndex]->setSRT(thrownCarSrt);
			m_followerCars[aimedFollowerIndex]->setMove(
				followerState.throwVelocity);
		}

		m_isAimingThrow = false;
		m_aimedFollowerIndex = -1;
	}

	// 黄色サークル内へ入った待機車を、投擲の直撃なしでもアイテムへ接続する。
	// プレイヤーの赤・青サークルより先に判定し、重なった場合はアイテム接続を優先する。
	const float collectibleConnectionRadiusSquared =
		collectibleConnectionRadius * collectibleConnectionRadius;
	for (size_t collectibleIndex = 0;
		collectibleIndex < m_collectibleItems.size();
		++collectibleIndex)
	{
		auto& collectible = m_collectibleItems[collectibleIndex];
		if (!collectible || !collectible->isAcceptingFollowers())
		{
			continue;
		}

		const Vector3 collectiblePosition = collectible->getSRT().pos;
		for (size_t followerIndex = 0;
			followerIndex < m_followerCars.size();
			++followerIndex)
		{
			if (!m_followerCars[followerIndex]) continue;
			FollowerCarState& followerState =
				m_followerCarStates[followerIndex];
			if (!followerState.isWaitingForRecall ||
				followerState.isLaunchingReward() ||
				followerState.isThrown ||
				followerState.attachedCollectibleIndex >= 0)
			{
				continue;
			}

			Vector3 itemToFollower =
				m_followerCars[followerIndex]->getSRT().pos -
				collectiblePosition;
			itemToFollower.y = 0.0f;
			const float distanceSquared =
				itemToFollower.x * itemToFollower.x +
				itemToFollower.z * itemToFollower.z;
			if (distanceSquared > collectibleConnectionRadiusSquared ||
				!collectible->tryAttachFollower(followerIndex))
			{
				continue;
			}

			followerState.isThrown = false;
			followerState.isWaitingForRecall = false;
			followerState.attachedCollectibleIndex =
				static_cast<int>(collectibleIndex);
			followerState.throwVelocity = Vector3(0, 0, 0);
			followerState.throwTime = 0.0f;
			m_followerAvoidSides[followerIndex] = 0;

			SRT followerSrt = m_followerCars[followerIndex]->getSRT();
			followerSrt.pos =
				collectible->getAttachmentPosition(
					followerIndex,
					getCollectibleAttachmentRadius(*collectible));
			followerSrt.pos.y = m_field->GetHeight2(followerSrt.pos);
			followerSrt.rot = collectible->getSRT().rot;
			m_followerCars[followerIndex]->setSRT(followerSrt);
			m_followerCars[followerIndex]->stopMove();
			m_followerCars[followerIndex]->setWallHit(false);
		}
	}

	// 指定した中心と範囲内で待機している車をまとめて追従状態へ戻す。
	auto recallWaitingFollowersInRange =
		[&](const Vector3& recallCenter, float recallRadius, bool recallCombat = false)
	{
		const float recallRadiusSquared = recallRadius * recallRadius;

		for (size_t followerIndex = 0;
			followerIndex < m_followerCars.size();
			++followerIndex)
		{
			if (!m_followerCars[followerIndex]) continue;
			FollowerCarState& followerState =
				m_followerCarStates[followerIndex];
			if (followerState.isLaunchingReward()) continue;
            if (followerState.isFleeing && !recallCombat) continue;
			if (!followerState.isWaitingForRecall &&
				!(recallCombat && (followerState.isFleeing || followerState.attachedEnemyIndex >= 0 ||
					followerState.attachedBreakableWallSlot >= 0)))
			{
				continue;
			}

            const auto recallFollowerSphere = transformBSphere(m_localbsplayer,
                m_followerCars[followerIndex]->getSRT());
            Vector3 recallCenterToFollower =
                (followerState.isFleeing ? recallFollowerSphere.center :
                    m_followerCars[followerIndex]->getSRT().pos) - recallCenter;
			recallCenterToFollower.y = 0.0f;
			const float distanceSquared =
				recallCenterToFollower.x * recallCenterToFollower.x +
				recallCenterToFollower.z * recallCenterToFollower.z;

            // 青サークルは逃走車の車体に触れれば救出する。赤の自動回収では解除しない。
            float contactRadiusSquared = recallRadiusSquared;
            if (followerState.isFleeing)
            {
                const float contactRadius = recallRadius + recallFollowerSphere.radius;
                contactRadiusSquared = contactRadius * contactRadius;
            }
            if (distanceSquared <= contactRadiusSquared)
            {
                releaseCombatFollower(followerIndex, false);
                followerState.isFleeing = false;
                followerState.fleeDirection = Vector3(0, 0, 0);
                followerState.fleeRemainingMicroseconds = 0;
				followerState.isWaitingForRecall = false;
				followerState.throwVelocity = Vector3(0, 0, 0);
				followerState.throwTime = 0.0f;
				m_followerAvoidSides[followerIndex] = 0;
				m_followerCars[followerIndex]->stopMove();
			}
		}
	};

	// 赤いサークル内の待機車は、入力なしで常に呼び戻す。
	recallWaitingFollowersInRange(
		currentPlayerPosition,
		throwSelectionRadius);

	// 右クリック中は、黄色サークルと同じ半径から最大半径まで青サークルを広げる。
	// 呼び戻し判定にも、現在描画されている青サークルと同じ半径を使う。
	const uint32_t longRecallHoldTimeMs =
		gameplayInput.GetMouseHoldTime(CInputManager::MOUSE_RIGHT);
	const float minimumLongRecallRadius =
		m_localbsplayer.radius * LONG_RECALL_MIN_RADIUS_MULTIPLIER;
	const float maximumLongRecallRadius =
		throwSelectionRadius * LONG_RECALL_RADIUS_MULTIPLIER;
	const float longRecallRadius =
		calculateExpandingRecallRadius(
			longRecallHoldTimeMs,
			minimumLongRecallRadius,
			maximumLongRecallRadius);
	const bool isLongRecallActive =
		m_isRecallRangeVisible &&
		longRecallHoldTimeMs >= FOLLOWER_RECALL_HOLD_TIME_MS;
	if (isLongRecallActive)
	{
		recallWaitingFollowersInRange(
			m_recallAimPosition,
			longRecallRadius, true);

		// 青サークルが接続車のいるアイテムへ触れた場合、その場へ置いて接続車を呼び戻す。
		// 必要台数に達する前も対象にし、プレイヤー中心の赤サークルでは解除しない。
		for (auto& collectible : m_collectibleItems)
		{
			if (!collectible ||
				collectible->isDelivered() ||
				collectible->getAttachedFollowerCount() <= 0)
			{
				continue;
			}

			const GM31::GE::Collision::BoundingSphere collectibleSphere =
				transformBSphere(
					getCollectibleLocalSphere(
						*collectible,
						m_localbscollectible,
						m_localbsplayer),
					collectible->getSRT());
			Vector3 recallToCollectible =
				collectibleSphere.center - m_recallAimPosition;
			recallToCollectible.y = 0.0f;
			const float overlapDistance =
				longRecallRadius + collectibleSphere.radius;
			const float distanceSquared =
				recallToCollectible.x * recallToCollectible.x +
				recallToCollectible.z * recallToCollectible.z;
			if (distanceSquared > overlapDistance * overlapDistance)
			{
				continue;
			}

			const std::vector<size_t> releasedFollowerIndices =
				collectible->cancelTransportAndReleaseFollowers();
			for (const size_t followerIndex : releasedFollowerIndices)
			{
				if (followerIndex >= m_followerCars.size() || !m_followerCars[followerIndex])
				{
					continue;
				}

				FollowerCarState& followerState =
					m_followerCarStates[followerIndex];
				followerState.isThrown = false;
				followerState.isWaitingForRecall = false;
				followerState.attachedCollectibleIndex = -1;
				followerState.throwVelocity = Vector3(0, 0, 0);
				followerState.throwTime = 0.0f;
				m_followerAvoidSides[followerIndex] = 0;
				m_followerCars[followerIndex]->stopMove();
				m_followerCars[followerIndex]->setWallHit(false);
			}
		}
	}

	// 必要台数が揃ったアイテムをリスポーン地点へ運び、到着した車を待機状態にする。
	// 必要台数から最大台数まで、車が1台増えるごとに通常速度から満載速度へ段階的に上げる。
	std::vector<TransportNavigation::Wall> transportWalls;
	transportWalls.reserve(walldatas.size());
	for (const auto& wallData : walldatas)
	{
		transportWalls.push_back({ { wallData.pos.x, wallData.pos.z },
			wallData.rot.y, wallData.width, wallData.depth });
	}
	m_collectibleTransportRoutes.resize(m_collectibleItems.size());
	for (size_t collectibleIndex = 0;
		collectibleIndex < m_collectibleItems.size();
		++collectibleIndex)
	{
		auto& collectible = m_collectibleItems[collectibleIndex];
		auto& route = m_collectibleTransportRoutes[collectibleIndex];
		if (!collectible || !collectible->isTransporting())
		{
			route.reset();
			continue;
		}

		const int requiredFollowerCount =
			std::max(collectible->getRequiredFollowerCount(), 1);
		const int additionalFollowerCapacity =
			std::max(
				collectible->getMaximumFollowerCount() -
					requiredFollowerCount,
				1);
		const int additionalFollowerCount =
			std::max(
				0,
				std::min(
					collectible->getAttachedFollowerCount() -
						requiredFollowerCount,
					additionalFollowerCapacity));
		const float additionalFollowerRatio =
			static_cast<float>(additionalFollowerCount) /
			static_cast<float>(additionalFollowerCapacity);
		const float progressiveSpeedMultiplier =
			1.0f +
			(collectibleSettings.fullCapacitySpeedMultiplier - 1.0f) *
				additionalFollowerRatio;
		const float currentTransportSpeedMultiplier =
			collectibleSettings.transportSpeedMultiplier *
			progressiveSpeedMultiplier;
		const float collectibleTransportMoveDistance =
			followerSettings.followMaxSpeed *
			currentTransportSpeedMultiplier *
			frameScale;

		// 接続車も含む円が通れる経路を保存し、壁角・狭い通路でも同じ経路を進む。
		// モデル境界球の中心ずれも半径へ含め、アイテム原点を経路の中心にする。
		const SRT transportSrt = collectible->getSRT();
		const auto& localSphere = getCollectibleLocalSphere(
			*collectible, m_localbscollectible, m_localbsplayer);
		const float itemScale = std::max({ transportSrt.scale.x,
			transportSrt.scale.y, transportSrt.scale.z });
		const float transportRadius = std::max(
			(localSphere.radius + lengthXZ(localSphere.center)) * itemScale,
			getCollectibleAttachmentRadius(*collectible) +
				(m_localbsplayer.radius + lengthXZ(m_localbsplayer.center)) *
				followerSettings.followerScale);
		// 壁が壊れたり配置が変われば経路を再計算する。待機中には移動しない。
		const TransportNavigation::Point routeMove = route.nextMove(
			{ transportSrt.pos.x, transportSrt.pos.z },
			{ m_playerRespawnPosition.x, m_playerRespawnPosition.z },
			transportRadius, collectibleTransportMoveDistance, transportWalls);
		const Vector3 resolvedTransportMove(routeMove.x, 0.0f, routeMove.z);

		const bool delivered =
			collectible->updateTransport(
				m_playerRespawnPosition,
				resolvedTransportMove);

		SRT collectibleSrt = collectible->getSRT();
		collectibleSrt.pos.y =
			m_field->GetHeight2(collectibleSrt.pos);
		collectible->setSRT(collectibleSrt);

		if (!delivered)
		{
			continue;
		}

		// 納品が成立した1回だけ、Timer.cppで設定した秒数を追加する。
		const auto timerBeforeReward = m_gameTimer.getRemainingMilliseconds();
		m_gameTimer.addSeconds(Timer::getSettings().deliveryBonusSeconds);

		for (const size_t followerIndex :
			collectible->getAttachedFollowerIndices())
		{
			if (followerIndex >= m_followerCars.size() || !m_followerCars[followerIndex])
			{
				continue;
			}

			SRT followerSrt = m_followerCars[followerIndex]->getSRT();
			followerSrt.pos =
				collectible->getAttachmentPosition(
					followerIndex,
					getCollectibleAttachmentRadius(*collectible));
			followerSrt.pos.y =
				m_field->GetHeight2(followerSrt.pos);
			followerSrt.rot = collectibleSrt.rot;
			m_followerCars[followerIndex]->setSRT(followerSrt);
			m_followerCars[followerIndex]->stopMove();

			FollowerCarState& followerState =
				m_followerCarStates[followerIndex];
			followerState.isThrown = false;
			followerState.isWaitingForRecall = true;
			followerState.attachedCollectibleIndex = -1;
			followerState.throwVelocity = Vector3(0, 0, 0);
			followerState.throwTime = 0.0f;
			m_followerAvoidSides[followerIndex] = 0;
		}

		// 納品時に必要最低台数分を上限まで追加し、実際の増加数を表示する。
		// 接続台数には依存しない。運搬に使った車は上で解放し、そのまま残す。
		const auto followersBeforeReward = m_followerCars.size();
		spawnFollowerCars(requiredFollowerCount,
			m_playerRespawnPosition, collectibleSrt.rot, true);
		const size_t addedFollowers = m_followerCars.size() - followersBeforeReward;
		for (size_t i = followersBeforeReward; i < m_followerCars.size(); ++i)
		{
			m_followerCarStates[i].rewardLaunchRemainingMicroseconds =
				CollectibleItem::DELIVERY_ABSORB_DURATION_MICROSECONDS + REWARD_LAUNCH_DURATION_MICROSECONDS;
		}
		m_totalFollowersAdded += addedFollowers;
		m_deliveryRewardNotice.add(addedFollowers,
			(m_gameTimer.getRemainingMilliseconds() - timerBeforeReward) / 1000);
	}

	// 投擲中・待機中・収集アイテムへ接続中の車を隊列から除外する。
	// 待機車は自動または遠距離呼び戻し後、次のフレームから隊列へ加わる。
	size_t nextFollowerFormationIndex = 0;
	for (size_t followerIndex = 0;
		followerIndex < m_followerCars.size();
		++followerIndex)
	{
		if (!m_followerCars[followerIndex]) continue;
		auto& follower = m_followerCars[followerIndex];
		FollowerCarState& followerState =
			m_followerCarStates[followerIndex];
		if (followerState.isLaunchingReward()) continue;
		SRT followerSrt = follower->getSRT();
		followerSrt.scale = Vector3(
			followerSettings.followerScale,
			followerSettings.followerScale,
			followerSettings.followerScale);
		GM31::GE::Collision::BoundingSphere followerSphere =
			transformBSphere(m_localbsplayer, followerSrt);
		if (removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
			followerSphere, enemyNavigationWalls)) continue;
		const bool wasFollowerWallHit = follower->isWallHit();
		bool followerHitWall = false;

        if (followerState.isFleeing)
        {
            const float navigationRadius = (m_localbsplayer.radius + lengthXZ(m_localbsplayer.center)) *
                followerSettings.followerScale;
            const float normalSpeed = std::max(0.0f, std::min(followerSettings.followSpeed,
                followerSettings.followMaxSpeed));
            const auto escape = FollowerEscape::advance({followerSphere.center.x, followerSphere.center.z},
                {followerState.fleeDirection.x, followerState.fleeDirection.z},
                normalSpeed * player::getFollowerEscapeSpeedMultiplier() * frameScale,
                navigationRadius, enemyNavigationWalls, m_stageRandom);
            followerState.fleeDirection = Vector3(escape.direction.x, 0, escape.direction.z);
            // 球中心の移動をモデル原点へ適用する。旋回分の中心ずれも補正する。
            followerSrt.rot = Vector3(0, std::atan2(-escape.direction.x, -escape.direction.z), 0);
            const auto turned = transformBSphere(m_localbsplayer, followerSrt);
            followerSrt.pos.x += escape.position.x - turned.center.x;
            followerSrt.pos.z += escape.position.z - turned.center.z;
            followerSrt.pos.y = m_field->GetHeight2(followerSrt.pos);
            follower->setSRT(followerSrt);
            follower->setMove(followerState.fleeDirection);
            follower->setWallHit(escape.bounced);
            removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
                transformBSphere(m_localbsplayer, followerSrt), enemyNavigationWalls);
            continue;
        }

		// 収集アイテムへ接続した車は、中心から円形に割り当てた位置へ固定する。
		if (followerState.attachedCollectibleIndex >= 0)
		{
			const size_t collectibleIndex =
				static_cast<size_t>(
					followerState.attachedCollectibleIndex);

			if (collectibleIndex < m_collectibleItems.size() &&
				m_collectibleItems[collectibleIndex] &&
				!m_collectibleItems[collectibleIndex]->isDelivered())
			{
				auto& collectible = m_collectibleItems[collectibleIndex];
				followerSrt.pos =
					collectible->getAttachmentPosition(
						followerIndex,
						getCollectibleAttachmentRadius(*collectible));
				followerSrt.pos.y =
					m_field->GetHeight2(followerSrt.pos);
				followerSrt.rot = collectible->getSRT().rot;
				follower->setSRT(followerSrt);
				follower->stopMove();
				follower->setWallHit(false);
				removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
					transformBSphere(m_localbsplayer, followerSrt), enemyNavigationWalls);
				continue;
			}

			followerState.attachedCollectibleIndex = -1;
			followerState.isWaitingForRecall = true;
		}

		if (followerState.attachedEnemyIndex >= 0 || followerState.attachedBreakableWallSlot >= 0)
		{
			if (followerState.attachedEnemyIndex >= 0)
			{
				const auto& target = m_enemies[followerState.attachedEnemyIndex];
				const Vector3 targetPosition = target->getSRT().pos;
				SRT attachedSrt = followerSrt;
				if (target->isAirborne()) followerState.combatAttachmentOffset = Vector3(0, 0, 0);
				attachedSrt.pos = targetPosition + followerState.combatAttachmentOffset;
				attachedSrt.pos.y = m_field->GetHeight2(attachedSrt.pos) + target->groundOffset();
				const auto attachedSphere = transformBSphere(m_localbsplayer, attachedSrt);
				// 移動する敵を追う際に壁を突き抜けるなら接続を解除する。
				if (!target->isAirborne() && (!TransportNavigation::isClear(
					{ followerSphere.center.x, followerSphere.center.z },
					{ attachedSphere.center.x, attachedSphere.center.z }, followerSphere.radius, enemyNavigationWalls) ||
					!TransportNavigation::isClear(
						{ attachedSphere.center.x, attachedSphere.center.z },
						{ targetPosition.x, targetPosition.z }, 0.0f, enemyNavigationWalls)))
				{
					releaseCombatFollower(followerIndex, true);
					continue;
				}
				followerSrt = attachedSrt;
				const Vector3 facing = targetPosition - followerSrt.pos;
				followerSrt.rot.y = std::atan2(-facing.x, -facing.z);
			}
			if (followerState.attachedEnemyIndex < 0)
				followerSrt.pos.y = m_field->GetHeight2(followerSrt.pos);
			followerSrt.rot.x = followerSrt.rot.z = 0.0f;
			follower->setSRT(followerSrt);
			follower->stopMove();
			follower->setWallHit(false);
			removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
				transformBSphere(m_localbsplayer, followerSrt), enemyNavigationWalls);
			continue;
		}

		if (followerState.isThrown)
		{
			// 資料の斜方投射と同様に、水平移動と重力運動を分けて更新する。
			Vector3 horizontalMove(
				followerState.throwVelocity.x * frameScale,
				0.0f,
				followerState.throwVelocity.z * frameScale);

			Vector3 resolvedHorizontalMove(0, 0, 0);
			WallCollision thrownWallCollision{};
			const bool hitWall = calculateSweptWallMove(
				walldatas,
				followerSphere.radius,
				followerSphere.center,
				horizontalMove,
				resolvedHorizontalMove,
				thrownWallCollision);

			if (hitWall)
			{
				int hitBreakableWallSlot = -1;
				for (int wallSlot = 0;
					wallSlot < BREAKABLE_WALL_COUNT;
					++wallSlot)
				{
					const int wallIndex =
						BREAKABLE_WALL_FIRST_INDEX + wallSlot;
					if (thrownWallCollision.walldata.pwallobj ==
						m_walls[wallIndex].get())
					{
						hitBreakableWallSlot = wallSlot;
						break;
					}
				}

				// 跳ね返った車が再接触しても、同じ投擲では同じ壁の耐久値を1だけ減らす。
				if (hitBreakableWallSlot >= 0 &&
					m_breakableWallHealth[hitBreakableWallSlot] > 0 &&
					!followerState.hasDamagedBreakableWallThisThrow[
						hitBreakableWallSlot])
				{
					followerState.hasDamagedBreakableWallThisThrow[
						hitBreakableWallSlot] = true;
					followerSrt.pos.x += resolvedHorizontalMove.x;
					followerSrt.pos.z += resolvedHorizontalMove.z;
					followerSrt.pos.y = m_field->GetHeight2(followerSrt.pos);
					if (removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
						transformBSphere(m_localbsplayer, followerSrt), enemyNavigationWalls)) continue;
					damageBreakableWall(hitBreakableWallSlot, 1.0f);
					auto& damagedWall = *m_walls[BREAKABLE_WALL_FIRST_INDEX + hitBreakableWallSlot];
					if (m_breakableWallHealth[hitBreakableWallSlot] == 0)
					{
						// このフレームの残りの車も、壊れた壁を通り抜けられるようにする。
						walldatas.erase(std::remove_if(
							walldatas.begin(), walldatas.end(),
							[&](const WallData& wallData)
							{
								return wallData.pwallobj == &damagedWall;
							}), walldatas.end());
					}
					else
					{
						// 同じフレーム内の次の車も、縮んだ後の高さで衝突判定する。
						for (auto& wallData : walldatas)
						{
							if (wallData.pwallobj == &damagedWall)
							{
								wallData.height = damagedWall.getheight();
								wallData.pos = damagedWall.getSRT().pos;
								wallData.plane = damagedWall.getEquation();
								break;
							}
						}
					}
					followerState.isThrown = false;
					followerState.isWaitingForRecall = m_breakableWallHealth[hitBreakableWallSlot] <= 0.0f;
					followerState.attachedBreakableWallSlot = followerState.isWaitingForRecall ? -1 : hitBreakableWallSlot;
					followerState.attackElapsedMicroseconds = 0;
					followerState.throwVelocity = Vector3(0, 0, 0);
					followerState.throwTime = 0.0f;
					followerSrt.rot.x = followerSrt.rot.z = 0.0f;
					follower->setSRT(followerSrt);
					follower->stopMove();
					follower->setWallHit(false);
					m_collisionParticles.Emit(thrownWallCollision.intersectionPoint,
						normalizeXZ(horizontalMove * -1.0f));
					continue;
				}

				const Vector3 impactCenter =
					followerSphere.center + resolvedHorizontalMove;
				Vector3 wallToFollower =
					impactCenter - thrownWallCollision.intersectionPoint;
				wallToFollower.y = 0.0f;

				Vector3 wallNormal = normalizeXZ(wallToFollower);
				if (lengthXZ(wallNormal) <= 0.0001f)
				{
					wallNormal = normalizeXZ(horizontalMove * -1.0f);
					wallToFollower = wallNormal;
				}

				// プレイヤーが壁へ当たったときと同じ火花を接触位置から出す。
				// 接触中に毎フレーム増えないよう、当たった瞬間だけ発生させる。
				if (!wasFollowerWallHit)
				{
					Vector3 sparkPosition =
						thrownWallCollision.intersectionPoint;
					sparkPosition.y += followerSphere.radius * 0.15f;
					m_collisionParticles.Emit(
						sparkPosition,
						wallToFollower);
				}

				// 壁の法線で反射させ、少し減速して跳ね返す。
				const float velocityAlongNormal =
					followerState.throwVelocity.x * wallNormal.x +
					followerState.throwVelocity.z * wallNormal.z;
				Vector3 reflectedVelocity =
					followerState.throwVelocity -
					wallNormal * (velocityAlongNormal * 2.0f);
				followerState.throwVelocity.x =
					reflectedVelocity.x * 0.35f;
				followerState.throwVelocity.z =
					reflectedVelocity.z * 0.35f;
			}

			followerSrt.pos.x += resolvedHorizontalMove.x;
			followerSrt.pos.z += resolvedHorizontalMove.z;
			followerSrt.pos.y +=
				followerState.throwVelocity.y * frameScale;
			followerState.throwVelocity.y -=
				throwSettings.throwGravity * frameScale;
			followerState.throwTime +=
				static_cast<float>(deltatime) / 1000.0f;

			followerSrt.rot.x += 0.12f * frameScale;
			followerSrt.rot.z += 0.09f * frameScale;

			const float groundHeight =
				m_field->GetHeight2(followerSrt.pos);

			if (followerState.throwTime > 0.05f &&
				followerSrt.pos.y <= groundHeight)
			{
				followerSrt.pos.y = groundHeight;
				followerSrt.rot.x = 0.0f;
				followerSrt.rot.z = 0.0f;
				followerState.isThrown = false;
				followerState.isWaitingForRecall = true;
				followerState.throwVelocity = Vector3(0, 0, 0);
				followerState.throwTime = 0.0f;
				m_followerAvoidSides[followerIndex] = 0;
			}

			follower->setSRT(followerSrt);
			follower->setMove(followerState.throwVelocity);

			GM31::GE::Collision::BoundingSphere updatedThrownSphere =
				transformBSphere(m_localbsplayer, followerSrt);

			// 接触した投擲車は消滅し、敵への攻撃・アイテム接続へ進まない。
			if (removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
				updatedThrownSphere, enemyNavigationWalls)) continue;

			// 投擲車が未完成の収集アイテムへ当たると、円形の空き枠へ接続する。
			bool attachedToCollectible = false;
			for (size_t collectibleIndex = 0;
				collectibleIndex < m_collectibleItems.size();
				++collectibleIndex)
			{
				auto& collectible = m_collectibleItems[collectibleIndex];
				if (!collectible ||
					!collectible->isAcceptingFollowers())
				{
					continue;
				}

				const GM31::GE::Collision::BoundingSphere collectibleSphere =
					transformBSphere(
						getCollectibleLocalSphere(
							*collectible,
							m_localbscollectible,
							m_localbsplayer),
						collectible->getSRT());

				if (!GM31::GE::Collision::CollisionSphere(
					updatedThrownSphere,
					collectibleSphere) ||
					!collectible->tryAttachFollower(followerIndex))
				{
					continue;
				}

				followerState.isThrown = false;
				followerState.isWaitingForRecall = false;
				followerState.attachedCollectibleIndex =
					static_cast<int>(collectibleIndex);
				followerState.throwVelocity = Vector3(0, 0, 0);
				followerState.throwTime = 0.0f;
				m_followerAvoidSides[followerIndex] = 0;

				followerSrt.pos =
					collectible->getAttachmentPosition(
						followerIndex,
						getCollectibleAttachmentRadius(*collectible));
				followerSrt.pos.y =
					m_field->GetHeight2(followerSrt.pos);
				followerSrt.rot = collectible->getSRT().rot;
				follower->setSRT(followerSrt);
				follower->stopMove();
				follower->setWallHit(false);

				Vector3 itemToFollower =
					updatedThrownSphere.center -
					collectibleSphere.center;
				itemToFollower.y = 0.0f;
				if (lengthXZ(itemToFollower) <= 0.0001f)
				{
					itemToFollower = Vector3(1.0f, 0.0f, 0.0f);
				}
				m_collisionParticles.Emit(
					updatedThrownSphere.center,
					itemToFollower);

				removeFollowerTouchingChaseEnemy(followerIndex, updatedThrownSphere,
					transformBSphere(m_localbsplayer, followerSrt), enemyNavigationWalls);
				attachedToCollectible = true;
				break;
			}

			if (attachedToCollectible)
			{
				continue;
			}

			// 1回の投擲につき、各大型敵へ1度だけ攻撃力1のダメージを与える。
			for (size_t bossIndex = 0; bossIndex < bossCount; ++bossIndex)
			{
				if (followerState.hasDamagedBossThisThrow[bossIndex] ||
					m_bossEnemyHealth[bossIndex] <= 0)
				{
					continue;
				}

				const GM31::GE::Collision::BoundingSphere bossSphere =
					transformBSphere(
						m_localbsplayer,
						m_enemies[bossIndex]->getSRT());

				if (!GM31::GE::Collision::CollisionSphere(
					updatedThrownSphere,
					bossSphere))
				{
					continue;
				}

				damageEnemy(bossIndex, static_cast<float>(m_enemies[bossIndex]->settings().thrownCarDamage));

				followerState.hasDamagedBossThisThrow[bossIndex] = true;

				Vector3 bossToFollower =
					updatedThrownSphere.center - bossSphere.center;
				bossToFollower.y = 0.0f;
				if (lengthXZ(bossToFollower) <= 0.0001f)
				{
					bossToFollower =
						followerState.throwVelocity * -1.0f;
				}
				m_collisionParticles.Emit(
					updatedThrownSphere.center,
					bossToFollower);
				followerState.isThrown = false;
				followerState.isWaitingForRecall = m_bossEnemyHealth[bossIndex] <= 0.0f;
				followerState.throwVelocity = Vector3(0, 0, 0);
				followerState.throwTime = 0.0f;
				followerState.attackElapsedMicroseconds = 0;
				if (m_bossEnemyHealth[bossIndex] > 0.0f)
				{
					followerState.attachedEnemyIndex = static_cast<int>(bossIndex);
					if (lengthXZ(bossToFollower) <= 0.0001f) bossToFollower = Vector3(1, 0, 0);
					followerState.combatAttachmentOffset = normalizeXZ(bossToFollower) *
						(bossSphere.radius + updatedThrownSphere.radius + 0.5f);
				}
				followerSrt.pos.y = m_field->GetHeight2(followerSrt.pos);
				followerSrt.rot.x = followerSrt.rot.z = 0.0f;
				follower->setSRT(followerSrt);
				follower->stopMove();
				break;
			}

			follower->setWallHit(
				hitWall ||
				hasWallCollision(
					walldatas,
					updatedThrownSphere.radius,
					updatedThrownSphere.center,
					Vector3(0, 0, 0)));
			continue;
		}

		if (followerState.isWaitingForRecall)
		{
			// 着地点のXZ座標を保ち、地面の高さだけに合わせてその場で待機する。
			followerSrt.pos.y = m_field->GetHeight2(followerSrt.pos);
			follower->setSRT(followerSrt);
			follower->stopMove();

			const GM31::GE::Collision::BoundingSphere waitingSphere =
				transformBSphere(m_localbsplayer, followerSrt);
			follower->setWallHit(hasWallCollision(
				walldatas,
				waitingSphere.radius,
				waitingSphere.center,
				Vector3(0, 0, 0)));
			removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
				waitingSphere, enemyNavigationWalls);
			continue;
		}

		// 黄金角で現在の台数を円形の集団へ固定配置する。
		// 目標位置を時間で動かさないため、停止中にフォロワーが揺れ続けない。
		constexpr float GOLDEN_ANGLE = 2.39996323f;
		const size_t formationIndex = nextFollowerFormationIndex++;
		const float followerRatio =
			(static_cast<float>(formationIndex) + 0.5f) /
			static_cast<float>(std::max(getLivingFollowerCount(), size_t{ 1 }));
		const float followerRadius =
			followerSettings.followGroupRadius * std::sqrt(followerRatio);
		const float followerAngle =
			GOLDEN_ANGLE * static_cast<float>(formationIndex);

		Vector3 targetPosition =
			followGroupCenter +
			Vector3(
				std::cos(followerAngle) * followerRadius,
				0.0f,
				std::sin(followerAngle) * followerRadius);
		Vector3 targetDirection =
			targetPosition - followerSrt.pos;
		targetDirection.y = 0.0f;
		// モデル原点からの中心ずれも含め、旋回しても車体が壁へ入らない半径を使う。
		const float navigationRadius = (m_localbsplayer.radius + lengthXZ(m_localbsplayer.center)) *
			followerSettings.followerScale;
		Vector3 followerMove = follower->calculateFollowMove(targetPosition, currentPlayerPosition,
			navigationRadius, frameScale, transportWalls);
		if (lengthXZ(followerMove) > 0.0001f)
		{
			const Vector3 followDirection = normalizeXZ(targetDirection);

			// 回避しきれず実際に壁へ触れる場合も、接触した瞬間に火花を出す。
			std::vector<WallCollision> followerWallCollisions =
				checkWallCollision(
					walldatas,
					followerSphere.radius,
					followerSphere.center,
					followerMove);
			followerHitWall = !followerWallCollisions.empty();

			if (followerHitWall && !wasFollowerWallHit)
			{
				const WallCollision& followerWallCollision =
					followerWallCollisions.front();
				Vector3 wallToFollower =
					followerSphere.center -
					followerWallCollision.intersectionPoint;
				wallToFollower.y = 0.0f;

				if (lengthXZ(wallToFollower) <= 0.0001f)
				{
					wallToFollower = followerMove * -1.0f;
				}

				Vector3 sparkPosition =
					followerWallCollision.intersectionPoint;
				sparkPosition.y += followerSphere.radius * 0.15f;
				m_collisionParticles.Emit(
					sparkPosition,
					wallToFollower);
			}

			// 回避先でも壁へ触れる場合は、最後に壁沿いへ滑らせる。
			followerMove = calculateWallSlidingMove(
				walldatas,
				followerSphere.radius,
				followerSphere.center,
				followerMove);

			const Vector3 moveDirection = normalizeXZ(followerMove);
			const Vector3 facingDirection =
				(lengthXZ(moveDirection) > 0.0001f)
				? moveDirection
				: followDirection;
			const float targetRotation =
				std::atan2(-facingDirection.x, -facingDirection.z);
			float rotationDifference =
				targetRotation - followerSrt.rot.y;

			while (rotationDifference > PI)
			{
				rotationDifference -= PI * 2.0f;
			}
			while (rotationDifference < -PI)
			{
				rotationDifference += PI * 2.0f;
			}

			followerSrt.rot.y +=
				rotationDifference *
				std::min(0.2f * frameScale, 1.0f);
		}

		followerSrt.pos.x += followerMove.x;
		followerSrt.pos.z += followerMove.z;
		followerSrt.pos.y =
			m_field->GetHeight2(followerSrt.pos);
		follower->setSRT(followerSrt);
		follower->setMove(followerMove);

		GM31::GE::Collision::BoundingSphere updatedFollowerSphere =
			transformBSphere(m_localbsplayer, followerSrt);
		follower->setWallHit(
			followerHitWall ||
			hasWallCollision(
				walldatas,
				updatedFollowerSphere.radius,
				updatedFollowerSphere.center,
				Vector3(0, 0, 0)));
		removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
			updatedFollowerSphere, enemyNavigationWalls);
	}

	// 被弾直後は敵ごとに減少分を赤く保ち、少し待ってから現在体力まで縮める。
	const float bossDeltaSeconds =
		static_cast<float>(deltatime) / 1000.0f;
	for (size_t bossIndex = 0; bossIndex < bossCount; ++bossIndex)
	{
		if (m_bossEnemyDamageBarDelay[bossIndex] > 0.0f)
		{
			m_bossEnemyDamageBarDelay[bossIndex] = std::max(
				0.0f,
				m_bossEnemyDamageBarDelay[bossIndex] - bossDeltaSeconds);
		}
		else
		{
			m_bossEnemyDamageBarHealth[bossIndex] = std::max(
				static_cast<float>(m_bossEnemyHealth[bossIndex]),
				m_bossEnemyDamageBarHealth[bossIndex] -
				m_enemies[bossIndex]->settings().damageBarDrainPerSecond *
				bossDeltaSeconds);
		}
	}

	m_collisionParticles.Update(deltatime);

	// 壁の破壊・縮小を含め、このフレームの最終形状でカメラを更新する。
	updateGameplayCamera(deltatime);

	// 納品報酬とフォロワー消滅を反映し、全回収・全滅なら直ちにリザルトへ進む。
	tryFinishGame();
}

void WallScene::updateGameplayCamera(uint64_t deltaMicroseconds, bool snap)
{
	const SRT playerSrt = m_player->getSRT();
	std::array<CameraWall, WALLNUM> walls{};
	size_t wallCount = 0;
	if (!m_isTopDownCamera)
	{
		for (int wallIndex = 0; wallIndex < WALLNUM; ++wallIndex)
		{
			const auto& wall = m_walls[wallIndex];
			if (!wall) continue;
			const int breakableSlot = getBreakableWallSlot(wallIndex);
			if (breakableSlot >= 0 && m_breakableWallHealth[breakableSlot] <= 0.0f) continue;
			const float width = wall->getwidth();
			const float height = wall->getheight();
			const float depth = getWallDepth(wallIndex, m_stageSettings);
			if (width <= 0.0f || height <= 0.0f || depth <= 0.0f) continue;
			const auto srt = wall->getSRT();
			walls[wallCount++] = { srt.pos, srt.rot.y, width, height, depth };
		}
	}
	m_camera.FollowPlayer(playerSrt.pos, playerSrt.rot.y, m_isTopDownCamera,
		m_topDownCameraAngleDegrees, deltaMicroseconds,
		std::span<const CameraWall>(walls.data(), wallCount), snap);
}

size_t WallScene::getDeliveredItemCount() const
{
	return static_cast<size_t>(std::count_if(
		m_collectibleItems.begin(), m_collectibleItems.end(),
		[](const auto& item) { return item && item->isDelivered(); }));
}

bool WallScene::isStageExitUnlocked() const
{
	return m_totalCollectibleItemCount > 0 &&
		getDeliveredItemCount() >= m_totalCollectibleItemCount;
}

bool WallScene::isPlayerTouchingStageExit() const
{
	if (!m_player) return false;
	const auto sphere = transformBSphere(m_localbsplayer, m_player->getSRT());
	const Vector3 delta = sphere.center - m_stageExitPosition;
	const float radius = m_stageExitRadius + sphere.radius;
	return delta.x * delta.x + delta.z * delta.z <= radius * radius;
}

bool WallScene::startStage(int stageNumber, bool carryFollowers)
{
	// 未登録のステージを開始せず、登録されたマップだけを読み込む。
	if (stageNumber < 0 || stageNumber > FINAL_STAGE_NUMBER) return false;
	const auto initialize = m_stageInitializers[stageNumber];
	if (!initialize) return false;
	if (!carryFollowers) m_totalFollowersAdded = 0;
	m_stageStartingFollowersAdded = m_totalFollowersAdded;
	// 消滅済みの空き枠は引き継がず、生存台数で新しい隊列を作る。
	m_stageStartingFollowerCount = carryFollowers
		? static_cast<int>(getLivingFollowerCount()) : FOLLOWER_CAR_INITIAL_COUNT;
	(this->*initialize)();
	m_stageNumber = stageNumber;
	m_isTitle = false;
	if (stageNumber != 0)
	{
		m_floorIntro.start(m_stageSettings.intro);
		m_gameTimer.start();
	}
	return true;
}

bool WallScene::tryFinishGame(bool requestedByPlayer)
{
	if (m_isTitle || m_isPaused || m_floorIntro.isActive()) return false;
	if (m_isResult) return true;
	// テスト空間は時間切れ・フォロワー0台・出口で終了しない。Enter終了は共通。
	if (m_stageNumber == 0 && !requestedByPlayer) return false;

	const bool failed = (m_player && m_player->isDead()) ||
        getLivingFollowerCount() == 0 || m_gameTimer.hasExpired();
	const bool reachedExit = !failed && !requestedByPlayer &&
		isStageExitUnlocked() && isPlayerTouchingStageExit();
	if (!isPlayerTouchingStageExit()) m_exitConfirmationDismissed = false;
	if (reachedExit && m_stageNumber < FINAL_STAGE_NUMBER)
	{
		if (!m_exitConfirmationDismissed && !m_exitConfirmationOpen)
		{
			m_exitConfirmationOpen = true;
			m_exitConfirmationProceed = true;
			m_exitConfirmationMouseX = CInputManager::GetInstance().GetMouseX();
			m_exitConfirmationMouseY = CInputManager::GetInstance().GetMouseY();
		}
		return m_exitConfirmationOpen;
	}
	if (!requestedByPlayer && !reachedExit && !failed) return false;

	m_isResult = true;
	m_isClear = reachedExit && m_stageNumber == FINAL_STAGE_NUMBER;
	m_resultCollectedItemCount = getDeliveredItemCount();
	return true;
}

void WallScene::respondToStageExitConfirmation(bool proceed)
{
	if (!m_exitConfirmationOpen) return;
	m_exitConfirmationOpen = false;
	m_exitConfirmationDismissed = true;
	if (!proceed || !isStageExitUnlocked() || !isPlayerTouchingStageExit()) return;
	for (int nextStage = m_stageNumber + 1; nextStage <= FINAL_STAGE_NUMBER; ++nextStage)
	{
		if (startStage(nextStage, true)) return;
	}
}

bool WallScene::updatePauseMenu()
{
	auto& input = CInputManager::GetInstance();
	const auto& io = ImGui::GetIO();
	if (!io.WantCaptureKeyboard && input.IsKeyTriggered(DIK_ESCAPE))
	{
		m_isPaused = !m_isPaused;
		m_pauseMenuSelection = 0;
		m_pauseMouseX = input.GetMouseX();
		m_pauseMouseY = input.GetMouseY();
		m_pendingTopDownCameraWheelSteps = 0.0f;
		return true;
	}
	if (!m_isPaused) return false;
	m_pendingTopDownCameraWheelSteps = 0.0f;

	// 動かしていないカーソルでW/Sの選択が上書きされないようにする。
	const int mouseX = input.GetMouseX();
	const int mouseY = input.GetMouseY();
	const bool mouseMoved = mouseX != m_pauseMouseX || mouseY != m_pauseMouseY;
	m_pauseMouseX = mouseX;
	m_pauseMouseY = mouseY;
	const bool clicked = !io.WantCaptureMouse &&
		input.IsMouseTriggered(CInputManager::MOUSE_LEFT);
	bool clickedButton = false;
	if (!io.WantCaptureMouse && (mouseMoved || clicked))
	{
		for (int selection = 0; selection < 3; ++selection)
		{
			if (containsExitConfirmationButton(getPauseMenuButtonRect(
				static_cast<float>(Application::GetWidth()), static_cast<float>(Application::GetHeight()), selection),
				static_cast<float>(mouseX), static_cast<float>(mouseY)))
			{
				m_pauseMenuSelection = selection;
				clickedButton = clicked;
				break;
			}
		}
	}
	if (!io.WantCaptureKeyboard && !clickedButton)
	{
		if (input.IsKeyTriggered(DIK_W)) m_pauseMenuSelection = (m_pauseMenuSelection + 2) % 3;
		else if (input.IsKeyTriggered(DIK_S)) m_pauseMenuSelection = (m_pauseMenuSelection + 1) % 3;
	}
	if (clickedButton || (!io.WantCaptureKeyboard && input.IsKeyTriggered(DIK_RETURN)))
	{
		switch (m_pauseMenuSelection)
		{
		case 0: m_isPaused = false; break;
		case 1: restartCurrentStage(); break;
		case 2: resetGame(); break;
		}
	}
	return true;
}

void WallScene::restartCurrentStage()
{
	if (!m_stage) return;
	// 現在の階の報酬・消滅だけを戻し、前の階までの増加数と入場時の台数・反転配置を保つ。
	m_totalFollowersAdded = m_stageStartingFollowersAdded;
	initializeStage(std::move(m_stage), false);
	m_isTitle = false;
	if (m_stageNumber != 0)
	{
		m_floorIntro.start(m_stageSettings.intro);
		m_gameTimer.start();
	}
}

void WallScene::drawPauseMenu()
{
	if (!m_resultDisplayTextRenderer) return;
	const float width = static_cast<float>(Application::GetWidth());
	const float height = static_cast<float>(Application::GetHeight());
	const float fontSize = std::max(1.0f, 48.0f * std::min(width / 1280.0f, height / 720.0f));
	if (m_resultDisplayFontSize != fontSize)
	{
		FontData font;
		font.font = FontList::FontName::Google;
		font.fontWeight = DWRITE_FONT_WEIGHT_BOLD;
		font.fontSize = fontSize;
		font.textAlignment = DWRITE_TEXT_ALIGNMENT_CENTER;
		font.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
		font.Color = D2D1::ColorF(D2D1::ColorF::White);
		m_resultDisplayTextRenderer->SetFont(font);
		m_resultDisplayFontSize = fontSize;
	}
	m_resultDisplayTextRenderer->DrawFadedOverlay("", D2D1::RectF(0, 0, width, height), 0.0f, 0.65f);
	const std::array<std::string, 3> labels{ "続ける", "やり直す", "タイトルに戻る" };
	for (int selection = 0; selection < 3; ++selection)
	{
		const std::string text = selection == m_pauseMenuSelection
			? "> " + labels[selection] + " <" : labels[selection];
		m_resultDisplayTextRenderer->DrawString(text, getPauseMenuButtonRect(width, height, selection),
			D2D1_DRAW_TEXT_OPTIONS_NONE, true);
	}
}

void WallScene::drawResult()
{
	if (!m_resultDisplayTextRenderer) return;
	const float width = static_cast<float>(Application::GetWidth());
	const float height = static_cast<float>(Application::GetHeight());
	// 1280×720を基準に、全て同じ書体・大きさ・中央揃えで表示する。
	const float fontSize = std::max(1.0f, 48.0f * std::min(width / 1280.0f, height / 720.0f));
	if (m_resultDisplayFontSize != fontSize)
	{
		FontData font;
		font.font = FontList::FontName::Google;
		font.fontWeight = DWRITE_FONT_WEIGHT_BOLD;
		font.fontSize = fontSize;
		font.textAlignment = DWRITE_TEXT_ALIGNMENT_CENTER;
		font.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
		font.Color = D2D1::ColorF(D2D1::ColorF::White);
		m_resultDisplayTextRenderer->SetFont(font);
		m_resultDisplayFontSize = fontSize;
	}
	m_resultDisplayTextRenderer->DrawFadedOverlay("", D2D1::RectF(0, 0, width, height), 0.0f, 1.0f);
	const auto drawText = [&](const std::string& text, float left, float top, float right, float bottom)
	{
		m_resultDisplayTextRenderer->DrawString(text,
			D2D1::RectF(width * left, height * top, width * right, height * bottom),
			D2D1_DRAW_TEXT_OPTIONS_NONE, true);
	};
	const char* resultTitle = m_isClear ? "クリア" :
		((m_player && m_player->isDead()) || getLivingFollowerCount() == 0 ? "ゲームオーバー" :
			(m_gameTimer.hasExpired() ? "タイムアップ" : "FINISHED"));
	drawText(resultTitle, 0.0f, 0.02f, 1.0f, 0.16f);
	const std::array<std::string, 3> labels{"回収数", "残り時間", "増やした仲間"};
	const std::array<std::string, 3> values{
		std::to_string(m_resultCollectedItemCount) + "/" + std::to_string(m_totalCollectibleItemCount),
		m_gameTimer.getDisplayText(), std::to_string(m_totalFollowersAdded)};
	for (size_t column = 0; column < labels.size(); ++column)
	{
		const float left = 0.02f + static_cast<float>(column) * 0.33f;
		drawText(labels[column], left, 0.27f, left + 0.30f, 0.40f);
		drawText(values[column], left, 0.41f, left + 0.30f, 0.55f);
	}
	drawText("ENTERでタイトルへ", 0.0f, 0.86f, 1.0f, 0.98f);
}

void WallScene::draw(uint64_t deltatime)
{
    // タイトル・開始演出・リザルトでは通常光に戻す。点滅の時計はゲーム更新と共に止まる。
    const bool dim = !m_isTitle && !m_isResult && !m_floorIntro.isActive() &&
        !m_exitConfirmationOpen && std::any_of(m_chaseEnemies.begin(), m_chaseEnemies.end(),
            [](const auto& chaseEnemy)
            {
                return chaseEnemy->isAppearanceLightDim(CHASE_APPEARANCE_BLINK_INTERVAL_US);
            });
    applySceneLighting(dim);
	// 全回収・フォロワー全滅・時間切れ・Enterによる終了のリザルトを表示する。
	if (m_isResult)
	{
		drawResult();
		return;
	}

	const PlayerThrowSettings& throwSettings = player::getThrowSettings();
	const float throwSelectionRadius =
		player::getThrowSelectionRadius();
	const float collectibleConnectionRadius =
		m_localbsplayer.radius *
		CollectibleItem::getSettings().connectionRadiusMultiplier;

	if (m_isTitle)
	{
		Renderer::SetDepthEnable(false);

		Matrix4x4 titleWorld = Matrix4x4::CreateTranslation(
			static_cast<float>(Application::GetWidth()) * 0.5f,
			static_cast<float>(Application::GetHeight()) * 0.5f,
			0.0f);

		m_titleSprite->Draw(titleWorld);

		Renderer::SetDepthEnable(true);
		return;
	}

	m_camera.Draw();

	Color axiscol[3] = {
		Color(1, 0, 0, 1),
		Color(0, 1, 0, 1),
		Color(0, 1, 1, 1)
	};

	// world軸
	/*for (int cnt = 0; cnt < m_segments.size(); ++cnt)
	{
		Matrix4x4 worldmtx = Matrix4x4::Identity;
		m_segments[cnt]->SetWidth(3);
		m_segments[cnt]->Draw(worldmtx, Color(0, 0, 0, 1));
	}*/

	// プレイヤーのローカル軸
	/*for (int cnt = 0; cnt < m_segments.size(); ++cnt)
	{
		SRT srt = m_player->getSRT();
		srt.scale = Vector3(1, 1, 1);
		m_segments[cnt]->SetWidth(3);
		m_segments[cnt]->Draw(srt.GetMatrix(), axiscol[cnt]);
	}*/

	const bool caveStage = m_stageNumber == 1;
	m_field->draw(deltatime);
	// 洞窟では岩肌を見せ、それ以外はマップ台紙と同じマス目を重ねる。
	if (!caveStage) drawFloorGrid(*m_field);
	drawStageExit();

	// プレイヤーモデル
	{
		SRT srt = m_player->getSRT();
		Matrix4x4 worldmtx = srt.GetMatrix();
		Renderer::SetWorldMatrix(&worldmtx);

		ShaderManager::Get<CShader>("Shader3D")->SetGPU();
		MeshManager::getRenderer<CStaticMeshRenderer>("car000.x")->Draw();
	}


	// 判定と同じ中心・半径で、地面に沿う視野・攻撃範囲を表示する。
	auto drawEnemyRangeCircle =
		[&](const SRT& enemySrt, float range, const Color& edgeColor, const EnemySettings& enemySettings)
	{
		const float circleRange = std::max(range, 0.0f);
		if (circleRange <= 0.0f) return;
		const Vector3 circleCenter =
			transformBSphere(m_localbsplayer, enemySrt).center;
		const Matrix4x4 identityMtx = Matrix4x4::Identity;
		const int visionSegments = std::max(enemySettings.visionSegments, 3);

		auto makeCirclePoint = [&](float angle)
		{
			Vector3 point = circleCenter +
				Vector3(std::cos(angle), 0.0f, std::sin(angle)) * circleRange;
			point.y = m_field->GetHeight2(point) + enemySettings.visionHeightOffset;
			return point;
		};

		Vector3 previousPoint = makeCirclePoint(0.0f);
		for (int segmentIndex = 1;
			segmentIndex <= visionSegments;
			++segmentIndex)
		{
			const float angle = PI * 2.0f *
				static_cast<float>(segmentIndex) /
				static_cast<float>(visionSegments);
			const Vector3 currentPoint = makeCirclePoint(angle);
			Segment circleSegment(previousPoint, currentPoint);
			circleSegment.SetWidth(std::max(enemySettings.visionLineWidth, 1));
			circleSegment.Draw(identityMtx, edgeColor);
			previousPoint = currentPoint;
		}
	};

	// 生存中の大型敵だけを描画する。体力0の敵は同じ見た目の収集アイテムへ切り替わる。
	const size_t bossCount = m_enemies.size();
	for (size_t bossIndex = 0; bossIndex < bossCount; ++bossIndex)
	{
		if (m_bossEnemyHealth[bossIndex] <= 0)
		{
			continue;
		}

		const auto& enemySettings = m_enemies[bossIndex]->settings();
		const SRT bossSrt = m_enemies[bossIndex]->getSRT();
		drawEnemyRangeCircle(bossSrt, m_enemies[bossIndex]->visionRange(), enemySettings.visionColor, enemySettings);
		// 敵クラスごとの視野・攻撃設定をそのまま表示する。
		drawEnemyRangeCircle(bossSrt, m_enemies[bossIndex]->attackSettings().range,
			Color(1.0f, 0.1f, 0.1f, 0.9f), enemySettings);
        // 回転はモデルだけへ加え、経路探索・当たり判定・接続車の位置に影響させない。
        SRT attackSrt = bossSrt;
        attackSrt.rot.y += m_enemies[bossIndex]->attackSpinAngle();
		Matrix4x4 bossWorldMtx = attackSrt.GetMatrix();
		Renderer::SetWorldMatrix(&bossWorldMtx);

		ShaderManager::Get<CShader>("Shader3D")->SetGPU();
		MeshManager::getRenderer<CStaticMeshRenderer>(m_enemies[bossIndex]->meshId())->Draw();

		const GM31::GE::Collision::BoundingSphere bossSphere =
			transformBSphere(m_localbsplayer, bossSrt);
		Vector3 cameraDirection =
			m_camera.GetPosition() - bossSphere.center;
		cameraDirection.y = 0.0f;
		cameraDirection = normalizeXZ(cameraDirection);

		Vector3 barRightDirection(
			cameraDirection.z,
			0.0f,
			-cameraDirection.x);
		if (lengthXZ(barRightDirection) <= 0.0001f)
		{
			barRightDirection = Vector3(1.0f, 0.0f, 0.0f);
		}

		Vector3 barCenter = bossSphere.center;
		barCenter.y +=
			bossSphere.radius +
			enemySettings.healthBarHeightOffset;
		const Vector3 barLeft =
			barCenter -
			barRightDirection *
			(enemySettings.healthBarWidth * 0.5f);
		const Vector3 barRight =
			barCenter +
			barRightDirection *
			(enemySettings.healthBarWidth * 0.5f);

		const float currentHealthRate = std::clamp(
			static_cast<float>(m_bossEnemyHealth[bossIndex]) /
			static_cast<float>(enemySettings.maxHealth),
			0.0f,
			1.0f);
		const float damageBarRate = std::clamp(
			m_bossEnemyDamageBarHealth[bossIndex] /
			static_cast<float>(enemySettings.maxHealth),
			0.0f,
			1.0f);
		const Vector3 damageBarEnd =
			barLeft +
			barRightDirection *
			(enemySettings.healthBarWidth * damageBarRate);
		const Vector3 currentHealthEnd =
			barLeft +
			barRightDirection *
			(enemySettings.healthBarWidth * currentHealthRate);
		const Matrix4x4 identityMtx = Matrix4x4::Identity;

		Segment healthBackground(barLeft, barRight);
		healthBackground.SetWidth(
			enemySettings.healthBarThickness + enemySettings.healthBarBorderThickness);
		healthBackground.Draw(
			identityMtx,
			enemySettings.healthBarBackgroundColor);

		if (damageBarRate > 0.0f)
		{
			Segment damageHealthBar(barLeft, damageBarEnd);
			damageHealthBar.SetWidth(
				enemySettings.healthBarThickness);
			damageHealthBar.Draw(
				identityMtx,
				enemySettings.damageBarColor);
		}

		if (currentHealthRate > 0.0f)
		{
			Segment currentHealthBar(barLeft, currentHealthEnd);
			currentHealthBar.SetWidth(
				enemySettings.healthBarThickness);
			currentHealthBar.Draw(
				identityMtx,
				enemySettings.healthBarColor);
		}
	}

	// ChaseEnemyは青い車と、地上で有効な青い攻撃範囲を描く。
	for (const auto& chaseEnemy : m_chaseEnemies)
	{
        if (!chaseEnemy->isVisible()) continue;
        if (chaseEnemy->canTouchFollowers())
            drawEnemyRangeCircle(chaseEnemy->getSRT(), chaseEnemy->attackSettings().range,
                Color(0.1f, 0.4f, 1.0f, 0.9f), chaseEnemy->settings());
		Matrix4x4 world = chaseEnemy->getSRT().GetMatrix();
		Renderer::SetWorldMatrix(&world);
		ShaderManager::Get<CShader>("Shader3D")->SetGPU();
		MeshManager::getRenderer<CStaticMeshRenderer>("car002.x")->Draw();
	}

	// 通常アイテムは人型、倒した敵アイテムは敵と同じ車モデルで描画する。
	for (const auto& collectible : m_collectibleItems)
	{
		SRT collectibleSrt;
		if (!collectible || !collectible->getDrawSRT(collectibleSrt)) continue;
		Matrix4x4 collectibleWorldMtx = collectibleSrt.GetMatrix();
		Renderer::SetWorldMatrix(&collectibleWorldMtx);
		ShaderManager::Get<CShader>("Shader3D")->SetGPU();
		const char* collectibleMeshId =
			(collectible->getVisualType() ==
				CollectibleItem::VisualType::DefeatedEnemy)
			? collectible->getDefeatedEnemyMeshId()
			: "man.fbx";
		MeshManager::getRenderer<CStaticMeshRenderer>(
			collectibleMeshId)->Draw();
	}

    Renderer::SetBlendState(BS_ADDITIVE);
    for (size_t i = 0; i < m_enemies.size(); ++i)
    {
        if (m_bossEnemyHealth[i] <= 0) continue;
        const auto* breath = dynamic_cast<const BreathEnemy*>(m_enemies[i].get());
        if (!breath) continue;
        for (const auto& drop : breath->waterParticles())
        {
            if (!drop.active || drop.initialLife <= 0) continue;
            const float alpha = std::clamp(drop.life / drop.initialLife, 0.0f, 1.0f);
            SphereDrawerDraw(BreathEnemy::getBreathSettings().particleRadius,
                Color(0.25f, 0.65f, 1.0f, alpha * 0.8f),
                drop.position.x, drop.position.y, drop.position.z);
        }
    }
    Renderer::SetBlendState(BS_ALPHABLEND);

	// フォロワーは納品報酬で増えた車も含め、黄色のcar001.xで統一する。
	for (size_t followerIndex = 0;
		followerIndex < m_followerCars.size();
		++followerIndex)
	{
		SRT srt;
		if (!getFollowerDrawSRT(followerIndex, srt)) continue;
		Matrix4x4 worldmtx = srt.GetMatrix();
		Renderer::SetWorldMatrix(&worldmtx);

		// 直前の体力バー描画から3Dモデル用シェーダへ戻す。
		ShaderManager::Get<CShader>("Shader3D")->SetGPU();
		MeshManager::getRenderer<CStaticMeshRenderer>("car001.x")->Draw();
	}

	Vector3 playerpos = m_player->getPos();

	// 赤はプレイヤー中心、青は右クリック中のマウス位置、黄色は各アイテムを中心に描画する。
	constexpr int FOLLOWER_RANGE_CIRCLE_SEGMENTS = 30;
	auto drawFollowerRangeCircle =
		[&](const Vector3& circleCenter, float radius, const Color& circleColor)
	{
		Matrix4x4 identityMtx = Matrix4x4::Identity;

		for (int segmentIndex = 0;
			segmentIndex < FOLLOWER_RANGE_CIRCLE_SEGMENTS;
			++segmentIndex)
		{
			const float startAngle =
				PI * 2.0f * static_cast<float>(segmentIndex) /
				static_cast<float>(FOLLOWER_RANGE_CIRCLE_SEGMENTS);
			const float endAngle =
				PI * 2.0f * static_cast<float>(segmentIndex + 1) /
				static_cast<float>(FOLLOWER_RANGE_CIRCLE_SEGMENTS);

			Vector3 circleStart(
				circleCenter.x + std::cos(startAngle) * radius,
				0.0f,
				circleCenter.z + std::sin(startAngle) * radius);
			Vector3 circleEnd(
				circleCenter.x + std::cos(endAngle) * radius,
				0.0f,
				circleCenter.z + std::sin(endAngle) * radius);
			circleStart.y = m_field->GetHeight2(circleStart) + 1.5f;
			circleEnd.y = m_field->GetHeight2(circleEnd) + 1.5f;

			Segment rangeSegment(circleStart, circleEnd);
			rangeSegment.SetWidth(4);
			rangeSegment.Draw(identityMtx, circleColor);
		}
	};

	// リスポーン地点を現在の自陣として、赤サークルの半分の白い円で常時表示する。
	drawFollowerRangeCircle(
		m_playerRespawnPosition,
		throwSelectionRadius * BASE_CIRCLE_RADIUS_MULTIPLIER,
		Color(1.0f, 1.0f, 1.0f, 0.95f));

	// 接続を受け付けている各アイテムの自動接続範囲を黄色で常時表示する。
	for (const auto& collectible : m_collectibleItems)
	{
		if (!collectible || !collectible->isAcceptingFollowers())
		{
			continue;
		}

		drawFollowerRangeCircle(
			collectible->getSRT().pos,
			collectibleConnectionRadius,
			Color(1.0f, 0.9f, 0.0f, 0.95f));
	}

	if (m_isThrowRangeVisible)
	{
		drawFollowerRangeCircle(
			playerpos,
			throwSelectionRadius,
			Color(1.0f, 0.0f, 0.0f, 0.9f));
	}
	if (m_isRecallRangeVisible)
	{
		const uint32_t longRecallHoldTimeMs =
			CInputManager::GetInstance().GetMouseHoldTime(
				CInputManager::MOUSE_RIGHT);
		const float minimumLongRecallRadius =
			m_localbsplayer.radius * LONG_RECALL_MIN_RADIUS_MULTIPLIER;
		const float maximumLongRecallRadius =
			throwSelectionRadius * LONG_RECALL_RADIUS_MULTIPLIER;
		const float longRecallRadius =
			calculateExpandingRecallRadius(
				longRecallHoldTimeMs,
				minimumLongRecallRadius,
				maximumLongRecallRadius);
		drawFollowerRangeCircle(
			m_recallAimPosition,
			longRecallRadius,
			Color(0.0f, 0.65f, 1.0f, 0.9f));
	}

	// 左クリックの状態に関係なく、プレイヤーから現在の着地点までを表示する。
	if (m_isThrowRangeVisible)
	{
		Vector3 aimStart = playerpos;
		aimStart.y += throwSettings.guideHeightOffset;
		Vector3 aimMarker = m_throwAimPosition;
		aimMarker.y = m_field->GetHeight2(aimMarker) + throwSettings.guideHeightOffset;

		Matrix4x4 identityMtx = Matrix4x4::Identity;
		Segment aimLine(aimStart, aimMarker);
		aimLine.SetWidth(std::max(throwSettings.guideLineWidth, 1));
		aimLine.Draw(identityMtx, throwSettings.guideLineColor);

		SphereDrawerDraw(
			std::max(throwSettings.guideMarkerRadius, 0.0f),
			throwSettings.guideMarkerColor,
			aimMarker.x,
			aimMarker.y,
			aimMarker.z);
	}

	// 通常の床ではプレイヤーが乗っているセルを表示する。
	if (!caveStage)
	{
		std::array<Vector3, 4> cellVerts =
			m_field->GetCurrentCellVertices(playerpos);

		Matrix4x4 identityMtx = Matrix4x4::Identity;
		Color lineColor(1.0f, 1.0f, 0.0f, 1.0f);

		for (int i = 0; i < 4; ++i)
		{
			Vector3 p1 = cellVerts[i];
			Vector3 p2 = cellVerts[(i + 1) % 4];
			p1.y += 0.5f;
			p2.y += 0.5f;

			Segment seg(p1, p2);
			seg.SetWidth(1);
			seg.Draw(identityMtx, lineColor);
		}
	}

	// 壁データ
	std::vector<WallData> walldatas{};
	walldatas.reserve(WALLNUM);
	for (int wcnt = 0; wcnt < WALLNUM; ++wcnt)
	{
		const int breakableWallSlot = getBreakableWallSlot(wcnt);
		if (breakableWallSlot >= 0 &&
			m_breakableWallHealth[breakableWallSlot] <= 0)
		{
			continue;
		}

		if (m_walls[wcnt]->getwidth() <= 0.0f ||
			m_walls[wcnt]->getheight() <= 0.0f) continue;

		WallData wd;
		wd.depth = getWallDepth(wcnt, m_stageSettings);
		wd.height = m_walls[wcnt]->getheight();
		wd.width = m_walls[wcnt]->getwidth();
		wd.plane = m_walls[wcnt]->getEquation();
		wd.pos = m_walls[wcnt]->getSRT().pos;
		wd.rot = m_walls[wcnt]->getSRT().rot;
		wd.pwallobj = m_walls[wcnt].get();
		walldatas.push_back(wd);
	}

	Vector3 playervel = m_player->getVel();
	GM31::GE::Collision::BoundingSphere worldbsplayer =
		transformBSphere(m_localbsplayer, m_player->getSRT());

	std::vector<WallCollision> hittedwalls = checkWallCollision(
		walldatas,
		worldbsplayer.radius,
		worldbsplayer.center,
		playervel);

	// プレイヤーのBS。壁に当たると赤
	Color playerSphereColor = hittedwalls.empty()
		? Color(1, 1, 1, 0.5f)
		: Color(1, 0, 0, 0.5f);

	SphereDrawerDraw(
		worldbsplayer.radius,
		playerSphereColor,
		worldbsplayer.center.x,
		worldbsplayer.center.y,
		worldbsplayer.center.z);

	// 追従車のBS
	for (auto& follower : m_followerCars)
	{
		if (!follower) continue;
		GM31::GE::Collision::BoundingSphere worldbsfollower =
			transformBSphere(m_localbsplayer, follower->getSRT());

		Color followerSphereColor = follower->isWallHit()
			? Color(1, 0, 0, 0.5f)
			: Color(1, 1, 1, 0.5f);

		SphereDrawerDraw(
			worldbsfollower.radius,
			followerSphereColor,
			worldbsfollower.center.x,
			worldbsfollower.center.y,
			worldbsfollower.center.z);
	}

	// 地下1階の固定内壁には、同じ当たり判定の範囲に洞窟の岩を描く。
	Renderer::DisableCulling(false);
	for (const auto& wallData : walldatas)
	{
		int breakableWallSlot = -1;
		for (int wallSlot = 0;
			wallSlot < BREAKABLE_WALL_COUNT;
			++wallSlot)
		{
			const int wallIndex =
				BREAKABLE_WALL_FIRST_INDEX + wallSlot;
			if (wallData.pwallobj == m_walls[wallIndex].get())
			{
				breakableWallSlot = wallSlot;
				break;
			}
		}

		if (breakableWallSlot >= 0)
		{
			drawSolidWall(
				wallData,
				m_stageSettings.breakableWalls[breakableWallSlot].color);
		}
		else if (wallData.hitflag)
		{
			drawSolidWall(wallData, Color(0.75f, 0.05f, 0.05f, 1.0f));
		}
		else if (caveStage && std::none_of(m_walls.begin(), m_walls.begin() + BOUNDARY_WALL_COUNT,
			[&wallData](const auto& boundary) { return boundary.get() == wallData.pwallobj; }))
		{
			drawCaveWall(wallData);
		}
		else
		{
			drawSolidWall(wallData, Color(0.06f, 0.06f, 0.06f, 1.0f));
		}
	}
	Renderer::DisableCulling(true);

	// 半透明の当たり判定表示や壁より後に描き、火花を見えやすくする。
	m_collisionParticles.Draw();

	// 収集アイテム上端の3D位置を画面座標へ変換し、「接続済み/必要台数」を表示する。
	if (m_collectibleTextRenderer)
	{
		const float screenWidth =
			static_cast<float>(Application::GetWidth());
		const float screenHeight =
			static_cast<float>(Application::GetHeight());
		const Matrix4x4 worldMatrix = Matrix4x4::Identity;
		const Matrix4x4 viewMatrix = m_camera.GetViewMatrix();
		const Matrix4x4 projectionMatrix = m_camera.GetProjMatrix();

		for (const auto& collectible : m_collectibleItems)
		{
			if (!collectible || collectible->isDelivered() || collectible->isTransportLocked())
			{
				continue;
			}

			const GM31::GE::Collision::BoundingSphere collectibleSphere =
				transformBSphere(
					getCollectibleLocalSphere(
						*collectible,
						m_localbscollectible,
						m_localbsplayer),
					collectible->getSRT());
			Vector3 labelWorldPosition = collectibleSphere.center;
			labelWorldPosition.y +=
				collectibleSphere.radius +
				CollectibleItem::getSettings().labelHeightOffset;

			const DirectX::XMVECTOR projectedPosition =
				DirectX::XMVector3Project(
					DirectX::XMLoadFloat3(&labelWorldPosition),
					0.0f,
					0.0f,
					screenWidth,
					screenHeight,
					0.0f,
					1.0f,
					projectionMatrix,
					viewMatrix,
					worldMatrix);
			Vector3 screenPosition;
			DirectX::XMStoreFloat3(
				&screenPosition,
				projectedPosition);

			if (screenPosition.z < 0.0f ||
				screenPosition.z > 1.0f ||
				screenPosition.x < -100.0f ||
				screenPosition.x > screenWidth + 100.0f ||
				screenPosition.y < -50.0f ||
				screenPosition.y > screenHeight + 50.0f)
			{
				continue;
			}

			const std::string progressText =
				std::to_string(
					collectible->getAttachedFollowerCount()) +
				"/" +
				std::to_string(
					collectible->getRequiredFollowerCount());
			const D2D1_RECT_F textRect = D2D1::RectF(
				screenPosition.x - 70.0f,
				screenPosition.y - 18.0f,
				screenPosition.x + 70.0f,
				screenPosition.y + 30.0f);
			m_collectibleTextRenderer->DrawString(
				progressText,
				textRect,
				D2D1_DRAW_TEXT_OPTIONS_NONE,
				true);
		}
	}
	// ワールドとアイテムの文字より後に、タイマー・運搬進捗・フォロワー総数を描く。
	drawTimer();
	drawCollectionProgress();
	drawFollowerCount();
	drawPlayerHealth();
	drawDeliveryRewards();
	if (m_isPaused) drawPauseMenu();
	else if (m_exitConfirmationOpen) drawStageExitConfirmation();
	else drawFloorIntro();
}

void WallScene::drawStageExitConfirmation()
{
	if (!m_resultTextRenderer) return;
	const float width = static_cast<float>(Application::GetWidth());
	const float height = static_cast<float>(Application::GetHeight());
	m_resultTextRenderer->DrawFadedOverlay("", D2D1::RectF(0, 0, width, height), 0.0f, 0.65f);
	const std::string text = "地下" + std::to_string(m_stageNumber + 1) +
		"階へ進みますか？";
	m_resultTextRenderer->DrawString(text,
		D2D1::RectF(0.0f, height * 0.25f, width, height * 0.42f),
		D2D1_DRAW_TEXT_OPTIONS_NONE, true);
	for (bool proceed : {true, false})
	{
		const auto rect = getExitConfirmationButtonRect(width, height, proceed);
		const std::string label = proceed ? "進む" : "戻る";
		m_resultTextRenderer->DrawString(
			proceed == m_exitConfirmationProceed ? "> " + label + " <" : label,
			rect, D2D1_DRAW_TEXT_OPTIONS_NONE, true);
	}
}

void WallScene::drawFloorIntro()
{
	if (!m_floorIntro.isActive() || !m_floorIntroTextRenderer) return;
	const auto& settings = m_floorIntro.getSettings();
	if (m_floorIntroFontSize != settings.fontSize)
	{
		FontData font;
		font.font = FontList::FontName::Google;
		font.fontWeight = DWRITE_FONT_WEIGHT_BOLD;
		font.fontSize = settings.fontSize;
		font.textAlignment = DWRITE_TEXT_ALIGNMENT_CENTER;
		font.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
		font.Color = D2D1::ColorF(D2D1::ColorF::White);
		m_floorIntroTextRenderer->SetFont(font);
		m_floorIntroFontSize = settings.fontSize;
	}
	const float opacity = m_floorIntro.opacity();
	m_floorIntroTextRenderer->DrawFadedOverlay(
		"地下" + std::to_string(m_stageNumber) + "階",
		D2D1::RectF(0, 0, static_cast<float>(Application::GetWidth()),
			static_cast<float>(Application::GetHeight())),
		opacity, settings.backgroundOpacity * opacity);
}

void WallScene::drawStageExit()
{
	if (m_stageNumber == 0) return;
	const bool unlocked = isStageExitUnlocked();
	const Color color = unlocked ? Color(0.0f, 0.65f, 1.0f, 1.0f)
		: Color(0.0f, 0.25f, 0.55f, 0.8f);
	const Matrix4x4 identity = Matrix4x4::Identity;
	// 暗い青は未解放、明るい青は出口。判定と同じ半径で表示する。
	const float radius = m_stageExitRadius;
	for (int segmentIndex = 0; segmentIndex < 48; ++segmentIndex)
	{
		const float angle = PI * 2.0f * segmentIndex / 48.0f;
		const float nextAngle = PI * 2.0f * (segmentIndex + 1) / 48.0f;
		Vector3 from = m_stageExitPosition + Vector3(std::cos(angle), 0, std::sin(angle)) * radius;
		Vector3 to = m_stageExitPosition + Vector3(std::cos(nextAngle), 0, std::sin(nextAngle)) * radius;
		from.y = m_field->GetHeight2(from) + 1.8f;
		to.y = m_field->GetHeight2(to) + 1.8f;
		Segment line(from, to);
		line.SetWidth(6);
		line.Draw(identity, color);
	}
}

void WallScene::drawTimer()
{
	if (!m_timerTextRenderer) return;
	const TimerSettings& settings = Timer::getSettings();
	m_timerTextRenderer->DrawString(m_gameTimer.getDisplayText(),
		D2D1::RectF(settings.left, settings.top,
			static_cast<float>(Application::GetWidth()) - settings.left,
			settings.top + std::max(settings.fontSize, 1.0f) * 2.0f),
		D2D1_DRAW_TEXT_OPTIONS_NONE, true);
}

size_t WallScene::getLivingFollowerCount() const
{
	return static_cast<size_t>(std::count_if(m_followerCars.begin(), m_followerCars.end(),
		[](const auto& follower) { return follower != nullptr; }));
}

void WallScene::updateRewardLaunches(uint64_t deltaMicroseconds)
{
	bool launchStarted = false;
	for (auto& state : m_followerCarStates)
	{
		const auto previous = state.rewardLaunchRemainingMicroseconds;
		state.rewardLaunchRemainingMicroseconds -= std::min(previous, deltaMicroseconds);
		launchStarted |= previous > REWARD_LAUNCH_DURATION_MICROSECONDS &&
			state.rewardLaunchRemainingMicroseconds <= REWARD_LAUNCH_DURATION_MICROSECONDS;
	}
	// 同じフレームに何台飛び出しても、自陣の中心に1回だけ出す。
	if (launchStarted)
		m_collisionParticles.EmitDeliveryReward(m_playerRespawnPosition + Vector3(0, 3.0f, 0));
}

bool WallScene::getFollowerDrawSRT(size_t followerIndex, SRT& pose) const
{
	if (!m_followerCars[followerIndex]) return false;
	const auto remaining = m_followerCarStates[followerIndex].rewardLaunchRemainingMicroseconds;
	if (remaining > REWARD_LAUNCH_DURATION_MICROSECONDS) return false;
	pose = m_followerCars[followerIndex]->getSRT();
	if (remaining == 0) return true;

	const float t = 1.0f - static_cast<float>(remaining) / REWARD_LAUNCH_DURATION_MICROSECONDS;
	const float outward = 1.0f - (1.0f - t) * (1.0f - t);
	const Vector3 offset = pose.pos - m_playerRespawnPosition;
	pose.pos = m_playerRespawnPosition + offset * outward;
	pose.pos.y += 13.0f * 4.0f * t * (1.0f - t);
	pose.scale = pose.scale * (0.65f + 0.35f * t);
	return true;
}

void WallScene::startFollowerEscape(size_t followerIndex)
{
    if (followerIndex >= m_followerCars.size() || !m_followerCars[followerIndex]) return;
    auto& state = m_followerCarStates[followerIndex];
    if (state.isFleeing) return; // 再被水で消滅を延期しない。
    if (state.attachedCollectibleIndex >= 0 &&
        static_cast<size_t>(state.attachedCollectibleIndex) < m_collectibleItems.size())
    {
        const auto itemIndex = static_cast<size_t>(state.attachedCollectibleIndex);
        if (m_collectibleItems[itemIndex]) m_collectibleItems[itemIndex]->detachFollower(followerIndex);
        if (itemIndex < m_collectibleTransportRoutes.size()) m_collectibleTransportRoutes[itemIndex].reset();
    }
    releaseCombatFollower(followerIndex, false);
    state.attachedCollectibleIndex = -1;
    state.isFleeing = true;
    const auto direction = FollowerEscape::randomDirection(m_stageRandom);
    state.fleeDirection = Vector3(direction.x, 0, direction.z);
    state.fleeRemainingMicroseconds = BreathEnemy::getFollowerDeathDelayMicroseconds();
    if (m_aimedFollowerIndex == static_cast<int>(followerIndex))
    {
        m_aimedFollowerIndex = -1;
        m_isAimingThrow = false;
    }
}

void WallScene::advanceFollowerEscapeTimers(uint64_t deltaMicroseconds)
{
    for (size_t i = 0; i < m_followerCars.size(); ++i)
    {
        if (!m_followerCars[i] || !m_followerCarStates[i].isFleeing) continue;
        auto& time = m_followerCarStates[i].fleeRemainingMicroseconds;
        time -= std::min(time, deltaMicroseconds);
        if (time == 0) removeFollower(i);
    }
}

void WallScene::releaseCombatFollower(size_t followerIndex, bool waitingForRecall)
{
	if (followerIndex >= m_followerCars.size() || !m_followerCars[followerIndex]) return;
	auto& state = m_followerCarStates[followerIndex];
	if (state.attachedEnemyIndex >= 0 && static_cast<size_t>(state.attachedEnemyIndex) < m_enemies.size())
	{
		const auto& target = m_enemies[state.attachedEnemyIndex];
		if (target && target->isAirborne())
		{
			auto grounded = m_followerCars[followerIndex]->getSRT();
			grounded.pos = target->safeGroundPosition();
			m_followerCars[followerIndex]->setSRT(grounded);
		}
	}
	state.attachedEnemyIndex = -1;
	state.attachedBreakableWallSlot = -1;
	state.attackElapsedMicroseconds = 0;
	state.combatAttachmentOffset = Vector3(0, 0, 0);
	state.isThrown = false;
	state.isWaitingForRecall = waitingForRecall;
	state.throwVelocity = Vector3(0, 0, 0);
	state.throwTime = 0.0f;
	m_followerAvoidSides[followerIndex] = 0;
	auto srt = m_followerCars[followerIndex]->getSRT();
	srt.pos.y = m_field->GetHeight2(srt.pos);
	srt.rot.x = srt.rot.z = 0.0f;
	m_followerCars[followerIndex]->setSRT(srt);
	m_followerCars[followerIndex]->stopMove();
}

void WallScene::damageEnemy(size_t bossIndex, float damage)
{
	if (bossIndex >= m_enemies.size() || !m_enemies[bossIndex] ||
		m_bossEnemyHealth[bossIndex] <= 0.0f || damage <= 0.0f) return;
	const auto& enemySettings = m_enemies[bossIndex]->settings();
	const float previousHealth = m_bossEnemyHealth[bossIndex];
	m_bossEnemyHealth[bossIndex] = std::max(
		0.0f,
		m_bossEnemyHealth[bossIndex] -
		damage);
	m_bossEnemyDamageBarHealth[bossIndex] = std::max(
		m_bossEnemyDamageBarHealth[bossIndex],
		static_cast<float>(previousHealth));
	m_bossEnemyDamageBarDelay[bossIndex] =
		enemySettings.damageBarDelaySeconds;

	// 体力が0になった瞬間、敵の位置・大きさ・モデルを引き継いだ運搬アイテムへ変換する。
	if (previousHealth > 0 &&
		m_bossEnemyHealth[bossIndex] <= 0)
	{
        if (ENEMY_DEFEAT_EFFECT_ENABLED)
        {
            // 空中撃破も、その瞬間の位置で一度だけ虹色の粒を出す。
            const auto defeatSphere = transformBSphere(m_localbsplayer, m_enemies[bossIndex]->getSRT());
            m_collisionParticles.EmitEnemyDefeat(defeatSphere.center);
        }

		// 敵AI側の移動・壁回避・追跡状態を破棄し、位置と見た目だけを引き継ぐ。
		m_bossEnemyTargetIndices[bossIndex] = BOSS_TARGET_NONE;
		m_enemyChaseRoutes[bossIndex].reset();
		m_enemies[bossIndex]->setWallAvoidSide(0);
		m_enemies[bossIndex]->setWallHit(false);
		const bool defeatedInAir = m_enemies[bossIndex]->isAirborne();
		m_enemies[bossIndex]->onDefeated();
		auto defeatedSrt = m_enemies[bossIndex]->getSRT();
		defeatedSrt.pos.y = m_field->GetHeight2(defeatedSrt.pos);
		m_enemies[bossIndex]->setSRT(defeatedSrt);

		auto defeatedEnemyCollectible =
			std::make_unique<CollectibleItem>(
				this,
				enemySettings.defeatedCollectibleRequiredFollowerCount,
				CollectibleItem::VisualType::DefeatedEnemy,
				enemy::getDefeatTransportDelayMicroseconds());
		defeatedEnemyCollectible->init();
        defeatedEnemyCollectible->setDefeatedEnemyMeshId(m_enemies[bossIndex]->meshId());
		defeatedEnemyCollectible->setSRT(
			m_enemies[bossIndex]->getSRT());
		m_collectibleItems.push_back(
			std::move(defeatedEnemyCollectible));

		// 敵側の残像と体力バーは消し、以降は収集アイテム側だけを描画する。
		m_bossEnemyDamageBarHealth[bossIndex] = 0.0f;
		m_bossEnemyDamageBarDelay[bossIndex] = 0.0f;
		for (size_t i = 0; i < m_followerCars.size(); ++i)
			if (m_followerCars[i] && m_followerCarStates[i].attachedEnemyIndex == static_cast<int>(bossIndex))
			{
				if (defeatedInAir)
				{
					auto followerSrt = m_followerCars[i]->getSRT();
					followerSrt.pos = defeatedSrt.pos;
					m_followerCars[i]->setSRT(followerSrt);
				}
				releaseCombatFollower(i, true);
			}
	}
}

void WallScene::damageBreakableWall(size_t wallSlot, float damage)
{
	if (wallSlot >= BREAKABLE_WALL_COUNT || m_breakableWallHealth[wallSlot] <= 0.0f || damage <= 0.0f) return;
	m_breakableWallHealth[wallSlot] = std::max(0.0f, m_breakableWallHealth[wallSlot] - damage);
	updateBreakableWallHeight(*m_walls[BREAKABLE_WALL_FIRST_INDEX + wallSlot],
		m_breakableWallHealth[wallSlot], m_stageSettings.breakableWalls[wallSlot]);
	if (m_breakableWallHealth[wallSlot] <= 0.0f)
		for (size_t i = 0; i < m_followerCars.size(); ++i)
			if (m_followerCars[i] && m_followerCarStates[i].attachedBreakableWallSlot == static_cast<int>(wallSlot))
				releaseCombatFollower(i, true);
}

void WallScene::updateAttachedFollowerAttacks(uint64_t deltaMicroseconds)
{
	const auto& settings = player::getThrowSettings();
	for (size_t i = 0; i < m_followerCars.size(); ++i)
	{
		if (!m_followerCars[i]) continue;
		auto& state = m_followerCarStates[i];
		const int targetEnemy = state.attachedEnemyIndex;
		const int targetWall = state.attachedBreakableWallSlot;
		if (targetEnemy < 0 && targetWall < 0) continue;
		const bool validEnemy = targetEnemy >= 0 && static_cast<size_t>(targetEnemy) < m_enemies.size() &&
			m_enemies[targetEnemy] && m_bossEnemyHealth[targetEnemy] > 0.0f;
		const bool validWall = targetWall >= 0 && targetWall < BREAKABLE_WALL_COUNT &&
			m_breakableWallHealth[targetWall] > 0.0f;
		if (!validEnemy && !validWall) { releaseCombatFollower(i, true); continue; }
		const float thrownDamage = validEnemy ? static_cast<float>(m_enemies[targetEnemy]->settings().thrownCarDamage) : 1.0f;
		uint64_t attackHits = 0;
		const float damage = FollowerAttack::damageForElapsed(deltaMicroseconds, state.attackElapsedMicroseconds,
			settings.attachedAttackIntervalSeconds, thrownDamage, settings.attachedAttackDamageMultiplier, &attackHits);
		if (damage <= 0.0f) continue;
		// 車体の対象側の端から火花を出す。破壊・撃破で接続が解除される前に位置を取得する。
		const auto followerSphere = transformBSphere(m_localbsplayer, m_followerCars[i]->getSRT());
		const Vector3 targetPosition = validEnemy ? m_enemies[targetEnemy]->getSRT().pos :
		    m_walls[BREAKABLE_WALL_FIRST_INDEX + targetWall]->getSRT().pos;
		Vector3 outward = followerSphere.center - targetPosition;
		outward.y = 0.0f;
		const float length = std::sqrt(outward.x * outward.x + outward.z * outward.z);
		outward = length > 0.0001f ? outward * (1.0f / length) : Vector3(1, 0, 0);
		Vector3 sparkPosition = followerSphere.center - outward * followerSphere.radius;
		sparkPosition.y += followerSphere.radius * 0.25f;
		m_collisionParticles.EmitAttachedAttack(sparkPosition, outward, attackHits);
		if (validEnemy) damageEnemy(static_cast<size_t>(targetEnemy), damage);
		else damageBreakableWall(static_cast<size_t>(targetWall), damage);
	}
}

void WallScene::removeFollower(size_t followerIndex)
{
	if (followerIndex >= m_followerCars.size() || !m_followerCars[followerIndex]) return;

	// 接続中ならその1台だけ外す。残りが必要台数未満ならアイテム側で停止する。
	for (size_t itemIndex = 0; itemIndex < m_collectibleItems.size(); ++itemIndex)
	{
		if (m_collectibleItems[itemIndex] &&
			m_collectibleItems[itemIndex]->detachFollower(followerIndex) &&
			itemIndex < m_collectibleTransportRoutes.size())
		{
			m_collectibleTransportRoutes[itemIndex].reset();
		}
	}
	for (size_t enemyIndex = 0; enemyIndex < m_bossEnemyTargetIndices.size(); ++enemyIndex)
	{
		if (m_bossEnemyTargetIndices[enemyIndex] == static_cast<int>(followerIndex))
		{
			m_bossEnemyTargetIndices[enemyIndex] = BOSS_TARGET_NONE;
			m_enemyChaseRoutes[enemyIndex].reset();
			m_enemies[enemyIndex]->stopMove();
		}
	}
	if (m_aimedFollowerIndex == static_cast<int>(followerIndex))
	{
		m_aimedFollowerIndex = -1;
		m_isAimingThrow = false;
	}
	m_followerCarStates[followerIndex] = FollowerCarState{};
	m_followerAvoidSides[followerIndex] = 0;
	m_followerCars[followerIndex]->dispose();
	m_followerCars[followerIndex].reset();
	m_deliveryRewardNotice.loseFollowers(1);
}

bool WallScene::removeFollowerTouchingChaseEnemy(size_t followerIndex,
	const GM31::GE::Collision::BoundingSphere& before,
	const GM31::GE::Collision::BoundingSphere& after,
	const std::vector<TransportNavigation::Wall>& walls)
{
	if (followerIndex >= m_followerCars.size() || !m_followerCars[followerIndex]) return false;
	for (const auto& chaseEnemy : m_chaseEnemies)
	{
        if (!chaseEnemy->canTouchFollowers()) continue;
		const auto chaseSphere = transformBSphere(m_localbsplayer, chaseEnemy->getSRT());
		if (ChaseEnemy::touchesFollower(before, after, chaseSphere, walls))
		{
			removeFollower(followerIndex);
			return true;
		}
	}
	return false;
}

void WallScene::updatePlayerContactDamage(
    const GM31::GE::Collision::BoundingSphere& beforePlayer,
    const std::vector<TransportNavigation::Wall>& walls)
{
    if (!m_player || m_player->isDead()) return;
    const auto playerSphere = transformBSphere(m_localbsplayer, m_player->getSRT());
    int damage = 0;
    // 同じフレームで複数体に触れた場合、最大のダメージを1回だけ受ける。
    const auto checkContact = [&](const enemy& target)
    {
        if (target.isAirborne()) return;
        const auto enemySphere = transformBSphere(m_localbsplayer, target.getSRT());
        if (ChaseEnemy::touchesFollower(beforePlayer, playerSphere, enemySphere, walls))
            damage = std::max(damage, target.contactDamage());
    };
    for (size_t i = 0; i < m_enemies.size(); ++i)
        if (m_enemies[i] && m_bossEnemyHealth[i] > 0) checkContact(*m_enemies[i]);
    for (const auto& chase : m_chaseEnemies)
        if (chase && chase->canTouchFollowers()) checkContact(*chase);
    m_player->takeContactDamage(damage);
}

void WallScene::drawPlayerHealth()
{
    if (!m_player || !m_followerCountTextRenderer) return;
    const auto& settings = player::getHealthSettings();
    m_followerCountTextRenderer->DrawHealthCircle(
        D2D1::Point2F(static_cast<float>(Application::GetWidth()) - settings.hudRightOffset,
            static_cast<float>(Application::GetHeight()) - settings.hudBottomOffset),
        settings.hudRadius, m_player->getHealthRatio());
}

void WallScene::drawFollowerCount()
{
	if (!m_followerCountTextRenderer) return;
	const TimerSettings& settings = Timer::getSettings();
	// 運搬中・待機中も含めた現在の総数を、画面右下に表示する。
	m_followerCountTextRenderer->DrawString(
		"車: " + std::to_string(getLivingFollowerCount()),
		D2D1::RectF(settings.left, settings.top,
			static_cast<float>(Application::GetWidth()) - settings.left,
			static_cast<float>(Application::GetHeight()) - settings.top),
		D2D1_DRAW_TEXT_OPTIONS_NONE, true);
}

void WallScene::drawDeliveryRewards()
{
    const float opacity = m_deliveryRewardNotice.opacity();
    if (opacity <= 0.0f) return;
    const auto& settings = Timer::getSettings();
    const float width = static_cast<float>(Application::GetWidth());
    const float height = static_cast<float>(Application::GetHeight());
    const float fontSize = std::max(settings.fontSize, 1.0f);
    const float gap = fontSize * 0.25f;
    if (m_timerTextRenderer && m_timerRewardTextRenderer && m_deliveryRewardNotice.seconds() > 0)
    {
        DWRITE_TEXT_METRICS metrics{};
        if (SUCCEEDED(m_timerTextRenderer->MeasureString(m_gameTimer.getDisplayText(),
            width - settings.left * 2.0f, fontSize * 2.0f, metrics)))
        {
            // 中央揃えのタイマーの実際の文字幅から、右端を求める。
            const float left = settings.left + metrics.left + metrics.width + gap;
            m_timerRewardTextRenderer->DrawStringFaded(
                "+" + std::to_string(m_deliveryRewardNotice.seconds()),
                D2D1::RectF(left + settings.timerRewardOffsetX, settings.top + settings.timerRewardOffsetY,
                    width - settings.left + settings.timerRewardOffsetX,
                    settings.top + fontSize * 2.0f + settings.timerRewardOffsetY), m_deliveryRewardNotice.secondsOpacity());
        }
    }
    if (m_followerCountTextRenderer && m_followerRewardTextRenderer && m_deliveryRewardNotice.followers() > 0)
    {
        DWRITE_TEXT_METRICS metrics{};
        if (SUCCEEDED(m_followerCountTextRenderer->MeasureString(
            "車: " + std::to_string(getLivingFollowerCount()), width - settings.left * 2.0f,
            height - settings.top * 2.0f, metrics)))
        {
            // 右下の総数より一行上。同じ右端に揃える。
            const float bottom = settings.top + metrics.top - gap;
            m_followerRewardTextRenderer->DrawStringFaded(
                std::string(m_deliveryRewardNotice.isFollowerLoss() ? "-" : "+") +
                    std::to_string(m_deliveryRewardNotice.followers()),
                D2D1::RectF(settings.left + settings.followerRewardOffsetX, settings.top + settings.followerRewardOffsetY,
                    width - settings.left + settings.followerRewardOffsetX,
                    bottom + settings.followerRewardOffsetY), m_deliveryRewardNotice.followerOpacity());
        }
    }
}

void WallScene::drawCollectionProgress()
{
	if (!m_collectionProgressTextRenderer) return;
	const TimerSettings& settings = Timer::getSettings();
	m_collectionProgressTextRenderer->DrawString(
		"地下" + std::to_string(m_stageNumber) + "階  " +
			std::to_string(getDeliveredItemCount()) + "/" +
			std::to_string(m_totalCollectibleItemCount) +
			(isStageExitUnlocked() ? "    青いサークルに向かう" : ""),
		D2D1::RectF(settings.left, settings.top,
			static_cast<float>(Application::GetWidth()) - settings.left,
			static_cast<float>(Application::GetHeight()) - settings.top),
		D2D1_DRAW_TEXT_OPTIONS_NONE, true);
}

void WallScene::init()
{
	applySceneLighting(false);
	Renderer::SetClearColor(SCENE_LIGHTING_SETTINGS.backgroundColor);

	// ウィンドウ全体を覆うタイトル画像を作成する。
	m_titleSprite = std::make_unique<CSprite>(
		static_cast<int>(Application::GetWidth()),
		static_cast<int>(Application::GetHeight()),
		"assets/texture/Title.png");

	// 収集アイテムの必要台数を頭上へ表示するためのフォントを初期化する。
	FontData collectibleFont;
	collectibleFont.font = FontList::FontName::Google;
	collectibleFont.fontWeight = DWRITE_FONT_WEIGHT_BOLD;
	collectibleFont.fontSize = 32.0f;
	collectibleFont.textAlignment = DWRITE_TEXT_ALIGNMENT_CENTER;
	collectibleFont.Color = D2D1::ColorF(D2D1::ColorF::White);
	collectibleFont.shadowColor = D2D1::ColorF(D2D1::ColorF::Black);
	collectibleFont.shadowOffset = D2D1::Point2F(2.0f, 2.0f);
	m_collectibleTextRenderer =
		std::make_unique<DirectWrite>(collectibleFont);
	if (FAILED(
		m_collectibleTextRenderer->Init(Renderer::GetSwapChain())))
	{
		m_collectibleTextRenderer.reset();
	}

	// タイマーは中央上の白文字。大きさ・余白・時間はsystem/Timer.cppで調整する。
	FontData timerFont = collectibleFont;
	timerFont.fontSize = std::max(Timer::getSettings().fontSize, 1.0f);
	timerFont.textAlignment = DWRITE_TEXT_ALIGNMENT_CENTER;
	timerFont.Color = D2D1::ColorF(D2D1::ColorF::White);
	m_timerTextRenderer = std::make_unique<DirectWrite>(timerFont);
	if (FAILED(m_timerTextRenderer->Init(Renderer::GetSwapChain())))
	{
		m_timerTextRenderer.reset();
	}

	// 左下の運搬進捗もタイマーと同じ白文字・大きさを使う。
	FontData collectionProgressFont = timerFont;
	collectionProgressFont.textAlignment = DWRITE_TEXT_ALIGNMENT_LEADING;
	collectionProgressFont.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_FAR;
	m_collectionProgressTextRenderer = std::make_unique<DirectWrite>(collectionProgressFont);
	if (FAILED(m_collectionProgressTextRenderer->Init(Renderer::GetSwapChain())))
	{
		m_collectionProgressTextRenderer.reset();
	}

	// タイマーと同じ書体・大きさ・色で、フォロワー総数を右下に揃える。
	FontData followerCountFont = timerFont;
	followerCountFont.textAlignment = DWRITE_TEXT_ALIGNMENT_TRAILING;
	followerCountFont.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_FAR;
	m_followerCountTextRenderer = std::make_unique<DirectWrite>(followerCountFont);
	if (FAILED(m_followerCountTextRenderer->Init(Renderer::GetSwapChain())))
	{
		m_followerCountTextRenderer.reset();
	}

	FontData timerRewardFont = timerFont;
	timerRewardFont.textAlignment = DWRITE_TEXT_ALIGNMENT_LEADING;
	m_timerRewardTextRenderer = std::make_unique<DirectWrite>(timerRewardFont);
	if (FAILED(m_timerRewardTextRenderer->Init(Renderer::GetSwapChain()))) m_timerRewardTextRenderer.reset();
	m_followerRewardTextRenderer = std::make_unique<DirectWrite>(followerCountFont);
	if (FAILED(m_followerRewardTextRenderer->Init(Renderer::GetSwapChain()))) m_followerRewardTextRenderer.reset();

	FontData resultFont = collectibleFont;
	resultFont.fontSize = 48.0f;
	m_resultTextRenderer = std::make_unique<DirectWrite>(resultFont);
	if (FAILED(m_resultTextRenderer->Init(Renderer::GetSwapChain())))
	{
		m_resultTextRenderer.reset();
	}
	// リザルト専用。階層移動の確認表示とは別に、画面サイズに合わせて調整する。
	FontData resultDisplayFont = resultFont;
	resultDisplayFont.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
	m_resultDisplayTextRenderer = std::make_unique<DirectWrite>(resultDisplayFont);
	if (FAILED(m_resultDisplayTextRenderer->Init(Renderer::GetSwapChain())))
	{
		m_resultDisplayTextRenderer.reset();
	}
	m_resultDisplayFontSize = resultDisplayFont.fontSize;

	// 開始表示専用のフォント。文字サイズは各階の設定を初回描画時に適用する。
	m_floorIntroTextRenderer = std::make_unique<DirectWrite>(resultFont);
	if (FAILED(m_floorIntroTextRenderer->Init(Renderer::GetSwapChain())))
	{
		m_floorIntroTextRenderer.reset();
	}
	m_floorIntroFontSize = 0.0f;

	// ローカル軸表示用線分の初期化
	m_segments[0] = std::make_unique<Segment>(
		Vector3(0, 0, 0), Vector3(100, 0, 0));
	m_segments[1] = std::make_unique<Segment>(
		Vector3(0, 0, 0), Vector3(0, 100, 0));
	m_segments[2] = std::make_unique<Segment>(
		Vector3(0, 0, 0), Vector3(0, 0, 100));

	// シェーダを生成
	std::unique_ptr<CShader> shader = std::make_unique<CShader>();
	shader->Create(
		"shader/vertexLightingVS.hlsl",
		"shader/vertexLightingPS.hlsl");
	ShaderManager::Register<CShader>("Shader3D", std::move(shader));
	auto caveWallShader = std::make_unique<CShader>();
	caveWallShader->Create("shader/vertexLightingVS.hlsl", "shader/caveWallPS.hlsl");
	ShaderManager::Register<CShader>(CAVE_WALL_SHADER_ID, std::move(caveWallShader));

	// メッシュを生成
	for (int cnt = 0; cnt < g_loadmodel.size(); ++cnt)
	{
		std::unique_ptr<CStaticMesh> mesh = std::make_unique<CStaticMesh>();
		mesh->Load(
			g_loadmodel[cnt].filename,
			g_loadmodel[cnt].texdirectoryname);

		std::unique_ptr<CStaticMeshRenderer> meshrenderer =
			std::make_unique<CStaticMeshRenderer>();
		meshrenderer->Init(*mesh);

		g_loadmodel[cnt].meshid = getfilename(g_loadmodel[cnt].filename);

		MeshManager::RegisterMesh<CStaticMesh>(
			g_loadmodel[cnt].meshid, std::move(mesh));
		MeshManager::RegisterMeshRenderer<CStaticMeshRenderer>(
			g_loadmodel[cnt].meshid, std::move(meshrenderer));
	}

	// PLAYER BS作成
	{
		CStaticMesh* mesh = MeshManager::getMesh<CStaticMesh>("car000.x");
		const std::vector<VERTEX_3D>& vertices = mesh->GetVertices();

		std::vector<Vector3> vs;
		for (const auto& v : vertices)
		{
			vs.push_back(v.Position);
		}

		SRT srt{};
		m_localbsplayer = GM31::GE::Collision::calcBSphere(vs, srt);
	}

	// 人型収集アイテムのローカル境界球を作成する。
	{
		CStaticMesh* mesh =
			MeshManager::getMesh<CStaticMesh>("man.fbx");
		const std::vector<VERTEX_3D>& vertices =
			mesh->GetVertices();

		std::vector<Vector3> positions;
		positions.reserve(vertices.size());
		for (const auto& vertex : vertices)
		{
			positions.push_back(vertex.Position);
		}

		SRT srt{};
		m_localbscollectible =
			GM31::GE::Collision::calcBSphere(positions, srt);
	}

	// 8側の壁選択式デバッグ
	DebugUI::RedistDebugFunction([this]() {
		DebugWalls();
		});

	// 9側のフリーカメラ
	DebugUI::RedistDebugFunction([this]() {
		DebugFreeCamera();
		});

	// 9側の地形凹凸
	DebugUI::RedistDebugFunction([this]() {
		DebugFieldUnduration();
		});

	// ImGuiがホイール入力を更新した直後に保存し、次のゲーム更新で1度だけ使う。
	DebugUI::RedistDebugFunction([this]() {
		m_pendingTopDownCameraWheelSteps = m_isTopDownCamera && !m_isPaused
			? ImGui::GetIO().MouseWheel
			: 0.0f;
		});

	SphereDrawerInit();
	resetGame();
}

// 初回開始とリザルトからの再挑戦で共通の初期状態を作る。
// 画像・メッシュ・フォントの読み込みとデバッグ登録はinitで1回だけ行う。
void WallScene::resetGame()
{
	startStage(START_STAGE_NUMBER);
	m_isTitle = true;
	m_floorIntro.reset();
	m_gameTimer.reset();
	m_deliveryRewardNotice.reset();
}

void WallScene::initializeStage0()
{
	initializeStage(std::make_unique<Stage0>());
}

void WallScene::initializeStage1()
{
	initializeStage(std::make_unique<Stage1>());
}

void WallScene::initializeStage2()
{
	initializeStage(std::make_unique<Stage2>());
}

void WallScene::initializeStage3()
{
	initializeStage(std::make_unique<Stage3>());
}

void WallScene::initializeStage4()
{
	initializeStage(std::make_unique<Stage4>());
}

void WallScene::initializeStage5()
{
	initializeStage(std::make_unique<Stage5>());
}

// 配置はステージ別、タイマー・運搬・戦闘・隊列の初期化は共通。
void WallScene::initializeStage(std::unique_ptr<Stage> stage, bool chooseReflection)
{
	m_floorIntro.reset();
	m_stage = std::move(stage);
	// 入場・再挑戦・デバッグ移動ごとに一度だけ、各25%で配置を選ぶ。
	// ポーズからのやり直しは、直前と同じマップの向きで再開する。
	if (chooseReflection)
	{
		m_stageReflection = static_cast<StageReflection>(
			std::uniform_int_distribution<int>(0, 3)(m_stageRandom));
	}
	m_stageSettings = reflectStageSettings(m_stage->getSettings(), m_stageReflection);
	const StageSettings& stageSettings = m_stageSettings;
	m_stageNumber = stageSettings.number;
	m_stageExitPosition = stageSettings.exitPosition;
	m_stageExitRadius = stageSettings.exitRadius;
	m_exitConfirmationOpen = false;
	m_exitConfirmationDismissed = false;
	m_exitConfirmationProceed = true;
	m_exitConfirmationMouseX = 0;
	m_exitConfirmationMouseY = 0;
	m_isTitle = true;
	m_isResult = false;
	m_isClear = false;
	m_isPaused = false;
	m_pauseMenuSelection = 0;
	m_pauseMouseX = 0;
	m_pauseMouseY = 0;
	m_totalCollectibleItemCount = 0;
	m_resultCollectedItemCount = 0;
	m_gameTimer.reset();
	m_deliveryRewardNotice.reset();

	const GameplayCameraSettings& cameraSettings = Camera::getSettings();
	const FollowerCarSettings& followerSettings =
		FollowerCar::getSettings();

	// 初期視点はcamera.cppで設定する。デフォルトは見下ろし視点。
	m_isTopDownCamera = cameraSettings.startTopDown;
	m_pendingTopDownCameraWheelSteps = 0.0f;
	m_topDownCameraAngleDegrees = Camera::clampTopDownAngle(
		cameraSettings.topDownInitialAngleDegrees);
	m_camera.Init();

	// 回収・運搬途中のアイテムも破棄し、初回と同じ配置処理で作り直す。
	for (auto& collectible : m_collectibleItems)
	{
		if (collectible) collectible->dispose();
	}

	m_player = std::make_unique<player>(this);
	m_player->init();

	m_field = std::make_unique<field>(this);
	m_field->setsize(MAP_FIELD_SIZE_X, MAP_FIELD_SIZE_Z);
	m_field->setCaveSurface(m_stageNumber == 1);
	m_field->init();


	// 添付マップに合わせて、外周・固定壁・破壊壁を生成する。
	constexpr float BOUNDARY_WALL_HEIGHT = 100.0f;
	constexpr float BOUNDARY_WALL_CENTER_Y = BOUNDARY_WALL_HEIGHT * 0.5f;
	constexpr float FIELD_HALF_SIZE_X = MAP_FIELD_SIZE_X * 0.5f;
	constexpr float FIELD_HALF_SIZE_Z = MAP_FIELD_SIZE_Z * 0.5f;
	for (int wallSlot = 0;
		wallSlot < BREAKABLE_WALL_COUNT;
		++wallSlot)
	{
		m_breakableWallHealth[wallSlot] = static_cast<size_t>(wallSlot) < stageSettings.breakableWalls.size()
			? std::max(stageSettings.breakableWalls[wallSlot].durability, 0) : 0;
	}

	// 各マップの白いサークルを自陣兼リスポーン地点にする。
	m_playerRespawnPosition = stageSettings.playerStartPosition;
	m_playerRespawnPosition.y =
		m_field->GetHeight2(m_playerRespawnPosition);
	SRT playerStartSrt = m_player->getSRT();
	playerStartSrt.pos = m_playerRespawnPosition;
	m_player->setSRT(playerStartSrt);

	for (int wcnt = 0; wcnt < WALLNUM; ++wcnt)
	{
		m_walls[wcnt] = std::make_unique<wall>(this);
		m_walls[wcnt]->init();

		SRT wallSrt = m_walls[wcnt]->getSRT();
		wallSrt.rot.y = 0.0f;
		float wallHeight = BOUNDARY_WALL_HEIGHT;

		if (wcnt < BOUNDARY_WALL_COUNT)
		{
			switch (wcnt)
			{
			case 0:
				// 奥側（-Z）
				wallSrt.pos = Vector3(
					0.0f, BOUNDARY_WALL_CENTER_Y, -FIELD_HALF_SIZE_Z);
				m_walls[wcnt]->setwidth(
					MAP_FIELD_SIZE_X + WALL_COLLISION_DEPTH * 2.0f);
				break;

			case 1:
				// 手前側（+Z）
				wallSrt.pos = Vector3(
					0.0f, BOUNDARY_WALL_CENTER_Y, FIELD_HALF_SIZE_Z);
				m_walls[wcnt]->setwidth(
					MAP_FIELD_SIZE_X + WALL_COLLISION_DEPTH * 2.0f);
				break;

			case 2:
				// 左側（-X）
				wallSrt.pos = Vector3(
					-FIELD_HALF_SIZE_X, BOUNDARY_WALL_CENTER_Y, 0.0f);
				wallSrt.rot.y = PI * 0.5f;
				m_walls[wcnt]->setwidth(
					MAP_FIELD_SIZE_Z + WALL_COLLISION_DEPTH * 2.0f);
				break;

			case 3:
				// 右側（+X）
				wallSrt.pos = Vector3(
					FIELD_HALF_SIZE_X, BOUNDARY_WALL_CENTER_Y, 0.0f);
				wallSrt.rot.y = PI * 0.5f;
				m_walls[wcnt]->setwidth(
					MAP_FIELD_SIZE_Z + WALL_COLLISION_DEPTH * 2.0f);
				break;
			}
		}
		else
		{
			const int fixedWallSlot =
				wcnt - BOUNDARY_WALL_COUNT;
			if (fixedWallSlot >= 0 &&
				fixedWallSlot < FIXED_INTERIOR_WALL_COUNT)
			{
				const FixedWallSettings settings =
					static_cast<size_t>(fixedWallSlot) < stageSettings.fixedWalls.size()
					? stageSettings.fixedWalls[fixedWallSlot] : FixedWallSettings{};
				wallSrt.pos = settings.position;
				wallSrt.pos.y = m_field->GetHeight2(wallSrt.pos) +
					settings.height * 0.5f;
				wallSrt.rot.y = settings.rotationY;
				m_walls[wcnt]->setwidth(settings.width);
				wallHeight = settings.height;
			}
			else
			{
				const int breakableWallSlot =
					getBreakableWallSlot(wcnt);
				const BreakableWallSettings settings =
					static_cast<size_t>(breakableWallSlot) < stageSettings.breakableWalls.size()
					? stageSettings.breakableWalls[breakableWallSlot] : BreakableWallSettings{};
				wallSrt.pos = settings.position;
				wallSrt.pos.y = m_field->GetHeight2(wallSrt.pos) +
					settings.height * 0.5f;
				wallSrt.rot.y = settings.rotationY;
				m_walls[wcnt]->setwidth(settings.width);
				wallHeight = settings.height;
			}
		}

		// テスト空間は外周壁も無効にし、床だけを残す。
		if (m_stageNumber == 0)
		{
			wallHeight = 0.0f;
			m_walls[wcnt]->setwidth(0.0f);
		}
		m_walls[wcnt]->setheight(wallHeight);
		m_walls[wcnt]->setSRT(wallSrt);
		if (wallHeight > 0.0f && m_walls[wcnt]->getwidth() > 0.0f)
			m_walls[wcnt]->calcEqation();
	}

	// ステージ開始時も、壁を判定してから初期カメラを配置する。
	updateGameplayCamera(0, true);

	// 通常敵とWanderEnemyを共通の戦闘・運搬用配列へ配置する。
	const auto& enemyStartPositions = stageSettings.enemies;
	const auto& wanderRoutes = stageSettings.wanderRoutes;
	const size_t enemyCount = enemyStartPositions.size() + wanderRoutes.size() + stageSettings.breathEnemies.size();
	m_enemies.clear();
	m_enemies.reserve(enemyCount);
	m_enemyChaseRoutes.clear();
	m_enemyChaseRoutes.resize(enemyCount);
	m_playerEnemyCollisionStates.assign(enemyCount, 0);
	m_bossEnemyHealth.assign(enemyCount, 0);
	m_bossEnemyDamageBarHealth.assign(enemyCount, 0.0f);
	m_bossEnemyDamageBarDelay.assign(enemyCount, 0.0f);
	m_bossEnemyTargetIndices.assign(enemyCount, BOSS_TARGET_NONE);

	for (size_t bossIndex = 0; bossIndex < enemyCount; ++bossIndex)
	{
		std::unique_ptr<enemy> bossEnemy;
		Vector3 spawnPosition;
		if (bossIndex < enemyStartPositions.size())
		{
			bossEnemy = std::make_unique<enemy>(this);
			bossEnemy->init();
			spawnPosition = enemyStartPositions[bossIndex];
		}
        else if (bossIndex >= enemyStartPositions.size() + wanderRoutes.size())
        {
            bossEnemy = std::make_unique<BreathEnemy>(this);
            bossEnemy->init();
            spawnPosition = stageSettings.breathEnemies[bossIndex - enemyStartPositions.size() - wanderRoutes.size()];
        }
		else
		{
			const auto& route = wanderRoutes[bossIndex - enemyStartPositions.size()];
			auto wander = std::make_unique<WanderEnemy>(this);
			wander->init();
			wander->setPatrolRoute(route);
			spawnPosition = route.empty() ? Vector3(0, 0, 0) : route.front();
			bossEnemy = std::move(wander);
		}
		const auto& enemySettings = bossEnemy->settings();
		SRT bossSrt = bossEnemy->getSRT();
		bossSrt.pos = spawnPosition;
		bossSrt.pos.y = m_field->GetHeight2(bossSrt.pos);
		Vector3 bossToCenter = Vector3(0.0f, 0.0f, 0.0f) - bossSrt.pos;
		bossToCenter.y = 0.0f;
		if (lengthXZ(bossToCenter) > 0.0001f)
		{
			bossSrt.rot.y =
				std::atan2(-bossToCenter.x, -bossToCenter.z);
		}
		bossSrt.scale = Vector3(
			enemySettings.scale,
			enemySettings.scale,
			enemySettings.scale);
		bossEnemy->setSRT(bossSrt);
		bossEnemy->setHomePosition(bossSrt.pos);
		m_enemies.push_back(std::move(bossEnemy));
		m_bossEnemyHealth[bossIndex] = enemySettings.maxHealth;
		m_bossEnemyDamageBarHealth[bossIndex] =
			static_cast<float>(enemySettings.maxHealth);
	}

	// 通常敵とは別に生成し、体力配列と運搬総数へ加えない。
	m_chaseEnemies.clear();
	for (const Vector3& spawnPosition : stageSettings.chaseEnemies)
	{
		auto chaseEnemy = std::make_unique<ChaseEnemy>(this);
		chaseEnemy->init();
		SRT chaseSrt = chaseEnemy->getSRT();
		chaseSrt.pos = spawnPosition;
		chaseSrt.pos.y = m_field->GetHeight2(chaseSrt.pos);
		chaseEnemy->setSRT(chaseSrt);
        chaseEnemy->setRespawnPositions(stageSettings.chaseRespawnPositions.empty()
            ? stageSettings.chaseEnemies : stageSettings.chaseRespawnPositions);
		m_chaseEnemies.push_back(std::move(chaseEnemy));
	}

	// 各マップの黄色い星位置へ収集アイテムを配置する。
	m_collectibleItems.clear();
	m_collectibleTransportRoutes.clear();
	const size_t collectibleCount = stageSettings.collectibles.size();
	m_collectibleItems.reserve(collectibleCount + enemyCount);
	const CollectibleItemSettings& collectibleSettings =
		CollectibleItem::getSettings();
	const float collectibleScale =
		(m_localbscollectible.radius > 0.0001f)
		? (m_localbsplayer.radius *
			collectibleSettings.playerSizeMultiplier) /
			m_localbscollectible.radius
		: 1.0f;

	for (size_t collectibleIndex = 0;
		collectibleIndex < collectibleCount;
		++collectibleIndex)
	{
		Vector3 spawnPosition = stageSettings.collectibles[collectibleIndex];
		spawnPosition.y = m_field->GetHeight2(spawnPosition);
		auto collectible =
			std::make_unique<CollectibleItem>(this);
		collectible->init();
		SRT collectibleSrt = collectible->getSRT();
		collectibleSrt.pos = spawnPosition;
		collectibleSrt.scale = Vector3(
			collectibleScale,
			collectibleScale,
			collectibleScale);
		collectible->setSRT(collectibleSrt);
		m_collectibleItems.push_back(std::move(collectible));
	}

	// 倒した後に運べる敵も最初から総数へ含め、敵を倒しても分母を増やさない。
	m_totalCollectibleItemCount = m_collectibleItems.size() + m_enemies.size();

	// 現在使用する追従車を、プレイヤー後方へ集団で配置する。
	m_followerCars.clear();
	m_followerCarStates.clear();
	m_followerAvoidSides.clear();
	m_playerWallCollisionStates.fill(0);
	m_collisionParticles.Clear();
	m_isAimingThrow = false;
	m_isThrowRangeVisible = true;
	m_isRecallRangeVisible = false;
	m_aimedFollowerIndex = -1;
	m_throwAimPosition = Vector3(0, 0, 0);
	m_recallAimPosition = Vector3(0, 0, 0);

	const SRT initialPlayerSrt = m_player->getSRT();
	const Vector3 initialBackDirection(
		std::sin(initialPlayerSrt.rot.y),
		0.0f,
		std::cos(initialPlayerSrt.rot.y));
	const Vector3 initialGroupCenter =
		initialPlayerSrt.pos +
		initialBackDirection * followerSettings.followDistance;
	spawnFollowerCars(m_stageNumber == 0 ? FOLLOWER_CAR_INITIAL_COUNT : m_stageStartingFollowerCount,
		initialGroupCenter, initialPlayerSrt.rot, false);
	// フォロワーの初期隊列も拠点を基準に反転し、反対側の壁へ埋まらないようにする。
	for (auto& follower : m_followerCars)
	{
		SRT followerSrt = follower->getSRT();
		followerSrt.pos = initialPlayerSrt.pos + reflectStagePosition(
			followerSrt.pos - initialPlayerSrt.pos, m_stageReflection);
		followerSrt.pos.y = m_field->GetHeight2(followerSrt.pos);
		follower->setSRT(followerSrt);
	}
}

void WallScene::spawnFollowerCars(int count, const Vector3& center,
	const Vector3& rotation, bool waitingForRecall)
{
	if (count <= 0)
	{
		return;
	}

	// 消滅済みの空き枠は上限に含めない。既存の番号を保ったまま、生存台数で制限する。
	const size_t livingCount = getLivingFollowerCount();
	const size_t maximumCount = static_cast<size_t>(FOLLOWER_CAR_MAX_COUNT);
	if (livingCount >= maximumCount) return;
	const size_t spawnCount = std::min(static_cast<size_t>(count), maximumCount - livingCount);

	const auto& followerSettings = FollowerCar::getSettings();
	const size_t firstFollowerIndex = m_followerCars.size();
	const size_t newCount = firstFollowerIndex + spawnCount;
	// この関数はフォロワーを走査するループの外から呼ぶ。
	// 追加前に確保し、投擲・接続・敵の追跡対象が参照する既存の番号を保つ。
	m_followerCars.reserve(newCount);
	m_followerCarStates.reserve(newCount);
	m_followerAvoidSides.reserve(newCount);
	constexpr float GOLDEN_ANGLE = 2.39996323f;

	for (size_t spawnIndex = 0; spawnIndex < spawnCount; ++spawnIndex)
	{
		std::unique_ptr<FollowerCar> follower =
			std::make_unique<FollowerCar>(this);
		follower->init();

		const float followerRatio =
			(static_cast<float>(spawnIndex) + 0.5f) /
			static_cast<float>(spawnCount);
		const float followerRadius =
			followerSettings.followGroupRadius * std::sqrt(followerRatio);
		const float followerAngle =
			GOLDEN_ANGLE * static_cast<float>(firstFollowerIndex + spawnIndex);

		SRT followerSrt{};
		followerSrt.pos =
			center +
			Vector3(
				std::cos(followerAngle) * followerRadius,
				0.0f,
				std::sin(followerAngle) * followerRadius);
		followerSrt.pos.y =
			m_field->GetHeight2(followerSrt.pos);
		followerSrt.rot = rotation;
		followerSrt.scale = Vector3(
			followerSettings.followerScale,
			followerSettings.followerScale,
			followerSettings.followerScale);

		follower->setSRT(followerSrt);
		FollowerCarState followerState{};
		followerState.isWaitingForRecall = waitingForRecall;
		followerState.hasDamagedBossThisThrow.assign(m_enemies.size(), false);
		m_followerCars.push_back(std::move(follower));
		m_followerCarStates.push_back(std::move(followerState));
		m_followerAvoidSides.push_back(0);
	}
}

void WallScene::dispose()
{
	m_floorIntro.reset();
	m_deliveryRewardNotice.reset();
	m_timerRewardTextRenderer.reset();
	m_followerRewardTextRenderer.reset();
	m_floorIntroTextRenderer.reset();
	m_resultDisplayTextRenderer.reset();
	if (m_collectionProgressTextRenderer)
	{
		m_collectionProgressTextRenderer->Shutdown();
		m_collectionProgressTextRenderer.reset();
	}
	if (m_followerCountTextRenderer)
	{
		m_followerCountTextRenderer->Shutdown();
		m_followerCountTextRenderer.reset();
	}
	if (m_timerTextRenderer)
	{
		m_timerTextRenderer->Shutdown();
		m_timerTextRenderer.reset();
	}
	if (m_resultTextRenderer)
	{
		m_resultTextRenderer->Shutdown();
		m_resultTextRenderer.reset();
	}

	for (auto& collectible : m_collectibleItems)
	{
		if (collectible)
		{
			collectible->dispose();
		}
	}
	m_collectibleItems.clear();

	if (m_collectibleTextRenderer)
	{
		m_collectibleTextRenderer->Shutdown();
		m_collectibleTextRenderer.reset();
	}

	if (m_titleSprite)
	{
		m_titleSprite->Dispose();
		m_titleSprite.reset();
	}
}

// 壁パラメータ調整
void WallScene::DebugWalls()
{
	static int selected_model = 0;

	ImGui::Begin("debug Walls");

	std::string preview_str = std::to_string(selected_model);
	if (preview_str.length() < 3)
	{
		preview_str.insert(0, 3 - preview_str.length(), '0');
	}
	std::string preview_name = "Wall_" + preview_str;

	if (ImGui::BeginCombo("Wall", preview_name.c_str()))
	{
		for (int i = 0; i < WALLNUM; ++i)
		{
			const bool is_selected = (selected_model == i);

			std::string str = std::to_string(i);
			if (str.length() < 3)
			{
				str.insert(0, 3 - str.length(), '0');
			}

			std::string item_name = "Wall_" + str;

			if (ImGui::Selectable(item_name.c_str(), is_selected))
			{
				selected_model = i;
			}

			if (is_selected)
			{
				ImGui::SetItemDefaultFocus();
			}
		}
		ImGui::EndCombo();
	}

	auto& currentWall = m_walls[selected_model];
	if (!currentWall)
	{
		ImGui::End();
		return;
	}

	SRT srt = currentWall->getSRT();
	float wallheight = currentWall->getheight();
	float wallwidth = currentWall->getwidth();
	float wallrotationy = srt.rot.y;
	Vector3 wallposition = srt.pos;

	bool isChanged = false;
	isChanged |= ImGui::SliderFloat(
		"height", &wallheight, 1.0f, 500.0f);
	isChanged |= ImGui::SliderFloat(
		"width", &wallwidth, 1.0f, 1000.0f);
	isChanged |= ImGui::SliderFloat(
		"rotation Y", &wallrotationy, -PI, PI);
	isChanged |= ImGui::SliderFloat3(
		"position", &wallposition.x, -1000.0f, 1000.0f);

	if (isChanged)
	{
		srt.pos = wallposition;
		srt.rot.y = wallrotationy;

		currentWall->setSRT(srt);
		currentWall->setwidth(wallwidth);
		currentWall->setheight(wallheight);
		currentWall->calcEqation();
	}

	ImGui::End();
}

void WallScene::DebugFreeCamera()
{
	ImGui::Begin("Debug Free Camera");

	float followHeight = m_camera.GetFollowHeight();
	if (ImGui::SliderFloat("Follow height", &followHeight, 10.0f, 500.0f))
		m_camera.SetFollowHeight(followHeight);

	float topDownHeight = m_camera.GetTopDownHeight();
	if (ImGui::SliderFloat("Top-down height", &topDownHeight, 50.0f, 1200.0f))
		m_camera.SetTopDownHeight(topDownHeight);
	ImGui::Separator();

	static struct {
		bool initialized = false;

		float elevation = -PI / 2.0f;
		float azimuth = 0.0f;
		float radius = 100.0f;
		Vector3 position = { 0.0f, 0.0f, 0.0f };
		Vector3 lookat = { 0.0f, 0.0f, 0.0f };
		Vector3 up = { 0.0f, 1.0f, 0.0f };
		Vector3 dir;
	} s_camState;

	// 初回のみ現在のカメラのLookatで初期化する
	if (!s_camState.initialized)
	{
		s_camState.lookat = m_camera.GetLookat();
		s_camState.position = m_camera.GetPosition();
		s_camState.up = m_camera.GetUP();
		s_camState.initialized = true;
		s_camState.lookat = m_camera.GetLookat();
		s_camState.dir = s_camState.position - s_camState.lookat;
	}

	// 2. カメラ → UIへの同期
	if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
	{
		Vector3 pos = m_camera.GetPosition();
		s_camState.lookat = m_camera.GetLookat();
		Vector3 dir = pos - s_camState.lookat;
		s_camState.elevation = std::atan2(dir.y, std::sqrt(dir.x * dir.x + dir.z * dir.z));
		s_camState.azimuth = std::atan2(dir.x, dir.z);
	}

	// 3. UIの描画と入力受付
	bool isChanged = false;

	// isChanged に |= を使って、どれか1つでも変更されたか検知する
	isChanged |= ImGui::SliderFloat("Radius", &s_camState.radius, 1.0f, 1000.0f);
	isChanged |= ImGui::SliderFloat("Elevation", &s_camState.elevation, -PI, PI);
	isChanged |= ImGui::SliderFloat("Azimuth", &s_camState.azimuth, -PI, PI);

	// 【修正箇所】lookatの変更も isChanged に含める
	isChanged |= ImGui::SliderFloat3("Lookat", &s_camState.lookat.x, -200.0f, 200.0f);

	// 4. UI → カメラへの同期
	if (isChanged)
	{
		CPolor3D polar(s_camState.radius, s_camState.elevation, s_camState.azimuth);

		Vector3 target = s_camState.lookat;
		Vector3 pos = polar.ToCartesian() + target;

		m_camera.SetPosition(pos);
		m_camera.SetLookat(target);

		CPolor3D up(s_camState.radius, s_camState.elevation + PI / 2.0f, s_camState.azimuth);
		m_camera.SetUP(up.ToCartesian());
	}

	ImGui::End();
}

// フィールド調整
void WallScene::DebugField()
{
	ImGui::Begin("debug Field");

	bool isChanged = false;

	static float fieldxsize = 1000;
	static float fieldzsize = 1000;
	static int32_t divx = 10;
	static int32_t divz = 10;

	// スライダーが操作されて値が変わった場合、isChanged が true になる
	isChanged |= ImGui::SliderFloat("xsize", &fieldxsize, 1.0f, 2000.0f);
	isChanged |= ImGui::SliderFloat("zsize", &fieldzsize, 1.0f, 2000.0f);
	isChanged |= ImGui::SliderInt("div x", &divx, 1, 100);
	isChanged |= ImGui::SliderInt("div z", &divz, 1, 100);

	// パラメータに変更があった場合のみ、壁の更新処理を行う
	if (isChanged)
	{
		m_field = std::make_unique<field>(this);
		m_field->setsize(fieldxsize, fieldzsize);
		m_field->setdivide(divx, divz);
		m_field->init();

	}

	ImGui::End();
}

// フィールドに凸凹にする
void WallScene::DebugFieldUnduration() {

	ImGui::Begin("debug Field Remake with unduration");

	static float minheight = 0.0f;
	static float maxheight = 100.0f;

	ImGui::SliderFloat("low height", &minheight, 0.0f, 10.0f);
	ImGui::SliderFloat("max hight", &maxheight, 0.0f, 100.0f);

	static float perlinscale = 0.5f;     // ノイズの細かさ（お好みで 0.02～0.2 くらい）
	static float perlinoffsetX = 10.0f;   // シード代わりのオフセット（任意）
	static float perlinoffsetZ = 10.0f;

	ImGui::SliderFloat("perlin scale", &perlinscale, 0.0f, 5.0f);
	ImGui::SliderFloat("perlin offset x", &perlinoffsetX, 10.0f, 800.0f);
	ImGui::SliderFloat("perlin offset z", &perlinoffsetZ, 10.0f, 800.0f);

	if (ImGui::Button("remake field with random")) {
		m_field->makeundulationwithrandom(minheight, minheight + maxheight);
	}
	if (ImGui::Button("remake field with perlin")) {

		m_field->makeundulationwithperlin(minheight, minheight + maxheight,
			perlinscale, perlinoffsetX, perlinoffsetZ);


	}

	ImGui::End();
}

