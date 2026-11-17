#pragma once
#include "Stage.h"

// ステージ0のギミック確認マップ。板橋、奈落、重さスイッチを配置する。
class Stage0 final : public Stage
{
public:
    Stage0();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings{};
};
