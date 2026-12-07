#include "Stage6.h"
#include "../gameobject/enemy.h"
#include "../gameobject/ChaseEnemy.h"
#include "../gameobject/WanderEnemy.h"

namespace
{
	// 地下6階の開始表示。秒数・文字サイズ・背景の暗さをここで調整する。
	const FloorIntroSettings STAGE6_INTRO_SETTINGS
	{
		0.6f,  // fadeInSeconds: フェードイン（秒）
		1.0f,  // holdSeconds: 完全に表示する時間（秒）
		0.6f,  // fadeOutSeconds: フェードアウト（秒）
		72.0f, // fontSize: 文字の大きさ
		0.35f  // backgroundOpacity: 背景の暗さ（0〜1）
	};

	const std::vector<FixedWallSettings> FIXED_INTERIOR_WALL_SETTINGS
	{
        // 茶色の長方形。番号1〜3のシャッターは厚さ25とする。
        { Vector3(-25.0f, 0.0f, -450.0f), PI * 0.5f, 100.0f, 100.0f, 25.0f },
        { Vector3(375.0f, 0.0f, -300.0f), PI * 0.5f, 100.0f, 100.0f, 25.0f },
        { Vector3(450.0f, 0.0f, 75.0f), 0.0f, 100.0f, 100.0f, 25.0f },
		// X: -200 .. -150, Z: -500 .. -400
		{ Vector3(-175.0f, 0.0f, -450.0f), PI * 0.5f,
			100.0f, 100.0f, 50.0f },
		// X: -400 .. -350, Z: -400 .. -100
		{ Vector3(-375.0f, 0.0f, -250.0f), PI * 0.5f,
			300.0f, 100.0f, 50.0f },
		// X: -350 .. -300, Z: -400 .. -350
		{ Vector3(-325.0f, 0.0f, -375.0f), 0.0f,
			50.0f, 100.0f, 50.0f },
		// X: -200 .. 0, Z: -400 .. -350
		{ Vector3(-100.0f, 0.0f, -375.0f), 0.0f,
			200.0f, 100.0f, 50.0f },
		// X: 100 .. 200, Z: -400 .. -300
		{ Vector3(150.0f, 0.0f, -350.0f), 0.0f,
			100.0f, 100.0f, 100.0f },
		// X: 200 .. 250, Z: -400 .. 50
		{ Vector3(225.0f, 0.0f, -175.0f), PI * 0.5f,
			450.0f, 100.0f, 50.0f },
		// X: 350 .. 500, Z: -400 .. -350
		{ Vector3(425.0f, 0.0f, -375.0f), 0.0f,
			150.0f, 100.0f, 50.0f },
		// X: -150 .. -100, Z: -350 .. -300
		{ Vector3(-125.0f, 0.0f, -325.0f), 0.0f,
			50.0f, 100.0f, 50.0f },
		// X: 350 .. 500, Z: -250 .. -200
		{ Vector3(425.0f, 0.0f, -225.0f), 0.0f,
			150.0f, 100.0f, 50.0f },
		// X: -150 .. -100, Z: -200 .. -100
		{ Vector3(-125.0f, 0.0f, -150.0f), PI * 0.5f,
			100.0f, 100.0f, 50.0f },
		// X: 50 .. 100, Z: -200 .. -100
		{ Vector3(75.0f, 0.0f, -150.0f), PI * 0.5f,
			100.0f, 100.0f, 50.0f },
		// X: -350 .. -300, Z: -150 .. -100
		{ Vector3(-325.0f, 0.0f, -125.0f), 0.0f,
			50.0f, 100.0f, 50.0f },
		// X: -200 .. -150, Z: -150 .. -100
		{ Vector3(-175.0f, 0.0f, -125.0f), 0.0f,
			50.0f, 100.0f, 50.0f },
		// X: 0 .. 50, Z: -150 .. 0
		{ Vector3(25.0f, 0.0f, -75.0f), PI * 0.5f,
			150.0f, 100.0f, 50.0f },
		// X: 350 .. 400, Z: -100 .. 100
		{ Vector3(375.0f, 0.0f, 0.0f), PI * 0.5f,
			200.0f, 100.0f, 50.0f },
		// X: 400 .. 500, Z: -100 .. -50
		{ Vector3(450.0f, 0.0f, -75.0f), 0.0f,
			100.0f, 100.0f, 50.0f },
		// X: -500 .. -400, Z: 0 .. 50
		{ Vector3(-450.0f, 0.0f, 25.0f), 0.0f,
			100.0f, 100.0f, 50.0f },
		// X: -300 .. 50, Z: 0 .. 50
		{ Vector3(-125.0f, 0.0f, 25.0f), 0.0f,
			350.0f, 100.0f, 50.0f },
		// X: 150 .. 200, Z: 0 .. 50
		{ Vector3(175.0f, 0.0f, 25.0f), PI * 0.5f,
			50.0f, 100.0f, 50.0f },
		// X: -400 .. -300, Z: 150 .. 200
		{ Vector3(-350.0f, 0.0f, 175.0f), 0.0f,
			100.0f, 100.0f, 50.0f },
		// X: -200 .. 200, Z: 150 .. 200
		{ Vector3(0.0f, 0.0f, 175.0f), 0.0f,
			400.0f, 100.0f, 50.0f },
		// X: -400 .. -300, Z: 200 .. 250
		{ Vector3(-350.0f, 0.0f, 225.0f), 0.0f,
			100.0f, 100.0f, 50.0f },
		// X: -200 .. -150, Z: 200 .. 350
		{ Vector3(-175.0f, 0.0f, 275.0f), PI * 0.5f,
			150.0f, 100.0f, 50.0f },
		// X: 350 .. 400, Z: 200 .. 250
		{ Vector3(375.0f, 0.0f, 225.0f), 0.0f,
			50.0f, 100.0f, 50.0f },
		// X: -400 .. -300, Z: 250 .. 300
		{ Vector3(-350.0f, 0.0f, 275.0f), 0.0f,
			100.0f, 100.0f, 50.0f },
		// X: 350 .. 400, Z: 250 .. 300
		{ Vector3(375.0f, 0.0f, 275.0f), 0.0f,
			50.0f, 100.0f, 50.0f },
		// X: -50 .. 400, Z: 300 .. 350
		{ Vector3(175.0f, 0.0f, 325.0f), 0.0f,
			450.0f, 100.0f, 50.0f },
		// X: 200 .. 250, Z: 350 .. 400
		{ Vector3(225.0f, 0.0f, 375.0f), 0.0f,
			50.0f, 100.0f, 50.0f },
		// X: -400 .. -350, Z: 400 .. 500
		{ Vector3(-375.0f, 0.0f, 450.0f), PI * 0.5f,
			100.0f, 100.0f, 50.0f },
		// X: -50 .. 100, Z: 450 .. 500
		{ Vector3(25.0f, 0.0f, 475.0f), 0.0f,
			150.0f, 100.0f, 50.0f },
		// X: 350 .. 400, Z: 450 .. 500
		{ Vector3(375.0f, 0.0f, 475.0f), 0.0f,
			50.0f, 100.0f, 50.0f }
	};

