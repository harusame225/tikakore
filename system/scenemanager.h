#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include "IScene.h"
#include "noncopyable.h"

class SceneManager : NonCopyable
{
public:
	static void Init();
	static void Dispose();
	// 次の描画に間に合うよう、現在の更新を終えてから切り替える。
	static IScene* SetCurrentScene(std::string sceneName);
	static IScene* GetCurrentScene() { return m_currentScene; }
	static void Update(uint64_t deltatime);
	static void Draw(uint64_t deltatime);

private:
	static void applySceneChange();
	static inline std::unordered_map<std::string, std::unique_ptr<IScene>> m_scenes;
	static inline IScene* m_currentScene{};
	static inline IScene* m_pendingScene{};
};
