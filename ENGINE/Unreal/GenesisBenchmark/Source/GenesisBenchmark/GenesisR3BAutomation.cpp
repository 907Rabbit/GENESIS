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
constexpr uint64 Targets[] = {0, 500, 1000, 1000, 1500};
constexpr double ExpectedMetres[] = {0., .5, 1., 1., 1.5};

struct FCheckpoint
{
    FGenesisCaptureCompletion Key;
    uint64 Frame, Tick, Hash;
    double Position, Proxy, Velocity;
};

class FPartitionCapture final : public IGenesisVisualCaptureAdapter
{
public:
    AGenesisSimulationHost* Host = nullptr;
    uint64 Frame = 0;
    TArray<FCheckpoint> Requests, Completions;
    bool PollRenderAcknowledgement(bool& bAcknowledged) override { bAcknowledged = true; return true; }
    bool RequestCapture(uint64 Session, int32 Checkpoint, uint64 Capture) override
    {
        if (Pending.IsSet()) return false;
        Pending = FGenesisCaptureCompletion{Session, Checkpoint, Capture, true};
        Requests.Add(Observe(Pending.GetValue()));
        return true;
    }
    bool PollCapture(bool& bCompleted, FGenesisCaptureCompletion& Completion) override
    {
        bCompleted = Pending.IsSet();
        if (bCompleted)
        {
            Completion = Pending.GetValue();
            Completions.Add(Observe(Completion));
            Pending.Reset();
        }
        return true;
    }
    void CancelCapture(uint64, uint64) override { Pending.Reset(); }
private:
    TOptional<FGenesisCaptureCompletion> Pending;
    FCheckpoint Observe(const FGenesisCaptureCompletion& Key) const
    {
        return {Key, Frame, Host->GetAuthoritativeTick(), Host->ObserveCanonicalHashForAutomation(),
            Host->AuthoritativePositionMetres, Host->GetActualProxyLocation().X, Host->GetActualVelocityX()};
    }
};

