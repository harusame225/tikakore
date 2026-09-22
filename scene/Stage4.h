#pragma once
#include "Stage.h"

class Stage4 final : public Stage
{
public:
    Stage4();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings;
};
