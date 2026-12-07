#include "Stage5.h"
#include "../gameobject/WanderEnemy.h"
#include <array>

namespace
{
	// 地下5階の開始表示。秒数・文字サイズ・背景の暗さをここで調整する。
	const FloorIntroSettings STAGE5_INTRO_SETTINGS
	{
		0.6f,  // fadeInSeconds: フェードイン（秒）
		1.0f,  // holdSeconds: 完全に表示する時間（秒）
		0.6f,  // fadeOutSeconds: フェードアウト（秒）
		72.0f, // fontSize: 文字の大きさ
		0.35f  // backgroundOpacity: 背景の暗さ（0〜1）
	};

	// =========================================================
	// 固定壁
	// =========================================================
	const std::vector<FixedWallSettings> STAGE5_FIXED_WALL_SETTINGS
	{
		// X: -300 .. -200, Z: -500 .. -300
		{ Vector3(-250.0f, 0.0f, -400.0f), PI * 0.5f,200.0f, 100.0f, 100.0f },
		// X: 0 .. 50, Z: -500 .. -350
		{ Vector3(25.0f, 0.0f, -425.0f), PI * 0.5f,150.0f, 100.0f, 50.0f },
		// X: -100 .. 0, Z: -400 .. -350
		{ Vector3(-50.0f, 0.0f, -375.0f), 0.0f,100.0f, 100.0f, 50.0f },
		// X: 150 .. 200, Z: -400 .. -50
		{ Vector3(175.0f, 0.0f, -225.0f), PI * 0.5f,350.0f, 100.0f, 50.0f },
		// X: -500 .. -400, Z: -200 .. -100
		{ Vector3(-450.0f, 0.0f, -150.0f), 0.0f,100.0f, 100.0f, 100.0f },
		// X: -300 .. -200, Z: -200 .. -100
		{ Vector3(-250.0f, 0.0f, -150.0f), 0.0f,100.0f, 100.0f, 100.0f },
		// X: 200 .. 300, Z: -200 .. -100
		{ Vector3(250.0f, 0.0f, -150.0f), 0.0f,100.0f, 100.0f, 100.0f },
		// X: 400 .. 500, Z: -200 .. -100
		{ Vector3(450.0f, 0.0f, -150.0f), 0.0f,100.0f, 100.0f, 100.0f },
		// X: -200 .. -50, Z: -150 .. -100
		{ Vector3(-125.0f, 0.0f, -125.0f), 0.0f,150.0f, 100.0f, 50.0f },
		// X: 50 .. 150, Z: -150 .. -100
		{ Vector3(100.0f, 0.0f, -125.0f), 0.0f,100.0f, 100.0f, 50.0f },
		// X: -250 .. -150, Z: -100 .. 0
		{ Vector3(-200.0f, 0.0f, -50.0f), 0.0f,100.0f, 100.0f, 100.0f },
		// X: 200 .. 250, Z: -100 .. -50
		{ Vector3(225.0f, 0.0f, -75.0f), 0.0f,50.0f, 100.0f, 50.0f },
		// X: 150 .. 250, Z: 50 .. 200
		{ Vector3(200.0f, 0.0f, 125.0f), PI * 0.5f,150.0f, 100.0f, 100.0f },
		// X: -250 .. -150, Z: 100 .. 200
		{ Vector3(-200.0f, 0.0f, 150.0f), 0.0f,100.0f, 100.0f, 100.0f },
		// X: 250 .. 300, Z: 100 .. 200
		{ Vector3(275.0f, 0.0f, 150.0f), PI * 0.5f,100.0f, 100.0f, 50.0f },
		// X: 400 .. 500, Z: 100 .. 200
		{ Vector3(450.0f, 0.0f, 150.0f), 0.0f,100.0f, 100.0f, 100.0f },
		// X: -500 .. -450, Z: 150 .. 200
		{ Vector3(-475.0f, 0.0f, 175.0f), 0.0f,50.0f, 100.0f, 50.0f },
		// X: -350 .. -250, Z: 150 .. 200
		{ Vector3(-300.0f, 0.0f, 175.0f), 0.0f,100.0f, 100.0f, 50.0f },
		// X: -200 .. -50, Z: 200 .. 300
		{ Vector3(-125.0f, 0.0f, 250.0f), 0.0f,150.0f, 100.0f, 100.0f },
		// X: 50 .. 200, Z: 200 .. 300
		{ Vector3(125.0f, 0.0f, 250.0f), 0.0f,150.0f, 100.0f, 100.0f },
		// X: -200 .. -100, Z: 300 .. 350
		{ Vector3(-150.0f, 0.0f, 325.0f), 0.0f,100.0f, 100.0f, 50.0f },
		// X: 100 .. 200, Z: 300 .. 350
		{ Vector3(150.0f, 0.0f, 325.0f), 0.0f,100.0f, 100.0f, 50.0f },
		// X: -200 .. -100, Z: 450 .. 500
		{ Vector3(-150.0f, 0.0f, 475.0f), 0.0f,100.0f, 100.0f, 50.0f },
		// X: 100 .. 200, Z: 450 .. 500
		{ Vector3(150.0f, 0.0f, 475.0f), 0.0f,100.0f, 100.0f, 50.0f },
	};


