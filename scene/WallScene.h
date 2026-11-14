#pragma once
#include <memory>
#include <random>
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "../system/SceneClassFactory.h"
#include "../system/IScene.h"
#include "../system/C3DShape.h"
#include "../system/camera.h"
#include "../system/collision.h"
#include "../system/CollisionParticleSystem.h"
#include "../system/CSprite.h"
#include "../system/DirectWrite.h"
#include "../system/Timer.h"
#include "../system/DeliveryRewardNotice.h"
#include "../system/HumanActor.h"
#include "../gameobject/player.h"
#include "../gameobject/field.h"
#include "../gameobject/wall.h"
#include "../gameobject/enemy.h"
#include "../gameobject/ChaseEnemy.h"
#include "../gameobject/BreathEnemy.h"
#include "../system/FollowerEscape.h"
#include "../gameobject/FollowerCar.h"
#include "../gameobject/CollectibleItem.h"
#include "../system/TransportNavigation.h"
#include "../system/EnemyNavigation.h"
#include "Stage.h"

struct WallData;

class WallScene : public IScene
{
public:
	static constexpr int BOUNDARY_WALL_COUNT = 4;
	static constexpr int FIXED_INTERIOR_WALL_COUNT = 31;
	static constexpr int BREAKABLE_WALL_COUNT = 12;
	static constexpr int BREAKABLE_WALL_FIRST_INDEX =
		BOUNDARY_WALL_COUNT + FIXED_INTERIOR_WALL_COUNT;
	static constexpr uint8_t WALLNUM = static_cast<uint8_t>(
		BOUNDARY_WALL_COUNT +
		FIXED_INTERIOR_WALL_COUNT +
		BREAKABLE_WALL_COUNT);
	static constexpr int FOLLOWER_CAR_INITIAL_COUNT = 20;
	// 待機・運搬・戦闘・逃走中も含めた、生存フォロワーの上限。
	static constexpr int FOLLOWER_CAR_MAX_COUNT = 50;
	static constexpr int COLLECTIBLE_ITEM_COUNT = 7;

	explicit WallScene();
	void update(uint64_t deltatime) override;
	void draw(uint64_t deltatime) override;
	void init() override;
	void dispose() override;

	player* getplayer() {
		return m_player.get();
	}

	Camera* getcamera() {
		return &m_camera;
	}

	void DebugWalls();
	void DebugFreeCamera();
	void DebugField();
	void DebugFieldUnduration();

private:
	void drawPlayerSettings();
	GM31::GE::Collision::BoundingCapsule getPlayerCollisionCapsule(const Vector3& feet, float scale) const;
	GM31::GE::Collision::BoundingSphere getPlayerFootprint() const;
	void drawTimer();
	void drawResult();
	bool updatePauseMenu();
	void drawPauseMenu();
	void restartCurrentStage();
    void drawPlayerHealth();
    void updatePlayerContactDamage(const GM31::GE::Collision::BoundingCapsule& beforePlayer,
        const std::vector<TransportNavigation::Wall>& walls);
	void drawFollowerCount();
	void drawDeliveryRewards();
	void updateRewardLaunches(uint64_t deltaMicroseconds);
	int updateFollowerThrow(uint64_t deltatime, float distanceMoved, const std::vector<WallData>& walls,
		bool isGameplayMouseInput, bool leftPressed, bool leftReleased);
	bool canThrowFollower(int followerIndex) const;
	Vector3 getHeldFollowerPosition() const;
	SRT getFollowerContactSRT(size_t followerIndex) const;
	bool getFollowerDrawSRT(size_t followerIndex, SRT& pose) const;
	size_t getLivingFollowerCount() const;
	void removeFollower(size_t followerIndex);
	void releaseCombatFollower(size_t followerIndex, bool waitingForRecall);
    void startFollowerEscape(size_t followerIndex);
    void advanceFollowerEscapeTimers(uint64_t deltaMicroseconds);
	void updateAttachedFollowerAttacks(uint64_t deltaMicroseconds);
	void damageEnemy(size_t bossIndex, float damage);
	void damageBreakableWall(size_t wallSlot, float damage);
	bool removeFollowerTouchingChaseEnemy(size_t followerIndex,
		const GM31::GE::Collision::BoundingSphere& before,
		const GM31::GE::Collision::BoundingSphere& after,
		const std::vector<TransportNavigation::Wall>& walls);
	void drawCollectionProgress();
	size_t getDeliveredItemCount() const;
	bool tryFinishGame(bool requestedByPlayer = false);
	void resetGame();
	void initializeStage0();
	void initializeStage1();
	void initializeStage2();
	void initializeStage3();
	void initializeStage4();
	void initializeStage5();
	void initializeStage(std::unique_ptr<Stage> stage, bool chooseReflection = true);
	bool startStage(int stageNumber, bool carryFollowers = false);
	bool isStageExitUnlocked() const;
	bool isPlayerTouchingStageExit() const;
	void drawStageExit();
	void drawStageExitConfirmation();
	void updateGameplayCamera(uint64_t deltaMicroseconds, bool snap = false);
	void drawFloorIntro();
	void respondToStageExitConfirmation(bool proceed);
	// 地下1階→2階→3階→4階→5階の順に進む。
	static constexpr int START_STAGE_NUMBER = 1;
	static constexpr int FINAL_STAGE_NUMBER = 5;
	using StageInitializer = void (WallScene::*)();
	std::array<StageInitializer, FINAL_STAGE_NUMBER + 1> m_stageInitializers
	{
		&WallScene::initializeStage0,
		&WallScene::initializeStage1,
		&WallScene::initializeStage2,
		&WallScene::initializeStage3,
		&WallScene::initializeStage4,
		&WallScene::initializeStage5
	};
	std::unique_ptr<Stage> m_stage;
	// Stageは元の配置。描画・当たり判定・経路探索には反転済みの配置を使う。
	StageSettings m_stageSettings{};
	StageReflection m_stageReflection{ StageReflection::Original };
	std::mt19937 m_stageRandom{ std::random_device{}() };
	int m_stageNumber{ START_STAGE_NUMBER };
	int m_stageStartingFollowerCount{ FOLLOWER_CAR_INITIAL_COUNT };
	size_t m_stageStartingFollowersAdded{};
	Vector3 m_stageExitPosition{150.0f, 0.0f, -250.0f};
	float m_stageExitRadius{32.0f};
	bool m_exitConfirmationOpen{ false };
	bool m_exitConfirmationDismissed{ false };
	bool m_exitConfirmationProceed{ true };
	int m_exitConfirmationMouseX{};
	int m_exitConfirmationMouseY{};

