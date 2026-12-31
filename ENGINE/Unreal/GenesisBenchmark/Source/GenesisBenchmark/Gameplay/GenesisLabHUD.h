#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "GenesisLabHUD.generated.h"

UCLASS()
class AGenesisLabHUD final : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
