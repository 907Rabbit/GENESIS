#pragma once

#include "Commandlets/Commandlet.h"
#include "GenesisSimulationSmokeCommandlet.generated.h"

UCLASS()
class UGenesisSimulationSmokeCommandlet final : public UCommandlet
{
    GENERATED_BODY()
public:
    UGenesisSimulationSmokeCommandlet();
    virtual int32 Main(const FString& Params) override;
};
