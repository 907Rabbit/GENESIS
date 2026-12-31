#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GenesisVisualProofController.h"
#include "GenesisBenchmarkGameMode.generated.h"

UCLASS()
class GENESISBENCHMARK_API AGenesisBenchmarkGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    AGenesisBenchmarkGameMode();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;

private:
    void LogRuntimeState();
    void TickRealRhiWarmup();
    void WriteRealRhiHardwareInventory();
    void FinishRealRhiSession();
    void HandleVisualEndFrame();
    void SampleR3BFrame();
    bool bR3BPerformance = false;
    int32 R3BFrameSamples = 0;
    int32 R3BWarmupFrames = 0;
    bool bR3BRendererReady = false;
    uint64 R3BLastFrame = MAX_uint64;
    uint64 R3BLastDispatch = 0;
    double R3BLastEndFrame = 0.;
    double R3BLastSchedulerSeconds = 0.;
    FString R3BFrameCsv;
    class FGenesisRealRhiCaptureAdapter* RealRhiAdapter = nullptr;
    bool bRealRhiVisualProof = false;
    bool bVisualControllerStarted = false;
    bool bVisualSessionFinished = false;
    int32 RealRhiIdleFrames = 0;
    double VisualWarmupStartSeconds = 0.0;
    double VisualLastWarmupLogSeconds = 0.0;
    int32 LastLoggedShaderJobs = -1;
    FString VisualSessionDirectory;
    FString RealRhiFailureOverride;
    FDelegateHandle VisualEndFrameHandle;
    void ApplyRuntimeScreenPercentage();
    void EmitDevelopmentTelemetry();
    void RunCaptureStep();
    void RequestCapture(const FString& Name, bool bShowUI);
    void CaptureViewportPng(FString Name, bool bShowUI);
    void TickAuthoritativeVisualProof(float DeltaSeconds);
    bool AdvanceHostToTick(uint64 TargetTick);
    float RuntimeStateLogSeconds = 0.f;
    float CaptureElapsedSeconds = 0.f;
    int32 CaptureStep = 0;
    bool bCaptureSequence = false;
    bool bSingleCapture = false;
    bool bR6BCapture = false;
    bool bR6BArtCapture = false;
    bool bR6CArtCapture = false;
    bool bUnlitCapture = false;
    FString PendingScreenshotPath;
    bool bPerformanceCapture = false;
    bool bPerformanceStarted = false;
    float PerformanceElapsedSeconds = 0.f;
    float PerformanceMeasureSeconds = 60.f;
    FString PerformanceLabel;
    bool bDevelopmentTelemetry = false;
    bool bAuthoritativeVisualProof = false;
    bool bVisualCapturePending = false;
    int32 VisualProofStage = 0;
    int32 VisualHoldFrames = 0;
    uint64 VisualLastTick = 0;
    TWeakObjectPtr<class AGenesisSimulationHost> VisualHost;
    TUniquePtr<FGenesisVisualProofController> VisualController;
    TSharedPtr<IGenesisVisualCaptureAdapter> VisualCaptureAdapter;
    FString VisualTracePath;
    bool bScreenPercentageRequested = false;
    bool bScreenPercentageApplied = false;
    float RequestedScreenPercentage = 100.f;
    float DevelopmentTelemetrySeconds = 0.f;
};
