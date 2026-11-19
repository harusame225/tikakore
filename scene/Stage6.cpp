#include "Stage6.h"

#include <array>
#include <cassert>

// The drawing uses twenty 50-unit cells per axis, from -500 to +500.
// # fixed wall, G floor, H raised floor, P numbered board pile,
// B unfinished bridge, S breakable wall, T pressure gate or switch, . abyss.
namespace stage6_layout
{
    constexpr int CELL_COUNT = 20;
    constexpr float CELL_SIZE = 50.0f;
    constexpr float ORIGIN = -500.0f;
    constexpr float FIXED_WALL_HEIGHT = 80.0f;
    constexpr float RAISED_HEIGHT = 28.0f;
    constexpr std::array<const char*, CELL_COUNT> GRID{{
        "###########GGGGGHGGG",
        "GGGGGGGGGG#GGGGPHGGG",
        "G########G#BB#####GG",
        "G##GPHHH#G#GG#...#GG",
        "G##GGHHH#G#TG#...#GG",
        "G##BB#HH#G#GG#...#GG",
        "G##GG#HH#G#SS#####TT",
        "G##GGGGGGGGGGGGGGGGG",
        "GGGGGGGGGGGGGGGGGGGG",
        "G##SS####GG##G####GG",
        "G#GGGG###SS##G####GG",
        "G#GGGG##GGGG#GGGGGGG",
        "G#GGGG##GGGG######GG",
        "G#GGGG##GGGG##HH##GG",
        "G##BB###GGGG##HH##GG",
        "G##BB####TT###GG##GG",
        "G#GGGG##GGGG#GGGG#GG",
        "GGGGGGGGGGGGGGGGGGGG",
        "##GGGGGGGGGGGGGGGGGG",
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

    // Merge equal cells into exact collision rectangles, as in Stage 0.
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

Stage6::Stage6()
{
    using stage6_layout::CELL_COUNT;
    using stage6_layout::CELL_SIZE;
    using stage6_layout::FIXED_WALL_HEIGHT;
    using stage6_layout::GRID;
    using stage6_layout::RAISED_HEIGHT;
    using stage6_layout::TileRect;
    using stage6_layout::forEachTileRectangle;
    using stage6_layout::rectangleCenter;
    using stage6_layout::tileCenter;
    m_settings.number = 6;
    m_settings.playerStartPosition = Vector3(250.0f, 0.0f, 400.0f);
    m_settings.exitPosition = Vector3(440.0f, 0.0f, -445.0f);
    m_settings.exitRadius = 32.0f;
    m_settings.collectibles = {
        Vector3(-300.0f, 0.0f, 100.0f),
        Vector3(0.0f, 0.0f, 150.0f),
        Vector3(250.0f, RAISED_HEIGHT, 200.0f),
        Vector3(-150.0f, RAISED_HEIGHT, -300.0f),
        Vector3(100.0f, 0.0f, -450.0f)
    };
    m_settings.chaseEnemies = { Vector3(0.0f, 0.0f, -100.0f) };
    m_settings.chaseRespawnPositions = {
        Vector3(0.0f, 0.0f, -100.0f),
        Vector3(450.0f, 0.0f, -50.0f),
        Vector3(-300.0f, 0.0f, 400.0f)
    };

    for (int row = 0; row < CELL_COUNT; ++row)
        for (int col = 0; col < CELL_COUNT; ++col)
        {
            const char tile = GRID[row][col];
            if (tile == 'G' || tile == 'H' || tile == 'P' ||
                tile == 'S' || tile == 'T')
                m_settings.playableFloorAreas.push_back(
                    { tileCenter(row, col), CELL_SIZE, CELL_SIZE });
        }

    m_settings.bridgePuzzles = {
        { 1, tileCenter(19, 2), Vector3(-325.0f, 0.0f, 320.0f),
            { tileCenter(15, 3), tileCenter(15, 4),
              tileCenter(14, 3), tileCenter(14, 4) }, 4 },
        { 2, tileCenter(3, 4), tileCenter(4, 4),
            { tileCenter(5, 4), tileCenter(5, 3) }, 4 },
        // Couriers remain on the northern island until this bridge is complete.
        { 3, tileCenter(1, 15), Vector3(100.0f, 0.0f, -420.0f),
            { tileCenter(2, 11), tileCenter(2, 12) }, 4 }
    };

    // Pressure gates occupy the first two interior wall slots.
    m_settings.fixedWalls = {
        { Vector3(0.0f, 0.0f, 275.0f), 0.0f,
            100.0f, FIXED_WALL_HEIGHT, CELL_SIZE },
        { Vector3(450.0f, 0.0f, -175.0f), 0.0f,
            100.0f, FIXED_WALL_HEIGHT, CELL_SIZE }
    };
    m_settings.pressureGates = {
        { 1, tileCenter(19, 11), CELL_SIZE, 5, 0 },
        { 2, tileCenter(4, 11), CELL_SIZE, 5, 1 }
    };

    forEachTileRectangle('#', [&](const TileRect& rect)
    {
        m_settings.fixedWalls.push_back({ rectangleCenter(rect), 0.0f,
            rect.width * CELL_SIZE, FIXED_WALL_HEIGHT,
            rect.height * CELL_SIZE });
    });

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

    forEachTileRectangle('S', [&](const TileRect& rect)
    {
        m_settings.breakableWalls.push_back({
            rectangleCenter(rect), 0.0f, rect.width * CELL_SIZE,
            80.0f, CELL_SIZE * 0.5f, 15, 5 });
    });

    assert(m_settings.fixedWalls.size() == 37);
    assert(m_settings.breakableWalls.size() == 3);
}
