#include "Stage2.h"

namespace
{
    // 地下2階の開始演出。秒数・文字サイズ・背景の暗さを調整する。
    const FloorIntroSettings STAGE2_INTRO_SETTINGS{0.6f, 1.0f, 0.6f, 72.0f, 0.35f};

    // map_5.2.png。Xは右、Zは下、1マス50。壊せる壁だけ厚さ25。
    const std::vector<FixedWallSettings> STAGE2_FIXED_WALL_SETTINGS
    {
        // X: -400 .. -50, Z: -400 .. -350
        { Vector3(-225.0f, 0.0f, -375.0f), 0.0f, 350.0f, 100.0f, 50.0f },
        // X: 50 .. 400, Z: -400 .. -350
        { Vector3(225.0f, 0.0f, -375.0f), 0.0f, 350.0f, 100.0f, 50.0f },
        // X: -400 .. -350, Z: -350 .. -100
        { Vector3(-375.0f, 0.0f, -225.0f), PI * 0.5f, 250.0f, 100.0f, 50.0f },
        // X: -200 .. -150, Z: -350 .. 0
        { Vector3(-175.0f, 0.0f, -175.0f), PI * 0.5f, 350.0f, 100.0f, 50.0f },
        // X: 150 .. 200, Z: -350 .. 0
        { Vector3(175.0f, 0.0f, -175.0f), PI * 0.5f, 350.0f, 100.0f, 50.0f },
        // X: 350 .. 400, Z: -350 .. -100
        { Vector3(375.0f, 0.0f, -225.0f), PI * 0.5f, 250.0f, 100.0f, 50.0f },
        // X: -150 .. -50, Z: -200 .. -100
        { Vector3(-100.0f, 0.0f, -150.0f), 0.0f, 100.0f, 100.0f, 100.0f },
        // X: 50 .. 150, Z: -200 .. -100
        { Vector3(100.0f, 0.0f, -150.0f), 0.0f, 100.0f, 100.0f, 100.0f },
        // X: -350 .. -200, Z: -150 .. -100
        { Vector3(-275.0f, 0.0f, -125.0f), 0.0f, 150.0f, 100.0f, 50.0f },
        // X: 200 .. 350, Z: -150 .. -100
        { Vector3(275.0f, 0.0f, -125.0f), 0.0f, 150.0f, 100.0f, 50.0f },
        // X: -250 .. -200, Z: -100 .. 0
        { Vector3(-225.0f, 0.0f, -50.0f), PI * 0.5f, 100.0f, 100.0f, 50.0f },
        // X: 200 .. 250, Z: -100 .. 0
        { Vector3(225.0f, 0.0f, -50.0f), PI * 0.5f, 100.0f, 100.0f, 50.0f },
        // X: -250 .. -150, Z: 100 .. 250
        { Vector3(-200.0f, 0.0f, 175.0f), PI * 0.5f, 150.0f, 100.0f, 100.0f },
        // X: 150 .. 250, Z: 100 .. 250
        { Vector3(200.0f, 0.0f, 175.0f), PI * 0.5f, 150.0f, 100.0f, 100.0f },
        // X: -400 .. -250, Z: 200 .. 250
        { Vector3(-325.0f, 0.0f, 225.0f), 0.0f, 150.0f, 100.0f, 50.0f },
        // X: -150 .. -50, Z: 200 .. 300
        { Vector3(-100.0f, 0.0f, 250.0f), 0.0f, 100.0f, 100.0f, 100.0f },
        // X: 50 .. 150, Z: 200 .. 300
        { Vector3(100.0f, 0.0f, 250.0f), 0.0f, 100.0f, 100.0f, 100.0f },
        // X: 250 .. 400, Z: 200 .. 250
        { Vector3(325.0f, 0.0f, 225.0f), 0.0f, 150.0f, 100.0f, 50.0f },
        // X: -400 .. -350, Z: 250 .. 400
        { Vector3(-375.0f, 0.0f, 325.0f), PI * 0.5f, 150.0f, 100.0f, 50.0f },
        // X: 350 .. 400, Z: 250 .. 400
        { Vector3(375.0f, 0.0f, 325.0f), PI * 0.5f, 150.0f, 100.0f, 50.0f },
        // X: -150 .. -100, Z: 300 .. 400
        { Vector3(-125.0f, 0.0f, 350.0f), PI * 0.5f, 100.0f, 100.0f, 50.0f },
        // X: 100 .. 150, Z: 300 .. 400
        { Vector3(125.0f, 0.0f, 350.0f), PI * 0.5f, 100.0f, 100.0f, 50.0f },
        // X: -350 .. -150, Z: 350 .. 400
        { Vector3(-250.0f, 0.0f, 375.0f), 0.0f, 200.0f, 100.0f, 50.0f },
        // X: 150 .. 350, Z: 350 .. 400
        { Vector3(250.0f, 0.0f, 375.0f), 0.0f, 200.0f, 100.0f, 50.0f },
    };

