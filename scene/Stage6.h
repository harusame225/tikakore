#pragma once
#include "Stage.h"

// 番号付きの橋3本、感圧ゲート2つ、高台を配置する最終階。
class Stage6 final : public Stage
{
public:
    Stage6();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings{};
};
