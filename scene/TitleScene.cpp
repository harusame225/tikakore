#include "TitleScene.h"
#include "../system/DirectWrite.h"
#include "../Application.h"
#include "../gameobject/field.h"
#include "../system/Inputmanager.h"
#include "../system/renderer.h"
#include "../system/SceneClassFactory.h"
#include "../system/scenemanager.h"
#include "../system/imgui/imgui.h"
#include <algorithm>
#include <array>
#include <dinput.h>

REGISTER_CLASS(TitleScene)

namespace
{
	constexpr float REFERENCE_WIDTH = 1920.0f;
	constexpr float REFERENCE_HEIGHT = 1080.0f;
	constexpr float TITLE_FONT_SIZE = 272.0f;
	constexpr float MENU_FONT_SIZE = 72.0f;
	constexpr float FLOOR_SIZE = 1000.0f;

	struct Layout
	{
		explicit Layout(float width, float height)
			: scale(std::min(width / REFERENCE_WIDTH, height / REFERENCE_HEIGHT)),
			  centerX(width * 0.5f), centerY(height * 0.5f) {}

		D2D1_RECT_F rect(float x, float y, float width, float height) const
		{
			const float cx = centerX + (x - REFERENCE_WIDTH * 0.5f) * scale;
			const float cy = centerY + (y - REFERENCE_HEIGHT * 0.5f) * scale;
			const float halfWidth = width * scale * 0.5f;
			const float halfHeight = height * scale * 0.5f;
			return D2D1::RectF(cx - halfWidth, cy - halfHeight, cx + halfWidth, cy + halfHeight);
		}

		float scale;
		float centerX;
		float centerY;
	};

	struct TitleLetter
	{
		const char8_t* text;
		float x;
		float y;
	};

	// 1文字ごとに描画位置を持たせ、後から個別に動かせるようにする。
	constexpr std::array<TitleLetter, 4> TITLE_LETTERS{{
		{u8"チ", 461.0f, 515.0f}, {u8"カ", 799.0f, 476.0f},
		{u8"コ", 1127.0f, 490.0f}, {u8"レ", 1457.0f, 505.0f},
	}};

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
		return layout.rect(960.0f, button.y, 416.0f, 108.0f);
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
}

TitleScene::TitleScene() = default;
TitleScene::~TitleScene() = default;

void TitleScene::init()
{
	m_floor = std::make_unique<field>(this);
	m_floor->setsize(FLOOR_SIZE, FLOOR_SIZE);
	m_floor->init();

	const Layout layout(static_cast<float>(Application::GetWidth()), static_cast<float>(Application::GetHeight()));
	m_textScale = layout.scale;
	m_titleText = std::make_unique<DirectWrite>(titleFont(TITLE_FONT_SIZE * m_textScale));
	if (FAILED(m_titleText->Init(Renderer::GetSwapChain()))) m_titleText.reset();
	m_menuText = std::make_unique<DirectWrite>(titleFont(MENU_FONT_SIZE * m_textScale));
	if (FAILED(m_menuText->Init(Renderer::GetSwapChain()))) m_menuText.reset();
}

void TitleScene::onEnter()
{
	Renderer::SetClearColor(Color(0.25f, 0.25f, 0.25f, 1.0f));
	// 真上から照らし、岩肌を見せながら参考画像に近い暗さにする。
	LIGHT light{};
	light.Enable = true;
	light.Direction = Vector4(0.0f, -1.0f, 0.0f, 0.0f);
	light.Diffuse = Color(0.32f, 0.32f, 0.32f, 1.0f);
	Renderer::SetLight(light);
}

void TitleScene::update(uint64_t)
{
	if (!ImGui::GetIO().WantCaptureKeyboard && CInputManager::GetInstance().IsKeyTriggered(DIK_RETURN))
		SceneManager::SetCurrentScene("WallScene");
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
	case MenuAction::Start: SceneManager::SetCurrentScene("WallScene"); break;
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
	m_floor->draw(deltatime);

	const Layout layout(width, height);
	if (m_textScale != layout.scale)
	{
		m_textScale = layout.scale;
		if (m_titleText) m_titleText->SetFont(titleFont(TITLE_FONT_SIZE * m_textScale));
		if (m_menuText) m_menuText->SetFont(titleFont(MENU_FONT_SIZE * m_textScale));
	}
	if (m_titleText)
	{
		for (const auto& letter : TITLE_LETTERS)
			m_titleText->DrawString(reinterpret_cast<const char*>(letter.text),
				layout.rect(letter.x, letter.y, 312.0f, 420.0f));
	}
	if (m_menuText)
	{
		const auto hovered = hoveredAction(layout, CInputManager::GetInstance());
		for (const auto& button : MENU_BUTTONS)
		{
			const auto rect = buttonRect(layout, button);
			if (button.action == hovered) m_menuText->DrawFadedOverlay("", rect, 0.0f, 0.32f);
			m_menuText->DrawString(reinterpret_cast<const char*>(button.text), rect);
		}
	}
}

void TitleScene::dispose()
{
	m_menuText.reset();
	m_titleText.reset();
	m_floor->dispose();
	m_floor.reset();
}
