#pragma once
#include "Stage.h"

class Stage2 final : public Stage
{
public:
    Stage2();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings;
};
