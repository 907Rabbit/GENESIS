#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "GenesisSimulationHost.h"
#include "GenesisVisualProofController.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"

namespace
{
using EState = FGenesisVisualProofController::EState;
using EMode = AGenesisSimulationHost::EAdvancementMode;
using EFault = AGenesisSimulationHost::EAutomationFault;
using EResult = AGenesisSimulationHost::EControlledAdvance;

class FStageCCapture final : public IGenesisVisualCaptureAdapter
{
public:
    bool PollRenderAcknowledgement(bool& bAck) override { bAck = true; return true; }
    bool RequestCapture(uint64 Session, int32 Checkpoint, uint64 Capture) override
    {
        ++Requests;
        Pending = FGenesisCaptureCompletion{Session, Checkpoint, Capture, true};
        return true;
    }
    bool PollCapture(bool& bDone, FGenesisCaptureCompletion& Result) override
    {
        bDone = Pending.IsSet();
        if (bDone) { Result = Pending.GetValue(); Pending.Reset(); }
        return true;
    }
    void CancelCapture(uint64, uint64) override { ++Cancellations; Pending.Reset(); }
    int32 Requests = 0;
    int32 Cancellations = 0;
private:
    TOptional<FGenesisCaptureCompletion> Pending;
};

struct FStageCObservation
{
    uint64 Tick;
    uint64 Lease;
    uint64 PublishedTick;
    FVector Proxy;
    double Position;
    int32 Dispatches;
    int32 Publications;
    int32 Checkpoint;
    int32 Requests;
    int32 Cancellations;
    EState Controller;
    EMode Mode;
    FString Scheduler;

    bool SamePublication(const FStageCObservation& Other) const
    {
        return Publications == Other.Publications && PublishedTick == Other.PublishedTick &&
            Proxy == Other.Proxy && Position == Other.Position;
    }
};

struct FStageCFixture
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AGenesisSimulationHost* Host = World ? World->SpawnActor<AGenesisSimulationHost>() : nullptr;
    TSharedRef<FStageCCapture> Adapter = MakeShared<FStageCCapture>();
    TUniquePtr<FGenesisVisualProofController> Controller = MakeUnique<FGenesisVisualProofController>();
    int32 Dispatches = 0;
    int32 Publications = 0;

    FStageCFixture()
    {
        if (!Host) return;
        Host->InitializeForAutomation();
        AGenesisSimulationHost::AutomationAdvanceObserver = [this](bool bPublication)
        {
            if (bPublication) ++Publications;
            else ++Dispatches;
        };
        Controller->SetCaptureAdapter(Adapter);
        Controller->SetClock([] { return 0.0; });
    }
    ~FStageCFixture()
    {
        Controller.Reset();
        AGenesisSimulationHost::AutomationAdvanceObserver = nullptr;
        if (World) World->DestroyWorld(false);
    }
    void Update() { Controller->Tick(0.016f, true, true); }
    bool Start() { return Host && Controller->Start(Host); }
    FStageCObservation Observe() const
    {
        return {Host->GetAuthoritativeTick(), Host->GetControlledLeaseForAutomation(), uint64(Host->AuthoritativeTick),
            Host->GetActualProxyLocation(), Host->AuthoritativePositionMetres, Dispatches, Publications,
            Controller ? Controller->GetCheckpoint() : -1, Adapter->Requests, Adapter->Cancellations,
            Controller ? Controller->GetState() : EState::Failed,
            Host->GetAdvancementMode(), Host->ObserveSchedulerForAutomation()};
    }
    bool ReachAdvanceAt(uint64 Tick)
    {
        for (int I = 0; I < 250 && !Controller->IsFailed(); ++I)
        {
            if (Controller->GetState() == EState::Advance && Controller->GetCheckpoint() == 1 &&
                Host->GetAuthoritativeTick() == Tick) return true;
            Update();
        }
        return false;
    }
};

FString Csv(FString Value)
{
    Value.ReplaceInline(TEXT("\r"), TEXT(""));
    Value.ReplaceInline(TEXT("\n"), TEXT("|"));
    Value.ReplaceInline(TEXT("\""), TEXT("\"\""));
    return TEXT("\"") + Value + TEXT("\"");
}

