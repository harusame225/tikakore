#include "TitleScene.h"
#include "../system/DirectWrite.h"
#include "../Application.h"
#include "../gameobject/field.h"
#include "../system/C3DShape.h"
#include "../system/CShader.h"
#include "../system/CStaticMeshRenderer.h"
#include "../system/Inputmanager.h"
#include "../system/renderer.h"
#include "../system/SceneClassFactory.h"
#include "../system/scenemanager.h"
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
		{176.0f, 0.0f}, {-66.0f, -155.0f}, {-66.0f, 155.0f},
	}};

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

	void drawFollowers(CStaticMeshRenderer& mesh, CShader& shader, const Layout& layout,
		float worldPerPixel, const Vector2& approach, const LetterMotion& motion, bool carrying)
	{
		const Vector2 side(-approach.y, approach.x);
		const auto toFloor = [&](Vector2 point)
		{
			return Vector3((point.x - layout.centerX) * worldPerPixel, 0.3f,
				(layout.centerY - point.y) * worldPerPixel);
		};
		const float carScale = 4.2f * layout.scale * worldPerPixel;
		for (const auto& offset : FOLLOWER_OFFSETS)
		{
			const Vector2 point = motion.followerCenter + (approach * offset.x + side * offset.y) * layout.scale;
			SRT pose;
			pose.pos = toFloor(point);
			pose.scale = Vector3(carScale, carScale, carScale);
			pose.rot.y = motion.yaw;
			if (carrying)
			{
				Segment tether(pose.pos, toFloor(motion.position));
				tether.SetWidth(2.0f * layout.scale / layout.centerY);
				tether.Draw(Matrix4x4::Identity, Color(0.86f, 0.65f, 0.23f, 0.85f));
			}
			Matrix4x4 world = pose.GetMatrix();
			Renderer::SetWorldMatrix(&world);
			shader.SetGPU();
			mesh.Draw();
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

	FontData titleFont(float size)
	{
		FontData font;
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
	m_floor = std::make_unique<field>(this);
	m_floor->setsize(FLOOR_SIZE, FLOOR_SIZE);
	m_floor->init();
	m_followerShader = std::make_unique<CShader>();
	m_followerShader->Create("shader/vertexLightingVS.hlsl", "shader/vertexLightingPS.hlsl");
	CStaticMesh mesh;
	mesh.Load("assets/model/car001.x", "assets/model/");
	m_followerRenderer = std::make_unique<CStaticMeshRenderer>();
	m_followerRenderer->Init(mesh);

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
	m_startState = StartState::Idle;
}

void TitleScene::update(uint64_t deltatime)
{
	m_introSeconds = std::min(INTRO_SECONDS, m_introSeconds + static_cast<float>(deltatime) * 0.000001f);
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
		m_startState = StartState::WaitingForDraw;
	else
		updateMouseMenu();
}

void TitleScene::updateMouseMenu()
{
	const auto& input = CInputManager::GetInstance();
	if (!input.IsMouseTriggered(CInputManager::MOUSE_LEFT)) return;
	const Layout layout(static_cast<float>(Application::GetWidth()), static_cast<float>(Application::GetHeight()));
	switch (hoveredAction(layout, input))
	{
	case MenuAction::Start: m_startState = StartState::WaitingForDraw; break;
	case MenuAction::Quit: PostQuitMessage(0); break;
	case MenuAction::None: break;
	}
}

void TitleScene::draw(uint64_t deltatime)
{
	const float width = static_cast<float>(Application::GetWidth());
	const float height = static_cast<float>(Application::GetHeight());
	if (width <= 0.0f || height <= 0.0f) return;
	const float aspect = width / height;
	const float floorViewHeight = std::min(360.0f, FLOOR_SIZE * 0.98f / aspect);
	Matrix4x4 view = DirectX::XMMatrixLookAtLH(
		Vector3(0.0f, 350.0f, 0.0f), Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f));
	Matrix4x4 projection = DirectX::XMMatrixOrthographicLH(floorViewHeight * aspect, floorViewHeight, 1.0f, 1000.0f);
	Renderer::SetViewMatrix(&view);
	Renderer::SetProjectionMatrix(&projection);
	// 背景は暗く保ち、黄色い車は照明を分けて見えやすくする。
	setOverheadLight(0.32f, 0.0f);
	m_floor->draw(deltatime);

	const Layout layout(width, height);
	std::array<LetterMotion, TITLE_LETTERS.size()> letters{};
	std::size_t visibleCount = 0;
	if (m_introSeconds < INTRO_SECONDS) setOverheadLight(0.85f, 0.22f);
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
		if (m_titleText)
			drawFollowers(*m_followerRenderer, *m_followerShader, layout,
				floorViewHeight / height, approach, letters[visibleCount], elapsed < CARRY_SECONDS);
	}

	if (m_textScale != layout.scale)
	{
		m_textScale = layout.scale;
		if (m_titleText) m_titleText->SetFont(titleFont(TITLE_FONT_SIZE * m_textScale));
		if (m_menuText) m_menuText->SetFont(titleFont(MENU_FONT_SIZE * m_textScale));
		if (m_loadingText) m_loadingText->SetFont(loadingFont(m_textScale));
	}
	if (m_titleText)
	{
		for (std::size_t i = 0; i < visibleCount; ++i)
			m_titleText->DrawString(reinterpret_cast<const char*>(TITLE_LETTERS[i].text),
				layout.rect(letters[i].position, 312.0f, 420.0f),
				D2D1_DRAW_TEXT_OPTIONS_NONE, false, letters[i].tilt);
	}
	if (m_menuText)
	{
		const auto hovered = m_startState == StartState::Idle
			? hoveredAction(layout, CInputManager::GetInstance()) : MenuAction::None;
		for (const auto& button : MENU_BUTTONS)
		{
			const auto rect = buttonRect(layout, button);
			if (button.action == hovered) m_menuText->DrawFadedOverlay("", rect, 0.0f, 0.32f);
			m_menuText->DrawString(reinterpret_cast<const char*>(button.text), rect);
		}
	}
	if (m_startState != StartState::Idle && m_loadingText)
	{
		const float right = width - 44.0f * layout.scale;
		const float bottom = height - 34.0f * layout.scale;
		m_loadingText->DrawString(reinterpret_cast<const char*>(u8"ロード中…"),
			D2D1::RectF(right - 270.0f * layout.scale, bottom - 58.0f * layout.scale, right, bottom));
	}
	if (m_startState == StartState::WaitingForDraw)
	{
		// 描画されたフレームが表示されてから、次の更新でロード時間を数える。
		m_loadingMicroseconds = 0;
		m_startState = StartState::Loading;
	}
}

void TitleScene::dispose()
{
	m_loadingText.reset();
	m_menuText.reset();
	m_titleText.reset();
	m_followerRenderer.reset();
	m_followerShader.reset();
	m_floor->dispose();
	m_floor.reset();
}
