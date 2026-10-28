#include "Stage5.h"

namespace
{
    // 地下5階の開始演出。秒数・文字サイズ・背景の暗さをここで調整する。
    const FloorIntroSettings STAGE5_INTRO_SETTINGS{0.6f, 1.0f, 0.6f, 72.0f, 0.35f};

    // map_5.png: Xは右、Zは下、1マス50。未着色の白いマスも固定壁にする。
    // 隣り合う黒・白マスを矩形にまとめ、見た目と当たり判定を合わせる。
    const std::vector<FixedWallSettings> STAGE5_FIXED_WALL_SETTINGS
    {
        // X: -500 .. -400, Z: -500 .. 500
        { Vector3(-450.0f, 0.0f, 0.0f), PI * 0.5f, 1000.0f, 100.0f, 100.0f },
        // X: 400 .. 500, Z: -500 .. 500
        { Vector3(450.0f, 0.0f, 0.0f), PI * 0.5f, 1000.0f, 100.0f, 100.0f },
        // X: -400 .. 400, Z: 400 .. 500
        { Vector3(0.0f, 0.0f, 450.0f), 0.0f, 800.0f, 100.0f, 100.0f },
        // X: -300 .. 400, Z: -500 .. -400
        { Vector3(50.0f, 0.0f, -450.0f), 0.0f, 700.0f, 100.0f, 100.0f },
        // X: -150 .. 300, Z: -300 .. -250
        { Vector3(75.0f, 0.0f, -275.0f), 0.0f, 450.0f, 100.0f, 50.0f },
        // X: -300 .. -250, Z: -400 .. -100
        { Vector3(-275.0f, 0.0f, -250.0f), PI * 0.5f, 300.0f, 100.0f, 50.0f },
        // X: -300 .. -250, Z: 0 .. 300
        { Vector3(-275.0f, 0.0f, 150.0f), PI * 0.5f, 300.0f, 100.0f, 50.0f },
        // X: 250 .. 300, Z: 0 .. 300
        { Vector3(275.0f, 0.0f, 150.0f), PI * 0.5f, 300.0f, 100.0f, 50.0f },
        // X: -250 .. -50, Z: 250 .. 300
        { Vector3(-150.0f, 0.0f, 275.0f), 0.0f, 200.0f, 100.0f, 50.0f },
        // X: 50 .. 250, Z: 250 .. 300
        { Vector3(150.0f, 0.0f, 275.0f), 0.0f, 200.0f, 100.0f, 50.0f },
        // X: -150 .. -100, Z: -250 .. -100
        { Vector3(-125.0f, 0.0f, -175.0f), PI * 0.5f, 150.0f, 100.0f, 50.0f },
        // X: 250 .. 300, Z: -250 .. -100
        { Vector3(275.0f, 0.0f, -175.0f), PI * 0.5f, 150.0f, 100.0f, 50.0f },
        // X: 0 .. 150, Z: -150 .. -100
        { Vector3(75.0f, 0.0f, -125.0f), 0.0f, 150.0f, 100.0f, 50.0f },
        // X: -150 .. -100, Z: 0 .. 150
        { Vector3(-125.0f, 0.0f, 75.0f), PI * 0.5f, 150.0f, 100.0f, 50.0f },
        // X: 100 .. 150, Z: 0 .. 150
        { Vector3(125.0f, 0.0f, 75.0f), PI * 0.5f, 150.0f, 100.0f, 50.0f },
        // X: -100 .. -50, Z: 100 .. 150
        { Vector3(-75.0f, 0.0f, 125.0f), 0.0f, 50.0f, 100.0f, 50.0f },
        // X: 50 .. 100, Z: 100 .. 150
        { Vector3(75.0f, 0.0f, 125.0f), 0.0f, 50.0f, 100.0f, 50.0f },
    };

    // 壊せる壁は元のマスの中心線に置き、厚さ25を維持する。
    const std::vector<BreakableWallSettings> STAGE5_BREAKABLE_WALL_SETTINGS
    {
        { Vector3(-350.0f, 0.0f, -375.0f), 0.0f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        { Vector3(-275.0f, 0.0f, -50.0f), PI * 0.5f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        { Vector3(-125.0f, 0.0f, -50.0f), PI * 0.5f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        { Vector3(125.0f, 0.0f, -50.0f), PI * 0.5f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        { Vector3(275.0f, 0.0f, -50.0f), PI * 0.5f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        { Vector3(0.0f, 0.0f, 125.0f), 0.0f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
        { Vector3(0.0f, 0.0f, 275.0f), 0.0f, 100.0f, 100.0f, 25.0f, 30, 10, Color(0.55f, 0.55f, 0.55f, 1.0f) },
    };

    // 黄色い星。初期収集物4個。
    const std::vector<Vector3> STAGE5_COLLECTIBLE_START_POSITIONS
    {
        Vector3(-350.0f, 0.0f, -300.0f),
        Vector3(-200.0f, 0.0f, 100.0f),
        Vector3(200.0f, 0.0f, 200.0f),
        Vector3(350.0f, 0.0f, 350.0f),
    };

    // 赤いひし形。通常敵2体。
    const std::vector<Vector3> STAGE5_ENEMY_START_POSITIONS
    {
        Vector3(-350.0f, 0.0f, -150.0f),
        Vector3(350.0f, 0.0f, 150.0f),
    };

    // 水色のひし形。ブレスエネミー4体。
    const std::vector<Vector3> STAGE5_BREATH_ENEMY_START_POSITIONS
    {
        Vector3(200.0f, 0.0f, -200.0f),
        Vector3(-200.0f, 0.0f, -50.0f),
        Vector3(350.0f, 0.0f, 50.0f),
        Vector3(-100.0f, 0.0f, 350.0f),
    };

    // ChaseEnemyは初回1体。青い六角形からランダムに再出現する。
    const std::vector<Vector3> STAGE5_CHASE_ENEMY_START_POSITIONS
    {
        Vector3(-100.0f, 0.0f, -350.0f),
    };

    // 青い六角形3か所。
    const std::vector<Vector3> STAGE5_CHASE_RESPAWN_POSITIONS
    {
        Vector3(-100.0f, 0.0f, -350.0f),
        Vector3(350.0f, 0.0f, -250.0f),
        Vector3(-350.0f, 0.0f, 250.0f),
    };

}

Stage5::Stage5()
    : m_settings{
        5, Vector3(0.0f, 0.0f, 0.0f), Vector3(-350.0f, 0.0f, -450.0f), 32.0f,
        STAGE5_FIXED_WALL_SETTINGS, STAGE5_BREAKABLE_WALL_SETTINGS,
        STAGE5_COLLECTIBLE_START_POSITIONS, STAGE5_ENEMY_START_POSITIONS,
        STAGE5_CHASE_ENEMY_START_POSITIONS
    }
{
    m_settings.intro = STAGE5_INTRO_SETTINGS;
    m_settings.chaseRespawnPositions = STAGE5_CHASE_RESPAWN_POSITIONS;
    m_settings.breathEnemies = STAGE5_BREATH_ENEMY_START_POSITIONS;
}
