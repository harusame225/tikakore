#pragma once

#include <memory>
#include "../system/IScene.h"

class CShader;
class CStaticMeshRenderer;
class DirectWrite;
class field;

class TitleScene final : public IScene
{
public:
	TitleScene();
	~TitleScene() override;
	void init() override;
	void onEnter() override;
	void update(uint64_t deltatime) override;
	void draw(uint64_t deltatime) override;
	bool showsDebugInformation() const override { return false; }
	void dispose() override;

private:
	enum class StartState { Idle, WaitingForDraw, Loading };

	void updateMouseMenu();
	std::unique_ptr<field> m_floor;
	std::unique_ptr<CShader> m_followerShader;
	std::unique_ptr<CStaticMeshRenderer> m_followerRenderer;
	std::unique_ptr<DirectWrite> m_titleText;
	std::unique_ptr<DirectWrite> m_menuText;
	std::unique_ptr<DirectWrite> m_loadingText;
	float m_textScale{};
	float m_introSeconds{};
	StartState m_startState{StartState::Idle};
	uint64_t m_loadingMicroseconds{};
};
