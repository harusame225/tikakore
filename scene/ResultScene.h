#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include "../system/IScene.h"

enum class ResultOutcome { Cleared, GameOver, TimeUp, Finished };

struct GameResult
{
	ResultOutcome outcome{ResultOutcome::Finished};
	std::size_t collectedItems{};
	std::size_t totalItems{};
	std::string remainingTime;
	std::size_t followersAdded{};
};

class DirectWrite;

class ResultScene final : public IScene
{
public:
	ResultScene();
	~ResultScene() override;
	static void show(GameResult result);
	void init() override;
	void update(uint64_t deltatime) override;
	void draw(uint64_t deltatime) override;
	void dispose() override;

private:
	GameResult m_result;
	std::unique_ptr<DirectWrite> m_textRenderer;
	float m_fontSize{};
};