bool WriteEvidence(const TCHAR* Name, const FString& Data)
{
    FString Directory;
    if (!FParse::Value(FCommandLine::Get(), TEXT("GenesisStageCEvidence="), Directory)) return false;
    const FString File = Directory / Name;
    return !IFileManager::Get().FileExists(*File) &&
        FFileHelper::SaveStringToFile(Data, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageCSchedulerFaults, "Genesis.Simulation.VisualProofController.StageC.SchedulerFaults",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageCSchedulerFaults::RunTest(const FString&)
{
    struct FCase { const TCHAR* Name; EFault Fault; uint64 Tick; const TCHAR* Reason; const TCHAR* Detail; int32 Dispatches; };
    const FCase Cases[] = {
        {TEXT("F10"), EFault::RejectionWatermark, 0, TEXT("SchedulerRejected"), TEXT("accepted=0 processed=0 message=scheduler capacity or sequence watermark exhausted"), 1},
        {TEXT("F11"), EFault::PausedScheduler, 0, TEXT("NoAuthoritativeProgress"), TEXT("accepted=1 processed=0"), 1},
        {TEXT("F12-A"), EFault::OversizedCandidate, 448, TEXT("TargetExceeded"), TEXT("candidate=53 target=500 dispatch=not_called"), 0},
        {TEXT("F12-B"), EFault::ExternalTick, 0, TEXT("UnexpectedAuthoritativeTick"), TEXT(""), 0}
    };
    FString Evidence = TEXT("id,lease,controller_before,controller_after,checkpoint_before,checkpoint_after,tick_before_injection,tick_before_update,tick_after,dispatch_before_update,dispatch_after,publication_before,publication_after,proxy_before_cm,proxy_after_cm,expected_reason,observed_reason,scheduler_result,requests_before,requests_after,lease_after,pass\n");
    for (const auto& Case : Cases)
    {
        FStageCFixture F;
        if (!TestTrue(Case.Name, F.Start() && F.ReachAdvanceAt(Case.Tick))) return false;
        const auto Setup = F.Observe();
        F.Host->AutomationAdvanceDetail.Reset();
        const bool bInjected = F.Host->InjectAdvancementFault(Case.Fault);
        const auto Before = F.Observe();
        F.Update();
        const auto After = F.Observe();
        F.Update();
        F.Update();
        const auto Terminal = F.Observe();
        const FString Detail = F.Host->AutomationAdvanceDetail;
        const FString Reason = F.Controller->GetFailureReason();
        const bool bExternalTick = Case.Fault == EFault::ExternalTick;
        const bool Good = bInjected && Setup.Lease && Setup.Controller == EState::Advance && Setup.Checkpoint == 1 &&
            Before.Tick == Setup.Tick + (bExternalTick ? 1 : 0) && Before.Dispatches == Setup.Dispatches + (bExternalTick ? 1 : 0) &&
            Before.SamePublication(Setup) && After.SamePublication(Before) && After.Tick == Before.Tick &&
            After.Dispatches == Before.Dispatches + Case.Dispatches && After.Checkpoint == Before.Checkpoint &&
            After.Requests == Before.Requests && After.Controller == EState::Failed && Reason == Case.Reason &&
            After.Lease == 0 && After.Mode == EMode::Realtime &&
            Terminal.Controller == After.Controller && Terminal.Tick == After.Tick && Terminal.SamePublication(After) &&
            Terminal.Dispatches == After.Dispatches && Terminal.Requests == After.Requests &&
            (bExternalTick ? Detail.IsEmpty() : Detail.Contains(Case.Detail));
        TestTrue(Case.Name, Good);
        Evidence += FString::Printf(TEXT("%s,%llu,%d,%d,%d,%d,%llu,%llu,%llu,%d,%d,%d,%d,%.17g,%.17g,%s,%s,%s,%d,%d,%llu,%s\n"),
            Case.Name, Before.Lease, int32(Before.Controller), int32(After.Controller), Before.Checkpoint, After.Checkpoint,
            Setup.Tick, Before.Tick, After.Tick, Before.Dispatches, After.Dispatches, Before.Publications, After.Publications,
            Before.Proxy.X, After.Proxy.X, Case.Reason, *Reason, *Csv(Detail), Before.Requests, After.Requests, After.Lease,
            Good ? TEXT("PASS") : TEXT("FAIL"));
    }
    return TestTrue(TEXT("write scheduler evidence"), WriteEvidence(TEXT("STAGE_C_SCHEDULER_FAULT_RESULTS.csv"), Evidence));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageCInterference, "Genesis.Simulation.VisualProofController.StageC.ExternalInterference",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageCInterference::RunTest(const FString&)
{
    const TCHAR* Operations[] = {TEXT("ActorTick"), TEXT("ManualStep"), TEXT("ExternalElapsed"), TEXT("Pause"),
        TEXT("Resume"), TEXT("CompetingController"), TEXT("ExternalLogical")};
    FString Evidence = TEXT("operation,active_lease,lease_after,result,tick_before,tick_after,dispatch_before,dispatch_after,publication_before,publication_after,controller_before,controller_after,mode_before,mode_after,scheduler_before,scheduler_after,pass\n");
    for (int I = 0; I < UE_ARRAY_COUNT(Operations); ++I)
    {
        FStageCFixture F;
        if (!TestTrue(TEXT("owned advance state"), F.Start() && F.ReachAdvanceAt(0))) return false;
        const auto Before = F.Observe();
        bool Accepted = false;
        FGenesisVisualProofController Competitor;
        Competitor.SetCaptureAdapter(MakeShared<FStageCCapture>());
        switch (I)
        {
        case 0: F.Host->Tick(0.064f); break;
        case 1: Accepted = F.Host->StepSimulation(); break;
        case 2: Accepted = F.Host->AdvanceElapsedMicroseconds(64000); break;
        case 3: Accepted = F.Host->PauseSimulation(); break;
        case 4: Accepted = F.Host->ResumeSimulation(); break;
        case 5: Accepted = Competitor.Start(F.Host); break;
        case 6: Accepted = F.Host->AdvanceLogicalMicroseconds(64000); break;
        }
        const auto After = F.Observe();
        const bool Good = !Accepted && Before.Lease != 0 && After.Lease == Before.Lease &&
            Before.Mode == EMode::Controlled && After.Mode == Before.Mode && After.Controller == Before.Controller &&
            After.Tick == Before.Tick && After.Dispatches == Before.Dispatches && After.SamePublication(Before) &&
            After.Scheduler == Before.Scheduler &&
            (I != 5 || Competitor.GetFailureReason() == TEXT("OwnershipUnavailable"));
        TestTrue(Operations[I], Good);
        Evidence += FString::Printf(TEXT("%s,%llu,%llu,%s,%llu,%llu,%d,%d,%d,%d,%d,%d,%d,%d,%s,%s,%s\n"),
            Operations[I], Before.Lease, After.Lease, I == 0 ? TEXT("SUPPRESSED_VOID_ENTRY") : Accepted ? TEXT("ACCEPTED") : TEXT("REJECTED"),
            Before.Tick, After.Tick, Before.Dispatches, After.Dispatches, Before.Publications, After.Publications,
            int32(Before.Controller), int32(After.Controller), int32(Before.Mode), int32(After.Mode),
            *Csv(Before.Scheduler), *Csv(After.Scheduler), Good ? TEXT("PASS") : TEXT("FAIL"));
    }
    return TestTrue(TEXT("write interference evidence"), WriteEvidence(TEXT("STAGE_C_EXTERNAL_INTERFERENCE_RESULTS.csv"), Evidence));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageCOwnership, "Genesis.Simulation.VisualProofController.StageC.Ownership",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageCOwnership::RunTest(const FString&)
{
    const TCHAR* Cases[] = {TEXT("AuthorizedAdvance"), TEXT("CompletionRelease"), TEXT("FailureRelease"),
        TEXT("DestructorRelease"), TEXT("EndPlayInvalidation"), TEXT("StaleLease"), TEXT("LegacyAfterRelease")};
    FString Evidence = TEXT("case,lease_before,lease_after,tick_before,tick_after,dispatch_before,dispatch_after,publication_before,publication_after,controller_after,observed,pass\n");
    for (int I = 0; I < UE_ARRAY_COUNT(Cases); ++I)
    {
        FStageCFixture F;
        if (!TestTrue(TEXT("owned advance state"), F.Start() && F.ReachAdvanceAt(0))) return false;
        const auto Before = F.Observe();
        bool Good = false;
        FString Observed;
        switch (I)
        {
        case 0:
            F.Update();
            Good = F.Host->GetAuthoritativeTick() == Before.Tick + 64 && F.Dispatches == Before.Dispatches + 1 &&
                F.Publications == Before.Publications + 1 && F.Host->AuthoritativeTick == 64 &&
                FMath::IsNearlyEqual(F.Host->GetActualProxyLocation().X, 6.4, 1e-9);
            Observed = TEXT("owner dispatched and published");
            break;
        case 1:
            for (int J = 0; J < 250 && !F.Controller->IsComplete() && !F.Controller->IsFailed(); ++J) F.Update();
            Good = F.Controller->IsComplete() && F.Host->GetAuthoritativeTick() == 1500;
            Observed = TEXT("lifecycle reached Complete");
            break;
        case 2:
            F.Controller->Tick(-1.0f, true, true);
            Good = F.Controller->IsFailed() && F.Controller->GetFailureReason() == TEXT("InvalidTime");
            Observed = F.Controller->GetFailureReason();
            break;
        case 3:
            F.Controller.Reset();
            Good = true;
            Observed = TEXT("controller destroyed");
            break;
        case 4:
            F.Host->EndPlay(EEndPlayReason::Destroyed);
            F.Update();
            Good = !F.Host->IsVisualProofHostAvailable() && F.Controller->GetFailureReason() == TEXT("HostUnavailable") &&
                F.Host->AcquireControlledAdvancement() == 0 && F.Dispatches == Before.Dispatches && F.Publications == Before.Publications;
            Observed = F.Controller->GetFailureReason();
            break;
        case 5:
        {
            F.Controller.Reset();
            const uint64 NewLease = F.Host->AcquireControlledAdvancement();
            const auto Stale = F.Host->AdvanceControlled(Before.Lease, Before.Tick, 1, 500);
            Good = NewLease && NewLease != Before.Lease && Stale == EResult::Unauthorized &&
                !F.Host->ReleaseControlledAdvancement(Before.Lease) && F.Host->GetControlledLeaseForAutomation() == NewLease &&
                F.Dispatches == Before.Dispatches && F.Publications == Before.Publications;
            Good = F.Host->ReleaseControlledAdvancement(NewLease) && Good;
            Observed = FString::Printf(TEXT("replacement=%llu stale=%d"), NewLease, int32(Stale));
            break;
        }
        case 6:
            F.Controller.Reset();
            Good = F.Host->PauseSimulation() && F.Host->StepSimulation() && F.Host->ResumeSimulation();
            F.Host->Tick(0.064f);
            Good = Good && F.Host->AdvanceElapsedMicroseconds(1000) && F.Host->GetAuthoritativeTick() > Before.Tick + 2 &&
                F.Dispatches == Before.Dispatches + 3 && F.Publications == Before.Publications + 3;
            Observed = TEXT("pause manual step resume actor tick and elapsed accepted");
            break;
        }
        const bool Live = F.Host->IsVisualProofHostAvailable();
        const uint64 LeaseAfter = F.Host->GetControlledLeaseForAutomation();
        const bool bReleased = I == 0 ? LeaseAfter == Before.Lease :
            LeaseAfter == 0 && (!Live || F.Host->GetAdvancementMode() == EMode::Realtime);
        Good = Good && Before.Lease != 0 && bReleased;
        TestTrue(Cases[I], Good);
        const FString TickAfter = Live ? LexToString(F.Host->GetAuthoritativeTick()) : TEXT("NOT_APPLICABLE_WORLD_DESTROYED");
        const FString StateAfter = F.Controller ? LexToString(int32(F.Controller->GetState())) : TEXT("NOT_APPLICABLE_CONTROLLER_DESTROYED");
        Evidence += FString::Printf(TEXT("%s,%llu,%llu,%llu,%s,%d,%d,%d,%d,%s,%s,%s\n"),
            Cases[I], Before.Lease, LeaseAfter, Before.Tick, *TickAfter, Before.Dispatches, F.Dispatches,
            Before.Publications, F.Publications, *StateAfter, *Csv(Observed), Good ? TEXT("PASS") : TEXT("FAIL"));
    }
    return TestTrue(TEXT("write ownership evidence"), WriteEvidence(TEXT("STAGE_C_OWNERSHIP_RESULTS.csv"), Evidence));
}
#endif
