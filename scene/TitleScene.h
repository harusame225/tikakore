#pragma once

#include <array>
#include <memory>
#include <random>
#include "../system/IScene.h"
#include "../system/MoleWalk.h"
#include "../system/InsectWalk.h"

class TitleShadows;
class GrassBatch;
class CShader;
class CStaticMeshRenderer;
class DirectWrite;
class field;
class HumanActor;
class DustParticleSystem;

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
	enum class StartState { Idle, Selecting, WaitingForDraw, Loading };
	static constexpr std::size_t CROSSING_ROUTE_COUNT = 8;

	void updateMouseMenu();
	void updateStageSelect();
	int m_stageCursor{};
	int m_lastMouseX{}, m_lastMouseY{};
	void updateCrossing(float seconds);
	void updateCarrierGaits(uint64_t deltaMicroseconds);
	void drawCrossing(float viewWidth, float viewHeight);
	std::unique_ptr<field> m_floor;
	std::unique_ptr<GrassBatch> m_grass;
	std::unique_ptr<TitleShadows> m_shadows;
	std::unique_ptr<CShader> m_modelShader;
	std::unique_ptr<HumanActor> m_playerModel;
	std::array<std::unique_ptr<CStaticMeshRenderer>, 7> m_followerRenderers;
	std::array<InsectWalk::Gait, 4> m_carrierGaits;
	std::array<InsectWalk::Gait, 10> m_crossingFollowerGaits;
	std::array<std::unique_ptr<CStaticMeshRenderer>, 5> m_chaseRenderers;
	MoleWalk::Gait m_chaseGait;
	std::unique_ptr<DustParticleSystem> m_dustParticles;
	std::unique_ptr<DirectWrite> m_titleText;
	std::unique_ptr<DirectWrite> m_menuText;
	std::unique_ptr<DirectWrite> m_loadingText;
	float m_textScale{};
	float m_introSeconds{};
	std::array<int, CROSSING_ROUTE_COUNT> m_crossingOrder{0, 1, 2, 3, 4, 5, 6, 7};
	std::mt19937 m_crossingRandom{std::random_device{}()};
	std::size_t m_crossingIndex{};
	float m_crossingSeconds{};
	StartState m_startState{StartState::Idle};
	uint64_t m_loadingMicroseconds{};
};

