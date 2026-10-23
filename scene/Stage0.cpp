#include "Stage0.h"

Stage0::Stage0()
{
    m_settings.number = 0;
    m_settings.playerStartPosition = Vector3(0.0f, 0.0f, 0.0f);
    m_settings.exitRadius = 0.0f;
    // テスト用の白いブレスエネミー。座標はここで調整する。
    m_settings.breathEnemies = {Vector3(120.0f, 0.0f, 0.0f)};
}
