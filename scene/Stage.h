#pragma once
#include <vector>
#include "../system/FloorIntro.h"
#include "../system/commontypes.h"

struct FixedWallSettings
{
    Vector3 position{};
    float rotationY{};
    float width{};
    float height{};
    float depth{};
};

struct BreakableWallSettings
{
    Vector3 position{};
    float rotationY{};
    float width{};
    float height{};
    float depth{};
    int durability{};
    int hitsPerHeightStage{};
    Color color{};
};

// 各ステージの配置。ゲーム進行・運搬・戦闘の状態はWallSceneが管理する。
struct StageSettings
{
    int number;
    Vector3 playerStartPosition;
    Vector3 exitPosition;
    float exitRadius;
    std::vector<FixedWallSettings> fixedWalls;
    std::vector<BreakableWallSettings> breakableWalls;
    std::vector<Vector3> collectibles;
    std::vector<Vector3> enemies;
    std::vector<Vector3> chaseEnemies;
    FloorIntroSettings intro{};
    std::vector<std::vector<Vector3>> wanderRoutes{};
    // 青い六角形。敵の数とは別に、再出現先の候補を指定する。
    std::vector<Vector3> chaseRespawnPositions{};
};

class Stage
{
public:
    virtual ~Stage() = default;
    virtual const StageSettings& getSettings() const = 0;
};
