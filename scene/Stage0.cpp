#include "Stage0.h"

#include <array>
#include <cassert>

// 最新のステージ0の図を20×20マスで再現する。1マスはワールド座標の50単位。
// Xは左から右、Zは上から下へ進み、どちらも-500から+500の範囲とする。
// #：固定壁、G：歩ける地面、H：高台、P：番号付きの板置き場、
// B：未完成の橋、S：壊せる壁、T：感圧ゲートまたはスイッチ、
// .：奈落。拠点の円は通常の地面Gに配置する。
namespace
{
    constexpr int CELL_COUNT = 20;
    constexpr float CELL_SIZE = 50.0f;
    constexpr float BREAKABLE_WALL_DEPTH = CELL_SIZE * 0.5f;
    constexpr float ORIGIN = -500.0f;
    constexpr float FIXED_WALL_HEIGHT = 80.0f;
    constexpr float RAISED_HEIGHT = 28.0f;
    constexpr std::array<const char*, CELL_COUNT> GRID{{
        "....................",
        "....................",
        "..#######...........",
        "..#GPHHH#...........",
        "..#GGHHH#...........",
        "..#BB#HH#...........",
        "..#GG#HH############",
        "..#GGGGGGGGGGGGGGGGG",
        "..#GGGGGGGGGGGGGGGGG",
        ".##SS####GG#######GG",
        ".#GGGG###SS##....#GG",
        ".#GGGG##GGGG#....#GG",
        ".#GGGG##GGGG######GG",
        ".#GGGG##GGGG##HH##GG",
        ".##BB###GGGG##HH##GG",
        ".##BB####TT###GG##GG",
        ".#GGGG##GGGG#GGGG#GG",
        ".#GGGGGGGGGGGGGGGGGG",
        ".#GGGGGGGGGGGGGGGGGG",
        ".#PGGG##GGGT#GGGG###"
    }};

    Vector3 tileCenter(int row, int col)
    {
        return Vector3(ORIGIN + (col + 0.5f) * CELL_SIZE,
            0.0f, ORIGIN + (row + 0.5f) * CELL_SIZE);
    }

    struct TileRect
    {
        int row, col, height, width;
    };

    // 同じ材質の隣接マスをまとめ、箱型の当たり判定を作る。
    // 最大の長方形からまとめ、ステージ0全体を固定壁31枠に収める。
    template<typename F>
    void forEachTileRectangle(char material, F&& callback)
    {
        std::array<std::array<bool, CELL_COUNT>, CELL_COUNT> visited{};
        for (int row = 0; row < CELL_COUNT; ++row)
            for (int col = 0; col < CELL_COUNT; ++col)
            {
                if (GRID[row][col] != material || visited[row][col]) continue;
                int maxWidth = CELL_COUNT - col;
                int bestWidth = 1, bestHeight = 1, bestArea = 0;
                for (int endRow = row; endRow < CELL_COUNT; ++endRow)
                {
                    int available = 0;
                    for (int c = col; c < col + maxWidth; ++c)
                    {
                        if (GRID[endRow][c] != material || visited[endRow][c]) break;
                        ++available;
                    }
                    maxWidth = available;
                    if (maxWidth == 0) break;
                    const int candidateHeight = endRow - row + 1;
                    if (maxWidth * candidateHeight > bestArea)
                    {
                        bestArea = maxWidth * candidateHeight;
                        bestWidth = maxWidth;
                        bestHeight = candidateHeight;
                    }
                }
                for (int r = row; r < row + bestHeight; ++r)
                    for (int c = col; c < col + bestWidth; ++c)
                        visited[r][c] = true;
                callback(TileRect{ row, col, bestHeight, bestWidth });
            }
    }

    Vector3 rectangleCenter(const TileRect& rect)
    {
        return Vector3(ORIGIN + (rect.col + rect.width * 0.5f) * CELL_SIZE,
            0.0f, ORIGIN + (rect.row + rect.height * 0.5f) * CELL_SIZE);
    }
}