	// =========================================================
	// 壊せる壁
	// =========================================================
	const std::vector<BreakableWallSettings> STAGE5_BREAKABLE_WALL_SETTINGS
	{
		// X: 150 .. 200, Z: -500 .. -400
		{ Vector3(175.0f, 0.0f, -450.0f), PI * 0.5f,100.0f, 100.0f, 25.0f,30, 10 },
		// X: -200 .. -100, Z: -400 .. -350
		{ Vector3(-150.0f, 0.0f, -375.0f), 0.0f,100.0f, 100.0f, 25.0f,30, 10 },
		// X: 50 .. 150, Z: -400 .. -350
		{ Vector3(100.0f, 0.0f, -375.0f), 0.0f,100.0f, 100.0f, 25.0f,30, 10 },
		// X: -50 .. 50, Z: -150 .. -100
		{ Vector3(0.0f, 0.0f, -125.0f), 0.0f,100.0f, 100.0f, 25.0f,30, 10 },
		// X: -200 .. -150, Z: 0 .. 100
		{ Vector3(-175.0f, 0.0f, 50.0f), PI * 0.5f,100.0f, 100.0f, 25.0f,30, 10 },
		// X: 300 .. 400, Z: 150 .. 200
		{ Vector3(350.0f, 0.0f, 175.0f), 0.0f,100.0f, 100.0f, 25.0f,30, 10 },
	};


	// =========================================================
	// 運搬物
	// 黄色い星
	// =========================================================
	const std::vector<Vector3> STAGE5_COLLECTIBLE_START_POSITIONS
	{
		Vector3(-450.0f, 28.0f, -450.0f),
		Vector3(100.0f, 0.0f, -450.0f),
		Vector3(450.0f, 28.0f, -450.0f),

		Vector3(450.0f, 0.0f, 50.0f),

		Vector3(-400.0f, 0.0f, 300.0f),
		Vector3(-300.0f, 0.0f, 400.0f),
	};


	// =========================================================
	// 通常敵
	// 赤いひし形
	// =========================================================
	const std::vector<Vector3> STAGE5_ENEMY_START_POSITIONS
	{
		Vector3(50.0f, 0.0f, -250.0f),




		Vector3(300.0f, 0.0f, 400.0f),
	};


	// =========================================================
	// ChaseEnemy
	// 青い六角形（赤い六角形の巡回路はWanderEnemy.cpp）
	// =========================================================
	const std::vector<Vector3> STAGE5_CHASE_ENEMY_START_POSITIONS
	{
		Vector3(450.0f, 0.0f, 450.0f),
	};
    // 添付マップの青い六角形。階ごとのランダム再出現位置。
    const std::vector<Vector3> STAGE5_CHASE_RESPAWN_POSITIONS
    {
        Vector3(450.0f, 0.0f, 450.0f),
        Vector3(-450.0f, 0.0f, -350.0f),
        Vector3(450.0f, 0.0f, -50.0f),
        Vector3(-450.0f, 0.0f, 450.0f),
    };

