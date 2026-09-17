#pragma once
#include "Stage.h"

class Stage1 final : public Stage
{
public:
    Stage1();
    const StageSettings& getSettings() const override { return m_settings; }

private:
    StageSettings m_settings;
};
