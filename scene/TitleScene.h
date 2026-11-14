#pragma once

#include <memory>
#include "../system/IScene.h"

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
	void updateMouseMenu();
	std::unique_ptr<field> m_floor;
	std::unique_ptr<DirectWrite> m_titleText;
	std::unique_ptr<DirectWrite> m_menuText;
	float m_textScale{};
};
