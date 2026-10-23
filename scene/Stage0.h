#pragma once
#include "Stage.h"

// 配置のないテスト用マップ。プレイヤーだけを床の中央へ置く。
class Stage0 final : public Stage
{
public:
    Stage0();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings{};
};
