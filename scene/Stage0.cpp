#include "Stage0.h"

// Stage 0: the picture's grid is 50 world units per small square.
// X grows to the right, Z down. Four blue 50x50 bridge tiles, one blue pile,
// two brown gate tiles and one brown 50x50 pressure switch.
Stage0::Stage0()
{
    m_settings.number = 0;
    m_settings.playerStartPosition = Vector3(250.0f, 0.0f, 400.0f);
    m_settings.exitPosition = m_settings.playerStartPosition;
    m_settings.exitRadius = 0.0f;
    m_settings.collectibles = {
        Vector3(-300.0f, 0.0f, 100.0f),
        Vector3(0.0f, 0.0f, 150.0f)
    };

    // Green land only; the remaining Stage 0 floor is a lethal black abyss
    // for followers. Rebuilt bridge quarters become additional land.
    m_settings.playableFloorAreas = {
        { Vector3(-300.0f, 0.0f, 100.0f), 200.0f, 200.0f },
        { Vector3(-300.0f, 0.0f, 400.0f), 200.0f, 200.0f },
        { Vector3(-150.0f, 0.0f, 400.0f), 100.0f, 100.0f },
        { Vector3(0.0f, 0.0f, 400.0f), 200.0f, 200.0f },
        { Vector3(125.0f, 0.0f, 400.0f), 50.0f, 100.0f },
        { Vector3(250.0f, 0.0f, 400.0f), 200.0f, 200.0f },
        { Vector3(0.0f, 0.0f, 150.0f), 200.0f, 200.0f },
        // Brown gate spans two 50-unit tiles; its floor stays walkable.
        { Vector3(0.0f, 0.0f, 275.0f), 100.0f, 50.0f }
    };
    m_settings.bridgePuzzles = {
        { 1, Vector3(-375.0f, 0.0f, 475.0f),
            Vector3(-325.0f, 0.0f, 320.0f),
            { Vector3(-325.0f, 0.0f, 275.0f),
              Vector3(-275.0f, 0.0f, 275.0f),
              Vector3(-325.0f, 0.0f, 225.0f),
              Vector3(-275.0f, 0.0f, 225.0f) }, 4 }
    };
    // Only the first fixed-wall slot is used on Stage 0.
    m_settings.fixedWalls = {
        { Vector3(0.0f, 0.0f, 275.0f), 0.0f, 100.0f, 80.0f, 50.0f }
    };
    m_settings.pressureGates = {
        { 1, Vector3(75.0f, 0.0f, 475.0f), 50.0f, 5, 0 }
    };

    // Black squares in the Stage 0 grid. A 50-unit cell is one tile, and
    // rectangles below cover only black tiles (not blue bridges or brown pads).
    // The pressure gate remains fixed wall slot 0; these start at slot 1.
    struct WallRectangle
    {
        int rowBegin, rowEnd, columnBegin, columnEnd;
    };
    constexpr WallRectangle blackWallRectangles[] = {
        {  9, 10,  1,  7 }, { 10, 11,  6, 13 },
        { 10, 14,  1,  2 }, { 11, 14,  6,  8 },
        { 14, 15,  5,  8 }, { 11, 15, 12, 13 },
        { 14, 16,  1,  3 }, { 15, 16,  5,  9 },
        { 15, 16, 11, 18 }, { 16, 17,  6,  8 },
        { 16, 17, 12, 13 }, { 16, 20,  1,  2 },
        { 19, 20,  6,  8 }, { 19, 20, 12, 13 },
        { 16, 20, 17, 18 }
    };
    constexpr float gridOrigin = -500.0f;
    constexpr float tileSize = 50.0f;
    constexpr float height = 80.0f;
    for (const auto& rectangle : blackWallRectangles)
    {
        const float centerX = gridOrigin +
            (rectangle.columnBegin + rectangle.columnEnd) * tileSize * 0.5f;
        const float centerZ = gridOrigin +
            (rectangle.rowBegin + rectangle.rowEnd) * tileSize * 0.5f;
        m_settings.fixedWalls.push_back({
            Vector3(centerX, 0.0f, centerZ),
            0.0f,
            (rectangle.columnEnd - rectangle.columnBegin) * tileSize,
            height,
            (rectangle.rowEnd - rectangle.rowBegin) * tileSize
        });
    }
}
