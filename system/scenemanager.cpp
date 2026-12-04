#include "scenemanager.h"
#include "SceneClassFactory.h"
#include <utility>

void SceneManager::Init()
{
}

void SceneManager::Dispose()
{
	if (m_currentScene) m_currentScene->onExit();
	m_pendingScene = nullptr;
	m_currentScene = nullptr;
	for (auto& scene : m_scenes)
		scene.second->dispose();
	m_scenes.clear();
}

IScene* SceneManager::SetCurrentScene(std::string sceneName)
{
	auto entry = m_scenes.find(sceneName);
	if (entry == m_scenes.end())
	{
		// メッシュや描画リソースを再入場時に読み直さないよう、初回だけ初期化する。
		auto scene = SceneClassFactory::getInstance().create(sceneName);
		if (!scene) return nullptr;
		scene->init();
		entry = m_scenes.emplace(std::move(sceneName), std::move(scene)).first;
	}

	m_pendingScene = entry->second.get();
	if (!m_currentScene) applySceneChange();
	return entry->second.get();
}

void SceneManager::applySceneChange()
{
	if (!m_pendingScene) return;
	if (m_currentScene) m_currentScene->onExit();
	m_currentScene = std::exchange(m_pendingScene, nullptr);
	m_currentScene->onEnter();
}

void SceneManager::Update(uint64_t deltatime)
{
	// 同じフレームのキー入力を2つのシーンで処理しない。
	if (m_currentScene) m_currentScene->update(deltatime);
	applySceneChange();
}

void SceneManager::Draw(uint64_t deltatime)
{
	if (m_currentScene) m_currentScene->draw(deltatime);
}
