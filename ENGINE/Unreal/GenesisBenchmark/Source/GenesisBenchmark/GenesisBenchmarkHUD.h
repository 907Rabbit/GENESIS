#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GenesisBenchmarkHUD.generated.h"

UCLASS()
class GENESISBENCHMARK_API AGenesisBenchmarkHUD : public AHUD
{
    GENERATED_BODY()

protected:
    virtual void DrawHUD() override;
};
