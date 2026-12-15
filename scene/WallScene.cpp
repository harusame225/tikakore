#include "../system/GrassBatch.h"
#include    <memory>
#include	<string>
#include	<array>
#include	<cstdint>
#include	<filesystem>
#include	<initializer_list>
#include	<string_view>
#include	<utility>
#include	<vector>
#include	<cmath>
#include	"WallScene.h"
#include "../gameobject/MoleDraw.h"
#include "../gameobject/InsectDraw.h"
#include "../gameobject/FrogDraw.h"
#include "../gameobject/LocustDraw.h"
#include "ResultScene.h"
#include "Stage0.h"
#include "Stage1.h"
#include "Stage2.h"
#include "../system/FollowerAttack.h"
#include "Stage3.h"
#include "Stage4.h"
#include "Stage5.h"
#include "Stage6.h"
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
#include	"../system/CPlane.h"
#include	"../system/collision.h"
#include	"../system/CapsuleDrawer.h"
#include	"../system/SphereDrawer.h"
#include	"../system/CPolar3D.h"
#include "../system/SceneClassFactory.h"
#include "../system/scenemanager.h"
#include	"../Application.h"
#include	"../gameobject/player.h"
#include	"../gameobject/field.h"
#include	"../gameobject/wall.h"
#include <algorithm>
#include <limits>

#include <dinput.h>
#include "../system/Inputmanager.h"

REGISTER_CLASS(WallScene)

