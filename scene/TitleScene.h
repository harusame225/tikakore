#pragma once

#include <memory>
#include "../system/IScene.h"

class CSprite;

class TitleScene final : public IScene
{
public:
	TitleScene();
	~TitleScene() override;
	void init() override;
	void update(uint64_t deltatime) override;
	void draw(uint64_t deltatime) override;
	void dispose() override;

private:
	std::unique_ptr<CSprite> m_titleSprite;
};
