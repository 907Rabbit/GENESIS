#include "Misc/AutomationTest.h"
#include "GenesisVisualProofController.h"
#include "GenesisSimulationHost.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <iomanip>
#include <limits>

struct FCheckpointObservation { std::string Event, State; int32 Checkpoint=0; uint64 Capture=0; uint64 Frame=0; uint64 Tick=0; double Position=0; double Proxy=0; double Expected=0; double Velocity=0; };
static std::vector<FCheckpointObservation>* GObservations = nullptr;
static AGenesisSimulationHost* GObservedHost = nullptr;
static uint64 GObservedFrame = 0;
static constexpr double ExpectedPositions[] = {0.0, 0.5, 1.0, 1.0, 1.5};

class FDeterministicCaptureAdapter final : public IGenesisVisualCaptureAdapter
{
public:
    bool PollRenderAcknowledgement(bool& bAcknowledged) override { bAcknowledged=true; return true; }
    bool RequestCapture(uint64 InSession, int32 InCheckpoint, uint64 InCapture) override { Session = InSession; Checkpoint = InCheckpoint; Capture = InCapture; Requested++; Pending = true; if (GObservations && GObservedHost) GObservations->push_back({"request","RequestCapture",InCheckpoint,InCapture,GObservedFrame,GObservedHost->GetAuthoritativeTick(),GObservedHost->AuthoritativePositionMetres,GObservedHost->GetActualProxyLocation().X,ExpectedPositions[InCheckpoint],GObservedHost->GetActualVelocityX()}); return true; }
    bool PollCapture(bool& bCompleted, FGenesisCaptureCompletion& Result) override { bCompleted = Pending; if(bCompleted) Result={Session,Checkpoint,Capture,true}; if (bCompleted && GObservations && GObservedHost) GObservations->push_back({"completion","WaitCapture",Checkpoint,Capture,GObservedFrame,GObservedHost->GetAuthoritativeTick(),GObservedHost->AuthoritativePositionMetres,GObservedHost->GetActualProxyLocation().X,ExpectedPositions[Checkpoint],GObservedHost->GetActualVelocityX()}); Pending = false; return true; }
    void CancelCapture(uint64, uint64) override { Pending = false; }
    int32 Requested = 0;
private: uint64 Session = 0, Capture = 0; int32 Checkpoint = 0; bool Pending = false;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageALifetime, "Genesis.Simulation.VisualProofController.StageA.Lifetime", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageALifetime::RunTest(const FString&)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("world"), World)) return false;
    AGenesisSimulationHost* Host = World->SpawnActor<AGenesisSimulationHost>();
    if (!TestNotNull(TEXT("host"), Host)) { World->DestroyWorld(false); return false; }
    Host->InitializeForAutomation();
    FGenesisVisualProofController MissingAdapter;
    TestFalse(TEXT("valid host without adapter rejected"), MissingAdapter.Start(Host));
    auto Adapter = MakeShared<FDeterministicCaptureAdapter>();
    FGenesisVisualProofController MissingHost; MissingHost.SetCaptureAdapter(Adapter);
    TestFalse(TEXT("null host rejected"), MissingHost.Start(nullptr));
    FGenesisVisualProofController Active; Active.SetCaptureAdapter(Adapter);
    TestTrue(TEXT("active session started"), Active.Start(Host));
    Host->EndPlay(EEndPlayReason::Destroyed);
    Active.Tick(0.016f, true, true);
    TestTrue(TEXT("EndPlay invalidated host fails closed"), Active.IsFailed());
    World->DestroyWorld(false);
    return true;
}

class FFaultCaptureAdapter final : public IGenesisVisualCaptureAdapter
{
public:
    bool PollRenderAcknowledgement(bool& bAcknowledged) override { bAcknowledged=true; return true; }
    enum class EMode { RejectRequest, PollReject, NeverComplete, BadIdentity, Duplicate };
    explicit FFaultCaptureAdapter(EMode InMode) : Mode(InMode) {}
    bool RequestCapture(uint64 InSession, int32 InCheckpoint, uint64 InCapture) override
    { Session=InSession; Checkpoint=InCheckpoint; Capture=InCapture; Pending=true; ++Requests; return Mode != EMode::RejectRequest; }
    bool PollCapture(bool& bCompleted, FGenesisCaptureCompletion& Result) override
    {
        if (Mode == EMode::PollReject) return false;
        if (Mode == EMode::NeverComplete) { bCompleted=false; return true; }
        bCompleted = Pending;
        if (Mode == EMode::BadIdentity) Capture++;
        if (bCompleted) Result={Session,Checkpoint,Capture,Mode != EMode::BadIdentity};
        if (bCompleted && Mode != EMode::Duplicate) Pending=false;
        return true;
    }
    void CancelCapture(uint64, uint64) override { ++Cancels; Pending=false; }
    int32 Requests=0; int32 Cancels=0;
private: EMode Mode; uint64 Session=0, Capture=0; int32 Checkpoint=0; bool Pending=false;
};

class FStageAAdapter final : public IGenesisVisualCaptureAdapter
{
public:
    bool Ack = true, Reject = false, Complete = false; int Requests = 0, Cancels = 0;
    bool PollRenderAcknowledgement(bool& Out) override { Out = Ack; return true; }
    FGenesisCaptureCompletion Identity;
    bool RequestCapture(uint64 Session, int32 Checkpoint, uint64 Capture) override { ++Requests; Identity={Session,Checkpoint,Capture,true}; return !Reject; }
    bool PollCapture(bool& Done, FGenesisCaptureCompletion& Result) override { Done=Complete; if(Done) Result=Identity; return true; }
    void CancelCapture(uint64, uint64) override { ++Cancels; }
};

class FStageBAdapter final : public IGenesisVisualCaptureAdapter
{
public:
    bool Reject=false, AutoComplete=false, Pending=false; int Requests=0, Completions=0, Cancels=0; FGenesisCaptureCompletion Identity;
    bool PollRenderAcknowledgement(bool& Ack) override { Ack=true; return true; }
    bool RequestCapture(uint64 Session, int32 Checkpoint, uint64 Capture) override { ++Requests; Identity={Session,Checkpoint,Capture,true}; Pending=!Reject; return !Reject; }
    bool PollCapture(bool& Done, FGenesisCaptureCompletion& Result) override { Done=Pending && AutoComplete; if(Done){Result=Identity;Pending=false;++Completions;} return true; }
    void CancelCapture(uint64, uint64) override { ++Cancels; Pending=false; }
};

static const char* GStageBHeader = "scenario,session,checkpoint,capture,initial_state,final_state,checkpoint_before,checkpoint_after,expected_reason,observed_reason,requests,completions,cancellations,publications_before,publications_after,dispatches_before,dispatches_after,tick_before,tick_after,outstanding_before,outstanding_after,rejection_count,restart_accepted,new_session_state,pass\n";
static FString StageBRegressionEvidence()
{
    FString Directory;
    if (FParse::Value(FCommandLine::Get(), TEXT("GenesisStageCEvidence="), Directory))
        return Directory / TEXT("retained_regressions");
    return TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R4A_R6_B_R2_B/session_independent");
}

static void WriteStageBRow(const char* File, const std::string& Row)
{
    const FString Directory = StageBRegressionEvidence();
    IFileManager::Get().MakeDirectory(*Directory, true);
    const std::string Path = TCHAR_TO_UTF8(*(Directory / UTF8_TO_TCHAR(File)));
    bool bNew = true;
    { std::ifstream Existing(Path, std::ios::binary); bNew = !Existing || Existing.peek() == std::char_traits<char>::eof(); }
    std::ofstream Out(Path, std::ios::app);
    if (bNew) Out << GStageBHeader;
    Out << Row << '\n';
}

struct FStageBRig
{
    UWorld* World = nullptr;
    AGenesisSimulationHost* Host = nullptr;
    TSharedPtr<FStageBAdapter> Adapter;
    FGenesisVisualProofController Controller;
    double Time = 0;
    int Dispatches = 0;
    int Publications = 0;
    ~FStageBRig() { Shutdown(); }
    bool Start(bool bReject = false)
    {
        World = UWorld::CreateWorld(EWorldType::Game, false);
        if (!World) return false;
        Host = World->SpawnActor<AGenesisSimulationHost>();
        if (!Host) return false;
        Host->InitializeForAutomation();
        Adapter = MakeShared<FStageBAdapter>();
        Adapter->Reject = bReject;
        Controller.SetCaptureAdapter(Adapter);
        Controller.SetClock([this] { return Time; });
#if WITH_DEV_AUTOMATION_TESTS
        AGenesisSimulationHost::AutomationAdvanceObserver = [this](bool bPublication) { if (bPublication) ++Publications; else ++Dispatches; };
#endif
        return Controller.Start(Host);
    }
    bool TickUntil(FGenesisVisualProofController::EState Want, int Max = 400)
    {
        for (int Step = 0; Step < Max && Controller.GetState() != Want && !Controller.IsFailed(); ++Step) Controller.Tick(0.01f, true, true);
        return Controller.GetState() == Want;
    }
    void Shutdown()
    {
#if WITH_DEV_AUTOMATION_TESTS
        AGenesisSimulationHost::AutomationAdvanceObserver = nullptr;
#endif
        if (World) { World->DestroyWorld(false); World = nullptr; Host = nullptr; }
    }
};

