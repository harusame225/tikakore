#include "Stage4.h"
#include "../gameobject/enemy.h"
#include "../gameobject/ChaseEnemy.h"
#include "../gameobject/WanderEnemy.h"

namespace
{
	// 地下4階の開始表示。秒数・文字サイズ・背景の暗さをここで調整する。
	const FloorIntroSettings STAGE4_INTRO_SETTINGS
	{
		0.6f,  // fadeInSeconds: フェードイン（秒）
		1.0f,  // holdSeconds: 完全に表示する時間（秒）
		0.6f,  // fadeOutSeconds: フェードアウト（秒）
		72.0f, // fontSize: 文字の大きさ
		0.35f  // backgroundOpacity: 背景の暗さ（0〜1）
	};

	// map_2(4).png: Xは右、Zは上。通常敵の調整値と配置はenemy.cppを使う。
	const std::vector<FixedWallSettings> FIXED_INTERIOR_WALL_SETTINGS
	{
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
		// X: -50 .. 0, Z: -500 .. -400
		{ Vector3(-25.0f, 0.0f, -450.0f), PI * 0.5f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: 350 .. 400, Z: -500 .. -400
		{ Vector3(375.0f, 0.0f, -450.0f), PI * 0.5f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: -500 .. -400, Z: -350 .. -300
		{ Vector3(-450.0f, 0.0f, -325.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: 350 .. 400, Z: -350 .. -250
		{ Vector3(375.0f, 0.0f, -300.0f), PI * 0.5f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: -500 .. -400, Z: -200 .. -150
		{ Vector3(-450.0f, 0.0f, -175.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: 350 .. 400, Z: -200 .. -100
		{ Vector3(375.0f, 0.0f, -150.0f), PI * 0.5f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: -400 .. -300, Z: 0 .. 50
		{ Vector3(-350.0f, 0.0f, 25.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: 250 .. 350, Z: 0 .. 50
		{ Vector3(300.0f, 0.0f, 25.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: -150 .. -50, Z: 300 .. 350
		{ Vector3(-100.0f, 0.0f, 325.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: 400 .. 500, Z: 50 .. 100（中心線に沿って厚さ25で配置）
		{ Vector3(450.0f, 0.0f, 75.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: -500 .. -400, Z: 200 .. 250
		{ Vector3(-450.0f, 0.0f, 225.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) },
		// X: 150 .. 200, Z: 50 .. 150
		{ Vector3(175.0f, 0.0f, 100.0f), PI * 0.5f,
			100.0f, 100.0f, 25.0f, 30, 10,
			Color(0.55f, 0.55f, 0.55f, 1.0f) }
	};

	const std::vector<Vector3> COLLECTIBLE_START_POSITIONS
	{
		Vector3(-100.0f, 0.0f, -450.0f),
		Vector3(450.0f, 0.0f, -300.0f),
		Vector3(-450.0f, 0.0f, -250.0f),
		Vector3(450.0f, 0.0f, 0.0f),
		Vector3(-450.0f, 0.0f, 100.0f),
		Vector3(-450.0f, 0.0f, 450.0f),
		Vector3(450.0f, 0.0f, 450.0f)
	};
    // 添付マップの青い六角形。階ごとのランダム再出現位置。
    const std::vector<Vector3> STAGE4_CHASE_RESPAWN_POSITIONS
    {
        Vector3(-300.0f, 0.0f, 450.0f),
        Vector3(300.0f, 0.0f, 400.0f),
        Vector3(100.0f, 0.0f, 250.0f),
        Vector3(100.0f, 0.0f, 100.0f),
        Vector3(300.0f, 0.0f, -450.0f),
    };

}

Stage4::Stage4()
    : m_settings{
        4, Vector3(-250.0f, 0.0f, -250.0f), Vector3(450.0f, 0.0f, -450.0f), 32.0f,
        FIXED_INTERIOR_WALL_SETTINGS, BREAKABLE_WALL_SETTINGS,
        COLLECTIBLE_START_POSITIONS, enemy::getSpawnPositions(), ChaseEnemy::getSpawnPositions()
    }
{
	m_settings.intro = STAGE4_INTRO_SETTINGS;
    m_settings.chaseRespawnPositions = STAGE4_CHASE_RESPAWN_POSITIONS;
	m_settings.wanderRoutes = WanderEnemy::getPatrolRoutes(4);
}
