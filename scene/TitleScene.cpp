#include "TitleScene.h"
#include "../Application.h"
#include "../system/CSprite.h"
#include "../system/Inputmanager.h"
#include "../system/renderer.h"
#include "../system/SceneClassFactory.h"
#include "../system/scenemanager.h"
#include <dinput.h>

REGISTER_CLASS(TitleScene)

TitleScene::TitleScene() = default;
TitleScene::~TitleScene() = default;

void TitleScene::init()
{
	m_titleSprite = std::make_unique<CSprite>(
		static_cast<int>(Application::GetWidth()),
		static_cast<int>(Application::GetHeight()),
		"assets/texture/Title.png");
}

void TitleScene::update(uint64_t)
{
	if (CInputManager::GetInstance().IsKeyTriggered(DIK_RETURN))
		SceneManager::SetCurrentScene("WallScene");
}

void TitleScene::draw(uint64_t)
{
	Renderer::SetDepthEnable(false);
	const Matrix4x4 titleWorld = Matrix4x4::CreateTranslation(
		static_cast<float>(Application::GetWidth()) * 0.5f,
		static_cast<float>(Application::GetHeight()) * 0.5f,
		0.0f);
	m_titleSprite->Draw(titleWorld);
	Renderer::SetDepthEnable(true);
}

void TitleScene::dispose()
{
	m_titleSprite->Dispose();
	m_titleSprite.reset();
}
