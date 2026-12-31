#include "GenesisVisualProofController.h"
#include "GenesisSimulationHost.h"

namespace { constexpr uint64 Checkpoints[] = {0, 500, 1000, 1000, 1500}; }

FGenesisVisualProofController::FGenesisVisualProofController() : Clock([] { return FPlatformTime::Seconds(); }) {}

bool FGenesisVisualProofController::ConfigureElapsedAdvancement(int32 InMinimumHoldFrames)
{
    if (bStarted || IsFailed() || InMinimumHoldFrames < 31) return false;
    bUseElapsedAdvancement = true;
    MinimumHoldFrames = InMinimumHoldFrames;
    return true;
}

FGenesisVisualProofController::~FGenesisVisualProofController()
{
    CancelOutstandingCapture();
    ReleaseAdvancement();
}

void FGenesisVisualProofController::CancelOutstandingCapture()
{
    if (Adapter && bOutstanding && !bCancelled)
    {
        bOutstanding = false;
        bCancelled = true;
        ++CancellationCount;
        Adapter->CancelCapture(SessionId, PendingCaptureId);
    }
    bOutstanding = false;
}

void FGenesisVisualProofController::ReleaseAdvancement()
{
    if (AdvancementLease && Host.IsValid()) Host->ReleaseControlledAdvancement(AdvancementLease);
    AdvancementLease = 0;
}

void FGenesisVisualProofController::FailOnce(const TCHAR* Reason)
{
    if (State == EState::Complete || State == EState::Failed) return;
    FailureReason = Reason;
    Transition(EState::Failed);
    CancelOutstandingCapture();
    ReleaseAdvancement();
}

bool FGenesisVisualProofController::Start(AGenesisSimulationHost* InHost)
{
    if (bStarted || State == EState::Complete || State == EState::Failed) return false;
    if (!IsValid(InHost) || !Adapter) { FailOnce(TEXT("Startup")); return false; }
    LastTime = Clock();
    if (!FMath::IsFinite(LastTime) || LastTime < 0.0 || !FMath::IsFinite(LastTime + 10.0) || LastTime + 10.0 <= LastTime) { FailOnce(TEXT("InvalidTime")); return false; }
    bStarted = true;
    Host = InHost;
    SessionId = FPlatformTime::Cycles64();
    AdvancementLease = Host->AcquireControlledAdvancement();
    if (!AdvancementLease) { FailOnce(TEXT("OwnershipUnavailable")); return false; }
    ActualTick = Host->GetAuthoritativeTick();
    Transition(EState::WaitReady);
    return true;
}

void FGenesisVisualProofController::Transition(EState Next)
{
    State = Next;
    if (Next == EState::WaitReady || Next == EState::WaitRender || Next == EState::WaitCapture) StateDeadline = LastTime + 10.0;
    UE_LOG(LogTemp, Display, TEXT("GENESIS_VISUAL_CONTROLLER state=%d checkpoint=%d actual_tick=%llu"), static_cast<int32>(State), Checkpoint, (unsigned long long)ActualTick);
}

