#pragma once

#include "Modules/ModuleManager.h"

class FGenesisSimulationModule final : public IModuleInterface
{
public:
    virtual void StartupModule() override;
    virtual void ShutdownModule() override;
};
