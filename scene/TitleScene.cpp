#include "TitleScene.h"
#include "WallScene.h"
#include "TitleShadows.h"
#include "../system/GrassBatch.h"
#include "../system/DirectWrite.h"
#include "../Application.h"
#include "../gameobject/ChaseEnemy.h"
#include "../gameobject/MoleDraw.h"
#include "../gameobject/InsectDraw.h"
#include "../gameobject/FollowerCar.h"
#include "../gameobject/field.h"
#include "../system/CShader.h"
#include "../system/CStaticMeshRenderer.h"
#include "../system/HumanActor.h"
#include "../system/DustParticleSystem.h"
#include "../system/Inputmanager.h"
#include "../system/renderer.h"
#include "../system/SceneClassFactory.h"
#include "../system/scenemanager.h"
#include "../system/transform.h"
#include "../system/imgui/imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <dinput.h>

REGISTER_CLASS(TitleScene)

namespace
{
	constexpr float REFERENCE_WIDTH = 1920.0f;
	constexpr float REFERENCE_HEIGHT = 1080.0f;
	constexpr float TITLE_FONT_SIZE = 272.0f;
	constexpr float MENU_FONT_SIZE = 72.0f;
	constexpr float LOADING_FONT_SIZE = 36.0f;
	constexpr float FLOOR_SIZE = 1000.0f;
	constexpr float LETTER_INTERVAL_SECONDS = 1.15f;
	constexpr float CARRY_SECONDS = 1.0f;
	constexpr float TURN_SECONDS = 0.24f;
	constexpr float RETURN_SECONDS = 0.75f;
	constexpr float DELIVERY_SECONDS = CARRY_SECONDS + TURN_SECONDS + RETURN_SECONDS;
	constexpr float CROSSING_SCREEN_SECONDS = 2.0f;
	constexpr float CROSSING_PAUSE_SECONDS = 0.6f;
	constexpr float CROSSING_EDGE_MARGIN = 50.0f;
	constexpr float CHASE_DISTANCE_BEHIND_PLAYER = 165.0f;
	constexpr uint64_t LOADING_DISPLAY_US = 250000;

	struct Layout
	{
		explicit Layout(float width, float height)
			: scale(std::min(width / REFERENCE_WIDTH, height / REFERENCE_HEIGHT)),
			  centerX(width * 0.5f), centerY(height * 0.5f) {}

		Vector2 point(Vector2 reference) const
		{
			return { centerX + (reference.x - REFERENCE_WIDTH * 0.5f) * scale,
				centerY + (reference.y - REFERENCE_HEIGHT * 0.5f) * scale };
		}

		D2D1_RECT_F rect(Vector2 center, float width, float height) const
		{
			const float halfWidth = width * scale * 0.5f;
			const float halfHeight = height * scale * 0.5f;
			return D2D1::RectF(center.x - halfWidth, center.y - halfHeight,
				center.x + halfWidth, center.y + halfHeight);
		}

		float scale;
		float centerX;
		float centerY;
	};

	struct TitleLetter
	{
		const char8_t* text;
		Vector2 position;
		Vector2 approach;
		float tilt;
	};

	// 左下、上、右下、右の順に、参考画像の矢印から文字を運ぶ。
	const std::array<TitleLetter, 4> TITLE_LETTERS{{
		{u8"チ", {461.0f, 515.0f}, {0.62f, -0.78f}, 0.0f},
		{u8"カ", {799.0f, 476.0f}, {0.18f, 0.98f}, 0.0f},
		{u8"コ", {1127.0f, 490.0f}, {-0.47f, -0.88f}, 0.0f},
		{u8"レ", {1457.0f, 505.0f}, {-1.0f, -0.04f}, 17.0f},
	}};
	constexpr float INTRO_SECONDS = (TITLE_LETTERS.size() - 1) * LETTER_INTERVAL_SECONDS + DELIVERY_SECONDS;

	// 進行方向に1台、後ろの左右に1台ずつ並べる。
	const std::array<Vector2, 3> FOLLOWER_OFFSETS{{
		{140.8f, 0.0f}, {-52.8f, -124.0f}, {-52.8f, 124.0f},
	}};

	struct CrossingLine
	{
		Vector2 start;
		Vector2 end;
	};

