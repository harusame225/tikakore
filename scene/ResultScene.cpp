#include "ResultScene.h"
#include "../Application.h"
#include "../system/DirectWrite.h"
#include "../system/Inputmanager.h"
#include "../system/renderer.h"
#include "../system/SceneClassFactory.h"
#include "../system/scenemanager.h"
#include <algorithm>
#include <array>
#include <dinput.h>
#include <utility>

namespace
{
	const char* resultHeading(ResultOutcome outcome)
	{
		switch (outcome)
		{
		case ResultOutcome::Cleared: return "クリア";
		case ResultOutcome::GameOver: return "ゲームオーバー";
		case ResultOutcome::TimeUp: return "タイムアップ";
		case ResultOutcome::Finished: return "FINISHED";
		}
		return "FINISHED";
	}
}

REGISTER_CLASS(ResultScene)

ResultScene::ResultScene() = default;
ResultScene::~ResultScene() = default;

void ResultScene::show(GameResult result)
{
	auto* scene = static_cast<ResultScene*>(SceneManager::SetCurrentScene("ResultScene"));
	if (scene) scene->m_result = std::move(result);
}

void ResultScene::init()
{
	m_textRenderer = std::make_unique<DirectWrite>();
	if (FAILED(m_textRenderer->Init(Renderer::GetSwapChain())))
		m_textRenderer.reset();
}

void ResultScene::update(uint64_t)
{
	if (CInputManager::GetInstance().IsKeyTriggered(DIK_RETURN))
		SceneManager::SetCurrentScene("TitleScene");
}

void ResultScene::draw(uint64_t)
{
	if (!m_textRenderer) return;
	const float width = static_cast<float>(Application::GetWidth());
	const float height = static_cast<float>(Application::GetHeight());
	const float fontSize = std::max(1.0f, 48.0f * std::min(width / 1280.0f, height / 720.0f));
	if (m_fontSize != fontSize)
	{
		FontData font;
		font.font = FontList::FontName::Google;
		font.fontWeight = DWRITE_FONT_WEIGHT_BOLD;
		font.fontSize = fontSize;
		font.textAlignment = DWRITE_TEXT_ALIGNMENT_CENTER;
		font.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
		font.Color = D2D1::ColorF(D2D1::ColorF::White);
		m_textRenderer->SetFont(font);
		m_fontSize = fontSize;
	}
	m_textRenderer->DrawFadedOverlay("", D2D1::RectF(0, 0, width, height), 0.0f, 1.0f);
	const auto drawText = [&](const std::string& text, float left, float top, float right, float bottom)
	{
		m_textRenderer->DrawString(text,
			D2D1::RectF(width * left, height * top, width * right, height * bottom),
			D2D1_DRAW_TEXT_OPTIONS_NONE, true);
	};
	drawText(resultHeading(m_result.outcome), 0.0f, 0.02f, 1.0f, 0.16f);
	const std::array<std::string, 3> labels{"回収数", "残り時間", "増やした仲間"};
	const std::array<std::string, 3> values{
		std::to_string(m_result.collectedItems) + "/" + std::to_string(m_result.totalItems),
		m_result.remainingTime, std::to_string(m_result.followersAdded)};
	for (std::size_t column = 0; column < labels.size(); ++column)
	{
		const float left = 0.02f + static_cast<float>(column) * 0.33f;
		drawText(labels[column], left, 0.27f, left + 0.30f, 0.40f);
		drawText(values[column], left, 0.41f, left + 0.30f, 0.55f);
	}
	drawText("ENTERでタイトルへ", 0.0f, 0.86f, 1.0f, 0.98f);
}

void ResultScene::dispose()
{
	m_textRenderer.reset();
}
