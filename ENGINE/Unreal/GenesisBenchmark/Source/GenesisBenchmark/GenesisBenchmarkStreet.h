#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GenesisBenchmarkStreet.generated.h"

class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UMaterialInterface;

UCLASS()
class GENESISBENCHMARK_API AGenesisBenchmarkStreet : public AActor
{
    GENERATED_BODY()

public:
    AGenesisBenchmarkStreet();
    void SetR6BState(int32 State);

protected:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    UStaticMeshComponent* AddShape(const FName& Name, const FVector& Location, const FVector& Scale, const FLinearColor& Ink, bool bSphere = false, bool bCylinder = false);
    void BuildStreet();
    UMaterialInterface* ResolveMaterial(const FName& Name) const;

    UPROPERTY()
    USceneComponent* SceneRoot;

    UPROPERTY()
    UStaticMeshComponent* MovingGear;

    UPROPERTY()
    UInstancedStaticMeshComponent* InstancedInkStrokes;

    UPROPERTY()
    UPointLightComponent* DynamicLight;

    bool bBuilt = false;
    bool bUseGraphite = false;
    FString CandidateName;
    FString AblationName;
    FString ProfileName;
    FString SceneOptimizationName;
};