	// 参考画像の白線。各線は両端から進入できる。
	const std::array<CrossingLine, 4> CROSSING_LINES{{
		{{0.0f, 133.0f}, {1920.0f, 886.0f}},   // 1 ↔ 5
		{{435.0f, 0.0f}, {1520.0f, 1080.0f}},  // 2 ↔ 6
		{{1418.0f, 0.0f}, {445.0f, 1080.0f}},  // 3 ↔ 7
		{{1920.0f, 141.0f}, {0.0f, 886.0f}},   // 4 ↔ 8
	}};

	// プレイヤー後方への距離と左右へのずれ。10台を3列のまとまりにする。
	const std::array<Vector2, 10> CROSSING_FOLLOWER_OFFSETS{{
		{44.0f, -12.0f}, {42.0f, 0.0f}, {45.0f, 12.0f},
		{62.0f, -22.0f}, {60.0f, -8.0f}, {62.0f, 6.0f}, {61.0f, 20.0f},
		{79.0f, -12.0f}, {80.0f, 0.0f}, {78.0f, 12.0f},
	}};

	struct CrossingPath
	{
		Vector3 start;
		Vector3 direction;
		float speed;
		float duration;
	};

	float floorViewHeight(float aspect)
	{
		return std::min(360.0f, FLOOR_SIZE * 0.98f / aspect);
	}

	CrossingPath crossingPath(int route, float viewWidth, float viewHeight)
	{
		const auto& line = CROSSING_LINES[route / 2];
		const bool reverse = route % 2 != 0;
		const Vector2 entry = reverse ? line.end : line.start;
		const Vector2 exit = reverse ? line.start : line.end;
		const auto toFloor = [viewWidth, viewHeight](Vector2 point)
		{
			return Vector3((point.x / REFERENCE_WIDTH - 0.5f) * viewWidth, 0.0f,
				(0.5f - point.y / REFERENCE_HEIGHT) * viewHeight);
		};
		const Vector3 entryPoint = toFloor(entry);
		const Vector3 delta = toFloor(exit) - entryPoint;
		const float length = delta.Length();
		const Vector3 direction = delta * (1.0f / length);
		const float speed = length / CROSSING_SCREEN_SECONDS;

		// 端を越えてからも車体が見切れるまで進む。最後尾の敵が抜けたら1回分を終える。
		const bool crossesSides = entry.x == 0.0f || entry.x == REFERENCE_WIDTH;
		const float margin = CROSSING_EDGE_MARGIN * length / (crossesSides ? viewWidth : viewHeight);
		const float duration = (length + 2.0f * margin + CHASE_DISTANCE_BEHIND_PLAYER) / speed;
		return {entryPoint - direction * margin, direction, speed, duration};
	}

	struct LetterMotion
	{
		Vector2 position;
		Vector2 followerCenter;
		float tilt;
		float yaw;
	};