	void spawnFollowerCars(int count, const Vector3& center,
		const Vector3& rotation, bool waitingForRecall);

	bool m_isTitle = true;
	bool m_isResult{ false };
	bool m_isClear{ false };
	bool m_isPaused{ false };
	int m_pauseMenuSelection{ 0 };
	int m_pauseMouseX{};
	int m_pauseMouseY{};
	Timer m_gameTimer;
	DeliveryRewardNotice m_deliveryRewardNotice;
	static constexpr uint64_t REWARD_LAUNCH_DURATION_MICROSECONDS = 380000;
	FloorIntro m_floorIntro;
	float m_floorIntroFontSize{0.0f};
	size_t m_totalCollectibleItemCount{};
	size_t m_resultCollectedItemCount{};
	// プレイ開始から運搬報酬で実際に追加した台数。初期車両・階層移動時の再配置は含めない。
	size_t m_totalFollowersAdded{};
	float m_resultDisplayFontSize{0.0f};
	std::unique_ptr<DirectWrite> m_timerTextRenderer;
	std::unique_ptr<DirectWrite> m_timerRewardTextRenderer;
	std::unique_ptr<DirectWrite> m_followerRewardTextRenderer;
	std::unique_ptr<DirectWrite> m_followerCountTextRenderer;
	std::unique_ptr<DirectWrite> m_collectionProgressTextRenderer;
	std::unique_ptr<DirectWrite> m_resultTextRenderer;
	std::unique_ptr<DirectWrite> m_resultDisplayTextRenderer;
	std::unique_ptr<DirectWrite> m_floorIntroTextRenderer;
	std::unique_ptr<CSprite> m_titleSprite;
	std::unique_ptr<DirectWrite> m_collectibleTextRenderer;

	Camera m_camera;									// プレイヤー追従カメラ
	bool m_isTopDownCamera{};				// Cキーで切り替える見下ろし視点
	float m_topDownCameraAngleDegrees{ 0.0f };	// 見下ろし角度（90度に近いほど真上）
	float m_pendingTopDownCameraWheelSteps{ 0.0f };	// 描画側で取得し、次の更新で使うホイール量
	std::array<std::unique_ptr<Segment>, 3> m_segments;	// ローカル軸表示用線分