struct WallData
{
	Vector3 pos{};
	Vector3 rot{};
	float height{};
	float width{};
	float depth{};
	CPlane plane{};
	wall* pwallobj{};
	bool hitflag{};
	int breakableSlot{ -1 };
};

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
	constexpr float WALL_TOP_CONNECTION_HEIGHT = 2.0f;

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

	bool isActiveWall(wall* target)
	{
		return target && target->getwidth() > 0.0f && target->getheight() > 0.0f;
	}

	WallData makeWallData(wall& target, int index, const StageSettings& stage)
	{
		const auto pose = target.getSRT();
		WallData data;
		data.pos = pose.pos;
		data.rot = pose.rot;
		data.height = target.getheight();
		data.width = target.getwidth();
		data.depth = getWallDepth(index, stage);
		data.plane = target.getEquation();
		data.pwallobj = &target;
		data.breakableSlot = getBreakableWallSlot(index);
		return data;
	}

	float wallTopY(float centerY, float height)
	{
		return centerY + height * 0.5f;
	}

	TransportNavigation::Wall wallFootprint(const WallData& data)
	{
		return { { data.pos.x, data.pos.z }, data.rot.y, data.width, data.depth,
			data.height, data.breakableSlot >= 0 };
	}

	bool isInWallSideConnectionRange(const WallData& data, const Vector3& position)
	{
		const auto local = TransportNavigation::toLocal({ position.x, position.z }, wallFootprint(data));
		const float depth = std::abs(local.z);
		return std::abs(local.x) <= data.width * 0.5f && depth >= data.depth * 0.5f && depth <= data.depth;
	}

	bool isInWallTopConnectionRange(const WallData& data, const Vector3& position)
	{
		const float top = wallTopY(data.pos.y, data.height);
		const auto local = TransportNavigation::toLocal({ position.x, position.z }, wallFootprint(data));
		return position.y >= top && position.y <= top + WALL_TOP_CONNECTION_HEIGHT &&
			std::abs(local.x) <= data.width * 0.5f && std::abs(local.z) <= data.depth * 0.5f;
	}

	struct WallTopLanding
	{
		int slot{ -1 };
		float fraction{ 1.0f };
	};

	WallTopLanding findWallTopLanding(const std::vector<WallData>& walls,
		const Vector3& position, const Vector3& move)
	{
		WallTopLanding landing;
		if (move.y >= 0.0f) return landing;
		for (const auto& data : walls)
		{
			if (data.breakableSlot < 0) continue;
			const float top = wallTopY(data.pos.y, data.height);
			if (position.y < top || position.y + move.y > top) continue;
			const float fraction = (top - position.y) / move.y;
			if (fraction > landing.fraction) continue;
			Vector3 crossing = position + move * fraction;
			crossing.y = top;
			if (isInWallTopConnectionRange(data, crossing)) landing = { data.breakableSlot, fraction };
		}
		return landing;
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
		Color(0.0f, 0.0f, 0.0f, 1.0f)	// 場外の床と背景の色

		
	};

    // ChaseEnemy出現時の点滅。暗い→通常→暗い→通常の2回。
    constexpr uint64_t CHASE_APPEARANCE_BLINK_INTERVAL_US = 100000; // 1区間0.1秒
    constexpr float CHASE_APPEARANCE_DIM_BRIGHTNESS = 0.15f; // 通常の15%の明るさ

    void applySceneLighting(bool dim, const SceneLightingSettings& settings = SCENE_LIGHTING_SETTINGS,
        float intensity = 1.0f)
    {
        const float brightness = intensity * (dim
            ? std::clamp(CHASE_APPEARANCE_DIM_BRIGHTNESS, 0.0f, 1.0f) : 1.0f);
        const auto scaleColor = [brightness](const Color& color)
        {
            return Color(color.R() * brightness, color.G() * brightness,
                color.B() * brightness, color.A());
        };
        LIGHT light{};
        // Enable=falseではライティング自体が無効になるので、光量を下げる。
        light.Enable = true;
        light.Direction = settings.direction;
        light.Direction.Normalize();
        light.Diffuse = scaleColor(settings.diffuseColor);
        light.Ambient = scaleColor(settings.ambientColor);
        Renderer::SetLight(light);
    }

	// 地下1階を基準にした全ステージ共通の壁色。
	const Color MAP_FIXED_WALL_COLOR(0.23f, 0.23f, 0.23f, 1.0f);
	const Color MAP_BREAKABLE_WALL_COLOR(0.55f, 0.55f, 0.55f, 1.0f);
	const Color MAP_WALL_CONTACT_COLOR(0.75f, 0.05f, 0.05f, 1.0f);

	// 右クリックを長押ししたと判定するまでの時間。
	constexpr uint32_t FOLLOWER_RECALL_HOLD_TIME_MS = 0;
	// 照準の光る円が開始半径から最大半径まで広がる時間。
	constexpr uint32_t LONG_RECALL_EXPAND_TIME_MS = 300;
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

	constexpr char CAVE_MODEL_DIRECTORY[] = "assets/model/kenney-cave";
	constexpr char FACTORY_MODEL_DIRECTORY[] = "assets/model/kenney-factory";

	struct StageModel
	{
		const char* id;
		Vector3 center;
		Vector3 size;
	};

	// AssimpがZ軸を反転し、ゲームの左手座標系へ変換した後のOBJの範囲。
	const StageModel SWITCH_MODEL{ "button-floor-square.obj", { 0, 0.0875f, 0 }, { 1, 0.175f, 1 } };
	// 押下時も外枠は共通で、中央のボタンだけオレンジの領域を参照する。
	const StageModel PRESSED_SWITCH_MODEL{ "button-floor-square-pressed.obj", SWITCH_MODEL.center, SWITCH_MODEL.size };
	// テクスチャ付きの壁。単位形状の範囲は当たり判定の中心と奥行き全体に合わせる。
	const StageModel SHUTTER_MODEL{ "shutter-wall.obj", { 0, 0, 0 }, { 1, 1, 1 } };
	const StageModel ROCK_WALL_MODEL{ "template-wall-top.obj", { 0, 2.25f, 0.563623f }, { 4, 4.5f, 1.127246f } };
	const StageModel BRIDGE_MODEL{ "template-floor-layer.obj", { 0, 0.25f, 0 }, { 4.023742f, 0.5f, 4 } };

	const StageModel TEXTURED_WALL_MODEL{ "floor-textured-wall.obj", { 0, 0, 0 }, { 1, 1, 1 } };

	std::array g_loadmodel =
	{
			Load3DInfo("steak.glb", "assets/model/steak.glb", "assets/model/"),
			Load3DInfo("negima.glb", "assets/model/negima.glb", "assets/model/"),
			Load3DInfo("octopus_wiener.glb", "assets/model/octopus_wiener.glb", "assets/model/"),
			Load3DInfo("bacon.glb", "assets/model/bacon.glb", "assets/model/"),
			Load3DInfo("fried_chicken.glb", "assets/model/fried_chicken.glb", "assets/model/"),
			Load3DInfo("hamburg.glb", "assets/model/hamburg.glb", "assets/model/"),
			Load3DInfo("apple.glb", "assets/model/apple.glb", "assets/model/"),
			Load3DInfo("strawberry.glb", "assets/model/strawberry.glb", "assets/model/"),
			Load3DInfo("banana.glb", "assets/model/banana.glb", "assets/model/"),
			Load3DInfo("watermelon.glb", "assets/model/watermelon.glb", "assets/model/"),
			Load3DInfo("grapes.glb", "assets/model/grapes.glb", "assets/model/"),
			Load3DInfo("peach.glb", "assets/model/peach.glb", "assets/model/"),
			Load3DInfo("cherries.glb", "assets/model/cherries.glb", "assets/model/"),
			Load3DInfo("carrot.glb", "assets/model/carrot.glb", "assets/model/"),
			Load3DInfo("daikon.glb", "assets/model/daikon.glb", "assets/model/"),
			Load3DInfo("cherry_tomato.glb", "assets/model/cherry_tomato.glb", "assets/model/"),
			Load3DInfo("green_pepper.glb", "assets/model/green_pepper.glb", "assets/model/"),
			Load3DInfo("corn_slice.glb", "assets/model/corn_slice.glb", "assets/model/"),
			Load3DInfo("tuna_nigiri.glb", "assets/model/tuna_nigiri.glb", "assets/model/"),
			Load3DInfo("salmon_cut.glb", "assets/model/salmon_cut.glb", "assets/model/"),
			Load3DInfo("curled_shrimp.glb", "assets/model/curled_shrimp.glb", "assets/model/"),
			Load3DInfo("hamaguri_v2.glb", "assets/model/hamaguri_v2.glb", "assets/model/"),
			Load3DInfo("sugar_cube.glb", "assets/model/sugar_cube.glb", "assets/model/"),
			Load3DInfo("biscuit.glb", "assets/model/biscuit.glb", "assets/model/"),
			Load3DInfo("chocolate.glb", "assets/model/chocolate.glb", "assets/model/"),
			Load3DInfo("cookie.glb", "assets/model/cookie.glb", "assets/model/"),
			Load3DInfo("marshmallow.glb", "assets/model/marshmallow.glb", "assets/model/"),
			Load3DInfo("normal_beetle.obj", "assets/model/normal_beetle.obj", "assets/model/"),
			Load3DInfo(
				"car000.x",
				"assets/model/car000.x",			// モデル名
				"assets/model/"),					// テクスチャのパス

			Load3DInfo(
				"follower_ant.obj",
				"assets/model/follower_ant.obj",	// 車と全長を揃えた黄色いアリ
				"assets/model/"),					// テクスチャのパス

			Load3DInfo("mole_burrow.obj", "assets/model/mole_burrow.obj", "assets/model/"),
            Load3DInfo("chase_mole_body.obj", "assets/model/chase_mole_body.obj", "assets/model/"),
			Load3DInfo("chase_mole_fore_l.obj", "assets/model/chase_mole_fore_l.obj", "assets/model/"),
			Load3DInfo("chase_mole_fore_r.obj", "assets/model/chase_mole_fore_r.obj", "assets/model/"),
			Load3DInfo("chase_mole_hind_l.obj", "assets/model/chase_mole_hind_l.obj", "assets/model/"),
			Load3DInfo("chase_mole_hind_r.obj", "assets/model/chase_mole_hind_r.obj", "assets/model/"),

			Load3DInfo("breath_frog.obj", "assets/model/breath_frog.obj", "assets/model/"),
			Load3DInfo("wander_locust.obj", "assets/model/wander_locust.obj", "assets/model/"),

			Load3DInfo(
				"man.fbx",
				"assets/model/man/man.fbx",		// 収集アイテム用の人型モデル
				"assets/model/man/"),				// テクスチャのパス

			Load3DInfo(TEXTURED_WALL_MODEL.id, std::string(CAVE_MODEL_DIRECTORY) + "/" + TEXTURED_WALL_MODEL.id, CAVE_MODEL_DIRECTORY),
			Load3DInfo(SWITCH_MODEL.id, std::string(FACTORY_MODEL_DIRECTORY) + "/" + SWITCH_MODEL.id, FACTORY_MODEL_DIRECTORY),
			Load3DInfo(PRESSED_SWITCH_MODEL.id, std::string(FACTORY_MODEL_DIRECTORY) + "/" + PRESSED_SWITCH_MODEL.id, FACTORY_MODEL_DIRECTORY),
			Load3DInfo(SHUTTER_MODEL.id, std::string(FACTORY_MODEL_DIRECTORY) + "/" + SHUTTER_MODEL.id, FACTORY_MODEL_DIRECTORY),
			Load3DInfo(ROCK_WALL_MODEL.id, std::string(CAVE_MODEL_DIRECTORY) + "/" + ROCK_WALL_MODEL.id, CAVE_MODEL_DIRECTORY),
			Load3DInfo(BRIDGE_MODEL.id, std::string(CAVE_MODEL_DIRECTORY) + "/" + BRIDGE_MODEL.id, CAVE_MODEL_DIRECTORY),
	};

	void drawStageModel(const StageModel& model, const WallData& volume, CMaterial* material = nullptr,
		bool depthOnly = false)
	{
		SRT pose{};
		pose.pos = volume.pos;
		pose.rot = volume.rot;
		pose.scale = { volume.width / model.size.x, volume.height / model.size.y, volume.depth / model.size.z };
		Matrix4x4 world = Matrix4x4::CreateTranslation(-model.center) * pose.GetMatrix();
		Renderer::SetWorldMatrix(&world);
		auto* renderer = MeshManager::getRenderer<CStaticMeshRenderer>(model.id);
		if (depthOnly) renderer->DrawGeometryOnly();
		else if (material) renderer->Draw(*material);
		else renderer->Draw();
	}

	void drawRockWall(const WallData& wallData, const Color& color, const StageFloorMask& floor,
		const Vector3& roomCenter, CMaterial& material, bool depthOnly = false)
	{
		if (!depthOnly)
		{
			ShaderManager::Get<CShader>("ShaderStageWall")->SetGPU();
			material.SetDiffuse(color);
			material.Update();
		}

		// 長い壁では岩の断面を繰り返し、各区間を歩ける床へ向ける。
		const int sections = std::max(1, static_cast<int>(std::ceil(wallData.width / 100.0f)));
		WallData section = wallData;
		section.width /= sections;
		const float yaw = wallData.rot.y;
		const Vector3 forward(std::sin(yaw), 0.0f, std::cos(yaw));
		const Vector3 right(forward.z, 0.0f, -forward.x);
		const Vector3 sampleOffset = forward * (wallData.depth * 0.5f + 5.0f);
		for (int i = 0; i < sections; ++i)
		{
			section.pos = wallData.pos + right * ((i + 0.5f) * section.width - wallData.width * 0.5f);
			const auto front = section.pos + sampleOffset;
			const auto back = section.pos - sampleOffset;
			const bool frontInside = !floor.isRestricted({ front.x, front.z });
			const bool backInside = !floor.isRestricted({ back.x, back.z });
			const auto toRoom = roomCenter - section.pos;
			const bool faceBack = frontInside == backInside
				? forward.Dot(toRoom) < 0.0f : backInside;
			section.rot.y = faceBack ? yaw + PI : yaw;
			drawStageModel(ROCK_WALL_MODEL, section, &material, depthOnly);
		}
	}

	// 固定壁と接続範囲のデバッグ表示には判定と同じ六面体を使う。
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

	// 衝突した壁データ
	struct WallCollision {
		WallData walldata;                 // 壁データ
		Vector3 penetration;               // 侵入ベクトル
		Vector3 sliding;                   // 壁摺りベクトル
		Vector3 intersectionPoint;         // 交点（最近接点）
	};

	// 壁はY軸回転のみ。縦カプセルの軸上で壁に最も近い高さの球を調べる。
	Vector3 wallCollisionAxisPoint(Vector3 start, float axisHeight, const WallData& wall)
	{
		start.y = std::clamp(wall.pos.y, start.y, start.y + axisHeight);
		return start;
	}

	// 軸の長さが0なら、フォロワーや敵の球として扱う。
	std::vector<WallCollision> checkWallCollision(
		std::vector<WallData>& walldatas,
		float radius,
		Vector3 pos,
		Vector3 velocity,
		float axisHeight = 0.0f)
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

				GM31::GE::Collision::BoundingSphere sphere(wallCollisionAxisPoint(nextpos, axisHeight, wall), radius);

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
		const Vector3& velocity,
		float axisHeight = 0.0f)
	{
		const Vector3 nextpos = pos + velocity;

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

			const GM31::GE::Collision::BoundingSphere sphere(wallCollisionAxisPoint(nextpos, axisHeight, wall), radius);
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
		const Vector3& pos,
		float axisHeight = 0.0f)
	{
		for (const auto& wall : walldatas)
		{
			GM31::GE::Collision::BoundingBoxOBB obb =
				GM31::GE::Collision::SetOBB(
					wall.rot,
					wall.pos,
					wall.width,
					wall.height,
					wall.depth);

			const GM31::GE::Collision::BoundingSphere sphere(wallCollisionAxisPoint(pos, axisHeight, wall), radius);
			if (GM31::GE::Collision::CollisionSphereOBB(sphere, obb))
			{
				return true;
			}
		}

		return false;
	}

	// 拡大後の判定が壁に重なる場合は、移動できる大きさのまま待つ。
	float resolvePlayerCollisionScale(const std::vector<WallData>& walls,
		const GM31::GE::Collision::BoundingCapsule& requested,
		float currentScale, float requestedScale)
	{
		if (requestedScale <= currentScale ||
			!hasWallCollisionExact(walls, requested.radius, requested.startpoint,
				requested.endpoint.y - requested.startpoint.y))
			return requestedScale;
		return currentScale;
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
		float launchHeightAboveTarget)
	{
		const float safeHorizontalSpeed =
			std::max(horizontalSpeed, 0.0f);
		const float safeVerticalSpeed =
			std::max(verticalSpeed, 0.0f);
		const float safeGravity = std::max(gravity, 0.0001f);

		// 更新順が「位置へ速度を加算→重力を減算」なので、
		// 半フレーム分の重力を足した二次方程式で飛行時間を近似する。
		const float adjustedVerticalSpeed =
			safeVerticalSpeed + safeGravity * 0.5f;
		const float discriminant = adjustedVerticalSpeed * adjustedVerticalSpeed +
			2.0f * safeGravity * launchHeightAboveTarget;
		if (discriminant < 0.0f) return 0.0f;
		const float flightFrameCount =
			(adjustedVerticalSpeed + std::sqrt(discriminant)) / safeGravity;

		return safeHorizontalSpeed * flightFrameCount;
	}

    // カメラの前方にある床と高台の上面から、最も近いものを選ぶ。
    bool intersectStageAimSurface(const StageSettings& stage, const Vector3& origin,
        const Vector3& direction, float groundHeight, Vector3& resultPosition)
    {
        if (std::abs(direction.y) < 0.0001f) return false;
        const float noIntersection = (std::numeric_limits<float>::max)();
        float nearest = noIntersection;
        const auto consider = [&](float height, const RaisedFloorArea* area)
        {
            const float distance = (height - origin.y) / direction.y;
            if (distance < 0.0f || distance >= nearest) return;
            Vector3 position = origin + direction * distance;
            if (area && !area->contains(position)) return;
            position.y = height;
            nearest = distance;
            resultPosition = position;
        };
        consider(groundHeight, nullptr);
        if (direction.y < 0.0f)
            for (const auto& area : stage.raisedFloorAreas)
                consider(area.height, &area);
        return nearest < noIntersection;
    }

    bool calculateMouseAimPosition(const CInputManager& input, const Camera& camera,
        const StageSettings& stage, float groundHeight, Vector3& resultPosition)
    {
        const float width = static_cast<float>(Application::GetWidth());
        const float height = static_cast<float>(Application::GetHeight());
        if (width <= 1.0f || height <= 1.0f) return false;

        const float mouseX = std::clamp(static_cast<float>(input.GetMouseX()), 0.0f, width - 1.0f);
        const float mouseY = std::clamp(static_cast<float>(input.GetMouseY()), 0.0f, height - 1.0f);
        const Matrix4x4 view = camera.GetViewMatrix();
        const Matrix4x4 projection = camera.GetProjMatrix();
        const auto unproject = [&](float depth)
        {
            Vector3 position;
            DirectX::XMStoreFloat3(&position, DirectX::XMVector3Unproject(
                DirectX::XMVectorSet(mouseX, mouseY, depth, 1.0f),
                0.0f, 0.0f, width, height, 0.0f, 1.0f,
                projection, view, Matrix4x4::Identity));
            return position;
        };
        const Vector3 nearPosition = unproject(0.0f);
        return intersectStageAimSurface(stage, nearPosition,
            unproject(1.0f) - nearPosition, groundHeight, resultPosition);
    }

	// 高速で投げた球が薄い壁を1フレームで飛び越えないよう、
	// 移動経路を球の半径より短い間隔に分けて最初の衝突まで進める。
	bool calculateSweptWallMove(
		std::vector<WallData>& walldatas,
		float radius,
		const Vector3& pos,
		const Vector3& desiredMove,
		Vector3& resolvedMove,
		WallCollision& firstCollision,
		float feetY)
	{
		resolvedMove = Vector3(0, 0, 0);

		const float moveLength = desiredMove.Length();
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

			// 車体の球が天面に少し重なっても、足元が上なら壁の横から当たった扱いにしない。
			const auto collision = std::find_if(collisions.begin(), collisions.end(), [&](const WallCollision& hit)
			{
				const auto& wall = hit.walldata;
				const float verticalTravel = (stepIndex + 1) * stepMove.y;
                return feetY + verticalTravel <
                    wallTopY(wall.pos.y, wall.height) - 0.0001f;
			});
			if (collision != collisions.end())
			{
				firstCollision = *collision;
				resolvedMove = currentPosition - pos;
				return true;
			}

			currentPosition = currentPosition + stepMove;
		}

		resolvedMove = currentPosition - pos;
		return false;
	}

	// 壁の内側に入ってしまった球や縦カプセルを、壁の外側へ押し戻す
	// 戻り値は現在位置へ加算する補正移動量
	Vector3 calculateWallDepenetrationMove(
		const std::vector<WallData>& walldatas,
		float radius,
		const Vector3& pos,
		float axisHeight = 0.0f)
	{
		const Vector3 zeroMove(0, 0, 0);

		// 現在位置が壁と重なっていなければ補正しない
		if (!hasWallCollisionExact(walldatas, radius, pos, axisHeight))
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

				const Vector3 axisPoint = wallCollisionAxisPoint(correctedPos, axisHeight, wall);
				GM31::GE::Collision::BoundingSphere sphere(axisPoint, radius);

				if (!GM31::GE::Collision::CollisionSphereOBB(
					sphere,
					obb))
				{
					continue;
				}

				Vector3 closestPoint;
				ClosestPtPointOBB(
					axisPoint,
					obb,
					closestPoint);

				Vector3 pushDirection = axisPoint - closestPoint;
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
				correctedPos, axisHeight))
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
					candidatePos, axisHeight))
				{
					return candidatePos - pos;
				}
			}
		}

		// 通常はここまで来ない。
		// 探索範囲内に空きがない場合は補正なしとする。
		return zeroMove;
	}

	Vector3 resolveThrowLaunchPosition(const std::vector<WallData>& walls,
		const GM31::GE::Collision::BoundingSphere& carBounds,
		const Vector3& playerPosition, Vector3 launchPosition, float carScale)
	{
		const float radius = carBounds.radius * carScale;
		const Vector3 offset(0.0f, carBounds.center.y * carScale, 0.0f);
		Vector3 start(playerPosition.x, launchPosition.y, playerPosition.z);
		// プレイヤーより車の半径が大きい場合も、車が壁の外に出てから手元へ動かす。
		start = start + calculateWallDepenetrationMove(walls, radius, start + offset);
		const Vector3 move = launchPosition - start;
		const float stepLength = std::max(radius * 0.5f, 0.5f);
		const int steps = std::max(1, static_cast<int>(std::ceil(lengthXZ(move) / stepLength)));
		const Vector3 step = move * (1.0f / static_cast<float>(steps));
		Vector3 clearPosition = start;
		for (int i = 0; i < steps; ++i)
		{
			if (hasWallCollisionExact(walls, radius, clearPosition + step + offset)) break;
			clearPosition = clearPosition + step;
		}
		return clearPosition;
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
		const Vector3& desiredMove,
		float axisHeight = 0.0f)
	{
		Vector3 resolvedMove = desiredMove;
		resolvedMove.y = 0.0f;

		// 呼び出し時点ですでに壁へ埋まっている場合は、
		// 壁滑りより先に非衝突位置へ脱出させる。
		Vector3 escapeMove = calculateWallDepenetrationMove(
			walldatas,
			radius,
			pos, axisHeight);

		if (lengthXZ(escapeMove) > 0.0001f)
		{
			Vector3 escapedPos = pos + escapeMove;

			// 脱出後に本来の移動も可能なら、同じフレームで移動を続ける
			if (!hasWallCollision(
				walldatas,
				radius,
				escapedPos,
				resolvedMove, axisHeight))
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
		if (!hasWallCollision(walldatas, radius, pos, resolvedMove, axisHeight))
		{
			return resolvedMove;
		}

		// 実際に衝突した場合だけ、壁法線計算に必要な詳細情報を取得する
		std::vector<WallData> firstCheckWalls = walldatas;
		std::vector<WallCollision> firstHits = checkWallCollision(
			firstCheckWalls, radius, pos, resolvedMove, axisHeight);

		constexpr float contactMargin = 0.05f;

		// 角で複数の壁に当たる場合があるため数回補正する
		for (int iteration = 0; iteration < 4; ++iteration)
		{
			std::vector<WallData> checkWalls = walldatas;
			std::vector<WallCollision> hits = checkWallCollision(
				checkWalls, radius, pos, resolvedMove, axisHeight);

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
		if (!hasWallCollision(walldatas, radius, pos, resolvedMove, axisHeight))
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
				walldatas, radius, pos, candidateMove, axisHeight))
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

	Vector3 calculatePlayerWallMove(std::vector<WallData>& walls,
		const GM31::GE::Collision::BoundingCapsule& capsule, const Vector3& desiredMove,
		std::vector<WallCollision>& contacts)
	{
		// 小さく調整したカプセルでも、移動中に薄い壁を飛び越えないようにする。
		const float axisHeight = capsule.endpoint.y - capsule.startpoint.y;
		const float stepLength = capsule.radius * 0.5f;
		const int steps = std::max(1, static_cast<int>(std::ceil(lengthXZ(desiredMove) / stepLength)));
		const Vector3 step(desiredMove.x / steps, 0.0f, desiredMove.z / steps);
		Vector3 position = capsule.startpoint;
		for (int i = 0; i < steps; ++i)
		{
			const auto hits = checkWallCollision(walls, capsule.radius, position, step, axisHeight);
			contacts.insert(contacts.end(), hits.begin(), hits.end());
			position = position + calculateWallSlidingMove(walls, capsule.radius, position, step, axisHeight);
		}
		return position - capsule.startpoint;
	}

	bool touchesPlayerCapsule(const GM31::GE::Collision::BoundingCapsule& before,
		const GM31::GE::Collision::BoundingCapsule& after,
		const GM31::GE::Collision::BoundingSphere& enemySphere,
		const std::vector<TransportNavigation::Wall>& walls)
	{
		// カプセルを固定し、敵の球を相対移動させて軸との最短距離を調べる。
		const Vector3 move = after.startpoint - before.startpoint;
		const GM31::GE::Collision::Segment axis{before.startpoint, before.endpoint};
		const GM31::GE::Collision::Segment enemyPath{enemySphere.center, enemySphere.center - move};
		Vector3 onAxis, onPath;
		float axisRate, moveRate;
		const float distance = ClosestPtSegmentSegment(axis, enemyPath, axisRate, moveRate, onAxis, onPath);
		if (distance > before.radius + enemySphere.radius + 0.0001f) return false;
		const Vector3 contact = onAxis + move * moveRate;
		return TransportNavigation::isClear({contact.x, contact.z},
			{enemySphere.center.x, enemySphere.center.z}, 0.0f, walls);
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

	// お宝・人型・倒した敵の描画モデルに対応した境界球を選ぶ。
	GM31::GE::Collision::BoundingSphere getCollectibleLocalSphere(
		const CollectibleItem& collectible,
		const GM31::GE::Collision::BoundingSphere& humanoidSphere,
		const GM31::GE::Collision::BoundingSphere& playerCarSphere)
	{
		if (const auto* treasure = collectible.treasure())
			return { Vector3(0.f, treasure->height * .5f, 0.f), treasure->hitRadius };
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

WallScene::~WallScene() = default;

WallScene::WallScene()
{
	PlaneDrawerInit();
}

void WallScene::update(uint64_t deltatime)
{
	const PlayerThrowSettings& throwSettings = player::getThrowSettings();
	const FollowerCarSettings& followerSettings =
		FollowerCar::getSettings();
	const CollectibleItemSettings& collectibleSettings =
		CollectibleItem::getSettings();
	const float collectibleAttachmentRadius =
		m_carLocalSphere.radius *
		collectibleSettings.attachmentRadiusMultiplier;
	// 大型の敵アイテムでは、接続車がモデルへ埋まらない半径まで外側へ広げる。
	auto getCollectibleAttachmentRadius =
		[&](const CollectibleItem& collectible)
	{
		// 経路探索には全接続点を含む半径を使い、運搬時に角が壁へ入るのを防ぐ。
		if (const auto* t = collectible.treasure())
		{
			const float extent = t->round ? std::max(t->halfWidth, t->halfDepth)
				: std::sqrt(t->halfWidth * t->halfWidth + t->halfDepth * t->halfDepth);
			return extent * t->scale + t->antGap + collectible.getOuterRingOffset();
		}
		if (collectible.getVisualType() !=
			CollectibleItem::VisualType::DefeatedEnemy)
		{
			return collectibleAttachmentRadius;
		}

		const GM31::GE::Collision::BoundingSphere itemSphere =
			transformBSphere(m_carLocalSphere, collectible.getSRT());
		const float followerRadius =
			m_carLocalSphere.radius * followerSettings.followerScale;
		return std::max(
			collectibleAttachmentRadius,
			itemSphere.radius + followerRadius * 1.25f);
	};
	const float collectibleConnectionRadius =
		m_carLocalSphere.radius *
		collectibleSettings.connectionRadiusMultiplier;
	const float throwSelectionRadius =
		player::getThrowSelectionRadius();
	// 従来と同じ照準範囲を使い、発射時の速度は右手の位置から計算する。
	const float launchRadius = m_carLocalSphere.radius;
	const float defaultLaunchHeight = launchRadius * throwSettings.launchHeightRadiusMultiplier;

	if (CInputManager::GetInstance().IsKeyTriggered(DIK_F2))
		m_playerSettingsOpen = !m_playerSettingsOpen;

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
			finishGame(ResultOutcome::Cleared);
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
	if (tryFinishGame(!ImGui::GetIO().WantCaptureKeyboard &&
		CInputManager::GetInstance().IsKeyTriggered(DIK_RETURN)))
	{
		return;
	}

	// 撃破処理より先に更新し、このフレームで倒した敵の待ち時間を先に減らさない。
	for (auto& collectible : m_collectibleItems)
	{
		if (collectible) collectible->update(deltatime);
	}

	// Cキーを押した瞬間に、三人称と見下ろしを切り替える。
	// デバッグUIへ文字入力中は誤操作を防ぐため切り替えない。
	if (!ImGui::GetIO().WantCaptureKeyboard &&
		CInputManager::GetInstance().IsKeyTriggered(DIK_C))
	{
		m_isTopDownCamera = !m_isTopDownCamera;
	}

	// ホイール上回転で高く、下回転で低くする。高さは250〜450に収める。
	const float cameraWheelSteps = m_pendingCameraWheelSteps;
	m_pendingCameraWheelSteps = 0.0f;
	if (!ImGui::GetIO().WantCaptureMouse)
		m_camera.AdjustHeightWithWheel(cameraWheelSteps, m_isTopDownCamera);

	updateRewardLaunches(deltatime);
	removeFollowersOnBlackFloor();
	if (!ImGui::GetIO().WantCaptureKeyboard && CInputManager::GetInstance().IsKeyTriggered(DIK_Q))
	{
		disbandFollowers(throwSelectionRadius);
	}
	updateAttachedFollowerAttacks(deltatime);

	auto walldatas = getActiveWalls();

	// プレイヤー更新前の状態
	const SRT beforePlayerSrt = m_player->getSRT();
	const float requestedScale = m_playerModelScale * m_requestedPlayerCollisionScale;
	m_playerCollisionScale = resolvePlayerCollisionScale(walldatas,
		getPlayerCollisionCapsule(beforePlayerSrt.pos, requestedScale),
		m_playerCollisionScale, requestedScale);
	const auto beforePlayerCapsule = getPlayerCollisionCapsule(beforePlayerSrt.pos, m_playerCollisionScale);

	// 通常更新
	m_player->update(deltatime);

	// 更新後の移動量
	const SRT afterPlayerSrt = m_player->getSRT();
	const Vector3 playerMove = afterPlayerSrt.pos - beforePlayerSrt.pos;

	// カプセルを壁沿いに滑らせ、途中で触れた壁を取得する。
	// 接触開始時だけ火花を出し、壁へ押し続けても毎フレーム増殖しないようにする。
	std::vector<WallCollision> playerWallCollisions;
	const Vector3 playerSlidingMove = calculatePlayerWallMove(walldatas,
		beforePlayerCapsule, playerMove, playerWallCollisions);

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
			if (currentPlayerWallCollisionStates[wallIndex]) break;

			currentPlayerWallCollisionStates[wallIndex] = 1;

			if (!m_playerWallCollisionStates[wallIndex])
			{
				Vector3 sparkPosition = collision.intersectionPoint;
				Vector3 wallToPlayer =
					beforePlayerCapsule.startpoint - collision.intersectionPoint;
				wallToPlayer.y = 0.0f;

				// 壁面と完全に同じ位置を避け、火花を見えやすくする。
				sparkPosition.y += beforePlayerCapsule.radius * 0.15f;
				m_collisionParticles.Emit(sparkPosition, wallToPlayer);
			}

			break;
		}
	}

	m_playerWallCollisionStates = currentPlayerWallCollisionStates;

	SRT resolvedPlayerSrt = afterPlayerSrt;
	resolvedPlayerSrt.pos.x = beforePlayerSrt.pos.x + playerSlidingMove.x;
	resolvedPlayerSrt.pos.z = beforePlayerSrt.pos.z + playerSlidingMove.z;
    // 橋の隙間は奈落として扱い、未完成の床をプレイヤーが渡れないようにする。
    if (!m_stageSettings.playableFloorAreas.empty() && m_stageFloor.isRestricted(
        { resolvedPlayerSrt.pos.x, resolvedPlayerSrt.pos.z }))
    {
        resolvedPlayerSrt.pos = beforePlayerSrt.pos;
    }
	resolvedPlayerSrt.pos.y = m_field->GetHeight2(resolvedPlayerSrt.pos);
	m_player->setSRT(resolvedPlayerSrt);
	// 入力ではなく壁・床の解決後の実移動から、足元の砂煙を生成する。
	m_dustParticles.Update(deltatime);
	if (!m_player->isDead())
		m_dustParticles.EmitTrail(m_player.get(), beforePlayerSrt.pos, resolvedPlayerSrt.pos,
			HumanActor::bodyRadius() * m_playerModelScale, Dust::PLAYER, deltatime);


	// 生存中の敵専用の経路探索用データ。運搬経路の状態とは共有しない。
	std::vector<TransportNavigation::Wall> enemyNavigationWalls;
	enemyNavigationWalls.reserve(walldatas.size());
	for (const auto& wallData : walldatas)
		enemyNavigationWalls.push_back(wallFootprint(wallData));

	m_player->updateHealth(deltatime);
    // 被水したフレームより後のゲーム時間だけを数える。ポーズ中は進まない。
    advanceFollowerEscapeTimers(deltatime);

	// ChaseEnemyは地上で追跡し、時間で潜行・地中待機・出現を繰り返す。
	// 通常敵が標的を読む前に接触車を消し、消えた標的への参照を残さない。
	const auto chasePlayerSphere = getPlayerFootprint();
	for (auto& chaseEnemy : m_chaseEnemies)
	{
        chaseEnemy->advanceCycle(deltatime);
        SRT cycleSrt = chaseEnemy->getSRT();
        const float ground = m_field->GetHeight2(cycleSrt.pos);
        cycleSrt.pos.y = ground + chaseEnemy->groundOffset();
        if (chaseEnemy->isDigging())
        {
            m_dustParticles.EmitDig(Vector3(cycleSrt.pos.x, ground, cycleSrt.pos.z),
                cycleSrt.scale.x * 9.0f, cycleSrt.rot.y, chaseEnemy->digTick(deltatime), chaseEnemy->digTick());
        }
        chaseEnemy->setSRT(cycleSrt);
        // 再出現前後の地点を結んで接触判定しない。着地後の位置を移動の始点にする。
        if (!chaseEnemy->canTouchFollowers()) continue;
		const Vector3 beforeChasePosition = chaseEnemy->getSRT().pos;
		const auto beforeSphere = transformBSphere(m_carLocalSphere, chaseEnemy->getSRT());
		chaseEnemy->chasePlayer(deltatime, beforeSphere, chasePlayerSphere, enemyNavigationWalls);
		SRT chaseSrt = chaseEnemy->getSRT();
		chaseSrt.pos.y = m_field->GetHeight2(chaseSrt.pos);
		chaseEnemy->setSRT(chaseSrt);
		const auto afterSphere = transformBSphere(m_carLocalSphere, chaseSrt);
		// 地上追跡の移動だけで発生。上昇・非表示・落下や再出現地点を結ばない。
		m_dustParticles.EmitTrail(chaseEnemy.get(), beforeChasePosition, chaseSrt.pos,
			afterSphere.radius, Dust::MOLE, deltatime);
		for (size_t followerIndex = 0; followerIndex < m_followerCars.size(); ++followerIndex)
		{
			if (!m_followerCars[followerIndex] || m_followerCarStates[followerIndex].isLaunchingReward()) continue;
			const auto followerSphere = transformBSphere(m_carLocalSphere,
				getFollowerContactSRT(followerIndex));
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
                transformBSphere(m_carLocalSphere, getFollowerContactSRT(followerIndex)) });
        }
        const int attackedFollower = chaseEnemy->updateFollowerAttack(
            deltatime, afterSphere.center, rangedTargets, enemyNavigationWalls);
        if (attackedFollower >= 0) removeFollower(static_cast<size_t>(attackedFollower));
	}

	// 通常敵は待機し、WanderEnemyとブレスエネミーは設定した経路を巡回する。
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
			transformBSphere(m_carLocalSphere, beforeBossSrt);
		int& targetIndex = m_bossEnemyTargetIndices[bossIndex];
		GM31::GE::Collision::BoundingSphere chaseTargetSphere{};
		bool hasChaseTarget = false;

		// 選択した対象の現在位置を読み込む。フォロワーを優先する選択は下で行う。
		auto loadChaseTarget =
			[&](int encodedTargetIndex)
		{
			if (encodedTargetIndex == BOSS_TARGET_PLAYER)
			{
				chaseTargetSphere = chasePlayerSphere;
				return true;
			}

			if (encodedTargetIndex >= 0 &&
				encodedTargetIndex <
				static_cast<int>(m_followerCars.size()) &&
				m_followerCars[encodedTargetIndex])
			{
				chaseTargetSphere = transformBSphere(
					m_carLocalSphere,
					getFollowerContactSRT(static_cast<size_t>(encodedTargetIndex)));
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
				transformBSphere(m_carLocalSphere, getFollowerContactSRT(followerIndex)) });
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
				: enemy::selectChaseTarget(targetIndex, beforeBossSphere.center, beforeBossSrt.rot.y,
					chasePlayerSphere, followerTargets,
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
		const bool hasFacingDirection = lengthXZ(facingDirection) > 0.0001f;
		if (!breathAimLocked && hasFacingDirection)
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
		const bool idle = !hasFacingDirection && !hasChaseTarget && !bossEnemy->isReturningHome() &&
			!bossEnemy->isAirborne() && !bossEnemy->isAttackSpinning() && !breathAimLocked;
		afterBossSrt.rot.y = bossEnemy->updateIdleScan(deltatime, afterBossSrt.rot.y, idle);

		afterBossSrt.pos.x = beforeBossSrt.pos.x + bossMove.x;
		afterBossSrt.pos.z = beforeBossSrt.pos.z + bossMove.z;
		afterBossSrt.pos.y = m_field->GetHeight2(afterBossSrt.pos) + bossEnemy->groundOffset();
		bossEnemy->setMove(bossMove);
		bossEnemy->setSRT(afterBossSrt);

		const GM31::GE::Collision::BoundingSphere updatedBossSphere =
			transformBSphere(m_carLocalSphere, afterBossSrt);
		bossEnemy->setWallHit(
			bossHitWall ||
			hasWallCollision(
				walldatas,
				updatedBossSphere.radius,
				updatedBossSphere.center,
				Vector3(0, 0, 0)));
	}

    updatePlayerContactDamage(beforePlayerCapsule, enemyNavigationWalls);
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

	// 右ボタン中は遠距離呼び戻しの照準を更新する。
	auto& gameplayInput = CInputManager::GetInstance();
	const bool isGameplayMouseInput = !ImGui::GetIO().WantCaptureMouse;
	m_isRecallAiming =
		isGameplayMouseInput &&
		(gameplayInput.IsMouseTriggered(CInputManager::MOUSE_RIGHT) ||
			gameplayInput.IsMousePressed(CInputManager::MOUSE_RIGHT));

    const auto throwReachAtHeight = [&](float landingHeight)
    {
        return launchRadius * throwSettings.launchOffsetRadiusMultiplier +
            calculateMaximumThrowDistance(throwSettings.throwHorizontalSpeed, throwSettings.throwVerticalSpeed,
                throwSettings.throwGravity, currentPlayerPosition.y + defaultLaunchHeight - landingHeight);
    };
    const float maximumThrowDistance = throwReachAtHeight(currentPlayerPosition.y);
    Vector3 cursorSurface;
    const bool hasCursorSurface = isGameplayMouseInput &&
        calculateMouseAimPosition(gameplayInput, m_camera, m_stageSettings, currentPlayerPosition.y, cursorSurface);
    const auto limitAimDistance = [&](const Vector3& aim, float maximumDistance)
    {
        const Vector3 offset = aim - currentPlayerPosition;
        Vector3 point = currentPlayerPosition + normalizeXZ(offset) * std::min(lengthXZ(offset), maximumDistance);
        point.y = stageAimSurfaceHeight(m_stageSettings, point, getFollowerSupportHeight(point));
        return point;
    };

    m_recallAimPosition = m_isRecallAiming && hasCursorSurface
        ? limitAimDistance(cursorSurface, maximumThrowDistance) : currentPlayerPosition;

	// 左ボタンを押した瞬間に、範囲内の追従車から最も近い1台を固定する。
	if (gameplayInput.IsMouseTriggered(CInputManager::MOUSE_LEFT) &&
		isGameplayMouseInput && !m_hasQueuedThrow)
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
			if (static_cast<int>(followerIndex) == m_throwingFollowerIndex ||
				!canThrowFollower(static_cast<int>(followerIndex)))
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
		}
	}

    // 左ボタンを押す前から、投擲の着地点マーカーを表示する。
    if (isGameplayMouseInput)
    {
        const Vector3 aim = hasCursorSurface ? cursorSurface :
            currentPlayerPosition - playerBackDirection * maximumThrowDistance;
        m_throwAimPosition = limitAimDistance(aim, maximumThrowDistance);
        m_throwAimPosition = limitAimDistance(m_throwAimPosition, throwReachAtHeight(m_throwAimPosition.y));
    }

	// 左ボタンを離した時点の照準を記録し、右手の振り出しを始める。
	const int releasedFollowerIndex = updateFollowerThrow(deltatime,
		std::min(lengthXZ(playerSlidingMove), lengthXZ(playerMove)), walldatas,
		isGameplayMouseInput, gameplayInput.IsMousePressed(CInputManager::MOUSE_LEFT),
		gameplayInput.IsMouseReleased(CInputManager::MOUSE_LEFT));

	// 黄色サークル内へ入った待機車を、投擲の直撃なしでもアイテムへ接続する。
	// プレイヤーの赤・青サークルより先に判定し、重なった場合はアイテム接続を優先する。
	for (size_t collectibleIndex = 0;
		collectibleIndex < m_collectibleItems.size();
		++collectibleIndex)
	{
		auto& collectible = m_collectibleItems[collectibleIndex];
		if (!collectible || !collectible->isAcceptingFollowers())
		{
			continue;
		}

		const float connectionRadius = collectible->treasure()
			? collectible->treasure()->connectionRadius : collectibleConnectionRadius;
		const float collectibleConnectionRadiusSquared = connectionRadius * connectionRadius;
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

			const Vector3 followerPosition = m_followerCars[followerIndex]->getSRT().pos;
			const Vector3 itemToFollower = followerPosition - collectiblePosition;
			const float distanceSquared =
				itemToFollower.x * itemToFollower.x +
				itemToFollower.z * itemToFollower.z;
			if (distanceSquared > collectibleConnectionRadiusSquared) continue;
			if (followerState.wasDisbanded() && !TransportNavigation::isClear(
				{ followerPosition.x, followerPosition.z },
				{ collectiblePosition.x, collectiblePosition.z }, 0.0f, enemyNavigationWalls)) continue;
			if (!collectible->tryAttachFollower(followerIndex)) continue;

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
            followerSrt.pos.y = raisedStageSurfaceHeight(m_stageSettings, followerSrt.pos, m_field->GetHeight2(followerSrt.pos));
			followerSrt.rot = collectible->getSRT().rot;
			m_followerCars[followerIndex]->setSRT(followerSrt);
			m_followerCars[followerIndex]->stopMove();
			m_followerCars[followerIndex]->setWallHit(false);
		}
	}
    // 番号付きの板置き場の隣で待機する車が、板を1枚受け取る。
    // 予約済みの板を、複数のフォロワーが重複して取得しないようにする。
    const float boardPickupRadius = collectibleConnectionRadius;
    for (size_t puzzleIndex = 0; puzzleIndex < m_stageSettings.bridgePuzzles.size(); ++puzzleIndex)
    {
        const auto& puzzle = m_stageSettings.bridgePuzzles[puzzleIndex];
        const int capacity = static_cast<int>(puzzle.bridgeTiles.size()) * 4;
        for (size_t followerIndex = 0; followerIndex < m_followerCars.size(); ++followerIndex)
        {
            if (m_bridgeDeliveredBoards[puzzleIndex] +
                m_bridgeReservedBoards[puzzleIndex] >= capacity) break;
            if (!m_followerCars[followerIndex]) continue;
            auto& state = m_followerCarStates[followerIndex];
            const bool returningHere =
                state.returningBoardPuzzleIndex == static_cast<int>(puzzleIndex);
            if ((!state.isWaitingForRecall && !returningHere) ||
                (state.returningBoardPuzzleIndex >= 0 && !returningHere) ||
                state.isThrown || state.isFleeing || state.isLaunchingReward() ||
                state.attachedCollectibleIndex >= 0 || state.attachedEnemyIndex >= 0 ||
                state.attachedBreakableWallSlot >= 0 || state.attachedPressureGateIndex >= 0 ||
                state.carryingBoardPuzzleIndex >= 0) continue;
            const auto position = m_followerCars[followerIndex]->getSRT().pos;
            if (lengthXZ(position - puzzle.boardPilePosition) > boardPickupRadius) continue;
            if (!TransportNavigation::isClear(
                { position.x, position.z },
                { puzzle.boardPilePosition.x, puzzle.boardPilePosition.z },
                0.0f, enemyNavigationWalls)) continue;
            state.isWaitingForRecall = false;
            state.disbandRecall = FollowerCarState::DisbandRecall::None;
            state.returningBoardPuzzleIndex = -1;
            state.carryingBoardPuzzleIndex = static_cast<int>(puzzleIndex);
            ++m_bridgeReservedBoards[puzzleIndex];
            if (followerIndex < m_boardRoutes.size()) m_boardRoutes[followerIndex].reset();
            m_followerCars[followerIndex]->stopMove();
        }
    }
	attachWaitingFollowersToCombatTargets(walldatas, enemyNavigationWalls);

	// 指定した中心と範囲内で待機している車をまとめて追従状態へ戻す。
	auto recallWaitingFollowersInRange =
		[&](const Vector3& recallCenter, float recallRadius, bool recallCombat = false)
	{
		using DisbandRecall = FollowerCarState::DisbandRecall;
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
			const bool watchRangeExit =
				!recallCombat && followerState.disbandRecall == DisbandRecall::BlockedUntilOutside;
			if (!watchRangeExit && !followerState.isWaitingForRecall &&
				!(recallCombat && (followerState.isFleeing || followerState.attachedEnemyIndex >= 0 ||
					followerState.attachedBreakableWallSlot >= 0 ||
                    followerState.attachedPressureGateIndex >= 0)))
			{
				continue;
			}

            const auto recallFollowerSphere = transformBSphere(m_carLocalSphere,
                m_followerCars[followerIndex]->getSRT());
            Vector3 recallCenterToFollower =
                (followerState.isFleeing ? recallFollowerSphere.center :
                    m_followerCars[followerIndex]->getSRT().pos) - recallCenter;
			recallCenterToFollower.y = 0.0f;
			const float distanceSquared =
				recallCenterToFollower.x * recallCenterToFollower.x +
				recallCenterToFollower.z * recallCenterToFollower.z;

			// 接続中も範囲の外に出たことを記録し、接続が終わってから自動で戻せるようにする。
			if (watchRangeExit)
			{
				if (distanceSquared > recallRadiusSquared)
					followerState.disbandRecall = DisbandRecall::Ready;
				continue;
			}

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

	// 赤いサークル内の待機車を自動で呼び戻す。Qで解散した車は一度外に出るまで待機する。
	recallWaitingFollowersInRange(
		currentPlayerPosition,
		throwSelectionRadius);

	// 右クリック中は、通常の照準の円から呼び戻し範囲を広げる。
	const uint32_t longRecallHoldTimeMs =
		gameplayInput.GetMouseHoldTime(CInputManager::MOUSE_RIGHT);
	const float minimumLongRecallRadius =
		std::max(throwSettings.guideMarkerRadius, 0.0f);
	const float maximumLongRecallRadius =
		throwSelectionRadius * LONG_RECALL_RADIUS_MULTIPLIER;
	m_longRecallRadius =
		calculateExpandingRecallRadius(
			longRecallHoldTimeMs,
			minimumLongRecallRadius,
			maximumLongRecallRadius);
	// 描画もこの半径を参照し、一時停止中も判定と円の大きさを揃える。
	const float longRecallRadius = m_longRecallRadius;
	const bool isLongRecallActive =
		m_isRecallAiming &&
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
						m_carLocalSphere),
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
				followerState.disbandRecall = FollowerCarState::DisbandRecall::None;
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
    transportWalls.reserve(walldatas.size() + m_abyssTransportWalls.size());
	for (const auto& wallData : walldatas)
	{
        // マップ内の奈落マスには、内部の黒い壁の領域も含まれている。
        // 辺の中央が歩ける範囲にない場合も含め、外周壁を維持する。
        const bool boundary = std::any_of(m_walls.begin(), m_walls.begin() + BOUNDARY_WALL_COUNT,
            [&wallData](const auto& wall) { return wall.get() == wallData.pwallobj; });
        if (!m_stageSettings.playableFloorAreas.empty() && !boundary &&
            m_stageFloor.isRestricted({ wallData.pos.x, wallData.pos.z })) continue;
		transportWalls.push_back({ { wallData.pos.x, wallData.pos.z },
			wallData.rot.y, wallData.width, wallData.depth });
	}
    if (!m_stageSettings.playableFloorAreas.empty())
        transportWalls.insert(transportWalls.end(),
            m_abyssTransportWalls.begin(), m_abyssTransportWalls.end());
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
			*collectible, m_localbscollectible, m_carLocalSphere);
		const float itemScale = std::max({ transportSrt.scale.x,
			transportSrt.scale.y, transportSrt.scale.z });
		const float transportRadius = std::max(
			(localSphere.radius + lengthXZ(localSphere.center)) * itemScale,
			getCollectibleAttachmentRadius(*collectible) +
				(m_carLocalSphere.radius + lengthXZ(m_carLocalSphere.center)) *
				followerSettings.followerScale);
        // 高台上で回収した収集物は、その高台から降りられるようにする。
        // 収集物を支える高台を、閉じ込める壁として扱わない。
        // 実際の奈落はすべて通行不可のままとする。
        std::vector<TransportNavigation::Wall> itemWalls = transportWalls;
        if (!m_stageSettings.raisedFloorAreas.empty())
            for (const auto& area : m_stageSettings.raisedFloorAreas)
                if (transportSrt.pos.y >= area.height - 1.0f &&
                    area.contains(transportSrt.pos))
                    itemWalls.erase(std::remove_if(itemWalls.begin(), itemWalls.end(),
                        [&area](const TransportNavigation::Wall& wall)
                        {
                            return area.matchesFootprint(wall.center.x, wall.center.z, wall.width, wall.depth);
                        }), itemWalls.end());

		const TransportNavigation::Point routeMove = route.nextMove(
			{ transportSrt.pos.x, transportSrt.pos.z },
			{ m_playerRespawnPosition.x, m_playerRespawnPosition.z },
            transportRadius, collectibleTransportMoveDistance, itemWalls);
		const Vector3 resolvedTransportMove(routeMove.x, 0.0f, routeMove.z);

		const bool delivered =
			collectible->updateTransport(
				m_playerRespawnPosition,
				resolvedTransportMove);

		SRT collectibleSrt = collectible->getSRT();
        collectibleSrt.pos.y = raisedStageSurfaceHeight(m_stageSettings, collectibleSrt.pos, m_field->GetHeight2(collectibleSrt.pos));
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
            followerSrt.pos.y = raisedStageSurfaceHeight(m_stageSettings, followerSrt.pos, m_field->GetHeight2(followerSrt.pos));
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
	// 板運搬中の車も隊列から外れる。
	// 待機車は自動または遠距離呼び戻し後、次のフレームから隊列へ加わる。
	bool bridgeFloorChanged = false;
	m_boardRoutes.resize(m_followerCars.size());
	size_t nextFollowerFormationIndex = 0;
	for (size_t followerIndex = 0;
		followerIndex < m_followerCars.size();
		++followerIndex)
	{
		if (!m_followerCars[followerIndex]) continue;
		auto& follower = m_followerCars[followerIndex];
		FollowerCarState& followerState =
			m_followerCarStates[followerIndex];
		// 手に持った車は隊列から外し、発射したフレームも手元の位置を保つ。
		if (followerState.isLaunchingReward() || static_cast<int>(followerIndex) == m_throwingFollowerIndex ||
			static_cast<int>(followerIndex) == releasedFollowerIndex) continue;
		SRT followerSrt = follower->getSRT();
		followerSrt.scale = Vector3(
			followerSettings.followerScale,
			followerSettings.followerScale,
			followerSettings.followerScale);
		GM31::GE::Collision::BoundingSphere followerSphere =
			transformBSphere(m_carLocalSphere, followerSrt);
		if (removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
			followerSphere, enemyNavigationWalls)) continue;
		const bool wasFollowerWallHit = follower->isWallHit();
		bool followerHitWall = false;

        if (followerState.isFleeing)
        {
            const float navigationRadius = (m_carLocalSphere.radius + lengthXZ(m_carLocalSphere.center)) *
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
            const auto turned = transformBSphere(m_carLocalSphere, followerSrt);
            followerSrt.pos.x += escape.position.x - turned.center.x;
            followerSrt.pos.z += escape.position.z - turned.center.z;
            followerSrt.pos.y = getFollowerSupportHeight(followerSrt.pos);
            follower->setSRT(followerSrt);
            follower->setMove(followerState.fleeDirection);
            follower->setWallHit(escape.bounced);
            removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
                transformBSphere(m_carLocalSphere, followerSrt), enemyNavigationWalls);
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
                followerSrt.pos.y = raisedStageSurfaceHeight(m_stageSettings, followerSrt.pos, m_field->GetHeight2(followerSrt.pos));
				followerSrt.rot = collectible->getSRT().rot;
				follower->setSRT(followerSrt);
				follower->stopMove();
				follower->setWallHit(false);
				removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
					transformBSphere(m_carLocalSphere, followerSrt), enemyNavigationWalls);
				continue;
			}

			followerState.attachedCollectibleIndex = -1;
			followerState.isWaitingForRecall = true;
		}

        // 感圧スイッチに接続した車は、青い円で呼び戻すか削除されるまで、
        // その場に留まる。通常の追従隊列には自動で戻さない。
        if (followerState.attachedPressureGateIndex >= 0)
        {
            follower->setSRT(followerSrt);
            follower->stopMove();
            follower->setWallHit(false);
            removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
                transformBSphere(m_carLocalSphere, followerSrt), enemyNavigationWalls);
            continue;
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
				const auto attachedSphere = transformBSphere(m_carLocalSphere, attachedSrt);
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
			else if (followerState.attachedOnWallTop)
			{
				const auto& target = m_walls[BREAKABLE_WALL_FIRST_INDEX + followerState.attachedBreakableWallSlot];
				followerSrt.pos.y = wallTopY(target->getSRT().pos.y, target->getheight());
			}
			else
			{
				followerSrt.pos.y = m_field->GetHeight2(followerSrt.pos);
			}
			followerSrt.rot.x = followerSrt.rot.z = 0.0f;
			follower->setSRT(followerSrt);
			follower->stopMove();
			follower->setWallHit(false);
			removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
				transformBSphere(m_carLocalSphere, followerSrt), enemyNavigationWalls);
			continue;
		}

        // 板を1枚ずつ、番号付き置き場から橋へ運び、同じ置き場へ戻る。
        // 橋全体が完成するまで、この往復を自動で繰り返す。
        if (followerState.carryingBoardPuzzleIndex >= 0 ||
            followerState.returningBoardPuzzleIndex >= 0)
        {
            const bool carryingBoard = followerState.carryingBoardPuzzleIndex >= 0;
            const int puzzleNumber = carryingBoard
                ? followerState.carryingBoardPuzzleIndex
                : followerState.returningBoardPuzzleIndex;
            const size_t puzzleIndex = static_cast<size_t>(puzzleNumber);
            if (puzzleIndex >= m_stageSettings.bridgePuzzles.size())
            {
                followerState.carryingBoardPuzzleIndex = -1;
                followerState.returningBoardPuzzleIndex = -1;
                followerState.isWaitingForRecall = true;
                continue;
            }

            const auto& bridge = m_stageSettings.bridgePuzzles[puzzleIndex];
            const int total = static_cast<int>(bridge.bridgeTiles.size()) *
                bridge.boardsPerTile;
            const Vector3 destination = carryingBoard
                ? bridge.deliveryPosition : bridge.boardPilePosition;
            const float radius = (m_carLocalSphere.radius +
                lengthXZ(m_carLocalSphere.center)) * followerSettings.followerScale;
            const float speed = followerSettings.followMaxSpeed * 0.65f * frameScale;
            const auto step = m_boardRoutes[followerIndex].nextMove(
                { followerSrt.pos.x, followerSrt.pos.z },
                { destination.x, destination.z }, radius, speed, transportWalls);
            const Vector3 plannedMove(step.x, 0.0f, step.z);
            const Vector3 resolvedMove = calculateWallSlidingMove(
                walldatas, followerSphere.radius, followerSphere.center, plannedMove);
            if (lengthXZ(resolvedMove) > 0.001f)
            {
                followerSrt.rot.y = std::atan2(-resolvedMove.x, -resolvedMove.z);
                followerSrt.pos.x += resolvedMove.x;
                followerSrt.pos.z += resolvedMove.z;
            }
            followerSrt.pos.y = m_field->GetHeight2(followerSrt.pos);
            follower->setSRT(followerSrt);
            follower->setMove(resolvedMove);
            follower->setWallHit(false);
            if (removeFollowerOnBlackFloor(followerIndex, followerSrt.pos)) continue;
            if (removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
                transformBSphere(m_carLocalSphere, followerSrt), enemyNavigationWalls)) continue;
            if (lengthXZ(followerSrt.pos - destination) <=
                std::max(10.0f, speed + 1.0f))
            {
                if (carryingBoard)
                {
                    // 運んだ板1枚で、タイルのちょうど4分の1を埋める。
                    ++m_bridgeDeliveredBoards[puzzleIndex];
                    --m_bridgeReservedBoards[puzzleIndex];
                    followerState.carryingBoardPuzzleIndex = -1;
                    // 最後の板を置いたアリも、帰り道のアリも板置き場まで戻す。
                    followerState.returningBoardPuzzleIndex = puzzleNumber;
                    followerState.isWaitingForRecall = false;
                    followerState.throwVelocity = Vector3(0, 0, 0);
                    followerState.throwTime = 0.0f;
                    m_boardRoutes[followerIndex].reset();
                    follower->stopMove();
                    bridgeFloorChanged = true;
                }
                else
                {
                    if (m_bridgeDeliveredBoards[puzzleIndex] >= total)
                    {
                        followerState.returningBoardPuzzleIndex = -1;
                        followerState.isWaitingForRecall = true;
                        m_boardRoutes[followerIndex].reset();
                    }
                    // 未完成ならここで次の板を待ち、完成後は呼び戻しを待つ。
                    follower->stopMove();
                }
            }
            continue;
        }

		if (followerState.isThrown)
		{
			// 下降中は、フレーム途中で天面を横切った時点のXZで着地を判定する。
			const Vector3 flightMove = followerState.throwVelocity * frameScale;
			const Vector3 horizontalMove(flightMove.x, 0.0f, flightMove.z);
			const auto landing = findWallTopLanding(walldatas, followerSrt.pos, flightMove);

            // 下降中に段差やスイッチの天面を横切った位置で着地する。
            float surfaceLandingFraction = 1.0f;
            float surfaceLandingHeight = -std::numeric_limits<float>::infinity();
            if (flightMove.y < -0.0001f)
            {
                const auto considerSurface = [&](const RaisedFloorArea& surface)
                {
                    if (followerSrt.pos.y < surface.height ||
                        followerSrt.pos.y + flightMove.y > surface.height) return;
                    const float fraction = (surface.height - followerSrt.pos.y) / flightMove.y;
                    const Vector3 crossing = followerSrt.pos + flightMove * fraction;
                    if (fraction > surfaceLandingFraction || !surface.contains(crossing)) return;
                    surfaceLandingFraction = fraction;
                    surfaceLandingHeight = surface.height;
                };
                for (const auto& raised : m_stageSettings.raisedFloorAreas) considerSurface(raised);
                for (size_t i = 0; i < m_stageSettings.pressureGates.size(); ++i)
                    considerSurface(getPressureSwitchSurface(i));
            }
			Vector3 resolvedMove(0, 0, 0);
			WallCollision thrownWallCollision{};
			const bool hitWall = calculateSweptWallMove(
				walldatas,
				followerSphere.radius,
				followerSphere.center,
                flightMove * std::min(landing.fraction, surfaceLandingFraction),
				resolvedMove,
				thrownWallCollision,
				followerSrt.pos.y);
            const bool landedOnSurface = !hitWall && std::isfinite(surfaceLandingHeight) &&
                surfaceLandingFraction <= landing.fraction;
			const bool onTop = !hitWall && landing.slot >= 0 &&
                landing.fraction < surfaceLandingFraction;
			const int wallSlot = onTop ? landing.slot : thrownWallCollision.walldata.breakableSlot;
			if (wallSlot >= 0 && m_breakableWallHealth[wallSlot] > 0.0f &&
				!followerState.hasDamagedBreakableWallThisThrow[wallSlot])
			{
				const int wallIndex = BREAKABLE_WALL_FIRST_INDEX + wallSlot;
				auto& target = *m_walls[wallIndex];
				followerSrt.pos = followerSrt.pos + resolvedMove;
				followerSrt.pos.y = onTop ? wallTopY(target.getSRT().pos.y, target.getheight())
					: m_field->GetHeight2(followerSrt.pos);
				if (removeFollowerOnBlackFloor(followerIndex, followerSrt.pos)) continue;
				if (removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
					transformBSphere(m_carLocalSphere, followerSrt), enemyNavigationWalls)) continue;

				// 直撃分を一度だけ与え、同じフレームの次の車には更新後の壁を渡す。
				followerState.hasDamagedBreakableWallThisThrow[wallSlot] = true;
				damageBreakableWall(wallSlot, 1.0f);
				const auto wallData = std::find_if(walldatas.begin(), walldatas.end(),
					[wallSlot](const WallData& data) { return data.breakableSlot == wallSlot; });
				if (m_breakableWallHealth[wallSlot] > 0.0f)
				{
					*wallData = makeWallData(target, wallIndex, m_stageSettings);
					attachFollowerToBreakableWall(followerIndex, wallSlot, followerSrt, onTop);
				}
				else
				{
					walldatas.erase(wallData);
					follower->setSRT(followerSrt);
					releaseCombatFollower(followerIndex, true);
					follower->setWallHit(false);
				}
				m_collisionParticles.Emit(onTop ? followerSrt.pos : thrownWallCollision.intersectionPoint,
					onTop ? Vector3(0, 1, 0) : normalizeXZ(horizontalMove * -1.0f));
				continue;
			}

			if (hitWall)
			{
				const Vector3 impactCenter =
					followerSphere.center + resolvedMove;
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

			followerSrt.pos.x += resolvedMove.x;
			followerSrt.pos.z += resolvedMove.z;
            followerSrt.pos.y += flightMove.y;
			followerState.throwTime +=
				static_cast<float>(deltatime) / 1000.0f;

			const float groundHeight = landedOnSurface ? surfaceLandingHeight
				: getFollowerSupportHeight(followerSrt.pos);

			if (landedOnSurface || (followerState.throwTime > 0.05f &&
				followerSrt.pos.y <= groundHeight))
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
			else
			{
				followerState.throwVelocity.y -= throwSettings.throwGravity * frameScale;
				followerSrt.rot.x += 0.12f * frameScale;
				followerSrt.rot.z += 0.09f * frameScale;
			}

			follower->setSRT(followerSrt);
			follower->setMove(followerState.throwVelocity);

			if (removeFollowerOnBlackFloor(followerIndex, followerSrt.pos)) continue;

			GM31::GE::Collision::BoundingSphere updatedThrownSphere =
				transformBSphere(m_carLocalSphere, followerSrt);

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
							m_carLocalSphere),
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
				followerSrt.pos.y = raisedStageSurfaceHeight(m_stageSettings, followerSrt.pos,
					m_field->GetHeight2(followerSrt.pos));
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
					transformBSphere(m_carLocalSphere, followerSrt), enemyNavigationWalls);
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
						m_carLocalSphere,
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
            followerSrt.pos.y = raisedStageSurfaceHeight(m_stageSettings, followerSrt.pos,
                getFollowerSupportHeight(followerSrt.pos));
			follower->setSRT(followerSrt);
			follower->stopMove();

			const GM31::GE::Collision::BoundingSphere waitingSphere =
				transformBSphere(m_carLocalSphere, followerSrt);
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
		const float navigationRadius = (m_carLocalSphere.radius + lengthXZ(m_carLocalSphere.center)) *
			followerSettings.followerScale;
        const bool descendingFromRaisedFloor = !m_stageSettings.raisedFloorAreas.empty() &&
            followerSrt.pos.y > getFollowerSupportHeight(followerSrt.pos);
        std::vector<TransportNavigation::Wall> raisedNavigationWalls;
        std::vector<WallData> raisedCollisionWalls;
        if (descendingFromRaisedFloor)
        {
            // 車輪が高台の上面より高ければ、その上を走行できる。
            // 奈落と、さらに高い壁は引き続き経路を塞ぐ。
            const auto isBelowCar = [&](const TransportNavigation::Wall& wall)
            {
                return std::any_of(m_stageSettings.raisedFloorAreas.begin(),
                    m_stageSettings.raisedFloorAreas.end(), [&](const RaisedFloorArea& area)
                    {
                        return followerSrt.pos.y >= area.height &&
                            area.matchesFootprint(wall.center.x, wall.center.z, wall.width, wall.depth);
                    });
            };
            raisedNavigationWalls = transportWalls;
            std::erase_if(raisedNavigationWalls, isBelowCar);
            raisedCollisionWalls = walldatas;
            std::erase_if(raisedCollisionWalls, [&](const WallData& wall)
            {
                return isBelowCar(wallFootprint(wall));
            });
        }
        auto& followerWalls = descendingFromRaisedFloor ? raisedCollisionWalls : walldatas;
		Vector3 followerMove = follower->calculateFollowMove(targetPosition, currentPlayerPosition,
			navigationRadius, frameScale, descendingFromRaisedFloor ? raisedNavigationWalls : transportWalls);
		if (lengthXZ(followerMove) > 0.0001f)
		{
			const Vector3 followDirection = normalizeXZ(targetDirection);

			// 回避しきれず実際に壁へ触れる場合も、接触した瞬間に火花を出す。
			std::vector<WallCollision> followerWallCollisions =
				checkWallCollision(
					followerWalls,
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
				followerWalls,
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
        const float groundHeight = getFollowerSupportHeight(followerSrt.pos);
        if (descendingFromRaisedFloor)
        {
            constexpr float descentSpeed = 3.0f;
            const float support = raisedStageSurfaceHeight(m_stageSettings, followerSrt.pos,
                groundHeight, navigationRadius);
            followerSrt.pos.y = std::max(support, followerSrt.pos.y - descentSpeed * frameScale);
        }
        else
        {
            followerSrt.pos.y = groundHeight;
        }
		follower->setSRT(followerSrt);
		follower->setMove(followerMove);

		GM31::GE::Collision::BoundingSphere updatedFollowerSphere =
			transformBSphere(m_carLocalSphere, followerSrt);
		follower->setWallHit(
			followerHitWall ||
			hasWallCollision(
				followerWalls,
				updatedFollowerSphere.radius,
				updatedFollowerSphere.center,
				Vector3(0, 0, 0)));
		removeFollowerTouchingChaseEnemy(followerIndex, followerSphere,
			updatedFollowerSphere, enemyNavigationWalls);
	}

	// 同じフレームに届いた板をまとめて床へ反映する。橋の上には草を生成しない。
	if (bridgeFloorChanged) rebuildStageFloor(false);
	removeFollowersOnBlackFloor();

    updatePressureGates();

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
	updateInsectAnimations(deltatime);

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
	// 見下ろしでも現在の壁形状から通路方向を判定する。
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
		walls[wallCount++] = { srt.pos, srt.rot.y, width, height, depth, breakableSlot < 0 };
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

GM31::GE::Collision::BoundingCapsule WallScene::getPlayerCollisionCapsule(const Vector3& feet, float scale) const
{
	// 足元を固定し、待機・歩行・投擲中も判定の高さを一定に保つ。
	const float radius = HumanActor::bodyRadius() * scale;
	const float height = m_playerModel.standingHeight() * scale;
	return { feet + Vector3(0.0f, radius, 0.0f),
		feet + Vector3(0.0f, height - radius, 0.0f), radius };
}

GM31::GE::Collision::BoundingSphere WallScene::getPlayerFootprint() const
{
	// AIの視野と経路探索はXZ平面で計算する。
	const auto capsule = getPlayerCollisionCapsule(m_player->getSRT().pos, m_playerCollisionScale);
	return { (capsule.startpoint + capsule.endpoint) * 0.5f, capsule.radius };
}

std::pair<size_t, size_t> WallScene::treasureProgress() const
{
	// 撃破した敵はリザルトと報酬だけに含める。
	size_t delivered = 0, total = 0;
	for (const auto& item : m_collectibleItems)
	{
		if (!item || item->getVisualType() == CollectibleItem::VisualType::DefeatedEnemy)
			continue;
		++total;
		if (item->isDelivered()) ++delivered;
	}
	return { delivered, total };
}

bool WallScene::isStageExitUnlocked() const
{
	const auto [delivered, total] = treasureProgress();
	return total > 0 && delivered == total;
}

bool WallScene::isPlayerTouchingStageExit() const
{
	if (!m_player) return false;
	const auto footprint = getPlayerFootprint();
	const Vector3 delta = footprint.center - m_stageExitPosition;
	const float radius = m_stageExitRadius + footprint.radius;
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
	startFloorIntroAndTimer();
	return true;
}

void WallScene::startFloorIntroAndTimer()
{
	if (m_stageNumber == 0) return;
	m_floorIntro.start(m_stageSettings.intro);
	m_gameTimer.start();
}

bool WallScene::tryFinishGame(bool requestedByPlayer)
{
	if (m_isPaused || m_floorIntro.isActive()) return false;
	// テスト空間は時間切れ・フォロワー0台・出口で終了しない。Enter終了は共通。
	if (m_stageNumber == 0 && !requestedByPlayer) return false;

	const bool gameOver = (m_player && m_player->isDead()) || getLivingFollowerCount() == 0;
	const bool timeUp = m_gameTimer.hasExpired();
	const bool failed = gameOver || timeUp;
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

	ResultOutcome outcome = ResultOutcome::Finished;
	if (reachedExit) outcome = ResultOutcome::Cleared;
	else if (gameOver) outcome = ResultOutcome::GameOver;
	else if (timeUp) outcome = ResultOutcome::TimeUp;
	finishGame(outcome);
	return true;
}

void WallScene::finishGame(ResultOutcome outcome) const
{
	ResultScene::show({outcome, getDeliveredItemCount(), m_totalCollectibleItemCount,
		m_gameTimer.getDisplayText(), m_totalFollowersAdded});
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
		m_pendingCameraWheelSteps = 0.0f;
		return true;
	}
	if (!m_isPaused) return false;
	m_pendingCameraWheelSteps = 0.0f;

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
		case 2: SceneManager::SetCurrentScene("TitleScene"); break;
		}
	}
	return true;
}

