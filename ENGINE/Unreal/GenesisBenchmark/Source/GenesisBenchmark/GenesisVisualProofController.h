#pragma once

#include "CoreMinimal.h"

class AGenesisSimulationHost;

struct FGenesisCaptureCompletion
{
    uint64 SessionId = 0;
    int32 CheckpointId = -1;
    uint64 CaptureId = 0;
    bool bSuccess = false;
};

class IGenesisVisualCaptureAdapter
{
public:
    virtual ~IGenesisVisualCaptureAdapter() = default;
    virtual bool PollRenderAcknowledgement(bool& bAcknowledged) = 0;
    virtual bool RequestCapture(uint64 SessionId, int32 CheckpointId, uint64 CaptureId) = 0;
    virtual bool PollCapture(bool& bCompleted, FGenesisCaptureCompletion& Completion) = 0;
    virtual void CancelCapture(uint64 SessionId, uint64 CaptureId) = 0;
};

class FGenesisVisualProofController
{
public:
    enum class EState : uint8 { WaitReady, Advance, Hold, WaitRender, RequestCapture, WaitCapture, Validate, NextCheckpoint, Complete, Failed };
    FGenesisVisualProofController();
    ~FGenesisVisualProofController();
    bool Start(AGenesisSimulationHost* InHost);
    bool ConfigureElapsedAdvancement(int32 InMinimumHoldFrames = 31);
    bool SetCaptureAdapter(TSharedPtr<IGenesisVisualCaptureAdapter> InAdapter) { if (bStarted) return false; Adapter = MoveTemp(InAdapter); return Adapter.IsValid(); }
    bool SetClock(TFunction<double()> InClock) { if (bStarted || !InClock) return false; Clock = MoveTemp(InClock); return true; }
    void Tick(float DeltaSeconds, bool bCameraReady, bool bViewportReady);
    void NotifyCaptureCompleted(const FGenesisCaptureCompletion& Completion);
    EState GetState() const { return State; }
    uint64 GetActualCheckpointTick() const { return ActualTick; }
    int32 GetHoldFrames() const { return HoldFrames; }
    bool IsComplete() const { return State == EState::Complete; }
    bool IsFailed() const { return State == EState::Failed; }
    uint64 GetCancellationCount() const { return CancellationCount; }
    uint64 GetRejectionCount() const { return RejectionCount; }
    FString GetRejectionReason() const { return RejectionReason; }
    bool IsCaptureOutstanding() const { return bOutstanding; }
    uint64 GetPendingCaptureId() const { return PendingCaptureId; }
    uint64 GetSessionId() const { return SessionId; }
    int32 GetCheckpoint() const { return Checkpoint; }
    FString GetFailureReason() const { return FailureReason; }

private:
    void CancelOutstandingCapture();
    void ReleaseAdvancement();
    void Transition(EState Next);
    TWeakObjectPtr<AGenesisSimulationHost> Host;
    EState State = EState::WaitReady;
    int32 Checkpoint = 0;
    int32 HoldFrames = 0;
    int32 MinimumHoldFrames = 31;
    bool bUseElapsedAdvancement = false;
    uint64 ActualTick = 0;
    uint64 PendingCaptureId = 0;
    uint64 SessionId = 0;
    uint64 AdvancementLease = 0;
    TSharedPtr<IGenesisVisualCaptureAdapter> Adapter;
    TFunction<double()> Clock;
    double LastTime = 0.0;
    double StateDeadline = 0.0;
    bool bStarted = false;
    bool bOutstanding = false;
    FString FailureReason;
    FString RejectionReason;
    uint64 CancellationCount = 0;
    uint64 RejectionCount = 0;
    bool bCancelled = false;
    bool bHasCompletedTransaction = false;
    uint64 CompletedSessionId = 0;
    int32 CompletedCheckpointId = -1;
    uint64 CompletedCaptureId = 0;
    void FailOnce(const TCHAR* Reason = TEXT("InvalidState"));
    void RejectCompletion(const FGenesisCaptureCompletion& Completion);
};