	std::unique_ptr<player>	m_player;			//	プレイヤ
	HumanActor m_playerModel;
	static constexpr float DEFAULT_PLAYER_MODEL_SCALE = 0.6f;
	float m_playerModelScale{DEFAULT_PLAYER_MODEL_SCALE};
	float m_playerCollisionScale{DEFAULT_PLAYER_MODEL_SCALE}; // 壁判定へ反映済みの合計倍率。
	float m_requestedPlayerCollisionScale{1.0f};
	bool m_playerSettingsOpen{};
	bool m_showPlayerCollision{};
	Vector3 m_playerRespawnPosition{};
	std::unique_ptr<field>	m_field;			//	フィールド
	std::array<std::unique_ptr<wall>, WALLNUM>	m_walls;	//	ｗａｌｌ
	std::array<float, BREAKABLE_WALL_COUNT> m_breakableWallHealth{};

	// 将来追加する敵AIと、現在プレイヤーへ追従する車を別管理する。
	std::vector<std::unique_ptr<enemy>> m_enemies;
	// 体力・ダメージ・運搬総数から独立した、常時プレイヤーを追う敵。
	std::vector<std::unique_ptr<ChaseEnemy>> m_chaseEnemies;
	// 消滅した車の枠はnullptrにし、運搬・照準・敵が参照する番号を保つ。
	std::vector<std::unique_ptr<FollowerCar>> m_followerCars;
	std::vector<std::unique_ptr<CollectibleItem>> m_collectibleItems;
	std::vector<TransportNavigation::Route> m_collectibleTransportRoutes;

	std::vector<EnemyNavigation::ChaseRoute> m_enemyChaseRoutes;
	std::vector<uint8_t> m_playerEnemyCollisionStates;	// 将来の敵との接触状態

	// 大型追跡敵ごとの体力と、被弾直後に赤く残す表示用体力。
	std::vector<float> m_bossEnemyHealth{};
	std::vector<float> m_bossEnemyDamageBarHealth{};
	std::vector<float> m_bossEnemyDamageBarDelay{};
	// -2: 未発見、-1: プレイヤー、0以上: 追跡中のフォロワー番号。
	std::vector<int> m_bossEnemyTargetIndices{};

	std::array<uint8_t, WALLNUM> m_playerWallCollisionStates{};	// プレイヤーと各壁の前フレーム接触状態

	struct FollowerCarState
	{
		bool isThrown{ false };
		bool isWaitingForRecall{ false };
		uint64_t rewardLaunchRemainingMicroseconds{};
		bool isLaunchingReward() const { return rewardLaunchRemainingMicroseconds > 0; }
        bool isFleeing{ false };
        Vector3 fleeDirection{};
        uint64_t fleeRemainingMicroseconds{};
		int attachedCollectibleIndex{ -1 };
		int attachedEnemyIndex{ -1 };
		int attachedBreakableWallSlot{ -1 };
		Vector3 combatAttachmentOffset{};
		uint64_t attackElapsedMicroseconds{};
		// 1回の投擲で、各大型敵へ重複ダメージを与えないための記録。
		std::vector<bool> hasDamagedBossThisThrow{};
		// 1回の投擲で、各破壊壁へ重複ダメージを与えないための記録。
		std::array<bool, BREAKABLE_WALL_COUNT>
			hasDamagedBreakableWallThisThrow{};
		Vector3 throwVelocity{ 0, 0, 0 };
		float throwTime{ 0.0f };
	};

	// 納品報酬で増える車と同じ台数を保つ。既存車のインデックスは変更しない。
	std::vector<FollowerCarState> m_followerCarStates;
	std::vector<int> m_followerAvoidSides;	// フォロワーごとの壁回避方向（-1:右、0:なし、1:左）

	// 赤い近距離サークルは常時表示し、右ボタン中は青い遠距離サークルをマウス位置へ表示する。
	bool m_isAimingThrow{ false };
	bool m_isThrowRangeVisible{ true };
	bool m_isRecallRangeVisible{ false };
	int m_aimedFollowerIndex{ -1 };
	int m_throwingFollowerIndex{ -1 };
	Vector3 m_committedThrowAim{};
	Vector3 m_requestedThrowAim{};
	Vector3 m_heldFollowerPosition{};
	bool m_hasQueuedThrow{};
	Vector3 m_throwAimPosition{ 0, 0, 0 };
	Vector3 m_recallAimPosition{ 0, 0, 0 };

	CollisionParticleSystem m_collisionParticles;

	GM31::GE::Collision::BoundingSphere m_carLocalSphere{};
	GM31::GE::Collision::BoundingSphere m_localbscollectible{};

};

REGISTER_CLASS(WallScene)
