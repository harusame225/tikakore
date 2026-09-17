#pragma once
#include "Stage.h"

class Stage3 final : public Stage
{
public:
    Stage3();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings;
};
