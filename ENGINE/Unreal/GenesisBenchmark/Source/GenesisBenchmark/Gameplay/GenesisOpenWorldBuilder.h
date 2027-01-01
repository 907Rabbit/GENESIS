#pragma once

#include "CoreMinimal.h"

class UWorld;
class UStaticMesh;
class UMaterialInterface;

namespace GenesisOpenWorld
{
    /** Deterministic graphite heightfield in Unreal centimetres (100 cm = 1 m), continuous beyond 400 m. */
    double SampleTerrainHeightCm(double X, double Y);

    /** Returns true when LocationCm lies outside the Laboratory 01 interior footprint. */
    bool IsOutdoors(const FVector& LocationCm);

    /** Returns the named open-world region, enterable structure, or laboratory containing LocationCm. */
    FString GetRegionName(const FVector& LocationCm);

    /** Returns a compact nearest-landmark distance and cardinal bearing string. */
    FString GetNearestLandmarkText(const FVector& LocationCm);

    /** World-space origin of the Field Station 02 outdoor authoritative inertia rail zero line (cm). */
    FVector GetFieldPadZeroLocationCm();

    /** Returns true when LocationCm is within the Field Station 02 outdoor test pad zone. */
    bool IsNearFieldPad(const FVector& LocationCm);

    /** Spawns static landmarks, enterable structures, fog, and initializes bounded chunk streaming. */
    void BuildOpenWorld(
        UWorld* World,
        UStaticMesh* Cube,
        UMaterialInterface* Concrete,
        UMaterialInterface* Steel,
        UMaterialInterface* Wood,
        UMaterialInterface* Stone);

    /** Updates bounded 5x5 (<=25 chunks) procedural terrain streaming around PlayerLocationCm. */
    void UpdateTerrainStreaming(UWorld* World, const FVector& PlayerLocationCm);

    /** Releases streaming state when a world ends. */
    void ResetStreamingState();

    int32 GetActiveChunkCount();
    int32 GetTotalChunksLoaded();
    int32 GetTotalChunksUnloaded();
    FIntPoint GetCurrentChunkCoord();
    void UpdateDiscovery(const FVector& LocationCm, FString& OutNewlyDiscovered);
    int32 GetDiscoveredSiteCount();
    int32 GetTotalSiteCount();
    int32 GetActiveProceduralProps();
    int32 GetTotalProceduralPropsUnloaded();
    FString GetBiomeName(double X, double Y);
    int32 GetWaypointCount();
    FString GetWaypointName(int32 Index);
    FVector GetWaypointLocationCm(int32 Index);
    FString FormatWaypointText(int32 Index, const FVector& PlayerLocationCm);
    void ApplyAtmospherePreset(int32 PresetIndex, class UDirectionalLightComponent* Sun);
    const TCHAR* GetAtmosphereName(int32 PresetIndex);
    bool IsSiteDiscovered(int32 Index);
FString GetNearestUnsurveyedSummary(const FVector& LocationCm);
    int32 GetInstancedBatchCount();
    int32 GetTotalStaticInstances();
    FVector GetFastTravelLocationCm(int32 SiteIndex);
    bool ReadNearestSurveyLog(const FVector& PlayerLocationCm, FString& OutTitle, FString& OutBody);
    int32 GetLoggedTerminalCount();
    int32 GetTotalTerminalCount();
    void UpdateAmbientDust(const FVector& PlayerLocationCm, double DeltaSeconds);
    int32 GetAmbientDustCount();
    uint32 GetDiscoveredSitesMask();
    uint32 GetLoggedTerminalsMask();
    void RestoreSurveyMasks(uint32 DiscoveredMask, uint32 LoggedMask);
    bool TryCollectNearestSpecimen(const FVector& PlayerLocationCm, FString& OutName, double& OutMassKg);
    int32 GetCollectedSpecimenCount();
    int32 GetTotalSpecimenCount();
    FString GetCarriedSpecimenName();
    double GetCarriedSpecimenMassKg();
    uint32 GetCollectedSpecimensMask();
    int32 GetCarriedSpecimenIndex();
    void RestoreSpecimenState(uint32 CollectedMask, int32 CarriedIdx);
    FString GetSpecimenNameByIndex(int32 Index);
    double GetSpecimenMassByIndex(int32 Index);
    bool IsSpecimenCollected(int32 Index);
FString GetNearestUncollectedSpecimenSummary(const FVector& LocationCm);
    void MarkSpecimenMeasured(int32 Index, double MeasuredMassKg);
    bool IsSpecimenMeasured(int32 Index);
    int32 GetMeasuredSpecimenCount();
    double UpdateVisualSunCycle(class UDirectionalLightComponent* Sun, double PhaseRad);

