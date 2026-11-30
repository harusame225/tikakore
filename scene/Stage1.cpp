#include "Stage1.h"

namespace
{
	// 地下1階の開始表示。秒数・文字サイズ・背景の暗さをここで調整する。
	const FloorIntroSettings STAGE1_INTRO_SETTINGS
	{
		0.6f,  // fadeInSeconds: フェードイン（秒）
		1.0f,  // holdSeconds: 完全に表示する時間（秒）
		0.6f,  // fadeOutSeconds: フェードアウト（秒）
		72.0f, // fontSize: 文字の大きさ
		0.35f  // backgroundOpacity: 背景の暗さ（0〜1）
	};

	const std::vector<FixedWallSettings> STAGE1_FIXED_WALL_SETTINGS
	{
		// X: 50 .. 250, Z: -350 .. -300
		{ Vector3(150.0f, 0.0f, -325.0f), 0.0f,
			200.0f, 100.0f, 50.0f },
		// X: 50 .. 100, Z: -300 .. -150
		{ Vector3(75.0f, 0.0f, -225.0f), PI * 0.5f,
			150.0f, 100.0f, 50.0f },
		// X: 200 .. 250, Z: -300 .. -150
		{ Vector3(225.0f, 0.0f, -225.0f), PI * 0.5f,
			150.0f, 100.0f, 50.0f },
		// X: 0 .. 50, Z: -200 .. 100
		{ Vector3(25.0f, 0.0f, -50.0f), PI * 0.5f,
			300.0f, 100.0f, 50.0f },
		// X: 250 .. 300, Z: -200 .. 100
		{ Vector3(275.0f, 0.0f, -50.0f), PI * 0.5f,
			300.0f, 100.0f, 50.0f },
		// X: 50 .. 100, Z: 50 .. 200
		{ Vector3(75.0f, 0.0f, 125.0f), PI * 0.5f,
			150.0f, 100.0f, 50.0f },
		// X: 200 .. 250, Z: 50 .. 350
		{ Vector3(225.0f, 0.0f, 200.0f), PI * 0.5f,
			300.0f, 100.0f, 50.0f },
		// X: -350 .. -50, Z: 100 .. 150
		{ Vector3(-200.0f, 0.0f, 125.0f), 0.0f,
			300.0f, 100.0f, 50.0f },
		// X: -350 .. -300, Z: 150 .. 400
		{ Vector3(-325.0f, 0.0f, 275.0f), PI * 0.5f,
			250.0f, 100.0f, 50.0f },
		// X: -100 .. 50, Z: 150 .. 200
		{ Vector3(-25.0f, 0.0f, 175.0f), 0.0f,
			150.0f, 100.0f, 50.0f },
		// X: -100 .. 200, Z: 300 .. 350
		{ Vector3(50.0f, 0.0f, 325.0f), 0.0f,
			300.0f, 100.0f, 50.0f },
		// X: -300 .. -50, Z: 350 .. 400
		{ Vector3(-175.0f, 0.0f, 375.0f), 0.0f,
			250.0f, 100.0f, 50.0f },
	};

	const std::vector<BreakableWallSettings> STAGE1_BREAKABLE_WALL_SETTINGS
	{
		{ Vector3(150.0f, 0.0f, -175.0f), 0.0f,
			100.0f, 100.0f, 25.0f, 30, 10 }
	};

	const std::vector<Vector3> STAGE1_COLLECTIBLE_START_POSITIONS
	{
		Vector3(150.0f, 0.0f, 250.0f)
	};

	const std::vector<Vector3> STAGE1_ENEMY_START_POSITIONS
	{
		Vector3(150.0f, 0.0f, -50.0f)
	};
}

Stage1::Stage1()
    : m_settings{
        1, Vector3(-200.0f, 0.0f, 250.0f), Vector3(150.0f, 0.0f, -250.0f), 32.0f,
        STAGE1_FIXED_WALL_SETTINGS, STAGE1_BREAKABLE_WALL_SETTINGS,
        STAGE1_COLLECTIBLE_START_POSITIONS, STAGE1_ENEMY_START_POSITIONS, {}
    }
{
	m_settings.intro = STAGE1_INTRO_SETTINGS;
	// ドーム上の主光源。開始地点から斜め上を照明位置にする。
	m_settings.playerShadowDomePosition = Vector3(-620.0f, 1600.0f, -420.0f);
	m_settings.playerShadowDomeIntensity = 0.7f;
}
