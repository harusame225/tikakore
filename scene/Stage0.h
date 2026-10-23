#pragma once
#include "Stage.h"

// 障害物のないテスト用マップ。中央の自陣からプレイヤーと20台で開始する。
class Stage0 final : public Stage
{
public:
    Stage0();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings{};
};
