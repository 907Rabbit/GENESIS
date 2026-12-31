#include "GenesisRealRhiCapture.h"

#include "GenesisSimulationHost.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "ImageUtils.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "RHI.h"
#include "RHIGlobals.h"
#include "UnrealClient.h"

namespace
{
    uint64 GRealRhiDispatches = 0;
    uint64 GRealRhiPublications = 0;
    const TCHAR* CheckpointFiles[] = {
        TEXT("01_initial.png"),
        TEXT("02_first_displacement.png"),
        TEXT("03_second_displacement.png"),
        TEXT("04_paused.png"),
        TEXT("05_resumed.png")
    };
    const double ExpectedMetres[] = {0.0, 0.5, 1.0, 1.0, 1.5};
    constexpr double CentimetresPerMetre = 100.0;

    FString Num(double Value)
    {
        return FString::Printf(TEXT("%.17g"), Value);
    }

    const TCHAR* ControllerStateName(FGenesisVisualProofController::EState State)
    {
        using EState = FGenesisVisualProofController::EState;
        switch (State)
        {
        case EState::WaitReady: return TEXT("WaitReady");
        case EState::Advance: return TEXT("Advance");
        case EState::Hold: return TEXT("Hold");
        case EState::WaitRender: return TEXT("WaitRender");
        case EState::RequestCapture: return TEXT("RequestCapture");
        case EState::WaitCapture: return TEXT("WaitCapture");
        case EState::Validate: return TEXT("Validate");
        case EState::NextCheckpoint: return TEXT("NextCheckpoint");
        case EState::Complete: return TEXT("Complete");
        case EState::Failed: return TEXT("Failed");
        default: return TEXT("Unknown");
        }
    }
}

FGenesisRealRhiCaptureAdapter::FGenesisRealRhiCaptureAdapter(const FString& InSessionDirectory)
    : SessionDirectory(InSessionDirectory)
{
    IFileManager::Get().MakeDirectory(*SessionDirectory, true);
    Append(SessionDirectory / TEXT("checkpoint_measurements.csv"),
        TEXT("session_id,checkpoint_id,capture_id,event,frame_id,actual_tick,actual_position_m,actual_proxy_cm,expected_position_m,expected_proxy_cm,position_error_m,proxy_error_cm,velocity_mps,controller_state\n"));
    Append(SessionDirectory / TEXT("paused_frame_measurements.csv"),
        TEXT("session_id,checkpoint_id,capture_id,event,frame_id,actual_tick,actual_position_m,actual_proxy_cm,expected_position_m,expected_proxy_cm,position_error_m,proxy_error_cm,velocity_mps,controller_state\n"));
    Append(SessionDirectory / TEXT("VISUAL_CHECKPOINT_RESULTS.csv"),
        TEXT("session_id,checkpoint_id,capture_id,authoritative_tick,core_position_m,proxy_x_cm,proxy_y_cm,proxy_z_cm,world_to_unreal_cm_per_m,controller_state,render_ack_frame,request_frame,completion_frame,request_timestamp_utc,completion_timestamp_utc,image_filename,image_width,image_height,image_sha256,chaos_disabled\n"));
    Append(SessionDirectory / TEXT("RENDER_FRAME_OBSERVATIONS.csv"),
        TEXT("session_id,frame_id,authoritative_tick,core_position_m,proxy_x_cm,controller_state,dispatch_count,publication_count\n"));
    Append(SessionDirectory / TEXT("PAUSED_FRAME_RESULTS.csv"),
        TEXT("session_id,checkpoint_id,frame_id,authoritative_tick,core_position_m,proxy_x_cm,proxy_y_cm,proxy_z_cm,controller_state,dispatch_count,publication_count,timestamp_utc\n"));
}

FGenesisRealRhiCaptureAdapter::~FGenesisRealRhiCaptureAdapter()
{
    UnbindScreenshot();
#if WITH_DEV_AUTOMATION_TESTS
    AGenesisSimulationHost::AutomationAdvanceObserver = nullptr;
#endif
}

void FGenesisRealRhiCaptureAdapter::Bind(AGenesisSimulationHost* InHost, FGenesisVisualProofController* InController)
{
    Host = InHost;
    Controller = InController;
}

void FGenesisRealRhiCaptureAdapter::ArmObservation(uint64 InSessionId)
{
    SessionId = InSessionId;
    bObserving = true;
    GRealRhiDispatches = 0;
    GRealRhiPublications = 0;
#if WITH_DEV_AUTOMATION_TESTS
    AGenesisSimulationHost::AutomationAdvanceObserver = [](bool bPublished)
    {
        if (bPublished) { ++GRealRhiPublications; }
        else { ++GRealRhiDispatches; }
    };
#endif
}

