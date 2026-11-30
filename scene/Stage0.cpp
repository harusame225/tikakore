#include "Stage0.h"

#include <array>
#include <cassert>

// Exact 20x20 layout of the latest Stage 0 drawing; one cell = 50 world units.
// X runs left->right, Z top->bottom, both from -500 to +500.
// # fixed wall, G walkable land, H raised land, P numbered board pile,
// B unbuilt bridge, S destructible wall, T pressure gate/switch,
// . void. The home circle is on ordinary G land.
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

    // Merge adjacent cells of the same material into collision boxes.
    // Largest-rectangle packing keeps all of Stage 0 in 31 fixed-wall slots.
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

    // Three south-edge strips and one east-edge strip border playable land.
    m_settings.boundaryWallSpans = {
        { Vector3(-300.0f, 0.0f, 500.0f), 0.0f, 200.0f },
        { Vector3(0.0f, 0.0f, 500.0f), 0.0f, 200.0f },
        { Vector3(250.0f, 0.0f, 500.0f), 0.0f, 200.0f },
        { Vector3(500.0f, 0.0f, 150.0f), PI * 0.5f, 600.0f }
    };
    m_settings.collectibles = {
        Vector3(-150.0f, RAISED_HEIGHT, -300.0f), // Upper raised plateau
        Vector3(-300.0f, 0.0f, 100.0f),
        Vector3(0.0f, 0.0f, 150.0f),
        Vector3(250.0f, RAISED_HEIGHT, 200.0f)   // Eastern raised plateau
    };

    // An unbuilt blue bridge is void. Piles, brown switches, and the ground
    // beneath breakable walls/gates remain walkable. High tops are safe too.
    for (int row = 0; row < CELL_COUNT; ++row)
        for (int col = 0; col < CELL_COUNT; ++col)
        {
            const char tile = GRID[row][col];
            if (tile == 'G' || tile == 'H' || tile == 'P' ||
                tile == 'S' || tile == 'T')
                m_settings.playableFloorAreas.push_back(
                    { tileCenter(row, col), CELL_SIZE, CELL_SIZE });
        }

    // One pile supplies one bridge only. Each tile needs four boards.
    // Top bridge is built from the northern bank; lower bridge from the south.
    m_settings.bridgePuzzles = {
        { 1, tileCenter(19, 2), Vector3(-325.0f, 0.0f, 320.0f),
            { tileCenter(15, 3), tileCenter(15, 4),
              tileCenter(14, 3), tileCenter(14, 4) }, 4 },
        { 2, tileCenter(3, 4), tileCenter(4, 4),
            { tileCenter(5, 4), tileCenter(5, 3) }, 4 }
    };

    // Slot 0 is the 2-cell pressure gate, opened by 5 attached followers.
    m_settings.fixedWalls = {
        { Vector3(0.0f, 0.0f, 275.0f), 0.0f,
            100.0f, FIXED_WALL_HEIGHT, CELL_SIZE }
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

    // Raised platforms have their own top height and are also physical walls:
    // cars cannot drive up, but a thrown car can land on top.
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

    // Stone sample along the south edge of the home area, clear of the east-west route.
    m_settings.fixedWalls.push_back({ Vector3(188.0f, 0.0f, 489.0f), 0.0f,
        76.0f, 54.0f, 20.0f, true });

    // Two 100x25 grey destructible barriers: top left and near origin.
    forEachTileRectangle('S', [&](const TileRect& rect)
    {
        m_settings.breakableWalls.push_back({
            rectangleCenter(rect), 0.0f, rect.width * CELL_SIZE,
            80.0f, BREAKABLE_WALL_DEPTH, 15, 5 });
    });

    assert(m_settings.fixedWalls.size() <= 31);
    assert(m_settings.breakableWalls.size() <= 12);
}