    const std::vector<BreakableWallSettings> STAGE2_BREAKABLE_WALL_SETTINGS
    {
        // X: -100 .. -50, Z: -500 .. -400
        { Vector3(-75.0f, 0.0f, -450.0f), PI * 0.5f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        // X: 50 .. 100, Z: -500 .. -400
        { Vector3(75.0f, 0.0f, -450.0f), PI * 0.5f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        // X: -50 .. 50, Z: -400 .. -350
        { Vector3(0.0f, 0.0f, -375.0f), 0.0f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        // X: -500 .. -400, Z: -150 .. -100
        { Vector3(-450.0f, 0.0f, -125.0f), 0.0f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        // X: 400 .. 500, Z: -150 .. -100
        { Vector3(450.0f, 0.0f, -125.0f), 0.0f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        // X: -500 .. -400, Z: 200 .. 250
        { Vector3(-450.0f, 0.0f, 225.0f), 0.0f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        // X: 400 .. 500, Z: 200 .. 250
        { Vector3(450.0f, 0.0f, 225.0f), 0.0f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        // X: -150 .. -100, Z: 400 .. 500
        { Vector3(-125.0f, 0.0f, 450.0f), PI * 0.5f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        // X: 100 .. 150, Z: 400 .. 500
        { Vector3(125.0f, 0.0f, 450.0f), PI * 0.5f, 100.0f, 100.0f, 25.0f,30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
    };

    const std::vector<Vector3> STAGE2_COLLECTIBLE_START_POSITIONS
    {
        Vector3(0.0f, 0.0f, -250.0f),
        Vector3(-450.0f, 0.0f, 50.0f),
        Vector3(450.0f, 0.0f, 50.0f),
        Vector3(0.0f, 0.0f, 100.0f)
    };
    const std::vector<Vector3> STAGE2_ENEMY_START_POSITIONS{};
    // 初回のChaseEnemyを1体配置。再出現候補は下の配列で指定。
    const std::vector<Vector3> STAGE2_CHASE_ENEMY_START_POSITIONS
    {
        Vector3(450.0f, 0.0f, -50.0f)
    };
    // 添付マップの青い六角形。階ごとのランダム再出現位置。
    const std::vector<Vector3> STAGE2_CHASE_RESPAWN_POSITIONS
    {
        Vector3(450.0f, 0.0f, -50.0f),
        Vector3(-100.0f, 0.0f, -300.0f),
        Vector3(-450.0f, 0.0f, 150.0f),
    };

}

Stage2::Stage2()
    : m_settings{
        2, Vector3(0.0f, 0.0f, 400.0f), Vector3(0.0f, 0.0f, -450.0f), 32.0f,
        STAGE2_FIXED_WALL_SETTINGS, STAGE2_BREAKABLE_WALL_SETTINGS,
        STAGE2_COLLECTIBLE_START_POSITIONS, STAGE2_ENEMY_START_POSITIONS,
        STAGE2_CHASE_ENEMY_START_POSITIONS
    }
{
    m_settings.intro = STAGE2_INTRO_SETTINGS;
    m_settings.chaseRespawnPositions = STAGE2_CHASE_RESPAWN_POSITIONS;
}