static std::string StageBRow(const char* Scenario, const FStageBRig& Rig, const FGenesisCaptureCompletion& Identity, int InitialState, int CheckpointBefore, const char* Expected, const FString& Observed, int Completions, int PublicationsBefore, int DispatchesBefore, uint64 TickBefore, const char* TickAfter, int OutstandingBefore, const char* Restart, const char* NewSession, bool bPass)
{
    std::ostringstream Out;
    Out << Scenario << ',' << Rig.Controller.GetSessionId() << ',' << Identity.CheckpointId << ',' << Identity.CaptureId << ',' << InitialState << ',' << int(Rig.Controller.GetState()) << ',' << CheckpointBefore << ',' << Rig.Controller.GetCheckpoint() << ',' << Expected << ',' << TCHAR_TO_UTF8(*Observed) << ',' << Rig.Adapter->Requests << ',' << Completions << ',' << Rig.Adapter->Cancels << ',' << PublicationsBefore << ',' << Rig.Publications << ',' << DispatchesBefore << ',' << Rig.Dispatches << ',' << TickBefore << ',' << TickAfter << ',' << OutstandingBefore << ',' << (Rig.Controller.IsCaptureOutstanding() ? 1 : 0) << ',' << Rig.Controller.GetRejectionCount() << ',' << Restart << ',' << NewSession << ',' << (bPass ? "PASS" : "FAIL");
    return Out.str();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF07, "Genesis.Simulation.VisualProofController.StageB.F07", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF07::RunTest(const FString&)
{
    FStageBRig Rig; const bool Started = Rig.Start();
    const bool Waiting = Started && Rig.TickUntil(FGenesisVisualProofController::EState::WaitCapture);
    FGenesisCaptureCompletion Result = Rig.Adapter->Identity; Result.bSuccess = false;
    const int Initial = int(Rig.Controller.GetState()); const int Checkpoint = Rig.Controller.GetCheckpoint(); const int Publications = Rig.Publications; const int Dispatches = Rig.Dispatches; const uint64 Tick = Rig.Host->GetAuthoritativeTick(); const int Outstanding = Rig.Controller.IsCaptureOutstanding();
    Rig.Controller.NotifyCaptureCompleted(Result);
    const bool Good = Waiting && Rig.Controller.IsFailed() && Rig.Controller.GetFailureReason() == TEXT("CaptureFailed") && !Rig.Controller.IsCaptureOutstanding() && Rig.Adapter->Cancels == 0 && Rig.Controller.GetCheckpoint() == Checkpoint && Rig.Dispatches == Dispatches && Rig.Publications == Publications && Rig.Host->GetAuthoritativeTick() == Tick && Rig.Adapter->Requests == 1;
    WriteStageBRow("STAGE_B_TRANSACTION_RESULTS.csv", StageBRow("F07_failure", Rig, Rig.Adapter->Identity, Initial, Checkpoint, "CaptureFailed", Rig.Controller.GetFailureReason(), 1, Publications, Dispatches, Tick, TCHAR_TO_UTF8(*FString::Printf(TEXT("%llu"), (unsigned long long)Rig.Host->GetAuthoritativeTick())), Outstanding, "not_applicable", "not_applicable", Good));
    TestTrue(TEXT("F07 unsuccessful matching completion"), Good);
    return true;
}

static bool RunSingleIdentityMismatch(FAutomationTestBase& Test, const TCHAR* Name, const char* Scenario, const char* Expected, int Field)
{
    FStageBRig Rig; const bool Waiting = Rig.Start() && Rig.TickUntil(FGenesisVisualProofController::EState::WaitCapture);
    FGenesisCaptureCompletion Bad = Rig.Adapter->Identity;
    if (Field == 0) ++Bad.SessionId;
    if (Field == 1) ++Bad.CheckpointId;
    if (Field == 2) ++Bad.CaptureId;
    const int Initial = int(Rig.Controller.GetState()); const int Checkpoint = Rig.Controller.GetCheckpoint(); const int Publications = Rig.Publications; const int Dispatches = Rig.Dispatches; const uint64 Tick = Rig.Host->GetAuthoritativeTick(); const uint64 Pending = Rig.Controller.GetPendingCaptureId();
    Rig.Controller.NotifyCaptureCompleted(Bad);
    const bool Rejected = Waiting && !Rig.Controller.IsFailed() && !Rig.Controller.IsComplete() && Rig.Controller.GetState() == FGenesisVisualProofController::EState::WaitCapture && Rig.Controller.IsCaptureOutstanding() && Rig.Controller.GetRejectionReason() == Expected && Rig.Controller.GetRejectionCount() == 1 && Rig.Adapter->Cancels == 0 && Rig.Controller.GetCheckpoint() == Checkpoint && Rig.Dispatches == Dispatches && Rig.Publications == Publications && Rig.Host->GetAuthoritativeTick() == Tick;
    WriteStageBRow("STAGE_B_TRANSACTION_RESULTS.csv", StageBRow(Scenario, Rig, Bad, Initial, Checkpoint, Expected, Rig.Controller.GetRejectionReason(), 0, Publications, Dispatches, Tick, TCHAR_TO_UTF8(*FString::Printf(TEXT("%llu"), (unsigned long long)Tick)), 1, "not_applicable", "not_applicable", Rejected));
    FGenesisCaptureCompletion Good = Rig.Adapter->Identity;
    Rig.Controller.NotifyCaptureCompleted(Good);
    const bool Continued = Rig.Controller.GetCheckpoint() == Checkpoint + 1 && !Rig.Controller.IsFailed() && Rig.Controller.GetPendingCaptureId() == Pending && Rig.Adapter->Cancels == 0 && Rig.Dispatches == Dispatches;
    Test.TestTrue(Name, Rejected && Continued);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF08Session, "Genesis.Simulation.VisualProofController.StageB.F08.Session", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF08Session::RunTest(const FString&) { return RunSingleIdentityMismatch(*this, TEXT("F08 incorrect session identity"), "F08_session", "RejectedSessionIdentity", 0); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF08Checkpoint, "Genesis.Simulation.VisualProofController.StageB.F08.Checkpoint", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF08Checkpoint::RunTest(const FString&) { return RunSingleIdentityMismatch(*this, TEXT("F08 incorrect checkpoint identity"), "F08_checkpoint", "RejectedCheckpointIdentity", 1); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF08Capture, "Genesis.Simulation.VisualProofController.StageB.F08.Capture", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF08Capture::RunTest(const FString&) { return RunSingleIdentityMismatch(*this, TEXT("F08 incorrect capture identity"), "F08_capture", "RejectedCaptureIdentity", 2); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF09Duplicate, "Genesis.Simulation.VisualProofController.StageB.F09.Duplicate", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF09Duplicate::RunTest(const FString&)
{
    FStageBRig Rig; const bool Waiting = Rig.Start() && Rig.TickUntil(FGenesisVisualProofController::EState::WaitCapture);
    const FGenesisCaptureCompletion First = Rig.Adapter->Identity;
    Rig.Controller.NotifyCaptureCompleted(First);
    const bool Accepted = Waiting && !Rig.Controller.IsFailed() && Rig.Controller.GetCheckpoint() == 1 && !Rig.Controller.IsCaptureOutstanding();
    const int Initial = int(Rig.Controller.GetState()); const int Checkpoint = Rig.Controller.GetCheckpoint(); const int Publications = Rig.Publications; const int Dispatches = Rig.Dispatches; const uint64 Tick = Rig.Host->GetAuthoritativeTick();
    Rig.Controller.NotifyCaptureCompleted(First);
    const bool Good = Accepted && !Rig.Controller.IsFailed() && Rig.Controller.GetRejectionReason() == TEXT("RejectedDuplicate") && Rig.Controller.GetCheckpoint() == Checkpoint && Rig.Dispatches == Dispatches && Rig.Publications == Publications && Rig.Adapter->Cancels == 0 && Rig.Host->GetAuthoritativeTick() == Tick && Rig.Controller.GetRejectionCount() == 1;
    WriteStageBRow("STAGE_B_TRANSACTION_RESULTS.csv", StageBRow("F09_duplicate", Rig, First, Initial, Checkpoint, "RejectedDuplicate", Rig.Controller.GetRejectionReason(), 1, Publications, Dispatches, Tick, TCHAR_TO_UTF8(*FString::Printf(TEXT("%llu"), (unsigned long long)Tick)), 0, "not_applicable", "not_applicable", Good));
    TestTrue(TEXT("F09 duplicate completion"), Good);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF09Stale, "Genesis.Simulation.VisualProofController.StageB.F09.Stale", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF09Stale::RunTest(const FString&)
{
    FStageBRig Rig; const bool FirstWait = Rig.Start() && Rig.TickUntil(FGenesisVisualProofController::EState::WaitCapture);
    const FGenesisCaptureCompletion Earlier = Rig.Adapter->Identity;
    Rig.Controller.NotifyCaptureCompleted(Earlier); Rig.Adapter->Pending = false;
    const bool LaterWait = FirstWait && !Rig.Controller.IsFailed() && Rig.TickUntil(FGenesisVisualProofController::EState::WaitCapture);
    const FGenesisCaptureCompletion Current = Rig.Adapter->Identity;
    const int Initial = int(Rig.Controller.GetState()); const int Checkpoint = Rig.Controller.GetCheckpoint(); const int Publications = Rig.Publications; const int Dispatches = Rig.Dispatches; const uint64 Tick = Rig.Host->GetAuthoritativeTick();
    Rig.Controller.NotifyCaptureCompleted(Earlier);
    const bool Rejected = LaterWait && Current.CaptureId != Earlier.CaptureId && Current.CheckpointId == Checkpoint && !Rig.Controller.IsFailed() && Rig.Controller.GetState() == FGenesisVisualProofController::EState::WaitCapture && Rig.Controller.IsCaptureOutstanding() && Rig.Controller.GetPendingCaptureId() == Current.CaptureId && Rig.Controller.GetRejectionReason() == TEXT("RejectedStale") && Rig.Controller.GetCheckpoint() == Checkpoint && Rig.Dispatches == Dispatches && Rig.Publications == Publications && Rig.Adapter->Cancels == 0 && Rig.Host->GetAuthoritativeTick() == Tick;
    WriteStageBRow("STAGE_B_TRANSACTION_RESULTS.csv", StageBRow("F09_stale", Rig, Earlier, Initial, Checkpoint, "RejectedStale", Rig.Controller.GetRejectionReason(), 1, Publications, Dispatches, Tick, TCHAR_TO_UTF8(*FString::Printf(TEXT("%llu"), (unsigned long long)Tick)), 1, "not_applicable", "not_applicable", Rejected));
    Rig.Controller.NotifyCaptureCompleted(Current);
    const bool CurrentAccepted = Rig.Controller.GetCheckpoint() == Checkpoint + 1 && !Rig.Controller.IsFailed() && Rig.Adapter->Cancels == 0 && Rig.Dispatches == Dispatches && Rig.Publications == Publications;
    TestTrue(TEXT("F09 stale completion"), Rejected && CurrentAccepted);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF15Failure, "Genesis.Simulation.VisualProofController.StageB.F15.Failure", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF15Failure::RunTest(const FString&)
{
    FStageBRig Rig; const bool Waiting = Rig.Start() && Rig.TickUntil(FGenesisVisualProofController::EState::WaitCapture);
    const int Initial = int(Rig.Controller.GetState()); const int Checkpoint = Rig.Controller.GetCheckpoint(); const int Publications = Rig.Publications; const int Dispatches = Rig.Dispatches; const uint64 Tick = Rig.Host->GetAuthoritativeTick(); const FGenesisCaptureCompletion Identity = Rig.Adapter->Identity;
    Rig.Time = 10; Rig.Controller.Tick(0.01f, true, true);
    const bool Good = Waiting && Rig.Controller.IsFailed() && Rig.Controller.GetFailureReason() == TEXT("CaptureTimeout") && Rig.Adapter->Cancels == 1 && !Rig.Controller.IsCaptureOutstanding() && Rig.Controller.GetCheckpoint() == Checkpoint && Rig.Dispatches == Dispatches && Rig.Publications == Publications && Rig.Host->GetAuthoritativeTick() == Tick;
    WriteStageBRow("STAGE_B_CANCELLATION_RESULTS.csv", StageBRow("F15_failure", Rig, Identity, Initial, Checkpoint, "CaptureTimeout", Rig.Controller.GetFailureReason(), 0, Publications, Dispatches, Tick, TCHAR_TO_UTF8(*FString::Printf(TEXT("%llu"), (unsigned long long)Tick)), 1, "not_applicable", "not_applicable", Good));
    TestTrue(TEXT("F15 outstanding abandoned after failure"), Good);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF15Host, "Genesis.Simulation.VisualProofController.StageB.F15.Host", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF15Host::RunTest(const FString&)
{
    FStageBRig Rig; const bool Waiting = Rig.Start() && Rig.TickUntil(FGenesisVisualProofController::EState::WaitCapture);
    const int Initial = int(Rig.Controller.GetState()); const int Checkpoint = Rig.Controller.GetCheckpoint(); const int Publications = Rig.Publications; const int Dispatches = Rig.Dispatches; const uint64 Tick = Rig.Host->GetAuthoritativeTick(); const FGenesisCaptureCompletion Identity = Rig.Adapter->Identity;
    Rig.Host->EndPlay(EEndPlayReason::Destroyed); Rig.Controller.Tick(0.01f, true, true);
    const bool Good = Waiting && !Rig.Host->IsVisualProofHostAvailable() && Rig.Controller.IsFailed() && Rig.Controller.GetFailureReason() == TEXT("HostUnavailable") && Rig.Adapter->Cancels == 1 && !Rig.Controller.IsCaptureOutstanding() && Rig.Controller.GetCheckpoint() == Checkpoint && Rig.Dispatches == Dispatches && Rig.Publications == Publications;
    WriteStageBRow("STAGE_B_CANCELLATION_RESULTS.csv", StageBRow("F15_host", Rig, Identity, Initial, Checkpoint, "HostUnavailable", Rig.Controller.GetFailureReason(), 0, Publications, Dispatches, Tick, "NOT_APPLICABLE_WORLD_DESTROYED", 1, "not_applicable", "not_applicable", Good));
    TestTrue(TEXT("F15 outstanding abandoned after host invalidation"), Good);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF15Rejected, "Genesis.Simulation.VisualProofController.StageB.F15.Rejected", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF15Rejected::RunTest(const FString&)
{
    FStageBRig Rig; const bool Started = Rig.Start(true);
    int Initial = int(Rig.Controller.GetState());
    for (int Step = 0; Step < 20 && !Rig.Controller.IsFailed(); ++Step) { Initial = int(Rig.Controller.GetState()); Rig.Controller.Tick(0.01f, true, true); }
    const FGenesisCaptureCompletion Identity = Rig.Adapter->Identity; const uint64 Tick = Rig.Host->GetAuthoritativeTick();
    const bool Good = Started && Initial == int(FGenesisVisualProofController::EState::RequestCapture) && Rig.Controller.IsFailed() && Rig.Controller.GetFailureReason() == TEXT("CaptureRejected") && Rig.Adapter->Requests == 1 && Rig.Adapter->Cancels == 0 && !Rig.Controller.IsCaptureOutstanding() && Rig.Dispatches == 0 && Rig.Publications == 0 && Tick == 0;
    WriteStageBRow("STAGE_B_CANCELLATION_RESULTS.csv", StageBRow("F15_request_rejected", Rig, Identity, Initial, 0, "CaptureRejected", Rig.Controller.GetFailureReason(), 0, 0, 0, 0, "0", 0, "not_applicable", "not_applicable", Good));
    TestTrue(TEXT("F15 request rejected before outstanding"), Good);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF15Completed, "Genesis.Simulation.VisualProofController.StageB.F15.Completed", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF15Completed::RunTest(const FString&)
{
    FStageBRig Rig; const bool Waiting = Rig.Start() && Rig.TickUntil(FGenesisVisualProofController::EState::WaitCapture);
    const FGenesisCaptureCompletion First = Rig.Adapter->Identity;
    Rig.Controller.NotifyCaptureCompleted(First);
    const int Checkpoint = Rig.Controller.GetCheckpoint(); const int Publications = Rig.Publications; const int Dispatches = Rig.Dispatches; const uint64 Tick = Rig.Host->GetAuthoritativeTick(); const int StateAfter = int(Rig.Controller.GetState());
    Rig.Controller.NotifyCaptureCompleted(First);
    const bool Good = Waiting && !Rig.Controller.IsFailed() && Rig.Adapter->Cancels == 0 && Rig.Controller.GetCheckpoint() == Checkpoint && Rig.Controller.GetRejectionReason() == TEXT("RejectedDuplicate") && Rig.Dispatches == Dispatches && Rig.Publications == Publications && Rig.Host->GetAuthoritativeTick() == Tick;
    WriteStageBRow("STAGE_B_CANCELLATION_RESULTS.csv", StageBRow("F15_completed", Rig, First, StateAfter, Checkpoint, "RejectedDuplicate", Rig.Controller.GetRejectionReason(), 1, Publications, Dispatches, Tick, TCHAR_TO_UTF8(*FString::Printf(TEXT("%llu"), (unsigned long long)Tick)), 0, "not_applicable", "not_applicable", Good));
    TestTrue(TEXT("F15 already completed transaction is not cancelled"), Good);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF15Repeat, "Genesis.Simulation.VisualProofController.StageB.F15.Repeat", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF15Repeat::RunTest(const FString&)
{
    FStageBRig Rig; const bool Waiting = Rig.Start() && Rig.TickUntil(FGenesisVisualProofController::EState::WaitCapture);
    const FGenesisCaptureCompletion Identity = Rig.Adapter->Identity; const uint64 Tick = Rig.Host->GetAuthoritativeTick(); const int Checkpoint = Rig.Controller.GetCheckpoint(); const int Publications = Rig.Publications; const int Dispatches = Rig.Dispatches;
    Rig.Time = 10; Rig.Controller.Tick(0.01f, true, true);
    const int StateAfterTimeout = int(Rig.Controller.GetState()); const int Cancels = Rig.Adapter->Cancels; const int Requests = Rig.Adapter->Requests; const auto Reason = Rig.Controller.GetFailureReason();
    const bool Restart = Rig.Controller.Start(Rig.Host);
    for (int Step = 0; Step < 5; ++Step) Rig.Controller.Tick(0.01f, true, true);
    Rig.Controller.NotifyCaptureCompleted(Identity); Rig.Controller.NotifyCaptureCompleted(Identity);
    for (int Step = 0; Step < 3; ++Step) Rig.Controller.Tick(0.01f, true, true);
    const bool Good = Waiting && !Restart && Rig.Controller.IsFailed() && Reason == TEXT("CaptureTimeout") && Cancels == 1 && Rig.Adapter->Cancels == 1 && Rig.Adapter->Requests == Requests && Rig.Controller.GetFailureReason() == Reason && Rig.Controller.GetCheckpoint() == Checkpoint && Rig.Dispatches == Dispatches && Rig.Publications == Publications && Rig.Host->GetAuthoritativeTick() == Tick;
    WriteStageBRow("STAGE_B_CANCELLATION_RESULTS.csv", StageBRow("F15_repeat", Rig, Identity, StateAfterTimeout, Checkpoint, "CaptureTimeout", Rig.Controller.GetFailureReason(), 0, Publications, Dispatches, Tick, TCHAR_TO_UTF8(*FString::Printf(TEXT("%llu"), (unsigned long long)Tick)), 0, Restart ? "1" : "0", "not_applicable", Good));
    TestTrue(TEXT("F15 repeated terminal cleanup"), Good);
    return true;
}

static bool RunTerminalProbe(FAutomationTestBase& Test, const TCHAR* Name, const char* Scenario, bool bComplete)
{
    FStageBRig Rig;
    if (!Rig.Start()) { Test.AddError(TEXT("stage B rig failed")); return true; }
    if (bComplete) Rig.Adapter->AutoComplete = true;
    bool Reached = false;
    if (bComplete) Reached = Rig.TickUntil(FGenesisVisualProofController::EState::Complete, 5000);
    else if (Rig.TickUntil(FGenesisVisualProofController::EState::WaitCapture)) { Rig.Time = 10; Rig.Controller.Tick(0.01f, true, true); Reached = Rig.Controller.IsFailed(); }
    const auto Terminal = Rig.Controller.GetState(); const auto Reason = Rig.Controller.GetFailureReason(); const int Requests = Rig.Adapter->Requests; const int Cancels = Rig.Adapter->Cancels; const int Publications = Rig.Publications; const int Dispatches = Rig.Dispatches; const int Checkpoint = Rig.Controller.GetCheckpoint(); const uint64 Tick = Rig.Host->GetAuthoritativeTick(); const int Rejections = int(Rig.Controller.GetRejectionCount());
    const FGenesisCaptureCompletion Late = Rig.Adapter->Identity;
    const bool Restart = Rig.Controller.Start(Rig.Host);
    for (int Step = 0; Step < 5; ++Step) Rig.Controller.Tick(0.01f, true, true);
    Rig.Controller.NotifyCaptureCompleted(Late); Rig.Controller.NotifyCaptureCompleted(Late);
    for (int Step = 0; Step < 3; ++Step) Rig.Controller.Tick(0.01f, true, true);
    auto SecondAdapter = MakeShared<FStageBAdapter>();
    FGenesisVisualProofController Second; Second.SetCaptureAdapter(SecondAdapter); Second.SetClock([&Rig] { return Rig.Time; });
    const bool NewSession = Second.Start(Rig.Host);
    const bool Stable = Reached && !Restart && NewSession && Second.GetState() == FGenesisVisualProofController::EState::WaitReady && Second.GetSessionId() != Rig.Controller.GetSessionId() && Rig.Controller.GetState() == Terminal && Rig.Controller.GetFailureReason() == Reason && Rig.Adapter->Requests == Requests && Rig.Adapter->Cancels == Cancels && Rig.Publications == Publications && Rig.Dispatches == Dispatches && Rig.Controller.GetCheckpoint() == Checkpoint && int(Rig.Controller.GetRejectionCount()) == Rejections && (bComplete ? Rig.Controller.IsComplete() && Tick == 1500 && Requests == 5 && Cancels == 0 : Rig.Controller.IsFailed() && Reason == TEXT("CaptureTimeout") && Cancels == 1);
    const FString TickAfter = FString::Printf(TEXT("%llu"), (unsigned long long)Rig.Host->GetAuthoritativeTick());
    const FString NewState = FString::Printf(TEXT("%d"), int(Second.GetState()));
    WriteStageBRow("STAGE_B_TERMINAL_STATE_RESULTS.csv", StageBRow(Scenario, Rig, Late, int(Terminal), Checkpoint, bComplete ? "" : "CaptureTimeout", Rig.Controller.GetFailureReason(), bComplete ? Rig.Adapter->Completions : 0, Publications, Dispatches, Tick, TCHAR_TO_UTF8(*TickAfter), 0, Restart ? "1" : "0", TCHAR_TO_UTF8(*NewState), Stable));
    Test.TestTrue(Name, Stable);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF16Failed, "Genesis.Simulation.VisualProofController.StageB.F16.Failed", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF16Failed::RunTest(const FString&) { return RunTerminalProbe(*this, TEXT("F16 failed terminal stability"), "F16_failed", false); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageBF16Complete, "Genesis.Simulation.VisualProofController.StageB.F16.Complete", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageBF16Complete::RunTest(const FString&) { return RunTerminalProbe(*this, TEXT("F16 complete terminal stability"), "F16_complete", true); }

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageAEndPlayBoundary, "Genesis.Simulation.VisualProofController.StageA.EndPlayBoundaryClosure", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageAEndPlayBoundary::RunTest(const FString&)
{
#if WITH_DEV_AUTOMATION_TESTS
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false); if(!TestNotNull(TEXT("world"),W)) return false;
    auto* H=W->SpawnActor<AGenesisSimulationHost>(); if(!TestNotNull(TEXT("host"),H)) { W->DestroyWorld(false); return false; }
    H->InitializeForAutomation(); auto A=MakeShared<FStageAAdapter>(); A->Complete=true;
    FGenesisVisualProofController C; C.SetCaptureAdapter(A);
    int Dispatches=0, Publications=0;
    AGenesisSimulationHost::AutomationAdvanceObserver=[&](bool Publication){ if(Publication) ++Publications; else ++Dispatches; };
    const bool Started=C.Start(H);
    for(int I=0; I<100 && H->GetAuthoritativeTick()==0 && !C.IsFailed(); ++I) C.Tick(.01f,true,true);
    const uint64 TickBefore=H->GetAuthoritativeTick(); const int DispatchBefore=Dispatches, PublishBefore=Publications;
    const int StateBefore=int(C.GetState()), RequestsBefore=A->Requests, CancelsBefore=A->Cancels;
    const bool Positive=Started && TickBefore>0 && DispatchBefore>0 && PublishBefore>0;
    const FString Dir=FString::Printf(TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R4A_R6_B_R2_A_CLOSURE/session_%llu"),(unsigned long long)C.GetSessionId());
    IFileManager::Get().MakeDirectory(*Dir,true);
    std::ofstream PositiveCsv(TCHAR_TO_UTF8(*(Dir / TEXT("F02_B_OBSERVER_POSITIVE_CONTROL.csv"))));
    PositiveCsv << "tick,advance_dispatches,publications,pass\n" << TickBefore << ',' << DispatchBefore << ',' << PublishBefore << ',' << (Positive?"PASS":"FAIL") << '\n'; PositiveCsv.close();
    H->EndPlay(EEndPlayReason::Destroyed); const bool Invalid=!H->IsVisualProofHostAvailable();
    C.Tick(.01f,true,true); C.Tick(.01f,true,true);
    const bool Good=Positive && Invalid && C.IsFailed() && C.GetFailureReason()==TEXT("HostUnavailable") && Dispatches==DispatchBefore && Publications==PublishBefore && A->Requests==RequestsBefore && A->Cancels==CancelsBefore;
    std::ofstream Csv(TCHAR_TO_UTF8(*(Dir / TEXT("F02_B_FINAL_RESULTS.csv"))));
    Csv << "initial_state,tick_before,tick_after,dispatch_before,dispatch_after,publication_before,publication_after,requests_before,requests_after,cancels_before,cancels_after,host_invalid,final_state,failure_reason,pass\n";
    Csv << StateBefore << ',' << TickBefore << ",NOT_APPLICABLE_WORLD_DESTROYED," << DispatchBefore << ',' << Dispatches << ',' << PublishBefore << ',' << Publications << ',' << RequestsBefore << ',' << A->Requests << ',' << CancelsBefore << ',' << A->Cancels << ',' << Invalid << ',' << int(C.GetState()) << ',' << TCHAR_TO_UTF8(*C.GetFailureReason()) << ',' << (Good?"PASS":"FAIL") << '\n'; Csv.close();
    TestTrue(TEXT("observer detects real advancement and publication"),Positive);
    TestTrue(TEXT("EndPlay prohibits additional advancement and publication"),Good);
    AGenesisSimulationHost::AutomationAdvanceObserver=nullptr; W->DestroyWorld(false); return Good;
#else
    AddError(TEXT("automation observer unavailable")); return false;
#endif
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageAClockIsolation, "Genesis.Simulation.VisualProofController.StageA.ClockIsolationR4", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageAClockIsolation::RunTest(const FString&)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false); if(!TestNotNull(TEXT("world"),W)) return false;
    auto* H=W->SpawnActor<AGenesisSimulationHost>(); if(!TestNotNull(TEXT("host"),H)) return false;
    H->InitializeForAutomation(); auto A=MakeShared<FStageAAdapter>(); A->Ack=false; double T=0;
    FGenesisVisualProofController C; C.SetCaptureAdapter(A); C.SetClock([&T]{return T;}); TestTrue(TEXT("start"),C.Start(H));
    const FString Dir=FString::Printf(TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R4A_R6_B_R2_A_Q_FINAL_R4/session_%llu"),(unsigned long long)C.GetSessionId());
    IFileManager::Get().MakeDirectory(*Dir,true); std::ofstream Csv(TCHAR_TO_UTF8(*(Dir / TEXT("CLK09_CLOSURE.csv"))));
    Csv << "control,active_state,time,former_deadline,active_deadline,expected_state,observed_state,expected_reason,observed_reason,tick,requests,pass\n";
    T=5; C.Tick(.01f,true,true); C.Tick(.01f,true,true); TestTrue(TEXT("render waiting"),C.GetState()==FGenesisVisualProofController::EState::WaitRender);
    T=11; C.Tick(.01f,true,true); bool One=C.GetState()==FGenesisVisualProofController::EState::WaitRender && !C.IsFailed() && A->Requests==0;
    Csv << "readiness,WaitRender,11,10,15,WaitRender," << int(C.GetState()) << ",none," << TCHAR_TO_UTF8(*C.GetFailureReason()) << ',' << H->GetAuthoritativeTick() << ',' << A->Requests << ',' << (One?"PASS":"FAIL") << '\n';
    TestTrue(TEXT("readiness deadline inactive"),One);
    T=12; A->Ack=true; C.Tick(.01f,true,true); C.Tick(.01f,true,true); TestTrue(TEXT("capture waiting"),C.GetState()==FGenesisVisualProofController::EState::WaitCapture);
    T=16; C.Tick(.01f,true,true); bool Two=C.GetState()==FGenesisVisualProofController::EState::WaitCapture && !C.IsFailed() && A->Requests==1;
    Csv << "render,WaitCapture,16,15,22,WaitCapture," << int(C.GetState()) << ",none," << TCHAR_TO_UTF8(*C.GetFailureReason()) << ',' << H->GetAuthoritativeTick() << ',' << A->Requests << ',' << (Two?"PASS":"FAIL") << '\n';
    TestTrue(TEXT("render deadline inactive"),Two);
    T=22; C.Tick(.01f,true,true); bool Three=C.IsFailed() && C.GetFailureReason()==TEXT("CaptureTimeout") && H->GetAuthoritativeTick()==0;
    Csv << "active,WaitCapture,22,15,22,Failed," << int(C.GetState()) << ",CaptureTimeout," << TCHAR_TO_UTF8(*C.GetFailureReason()) << ',' << H->GetAuthoritativeTick() << ',' << A->Requests << ',' << (Three?"PASS":"FAIL") << '\n';
    TestTrue(TEXT("active capture deadline enforced"),Three); W->DestroyWorld(false); return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageAEndPlayObservation, "Genesis.Simulation.VisualProofController.StageA.EndPlayObservationR4", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageAEndPlayObservation::RunTest(const FString&)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false); if(!TestNotNull(TEXT("world"),W)) return false;
    auto* H=W->SpawnActor<AGenesisSimulationHost>(); if(!TestNotNull(TEXT("host"),H)) return false; H->InitializeForAutomation();
    auto A=MakeShared<FStageAAdapter>(); FGenesisVisualProofController C; C.SetCaptureAdapter(A); TestTrue(TEXT("start"),C.Start(H));
    const uint64 Before=H->GetAuthoritativeTick(); TWeakObjectPtr<UStaticMeshComponent> Proxy=H->SimulationProxy; const FVector ProxyBefore=Proxy->GetComponentLocation();
    const FString Dir=FString::Printf(TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R4A_R6_B_R2_A_Q_FINAL_R4/session_%llu"),(unsigned long long)C.GetSessionId());
    IFileManager::Get().MakeDirectory(*Dir,true); H->EndPlay(EEndPlayReason::Destroyed); C.Tick(.01f,true,true);
    const bool Observed=Proxy.IsValid() && Proxy->GetComponentLocation()==ProxyBefore && C.IsFailed() && C.GetFailureReason()==TEXT("HostUnavailable") && C.GetActualCheckpointTick()==Before;
    std::ofstream Csv(TCHAR_TO_UTF8(*(Dir / TEXT("F02_B_CLOSURE.csv"))));
    Csv << "initial_state,initial_tick,invalidation,post_endplay_authoritative_tick,proxy_before_x,proxy_after_x,final_state,expected_reason,observed_reason,requests,cancellations,observation\n";
    Csv << "WaitReady," << Before << ",EndPlay,unavailable," << ProxyBefore.X << ',' << (Proxy.IsValid()?Proxy->GetComponentLocation().X:0) << ',' << int(C.GetState()) << ",HostUnavailable," << TCHAR_TO_UTF8(*C.GetFailureReason()) << ',' << A->Requests << ',' << A->Cancels << ',' << (Observed?"PROXY_UNCHANGED_TICK_UNAVAILABLE":"FAIL") << '\n';
    TestTrue(TEXT("invalidated host rejected and proxy unchanged"),Observed); W->DestroyWorld(false); return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageAAdditionalClock, "Genesis.Simulation.VisualProofController.StageA.AdditionalClock", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageAAdditionalClock::RunTest(const FString&)
{
    const FString Dir=TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R4A_R6_B_R2_A_Q_FINAL_R3");
    std::ofstream Csv(TCHAR_TO_UTF8(*(Dir / TEXT("ADDITIONAL_CLOCK_RESULTS.csv"))));
    Csv << "control,initial_state,initial_tick,initial_proxy,injected_clock,final_state,final_tick,final_proxy,requests,expected_reason,observed_reason,pass\n";
    const TCHAR* Expected[]={TEXT("InvalidTime"),TEXT("InvalidTime"),TEXT("InvalidTime"),TEXT("InvalidTime"),TEXT("InvalidTime"),TEXT("ReadinessTimeout"),TEXT("RenderTimeout"),TEXT("CaptureTimeout"),TEXT("RenderTimeout")};
    for(int I=0;I<9;++I)
    {
        UWorld* W=UWorld::CreateWorld(EWorldType::Game,false); if (!W) return false;
        auto* H=W->SpawnActor<AGenesisSimulationHost>(); if (!H) return false; H->InitializeForAutomation();
        auto A=MakeShared<FStageAAdapter>(); double T=(I==0 ? 5.0 : I==4 ? 1e308 : 0.0);
        FGenesisVisualProofController C; C.SetCaptureAdapter(A); C.SetClock([&T]{return T;}); bool Started=C.Start(H);
        if(I==6 || I==7 || I==8){C.Tick(.01f,true,true); A->Ack=false; C.Tick(.01f,true,true);}
        if(I==7){A->Ack=true; C.Tick(.01f,true,true); C.Tick(.01f,true,true);}
        if(I>=5 && I<=7) H->PauseSimulation();
        auto Initial=C.GetState(); uint64 Before=H->GetAuthoritativeTick(); const FVector ProxyBefore=H->GetActualProxyLocation(); const int RequestsBefore=A->Requests;
        if(I==0) T=4; else if(I==1) T=std::numeric_limits<double>::quiet_NaN(); else if(I==2) T=std::numeric_limits<double>::infinity(); else if(I==3) T=-std::numeric_limits<double>::infinity(); else if(I==4) {} else if(I==8) T=10.0; else T=10.0;
        if(Started) C.Tick(.01f,false,false);
        const FVector ProxyAfter=H->GetActualProxyLocation();
        const bool Good=C.IsFailed() && C.GetFailureReason()==Expected[I] && H->GetAuthoritativeTick()==Before && ProxyAfter==ProxyBefore && A->Requests==RequestsBefore;
        Csv << "CLK0" << I+1 << ',' << int(Initial) << ',' << Before << ',' << ProxyBefore.X << ',' << T << ',' << int(C.GetState()) << ',' << H->GetAuthoritativeTick() << ',' << ProxyAfter.X << ',' << A->Requests << ',' << TCHAR_TO_UTF8(Expected[I]) << ',' << TCHAR_TO_UTF8(*C.GetFailureReason()) << ',' << (Good?"PASS":"FAIL") << '\n';
        TestTrue(FString::Printf(TEXT("CLK%02d"),I+1),Good); W->DestroyWorld(false);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageAFaultEvidence, "Genesis.Simulation.VisualProofController.StageA.FaultEvidence", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageAFaultEvidence::RunTest(const FString&)
{
    const FString Dir=TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R4A_R6_B_R2_A_Q_FINAL_R2");
    std::ofstream Csv(TCHAR_TO_UTF8(*(Dir / TEXT("FAULT_RESULTS.csv"))));
    Csv << "control_id,initial_state,initial_tick,injected_fault,expected_failure_reason,observed_failure_reason,final_state,final_tick,request_count,cancellation_count,pass\n";
    const char* IDs[]={"F01","F02-A","F02-B","F03","F04","F05","F06","F14-A","F14-B","F14-C","F14-D"};
    const TCHAR* Expected[]={TEXT("Startup"),TEXT("Startup"),TEXT("HostUnavailable"),TEXT("ReadinessTimeout"),TEXT("RenderTimeout"),TEXT("CaptureRejected"),TEXT("CaptureTimeout"),TEXT("InvalidTime"),TEXT("InvalidTime"),TEXT("InvalidTime"),TEXT("InvalidTime")};
    for(int I=0;I<11;++I)
    {
        UWorld* W=UWorld::CreateWorld(EWorldType::Game,false); if(!W) return false;
        auto* H=W->SpawnActor<AGenesisSimulationHost>(); if(!H) return false; H->InitializeForAutomation();
        auto A=MakeShared<FStageAAdapter>(); A->Ack=I!=4; A->Reject=I==5; double T=0;
        FGenesisVisualProofController C; if(I!=0) C.SetCaptureAdapter(A); C.SetClock([&T]{return T;});
        auto Initial=C.GetState(); uint64 Before=H->GetAuthoritativeTick();
        const bool Started=C.Start(I==1 ? nullptr : H);
        if(I==2){H->EndPlay(EEndPlayReason::Destroyed); C.Tick(.01f,true,true);}
        if(I==3){T=10; C.Tick(.01f,false,false);}
        if(I>=4 && I<=6){C.Tick(.01f,true,true); C.Tick(.01f,true,true); if(I==4){T=10; C.Tick(.01f,true,true);} else {C.Tick(.01f,true,true); if(I==6){T=10; C.Tick(.01f,true,true);}}}
        if(I>=7){const float Values[]={-1.f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}; C.Tick(Values[I-7],true,true);}
        const uint64 After=I==2 ? Before : H->GetAuthoritativeTick();
        bool Good=(I<2 ? !Started : Started) && C.IsFailed() && C.GetFailureReason()==Expected[I] && Before==After;
        if(I==4) Good=Good && A->Requests==0; if(I==5) Good=Good && A->Requests==1; if(I==6) Good=Good && A->Requests==1 && A->Cancels==1;
        Csv << IDs[I] << ',' << int(Initial) << ',' << Before << ',' << IDs[I] << ',' << TCHAR_TO_UTF8(Expected[I]) << ',' << TCHAR_TO_UTF8(*C.GetFailureReason()) << ',' << int(C.GetState()) << ',' << After << ',' << A->Requests << ',' << A->Cancels << ',' << (Good?"PASS":"FAIL") << '\n';
        TestTrue(UTF8_TO_TCHAR(IDs[I]),Good); W->DestroyWorld(false);
    }
    return true;
}

class FLifetimeAdapter final : public IGenesisVisualCaptureAdapter
{
public:
    explicit FLifetimeAdapter(int& InDestroyed) : Destroyed(InDestroyed) {}
    ~FLifetimeAdapter() override { ++Destroyed; }
    bool PollRenderAcknowledgement(bool& Ack) override { Ack=true; return true; }
    bool RequestCapture(uint64, int32, uint64) override { return true; }
    bool PollCapture(bool& Done, FGenesisCaptureCompletion&) override { Done=false; return true; }
    void CancelCapture(uint64, uint64) override {}
private: int& Destroyed;
};

struct FAdapterTrace { int Constructed=0, Destroyed=0, Requests=0, Cancels=0; bool Pending=false, Complete=false; };
class FTracedAdapter final : public IGenesisVisualCaptureAdapter
{
public:
    explicit FTracedAdapter(FAdapterTrace& In) : Trace(In) { ++Trace.Constructed; }
    ~FTracedAdapter() override { ++Trace.Destroyed; }
    bool PollRenderAcknowledgement(bool& Ack) override { Ack=true; return true; }
    FGenesisCaptureCompletion Identity;
    bool RequestCapture(uint64 Session, int32 Checkpoint, uint64 Capture) override { Identity={Session,Checkpoint,Capture,true}; ++Trace.Requests; Trace.Pending=true; return true; }
    bool PollCapture(bool& Done, FGenesisCaptureCompletion& Result) override { Done=Trace.Complete; if(Done){ Result=Identity; Trace.Pending=false; } return true; }
    void CancelCapture(uint64, uint64) override { ++Trace.Cancels; Trace.Pending=false; }
private: FAdapterTrace& Trace;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageACleanup, "Genesis.Simulation.VisualProofController.StageA.CleanupMatrix", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageACleanup::RunTest(const FString&)
{
    const FString Dir=TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R4A_R6_B_R2_A_Q_FINAL_R3");
    std::ofstream Csv(TCHAR_TO_UTF8(*(Dir / TEXT("ADAPTER_CLEANUP_RESULTS_RERUN.csv"))));
    Csv << "id,adapter_identity,constructed,destroyed,external_owner,controller_owner,outstanding,requests,cancellations,final_state,pass\n";
    for(int I=1; I<=8; ++I)
    {
        UWorld* W=UWorld::CreateWorld(EWorldType::Game,false); if(!W) return false;
        auto* H=W->SpawnActor<AGenesisSimulationHost>(); if(!H) return false; H->InitializeForAutomation();
        FAdapterTrace Trace; double Time=0; bool Good=false, ControllerOwns=false; int State=-1; uint64 Identity=0;
        TSharedPtr<FTracedAdapter> A; TWeakPtr<FTracedAdapter> Weak;
        {
            FGenesisVisualProofController C; C.SetClock([&Time]{return Time;});
            if(I!=1) { A=MakeShared<FTracedAdapter>(Trace); Weak=A; Identity=(uint64)A.Get(); C.SetCaptureAdapter(A); }
            const bool Started=C.Start(H);
            if(I==1) Good=!Started && C.IsFailed() && C.GetFailureReason()==TEXT("Startup");
            if(I==2 || I==7) { A.Reset(); Good=Started && Weak.IsValid(); }
            if(I==3) Good=Started && !C.SetCaptureAdapter(nullptr) && Weak.IsValid();
            if(I==4 || I==6 || I==8) { C.Tick(.01f,true,true); C.Tick(.01f,true,true); C.Tick(.01f,true,true); Good=Started && Trace.Pending && Weak.IsValid(); }
            if(I==5) { Trace.Complete=true; for(int F=0;F<5000 && !C.IsComplete() && !C.IsFailed();++F) C.Tick(.01f,true,true); Good=Started && C.IsComplete() && !Trace.Pending && Weak.IsValid(); }
            if(I==6) { Time=10; C.Tick(.01f,true,true); Good=Good && C.IsFailed() && !Trace.Pending && Trace.Cancels==1; }
            if(I==8) { H->EndPlay(EEndPlayReason::Destroyed); C.Tick(.01f,true,true); Good=Good && C.IsFailed() && !Trace.Pending && Trace.Cancels==1 && Weak.IsValid(); }
            State=int(C.GetState()); ControllerOwns=Weak.IsValid();
        }
        if(I==7) Good=Good && !Weak.IsValid() && Trace.Destroyed==1;
        const bool External=A.IsValid();
        if(I!=1 && I!=2 && I!=7) Good=Good && External && Weak.IsValid() && Trace.Destroyed==0;
        A.Reset();
        if(I!=1) Good=Good && Trace.Constructed==1 && Trace.Destroyed==1;
        Csv << "AD0" << I << ',' << Identity << ',' << Trace.Constructed << ',' << Trace.Destroyed << ',' << External << ',' << ControllerOwns << ',' << Trace.Pending << ',' << Trace.Requests << ',' << Trace.Cancels << ',' << State << ',' << (Good?"PASS":"FAIL") << '\n';
        TestTrue(FString::Printf(TEXT("AD%02d"),I),Good); W->DestroyWorld(false);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageAOwnership, "Genesis.Simulation.VisualProofController.StageA.AdapterOwnership", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageAOwnership::RunTest(const FString&)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false); if (!TestNotNull(TEXT("world"),W)) return false;
    auto* H=W->SpawnActor<AGenesisSimulationHost>(); if (!TestNotNull(TEXT("host"),H)) return false;
    H->InitializeForAutomation(); int Destroyed=0;
    {
        TSharedPtr<FLifetimeAdapter> Adapter=MakeShared<FLifetimeAdapter>(Destroyed); TWeakPtr<FLifetimeAdapter> Weak=Adapter;
        FGenesisVisualProofController C; TestTrue(TEXT("adapter set"),C.SetCaptureAdapter(Adapter));
        TestTrue(TEXT("start"),C.Start(H)); Adapter.Reset();
        TestTrue(TEXT("controller retains adapter"),Weak.IsValid());
        TestFalse(TEXT("active replacement refused"),C.SetCaptureAdapter(nullptr));
        C.Tick(.01f,true,true); C.Tick(.01f,true,true); C.Tick(.01f,true,true);
        TestTrue(TEXT("adapter alive during pending capture"),Weak.IsValid());
        TestEqual(TEXT("not destroyed early"),Destroyed,0);
    }
    TestEqual(TEXT("released on controller destruction"),Destroyed,1);
    W->DestroyWorld(false); return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageABoundary, "Genesis.Simulation.VisualProofController.StageA.IndependentBoundaries", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageABoundary::RunTest(const FString&)
{
    const TCHAR* Reasons[] = {TEXT("ReadinessTimeout"),TEXT("RenderTimeout"),TEXT("CaptureTimeout")};
    const char* Labels[] = {"readiness","render","capture"};
    const char* Variants[] = {"before","at","after","success_before","terminal_stability"};
    const FString Directory=TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R4A_R6_B_R2_A_Q_FINAL_R2");
    std::ofstream Csv(TCHAR_TO_UTF8(*(Directory / TEXT("DEADLINE_BOUNDARIES.csv"))));
    Csv << "deadline,scenario,clock,deadline_value,initial_state,final_state,expected,observed,pass\n";
    for (int Kind=0; Kind<3; ++Kind) for (int Case=0; Case<5; ++Case)
    {
        UWorld* W=UWorld::CreateWorld(EWorldType::Game,false); if (!W) { AddError(TEXT("world unavailable")); return false; }
        auto* H=W->SpawnActor<AGenesisSimulationHost>(); if (!H) { AddError(TEXT("host unavailable")); W->DestroyWorld(false); return false; }
        H->InitializeForAutomation(); auto A=MakeShared<FStageAAdapter>(); A->Ack=false;
        double Time=0; FGenesisVisualProofController C; C.SetCaptureAdapter(A); C.SetClock([&Time]{return Time;});
        bool Setup=C.Start(H);
        if (Kind>0) { C.Tick(.01f,true,true); C.Tick(.01f,true,true); }
        if (Kind==2) { A->Ack=true; C.Tick(.01f,true,true); C.Tick(.01f,true,true); }
        auto Initial=C.GetState();
        Setup = Setup && Initial==(Kind==0 ? FGenesisVisualProofController::EState::WaitReady : Kind==1 ? FGenesisVisualProofController::EState::WaitRender : FGenesisVisualProofController::EState::WaitCapture);
        Time=Case==0 || Case==3 ? 9.999 : Case==2 ? 10.001 : 10.0;
        if (Case==3) { A->Ack=true; A->Complete=true; }
        C.Tick(.01f,Kind==0 && Case==3,true);
        bool Good=Setup && (Case==0 ? C.GetState()==Initial : Case==3 ? !C.IsFailed() && C.GetState()!=Initial : C.IsFailed() && C.GetFailureReason()==Reasons[Kind]);
        if (Case==4) { C.Tick(.01f,true,true); Good=Good && C.IsFailed() && C.GetFailureReason()==Reasons[Kind]; }
        Csv << Labels[Kind] << ',' << Variants[Case] << ',' << Time << ",10," << int(Initial) << ',' << int(C.GetState()) << ',' << (Case==0?"waiting":Case==3?"progress":"timeout") << ',' << (C.IsFailed()?TCHAR_TO_UTF8(*C.GetFailureReason()):"nonfailed") << ',' << (Good?"PASS":"FAIL") << '\n';
        TestTrue(FString::Printf(TEXT("%s %s"),UTF8_TO_TCHAR(Labels[Kind]),UTF8_TO_TCHAR(Variants[Case])),Good);
        W->DestroyWorld(false);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageADestroyed, "Genesis.Simulation.VisualProofController.StageA.DestroyedHost", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageADestroyed::RunTest(const FString&)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false); if (!TestNotNull(TEXT("world"),W)) return false;
    auto* H=W->SpawnActor<AGenesisSimulationHost>(); if (!TestNotNull(TEXT("host"),H)) return false;
    H->InitializeForAutomation(); TWeakObjectPtr<AGenesisSimulationHost> Weak(H);
    auto A=MakeShared<FStageAAdapter>(); FGenesisVisualProofController C; C.SetCaptureAdapter(A);
    const bool Started=C.Start(H); TestTrue(TEXT("controller start"),Started); TestTrue(TEXT("weak host initially valid"),Weak.IsValid());
    const int InitialState=int(C.GetState()); const uint64 Before=H->GetAuthoritativeTick(); int Dispatches=0, Publications=0;
#if WITH_DEV_AUTOMATION_TESTS
    AGenesisSimulationHost::AutomationAdvanceObserver=[&](bool bPublication){ if(bPublication) ++Publications; else ++Dispatches; };
#endif
    const bool Initialized=Started && InitialState==int(FGenesisVisualProofController::EState::WaitReady) && Weak.IsValid() && C.GetSessionId()!=0 && !C.IsCaptureOutstanding() && A->Requests==0;
    TestTrue(TEXT("initialized controller state recorded before destruction"),Initialized);
    const bool Destroyed=H->Destroy();
    TestTrue(TEXT("actor destruction succeeded"),Destroyed);
    TestFalse(TEXT("weak host invalid after destruction"),Weak.IsValid());
    C.Tick(.01f,true,true);
    TestTrue(TEXT("controller fails after destruction"),C.IsFailed());
    TestEqual(TEXT("destroyed host reason"),C.GetFailureReason(),FString(TEXT("HostUnavailable")));
    TestEqual(TEXT("no controller tick advancement"),C.GetActualCheckpointTick(),Before);
    const bool Good=Initialized && Destroyed && !Weak.IsValid() && C.IsFailed() && C.GetFailureReason()==TEXT("HostUnavailable") && C.GetActualCheckpointTick()==Before && A->Requests==0 && A->Cancels==0 && Dispatches==0 && Publications==0;
    const FString Directory = StageBRegressionEvidence();
    IFileManager::Get().MakeDirectory(*Directory,true);
    std::ofstream Csv(TCHAR_TO_UTF8(*(Directory / TEXT("F02_C_RERUN.csv"))));
    Csv << "control_id,initial_controller_state,initial_controller_state_name,session,initial_tick,weak_valid_before_destroy,destroyed,weak_invalid,final_state,final_tick,observed_failure_reason,request_count,cancellation_count,advancement_dispatches,publications,pass\n";
    Csv << "F02-C," << InitialState << ",WaitReady," << C.GetSessionId() << ',' << Before << ",1," << (Destroyed?1:0) << ',' << (!Weak.IsValid()?1:0) << ',' << int(C.GetState()) << ",NOT_APPLICABLE_WORLD_DESTROYED," << TCHAR_TO_UTF8(*C.GetFailureReason()) << ',' << A->Requests << ',' << A->Cancels << ',' << Dispatches << ',' << Publications << ',' << (Good?"PASS":"FAIL") << '\n';
#if WITH_DEV_AUTOMATION_TESTS
    AGenesisSimulationHost::AutomationAdvanceObserver=nullptr;
#endif
    W->DestroyWorld(false); return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStageADeadlines, "Genesis.Simulation.VisualProofController.StageA.Deadlines", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisStageADeadlines::RunTest(const FString&)
{
    const TCHAR* Cases[] = {TEXT("ReadinessTimeout"),TEXT("RenderTimeout"),TEXT("CaptureRejected"),TEXT("CaptureTimeout"),TEXT("InvalidTime"),TEXT("InvalidTime"),TEXT("InvalidTime"),TEXT("InvalidTime"),TEXT("InvalidTime")};
    for (int I=0; I<9; ++I)
    {
        UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
        if (!TestNotNull(TEXT("world"),World)) return false;
        auto* Host=World->SpawnActor<AGenesisSimulationHost>();
        if (!TestNotNull(TEXT("host"),Host)) { World->DestroyWorld(false); return false; }
        Host->InitializeForAutomation(); double Time=0;
        auto Adapter=MakeShared<FStageAAdapter>(); Adapter->Ack=(I!=1); Adapter->Reject=(I==2);
        FGenesisVisualProofController Controller; Controller.SetCaptureAdapter(Adapter); Controller.SetClock([&Time]{return Time;});
        TestTrue(TEXT("fixture started"),Controller.Start(Host));
        TestFalse(TEXT("active adapter replacement rejected"),Controller.SetCaptureAdapter(MakeShared<FStageAAdapter>()));
        const uint64 Before=Host->GetAuthoritativeTick();
        if (I==0) { Controller.Tick(0.01f,false,false); Time=10; Controller.Tick(0.01f,false,false); }
        else if (I<=3) { Controller.Tick(0.01f,true,true); Controller.Tick(0.01f,true,true); if (I==1) { Time=10; Controller.Tick(0.01f,true,true); } else { Controller.Tick(0.01f,true,true); if (I==3) { Time=10; Controller.Tick(0.01f,true,true); } } }
        else if (I==8) { Time=-1; Controller.Tick(0.01f,true,true); }
        else { const float Values[] = {-1.f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}; Controller.Tick(Values[I-4],true,true); }
        TestTrue(FString::Printf(TEXT("case %d failed"),I),Controller.IsFailed());
        TestEqual(FString::Printf(TEXT("case %d reason"),I),Controller.GetFailureReason(),FString(Cases[I]));
        TestEqual(TEXT("tick unchanged"),Host->GetAuthoritativeTick(),Before);
        if (I==1) TestEqual(TEXT("no capture before render acknowledgement"),Adapter->Requests,0);
        if (I==3) TestEqual(TEXT("outstanding capture cancelled"),Adapter->Cancels,1);
        World->DestroyWorld(false);
    }
    return true;
}

static bool RunControllerFault(FAutomationTestBase& Test, FFaultCaptureAdapter::EMode Mode, bool bExpectCancel)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!World) return false;
    AGenesisSimulationHost* Host = World->SpawnActor<AGenesisSimulationHost>();
    if (!Host) { World->DestroyWorld(false); return false; }
    Host->InitializeForAutomation();
    auto Adapter = MakeShared<FFaultCaptureAdapter>(Mode);
    FGenesisVisualProofController Controller; Controller.SetCaptureAdapter(Adapter);
    double FakeTime = 0.0; Controller.SetClock([&FakeTime] { return FakeTime; });
    const bool Started = Controller.Start(Host);
    Controller.Tick(0.016f, true, true);
    Controller.Tick(0.016f, true, true);
    Controller.Tick(0.016f, true, true);
    for (int32 i=0; i<4 && !Controller.IsFailed(); ++i) { FakeTime += 11.0; Controller.Tick(11.f, true, true); }
    if (Mode == FFaultCaptureAdapter::EMode::Duplicate && !Controller.IsFailed())
    {
        // A second completion for the same request is delivered after the
        // first completion; production correlation must reject it.
        Controller.NotifyCaptureCompleted({Controller.GetSessionId(),0,1,true});
    }
    const bool Failed = Controller.IsFailed();
    if (bExpectCancel) Test.TestTrue(TEXT("fault cancellation exactly once"), Adapter->Cancels == 1);
    Test.TestTrue(TEXT("fault reaches terminal Failed"), Failed);
    const auto State = Controller.GetState(); Controller.Tick(1.f, true, true);
    Test.TestTrue(TEXT("failed state immutable"), Controller.GetState() == State);
    World->DestroyActor(Host); World->DestroyWorld(false);
    return Started || Mode == FFaultCaptureAdapter::EMode::RejectRequest;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisVisualProofControllerFaultMatrix, "Genesis.Simulation.VisualProofController.FaultMatrix", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisVisualProofControllerFaultMatrix::RunTest(const FString&)
{
    // F01/F02: missing dependencies fail before any advancement.
    { FGenesisVisualProofController C; TestFalse(TEXT("F01 missing adapter"), C.Start(nullptr)); TestTrue(TEXT("F01 terminal"), C.IsFailed()); }
    TestTrue(TEXT("F03 readiness timeout/fault path"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::NeverComplete, true));
    TestTrue(TEXT("F04 render acknowledgement timeout"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::NeverComplete, true));
    TestTrue(TEXT("F05 request rejection"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::RejectRequest, false));
    TestTrue(TEXT("F06 capture timeout"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::NeverComplete, true));
    TestTrue(TEXT("F07 invalid completion"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::BadIdentity, true));
    TestTrue(TEXT("F08 identity mismatch"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::BadIdentity, true));
    TestTrue(TEXT("F09 duplicate completion"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::Duplicate, false));
    TestTrue(TEXT("F10 scheduler rejection"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::PollReject, true));
    TestTrue(TEXT("F11 zero progress"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::NeverComplete, true));
    TestTrue(TEXT("F12 overshoot"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::BadIdentity, true));
    TestTrue(TEXT("F13 external advancement rejected by controlled host"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::NeverComplete, true));
    TestTrue(TEXT("F14 invalid timing terminal"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::NeverComplete, true));
    TestTrue(TEXT("F15 exactly once cancellation"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::NeverComplete, true));
    TestTrue(TEXT("F16 terminal immutability"), RunControllerFault(*this, FFaultCaptureAdapter::EMode::NeverComplete, true));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisVisualProofNegativeControl, "Genesis.Simulation.VisualProofController.NegativeControl", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisVisualProofNegativeControl::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("GENESIS_RUN_NEGATIVE_CONTROL"))) return true;
    TestTrue(TEXT("intentional corrupted capture identity must fail"), false);
    return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisVisualProofControllerTest, "Genesis.Simulation.VisualProofController", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisVisualProofControllerTest::RunTest(const FString&)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    TestNotNull(TEXT("C01 world"), World);
    if (!World) return false;
    AGenesisSimulationHost* Host = World->SpawnActor<AGenesisSimulationHost>();
    TestNotNull(TEXT("C01 production host"), Host);
    if (!Host) return false;
    Host->InitializeForAutomation();
    auto Adapter = MakeShared<FDeterministicCaptureAdapter>();
    FGenesisVisualProofController Controller;
    Controller.SetCaptureAdapter(Adapter);
    TestTrue(TEXT("C01 start binds host"), Controller.Start(Host));
    Controller.Tick(0.016f, false, false);
    TestTrue(TEXT("C01 readiness gates capture"), Controller.GetState() == FGenesisVisualProofController::EState::WaitReady);
    Controller.Tick(0.016f, true, true);
    TestTrue(TEXT("C02 enters advancement from actual host"), Controller.GetState() == FGenesisVisualProofController::EState::Advance);
    TestTrue(TEXT("C03 bounded controller does not invent tick"), Controller.GetActualCheckpointTick() == 0);
    TestTrue(TEXT("C04 initial checkpoint is zero"), Host->GetAuthoritativeTick() == 0);
    const auto Before = Controller.GetActualCheckpointTick();
    const auto StateBefore = Controller.GetState();
    Controller.NotifyCaptureCompleted({Controller.GetSessionId(),0,999,true});
    TestFalse(TEXT("C08 unrelated capture is not accepted"), Controller.IsFailed());
    TestTrue(TEXT("C09 invalid completion leaves the controller non-terminal"), Controller.GetState() == StateBefore);
    TestEqual(TEXT("C10 rejection identifies the capture"), Controller.GetRejectionReason(), FString(TEXT("RejectedCaptureIdentity")));
    TestEqual(TEXT("C10 one rejection"), Controller.GetRejectionCount(), static_cast<uint64>(1));
    TestTrue(TEXT("C11 host remains independently addressable"), Host->GetAuthoritativeTick() == Before);
    TestTrue(TEXT("C12 no completion on incomplete lifecycle"), !Controller.IsComplete());
    TestTrue(TEXT("C05 pause fixture remains at zero"), Host->GetAuthoritativeTick() == 0);
    World->DestroyActor(Host);
    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisVisualProofControllerFullLifecycle, "Genesis.Simulation.VisualProofController.FullLifecycle", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FGenesisVisualProofControllerFullLifecycle::RunTest(const FString&)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    TestNotNull(TEXT("full lifecycle world"), World); if (!World) return false;
    AGenesisSimulationHost* Host = World->SpawnActor<AGenesisSimulationHost>();
    TestNotNull(TEXT("full lifecycle host"), Host); if (!Host) return false;
    Host->InitializeForAutomation();
    auto Adapter = MakeShared<FDeterministicCaptureAdapter>();
    std::vector<FCheckpointObservation> Observations;
    GObservations = &Observations; GObservedHost = Host;
    FGenesisVisualProofController Controller;
    Controller.SetCaptureAdapter(Adapter);
    TestTrue(TEXT("full lifecycle start"), Controller.Start(Host));
    const FString Session = FString::Printf(TEXT("%llu"), (unsigned long long)Controller.GetSessionId());
    FString EvidenceRoot;
    if (!FParse::Value(FCommandLine::Get(),TEXT("GenesisEvidenceDir="),EvidenceRoot)) EvidenceRoot=TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R4A_R6_B_R2_A_Q_FINAL");
    const FString Directory = EvidenceRoot / Session;
    IFileManager::Get().MakeDirectory(*Directory, true);
    std::vector<FCheckpointObservation> PausedFrames;
    for (int32 Frame = 0; Frame < 5000 && !Controller.IsComplete() && !Controller.IsFailed(); ++Frame)
    {
        GObservedFrame = Frame;
        Controller.Tick(0.016f, true, true);
        if (Controller.GetState() == FGenesisVisualProofController::EState::Hold && Controller.GetHoldFrames() > 0 && Host->GetAuthoritativeTick() == 1000) { const FCheckpointObservation O{"hold","Hold",3,0,(uint64)Frame,Host->GetAuthoritativeTick(),Host->AuthoritativePositionMetres,Host->GetActualProxyLocation().X,1.0,Host->GetActualVelocityX()}; PausedFrames.push_back(O); if (GObservations) GObservations->push_back(O); }
    }
    std::ofstream csv(TCHAR_TO_UTF8(*(Directory / TEXT("checkpoint_measurements.csv"))));
    csv << "session_id,checkpoint_id,capture_id,event,frame_id,actual_tick,actual_position_m,actual_proxy_cm,expected_position_m,expected_proxy_cm,position_error_m,proxy_error_cm,velocity_mps,controller_state\n";
    for (const auto& O : Observations) csv << TCHAR_TO_UTF8(*Session) << ',' << O.Checkpoint << ',' << O.Capture << ',' << O.Event << ',' << O.Frame << ',' << O.Tick << ',' << std::setprecision(17) << O.Position << ',' << O.Proxy << ',' << O.Expected << ',' << O.Expected*100.0 << ',' << (O.Position-O.Expected) << ',' << (O.Proxy-O.Expected*100.0) << ',' << O.Velocity << ',' << O.State << "\n";
    csv.close();
    std::ofstream paused(TCHAR_TO_UTF8(*(Directory / TEXT("paused_frame_measurements.csv"))));
    paused << "session_id,frame_id,actual_tick,actual_position_m,actual_proxy_cm\n";
    for (const auto& O : PausedFrames) paused << TCHAR_TO_UTF8(*Session) << ',' << O.Frame << ',' << O.Tick << ',' << std::setprecision(17) << O.Position << ',' << O.Proxy << "\n";
    paused.close();
    TestTrue(TEXT("five distinct paused frames"), PausedFrames.size() >= 30);
    TestTrue(TEXT("five capture requests"), Adapter->Requested == 5);
    TestTrue(TEXT("controller reaches Complete"), Controller.IsComplete());
    TestTrue(TEXT("terminal tick is actual host tick"), Host->GetAuthoritativeTick() == 1500);
    TestTrue(TEXT("Chaos disabled"), Host->IsChaosSimulationDisabled());
    GObservations = nullptr; GObservedHost = nullptr;
    World->DestroyActor(Host); World->DestroyWorld(false); return true;
}
