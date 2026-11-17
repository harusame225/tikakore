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
}
