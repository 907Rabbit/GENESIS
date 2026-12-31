#pragma once

#include "CoreMinimal.h"
#include "GenesisVisualProofController.h"

class AGenesisSimulationHost;
class UGameViewportClient;

// Real-RHI capture adapter for CORE-003E-2-B2-R3A-R4B.
// NullRHI acknowledgements are rejected. Image completion is the game-viewport
// readback of the frame requested after the synchronized proxy has rendered.
class FGenesisRealRhiCaptureAdapter final : public IGenesisVisualCaptureAdapter
{
public:
    explicit FGenesisRealRhiCaptureAdapter(const FString& InSessionDirectory);
    ~FGenesisRealRhiCaptureAdapter() override;

    void Bind(AGenesisSimulationHost* InHost, FGenesisVisualProofController* InController);
    void ArmObservation(uint64 InSessionId);
    void ObserveEndFrame();
    const FString& GetSessionDirectory() const { return SessionDirectory; }
    int32 GetPausedFrameCount() const { return PausedFrameCount; }
    uint64 GetDispatchCount() const;
    uint64 GetPublicationCount() const;

    bool PollRenderAcknowledgement(bool& bAcknowledged) override;
    bool RequestCapture(uint64 InSessionId, int32 InCheckpointId, uint64 InCaptureId) override;
    bool PollCapture(bool& bCompleted, FGenesisCaptureCompletion& Completion) override;
    void CancelCapture(uint64 InSessionId, uint64 InCaptureId) override;

private:
    void HandleScreenshot(int32 Width, int32 Height, const TArray<FColor>& Colors);
    void UnbindScreenshot();
    bool ViewportReady() const;
    void Append(const FString& Path, const FString& Line) const;
    FString StateName() const;

    FString SessionDirectory;
    TWeakObjectPtr<AGenesisSimulationHost> Host;
    FGenesisVisualProofController* Controller = nullptr;
    FDelegateHandle ScreenshotHandle;
    uint64 SessionId = 0;
    bool bObserving = false;

    bool bAckBaselineValid = false;
    int32 AckCheckpoint = -1;
    uint64 AckBaselineFrame = 0;
    uint64 AckFrame = 0;
    uint64 AckTick = 0;
    FVector AckProxy = FVector::ZeroVector;

    bool bCaptureOutstanding = false;
    bool bCancelled = false;
    bool bImageReady = false;
    bool bSaveFailed = false;
    bool bDelivered = false;
    int32 ActiveCheckpoint = -1;
    uint64 ActiveCaptureId = 0;
    uint64 ActiveTick = 0;
    double ActivePositionM = 0.0;
    double ActiveVelocity = 0.0;
    FVector ActiveProxy = FVector::ZeroVector;
    uint64 RequestFrame = 0;
    uint64 CompletedFrame = 0;
    int32 CompletedWidth = 0;
    int32 CompletedHeight = 0;
    FString ActivePath;
    FString ActiveFilename;
    FString RequestUtc;
    FString CompletionUtc;
    int32 PausedFrameCount = 0;
    TSet<uint64> PausedFramesSeen;
};
