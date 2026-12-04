#pragma once
#include <vector>
#include <optional>
#include <algorithm>
#include <cmath>
#include "../system/FloorIntro.h"
#include "../system/commontypes.h"

struct FixedWallSettings
{
    Vector3 position{};
    float rotationY{};
    float width{};
    float height{};
    float depth{};
    bool stoneTexture{};
};

struct BoundaryWallSpan
{
    Vector3 position{};
    float rotationY{};
    float width{};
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
};

// Layout primitives for authored floors. A board fills one quarter of a 50x50 bridge tile.
struct PlayableFloorArea
{
    Vector3 center{};
    float width{};
    float depth{};
};

// Raised land can only be reached by throwing followers onto its top.
// Rendered/collision geometry is also included in the Stage's fixed wall slots.
struct RaisedFloorArea
{
    Vector3 center{};
    float width{};
    float depth{};
    float height{};

    bool contains(const Vector3& position, float margin = 0.0f) const
    {
        return std::abs(position.x - center.x) <= width * 0.5f + margin &&
               std::abs(position.z - center.z) <= depth * 0.5f + margin;
    }

    bool matchesFootprint(float x, float z, float footprintWidth, float footprintDepth) const
    {
        return std::abs(x - center.x) < 0.01f &&
               std::abs(z - center.z) < 0.01f &&
               std::abs(footprintWidth - width) < 0.01f &&
               std::abs(footprintDepth - depth) < 0.01f;
    }
};

struct BridgePuzzleSettings
{
    int id{};                         // Same ID ties a board pile to its bridge.
    Vector3 boardPilePosition{};
    Vector3 deliveryPosition{};       // Safe bank, not the player's base.
    std::vector<Vector3> bridgeTiles{}; // In the order boards are laid.
    int boardsPerTile{ 4 };
};

struct PressureGateSettings
{
    int id{};
    Vector3 switchPosition{};
    float switchSize{ 50.0f };
    int requiredFollowers{ 5 };
    int fixedWallSlot{};              // Gate is a normal fixed wall while closed.

    RaisedFloorArea switchFootprint() const
    {
        return { switchPosition, switchSize, switchSize };
    }
};

struct BreathEnemyPlacement
{
    Vector3 spawnPosition{};
    std::vector<Vector3> patrolDestinations{};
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
    std::vector<BreathEnemyPlacement> breathEnemies{};
    std::vector<PlayableFloorArea> playableFloorAreas{};
    std::vector<RaisedFloorArea> raisedFloorAreas{};
    std::vector<BridgePuzzleSettings> bridgePuzzles{};
    std::vector<PressureGateSettings> pressureGates{};
    std::vector<BoundaryWallSpan> boundaryWallSpans{}; // Empty uses the standard perimeter.
    // ゲームステージ共通のドームライト。位置はマップ反転前のワールド座標。
    inline static const Vector3 DefaultDomePosition{-620.0f, 1600.0f, -420.0f};
    std::optional<Vector3> playerShadowDomePosition{DefaultDomePosition};
    float playerShadowDomeIntensity{0.7f};

    // プレイヤーの周囲に置くスポットライト。位置はマップ反転前のワールド座標。
    float playerSpotRadius{100.0f};
    float playerSpotIntensity{0.45f};
};

inline float stageAimSurfaceHeight(const StageSettings& settings,
    const Vector3& position, float fieldHeight)
{
    for (const auto& area : settings.raisedFloorAreas)
        if (area.contains(position))
            fieldHeight = std::max(fieldHeight, area.height);
    return fieldHeight;
}

// Preserve elevation only while an object is actually on a raised top.
// The flat field still supplies the ordinary ground height.
inline float raisedStageSurfaceHeight(const StageSettings& settings,
    const Vector3& position, float fieldHeight, float edgeClearance = 0.0f)
{
    for (const auto& area : settings.raisedFloorAreas)
        if (position.y >= area.height - 1.0f && area.contains(position, edgeClearance))
            return std::max(fieldHeight, area.height);
    return fieldHeight;
}

class Stage
{
public:
    virtual ~Stage() = default;
    virtual const StageSettings& getSettings() const = 0;
};

// 原点を中心とする4パターン。Xが左右、Zが上下。90度回転はしない。
enum class StageReflection
{
    Original = 0,
    LeftRight = 1,
    UpDown = 2,
    Both = 3
};

inline Vector3 reflectStagePosition(Vector3 position, StageReflection reflection)
{
    if (reflection == StageReflection::LeftRight || reflection == StageReflection::Both)
        position.x = -position.x;
    if (reflection == StageReflection::UpDown || reflection == StageReflection::Both)
        position.z = -position.z;
    return position;
}

// 元のStage定義は保ち、プレイ用の配置を作る。今後のStageも共通でここを通す。
inline StageSettings reflectStageSettings(StageSettings settings, StageReflection reflection)
{
    settings.playerStartPosition = reflectStagePosition(settings.playerStartPosition, reflection);
    if (settings.playerShadowDomePosition)
        settings.playerShadowDomePosition = reflectStagePosition(*settings.playerShadowDomePosition, reflection);
    settings.exitPosition = reflectStagePosition(settings.exitPosition, reflection);
    const bool singleAxis = reflection == StageReflection::LeftRight ||
        reflection == StageReflection::UpDown;
    const auto reflectWall = [&](auto& wall)
    {
        wall.position = reflectStagePosition(wall.position, reflection);
        // 矩形の向きは180度周期。片軸の反転では斜めの壁の傾きも反転する。
        if (singleAxis) wall.rotationY = -wall.rotationY;
    };
    for (auto& wall : settings.boundaryWallSpans) reflectWall(wall);
    for (auto& wall : settings.fixedWalls) reflectWall(wall);
    for (auto& wall : settings.breakableWalls) reflectWall(wall);
    const auto reflectPositions = [&](auto& positions)
    {
        for (auto& position : positions) position = reflectStagePosition(position, reflection);
    };
    reflectPositions(settings.collectibles);
    reflectPositions(settings.enemies);
    reflectPositions(settings.chaseEnemies);
    reflectPositions(settings.chaseRespawnPositions);
    for (auto& breath : settings.breathEnemies)
    {
        breath.spawnPosition = reflectStagePosition(breath.spawnPosition, reflection);
        reflectPositions(breath.patrolDestinations);
    }
    for (auto& route : settings.wanderRoutes) reflectPositions(route);
    for (auto& area : settings.playableFloorAreas)
        area.center = reflectStagePosition(area.center, reflection);
    for (auto& area : settings.raisedFloorAreas)
        area.center = reflectStagePosition(area.center, reflection);
    for (auto& bridge : settings.bridgePuzzles)
    {
        bridge.boardPilePosition = reflectStagePosition(bridge.boardPilePosition, reflection);
        bridge.deliveryPosition = reflectStagePosition(bridge.deliveryPosition, reflection);
        reflectPositions(bridge.bridgeTiles);
    }
    for (auto& gate : settings.pressureGates)
        gate.switchPosition = reflectStagePosition(gate.switchPosition, reflection);
    return settings;
}