void WallScene::restartCurrentStage()
{
	if (!m_stage) return;
	// 現在の階の報酬・消滅だけを戻し、前の階までの増加数と入場時の台数・お宝配置を保つ。
	m_totalFollowersAdded = m_stageStartingFollowersAdded;
	initializeStage(std::move(m_stage), false);
	startFloorIntroAndTimer();
}

void WallScene::drawPauseMenu()
{
	if (!m_pauseMenuTextRenderer) return;
	const float width = static_cast<float>(Application::GetWidth());
	const float height = static_cast<float>(Application::GetHeight());
	const float fontSize = std::max(1.0f, 48.0f * std::min(width / 1280.0f, height / 720.0f));
	if (m_pauseMenuFontSize != fontSize)
	{
		FontData font;
		font.fontWeight = DWRITE_FONT_WEIGHT_BOLD;
		font.fontSize = fontSize;
		font.textAlignment = DWRITE_TEXT_ALIGNMENT_CENTER;
		font.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
		font.Color = D2D1::ColorF(D2D1::ColorF::White);
		m_pauseMenuTextRenderer->SetFont(font);
		m_pauseMenuFontSize = fontSize;
	}
	m_pauseMenuTextRenderer->DrawFadedOverlay("", D2D1::RectF(0, 0, width, height), 0.0f, 0.65f);
	const std::array<std::string, 3> labels{ "続ける", "やり直す", "タイトルに戻る" };
	for (int selection = 0; selection < 3; ++selection)
	{
		const std::string text = selection == m_pauseMenuSelection
			? "> " + labels[selection] + " <" : labels[selection];
		m_pauseMenuTextRenderer->DrawString(text, getPauseMenuButtonRect(width, height, selection),
			D2D1_DRAW_TEXT_OPTIONS_NONE, true);
	}
}

