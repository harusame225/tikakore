#pragma once
#include "Stage.h"

class Stage5 final : public Stage
{
public:
    Stage5();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings;
};
