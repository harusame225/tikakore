#pragma once
#include "Stage.h"

// Final floor with three numbered bridges, two pressure gates and raised land.
class Stage6 final : public Stage
{
public:
    Stage6();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings{};
};