uint64 FGenesisRealRhiCaptureAdapter::GetDispatchCount() const { return GRealRhiDispatches; }
uint64 FGenesisRealRhiCaptureAdapter::GetPublicationCount() const { return GRealRhiPublications; }

void FGenesisRealRhiCaptureAdapter::Append(const FString& Path, const FString& Line) const
{
    FFileHelper::SaveStringToFile(Line, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

FString FGenesisRealRhiCaptureAdapter::StateName() const
{
    return Controller ? ControllerStateName(Controller->GetState()) : TEXT("Unbound");
}

bool FGenesisRealRhiCaptureAdapter::ViewportReady() const
{
    return GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport
        && GEngine->GameViewport->Viewport->GetSizeXY().X > 0
        && GEngine->GameViewport->Viewport->GetSizeXY().Y > 0;
}

void FGenesisRealRhiCaptureAdapter::UnbindScreenshot()
{
    if (ScreenshotHandle.IsValid() && GEngine && GEngine->GameViewport)
    {
        GEngine->GameViewport->OnScreenshotCaptured().Remove(ScreenshotHandle);
    }
    ScreenshotHandle.Reset();
}

bool FGenesisRealRhiCaptureAdapter::PollRenderAcknowledgement(bool& bAcknowledged)
{
    bAcknowledged = false;
    if (GUsingNullRHI || !GDynamicRHI || !ViewportReady() || !Host.IsValid() || !Controller)
    {
        return false;
    }
    const uint64 Tick = Host->GetAuthoritativeTick();
    const FVector Proxy = Host->GetActualProxyLocation();
    const int32 Checkpoint = Controller->GetCheckpoint();
    if (!bAckBaselineValid || AckCheckpoint != Checkpoint)
    {
        bAckBaselineValid = true;
        AckCheckpoint = Checkpoint;
        AckBaselineFrame = GFrameCounter;
        AckTick = Tick;
        AckProxy = Proxy;
        return true;
    }
    if (Tick != AckTick || !Proxy.Equals(AckProxy, 0.001f) || GFrameCounter <= AckBaselineFrame)
    {
        return Tick == AckTick && Proxy.Equals(AckProxy, 0.001f);
    }
    AckFrame = GFrameCounter;
    bAcknowledged = true;
    return true;
}

bool FGenesisRealRhiCaptureAdapter::RequestCapture(uint64 InSessionId, int32 InCheckpointId, uint64 InCaptureId)
{
    if (GUsingNullRHI || !GDynamicRHI || !ViewportReady() || !Host.IsValid() || !Controller)
    {
        return false;
    }
    if (InCheckpointId < 0 || InCheckpointId >= UE_ARRAY_COUNT(CheckpointFiles) || bCaptureOutstanding)
    {
        return false;
    }
    UnbindScreenshot();
    bCancelled = false;
    bImageReady = false;
    bSaveFailed = false;
    bDelivered = false;
    SessionId = InSessionId;
    ActiveCheckpoint = InCheckpointId;
    ActiveCaptureId = InCaptureId;
    ActiveTick = Host->GetAuthoritativeTick();
    ActivePositionM = Host->AuthoritativePositionMetres;
    ActiveVelocity = Host->GetActualVelocityX();
    ActiveProxy = Host->GetActualProxyLocation();
    RequestFrame = GFrameCounter;
    CompletedFrame = 0;
    ActiveFilename = CheckpointFiles[InCheckpointId];
    ActivePath = SessionDirectory / ActiveFilename;
    IFileManager::Get().Delete(*ActivePath, false, true, true);
    RequestUtc = FDateTime::UtcNow().ToIso8601();
    const double ExpectedM = ExpectedMetres[InCheckpointId];
    const double ExpectedCm = ExpectedM * CentimetresPerMetre;
    const double PositionError = ActivePositionM - ExpectedM;
    const double ProxyError = ActiveProxy.X - ExpectedCm;
    const FString Identity = FString::Printf(TEXT("%llu"), (unsigned long long)SessionId);
    Append(SessionDirectory / TEXT("checkpoint_measurements.csv"), FString::Printf(
        TEXT("%s,%d,%llu,request,%llu,%llu,%s,%s,%s,%s,%s,%s,%s,%s\n"),
        *Identity, ActiveCheckpoint, (unsigned long long)ActiveCaptureId, (unsigned long long)RequestFrame,
        (unsigned long long)ActiveTick, *Num(ActivePositionM), *Num(ActiveProxy.X), *Num(ExpectedM), *Num(ExpectedCm),
        *Num(PositionError), *Num(ProxyError), *Num(ActiveVelocity), *StateName()));
    UGameViewportClient* Viewport = GEngine->GameViewport;
    ScreenshotHandle = Viewport->OnScreenshotCaptured().AddRaw(this, &FGenesisRealRhiCaptureAdapter::HandleScreenshot);
    FScreenshotRequest::RequestScreenshot(ActivePath, false, false, false, FIntRect(), true);
    bCaptureOutstanding = true;
    UE_LOG(LogTemp, Display, TEXT("GENESIS_R4B capture requested session=%llu checkpoint=%d capture=%llu frame=%llu tick=%llu proxy_x=%s file=%s"),
        (unsigned long long)SessionId, ActiveCheckpoint, (unsigned long long)ActiveCaptureId, (unsigned long long)RequestFrame,
        (unsigned long long)ActiveTick, *Num(ActiveProxy.X), *ActivePath);
    return true;
}

void FGenesisRealRhiCaptureAdapter::HandleScreenshot(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
    if (!bCaptureOutstanding || bCancelled || bImageReady || bSaveFailed)
    {
        return;
    }
    if (Width <= 0 || Height <= 0 || Colors.Num() != Width * Height)
    {
        bSaveFailed = true;
        UE_LOG(LogTemp, Error, TEXT("GENESIS_R4B screenshot bitmap rejected width=%d height=%d pixels=%d"), Width, Height, Colors.Num());
        return;
    }
    const FImageView Image(Colors.GetData(), Width, Height);
    if (!FImageUtils::SaveImageByExtension(*ActivePath, Image) || IFileManager::Get().FileSize(*ActivePath) <= 0)
    {
        bSaveFailed = true;
        UE_LOG(LogTemp, Error, TEXT("GENESIS_R4B screenshot save failed path=%s"), *ActivePath);
        return;
    }
    CompletedWidth = Width;
    CompletedHeight = Height;
    CompletedFrame = GFrameCounter;
    CompletionUtc = FDateTime::UtcNow().ToIso8601();
    bImageReady = true;
    UE_LOG(LogTemp, Display, TEXT("GENESIS_R4B screenshot readback frame=%llu size=%dx%d path=%s"),
        (unsigned long long)CompletedFrame, Width, Height, *ActivePath);
}

bool FGenesisRealRhiCaptureAdapter::PollCapture(bool& bCompleted, FGenesisCaptureCompletion& Completion)
{
    bCompleted = false;
    if (GUsingNullRHI || !Host.IsValid())
    {
        return false;
    }
    if (!bCaptureOutstanding || bDelivered)
    {
        return true;
    }
    if (bSaveFailed)
    {
        return false;
    }
    if (!bImageReady)
    {
        return true;
    }
    const uint64 Tick = Host->GetAuthoritativeTick();
    const FVector Proxy = Host->GetActualProxyLocation();
    if (Tick != ActiveTick || !Proxy.Equals(ActiveProxy, 0.001f) || CompletedFrame < RequestFrame)
    {
        UE_LOG(LogTemp, Error, TEXT("GENESIS_R4B capture correspondence rejected tick=%llu/%llu frame=%llu/%llu"),
            (unsigned long long)Tick, (unsigned long long)ActiveTick, (unsigned long long)CompletedFrame, (unsigned long long)RequestFrame);
        return false;
    }
    const double PositionM = Host->AuthoritativePositionMetres;
    const double Velocity = Host->GetActualVelocityX();
    const double ExpectedM = ExpectedMetres[ActiveCheckpoint];
    const double ExpectedCm = ExpectedM * CentimetresPerMetre;
    const FString Identity = FString::Printf(TEXT("%llu"), (unsigned long long)SessionId);
    Append(SessionDirectory / TEXT("checkpoint_measurements.csv"), FString::Printf(
        TEXT("%s,%d,%llu,completion,%llu,%llu,%s,%s,%s,%s,%s,%s,%s,%s\n"),
        *Identity, ActiveCheckpoint, (unsigned long long)ActiveCaptureId, (unsigned long long)CompletedFrame,
        (unsigned long long)Tick, *Num(PositionM), *Num(Proxy.X), *Num(ExpectedM), *Num(ExpectedCm),
        *Num(PositionM - ExpectedM), *Num(Proxy.X - ExpectedCm), *Num(Velocity), *StateName()));
    Append(SessionDirectory / TEXT("VISUAL_CHECKPOINT_RESULTS.csv"), FString::Printf(
        TEXT("%s,%d,%llu,%llu,%s,%s,%s,%s,%.1f,%s,%llu,%llu,%llu,%s,%s,%s,%d,%d,PENDING_INDEPENDENT_HASH,%s\n"),
        *Identity, ActiveCheckpoint, (unsigned long long)ActiveCaptureId, (unsigned long long)Tick,
        *Num(PositionM), *Num(Proxy.X), *Num(Proxy.Y), *Num(Proxy.Z), CentimetresPerMetre, *StateName(),
        (unsigned long long)AckFrame, (unsigned long long)RequestFrame, (unsigned long long)CompletedFrame,
        *RequestUtc, *CompletionUtc, *ActiveFilename, CompletedWidth, CompletedHeight,
        Host->IsChaosSimulationDisabled() ? TEXT("true") : TEXT("false")));
    Completion = {SessionId, ActiveCheckpoint, ActiveCaptureId, true};
    bDelivered = true;
    bCompleted = true;
    bCaptureOutstanding = false;
    UnbindScreenshot();
    return true;
}

void FGenesisRealRhiCaptureAdapter::CancelCapture(uint64 InSessionId, uint64 InCaptureId)
{
    if (InSessionId == SessionId && InCaptureId == ActiveCaptureId)
    {
        bCancelled = true;
        bCaptureOutstanding = false;
        UnbindScreenshot();
        FScreenshotRequest::Reset();
        UE_LOG(LogTemp, Warning, TEXT("GENESIS_R4B capture cancelled session=%llu capture=%llu"),
            (unsigned long long)InSessionId, (unsigned long long)InCaptureId);
    }
}

void FGenesisRealRhiCaptureAdapter::ObserveEndFrame()
{
    if (!bObserving || !Host.IsValid() || !Controller || GUsingNullRHI)
    {
        return;
    }
    const uint64 Tick = Host->GetAuthoritativeTick();
    const double PositionM = Host->AuthoritativePositionMetres;
    const FVector Proxy = Host->GetActualProxyLocation();
    const FString Identity = FString::Printf(TEXT("%llu"), (unsigned long long)SessionId);
    const FString State = StateName();
    Append(SessionDirectory / TEXT("RENDER_FRAME_OBSERVATIONS.csv"), FString::Printf(
        TEXT("%s,%llu,%llu,%s,%s,%s,%llu,%llu\n"),
        *Identity, (unsigned long long)GFrameCounter, (unsigned long long)Tick, *Num(PositionM), *Num(Proxy.X),
        *State, (unsigned long long)GRealRhiDispatches, (unsigned long long)GRealRhiPublications));
    const auto StateValue = Controller->GetState();
    const bool bPausedCheckpoint = Controller->GetCheckpoint() == 3 && Tick == 1000
        && (StateValue == FGenesisVisualProofController::EState::Hold
            || StateValue == FGenesisVisualProofController::EState::WaitRender
            || StateValue == FGenesisVisualProofController::EState::RequestCapture
            || StateValue == FGenesisVisualProofController::EState::WaitCapture);
    if (!bPausedCheckpoint || PausedFramesSeen.Contains(GFrameCounter))
    {
        return;
    }
    PausedFramesSeen.Add(GFrameCounter);
    ++PausedFrameCount;
    const double Velocity = Host->GetActualVelocityX();
    Append(SessionDirectory / TEXT("paused_frame_measurements.csv"), FString::Printf(
        TEXT("%s,3,0,paused,%llu,%llu,%s,%s,1,100,%s,%s,%s,%s\n"),
        *Identity, (unsigned long long)GFrameCounter, (unsigned long long)Tick, *Num(PositionM), *Num(Proxy.X),
        *Num(PositionM - 1.0), *Num(Proxy.X - 100.0), *Num(Velocity), *State));
    Append(SessionDirectory / TEXT("PAUSED_FRAME_RESULTS.csv"), FString::Printf(
        TEXT("%s,3,%llu,%llu,%s,%s,%s,%s,%s,%llu,%llu,%s\n"),
        *Identity, (unsigned long long)GFrameCounter, (unsigned long long)Tick, *Num(PositionM),
        *Num(Proxy.X), *Num(Proxy.Y), *Num(Proxy.Z), *State,
        (unsigned long long)GRealRhiDispatches, (unsigned long long)GRealRhiPublications, *FDateTime::UtcNow().ToIso8601()));
}
