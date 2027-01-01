#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GenesisLabCharacter.generated.h"

class AGenesisLabGameMode;

UCLASS()
class AGenesisLabCharacter final : public ACharacter
{
    GENERATED_BODY()
public:
    AGenesisLabCharacter();
    void MoveForward(float Value);
    void MoveRight(float Value);
    void LookYaw(float Value);
    void LookPitch(float Value);
    void JumpPressed();
    void SprintPressed();
    void SprintReleased();
    bool IsSprintHeld() const { return bSprintHeld; }
    void ApplySurvivalMovementSpeed();
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;

private:
    AGenesisLabGameMode* Lab() const;
    bool CanNavigate() const;
    void Select();
    void ClearSelection();
    void SpawnBody();
    void ChangeMass();
    void Impulse();
    void RemoveBody();
    void ToggleTime();
    void StepTime();
    void Reset();
    void Save();
    void Restore();
    void Menu();
    void SensitivityDown();
    void SensitivityUp();
    void Exit();
    void CycleWaypoint();
    void CycleAtmosphere();
    void ToggleSurveyMap();
    void ToggleGraphicsPreset();
    void ToggleSurvivalMode();
    void FastTravelToWaypoint();
    void ToggleSurveyLog();
    void SaveExplorationProgress();
    void LoadExplorationProgress();
    void CollectOrLoadSpecimen();
    void ToggleSpecimenCatalog();
    void ToggleControlsHelp();
    void ToggleSunCycle();
    void NextUndiscoveredWaypoint();
    void ToggleSurveyProgress();
    void ToggleInventory();
    void CycleInventorySelection();
    void DropSelectedResource();
    bool bSprintHeld = false;
};