void FGenesisVisualProofController::Tick(float DeltaSeconds, bool bCameraReady, bool bViewportReady)
{
    if (State == EState::Complete || State == EState::Failed) return;
    const double Now = Clock();
    if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds < 0 || !FMath::IsFinite(Now) || Now < 0 || Now < LastTime || !FMath::IsFinite(Now + 10.0) || Now + 10.0 <= Now) { FailOnce(TEXT("InvalidTime")); return; }
    LastTime = Now;
    if (!Host.IsValid() || Host->IsActorBeingDestroyed() || !Host->IsVisualProofHostAvailable()) { FailOnce(TEXT("HostUnavailable")); return; }
    if (Host->GetAuthoritativeTick() != ActualTick) { FailOnce(TEXT("UnexpectedAuthoritativeTick")); return; }
    if ((State == EState::WaitReady || State == EState::WaitRender || State == EState::WaitCapture) && Now >= StateDeadline) { FailOnce(State == EState::WaitReady ? TEXT("ReadinessTimeout") : State == EState::WaitRender ? TEXT("RenderTimeout") : TEXT("CaptureTimeout")); return; }
    if (State == EState::WaitReady)
    {
        if (!bCameraReady || !bViewportReady) return;
        Transition(EState::Advance);
        return;
    }
    if (State == EState::Advance)
    {
        const uint64 Target = Checkpoints[Checkpoint];
        if (ActualTick > Target) { FailOnce(TEXT("TargetExceeded")); return; }
        if (ActualTick < Target)
        {
            const uint64 Step = FMath::Min<uint64>(64, Target - ActualTick);
            using EResult = AGenesisSimulationHost::EControlledAdvance;
            const auto Result = bUseElapsedAdvancement
                ? Host->AdvanceControlledFrame(AdvancementLease, ActualTick, Target, DeltaSeconds)
                : Host->AdvanceControlled(AdvancementLease, ActualTick, Step, Target);
            switch (Result)
            {
            case EResult::Advanced: ActualTick = Host->GetAuthoritativeTick(); break;
            case EResult::Unauthorized: FailOnce(TEXT("OwnershipUnavailable")); break;
            case EResult::UnexpectedTick: FailOnce(TEXT("UnexpectedAuthoritativeTick")); break;
            case EResult::TargetExceeded: FailOnce(TEXT("TargetExceeded")); break;
            case EResult::SchedulerRejected: FailOnce(TEXT("SchedulerRejected")); break;
            case EResult::NoProgress: FailOnce(TEXT("NoAuthoritativeProgress")); break;
            case EResult::WaitingForTime: break;
            case EResult::InvalidElapsed: FailOnce(TEXT("InvalidElapsed")); break;
            }
            return;
        }
        Transition(Checkpoint == 3 ? EState::Hold : EState::WaitRender);
    }
    if (State == EState::Hold)
    {
        if (Host->GetAuthoritativeTick() != ActualTick) { FailOnce(); return; }
        ++HoldFrames;
        if (HoldFrames >= MinimumHoldFrames) Transition(EState::WaitRender);
        return;
    }
    if (State == EState::WaitCapture)
    {
        if (Adapter)
        {
            bool bCompleted = false; FGenesisCaptureCompletion Completion;
            if (!Adapter->PollCapture(bCompleted, Completion)) { FailOnce(TEXT("CapturePollRejected")); return; }
            if (bCompleted) { NotifyCaptureCompleted(Completion); return; }
        }
    }
    if (State == EState::WaitRender) { bool bAcknowledged = false; if (!Adapter->PollRenderAcknowledgement(bAcknowledged)) { FailOnce(TEXT("RenderRejected")); return; } if (bAcknowledged) Transition(EState::RequestCapture); return; }
    if (State == EState::RequestCapture)
    {
        ++PendingCaptureId;
        bCancelled = false;
        if (!Adapter->RequestCapture(SessionId, Checkpoint, PendingCaptureId)) { FailOnce(TEXT("CaptureRejected")); return; }
        bOutstanding = true;
        Transition(EState::WaitCapture);
        return;
    }
}

void FGenesisVisualProofController::RejectCompletion(const FGenesisCaptureCompletion& Completion)
{
    ++RejectionCount;
    if (bHasCompletedTransaction && Completion.SessionId == CompletedSessionId && Completion.CheckpointId == CompletedCheckpointId && Completion.CaptureId == CompletedCaptureId)
    {
        RejectionReason = bOutstanding ? TEXT("RejectedStale") : TEXT("RejectedDuplicate");
        return;
    }
    if (Completion.SessionId != SessionId) { RejectionReason = TEXT("RejectedSessionIdentity"); return; }
    if (Completion.CheckpointId != Checkpoint) { RejectionReason = TEXT("RejectedCheckpointIdentity"); return; }
    if (Completion.CaptureId != PendingCaptureId) { RejectionReason = TEXT("RejectedCaptureIdentity"); return; }
    RejectionReason = TEXT("RejectedNotOutstanding");
}

void FGenesisVisualProofController::NotifyCaptureCompleted(const FGenesisCaptureCompletion& Completion)
{
    if (State == EState::Complete || State == EState::Failed) return;
    const bool bMatchingOutstanding = State == EState::WaitCapture && bOutstanding && Completion.SessionId == SessionId && Completion.CheckpointId == Checkpoint && Completion.CaptureId == PendingCaptureId;
    if (!bMatchingOutstanding) { RejectCompletion(Completion); return; }
    bOutstanding = false;
    bHasCompletedTransaction = true;
    CompletedSessionId = Completion.SessionId;
    CompletedCheckpointId = Completion.CheckpointId;
    CompletedCaptureId = Completion.CaptureId;
    if (!Completion.bSuccess) { FailOnce(TEXT("CaptureFailed")); return; }
    Transition(EState::Validate);
    if (!Host.IsValid() || Host->IsActorBeingDestroyed() || !Host->IsVisualProofHostAvailable() || Host->GetAuthoritativeTick() != ActualTick) { FailOnce(); return; }
    if (++Checkpoint >= UE_ARRAY_COUNT(Checkpoints)) { Transition(EState::Complete); ReleaseAdvancement(); return; }
    HoldFrames = 0; Transition(EState::NextCheckpoint); Transition(EState::Advance);
}