namespace
{
	void drawGroundOutline(field& ground, const StageSettings& stage, const Vector3& center,
		float radius, const Color& color,
		int segments = 30, float lineWidth = 4.0f, float heightOffset = 1.5f,
		float startAngle = 0.0f, float sweepAngle = PI * 2.0f)
	{
		if (radius <= 0.0f) return;
		const int count = std::max(segments, 3);
		const auto onGround = [&](Vector3 point)
		{
			point.y = stageAimSurfaceHeight(stage, point, ground.GetHeight2(point)) + heightOffset;
			return point;
		};
		const auto pointAt = [&](int segment)
		{
			const float angle = startAngle + sweepAngle * segment / count;
			return onGround(center + Vector3(std::cos(angle), 0.0f, std::sin(angle)) * radius);
		};
		const auto drawLine = [&](const Vector3& from, const Vector3& to)
		{
			Segment line(from, to);
			line.SetWidth(std::max(lineWidth, 1.0f));
			line.Draw(Matrix4x4::Identity, color);
		};
		Vector3 from = pointAt(0);
		if (sweepAngle < PI * 2.0f) drawLine(onGround(center), from);
		for (int segment = 1; segment <= count; ++segment)
		{
			const Vector3 to = pointAt(segment);
			drawLine(from, to);
			from = to;
		}
		if (sweepAngle < PI * 2.0f) drawLine(from, onGround(center));
	}

	void drawCollisionSphere(const GM31::GE::Collision::BoundingSphere& sphere, const Color& color)
	{
		SphereDrawerDraw(sphere.radius, color, sphere.center.x, sphere.center.y, sphere.center.z);
	}
}

void WallScene::drawStageGrass()
{
    if (!m_grassReflection || *m_grassReflection != m_stageReflection)
    {
        m_grass.reset();
        m_grassReflection=m_stageReflection;
        const auto volumes=getActiveWalls();
        std::vector<TransportNavigation::Wall> walls;
        for (const auto& wall : volumes) walls.push_back(wallFootprint(wall));
        auto plants=GrassPlacement::generate(m_stageNumber,[&](float x,float z,float radius)
        {
            const auto p=reflectStagePosition(Vector3(x,0,z),m_stageReflection);
            for (float dx : {-radius,0.0f,radius})
                for (float dz : {-radius,0.0f,radius})
                    if (m_stageFloor.isRestricted({p.x+dx,p.z+dz})) return false;
            const TransportNavigation::Point point{p.x,p.z};
            if (!TransportNavigation::isClear(point,point,radius,walls)) return false;
            const auto away=[&](Vector3 c,float r)
            { return (p.x-c.x)*(p.x-c.x)+(p.z-c.z)*(p.z-c.z)>r*r; };
            if (!away(m_playerRespawnPosition,38) || !away(m_stageExitPosition,m_stageExitRadius+10)) return false;
            // 複数置いたお宝も、個々の位置を基準に草を避ける。
            for (const auto& item : m_collectibleItems)
                if (item && !away(item->getSRT().pos,22)) return false;
            // 板置き場・橋の建設場所・スイッチを草で隠さない。
            for (const auto& bridge : m_stageSettings.bridgePuzzles)
            {
                if (!away(bridge.boardPilePosition,38) || !away(bridge.deliveryPosition,22)) return false;
                for (const auto& tile : bridge.bridgeTiles)
                    if (std::abs(p.x-tile.x) <= 25+radius && std::abs(p.z-tile.z) <= 25+radius) return false;
            }
            for (const auto& gate : m_stageSettings.pressureGates)
                if (gate.switchFootprint().contains(p,radius)) return false;
            return true;
        });
        for (auto& plant : plants)
        {
            const auto p=reflectStagePosition(Vector3(plant.x,0,plant.z),m_stageReflection);
            plant.x=p.x; plant.z=p.z;
            auto heading=reflectStagePosition(Vector3(std::sin(plant.yaw),0,std::cos(plant.yaw)),m_stageReflection);
            plant.yaw=std::atan2(heading.x,heading.z);
        }
        m_grass=std::make_unique<GrassBatch>();
        if (!m_grass->create(plants,[&](float x,float z)
            { return m_field->GetHeight2({x,0,z})-0.18f; })) m_grass.reset();
    }
    if (m_grass) m_grass->draw();
}

bool WallScene::bindActorShadows()
{
    m_actorShadows.beginFrame();
    const SRT playerPose = m_player->getSRT();
    const float bodyRadius = HumanActor::bodyRadius() * m_playerModelScale;
    m_actorShadows.add(playerPose.pos, bodyRadius * playerPose.scale.x,
        bodyRadius * playerPose.scale.z, playerPose.rot.y);

    forEachStaticShadowCaster([&](const char* id, const SRT& pose) { m_actorShadows.addModel(id, pose); });
    return m_actorShadows.bind();
}

void WallScene::forEachStaticShadowCaster(const std::function<void(const char*, const SRT&)>& visit) const
{
    SRT pose;
    for (size_t i = 0; i < m_followerCars.size(); ++i)
        if (getFollowerDrawSRT(i, pose))
            forEachInsectDrawPose(pose, m_followerCars[i]->walkGait(),
                InsectWalk::ANT_PARTS, InsectWalk::ANT_STRIDE, visit);
    for (size_t i = 0; i < m_enemies.size(); ++i)
    {
        if (!m_enemies[i] || m_bossEnemyHealth[i] <= 0) continue;
        pose = m_enemies[i]->getSRT();
        pose.rot.y += m_enemies[i]->attackSpinAngle();
        if (std::string_view(m_enemies[i]->meshId()) == "normal_beetle.obj")
            forEachBeetleDrawPose(pose, m_enemies[i]->insectGait(), m_enemies[i]->attackHeadPitch(), visit);
        else if (std::string_view(m_enemies[i]->meshId()) == "breath_frog.obj")
            forEachFrogDrawPose(pose, m_enemies[i]->insectGait(), visit);
        else if (const auto* locust = dynamic_cast<const WanderEnemy*>(m_enemies[i].get()))
            forEachLocustDrawPose(pose, locust->insectGait(), locust->jumpPhase(), visit);
        else visit(m_enemies[i]->meshId(), pose);
    }
    for (const auto& chase : m_chaseEnemies)
		if (chase && chase->isVisible())
			forEachMoleDrawPose(chase->getSRT(), chase->walkGait(), visit);
    for (const auto& item : m_collectibleItems)
    {
        if (!item || !item->getDrawSRT(pose)) continue;
        visit(item->meshId(), pose);
    }
}

