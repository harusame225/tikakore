#pragma once
#include "Stage.h"

// 巡回敵、3系統のシャッターと高台を配置する最終階。
class Stage6 final : public Stage
{
public:
    Stage6();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings{};
};