    // CORE-006-A: finite resource nodes. Session state only; persistence is CORE-006-C.
    enum class EResourceCollectResult : uint8 { None, Granted, AlreadyDepleted, OverCapacity };
    bool HasCollectibleSpecimenNearby(const FVector& PlayerLocationCm);
    EResourceCollectResult TryCollectNearestResourceNode(const FVector& PlayerLocationCm, FString& OutId, FString& OutResourceName, int32& OutYield);
    int32 GetResourceNodeCount();
    int32 GetDepletedResourceNodeCount();
    bool IsResourceNodeDepleted(int32 Index);
    FString GetResourceNodeId(int32 Index);
    FVector GetResourceNodeLocationCm(int32 Index);
    int32 GetScrapMetalCount();
    int32 GetStoneResourceCount();
    int32 GetEnergyCellCount();
    FString GetResourceCountSummary();

    // CORE-006-B: stacked resource inventory, carrying mass, drop and recover. Session state only.
    int32 GetInventoryResourceKindCount();
    int32 GetInventoryCount(int32 Kind);
    int32 GetDroppedResourceCount(int32 Kind);
    int32 GetDroppedPileCount();
    int32 GetCollectedResourceQuantity(int32 Kind);
    double GetResourceUnitMassKg(int32 Kind);
    double GetCarriedResourceMassKg();
    double GetCarryCapacityKg();
    int32 GetSelectedInventoryKind();
    void CycleInventorySelection();
    const TCHAR* GetInventoryResourceName(int32 Kind);
    bool HasRecoverableDropNearby(const FVector& PlayerLocationCm);
    bool DropSelectedInventoryResource(const FVector& PlayerLocationCm, FString& OutDetail);
    bool TryRecoverNearestDroppedResource(const FVector& PlayerLocationCm, FString& OutDetail);
    FString GetInventoryStateSignature();

    // CORE-006-C: versioned survival data for F6/F7 exploration saves.
    FString ExportSurvivalSaveFragment();
    bool ValidateSurvivalSaveFragment(const TArray<FString>& Tokens, int32 StartIndex, int32& OutConsumed, FString& OutError);
    void ApplySurvivalSaveFragment(const TArray<FString>& Tokens, int32 StartIndex);
    void ApplyDefaultSurvivalState();

    // CORE-006-D: stamina and rechargeable energy. Persisted in survival version 2.
    double GetStamina();
    double GetEnergyReserve();
    double GetMaxStamina();
    double GetMaxEnergyReserve();
    bool IsEnergyDepleted();
    void SetStamina(double Value);
    void SetEnergyReserve(double Value);
    void RestoreVitalsToFull();
    void UpdateStaminaAndEnergy(double DeltaSeconds, bool bSprinting, bool bMoving, const FVector& PlayerLocationCm, bool bFrozen);
    double GetMovementSpeedScale();
    bool CanSprint();
    FString GetVitalsSummary();

    // CORE-006-E: survival clock, cold exposure, shelter recovery and hydration.
    double GetSurvivalClockSeconds();
    double GetWarmth();
    double GetHydration();
    void SetSurvivalClockSeconds(double Value);
    void SetWarmth(double Value);
    void SetHydration(double Value);
    bool IsInsideSelectedShelter(const FVector& PlayerLocationCm);
    bool IsPolarColdZone(const FVector& PlayerLocationCm);
    bool IsMountainStreamWater(const FVector& PlayerLocationCm);
    FString GetEnvironmentStateName(const FVector& PlayerLocationCm);
    void UpdateEnvironment(double DeltaSeconds, const FVector& PlayerLocationCm, bool bFrozen);
    FString GetEnvironmentSummary(const FVector& PlayerLocationCm);
    bool DescribeDroppedPileVisual(int32 Index, FString& OutDetail);

    // CORE-006-F: Lab 01 workbench repair and crafting.
    bool IsNearWorkbench(const FVector& PlayerLocationCm);
    bool IsWorkbenchRepaired();
    bool IsWaterRecipeUnlocked();
    int32 GetInsulationCount();
    int32 GetPurifiedWaterCount();
    int32 GetSelectedRecipe();
    void SetWorkbenchRepaired(bool bRepaired);
    void SetInsulationCount(int32 Count);
    void SetPurifiedWaterCount(int32 Count);

    // CORE-006-G: survival settings, incapacitation and Lab 01 recovery.
    bool IsSurvivalDisabled();
    const TCHAR* GetSurvivalModeName();
    void SetSurvivalDisabled(bool bDisabled);
    bool ToggleSurvivalMode();
    bool SaveSurvivalSettings();
    bool LoadSurvivalSettings();
    bool IsPlayerIncapacitated();
    void RecoverPlayerAtLab01();
    int32 GetRecoveryCount();

    void CycleWorkbenchRecipe();
    bool TryUseWorkbench(FString& OutDetail);
    FString GetWorkbenchSummary(const FVector& PlayerLocationCm);
}