	const std::vector<BreakableWallSettings> BREAKABLE_WALL_SETTINGS
	{
		// X: 350 .. 400, Z: -500 .. -400
		{ Vector3(375.0f, 0.0f, -450.0f), PI * 0.5f,
			100.0f, 100.0f, 25.0f, 30, 10 },
		// X: -500 .. -400, Z: -350 .. -300
		{ Vector3(-450.0f, 0.0f, -325.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10 },
		// X: -500 .. -400, Z: -200 .. -150
		{ Vector3(-450.0f, 0.0f, -175.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10 },
		// X: 350 .. 400, Z: -200 .. -100
		{ Vector3(375.0f, 0.0f, -150.0f), PI * 0.5f,
			100.0f, 100.0f, 25.0f, 30, 10 },
		// X: -400 .. -300, Z: 0 .. 50
		{ Vector3(-350.0f, 0.0f, 25.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10 },
		// X: 250 .. 350, Z: 0 .. 50
		{ Vector3(300.0f, 0.0f, 25.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10 },
		// X: -150 .. -50, Z: 300 .. 350
		{ Vector3(-100.0f, 0.0f, 325.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10 },
		// X: -500 .. -400, Z: 200 .. 250
		{ Vector3(-450.0f, 0.0f, 225.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10 },
		// X: 150 .. 200, Z: 50 .. 150
		{ Vector3(175.0f, 0.0f, 100.0f), PI * 0.5f,
			100.0f, 100.0f, 25.0f, 30, 10 }
	};

	const std::vector<Vector3> COLLECTIBLE_START_POSITIONS
	{
		Vector3(-100.0f, 28.0f, -450.0f),
		Vector3(450.0f, 28.0f, -300.0f),
		Vector3(-450.0f, 0.0f, -250.0f),
		Vector3(450.0f, 28.0f, 0.0f),
		Vector3(-450.0f, 0.0f, 100.0f),
		Vector3(-450.0f, 28.0f, 450.0f),
		Vector3(450.0f, 0.0f, 450.0f)
	};
    // 添付マップの青い六角形。階ごとのランダム再出現位置。
    const std::vector<Vector3> STAGE6_CHASE_RESPAWN_POSITIONS
    {
        Vector3(-300.0f, 0.0f, 450.0f),
        Vector3(300.0f, 0.0f, 400.0f),
        Vector3(100.0f, 0.0f, 250.0f),
        Vector3(100.0f, 0.0f, 100.0f),
        Vector3(300.0f, 0.0f, -450.0f),
    };

}

Stage6::Stage6()
    : m_settings{
        6, Vector3(-250.0f, 0.0f, -250.0f), Vector3(450.0f, 0.0f, -450.0f), 32.0f,
        FIXED_INTERIOR_WALL_SETTINGS, BREAKABLE_WALL_SETTINGS,
        COLLECTIBLE_START_POSITIONS,
        { Vector3(-50.0f, 0.0f, -250.0f), Vector3(50.0f, 0.0f, -250.0f) },
        { Vector3(-300.0f, 0.0f, 450.0f) }
    }
{
	m_settings.intro = STAGE6_INTRO_SETTINGS;
    m_settings.chaseRespawnPositions = STAGE6_CHASE_RESPAWN_POSITIONS;
    m_settings.wanderRoutes = WanderEnemy::getPatrolRoutes(6);
    m_settings.breathEnemies = {
        { {-150, 0, 450}, {{-250, 0, 450}} }
    };
    // 茶色の正方形。5体を置くと同じ番号のシャッターが開く。
    m_settings.pressureGates = {
        { 1, Vector3(-75.0f, 0.0f, -325.0f), 50.0f, 5, 0 },
        { 2, Vector3(475.0f, 0.0f, -125.0f), 50.0f, 5, 1 },
        { 3, Vector3(325.0f, 0.0f, 275.0f), 50.0f, 5, 2 }
    };
    m_settings.raisedFloorAreas = {
        { Vector3(-100.0f, 0.0f, -450.0f), 100.0f, 100.0f, 28.0f },
        { Vector3(450.0f, 0.0f, -300.0f), 100.0f, 100.0f, 28.0f },
        { Vector3(450.0f, 0.0f, 0.0f), 100.0f, 100.0f, 28.0f },
        { Vector3(-450.0f, 0.0f, 450.0f), 100.0f, 100.0f, 28.0f }
    };
    for (const auto& area : m_settings.raisedFloorAreas)
        m_settings.fixedWalls.push_back(
            { area.center, 0.0f, area.width, area.height, area.depth });
}

