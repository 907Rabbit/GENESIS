#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GenesisBenchmarkCharacter.generated.h"

UCLASS()
class GENESISBENCHMARK_API AGenesisBenchmarkCharacter : public ACharacter
{
    GENERATED_BODY()

public:
    AGenesisBenchmarkCharacter();

protected:
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
    void MoveForward(float Value);
    void MoveRight(float Value);
};