bool SaveNew(const FString& Path, const FString& Data)
{
    return !IFileManager::Get().FileExists(*Path) &&
        FFileHelper::SaveStringToFile(Data, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void AppendCheckpoint(FString& Csv, const FCheckpoint& R, bool bRequest)
{
    const double Expected = ExpectedMetres[R.Key.CheckpointId];
    Csv += FString::Printf(TEXT("%llu,%d,%llu,%s,%llu,%llu,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%s\n"),
        R.Key.SessionId, R.Key.CheckpointId, R.Key.CaptureId, bRequest ? TEXT("request") : TEXT("completion"),
        R.Frame, R.Tick, R.Position, R.Proxy, Expected, Expected * 100., R.Position - Expected,
        R.Proxy - Expected * 100., R.Velocity, bRequest ? TEXT("RequestCapture") : TEXT("WaitCapture"));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisFramePartitionTest, "Genesis.Simulation.VisualProofController.R3B.FramePartitions",
    EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisFramePartitionTest::RunTest(const FString&)
{
    FString Root;
    if (!FParse::Value(FCommandLine::Get(), TEXT("GenesisR3BEvidence="), Root) || !IFileManager::Get().DirectoryExists(*Root))
    {
        AddError(TEXT("Supply a fresh GenesisR3BEvidence directory"));
        return false;
    }
    const TCHAR* Names[] = {TEXT("P01"), TEXT("P02"), TEXT("P03"), TEXT("P04"), TEXT("P05"),
        TEXT("I01_alternating"), TEXT("I02_seeded"), TEXT("I03_stall")};
    constexpr int32 Frequencies[] = {30,60,120,144,240};
    constexpr uint32 Seed = 30917;
    const FString Header = TEXT("partition,nominal_hz,seed,updates,accepted_us,accepted_float_input_us,quantization_error_us,processed_us,terminal_debt_us,fractional_us,peak_debt_us,dispatches,publications,actual_hold_frames,final_tick,pass\n");
    FString Regular = Header, Irregular = Header;
    FString States = TEXT("partition,checkpoint,tick,core_metres,proxy_cm,velocity_mps,canonical_hash,reference_hash,match\n");
    FString Lifecycle = TEXT("partition,session,initialized,lease_acquired,hold_frames,resumed,complete,lease_released,host_torn_down\n");
    uint64 Reference[5] = {};
    for (int32 Case = 0; Case < UE_ARRAY_COUNT(Names); ++Case)
    {
        UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
        if (!TestNotNull(TEXT("partition world"), World)) return false;
        auto* Host = World->SpawnActor<AGenesisSimulationHost>();
        if (!TestNotNull(TEXT("partition host"), Host)) { World->DestroyWorld(false); return false; }
        Host->InitializeForAutomation();
        const auto Adapter = MakeShared<FPartitionCapture>();
        Adapter->Host = Host;
        FGenesisVisualProofController Controller;
        int32 Dispatches = 0, Publications = 0;
        AGenesisSimulationHost::AutomationAdvanceObserver = [&](bool bPublished)
        {
            if (bPublished) ++Publications;
            else ++Dispatches;
        };
        Controller.SetCaptureAdapter(Adapter);
        double Time = 0.;
        Controller.SetClock([&Time]{ return Time; });
        const bool Initialized = Host->IsVisualProofHostAvailable() && Host->GetAuthoritativeTick() == 0;
        const bool Started = Controller.ConfigureElapsedAdvancement() && Controller.Start(Host);
        const uint64 Lease = Host->GetControlledLeaseForAutomation();
        const FString Directory = Root / Names[Case];
        IFileManager::Get().MakeDirectory(*Directory, true);
        FString Trace = TEXT("frame,delta_seconds,consumed,controller_before,tick_before,tick_after,accepted_us,pending_us,fractional_us,dispatch_delta,publication_delta\n");
        FString Paused = TEXT("session_id,frame_id,actual_tick,actual_position_m,actual_proxy_cm\n");
        int32 Hold = 0, Frame = 0;
        uint32 Random = Seed;
        uint64 PeakDebt = 0;
        double InputMicros = 0.;
        bool Good = Initialized && Started && Lease != 0;
        bool Stalled = false, Recovered = false;
        for (; Frame < 3000 && !Controller.IsComplete() && !Controller.IsFailed(); ++Frame)
        {
            const auto BeforeState = Controller.GetState();
            const int32 Index = Controller.GetCheckpoint();
            const uint64 Before = Host->GetAuthoritativeTick();
            const bool Consumed = BeforeState == EState::Advance && Before < Targets[Index];
            float Delta;
            if (Case < 5) Delta = 1.f / float(Frequencies[Case]);
            else if (Case == 5) Delta = Frame % 2 == 0 ? .00325f : .02875f;
            else if (Case == 6)
            {
                Random = Random * 1664525u + 1013904223u;
                Delta = float(2000u + (Random >> 8) % 29001u) / 1000000.f;
            }
            else
            {
                Delta = 1.f / 240.f;
                if (Consumed && !Stalled) { Delta = .250f; Stalled = true; }
            }
            if (Consumed) InputMicros += double(Delta) * 1000000.;
            const int32 PriorDispatches = Dispatches, PriorPublications = Publications;
            const bool Unauthorized = Host->AdvanceElapsedMicroseconds(1000);
            Adapter->Frame = uint64(Frame);
            Time += Delta;
            Controller.Tick(Delta, true, true);
            const uint64 After = Host->GetAuthoritativeTick();
            const auto Ledger = Host->GetControlledElapsedLedger();
            PeakDebt = FMath::Max(PeakDebt, Ledger.PendingMicroseconds);
            if (PeakDebt > 128000 && Ledger.PendingMicroseconds < 1000) Recovered = true;
            Good = Good && !Unauthorized && After >= Before && After <= Targets[Index] &&
                After - Before <= 64 && (Consumed || After == Before) &&
                Dispatches - PriorDispatches == int32(After > Before) &&
                Publications - PriorPublications == Dispatches - PriorDispatches &&
                Ledger.AcceptedMicroseconds == After * 1000 + Ledger.PendingMicroseconds &&
                FMath::Abs(InputMicros - double(Ledger.AcceptedMicroseconds) - Ledger.FractionalMicroseconds) < 1e-7;
            if (Controller.GetState() == EState::Hold)
            {
                ++Hold;
                Good = Good && After == 1000 && Dispatches == PriorDispatches && Publications == PriorPublications;
                Paused += FString::Printf(TEXT("%llu,%d,%llu,%.17g,%.17g\n"), Controller.GetSessionId(), Frame, After,
                    Host->AuthoritativePositionMetres, Host->GetActualProxyLocation().X);
            }
            Trace += FString::Printf(TEXT("%d,%.17g,%d,%d,%llu,%llu,%llu,%llu,%.17g,%d,%d\n"), Frame, double(Delta), Consumed,
                int32(BeforeState), Before, After, Ledger.AcceptedMicroseconds, Ledger.PendingMicroseconds,
                Ledger.FractionalMicroseconds, Dispatches - PriorDispatches, Publications - PriorPublications);
        }
        FString Captures = TEXT("session_id,checkpoint_id,capture_id,event,frame_id,actual_tick,actual_position_m,actual_proxy_cm,expected_position_m,expected_proxy_cm,position_error_m,proxy_error_cm,velocity_mps,controller_state\n");
        Good = Good && Adapter->Requests.Num() == 5 && Adapter->Completions.Num() == 5 && Hold >= 30;
        TSet<uint64> Identities;
        for (int32 Check = 0; Check < 5 && Adapter->Requests.IsValidIndex(Check) && Adapter->Completions.IsValidIndex(Check); ++Check)
        {
            const auto& Q = Adapter->Requests[Check];
            const auto& R = Adapter->Completions[Check];
            if (Case == 0) Reference[Check] = Q.Hash;
            const bool Match = Q.Key.CheckpointId == Check && Q.Tick == Targets[Check] && R.Tick == Q.Tick &&
                Q.Key.SessionId == Controller.GetSessionId() && R.Key.SessionId == Q.Key.SessionId &&
                Q.Key.CaptureId == R.Key.CaptureId && R.Key.CheckpointId == Check && !Identities.Contains(Q.Key.CaptureId) &&
                Q.Frame < R.Frame && Q.Hash != 0 && Q.Hash == R.Hash && Q.Hash == Reference[Check] &&
                FMath::IsNearlyEqual(Q.Position, ExpectedMetres[Check], 1e-9) &&
                FMath::IsNearlyEqual(Q.Proxy, ExpectedMetres[Check] * 100., 1e-6) &&
                Q.Position == R.Position && Q.Proxy == R.Proxy && Q.Velocity == 1. && R.Velocity == Q.Velocity;
            Identities.Add(Q.Key.CaptureId);
            Good = Good && Match;
            if (Q.Key.CheckpointId == Check && R.Key.CheckpointId == Check)
            {
                AppendCheckpoint(Captures, Q, true);
                AppendCheckpoint(Captures, R, false);
            }
            States += FString::Printf(TEXT("%s,%d,%llu,%.17g,%.17g,%.17g,%llu,%llu,%d\n"),
                Names[Case], Check, Q.Tick, Q.Position, Q.Proxy, Q.Velocity, Q.Hash, Reference[Check], Match);
        }
        const auto Ledger = Host->GetControlledElapsedLedger();
        const uint64 FinalTick = Host->GetAuthoritativeTick();
        const bool Released = Host->GetControlledLeaseForAutomation() == 0;
        const bool Resumed = FinalTick == 1500 && Hold >= 30;
        const bool Complete = Controller.IsComplete();
        AGenesisSimulationHost::AutomationAdvanceObserver = nullptr;
        Host->Destroy();
        const bool TornDown = !IsValid(Host);
        World->DestroyWorld(false);
        Good = Good && Released && Resumed && Complete && TornDown && (Case != 7 || (Stalled && Recovered));
        Good = SaveNew(Directory / TEXT("checkpoint_measurements.csv"), Captures) && Good;
        Good = SaveNew(Directory / TEXT("paused_frame_measurements.csv"), Paused) && Good;
        Good = SaveNew(Directory / TEXT("FRAME_TRACE.csv"), Trace) && Good;
        (Case < 5 ? Regular : Irregular) += FString::Printf(
            TEXT("%s,%d,%u,%d,%llu,%.17g,%.17g,%llu,%llu,%.17g,%llu,%d,%d,%d,%llu,%d\n"),
            Names[Case], Case < 5 ? Frequencies[Case] : 0, Case == 6 ? Seed : 0, Frame, Ledger.AcceptedMicroseconds,
            InputMicros, InputMicros - double(Ledger.AcceptedMicroseconds), FinalTick * 1000, Ledger.PendingMicroseconds,
            Ledger.FractionalMicroseconds, PeakDebt, Dispatches, Publications, Hold, FinalTick, Good);
        Lifecycle += FString::Printf(TEXT("%s,%llu,%d,%d,%d,%d,%d,%d,%d\n"), Names[Case], Controller.GetSessionId(),
            Initialized, Lease != 0, Hold, Resumed, Complete, Released, TornDown);
        TestTrue(Names[Case], Good);
    }
    TestTrue(TEXT("regular results"), SaveNew(Root / TEXT("FRAME_PARTITION_RESULTS.csv"), Regular));
    TestTrue(TEXT("irregular results"), SaveNew(Root / TEXT("IRREGULAR_TIMING_RESULTS.csv"), Irregular));
    TestTrue(TEXT("state comparisons"), SaveNew(Root / TEXT("AUTHORITATIVE_STATE_COMPARISON.csv"), States));
    TestTrue(TEXT("lifecycle results"), SaveNew(Root / TEXT("LIFECYCLE_RESULTS.csv"), Lifecycle));
    return true;
}
#endif