bool WallScene::drawDomeFloor(const Vector3& light, uint64_t deltatime)
{
	if (!m_domeShadowReady.has_value())
	{
		m_domeShadowReady = m_playerDepthShader.Create("shader/playerDepthVS.hlsl", "") &&
			m_domeFloorShader.Create("shader/domeFloorVS.hlsl", "shader/domeFloorPS.hlsl") &&
			m_playerDepthShadow.create();
	}
	const SRT pose = m_player->getSRT();
	if (*m_domeShadowReady && m_playerDepthShadow.render(light, m_field->sizeXZ(), [&]
		{
			m_playerDepthShader.SetGPU();
			m_playerModel.draw(pose, m_playerModelScale);
			forEachStaticShadowCaster([](const char* id, const SRT& actorPose)
			{
				Matrix4x4 world = actorPose.GetMatrix();
				Renderer::SetWorldMatrix(&world);
				MeshManager::getRenderer<CStaticMeshRenderer>(id)->DrawGeometryOnly();
			});
		}))
	{
		bool spotActive = false;
		if (m_stageSettings.playerSpotIntensity > 0)
		{
			if (!m_spotReady.has_value())
				m_spotReady = m_playerSpotShader.Create("shader/spotActorVS.hlsl", "shader/spotActorPS.hlsl")
					&& m_playerSpotShadow.create(1024);
			if (*m_spotReady)
				spotActive = m_playerSpotShadow.renderSpot(pose.pos, m_stageSettings.playerSpotRadius,
					m_stageSettings.playerSpotIntensity, [&]
					{
						m_playerDepthShader.SetGPU();
						m_playerModel.draw(pose, m_playerModelScale);
						forEachStaticShadowCaster([](const char* id, const SRT& actorPose)
						{
							Matrix4x4 world = actorPose.GetMatrix();
							Renderer::SetWorldMatrix(&world);
							MeshManager::getRenderer<CStaticMeshRenderer>(id)->DrawGeometryOnly();
						});
						// 背景も光を受けるが、スポットライトの影を落とすのはキャラクターだけとする。
					});
		}
		m_field->draw(m_domeFloorShader);
		PlayerDepthShadow::unbindFloor();
		return spotActive;
	}
	m_field->draw(deltatime);
	return false;
}

void WallScene::draw(uint64_t deltatime)
{
    // 開始演出や階層移動の確認では通常光に戻す。
    const bool dim = !m_floorIntro.isActive() &&
        !m_exitConfirmationOpen && std::any_of(m_chaseEnemies.begin(), m_chaseEnemies.end(),
            [](const auto& chaseEnemy)
            {
                return chaseEnemy->isAppearanceLightDim(CHASE_APPEARANCE_BLINK_INTERVAL_US);
            });
    const auto& dome = m_stageSettings.playerShadowDomePosition;
    if (dome)
    {
        const Vector3 direction = m_player->getSRT().pos - *dome;
        applySceneLighting(dim, { Vector4(direction.x, direction.y, direction.z, 0),
            Color(0.52f, 0.47f, 0.40f, 1), Color(0.24f, 0.25f, 0.27f, 1),
            SCENE_LIGHTING_SETTINGS.backgroundColor }, m_stageSettings.playerShadowDomeIntensity);
    }
    else applySceneLighting(dim);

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

	// 広い黒い床を下に敷き、ステージ内の床を重ねる。
	const float outsideFloorSize = std::max(MAP_FIELD_SIZE_X, MAP_FIELD_SIZE_Z) + Camera::getSettings().farPlane * 2.0f;
	PlaneDrawerDraw(Vector3(PI * 0.5f, 0.0f, 0.0f), outsideFloorSize, outsideFloorSize,
		SCENE_LIGHTING_SETTINGS.backgroundColor, 0.0f, -1.0f, 0.0f);
	bool spotActive = false;
	if (dome) spotActive = drawDomeFloor(*dome, deltatime);
	else if (bindActorShadows()) m_field->draw(m_actorFloorShader);
	else m_field->draw(deltatime);
	drawStageGrass();
	drawStageExit();

	// プレイヤーモデル
	if (spotActive) m_playerSpotShader.SetGPU();
	else ShaderManager::Get<CShader>("Shader3D")->SetGPU();
	m_playerModel.draw(m_player->getSRT(), m_playerModelScale);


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
        // 回転はモデルだけへ加え、経路探索・当たり判定・接続車の位置に影響させない。
        SRT attackSrt = bossSrt;
        attackSrt.rot.y += m_enemies[bossIndex]->attackSpinAngle();
		ShaderManager::Get<CShader>("Shader3D")->SetGPU();
		const auto drawPart = [](const char* id, const SRT& pose)
		{
			Matrix4x4 world = pose.GetMatrix();
			Renderer::SetWorldMatrix(&world);
			MeshManager::getRenderer<CStaticMeshRenderer>(id)->Draw();
		};
		if (std::string_view(m_enemies[bossIndex]->meshId()) == "normal_beetle.obj")
			forEachBeetleDrawPose(attackSrt, m_enemies[bossIndex]->insectGait(),
				m_enemies[bossIndex]->attackHeadPitch(), drawPart);
		else if (std::string_view(m_enemies[bossIndex]->meshId()) == "breath_frog.obj")
			forEachFrogDrawPose(attackSrt, m_enemies[bossIndex]->insectGait(), drawPart);
		else if (const auto* locust = dynamic_cast<const WanderEnemy*>(m_enemies[bossIndex].get()))
		    forEachLocustDrawPose(attackSrt, locust->insectGait(), locust->jumpPhase(), drawPart);
		else drawPart(m_enemies[bossIndex]->meshId(), attackSrt);

		const GM31::GE::Collision::BoundingSphere bossSphere =
			transformBSphere(m_carLocalSphere, bossSrt);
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

    // 初期位置と再出現候補に低い土盛りを置く。見た目だけで通行は妨げない。
    if (!m_chaseEnemies.empty())
    {
        ShaderManager::Get<CShader>("Shader3D")->SetGPU();
        auto* mound = MeshManager::getRenderer<CStaticMeshRenderer>("mole_burrow.obj");
        const auto drawBurrow = [&](Vector3 point)
        {
            SRT pose{};
            pose.scale = m_chaseEnemies.front()->getSRT().scale;
            pose.rot = Vector3(0.0f, std::sin(point.x + point.z * 0.7f) * 3.0f, 0.0f);
            point.y = m_field->GetHeight2(point);
            pose.pos = point;
            Matrix4x4 world = pose.GetMatrix();
            Renderer::SetWorldMatrix(&world);
            mound->Draw();
        };
        const auto& marks = m_stageSettings.chaseRespawnPositions;
        for (const auto& mark : marks) drawBurrow(mark);
        for (const auto& start : m_stageSettings.chaseEnemies)
        {
            if (std::none_of(marks.begin(), marks.end(), [&](const Vector3& mark)
                { return mark.x == start.x && mark.z == start.z; }))
                drawBurrow(start);
        }
    }

	// モグラの手足は、影と共通の関節姿勢で描く。
	for (const auto& chaseEnemy : m_chaseEnemies)
	{
        if (!chaseEnemy->isVisible()) continue;
		ShaderManager::Get<CShader>("Shader3D")->SetGPU();
		forEachMoleDrawPose(chaseEnemy->getSRT(), chaseEnemy->walkGait(),
			[](const char* id, const SRT& pose)
			{
				Matrix4x4 world = pose.GetMatrix();
				Renderer::SetWorldMatrix(&world);
				MeshManager::getRenderer<CStaticMeshRenderer>(id)->Draw();
			});
	}

	// 通常アイテムは人型、倒した敵アイテムは敵と同じ車モデルで描画する。
	for (const auto& collectible : m_collectibleItems)
	{
		SRT collectibleSrt;
		if (!collectible || !collectible->getDrawSRT(collectibleSrt)) continue;
		Matrix4x4 collectibleWorldMtx = collectibleSrt.GetMatrix();
		Renderer::SetWorldMatrix(&collectibleWorldMtx);
		ShaderManager::Get<CShader>("Shader3D")->SetGPU();
		const char* collectibleMeshId = collectible->meshId();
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

	// 納品報酬で増えたフォロワーも、同じ黄色いアリで描画する。
	for (size_t followerIndex = 0;
		followerIndex < m_followerCars.size();
		++followerIndex)
	{
		SRT srt;
		if (!getFollowerDrawSRT(followerIndex, srt)) continue;

		// 直前の体力バー描画から3Dモデル用シェーダへ戻す。
		ShaderManager::Get<CShader>("Shader3D")->SetGPU();
		forEachInsectDrawPose(srt, m_followerCars[followerIndex]->walkGait(),
			InsectWalk::ANT_PARTS, InsectWalk::ANT_STRIDE, [](const char* id, const SRT& pose)
			{
				Matrix4x4 world = pose.GetMatrix();
				Renderer::SetWorldMatrix(&world);
				MeshManager::getRenderer<CStaticMeshRenderer>(id)->Draw();
			});
	}

	// 自陣の目印。
	drawGroundOutline(*m_field, m_stageSettings, m_playerRespawnPosition,
		player::getThrowSelectionRadius() * BASE_CIRCLE_RADIUS_MULTIPLIER,
		Color(1.0f, 1.0f, 1.0f, 0.95f));

	drawStageWalls();
    drawStagePuzzles();
    if (spotActive) PlayerDepthShadow::unbindSpot();
    ActorShadows::unbind();

	drawDebugOverlays();
	// 不透明な床・壁・キャラクターを描いた後、深度を書かずに煙を合成する。
	m_dustParticles.Draw(m_camera.GetViewMatrix());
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
		const Matrix4x4 projectionMatrix = m_camera.GetRenderProjMatrix();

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
						m_carLocalSphere),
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

        // 板置き場と感圧スイッチに、収集物の台数表示と同じフォントと投影を使う。
        // どちらも現在数／必要数を表示する。
        const auto drawPuzzleLabel = [&](Vector3 world, const std::string& value)
        {
            const DirectX::XMVECTOR projected = DirectX::XMVector3Project(
                DirectX::XMLoadFloat3(&world), 0.0f, 0.0f,
                screenWidth, screenHeight, 0.0f, 1.0f,
                projectionMatrix, viewMatrix, worldMatrix);
            Vector3 screen;
            DirectX::XMStoreFloat3(&screen, projected);
            if (screen.z < 0.0f || screen.z > 1.0f ||
                screen.x < -100.0f || screen.x > screenWidth + 100.0f ||
                screen.y < -50.0f || screen.y > screenHeight + 50.0f) return;
            m_collectibleTextRenderer->DrawString(value,
                D2D1::RectF(screen.x - 70.0f, screen.y - 18.0f,
                    screen.x + 70.0f, screen.y + 30.0f),
                D2D1_DRAW_TEXT_OPTIONS_NONE, true);
        };
        for (size_t i = 0; i < m_stageSettings.bridgePuzzles.size(); ++i)
        {
            const auto& bridge = m_stageSettings.bridgePuzzles[i];
            const int total = static_cast<int>(bridge.bridgeTiles.size()) * 4;
            if (m_bridgeDeliveredBoards[i] >= total) continue;
            Vector3 position = bridge.boardPilePosition;
            position.y += std::max(3.0f,
                (total - m_bridgeDeliveredBoards[i] - m_bridgeReservedBoards[i]) * 1.5f) + 14.0f;
            drawPuzzleLabel(position, std::to_string(m_bridgeDeliveredBoards[i]) +
                "/" + std::to_string(total));
        }
        for (size_t i = 0; i < m_stageSettings.pressureGates.size(); ++i)
        {
            const auto& plate = m_stageSettings.pressureGates[i];
            Vector3 position = plate.switchPosition;
            position.y += 35.0f;
            drawPuzzleLabel(position,
                std::to_string(std::min(m_pressureGateCounts[i], plate.requiredFollowers)) +
                "/" + std::to_string(plate.requiredFollowers));
        }
	}
	drawChaseLandingWarnings();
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

void WallScene::drawChaseLandingWarnings()
{
    const float screenWidth = static_cast<float>(Application::GetWidth());
    const float screenHeight = static_cast<float>(Application::GetHeight());
    const Matrix4x4 view = m_camera.GetViewMatrix();
    const Matrix4x4 projection = m_camera.GetRenderProjMatrix();
    for (const auto& chase : m_chaseEnemies)
    {
        if (!chase->isLandingWarningVisible()) continue;
        Vector3 position = chase->getLandingWarningPosition();
        position.y = stageAimSurfaceHeight(m_stageSettings, position, m_field->GetHeight2(position));
        const auto body = transformBSphere(m_carLocalSphere, chase->getSRT());
        const float radius = body.radius + m_carLocalSphere.radius * FollowerCar::getSettings().followerScale;
        drawGroundOutline(*m_field, m_stageSettings, position, radius,
            Color(1.0f, 0.05f, 0.05f, 1.0f), 48, 6.0f, 2.0f);

        if (!m_chaseWarningTextRenderer) continue;
        position.y += 8.0f;
        const auto projected = DirectX::XMVector3Project(
            DirectX::XMLoadFloat3(&position), 0.0f, 0.0f, screenWidth, screenHeight,
            0.0f, 1.0f, projection, view, Matrix4x4::Identity);
        Vector3 screen;
        DirectX::XMStoreFloat3(&screen, projected);
        if (screen.z < 0.0f || screen.z > 1.0f) continue;
        m_chaseWarningTextRenderer->DrawString("!",
            D2D1::RectF(screen.x - 40.0f, screen.y - 44.0f, screen.x + 40.0f, screen.y + 44.0f),
            D2D1_DRAW_TEXT_OPTIONS_NONE, true);
    }
}

void WallScene::drawDebugOverlays()
{
	const Vector3 playerPosition = m_player->getPos();
	const float throwRadius = player::getThrowSelectionRadius();
	if (m_debugOverlays.playerCollision)
	{
		const auto capsule = getPlayerCollisionCapsule(playerPosition, m_playerCollisionScale);
		const Vector3 center = (capsule.startpoint + capsule.endpoint) * 0.5f;
		const bool touchingWall = std::any_of(m_playerWallCollisionStates.begin(), m_playerWallCollisionStates.end(),
			[](uint8_t state) { return state != 0; });
		const Color color = touchingWall ? Color(1.0f, 0.25f, 0.25f, 0.5f)
			: Color(0.25f, 0.9f, 1.0f, 0.5f);
		CapsuleDrawerDraw(capsule.radius, capsule.endpoint.y - capsule.startpoint.y, color,
			center.x, center.y, center.z);
	}
	if (m_debugOverlays.throwRange)
		drawGroundOutline(*m_field, m_stageSettings, playerPosition, throwRadius, Color(1.0f, 0.0f, 0.0f, 0.9f));
	const bool showRecall = m_debugOverlays.recallRange && m_isRecallAiming;
	if (m_debugOverlays.throwAim || showRecall)
	{
		const auto& throwSettings = player::getThrowSettings();
		// 振りかぶり中は、左クリックを離した時点の照準を表示する。
		const Vector3 aimMarker = showRecall ? m_recallAimPosition :
			(m_throwingFollowerIndex >= 0 ? m_committedThrowAim : m_throwAimPosition);
		const float radius = showRecall ? m_longRecallRadius :
			std::max(throwSettings.guideMarkerRadius, 0.0f);
		const auto ground = [&](const Vector3& point)
		{
			return stageAimSurfaceHeight(m_stageSettings, point, m_field->GetHeight2(point));
		};
		if (m_debugOverlays.throwAim)
		{
			// 線は円周で止め、広がる円の内側へ突き抜けないようにする。
			const Vector3 offset = aimMarker - playerPosition;
			const float distance = std::sqrt(offset.x * offset.x + offset.z * offset.z);
			const Vector3 lineEnd = playerPosition + offset *
				(distance > 0.001f ? std::max(distance - radius, 0.0f) / distance : 0.0f);
			m_groundAimGuide.DrawLine(playerPosition, lineEnd, throwSettings.guideLineColor,
				static_cast<float>(throwSettings.guideLineWidth), ground, throwSettings.guideHeightOffset);
		}
		m_groundAimGuide.DrawRing(aimMarker, radius, throwSettings.guideMarkerColor,
			ground, throwSettings.guideHeightOffset);
	}

	for (size_t i = 0; i < m_followerCars.size(); ++i)
	{
		if (!m_debugOverlays.followers.forIndex(i).collision || !m_followerCars[i] ||
			m_followerCarStates[i].isLaunchingReward()) continue;
		const Color color = m_followerCars[i]->isWallHit() ? Color(1, 0, 0, 0.5f) : Color(1, 1, 1, 0.5f);
		drawCollisionSphere(transformBSphere(m_carLocalSphere, getFollowerContactSRT(i)), color);
	}

	const auto drawEnemyOverlays = [&](const enemy& target, const DebugObjectOverlays& overlays, const Color& attackColor)
	{
		if (!overlays.collision && !overlays.vision && !overlays.attack) return;
		const auto sphere = transformBSphere(m_carLocalSphere, target.getSRT());
		if (overlays.collision) drawCollisionSphere(sphere, Color(0.25f, 0.9f, 1.0f, 0.5f));
		const auto& settings = target.settings();
		if (overlays.vision)
		{
			const float halfAngle = EnemyNavigation::VISION_HALF_ANGLE;
			const float frontAngle = -PI * 0.5f - target.getSRT().rot.y;
			drawGroundOutline(*m_field, m_stageSettings, sphere.center, target.visionRange(), settings.visionColor,
				settings.visionSegments, settings.visionLineWidth, settings.visionHeightOffset,
				frontAngle - halfAngle, 2.0f * halfAngle);
		}
		if (overlays.attack)
			drawGroundOutline(*m_field, m_stageSettings, sphere.center, target.attackSettings().range, attackColor,
				settings.visionSegments, settings.visionLineWidth, settings.visionHeightOffset);
	};
	for (size_t i = 0; i < m_enemies.size(); ++i)
	{
		if (!m_enemies[i] || m_bossEnemyHealth[i] <= 0.0f) continue;
		drawEnemyOverlays(*m_enemies[i], m_debugOverlays.enemies.forIndex(i), Color(1.0f, 0.1f, 0.1f, 0.9f));
	}
	for (size_t i = 0; i < m_chaseEnemies.size(); ++i)
	{
		if (!m_chaseEnemies[i] || !m_chaseEnemies[i]->canTouchFollowers()) continue;
		drawEnemyOverlays(*m_chaseEnemies[i], m_debugOverlays.chases.forIndex(i), Color(0.1f, 0.4f, 1.0f, 0.9f));
	}

	for (size_t i = 0; i < m_collectibleItems.size(); ++i)
	{
		const auto& overlays = m_debugOverlays.collectibles.forIndex(i);
		if (!overlays.collision && !overlays.connection) continue;
		const auto& item = m_collectibleItems[i];
		if (!item || item->isDelivered() || item->isTransportLocked()) continue;
		const auto pose = item->getSRT();
		if (overlays.collision)
			drawCollisionSphere(transformBSphere(getCollectibleLocalSphere(*item, m_localbscollectible, m_carLocalSphere),
				pose), Color(1.0f, 0.9f, 0.0f, 0.5f));
		if (overlays.connection && item->isAcceptingFollowers())
			drawGroundOutline(*m_field, m_stageSettings, pose.pos,
				item->treasure() ? item->treasure()->connectionRadius :
					m_carLocalSphere.radius * CollectibleItem::getSettings().connectionRadiusMultiplier,
				Color(1.0f, 0.9f, 0.0f, 0.95f));
	}

	const Color connectionColor(1.0f, 0.9f, 0.0f, 0.25f);
	for (int slot = 0; slot < BREAKABLE_WALL_COUNT; ++slot)
	{
		if (!m_debugOverlays.breakableWalls.forIndex(slot).connection || m_breakableWallHealth[slot] <= 0.0f) continue;
		const int index = BREAKABLE_WALL_FIRST_INDEX + slot;
		const auto& target = m_walls[index];
		if (!isActiveWall(target.get())) continue;
		const auto wall = makeWallData(*target, index, m_stageSettings);
		const auto footprint = wallFootprint(wall);
		for (const float side : { -1.0f, 1.0f })
		{
			const auto center = TransportNavigation::toWorld({ 0.0f, side * wall.depth * 0.75f }, footprint);
			WallData range = wall;
			range.pos = Vector3(center.x, wall.pos.y, center.z);
			range.depth = wall.depth * 0.5f;
			drawSolidWall(range, connectionColor);
		}
		WallData top = wall;
		top.pos.y = wallTopY(wall.pos.y, wall.height) + WALL_TOP_CONNECTION_HEIGHT * 0.5f;
		top.height = WALL_TOP_CONNECTION_HEIGHT;
		drawSolidWall(top, connectionColor);
	}
}