Stage0::Stage0()
{
    m_settings.number = 0;
    m_settings.playerStartPosition = Vector3(250.0f, 0.0f, 400.0f);
    m_settings.exitPosition = m_settings.playerStartPosition;
    m_settings.exitRadius = 0.0f;

    // 南端の3本と東端の1本の帯が、歩ける地面の境界となる。
    m_settings.boundaryWallSpans = {
        { Vector3(-300.0f, 0.0f, 500.0f), 0.0f, 200.0f },
        { Vector3(0.0f, 0.0f, 500.0f), 0.0f, 200.0f },
        { Vector3(250.0f, 0.0f, 500.0f), 0.0f, 200.0f },
        { Vector3(500.0f, 0.0f, 150.0f), PI * 0.5f, 600.0f }
    };
    m_settings.collectibles = {
        Vector3(-150.0f, RAISED_HEIGHT, -300.0f), // 上側の高台
        Vector3(-300.0f, 0.0f, 100.0f),
        Vector3(0.0f, 0.0f, 150.0f),
        Vector3(250.0f, RAISED_HEIGHT, 200.0f)   // 東側の高台
    };

    // 未完成の青い橋は奈落として扱う。板置き場、茶色のスイッチ、
    // 壊せる壁やゲートの下の地面は歩ける。高台の上も安全とする。
    for (int row = 0; row < CELL_COUNT; ++row)
        for (int col = 0; col < CELL_COUNT; ++col)
        {
            const char tile = GRID[row][col];
            if (tile == 'G' || tile == 'H' || tile == 'P' ||
                tile == 'S' || tile == 'T')
                m_settings.playableFloorAreas.push_back(
                    { tileCenter(row, col), CELL_SIZE, CELL_SIZE });
        }

    // 1つの板置き場から1本の橋だけに板を供給する。1タイルにつき板4枚が必要。
    // 上側の橋は北岸から、下側の橋は南岸から建設する。
    m_settings.bridgePuzzles = {
        { 1, tileCenter(19, 2), Vector3(-325.0f, 0.0f, 320.0f),
            { tileCenter(15, 3), tileCenter(15, 4),
              tileCenter(14, 3), tileCenter(14, 4) }, 4 },
        { 2, tileCenter(3, 4), tileCenter(4, 4),
            { tileCenter(5, 4), tileCenter(5, 3) }, 4 }
    };

    // 0番の枠は2マス分の感圧ゲートで、フォロワー5台の接続で開く。
    m_settings.fixedWalls = {
        { Vector3(0.0f, 0.0f, 275.0f), 0.0f,
            100.0f, FIXED_WALL_HEIGHT, BREAKABLE_WALL_DEPTH }
    };
    m_settings.pressureGates = {
        { 1, tileCenter(19, 11), CELL_SIZE, 5, 0 }
    };

    forEachTileRectangle('#', [&](const TileRect& rect)
    {
        m_settings.fixedWalls.push_back({ rectangleCenter(rect), 0.0f,
            rect.width * CELL_SIZE, FIXED_WALL_HEIGHT,
            rect.height * CELL_SIZE });
    });

    // 高台には固有の上面の高さを設定し、物理的な壁としても扱う。
    // 車は走って登れないが、投げた車は上面に着地できる。
    forEachTileRectangle('H', [&](const TileRect& rect)
    {
        const Vector3 center = rectangleCenter(rect);
        const float width = rect.width * CELL_SIZE;
        const float depth = rect.height * CELL_SIZE;
        m_settings.raisedFloorAreas.push_back(
            { center, width, depth, RAISED_HEIGHT });
        m_settings.fixedWalls.push_back(
            { center, 0.0f, width, RAISED_HEIGHT, depth });
    });

    // 拠点南側の端に石壁の見本を置き、東西の通路を塞がないようにする。
    m_settings.fixedWalls.push_back({ Vector3(188.0f, 0.0f, 489.0f), 0.0f,
        76.0f, 54.0f, 20.0f, true });

    // 左上と原点付近に、100×25の灰色の壊せる壁を2枚配置する。
    forEachTileRectangle('S', [&](const TileRect& rect)
    {
        m_settings.breakableWalls.push_back({
            rectangleCenter(rect), 0.0f, rect.width * CELL_SIZE,
            80.0f, BREAKABLE_WALL_DEPTH, 15, 5 });
    });

    assert(m_settings.fixedWalls.size() <= 31);
    assert(m_settings.breakableWalls.size() <= 12);
}