    // map_5(1).webpの50単位のマス。橋は完成するまで奈落として扱う。
    const std::array<const char*, 20> STAGE5_GRID{{
        "HHGG##GGGG#GGSGGGGHH",
        "HHGG##GGGG#GGSGGGGHH",
        "GGGG##SS###SS#GGGGGG",
        "GGGG##GGGGGGG#GGGGGG",
        "GGGGGGGGGGGGG#GGGGGG",
        "GGGGGGGGGGGGG#PGGGGG",
        "##GG##GGGGGGG###BB##",
        "##GG#####SS#####BB##",
        "GGGGG##GGGGGG##GGGGG",
        "GGGGG##GGGGGGBBGGGGG",
        "GGGGGGSGGGGGGBBGGGGG",
        "GGGGGGSGGGGGG##GGGGG",
        "GGGGG##GGGGGG###GG##",
        "#GG####GGGGGP###SS##",
        "GGGGGG###GG###GGGGGG",
        "GGGGGG###GG###GGGGGG",
        "GGGGGG##GGGG##GGGGGG",
        "GGGGGGBBGGGGGGGGGGGG",
        "GGGGGGBBGGGGGGGGGGGG",
        "GGGGGG##GPGG##GGGGGG",
    }};

}


// =========================================================
// Stage5
// =========================================================
Stage5::Stage5()
	: m_settings{
		5,

		// プレイヤー開始位置 / HOME
		Vector3(0.0f, 0.0f, 50.0f),

		// ゴール位置 / 青丸
		Vector3(-50.0f, 0.0f, -450.0f),

		// ゴール判定半径
		32.0f,

		STAGE5_FIXED_WALL_SETTINGS,
		STAGE5_BREAKABLE_WALL_SETTINGS,
		STAGE5_COLLECTIBLE_START_POSITIONS,
		STAGE5_ENEMY_START_POSITIONS,
		STAGE5_CHASE_ENEMY_START_POSITIONS
	}
{
	m_settings.intro = STAGE5_INTRO_SETTINGS;
    m_settings.chaseRespawnPositions = STAGE5_CHASE_RESPAWN_POSITIONS;
    m_settings.wanderRoutes = WanderEnemy::getPatrolRoutes(5);
    m_settings.breathEnemies = {
        { {-100, 0, -200}, {{-175, 0, -200}, {0, 0, -200}} },
        { {400, 0, 300}, {{400, 0, 225}, {400, 0, 400}} }
    };
    const auto tile = [](int row, int col)
    {
        return Vector3(-475.0f + col * 50.0f, 0.0f, -475.0f + row * 50.0f);
    };
    for (int row = 0; row < 20; ++row)
        for (int col = 0; col < 20; ++col)
        {
            const char material = STAGE5_GRID[row][col];
            if (material == 'G' || material == 'H' || material == 'S' || material == 'P')
                m_settings.playableFloorAreas.push_back({ tile(row, col), 50.0f, 50.0f });
        }
    // いずれも2×2マス、板16枚。建設する岸から順にタイルを並べる。
    m_settings.bridgePuzzles = {
        { 1, tile(19, 9), Vector3(-75.0f, 0.0f, 400.0f),
            { tile(17, 7), tile(18, 7), tile(17, 6), tile(18, 6) }, 4 },
        { 2, tile(13, 12), Vector3(125.0f, 0.0f, 0.0f),
            { tile(9, 13), tile(10, 13), tile(9, 14), tile(10, 14) }, 4 },
        { 3, tile(5, 14), Vector3(350.0f, 0.0f, -225.0f),
            { tile(6, 16), tile(6, 17), tile(7, 16), tile(7, 17) }, 4 }
    };
    m_settings.raisedFloorAreas = {
        { Vector3(-450.0f, 0.0f, -450.0f), 100.0f, 100.0f, 28.0f },
        { Vector3(450.0f, 0.0f, -450.0f), 100.0f, 100.0f, 28.0f }
    };
    for (const auto& area : m_settings.raisedFloorAreas)
        m_settings.fixedWalls.push_back(
            { area.center, 0.0f, area.width, area.height, area.depth });
}