void WallScene::drawStageExitConfirmation()
{
	if (!m_exitConfirmationTextRenderer) return;
	const float width = static_cast<float>(Application::GetWidth());
	const float height = static_cast<float>(Application::GetHeight());
	m_exitConfirmationTextRenderer->DrawFadedOverlay("", D2D1::RectF(0, 0, width, height), 0.0f, 0.65f);
	const std::string text = "地下" + std::to_string(m_stageNumber + 1) +
		"階へ進みますか？";
	m_exitConfirmationTextRenderer->DrawString(text,
		D2D1::RectF(0.0f, height * 0.25f, width, height * 0.42f),
		D2D1_DRAW_TEXT_OPTIONS_NONE, true);
	for (bool proceed : {true, false})
	{
		const auto rect = getExitConfirmationButtonRect(width, height, proceed);
		const std::string label = proceed ? "進む" : "戻る";
		m_exitConfirmationTextRenderer->DrawString(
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

int WallScene::updateFollowerThrow(uint64_t deltatime, float distanceMoved,
	const std::vector<WallData>& walldatas, bool isGameplayMouseInput, bool leftPressed, bool leftReleased)
{
	const SRT currentPlayerSrt = m_player->getSRT();
	const Vector3 currentPlayerPosition = currentPlayerSrt.pos;
	const auto& throwSettings = player::getThrowSettings();
	const auto& followerSettings = FollowerCar::getSettings();
	const float launchRadius = m_carLocalSphere.radius;
	const float defaultLaunchHeight = launchRadius * throwSettings.launchHeightRadiusMultiplier;
	if (m_throwingFollowerIndex >= 0 && !canThrowFollower(m_throwingFollowerIndex))
	{
		m_throwingFollowerIndex = -1;
		m_playerModel.cancelThrow();
	}
	const bool throwRequested = m_isAimingThrow && isGameplayMouseInput &&
		leftReleased &&
		canThrowFollower(m_aimedFollowerIndex);
	if (throwRequested)
	{
		m_requestedThrowAim = m_throwAimPosition;
		m_hasQueuedThrow = true;
	}
	if (m_isAimingThrow && !leftPressed)
	{
		m_isAimingThrow = false;
		if (!m_hasQueuedThrow) m_aimedFollowerIndex = -1;
	}
	// 連続クリックでは、次の1台を振りかぶりが終わるまで待たせる。
	if (m_hasQueuedThrow && !canThrowFollower(m_aimedFollowerIndex))
	{
		m_hasQueuedThrow = false;
		m_aimedFollowerIndex = -1;
	}
	const bool canStartThrow = m_hasQueuedThrow && m_throwingFollowerIndex < 0;
	if (canStartThrow)
	{
		m_throwingFollowerIndex = std::exchange(m_aimedFollowerIndex, -1);
		m_committedThrowAim = m_requestedThrowAim;
		m_isAimingThrow = false;
		m_hasQueuedThrow = false;
		m_playerModel.beginThrow();
	}
	const Vector3 throwAimOffset = m_committedThrowAim - currentPlayerPosition;
	const float throwAimDistance = lengthXZ(throwAimOffset);
	const float throwYaw = throwAimDistance > 0.0001f
		? std::atan2(-throwAimOffset.x, -throwAimOffset.z) : currentPlayerSrt.rot.y;
	// 開始フレームでは時計を進めない。足の動きは実際の移動量に合わせる。
	const bool releaseFollower = m_playerModel.update(canStartThrow ? 0 : deltatime,
		distanceMoved, throwYaw);
	const bool hasHeldFollowerPose = m_throwingFollowerIndex >= 0 && m_playerModel.hasThrowMotion();
	if (hasHeldFollowerPose)
		m_heldFollowerPosition = resolveThrowLaunchPosition(walldatas, m_carLocalSphere, currentPlayerPosition,
			getHeldFollowerPosition(), followerSettings.followerScale);
	int releasedFollowerIndex = -1;
	if (releaseFollower && m_throwingFollowerIndex >= 0)
	{
		releasedFollowerIndex = std::exchange(m_throwingFollowerIndex, -1);
		const size_t followerIndex = static_cast<size_t>(releasedFollowerIndex);
		auto& follower = *m_followerCars[followerIndex];
		auto& state = m_followerCarStates[followerIndex];
		SRT thrownCarSrt = follower.getSRT();
		// 手が壁に入ったときも、表示していた位置からそのまま発射する。
		thrownCarSrt.pos = m_heldFollowerPosition;
		if (!hasHeldFollowerPose)
		{
			const Vector3 releasePosition = currentPlayerPosition + Vector3(0.0f, defaultLaunchHeight, 0.0f) +
				normalizeXZ(throwAimOffset) * std::min(throwAimDistance,
					launchRadius * throwSettings.launchOffsetRadiusMultiplier);
			thrownCarSrt.pos = resolveThrowLaunchPosition(walldatas, m_carLocalSphere, currentPlayerPosition,
				releasePosition, followerSettings.followerScale);
		}
		const Vector3 flightOffset = m_committedThrowAim - thrownCarSrt.pos;
		// 近すぎる照準では手から離した車をプレイヤー側へ逆向きに飛ばさない。
		const bool aimInFrontOfHand = flightOffset.x * throwAimOffset.x + flightOffset.z * throwAimOffset.z > 0.0f;
		const float flightDistance = aimInFrontOfHand ? lengthXZ(flightOffset) : 0.0f;
		const Vector3 flightDirection = normalizeXZ(flightOffset);
		// 手の高さで滞空時間が変わるので、水平初速を調整して照準に合わせる。
		const float maximumFlightDistance = calculateMaximumThrowDistance(
			throwSettings.throwHorizontalSpeed, throwSettings.throwVerticalSpeed,
			throwSettings.throwGravity, -flightOffset.y);
		const float distanceRate = maximumFlightDistance > 0.0001f
			? std::clamp(flightDistance / maximumFlightDistance, 0.0f, 1.0f) : 0.0f;

		state.isThrown = true;
		state.hasDamagedBossThisThrow.assign(m_enemies.size(), false);
		state.hasDamagedBreakableWallThisThrow.fill(false);
		state.throwTime = 0.0f;
		state.throwVelocity = flightDirection * (throwSettings.throwHorizontalSpeed * distanceRate);
		state.throwVelocity.y = throwSettings.throwVerticalSpeed;
		m_followerAvoidSides[followerIndex] = 0;
		thrownCarSrt.rot = Vector3(0.0f, flightDistance > 0.0001f
			? std::atan2(-flightDirection.x, -flightDirection.z) : throwYaw, 0.0f);
		follower.setSRT(thrownCarSrt);
		follower.setMove(state.throwVelocity);
	}
	return releasedFollowerIndex;
}

bool WallScene::canThrowFollower(int followerIndex) const
{
	if (followerIndex < 0 || static_cast<size_t>(followerIndex) >= m_followerCars.size() ||
		!m_followerCars[followerIndex]) return false;
	const auto& state = m_followerCarStates[followerIndex];
	return !state.isFleeing && !state.isThrown && !state.isWaitingForRecall && !state.isLaunchingReward() &&
        state.carryingBoardPuzzleIndex < 0 && state.returningBoardPuzzleIndex < 0 &&
        state.attachedPressureGateIndex < 0 &&
		state.attachedCollectibleIndex < 0 && state.attachedEnemyIndex < 0 && state.attachedBreakableWallSlot < 0;
}

void WallScene::disbandFollowers(float recallRadius)
{
	using DisbandRecall = FollowerCarState::DisbandRecall;
	// 照準と次の投擲予約を取り消す。すでに手に持った車は投擲を最後まで続ける。
	m_isAimingThrow = false;
	m_aimedFollowerIndex = -1;
	m_hasQueuedThrow = false;
	const Vector3 playerPosition = m_player->getSRT().pos;
	const float recallRadiusSquared = recallRadius * recallRadius;
	for (size_t i = 0; i < m_followerCars.size(); ++i)
	{
		const int followerIndex = static_cast<int>(i);
		if (followerIndex == m_throwingFollowerIndex || !canThrowFollower(followerIndex)) continue;
		releaseCombatFollower(i, true);
		const Vector3 offset = m_followerCars[i]->getSRT().pos - playerPosition;
		const float distanceSquared = offset.x * offset.x + offset.z * offset.z;
		m_followerCarStates[i].disbandRecall = distanceSquared <= recallRadiusSquared
			? DisbandRecall::BlockedUntilOutside : DisbandRecall::Ready;
		m_followerCars[i]->setWallHit(false);
	}
}

std::vector<WallData> WallScene::getActiveWalls() const
{
	std::vector<WallData> walls;
	walls.reserve(WALLNUM);
	for (int i = 0; i < WALLNUM; ++i)
	{
		const int slot = getBreakableWallSlot(i);
		const auto& target = m_walls[i];
		if (!isActiveWall(target.get()) || (slot >= 0 && m_breakableWallHealth[slot] <= 0.0f)) continue;
		walls.push_back(makeWallData(*target, i, m_stageSettings));
	}
	return walls;
}

void WallScene::attachWaitingFollowersToCombatTargets(std::vector<WallData>& walls,
	const std::vector<TransportNavigation::Wall>& navigationWalls)
{
	using TransportNavigation::Point;
	for (size_t i = 0; i < m_followerCars.size(); ++i)
	{
		auto& follower = m_followerCars[i];
		auto& state = m_followerCarStates[i];
		if (!follower || !state.isWaitingForRecall || state.isThrown || state.isLaunchingReward()) continue;

		const SRT followerSrt = follower->getSRT();
		const auto followerSphere = transformBSphere(m_carLocalSphere, followerSrt);
		const Point start{ followerSphere.center.x, followerSphere.center.z };
		float closestGap = (std::numeric_limits<float>::max)();
		int wallSlot = -1;
		int enemyIndex = -1;
		bool onTop = false;
		SRT connectionPose = followerSrt;
		const auto considerTarget = [&](int wall, int enemy, float gap, Vector3 center, Vector3 facing)
		{
			SRT pose = followerSrt;
			pose.rot = Vector3(0.0f, std::atan2(-facing.x, -facing.z), 0.0f);
			const auto turnedSphere = transformBSphere(m_carLocalSphere, pose);
			pose.pos.x += center.x - turnedSphere.center.x;
			pose.pos.z += center.z - turnedSphere.center.z;
			if (m_stageFloor.isRestricted({ pose.pos.x, pose.pos.z })) return;
			connectionPose = pose;
			closestGap = gap;
			wallSlot = wall;
			enemyIndex = enemy;
		};

		for (const auto& target : walls)
		{
			if (target.breakableSlot < 0 || m_breakableWallHealth[target.breakableSlot] <= 0.0f) continue;
			if (isInWallTopConnectionRange(target, followerSrt.pos))
			{
				wallSlot = target.breakableSlot;
				onTop = true;
				connectionPose = followerSrt;
				break;
			}
			if (!isInWallSideConnectionRange(target, followerSrt.pos)) continue;

			const auto footprint = wallFootprint(target);
			const Point local = TransportNavigation::toLocal({ followerSrt.pos.x, followerSrt.pos.z }, footprint);
			const Point contact = TransportNavigation::toWorld({ local.x, 0.0f }, footprint);
			const Vector3 towardWall(contact.x - start.x, 0.0f, contact.z - start.z);
			const float gap = std::max(lengthXZ(towardWall) - target.depth * 0.5f - followerSphere.radius, 0.0f);
			if (gap > closestGap) continue;

			WallCollision hit{};
			Vector3 resolvedMove{};
			if (calculateSweptWallMove(walls, followerSphere.radius, followerSphere.center,
				towardWall, resolvedMove, hit, followerSrt.pos.y) && hit.walldata.breakableSlot == target.breakableSlot)
			{
				considerTarget(target.breakableSlot, -1, gap, followerSphere.center + resolvedMove, towardWall);
			}
		}

		if (state.wasDisbanded() && !onTop)
		{
			for (size_t index = 0; index < m_enemies.size(); ++index)
			{
				const auto& target = m_enemies[index];
				if (!target || m_bossEnemyHealth[index] <= 0.0f || target->isAirborne()) continue;

				const auto sphere = transformBSphere(m_carLocalSphere, target->getSRT());
				const Vector3 separation = followerSphere.center - sphere.center;
				const float contactDistance = sphere.radius + followerSphere.radius;
				const float gap = std::max(lengthXZ(separation) - contactDistance, 0.0f);
				if (gap > m_carLocalSphere.radius || gap > closestGap) continue;
				const Vector3 outward = lengthXZ(separation) > 0.0001f
					? normalizeXZ(separation) : Vector3(1, 0, 0);
				const Vector3 center = sphere.center + outward * (contactDistance + 0.5f);
				if (!TransportNavigation::isClear(start, { sphere.center.x, sphere.center.z }, 0.0f, navigationWalls) ||
					!TransportNavigation::isClear(start, { center.x, center.z }, followerSphere.radius, navigationWalls)) continue;

				considerTarget(-1, static_cast<int>(index), gap, center, outward * -1.0f);
			}
		}

		if (wallSlot >= 0)
		{
			attachFollowerToBreakableWall(i, wallSlot, connectionPose, onTop);
			continue;
		}
		if (enemyIndex < 0) continue;
		state.isWaitingForRecall = false;
		state.attachedEnemyIndex = enemyIndex;
		state.attackElapsedMicroseconds = 0;
		connectionPose.pos.y = m_field->GetHeight2(connectionPose.pos);
		state.combatAttachmentOffset = connectionPose.pos - m_enemies[enemyIndex]->getSRT().pos;
		follower->setSRT(connectionPose);
		follower->stopMove();
		follower->setWallHit(false);
	}
}

void WallScene::attachFollowerToBreakableWall(size_t followerIndex, int wallSlot, SRT pose, bool onTop)
{
	auto& state = m_followerCarStates[followerIndex];
	state.isThrown = false;
	state.isWaitingForRecall = false;
	state.attachedBreakableWallSlot = wallSlot;
	state.attachedOnWallTop = onTop;
	state.attackElapsedMicroseconds = 0;
	state.throwVelocity = Vector3(0, 0, 0);
	state.throwTime = 0.0f;
	m_followerAvoidSides[followerIndex] = 0;

	const auto& target = m_walls[BREAKABLE_WALL_FIRST_INDEX + wallSlot];
	pose.pos.y = onTop ? wallTopY(target->getSRT().pos.y, target->getheight())
		: m_field->GetHeight2(pose.pos);
	pose.rot.x = pose.rot.z = 0.0f;
	auto& follower = m_followerCars[followerIndex];
	follower->setSRT(pose);
	follower->stopMove();
	follower->setWallHit(false);
}

Vector3 WallScene::getHeldFollowerPosition() const
{
	const SRT playerSrt = m_player->getSRT();
	Vector3 position = m_playerModel.rightHandPosition(playerSrt, m_playerModelScale);
	// 車体を右手の少し上に載せる。
	position.y += m_carLocalSphere.center.y * FollowerCar::getSettings().followerScale;
	return position;
}

SRT WallScene::getFollowerContactSRT(size_t followerIndex) const
{
	SRT pose = m_followerCars[followerIndex]->getSRT();
	if (static_cast<int>(followerIndex) == m_throwingFollowerIndex)
	{
		pose.pos = m_heldFollowerPosition;
		const Vector3 aim = m_committedThrowAim - pose.pos;
		pose.rot = Vector3(0.0f, std::atan2(-aim.x, -aim.z), 0.0f);
	}
	return pose;
}

bool WallScene::getFollowerDrawSRT(size_t followerIndex, SRT& pose) const
{
	if (!m_followerCars[followerIndex]) return false;
	const auto remaining = m_followerCarStates[followerIndex].rewardLaunchRemainingMicroseconds;
	if (remaining > REWARD_LAUNCH_DURATION_MICROSECONDS) return false;
	pose = getFollowerContactSRT(followerIndex);
	if (remaining == 0) return true;

	const float t = 1.0f - static_cast<float>(remaining) / REWARD_LAUNCH_DURATION_MICROSECONDS;
	const float outward = 1.0f - (1.0f - t) * (1.0f - t);
	const Vector3 offset = pose.pos - m_playerRespawnPosition;
	pose.pos = m_playerRespawnPosition + offset * outward;
	pose.pos.y += 13.0f * 4.0f * t * (1.0f - t);
	pose.scale = pose.scale * (0.65f + 0.35f * t);
	return true;
}

void WallScene::updateInsectAnimations(uint64_t deltaMicroseconds)
{
	for (size_t i = 0; i < m_followerCars.size(); ++i)
	{
		if (!m_followerCars[i]) continue;
		const auto& state = m_followerCarStates[i];
		const SRT pose = m_followerCars[i]->getSRT();
		const bool grounded = !state.isThrown && !state.isLaunchingReward() &&
			static_cast<int>(i) != m_throwingFollowerIndex && state.attachedEnemyIndex < 0 &&
			state.attachedBreakableWallSlot < 0 &&
			std::abs(pose.pos.y - getFollowerSupportHeight(pose.pos)) < 0.5f;
		m_followerCars[i]->walkGait().observe(deltaMicroseconds, pose.pos.x, pose.pos.z,
			pose.rot.y, pose.scale.x, grounded);
	}
	for (size_t i = 0; i < m_enemies.size(); ++i)
	{
		if (!m_enemies[i]) continue;
		const auto id = std::string_view(m_enemies[i]->meshId());
		if (id != "normal_beetle.obj" && id != "breath_frog.obj" && id != "wander_locust.obj") continue;
		const SRT pose = m_enemies[i]->getSRT();
		m_enemies[i]->insectGait().observe(deltaMicroseconds, pose.pos.x, pose.pos.z,
			pose.rot.y, pose.scale.x, m_bossEnemyHealth[i] > 0 && !m_enemies[i]->isAirborne(),
			id == "wander_locust.obj" ? InsectWalk::LOCUST_STRIDE :
			id == "breath_frog.obj" ? FrogWalk::STRIDE : InsectWalk::BEETLE_STRIDE);
	}
}

void WallScene::startFollowerEscape(size_t followerIndex)
{
    if (followerIndex >= m_followerCars.size() || !m_followerCars[followerIndex]) return;
    auto& state = m_followerCarStates[followerIndex];
    if (state.isFleeing) return; // 再被水で消滅を延期しない。
    if (state.carryingBoardPuzzleIndex >= 0)
    {
        const size_t puzzle = static_cast<size_t>(state.carryingBoardPuzzleIndex);
        if (puzzle < m_bridgeReservedBoards.size() && m_bridgeReservedBoards[puzzle] > 0)
            --m_bridgeReservedBoards[puzzle];
        state.carryingBoardPuzzleIndex = -1;
        if (followerIndex < m_boardRoutes.size()) m_boardRoutes[followerIndex].reset();
    }
    state.returningBoardPuzzleIndex = -1;
    if (followerIndex < m_boardRoutes.size()) m_boardRoutes[followerIndex].reset();
    if (static_cast<int>(followerIndex) == m_throwingFollowerIndex)
        m_followerCars[followerIndex]->setSRT(getFollowerContactSRT(followerIndex));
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
	auto& follower = m_followerCars[followerIndex];
	SRT srt = follower->getSRT();
	if (state.attachedEnemyIndex >= 0 && static_cast<size_t>(state.attachedEnemyIndex) < m_enemies.size())
	{
		const auto& target = m_enemies[state.attachedEnemyIndex];
		if (target && target->isAirborne())
			srt.pos = target->safeGroundPosition();
	}
	const int wallSlot = state.attachedBreakableWallSlot;
	if (state.attachedOnWallTop && wallSlot >= 0 && m_breakableWallHealth[wallSlot] > 0.0f)
	{
		// まだ壁が残っているときは、呼び戻した車を壁の中へ下ろさない。
		const int index = BREAKABLE_WALL_FIRST_INDEX + wallSlot;
		const auto wall = wallFootprint(makeWallData(*m_walls[index], index, m_stageSettings));
		const auto walls = getActiveWalls();
		const auto local = TransportNavigation::toLocal({ srt.pos.x, srt.pos.z }, wall);
		const auto playerPosition = m_player->getSRT().pos;
		const auto playerLocal = TransportNavigation::toLocal({ playerPosition.x, playerPosition.z }, wall);
		const float playerSide = playerLocal.z < 0.0f ? -1.0f : 1.0f;
		const float radius = (m_carLocalSphere.radius + lengthXZ(m_carLocalSphere.center)) * srt.scale.x;
		const float offset = wall.depth * 0.5f + radius + 0.5f;
		for (const float side : { playerSide, -playerSide })
		{
			const auto point = TransportNavigation::toWorld({ local.x, side * offset }, wall);
			Vector3 position(point.x, 0.0f, point.z);
			position.y = m_field->GetHeight2(position);
			if (m_stageFloor.isRestricted(point) || hasWallCollisionExact(walls, radius, position)) continue;
			srt.pos = position;
			break;
		}
		srt.pos.y = m_field->GetHeight2(srt.pos);
		const Vector3 corrected = srt.pos + calculateWallDepenetrationMove(walls, radius, srt.pos);
		if (!m_stageFloor.isRestricted({ corrected.x, corrected.z })) srt.pos = corrected;
	}
	state.attachedEnemyIndex = -1;
	state.attachedBreakableWallSlot = -1;
    state.attachedPressureGateIndex = -1;
	state.attachedOnWallTop = false;
	state.attackElapsedMicroseconds = 0;
	state.combatAttachmentOffset = Vector3(0, 0, 0);
	state.isThrown = false;
	state.isWaitingForRecall = waitingForRecall;
	if (!waitingForRecall) state.disbandRecall = FollowerCarState::DisbandRecall::None;
	state.throwVelocity = Vector3(0, 0, 0);
	state.throwTime = 0.0f;
	m_followerAvoidSides[followerIndex] = 0;
	srt.pos.y = raisedStageSurfaceHeight(m_stageSettings, srt.pos, getFollowerSupportHeight(srt.pos));
	srt.rot.x = srt.rot.z = 0.0f;
	follower->setSRT(srt);
	follower->stopMove();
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
            const auto defeatSphere = transformBSphere(m_carLocalSphere, m_enemies[bossIndex]->getSRT());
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
	auto& wall = *m_walls[BREAKABLE_WALL_FIRST_INDEX + wallSlot];
	const float previousHeight = wall.getheight();
	updateBreakableWallHeight(wall, m_breakableWallHealth[wallSlot], m_stageSettings.breakableWalls[wallSlot]);
	const bool destroyed = m_breakableWallHealth[wallSlot] <= 0.0f;
	if (!destroyed && wall.getheight() == previousHeight) return;
	for (size_t i = 0; i < m_followerCars.size(); ++i)
	{
		const auto& state = m_followerCarStates[i];
		if (!m_followerCars[i] || state.attachedBreakableWallSlot != static_cast<int>(wallSlot)) continue;
		if (destroyed)
		{
			releaseCombatFollower(i, true);
		}
		else if (state.attachedOnWallTop)
		{
			auto pose = m_followerCars[i]->getSRT();
			pose.pos.y = wallTopY(wall.getSRT().pos.y, wall.getheight());
			m_followerCars[i]->setSRT(pose);
		}
	}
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
		const auto followerSphere = transformBSphere(m_carLocalSphere, m_followerCars[i]->getSRT());
		const Vector3 targetPosition = validEnemy ? m_enemies[targetEnemy]->getSRT().pos :
		    m_walls[BREAKABLE_WALL_FIRST_INDEX + targetWall]->getSRT().pos;
		Vector3 outward = followerSphere.center - targetPosition;
		outward.y = 0.0f;
		const float length = std::sqrt(outward.x * outward.x + outward.z * outward.z);
		outward = length > 0.0001f ? outward * (1.0f / length) : Vector3(1, 0, 0);
		Vector3 sparkPosition = followerSphere.center - outward * followerSphere.radius;
		sparkPosition.y += followerSphere.radius * 0.25f;
		if (state.attachedOnWallTop)
		{
			sparkPosition = m_followerCars[i]->getSRT().pos;
			outward = Vector3(0, 1, 0);
		}
		m_collisionParticles.EmitAttachedAttack(sparkPosition, outward, attackHits);
		if (validEnemy) damageEnemy(static_cast<size_t>(targetEnemy), damage);
		else damageBreakableWall(static_cast<size_t>(targetWall), damage);
	}
}

void WallScene::removeFollower(size_t followerIndex)
{
	if (followerIndex >= m_followerCars.size() || !m_followerCars[followerIndex]) return;
    const int cargoPuzzle = m_followerCarStates[followerIndex].carryingBoardPuzzleIndex;
    if (cargoPuzzle >= 0 && static_cast<size_t>(cargoPuzzle) < m_bridgeReservedBoards.size() &&
        m_bridgeReservedBoards[cargoPuzzle] > 0) --m_bridgeReservedBoards[cargoPuzzle];
    if (followerIndex < m_boardRoutes.size()) m_boardRoutes[followerIndex].reset();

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

bool WallScene::removeFollowerOnBlackFloor(size_t followerIndex, const Vector3& position)
{
	if (!m_stageFloor.isRestricted({ position.x, position.z })) return false;
    // 空中で奈落を横切っただけでは、投げた車を消さない。
    // 車体が床のない場所の高さまで落ちた時点で消す。
    if (position.y > m_field->GetHeight2(position) + 0.05f) return false;
	removeFollower(followerIndex);
	return true;
}

void WallScene::removeFollowersOnBlackFloor()
{
	for (size_t i = 0; i < m_followerCars.size(); ++i)
		if (m_followerCars[i]) removeFollowerOnBlackFloor(i, getFollowerContactSRT(i).pos);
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
		const auto chaseSphere = transformBSphere(m_carLocalSphere, chaseEnemy->getSRT());
		if (ChaseEnemy::touchesFollower(before, after, chaseSphere, walls))
		{
			removeFollower(followerIndex);
			return true;
		}
	}
	return false;
}

void WallScene::updatePlayerContactDamage(
    const GM31::GE::Collision::BoundingCapsule& beforePlayer,
    const std::vector<TransportNavigation::Wall>& walls)
{
    if (!m_player || m_player->isDead()) return;
    const auto playerCapsule = getPlayerCollisionCapsule(m_player->getSRT().pos, m_playerCollisionScale);
    int damage = 0;
    // 同じフレームで複数体に触れた場合、最大のダメージを1回だけ受ける。
    const auto checkContact = [&](const enemy& target)
    {
        if (target.isAirborne()) return;
        const auto enemySphere = transformBSphere(m_carLocalSphere, target.getSRT());
        if (touchesPlayerCapsule(beforePlayer, playerCapsule, enemySphere, walls))
            damage = std::max(damage, target.contactDamage());
    };
    for (size_t i = 0; i < m_enemies.size(); ++i)
        if (m_enemies[i] && m_bossEnemyHealth[i] > 0) checkContact(*m_enemies[i]);
    for (const auto& chase : m_chaseEnemies)
        if (chase && chase->canTouchFollowers()) checkContact(*chase);
    // 無敵時間などでダメージが無効になった接触では揺らさない。
    if (m_player->takeContactDamage(damage)) m_camera.StartDamageShake();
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
		"アリ: " + std::to_string(getLivingFollowerCount()),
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
            "アリ: " + std::to_string(getLivingFollowerCount()), width - settings.left * 2.0f,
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
	const auto [delivered, total] = treasureProgress();
	m_collectionProgressTextRenderer->DrawString(
		"地下" + std::to_string(m_stageNumber) + "階  " +
			"お宝 " + std::to_string(delivered) + "/" +
			std::to_string(total) +
			(total > 0 && delivered == total ? "    青いサークルに向かう" : ""),
		D2D1::RectF(settings.left, settings.top,
			static_cast<float>(Application::GetWidth()) - settings.left,
			static_cast<float>(Application::GetHeight()) - settings.top),
		D2D1_DRAW_TEXT_OPTIONS_NONE, true);
}

void WallScene::init()
{
	m_groundAimGuide.Init();
	m_dustParticles.Init();
	// 収集アイテムの必要台数を頭上へ表示するためのフォントを初期化する。
	FontData collectibleFont;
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

    FontData warningFont = collectibleFont;
    warningFont.fontSize = 64.0f;
    warningFont.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
    warningFont.Color = D2D1::ColorF(D2D1::ColorF::Red);
    m_chaseWarningTextRenderer = std::make_unique<DirectWrite>(warningFont);
    if (FAILED(m_chaseWarningTextRenderer->Init(Renderer::GetSwapChain())))
        m_chaseWarningTextRenderer.reset();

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

	FontData overlayFont = collectibleFont;
	overlayFont.fontSize = 48.0f;
	m_exitConfirmationTextRenderer = std::make_unique<DirectWrite>(overlayFont);
	if (FAILED(m_exitConfirmationTextRenderer->Init(Renderer::GetSwapChain())))
	{
		m_exitConfirmationTextRenderer.reset();
	}
	// ポーズメニューの文字サイズは描画領域に合わせる。
	FontData pauseMenuFont = overlayFont;
	pauseMenuFont.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
	m_pauseMenuTextRenderer = std::make_unique<DirectWrite>(pauseMenuFont);
	if (FAILED(m_pauseMenuTextRenderer->Init(Renderer::GetSwapChain())))
	{
		m_pauseMenuTextRenderer.reset();
	}
	m_pauseMenuFontSize = pauseMenuFont.fontSize;

	// 開始表示専用のフォント。文字サイズは各階の設定を初回描画時に適用する。
	m_floorIntroTextRenderer = std::make_unique<DirectWrite>(overlayFont);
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
		"shader/spotActorVS.hlsl",
		"shader/spotActorPS.hlsl");
	ShaderManager::Register<CShader>("Shader3D", std::move(shader));

	m_actorFloorShader.Create("shader/actorFloorVS.hlsl", "shader/actorFloorPS.hlsl");
	auto propShader = std::make_unique<CShader>();
	propShader->Create("shader/actorPropsVS.hlsl", "shader/actorPropsPS.hlsl");
	ShaderManager::Register<CShader>("ShaderStageProps", std::move(propShader));

	auto wallShader = std::make_unique<CShader>();
	wallShader->Create("shader/domeFloorVS.hlsl", "shader/actorWallPS.hlsl");
	ShaderManager::Register<CShader>("ShaderStageWall", std::move(wallShader));
	MATERIAL wallMaterial{};
	wallMaterial.Diffuse = MAP_FIXED_WALL_COLOR;
	wallMaterial.TextureEnable = TRUE;
	m_wallModelMaterial.Create(wallMaterial);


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

		m_actorShadows.registerMesh(g_loadmodel[cnt].meshid, mesh->GetVertices());
		MeshManager::RegisterMesh<CStaticMesh>(
			g_loadmodel[cnt].meshid, std::move(mesh));
		MeshManager::RegisterMeshRenderer<CStaticMeshRenderer>(
			g_loadmodel[cnt].meshid, std::move(meshrenderer));
	}

	// 分割モデルは全個体で共有し、頭部と各脚の姿勢だけを個別に変える。
	const auto loadInsectPart = [&](const InsectWalk::ModelPart& part)
	{
		auto mesh = std::make_unique<CStaticMesh>();
		mesh->Load(std::string("assets/model/") + part.meshId, "assets/model/");
		auto renderer = std::make_unique<CStaticMeshRenderer>();
		renderer->Init(*mesh);
		m_actorShadows.registerMesh(part.meshId, mesh->GetVertices());
		MeshManager::RegisterMesh<CStaticMesh>(part.meshId, std::move(mesh));
		MeshManager::RegisterMeshRenderer<CStaticMeshRenderer>(part.meshId, std::move(renderer));
	};
	for (const auto* parts : { &InsectWalk::ANT_PARTS, &InsectWalk::BEETLE_PARTS })
		for (const auto& part : *parts) loadInsectPart(part);
	loadInsectPart(InsectWalk::BEETLE_HEAD);
	for (const auto& part : FrogWalk::PARTS)
		loadInsectPart({ part.meshId, part.x, part.y, part.z, part.reach });
	for (const auto& part : Locust::PARTS)
		loadInsectPart({ part.meshId, part.x, part.y, part.z, 0.0f });

	m_playerModel.init();

	// フォロワー・敵・車型アイテムが共有する車モデルの境界球。
	{
		CStaticMesh* mesh = MeshManager::getMesh<CStaticMesh>("car000.x");
		const std::vector<VERTEX_3D>& vertices = mesh->GetVertices();

		std::vector<Vector3> vs;
		for (const auto& v : vertices)
		{
			vs.push_back(v.Position);
		}

		SRT srt{};
		m_carLocalSphere = GM31::GE::Collision::calcBSphere(vs, srt);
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

	SphereDrawerInit();
}

void WallScene::onExit()
{
    CInputManager::GetInstance().SetMouseLookEnabled(false);
}

void WallScene::selectStartStage(int number)
{
	if (number >= START_STAGE_NUMBER && number <= FINAL_STAGE_NUMBER)
		s_selectedStage = number;
}

void WallScene::onEnter()
{
	applySceneLighting(false);
	Renderer::SetClearColor(SCENE_LIGHTING_SETTINGS.backgroundColor);
	startStage(s_selectedStage);
	s_selectedStage = START_STAGE_NUMBER;
}

void WallScene::drawDebugUI()
{
	drawDebugOverlaySettings();
	DebugWalls();
	DebugFreeCamera();
	DebugFieldUnduration();
	drawPlayerSettings();
	// ImGuiが更新したホイール量を次のゲーム更新で1度だけ使う。
	m_pendingCameraWheelSteps = !m_isPaused
		? ImGui::GetIO().MouseWheel
		: 0.0f;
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

void WallScene::initializeStage6()
{
	initializeStage(std::make_unique<Stage6>());
}

// 配置はステージ別、タイマー・運搬・戦闘・隊列の初期化は共通。
void WallScene::initializeStage(std::unique_ptr<Stage> stage, bool rerollTreasures)
{
	// ステージを初期化するたびに草を作り直す。
	m_grassReflection.reset();
	m_floorIntro.reset();
	m_stage = std::move(stage);
	m_stageSettings = m_stage->getSettings();
    m_abyssTransportWalls.clear();
    m_bridgeDeliveredBoards.assign(m_stageSettings.bridgePuzzles.size(), 0);
    m_bridgeReservedBoards.assign(m_stageSettings.bridgePuzzles.size(), 0);
    m_pressureGateCounts.assign(m_stageSettings.pressureGates.size(), 0);
    m_boardRoutes.clear();
	const StageSettings& stageSettings = m_stageSettings;
	m_stageNumber = stageSettings.number;
	m_stageExitPosition = stageSettings.exitPosition;
	m_stageExitRadius = stageSettings.exitRadius;
	m_exitConfirmationOpen = false;
	m_exitConfirmationDismissed = false;
	m_exitConfirmationProceed = true;
	m_exitConfirmationMouseX = 0;
	m_exitConfirmationMouseY = 0;
	m_isPaused = false;
	m_pauseMenuSelection = 0;
	m_pauseMouseX = 0;
	m_pauseMouseY = 0;
	m_totalCollectibleItemCount = 0;
	m_gameTimer.reset();
	m_deliveryRewardNotice.reset();

	const GameplayCameraSettings& cameraSettings = Camera::getSettings();
	const FollowerCarSettings& followerSettings =
		FollowerCar::getSettings();

	// 初期視点はcamera.cppのstartTopDownで設定する。
	CInputManager::GetInstance().SetMouseLookEnabled(false);
	m_isTopDownCamera = cameraSettings.startTopDown;
	m_pendingCameraWheelSteps = 0.0f;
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
	m_playerModel.reset();

	m_field = std::make_unique<field>(this);
	m_field->setsize(MAP_FIELD_SIZE_X, MAP_FIELD_SIZE_Z);
	m_field->init();
	m_field->setRaisedFloorAreas(stageSettings.raisedFloorAreas);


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

    const auto& boundarySpans = stageSettings.boundaryWallSpans;
	const bool useBoundaryWalls = m_stageNumber != 1 && m_stageNumber != 3;
	for (int wcnt = 0; wcnt < WALLNUM; ++wcnt)
	{
		if (wcnt < BOUNDARY_WALL_COUNT && (!useBoundaryWalls ||
            (!boundarySpans.empty() && static_cast<size_t>(wcnt) >= boundarySpans.size())))
		{
			m_walls[wcnt].reset();
			continue;
		}

		m_walls[wcnt] = std::make_unique<wall>(this);
		m_walls[wcnt]->init();

		SRT wallSrt = m_walls[wcnt]->getSRT();
		wallSrt.rot.y = 0.0f;
		float wallHeight = BOUNDARY_WALL_HEIGHT;

        if (wcnt < BOUNDARY_WALL_COUNT && !boundarySpans.empty())
        {
            const auto& span = boundarySpans[wcnt];
            wallSrt.pos = span.position;
            wallSrt.pos.y = BOUNDARY_WALL_CENTER_Y;
            wallSrt.rot.y = span.rotationY;
            m_walls[wcnt]->setwidth(span.width);
        }
		else if (wcnt < BOUNDARY_WALL_COUNT)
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

		m_walls[wcnt]->setheight(wallHeight);
		m_walls[wcnt]->setSRT(wallSrt);
		if (wallHeight > 0.0f && m_walls[wcnt]->getwidth() > 0.0f)
			m_walls[wcnt]->calcEqation();
	}

	// ステージ開始時も、壁を判定してから初期カメラを配置する。
	rebuildStageFloor();
	updateGameplayCamera(0, true);

	// 通常敵・WanderEnemy・ブレスエネミーを共通の戦闘・運搬用配列へ配置する。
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
            const auto& placement =
                stageSettings.breathEnemies[bossIndex - enemyStartPositions.size() - wanderRoutes.size()];
            auto breath = std::make_unique<BreathEnemy>(this);
            breath->init();
            breath->setPatrolDestinations(placement.patrolDestinations);
            spawnPosition = placement.spawnPosition;
            bossEnemy = std::move(breath);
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
		chaseEnemy->emergeAtSpawn();
		m_chaseEnemies.push_back(std::move(chaseEnemy));
	}

	// 各マップの黄色い星位置へ収集アイテムを配置する。
	m_collectibleItems.clear();
	m_collectibleTransportRoutes.clear();
	// ステージ2～6への入場時だけ新しく抽選し、ポーズからのやり直しは同じ配置で再開する。
	if (rerollTreasures && stageSettings.number >= 2 && stageSettings.number <= 6) m_treasureSeed = m_stageRandom();
	std::mt19937 treasureRandom(m_treasureSeed);
	const auto spawns = makeTreasureSpawns(stageSettings.number, stageSettings.collectibles, treasureRandom);
	const size_t collectibleCount = spawns.size();
	m_collectibleItems.reserve(collectibleCount + enemyCount);
	const CollectibleItemSettings& collectibleSettings =
		CollectibleItem::getSettings();
	const float collectibleScale =
		(m_localbscollectible.radius > 0.0001f)
		? (m_carLocalSphere.radius *
			collectibleSettings.playerSizeMultiplier) /
			m_localbscollectible.radius
		: 1.0f;

	for (const auto& spawn : spawns)
	{
		Vector3 spawnPosition = spawn.position;
		// 複数配置時もそれぞれの足元で高さを取得。高台では指定した高さを保つ。
		spawnPosition.y = std::max(spawnPosition.y, m_field->GetHeight2(spawnPosition));
		auto collectible = spawn.settings
			? std::make_unique<CollectibleItem>(this, *spawn.settings)
			: std::make_unique<CollectibleItem>(this);
		collectible->init();
		SRT collectibleSrt = collectible->getSRT();
		collectibleSrt.pos = spawnPosition;
		const float scale = spawn.settings ? spawn.settings->scale : collectibleScale;
		collectibleSrt.scale = Vector3(scale, scale, scale);
		collectible->setSRT(collectibleSrt);
		m_collectibleItems.push_back(std::move(collectible));
	}

	// 倒した後に運べる敵も最初から総数へ含め、敵を倒しても分母を増やさない。
	m_totalCollectibleItemCount = m_collectibleItems.size() + m_enemies.size();

	// 作り直したオブジェクトには同じ番号でも個別設定を引き継がない。
	m_debugOverlays.clearObjectSelections();
	// 現在使用する追従車を、プレイヤー後方へ集団で配置する。
	m_followerCars.clear();
	m_followerCarStates.clear();
	m_followerAvoidSides.clear();
	m_playerWallCollisionStates.fill(0);
	m_collisionParticles.Clear();
	m_dustParticles.Clear();
	m_isAimingThrow = false;
	m_isRecallAiming = false;
	m_aimedFollowerIndex = -1;
	m_throwingFollowerIndex = -1;
	m_hasQueuedThrow = false;
	m_throwAimPosition = Vector3(0, 0, 0);
	m_recallAimPosition = Vector3(0, 0, 0);
	m_longRecallRadius = 0.0f;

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
    m_boardRoutes.resize(m_followerCars.size());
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

void WallScene::rebuildStageFloor(bool refreshGrass)
{
	// 橋は最初から草の配置対象外なので、板の追加では描画データを作り直さない。
	if (refreshGrass) m_grassReflection.reset();
	std::vector<TransportNavigation::Wall> fixedWalls;
	fixedWalls.reserve(BREAKABLE_WALL_FIRST_INDEX);
	for (int i = 0; i < BREAKABLE_WALL_FIRST_INDEX; ++i)
	{
		const auto& wall = m_walls[i];
		if (!wall || wall->getwidth() <= 0.0f || wall->getheight() <= 0.0f) continue;
		const auto pose = wall->getSRT();
		fixedWalls.push_back({ { pose.pos.x, pose.pos.z }, pose.rot.y, wall->getwidth(),
			getWallDepth(i, m_stageSettings) });
	}
    if (!m_stageSettings.playableFloorAreas.empty())
    {
        std::vector<PlayableFloorArea> safeAreas = m_stageSettings.playableFloorAreas;
        for (size_t i = 0; i < m_stageSettings.bridgePuzzles.size(); ++i)
        {
            const auto& bridge = m_stageSettings.bridgePuzzles[i];
            // 50単位のタイル1枚を、25×25の板4枚で建設する。
            const int laid = std::min(m_bridgeDeliveredBoards[i],
                static_cast<int>(bridge.bridgeTiles.size()) * 4);
            for (int board = 0; board < laid; ++board)
            {
                const auto& tile = bridge.bridgeTiles[board / 4];
                const int quarter = board % 4;
                const float x = (quarter % 2 == 0) ? -12.5f : 12.5f;
                const float z = (quarter < 2) ? 12.5f : -12.5f;
                safeAreas.push_back({ tile + Vector3(x, 0.0f, z), 25.0f, 25.0f });
            }
        }
        m_stageFloor.rebuildFromAreas(MAP_FIELD_SIZE_X, MAP_FIELD_SIZE_Z, safeAreas);
        m_abyssTransportWalls = m_stageFloor.restrictedNavigationWalls(25.0f);
    }
    else
    {
        m_stageFloor.rebuild(MAP_FIELD_SIZE_X, MAP_FIELD_SIZE_Z,
            { m_playerRespawnPosition.x, m_playerRespawnPosition.z }, fixedWalls);
        m_abyssTransportWalls.clear();
    }
	if (!m_field->setSealedFloorMask(m_stageFloor.texels(), StageFloorMask::RESOLUTION, StageFloorMask::RESOLUTION))
		m_stageFloor.clearInteriorMask();
}

RaisedFloorArea WallScene::getPressureSwitchSurface(size_t gateIndex) const
{
    const auto& gate = m_stageSettings.pressureGates[gateIndex];
    auto surface = gate.switchFootprint();
    // 底を床の上に保ち、厚さだけを変えて押下を表現する。
    surface.center.y = stageAimSurfaceHeight(m_stageSettings, surface.center,
        m_field->GetHeight2(surface.center)) + 0.2f;
    const bool pressed = m_pressureGateCounts[gateIndex] >= gate.requiredFollowers;
    surface.height = surface.center.y + (pressed ? 1.5f : 3.5f);
    return surface;
}

float WallScene::getFollowerSupportHeight(const Vector3& position) const
{
    float height = m_field->GetHeight2(position);
    for (size_t i = 0; i < m_stageSettings.pressureGates.size(); ++i)
    {
        if (m_stageSettings.pressureGates[i].switchFootprint().contains(position))
            height = std::max(height, getPressureSwitchSurface(i).height);
    }
    return height;
}

void WallScene::updatePressureGates()
{
    for (size_t gateIndex = 0; gateIndex < m_stageSettings.pressureGates.size(); ++gateIndex)
    {
        const auto& settings = m_stageSettings.pressureGates[gateIndex];
        const auto surface = getPressureSwitchSurface(gateIndex);
        int attached = 0;
        // この台に置かれた車だけを接続し、隊列で通過する車は接続しない。
        for (size_t followerIndex = 0; followerIndex < m_followerCars.size(); ++followerIndex)
        {
            if (!m_followerCars[followerIndex]) continue;
            auto& state = m_followerCarStates[followerIndex];
            if (state.attachedPressureGateIndex == static_cast<int>(gateIndex))
            {
                ++attached;
                continue;
            }
            if (state.attachedPressureGateIndex >= 0 || !state.isWaitingForRecall ||
                state.isThrown || state.isFleeing || state.isLaunchingReward() ||
                state.carryingBoardPuzzleIndex >= 0 || state.returningBoardPuzzleIndex >= 0 ||
                state.attachedCollectibleIndex >= 0 || state.attachedEnemyIndex >= 0 ||
                state.attachedBreakableWallSlot >= 0) continue;
            const Vector3 position = m_followerCars[followerIndex]->getSRT().pos;
            if (!surface.contains(position)) continue;
            state.attachedPressureGateIndex = static_cast<int>(gateIndex);
            state.isWaitingForRecall = false;
            state.disbandRecall = FollowerCarState::DisbandRecall::None;
            state.throwVelocity = Vector3(0.0f, 0.0f, 0.0f);
            state.throwTime = 0.0f;
            m_followerCars[followerIndex]->stopMove();
            m_followerCars[followerIndex]->setWallHit(false);
            ++attached;
        }
        m_pressureGateCounts[gateIndex] = attached;
        const float top = getPressureSwitchSurface(gateIndex).height;
        for (size_t followerIndex = 0; followerIndex < m_followerCars.size(); ++followerIndex)
        {
            auto& follower = m_followerCars[followerIndex];
            if (!follower) continue;
            const auto& state = m_followerCarStates[followerIndex];
            auto pose = follower->getSRT();
            // 呼び戻した車がまだ上面にいるフレームでも、せり上がる板に埋もれないようにする。
            const bool ridingMovingSwitch = top != surface.height && state.attachedPressureGateIndex < 0 &&
                !state.isThrown && !state.isLaunchingReward() &&
                static_cast<int>(followerIndex) != m_throwingFollowerIndex &&
                surface.contains(pose.pos) && std::abs(pose.pos.y - surface.height) < 0.001f;
            if (state.attachedPressureGateIndex != static_cast<int>(gateIndex) && !ridingMovingSwitch)
                continue;
            pose.pos.y = top;
            pose.rot.x = pose.rot.z = 0.0f;
            follower->setSRT(pose);
        }
        const int wallIndex = BOUNDARY_WALL_COUNT + settings.fixedWallSlot;
        if (settings.fixedWallSlot < 0 ||
            static_cast<size_t>(settings.fixedWallSlot) >= m_stageSettings.fixedWalls.size() ||
            wallIndex >= WALLNUM || !m_walls[wallIndex]) continue;
        auto& target = *m_walls[wallIndex];
        const auto& definition = m_stageSettings.fixedWalls[settings.fixedWallSlot];
        const bool open = attached >= settings.requiredFollowers;
        const float width = open ? 0.0f : definition.width;
        const float height = open ? 0.0f : definition.height;
        if (target.getwidth() == width && target.getheight() == height) continue;
        target.setwidth(width);
        target.setheight(height);
        SRT pose = target.getSRT();
        pose.pos.y = definition.height * 0.5f;
        target.setSRT(pose);
        if (!open) target.calcEqation();
    }
}

void WallScene::drawStageWalls(bool depthOnly)
{
	if (!depthOnly) Renderer::DisableCulling(false);
	for (int wallIndex = 0; wallIndex < WALLNUM; ++wallIndex)
	{
		// 固定壁の平面とシャッターは両面、岩壁モデルは表面だけを描画する。
		if (!depthOnly && wallIndex == BREAKABLE_WALL_FIRST_INDEX) Renderer::DisableCulling(true);
		const auto& wall = m_walls[wallIndex];
		if (!wall || wall->getwidth() <= 0.0f || wall->getheight() <= 0.0f) continue;
		const int breakableWallSlot = getBreakableWallSlot(wallIndex);
		const bool breakable = breakableWallSlot >= 0;
		if (breakable && m_breakableWallHealth[breakableWallSlot] <= 0) continue;

		const auto pose = wall->getSRT();
		WallData wallData;
		wallData.pos = pose.pos;
		wallData.rot = pose.rot;
		wallData.width = wall->getwidth();
		wallData.height = wall->getheight();
		wallData.depth = getWallDepth(wallIndex, m_stageSettings);
		const bool highlight = m_playerWallCollisionStates[wallIndex] &&
			m_debugOverlays.fixedWalls.forIndex(wallIndex).wallContact;
        const bool isPressureGate =
            std::any_of(m_stageSettings.pressureGates.begin(), m_stageSettings.pressureGates.end(),
                [wallIndex](const PressureGateSettings& gate)
                {
                    return wallIndex == BOUNDARY_WALL_COUNT + gate.fixedWallSlot;
                });
        const bool raised =
            std::any_of(m_stageSettings.raisedFloorAreas.begin(),
                m_stageSettings.raisedFloorAreas.end(),
                [&wallData](const RaisedFloorArea& area)
                {
                    return area.matchesFootprint(wallData.pos.x, wallData.pos.z, wallData.width, wallData.depth);
                });
        if (raised) continue; // 高台の上面は、フィールドの材質を使って描画する。
		if (isPressureGate)
		{
			if (!depthOnly) ShaderManager::Get<CShader>("ShaderStageProps")->SetGPU();
			drawStageModel(SHUTTER_MODEL, wallData, nullptr, depthOnly);
			continue;
		}
        if (m_stageNumber == 4)
        {
            // field::drawは床を0.2下げる。壁の上面と占有範囲は維持し、
            // 下端だけを床面より下へ埋め込む。
            constexpr float FLOOR_OVERLAP = 0.5f;
            wallData.pos.y -= FLOOR_OVERLAP * 0.5f;
            wallData.height += FLOOR_OVERLAP;
        }
		if (breakable)
			drawRockWall(wallData, MAP_BREAKABLE_WALL_COLOR, m_stageFloor, m_playerRespawnPosition,
				m_wallModelMaterial, depthOnly);
		else
        {
            if (!depthOnly)
            {
                ShaderManager::Get<CShader>("ShaderStageWall")->SetGPU();
                m_wallModelMaterial.SetDiffuse(highlight ? MAP_WALL_CONTACT_COLOR : MAP_FIXED_WALL_COLOR);
                m_wallModelMaterial.Update();
            }
            drawStageModel(TEXTURED_WALL_MODEL, wallData, &m_wallModelMaterial, depthOnly);
        }
	}
}

void WallScene::drawStagePuzzles(bool depthOnly)
{
    if (!depthOnly) ShaderManager::Get<CShader>("ShaderStageProps")->SetGPU();

    for (size_t index = 0; index < m_stageSettings.bridgePuzzles.size(); ++index)
    {
        const auto& bridge = m_stageSettings.bridgePuzzles[index];
        const int total = static_cast<int>(bridge.bridgeTiles.size()) * 4;
        const int remaining = std::max(0, total - m_bridgeDeliveredBoards[index] -
            m_bridgeReservedBoards[index]);
        // 予約した板は、運搬中に置き場の表示から実際に取り除く。
        for (int plankIndex = 0; plankIndex < remaining; ++plankIndex)
        {
            WallData plank{};
            plank.pos = bridge.boardPilePosition +
                Vector3(0.0f, 0.75f + plankIndex * 1.5f, 0.0f);
            plank.width = 28.0f;
            plank.depth = 30.0f;
            plank.height = 1.5f;
            drawStageModel(BRIDGE_MODEL, plank, nullptr, depthOnly);
        }

        const int built = std::min(total, m_bridgeDeliveredBoards[index]);
        for (int board = 0; board < built; ++board)
        {
            const auto& tile = bridge.bridgeTiles[board / 4];
            const int quarter = board % 4;
            WallData plank{};
            plank.pos = tile + Vector3(
                (quarter % 2 == 0) ? -12.5f : 12.5f, 0.8f,
                (quarter < 2) ? 12.5f : -12.5f);
            plank.width = 24.8f;
            plank.depth = 24.8f;
            plank.height = 1.6f;
            drawStageModel(BRIDGE_MODEL, plank, nullptr, depthOnly);
        }
    }
    for (size_t followerIndex = 0; followerIndex < m_followerCars.size(); ++followerIndex)
    {
        if (!m_followerCars[followerIndex] ||
            m_followerCarStates[followerIndex].carryingBoardPuzzleIndex < 0) continue;
        const auto pose = m_followerCars[followerIndex]->getSRT();
        WallData carried{};
        carried.pos = pose.pos + Vector3(0.0f, 13.0f, 0.0f);
        carried.rot.y = pose.rot.y;
        carried.width = 13.0f;
        carried.depth = 21.0f;
        carried.height = 1.5f;
        drawStageModel(BRIDGE_MODEL, carried, nullptr, depthOnly);
    }
    for (size_t i = 0; i < m_stageSettings.pressureGates.size(); ++i)
    {
        const auto surface = getPressureSwitchSurface(i);
        WallData pad{};
        pad.pos = surface.center;
        pad.width = surface.width;
        pad.depth = surface.depth;
        pad.height = surface.height - surface.center.y;
        pad.pos.y += pad.height * 0.5f;
        const bool pressed = m_pressureGateCounts[i] >= m_stageSettings.pressureGates[i].requiredFollowers;
        drawStageModel(pressed ? PRESSED_SWITCH_MODEL : SWITCH_MODEL, pad, nullptr, depthOnly);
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
	onExit();
	m_floorIntro.reset();
	m_deliveryRewardNotice.reset();
    if (m_chaseWarningTextRenderer)
    {
        m_chaseWarningTextRenderer->Shutdown();
        m_chaseWarningTextRenderer.reset();
    }
	m_timerRewardTextRenderer.reset();
	m_followerRewardTextRenderer.reset();
	m_floorIntroTextRenderer.reset();
	m_pauseMenuTextRenderer.reset();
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
	if (m_exitConfirmationTextRenderer)
	{
		m_exitConfirmationTextRenderer->Shutdown();
		m_exitConfirmationTextRenderer.reset();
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
}

void WallScene::drawDebugOverlaySettings()
{
	const auto utf8 = [](const char8_t* label) { return reinterpret_cast<const char*>(label); };
	if (!ImGui::Begin("Debug Information") || !ImGui::CollapsingHeader(utf8(u8"当たり判定・範囲表示")))
	{
		ImGui::End();
		return;
	}

	if (ImGui::TreeNode(utf8(u8"プレイヤー")))
	{
		ImGui::Checkbox(utf8(u8"当たり判定"), &m_debugOverlays.playerCollision);
		ImGui::Checkbox(utf8(u8"投擲・自動呼び戻し範囲"), &m_debugOverlays.throwRange);
		ImGui::Checkbox(utf8(u8"右クリックの呼び戻し範囲"), &m_debugOverlays.recallRange);
		ImGui::Checkbox(utf8(u8"投擲の照準ガイド"), &m_debugOverlays.throwAim);
		ImGui::TreePop();
	}

	struct Checkbox
	{
		const char8_t* label;
		bool DebugObjectOverlays::*value;
	};
	const Checkbox collision{u8"当たり判定", &DebugObjectOverlays::collision};
	const Checkbox vision{u8"視野", &DebugObjectOverlays::vision};
	const Checkbox attack{u8"攻撃範囲", &DebugObjectOverlays::attack};
	const Checkbox connection{u8"接続範囲", &DebugObjectOverlays::connection};
	const Checkbox wallContact{u8"接触時の色", &DebugObjectOverlays::wallContact};
	const auto drawGroup = [&](const char8_t* name, DebugOverlayGroup& group, size_t count,
		std::initializer_list<Checkbox> checkboxes, const auto& objectName)
	{
		if (!ImGui::TreeNode(utf8(name))) return;
		if (ImGui::SmallButton(utf8(u8"すべて表示")))
		{
			for (const auto& box : checkboxes) group.defaults.*box.value = true;
			group.objects.clear();
		}
		ImGui::SameLine();
		if (ImGui::SmallButton(utf8(u8"すべて非表示")))
		{
			group.defaults = {};
			group.objects.clear();
		}
		group.objects.resize(count, group.defaults);
		for (size_t i = 0; i < count; ++i)
		{
			const char* label = objectName(i);
			if (!label) continue;
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::TreeNode("object", "%s #%zu", label, i))
			{
				for (const auto& box : checkboxes)
					ImGui::Checkbox(utf8(box.label), &(group.objects[i].*box.value));
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
		ImGui::TreePop();
	};

	drawGroup(u8"フォロワー", m_debugOverlays.followers, m_followerCars.size(), {collision}, [&](size_t i)
	{
		return m_followerCars[i] ? utf8(u8"フォロワー") : nullptr;
	});
	drawGroup(u8"敵", m_debugOverlays.enemies, m_enemies.size(), {collision, vision, attack}, [&](size_t i) -> const char*
	{
		const auto* target = m_enemies[i].get();
		if (!target || m_bossEnemyHealth[i] <= 0.0f) return nullptr;
		if (dynamic_cast<const BreathEnemy*>(target)) return utf8(u8"ブレスエネミー");
		if (dynamic_cast<const WanderEnemy*>(target)) return utf8(u8"ワンダーエネミー");
		return utf8(u8"通常敵");
	});
	drawGroup(u8"チェイスエネミー", m_debugOverlays.chases, m_chaseEnemies.size(), {collision, attack}, [&](size_t i)
	{
		return m_chaseEnemies[i] ? utf8(u8"チェイスエネミー") : nullptr;
	});
	drawGroup(u8"収集アイテム", m_debugOverlays.collectibles, m_collectibleItems.size(), {collision, connection}, [&](size_t i)
	{
		const auto& item = m_collectibleItems[i];
		return item && !item->isDelivered() ? utf8(u8"収集アイテム") : nullptr;
	});
	drawGroup(u8"固定壁", m_debugOverlays.fixedWalls, BREAKABLE_WALL_FIRST_INDEX, {wallContact}, [&](size_t i)
	{
		const auto& wall = m_walls[i];
		return wall && wall->getwidth() > 0.0f && wall->getheight() > 0.0f ? "Wall" : nullptr;
	});
	drawGroup(u8"壊せる壁", m_debugOverlays.breakableWalls, BREAKABLE_WALL_COUNT, {connection}, [&](size_t i)
	{
		const auto& wall = m_walls[BREAKABLE_WALL_FIRST_INDEX + i];
		return m_breakableWallHealth[i] > 0.0f && isActiveWall(wall.get()) ? utf8(u8"壊せる壁") : nullptr;
	});
	ImGui::End();
}

void WallScene::drawPlayerSettings()
{
	if (!m_playerSettingsOpen || m_floorIntro.isActive() || m_exitConfirmationOpen)
		return;

	const auto utf8 = [](const char8_t* label) { return reinterpret_cast<const char*>(label); };
	ImGui::SetNextWindowPos(ImVec2(12.0f, 42.0f), ImGuiCond_FirstUseEver);
	if (ImGui::Begin(utf8(u8"プレイヤー調整###PlayerSettings"), &m_playerSettingsOpen,
		ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNavInputs))
	{
		ImGui::PushItemWidth(165.0f);
		ImGui::SliderFloat(utf8(u8"見た目の大きさ"), &m_playerModelScale, 0.25f, 3.0f,
			"%.2fx", ImGuiSliderFlags_AlwaysClamp);
		ImGui::SliderFloat(utf8(u8"当たり判定の大きさ"), &m_requestedPlayerCollisionScale, 0.5f, 2.0f,
			"%.2fx", ImGuiSliderFlags_AlwaysClamp);
		ImGui::PopItemWidth();
		if (m_playerModelScale * m_requestedPlayerCollisionScale != m_playerCollisionScale)
			ImGui::TextUnformatted(utf8(u8"反映待ち。ポーズ解除後、壁との間に空きができると反映されます"));
		ImGui::Checkbox(utf8(u8"当たり判定を表示"), &m_debugOverlays.playerCollision);
		if (ImGui::Button(utf8(u8"初期値に戻す")))
		{
			m_playerModelScale = DEFAULT_PLAYER_MODEL_SCALE;
			m_requestedPlayerCollisionScale = 1.0f;
		}

		if (ImGui::CollapsingHeader(utf8(u8"スポットライト")))
		{
			ImGui::PushItemWidth(190.0f);
			ImGui::SliderFloat(utf8(u8"照射半径"), &m_stageSettings.playerSpotRadius,
				10.0f, 200.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			ImGui::SliderFloat(utf8(u8"光量##spot"), &m_stageSettings.playerSpotIntensity,
				0.0f, 3.0f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
			ImGui::PopItemWidth();
		}
		auto& dome = m_stageSettings.playerShadowDomePosition;
		if (dome && ImGui::CollapsingHeader(utf8(u8"ドームライト")))
		{
			ImGui::PushItemWidth(190.0f);
			ImGui::SliderFloat(utf8(u8"光量"), &m_stageSettings.playerShadowDomeIntensity,
				0.0f, 3.0f, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
			ImGui::SliderFloat(utf8(u8"位置 X"), &dome->x, -2000.0f, 2000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			ImGui::SliderFloat(utf8(u8"高さ Y"), &dome->y, 200.0f, 3000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			ImGui::SliderFloat(utf8(u8"位置 Z"), &dome->z, -2000.0f, 2000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
			ImGui::PopItemWidth();
			// 反転ステージで調整した場合も、元マップの初期値として転記できる。
			const Vector3 original = reflectStagePosition(*dome, m_stageReflection);
			ImGui::Text(utf8(u8"コード用座標 (%.0f, %.0f, %.0f)"), original.x, original.y, original.z);
			if (ImGui::Button(utf8(u8"照明を初期値に戻す")))
			{
				const auto& defaults = m_stage->getSettings();
				*dome = reflectStagePosition(*defaults.playerShadowDomePosition, m_stageReflection);
				m_stageSettings.playerShadowDomeIntensity = defaults.playerShadowDomeIntensity;
			}
		}
	}
	ImGui::End();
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
		if (selected_model < BREAKABLE_WALL_FIRST_INDEX) rebuildStageFloor();
	}

	ImGui::End();
}

void WallScene::DebugFreeCamera()
{
	ImGui::Begin("Debug Free Camera");
	const auto& settings = Camera::getSettings();

	float followHeight = m_camera.GetFollowHeight();
	if (ImGui::SliderFloat("Follow height", &followHeight, settings.minimumHeight, settings.maximumHeight))
		m_camera.SetFollowHeight(followHeight);

	float topDownHeight = m_camera.GetTopDownHeight();
	if (ImGui::SliderFloat("Top-down height", &topDownHeight, settings.minimumHeight, settings.maximumHeight))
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
		m_field->setRaisedFloorAreas(m_stageSettings.raisedFloorAreas);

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