	float smoothStep(float t)
	{
		t = std::clamp(t, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	float distanceToEntryEdge(float position, float viewSize, float direction, float margin)
	{
		if (direction == 0.0f) return std::numeric_limits<float>::infinity();
		const float edgeDistance = direction > 0.0f ? position : viewSize - position;
		return (edgeDistance + margin) / std::abs(direction);
	}

	LetterMotion moveLetter(const Layout& layout, const TitleLetter& letter,
		const Vector2& approach, float elapsed)
	{
		const Vector2 destination = layout.point(letter.position);
		// 文字と3台すべてが画面外に出る位置を、画面比率に合わせて求める。
		const float margin = 280.0f * layout.scale;
		const float travel = std::min(
			distanceToEntryEdge(destination.x, layout.centerX * 2.0f, approach.x, margin),
			distanceToEntryEdge(destination.y, layout.centerY * 2.0f, approach.y, margin));
		const float carry = smoothStep(elapsed / CARRY_SECONDS);
		const float turn = smoothStep((elapsed - CARRY_SECONDS) / TURN_SECONDS);
		const float retreat = std::clamp((elapsed - CARRY_SECONDS - TURN_SECONDS) / RETURN_SECONDS, 0.0f, 1.0f);
		const Vector2 position = destination - approach * (travel * (1.0f - carry));
		return { position, position - approach * (travel * retreat * retreat),
			letter.tilt * smoothStep((elapsed - 0.72f) / (CARRY_SECONDS - 0.72f)),
			std::atan2(-approach.x, approach.y) + DirectX::XM_PI * turn };
	}

	std::unique_ptr<CStaticMeshRenderer> loadCarRenderer(const std::string& path)
	{
		CStaticMesh mesh;
		mesh.Load(path, "assets/model/");
		auto renderer = std::make_unique<CStaticMeshRenderer>();
		renderer->Init(mesh);
		return renderer;
	}

	void drawCar(const std::array<std::unique_ptr<CStaticMeshRenderer>, 7>& meshes,
		const Vector3& position, float yaw, float scale, const InsectWalk::Gait& gait)
	{
		SRT pose;
		pose.pos = position;
		pose.scale = Vector3(scale, scale, scale);
		pose.rot.y = yaw;
		std::size_t partIndex = 0;
		forEachInsectDrawPose(pose, gait, InsectWalk::ANT_PARTS, InsectWalk::ANT_STRIDE,
			[&](const char*, const SRT& partPose)
			{
				Matrix4x4 world = partPose.GetMatrix();
				Renderer::SetWorldMatrix(&world);
				meshes[partIndex++]->Draw();
			});
	}

	void drawFollowers(const std::array<std::unique_ptr<CStaticMeshRenderer>, 7>& meshes,
		const Layout& layout, float worldPerPixel, const Vector2& approach,
		const LetterMotion& motion, const InsectWalk::Gait& gait)
	{
		const Vector2 side(-approach.y, approach.x);
		const float carScale = 4.2f * layout.scale * worldPerPixel;
		for (const auto& offset : FOLLOWER_OFFSETS)
		{
			const Vector2 point = motion.followerCenter + (approach * offset.x + side * offset.y) * layout.scale;
			const Vector3 position((point.x - layout.centerX) * worldPerPixel, 0.3f,
				(layout.centerY - point.y) * worldPerPixel);
			drawCar(meshes, position, motion.yaw, carScale, gait);
		}
	}

	enum class MenuAction { None, Start, Quit };
	struct MenuButton
	{
		const char8_t* text;
		float y;
		MenuAction action;
	};
	constexpr std::array<MenuButton, 2> MENU_BUTTONS{{
		{u8"はじめる", 804.0f, MenuAction::Start},
		{u8"おわる", 949.0f, MenuAction::Quit},
	}};

	D2D1_RECT_F buttonRect(const Layout& layout, const MenuButton& button)
	{
		return layout.rect(layout.point({960.0f, button.y}), 416.0f, 108.0f);
	}

	MenuAction hoveredAction(const Layout& layout, const CInputManager& input)
	{
		if (ImGui::GetIO().WantCaptureMouse) return MenuAction::None;
		const float x = static_cast<float>(input.GetMouseX());
		const float y = static_cast<float>(input.GetMouseY());
		for (const auto& button : MENU_BUTTONS)
		{
			const auto rect = buttonRect(layout, button);
			if (x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom)
				return button.action;
		}
		return MenuAction::None;
	}

	constexpr std::array<const char8_t*, 7> STAGE_LABELS{
		u8"ステージ1", u8"ステージ2", u8"ステージ3", u8"ステージ4", u8"ステージ5", u8"ステージ6", u8"もどる"
	};
	constexpr int BACK_INDEX = static_cast<int>(STAGE_LABELS.size()) - 1;

	D2D1_RECT_F stageRect(const Layout& layout, int index)
	{
		if (index == BACK_INDEX) return layout.rect(layout.point({960, 895}), 360, 110);
		return layout.rect(layout.point({480.f + 480.f * (index % 3), 400.f + 220.f * (index / 3)}), 400, 142);
	}

	FontData titleFont(float size)
	{
		FontData font;
		font.font = FontList::FontName::CaramelHop;
		font.fontWeight = DWRITE_FONT_WEIGHT_BOLD;
		font.fontSize = std::max(1.0f, size);
		font.textAlignment = DWRITE_TEXT_ALIGNMENT_CENTER;
		font.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
		return font;
	}

	FontData loadingFont(float scale)
	{
		FontData font = titleFont(LOADING_FONT_SIZE * scale);
		font.textAlignment = DWRITE_TEXT_ALIGNMENT_TRAILING;
		return font;
	}

	void setOverheadLight(float diffuse, float ambient)
	{
		LIGHT light{};
		light.Enable = true;
		light.Direction = Vector4(0.0f, -1.0f, 0.0f, 0.0f);
		light.Diffuse = Color(diffuse, diffuse, diffuse, 1.0f);
		light.Ambient = Color(ambient, ambient, ambient, 1.0f);
		Renderer::SetLight(light);
	}
}

TitleScene::TitleScene() = default;
TitleScene::~TitleScene() = default;

void TitleScene::init()
{
	m_dustParticles = std::make_unique<DustParticleSystem>();
	m_dustParticles->Init();
	m_floor = std::make_unique<field>(this);
	m_floor->setsize(FLOOR_SIZE, FLOOR_SIZE);
	m_floor->init();
	// ステージ1と同じモデル・サイズ・密度で、背景の床に一度だけ生成する。
	const auto plants = GrassPlacement::generate(0, [](float x, float z, float radius)
	{
		return std::abs(x) + radius < FLOOR_SIZE * 0.5f &&
			std::abs(z) + radius < FLOOR_SIZE * 0.5f;
	});
	m_grass = std::make_unique<GrassBatch>();
	if (!m_grass->create(plants, [&](float x, float z)
		{ return m_floor->GetHeight2({x, 0, z}) - 0.18f; })) m_grass.reset();
	m_shadows = std::make_unique<TitleShadows>();
	if (!m_shadows->init()) m_shadows.reset();
	m_modelShader = std::make_unique<CShader>();
	m_modelShader->Create("shader/vertexLightingVS.hlsl", "shader/vertexLightingPS.hlsl");
	for (std::size_t i = 0; i < m_followerRenderers.size(); ++i)
		m_followerRenderers[i] = loadCarRenderer(std::string("assets/model/") + InsectWalk::ANT_PARTS[i].meshId);
	for (std::size_t i = 0; i < m_chaseRenderers.size(); ++i)
	{
		m_chaseRenderers[i] = loadCarRenderer(std::string("assets/model/") + MoleWalk::PARTS[i].meshId);
	}
	m_playerModel = std::make_unique<HumanActor>();
	m_playerModel->init();

	const Layout layout(static_cast<float>(Application::GetWidth()), static_cast<float>(Application::GetHeight()));
	m_textScale = layout.scale;
	m_titleText = std::make_unique<DirectWrite>(titleFont(TITLE_FONT_SIZE * m_textScale));
	if (FAILED(m_titleText->Init(Renderer::GetSwapChain()))) m_titleText.reset();
	m_menuText = std::make_unique<DirectWrite>(titleFont(MENU_FONT_SIZE * m_textScale));
	if (FAILED(m_menuText->Init(Renderer::GetSwapChain()))) m_menuText.reset();
	m_loadingText = std::make_unique<DirectWrite>(loadingFont(m_textScale));
	if (FAILED(m_loadingText->Init(Renderer::GetSwapChain()))) m_loadingText.reset();
}

void TitleScene::onEnter()
{
	Renderer::SetClearColor(Color(0.25f, 0.25f, 0.25f, 1.0f));
	m_introSeconds = 0.0f;
	m_crossingSeconds = 0.0f;
	m_crossingIndex = 0;
	static_assert(CROSSING_ROUTE_COUNT == CROSSING_LINES.size() * 2);
	std::shuffle(m_crossingOrder.begin(), m_crossingOrder.end(), m_crossingRandom);
	m_playerModel->reset();
	m_chaseGait.reset();
	for (auto& gait : m_carrierGaits) gait.reset();
	for (std::size_t i = 0; i < m_crossingFollowerGaits.size(); ++i)
		m_crossingFollowerGaits[i].reset(static_cast<float>(i) * 0.71f);
	m_dustParticles->Clear();
	m_startState = StartState::Idle;
}

void TitleScene::update(uint64_t deltatime)
{
	if (m_startState == StartState::Selecting)
	{
		updateStageSelect();
		return;
	}
	m_dustParticles->Update(deltatime);
	const float seconds = static_cast<float>(deltatime) * 0.000001f;
	const float crossingSeconds = seconds - (INTRO_SECONDS - m_introSeconds);
	m_introSeconds = std::min(INTRO_SECONDS, m_introSeconds + seconds);
	updateCarrierGaits(deltatime);
	if (crossingSeconds > 0.0f) updateCrossing(crossingSeconds);
	if (m_startState == StartState::WaitingForDraw) return;
	if (m_startState == StartState::Loading)
	{
		m_loadingMicroseconds += std::min(deltatime, LOADING_DISPLAY_US - m_loadingMicroseconds);
		if (m_loadingMicroseconds == LOADING_DISPLAY_US)
		{
			m_startState = StartState::Idle;
			SceneManager::SetCurrentScene("WallScene");
		}
		return;
	}
	if (!ImGui::GetIO().WantCaptureKeyboard && CInputManager::GetInstance().IsKeyTriggered(DIK_RETURN))
		m_startState = StartState::Selecting;
	else
		updateMouseMenu();
	if (m_startState == StartState::Selecting)
	{
		m_stageCursor = 0;
		m_lastMouseX = CInputManager::GetInstance().GetMouseX();
		m_lastMouseY = CInputManager::GetInstance().GetMouseY();
	}
}

void TitleScene::updateStageSelect()
{
	const auto& input = CInputManager::GetInstance();
	const int x = input.GetMouseX(), y = input.GetMouseY();
	const bool moved = x != m_lastMouseX || y != m_lastMouseY;
	m_lastMouseX = x;
	m_lastMouseY = y;
	bool confirm = false;
	if (!ImGui::GetIO().WantCaptureMouse)
	{
		const bool click = input.IsMouseTriggered(CInputManager::MOUSE_LEFT);
		const Layout layout(static_cast<float>(Application::GetWidth()), static_cast<float>(Application::GetHeight()));
		for (int i = 0; i <= BACK_INDEX && (moved || click); ++i)
		{
			const auto r = stageRect(layout, i);
			if (x < r.left || x > r.right || y < r.top || y > r.bottom) continue;
			m_stageCursor = i;
			confirm = click;
			break;
		}
	}
	if (!confirm && !ImGui::GetIO().WantCaptureKeyboard)
	{
		const auto key = [&](int code) { return input.IsKeyTriggered(code); };
		if (key(DIK_ESCAPE))
		{
			m_startState = StartState::Idle;
			return;
		}
		if (key(DIK_UP) || key(DIK_W))
			m_stageCursor = m_stageCursor == BACK_INDEX ? 4 : (m_stageCursor < 3 ? BACK_INDEX : m_stageCursor - 3);
		else if (key(DIK_DOWN) || key(DIK_S))
			m_stageCursor = m_stageCursor == BACK_INDEX ? 1 : (m_stageCursor < 3 ? m_stageCursor + 3 : BACK_INDEX);
		else if (m_stageCursor != BACK_INDEX)
		{
			const int row = m_stageCursor / 3 * 3;
			if (key(DIK_LEFT) || key(DIK_A)) m_stageCursor = row + (m_stageCursor + 2) % 3;
			if (key(DIK_RIGHT) || key(DIK_D)) m_stageCursor = row + (m_stageCursor + 1) % 3;
		}
		confirm = key(DIK_RETURN);
	}
	if (!confirm) return;
	if (m_stageCursor == BACK_INDEX)
	{
		m_startState = StartState::Idle;
		return;
	}
	WallScene::selectStartStage(m_stageCursor + 1);
	m_startState = StartState::WaitingForDraw;
}

void TitleScene::updateMouseMenu()
{
	const auto& input = CInputManager::GetInstance();
	if (!input.IsMouseTriggered(CInputManager::MOUSE_LEFT)) return;
	const Layout layout(static_cast<float>(Application::GetWidth()), static_cast<float>(Application::GetHeight()));
	switch (hoveredAction(layout, input))
	{
	case MenuAction::Start: m_startState = StartState::Selecting; break;
	case MenuAction::Quit: PostQuitMessage(0); break;
	case MenuAction::None: break;
	}
}

void TitleScene::updateCarrierGaits(uint64_t deltaMicroseconds)
{
	const float width = static_cast<float>(Application::GetWidth());
	const float height = static_cast<float>(Application::GetHeight());
	if (width <= 0.0f || height <= 0.0f) return;
	const Layout layout(width, height);
	const float worldPerPixel = floorViewHeight(width / height) / height;
	for (std::size_t i = 0; i < TITLE_LETTERS.size(); ++i)
	{
		auto approach = TITLE_LETTERS[i].approach;
		approach.Normalize();
		const float elapsed = m_introSeconds - static_cast<float>(i) * LETTER_INTERVAL_SECONDS;
		const auto motion = moveLetter(layout, TITLE_LETTERS[i], approach, elapsed);
		m_carrierGaits[i].observe(deltaMicroseconds,
			(motion.followerCenter.x - layout.centerX) * worldPerPixel,
			(layout.centerY - motion.followerCenter.y) * worldPerPixel,
			motion.yaw, 4.2f * layout.scale * worldPerPixel, elapsed >= 0.0f && elapsed <= DELIVERY_SECONDS);
	}
}

void TitleScene::updateCrossing(float seconds)
{
	const float width = static_cast<float>(Application::GetWidth());
	const float height = static_cast<float>(Application::GetHeight());
	if (width <= 0.0f || height <= 0.0f) return;
	const float aspect = width / height;
	const float viewHeight = floorViewHeight(aspect);
	const auto path = crossingPath(m_crossingOrder[m_crossingIndex], viewHeight * aspect, viewHeight);
	m_crossingSeconds += seconds;
	const float cycleEnd = CROSSING_PAUSE_SECONDS + path.duration;
	if (m_crossingSeconds >= cycleEnd)
	{
		m_crossingSeconds = std::min(m_crossingSeconds - cycleEnd, CROSSING_PAUSE_SECONDS);
		// 8方向を使い切ったら順番を混ぜ直し、前の方向との連続を避ける。
		if (++m_crossingIndex == m_crossingOrder.size())
		{
			const int lastRoute = m_crossingOrder.back();
			std::shuffle(m_crossingOrder.begin(), m_crossingOrder.end(), m_crossingRandom);
			if (m_crossingOrder.front() == lastRoute)
				std::swap(m_crossingOrder.front(), m_crossingOrder.back());
			m_crossingIndex = 0;
		}
		m_playerModel->reset();
		m_chaseGait.reset();
		for (std::size_t i = 0; i < m_crossingFollowerGaits.size(); ++i)
			m_crossingFollowerGaits[i].reset(static_cast<float>(i) * 0.71f);
		m_dustParticles->Clear();
		return;
	}
	const float movingSeconds = std::clamp(m_crossingSeconds - CROSSING_PAUSE_SECONDS, 0.0f, seconds);
	const auto movingMicroseconds = static_cast<uint64_t>(movingSeconds * 1000000.0f + 0.5f);
	if (movingMicroseconds != 0)
	{
		m_playerModel->update(movingMicroseconds, path.speed * movingSeconds);
		const float chaseScale = enemy::getSettings().scale * ChaseEnemy::getSizeMultiplier();
		m_chaseGait.advance(movingMicroseconds, path.speed * movingSeconds / chaseScale);
		for (auto& gait : m_crossingFollowerGaits)
			gait.advance(movingMicroseconds, path.speed * movingSeconds / FollowerCar::getSettings().followerScale);
		// 描画と同じ横断経路からモグラの足元を求め、実際に進んだ区間だけ発生させる。
		const Vector3 chasePosition = path.start + path.direction *
			(path.speed * (m_crossingSeconds - CROSSING_PAUSE_SECONDS) - CHASE_DISTANCE_BEHIND_PLAYER);
		const Vector3 beforeChasePosition = chasePosition - path.direction * (path.speed * movingSeconds);
		m_dustParticles->EmitTrail(this, beforeChasePosition, chasePosition,
			MoleWalk::PARTS.front().reach * chaseScale, Dust::MOLE, movingMicroseconds);
	}
}

void TitleScene::drawCrossing(float viewWidth, float viewHeight)
{
	if (m_crossingSeconds < CROSSING_PAUSE_SECONDS) return;
	const auto path = crossingPath(m_crossingOrder[m_crossingIndex], viewWidth, viewHeight);
	const float movingSeconds = m_crossingSeconds - CROSSING_PAUSE_SECONDS;
	SRT playerPose;
	playerPose.pos = path.start + path.direction * (path.speed * movingSeconds);
	playerPose.rot.y = std::atan2(-path.direction.x, -path.direction.z);

	m_playerModel->draw(playerPose, HumanActor::DEFAULT_MODEL_SCALE);
	const Vector3 side(-path.direction.z, 0.0f, path.direction.x);
	const float followerScale = FollowerCar::getSettings().followerScale;
	std::size_t followerIndex = 0;
	for (const auto& offset : CROSSING_FOLLOWER_OFFSETS)
	{
		const Vector3 position = playerPose.pos - path.direction * offset.x + side * offset.y;
		drawCar(m_followerRenderers, position, playerPose.rot.y, followerScale,
			m_crossingFollowerGaits[followerIndex++]);
	}
	const float chaseScale = enemy::getSettings().scale * ChaseEnemy::getSizeMultiplier();
	SRT chasePose;
	chasePose.pos = playerPose.pos - path.direction * CHASE_DISTANCE_BEHIND_PLAYER;
	chasePose.rot.y = playerPose.rot.y;
	chasePose.scale = Vector3(chaseScale, chaseScale, chaseScale);
	std::size_t partIndex = 0;
	forEachMoleDrawPose(chasePose, m_chaseGait, [&](const char*, const SRT& pose)
	{
		Matrix4x4 world = pose.GetMatrix();
		Renderer::SetWorldMatrix(&world);
		m_chaseRenderers[partIndex++]->Draw();
	});
}

void TitleScene::draw(uint64_t deltatime)
{
	const float width = static_cast<float>(Application::GetWidth());
	const float height = static_cast<float>(Application::GetHeight());
	if (width <= 0.0f || height <= 0.0f) return;
	const float aspect = width / height;
	const float viewHeight = floorViewHeight(aspect);
	const float viewWidth = viewHeight * aspect;
	Matrix4x4 view = DirectX::XMMatrixLookAtLH(
		Vector3(0.0f, 350.0f, 0.0f), Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f));
	Matrix4x4 projection = DirectX::XMMatrixOrthographicLH(viewWidth, viewHeight, 1.0f, 1000.0f);
	Renderer::SetViewMatrix(&view);
	Renderer::SetProjectionMatrix(&projection);
	const Layout layout(width, height);
	if (m_textScale != layout.scale)
	{
		m_textScale = layout.scale;
		if (m_titleText) m_titleText->SetFont(titleFont(TITLE_FONT_SIZE * m_textScale));
		if (m_menuText) m_menuText->SetFont(titleFont(MENU_FONT_SIZE * m_textScale));
		if (m_loadingText) m_loadingText->SetFont(loadingFont(m_textScale));
	}
	if (m_startState != StartState::Idle)
	{
		// 選択中とロード中はタイトルの土の床だけを背景にする。
		setOverheadLight(0.32f, 0.0f);
		m_floor->draw(deltatime);
		if (m_menuText)
		{
			m_menuText->DrawString("ステージセレクト", layout.rect(layout.point({960, 155}), 1100, 128),
				D2D1_DRAW_TEXT_OPTIONS_NONE, false, 0.f);
			for (int i = 0; i <= BACK_INDEX; ++i)
			{
				const auto rect = stageRect(layout, i);
				// 背景と文字を分け、タイトルと同じ専用フォントで描画する。
				m_menuText->DrawFadedOverlay("", rect, 0.f, i == m_stageCursor ? 0.60f : 0.16f);
				m_menuText->DrawString(reinterpret_cast<const char*>(STAGE_LABELS[i]), rect,
					D2D1_DRAW_TEXT_OPTIONS_NONE, false, 0.f);
			}
		}
		if (m_startState != StartState::Selecting && m_loadingText)
			m_loadingText->DrawString("ローディング…", layout.rect(layout.point({1680, 1000}), 380, 72),
				D2D1_DRAW_TEXT_OPTIONS_NONE, false, 0.f);
		if (m_startState == StartState::WaitingForDraw)
		{
			m_loadingMicroseconds = 0;
			m_startState = StartState::Loading;
		}
		return;
	}
	const float worldPerPixel = viewHeight / height;
	std::array<LetterMotion, TITLE_LETTERS.size()> letters{};
	std::array<Vector2, TITLE_LETTERS.size()> carrierDirections{};
	std::size_t visibleCount = 0;
	for (; visibleCount < TITLE_LETTERS.size(); ++visibleCount)
	{
		const float start = static_cast<float>(visibleCount) * LETTER_INTERVAL_SECONDS;
		if (m_introSeconds < start) break;
		const auto& letter = TITLE_LETTERS[visibleCount];
		if (m_introSeconds >= start + DELIVERY_SECONDS)
		{
			letters[visibleCount].position = layout.point(letter.position);
			letters[visibleCount].tilt = letter.tilt;
			continue;
		}
		const float elapsed = m_introSeconds - start;
		Vector2 approach = letter.approach;
		approach.Normalize();
		letters[visibleCount] = moveLetter(layout, letter, approach, elapsed);
		carrierDirections[visibleCount] = approach;
	}

	auto drawModels = [&] {
		for (std::size_t i = 0; i < visibleCount; ++i)
		{
			const auto& direction = carrierDirections[i];
			if (m_titleText && (direction.x != 0 || direction.y != 0))
				drawFollowers(m_followerRenderers, layout, worldPerPixel, direction, letters[i], m_carrierGaits[i]);
		}
		if (m_introSeconds >= INTRO_SECONDS) drawCrossing(viewWidth, viewHeight);
	};

	// 表示文字と影の輪郭で、共通の配置情報を使う。
	TitleTextRuns text{};
	static_assert(std::tuple_size_v<TitleTextRuns> == TITLE_LETTERS.size() + MENU_BUTTONS.size() + 1);
	for (std::size_t i = 0; i < visibleCount; ++i)
		text[i] = {m_titleText.get(), TITLE_LETTERS[i].text, layout.rect(letters[i].position, 312, 420),
			letters[i].tilt, 9.0f};

	const auto hovered = m_startState == StartState::Idle
		? hoveredAction(layout, CInputManager::GetInstance()) : MenuAction::None;
	for (std::size_t i = 0; i < MENU_BUTTONS.size(); ++i)
	{
		const auto& button = MENU_BUTTONS[i];
		text[TITLE_LETTERS.size() + i] = {m_menuText.get(), button.text, buttonRect(layout, button),
			0.0f, 3.0f, button.action == hovered};
	}

	if (m_shadows) m_shadows->prepareText(text, layout.scale);
	if (m_shadows && m_shadows->render({FLOOR_SIZE, FLOOR_SIZE}, [&] {
		drawModels();
		m_shadows->drawText(text, {layout.centerX, layout.centerY}, worldPerPixel);
	}))
	{
		setOverheadLight(0.22f, 0.12f);
		m_floor->draw(m_shadows->floorShader);
		PlayerDepthShadow::unbindFloor();
	}
	else
	{
		setOverheadLight(0.32f, 0.0f);
		m_floor->draw(deltatime);
	}

	setOverheadLight(0.85f, 0.22f);
	if (m_grass) m_grass->draw();
	m_modelShader->SetGPU();
	drawModels();
	// 影用の描画には含めず、通常の3D描画で一度だけ煙を合成する。
	m_dustParticles->Draw(view);
	for (const auto& run : text)
	{
		if (!run.font) continue;
		if (run.hovered) run.font->DrawFadedOverlay("", run.rect, 0.0f, 0.32f);
		run.font->DrawString(reinterpret_cast<const char*>(run.text), run.rect,
			D2D1_DRAW_TEXT_OPTIONS_NONE, false, run.tilt);
	}
}

void TitleScene::dispose()
{
	m_dustParticles.reset();
	m_grass.reset();
	m_loadingText.reset();
	m_menuText.reset();
	m_titleText.reset();
	m_shadows.reset();
	for (auto& renderer : m_chaseRenderers) renderer.reset();
	for (auto& renderer : m_followerRenderers) renderer.reset();
	m_playerModel.reset();
	m_modelShader.reset();
	m_floor->dispose();
	m_floor.reset();
}

