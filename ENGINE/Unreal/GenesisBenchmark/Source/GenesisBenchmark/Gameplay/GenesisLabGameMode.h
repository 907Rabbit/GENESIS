#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GenesisSimulationHost.h"
#include "GenesisLabGameMode.generated.h"

class AGenesisLabCharacter;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UDirectionalLightComponent;

UCLASS()
class AGenesisLabGameMode final : public AGameModeBase
{
    GENERATED_BODY()

public:
    AGenesisLabGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

    bool Select(APlayerController* Player);
    void ClearSelection();
    bool SpawnBody();
    bool ApplyImpulse();
    bool RemoveBody();
    bool ResetExperiment();
    bool ToggleTime();
    bool SingleStep();
    bool SaveExperiment();
    bool RestoreExperiment();
    void ToggleMenu();
    void ChangeMass();
    void ChangeSensitivity(double Offset);
    bool IsMenuOpen() const { return bMenu; }
    bool IsPaused() const { return bPaused || bFaulted; }
    bool IsReady() const { return Host && Lease; }
    double GetSensitivity() const { return Sensitivity; }
    double GetSpawnMass() const { return SpawnMass; }
    uint64 GetSelection() const { return Selection; }
    const FString& GetMessage() const { return Message; }
    bool IsDiscoveryToastVisible() const;
    const FString& GetDiscoveryToast() const { return DiscoveryToast; }
    AGenesisSimulationHost::FLabReading Read() const;
    FString GetPlayerRegion(const FVector& Location) const;
    FString GetNearestLandmark(const FVector& Location) const;
    bool IsLocationOutdoors(const FVector& Location) const;
    double SampleWorldGroundZ(double X, double Y) const;
    int32 GetActiveChunkCount() const;
    int32 GetTotalChunksLoaded() const;
    int32 GetTotalChunksUnloaded() const;
    FIntPoint GetCurrentChunkCoord() const;
    bool IsNearFieldPad(const FVector& Location) const;
    FVector GetFieldProxyLocation() const;
    bool IsFieldProxyChaosDisabled() const;
    int32 GetDiscoveredSiteCount() const;
    int32 GetTotalSiteCount() const;
    int32 GetActiveProceduralProps() const;
    int32 GetTotalProceduralPropsUnloaded() const;
    FString GetBiomeAt(const FVector& Location) const;
    void CycleWaypoint();
    void SetWaypointIndex(int32 Index);
    bool SelectNextUndiscoveredWaypoint();
    FString GetWaypointSummary(const FVector& Location) const;
    FVector GetActiveWaypointLocation() const;
    void CycleAtmosphere();
    void SetAtmospherePreset(int32 Index);
    FString GetAtmosphereName() const;
    void ToggleSurveyMap();
    void SetSurveyMapOpen(bool bOpen);
    bool IsSurveyMapOpen() const { return bSurveyMapOpen; }
    int32 GetActiveWaypointIndex() const { return ActiveWaypointIndex; }
    bool IsSiteDiscovered(int32 Index) const;
    FString GetSiteName(int32 Index) const;
    FVector GetSiteLocation(int32 Index) const;
    int32 GetInstancedBatchCount() const;
    int32 GetTotalStaticInstances() const;
    void ToggleGraphicsPreset();
    void ToggleSurvivalMode();
    void SetGraphicsPreset(bool bQuality);
    bool IsQualityGraphicsPreset() const { return bQualityGraphics; }
    FString GetGraphicsPresetName() const { return bQualityGraphics ? TEXT("QUALITY") : TEXT("PERFORMANCE"); }
    bool FastTravelToWaypoint();
    void ToggleSurveyLog();
    void SetSurveyLogOpen(bool bOpen);
    bool IsSurveyLogOpen() const { return bSurveyLogOpen; }
    FString GetActiveSurveyLogTitle() const { return ActiveSurveyLogTitle; }
    FString GetActiveSurveyLogBody() const { return ActiveSurveyLogBody; }
    int32 GetLoggedTerminalCount() const;
    int32 GetTotalTerminalCount() const;
    int32 GetAmbientDustCount() const;
    bool SaveExplorationProgress();
    bool LoadExplorationProgress();
    bool CollectOrLoadSpecimen();
    int32 GetCollectedSpecimenCount() const;
    int32 GetTotalSpecimenCount() const;
    FString GetCarriedSpecimenName() const;
    void ToggleSpecimenCatalog();
    void SetSpecimenCatalogOpen(bool bOpen);
    bool IsSpecimenCatalogOpen() const { return bSpecimenCatalogOpen; }
    void ToggleSurveyProgress();
    void SetSurveyProgressOpen(bool bOpen);
    bool IsSurveyProgressOpen() const { return bSurveyProgressOpen; }
    void ToggleControlsHelp();
    void SetControlsHelpOpen(bool bOpen);
    bool IsControlsHelpOpen() const { return bControlsHelpOpen; }
    int32 GetMeasuredSpecimenCount() const;
    int32 GetScrapMetalCount() const;
    int32 GetStoneResourceCount() const;
    int32 GetEnergyCellCount() const;
    FString GetResourceCountSummary() const;
    void ToggleInventory();
    void SetInventoryOpen(bool bOpen);
    bool IsInventoryOpen() const { return bInventoryOpen; }
    void CycleInventorySelection();
    bool DropSelectedResource();
    void ToggleSunCycle();
    void SetSunCycleEnabled(bool bEnable);
    bool IsSunCycleEnabled() const { return bSunCycleEnabled; }
    double GetSunCyclePitchDeg() const { return LastSunPitchDeg; }
    static FTransform StartView();

private:
    UPROPERTY() TObjectPtr<AGenesisSimulationHost> Host;
    UPROPERTY() TObjectPtr<AActor> Start;
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> FieldProxy;
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> WorldSun;
    int32 ActiveWaypointIndex = 7;
    int32 AtmospherePreset = 0;
    bool bSurveyMapOpen = false;
    bool bQualityGraphics = false;
    bool bSurveyLogOpen = false;
    bool bSpecimenCatalogOpen = false;
    bool bControlsHelpOpen = false;
    bool bSurveyProgressOpen = false;
    bool bInventoryOpen = false;
    bool bSunCycleEnabled = false;
    double SunCyclePhase = 0.0;
    double LastSunPitchDeg = -45.0;
    FString ActiveSurveyLogTitle;
    FString ActiveSurveyLogBody;
    UPROPERTY() TObjectPtr<UMaterialInterface> Concrete;
    UPROPERTY() TObjectPtr<UMaterialInterface> Steel;
    UPROPERTY() TObjectPtr<UMaterialInterface> Wood;
    UPROPERTY() TObjectPtr<UMaterialInterface> Stone;
    uint64 Lease = 0;
    uint64 Selection = 0;
    double SpawnMass = 1.0;
    double Sensitivity = 1.0;
    bool bPaused = false;
    bool bMenu = false;
    bool bFaulted = false;
    bool bPausedBeforeMenu = false;
    bool bPreviousScreenMessages = true;
    FString Message = TEXT("Follow the instrument rail to begin.");
    FString DiscoveryToast;
    double DiscoveryToastUntil = -1.0;
    FString SavePath;

    bool Reply(bool bAccepted, const TCHAR* Accepted, const TCHAR* Rejected);
    uint64 TravelTarget() const;
    bool PauseAtTravelLimit();
    void BuildLaboratory();
    void BuildFieldProxy();
    void SyncFieldProxy();
    void Box(const FVector& Centre, const FVector& Size, UMaterialInterface* Material, bool bSolid = true);
    void Label(const FVector& Centre, const FRotator& Rotation, const TCHAR* Text, float Size);
    void TickQualification(float DeltaSeconds);
    FString EvidencePath;
    int32 QualificationStage = 0;
    double StageTime = 0.0;
    double PreviousFrameTime = 0.0;
    TArray<double> FrameMilliseconds;
    FVector FirstPlayerPosition;
    FRotator FirstPlayerRotation;
    uint64 PausedTick = 0;
    AGenesisSimulationHost::FLabReading ExpectedContinuation;
    FString ExpectedWorld;
    FString ExpectedScheduler;
    FString QualificationTrace;
    FString LastScreenshot;
    void Capture(const TCHAR* Name);
    void FinishQualification(bool bPassed);
    bool CheckQualification(bool bCondition, const TCHAR* Name);
};
