#include "GenesisBenchmarkGameMode.h"
#include "GenesisBenchmarkCharacter.h"
#include "GenesisBenchmarkStreet.h"
#include "GenesisBenchmarkHUD.h"
#include "GenesisSimulationHost.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "HAL/FileManager.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderPipelineCache.h"
#include "UnrealClient.h"
#include "Materials/MaterialInterface.h"
#include "Engine/PostProcessVolume.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "HAL/PlatformMemory.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "LegacyScreenPercentageDriver.h"
#include "RHIStats.h"
#include "GenesisVisualProofController.h"
#include "GenesisRealRhiCapture.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "RHI.h"
#include "DynamicRHI.h"
#include "RHIGlobals.h"
#include "ShaderCompiler.h"
#include "RenderTimer.h"
#include "Misc/EngineVersion.h"

class FGenesisNullCaptureAdapter final : public IGenesisVisualCaptureAdapter
{
public:
    bool PollRenderAcknowledgement(bool& bAcknowledged) override { bAcknowledged=true; return true; }
    bool RequestCapture(uint64 InSession, int32 InCheckpoint, uint64 InCapture) override { Session=InSession; Checkpoint=InCheckpoint; Capture=InCapture; Pending=true; return true; }
    bool PollCapture(bool& bCompleted, FGenesisCaptureCompletion& Result) override { bCompleted=Pending; if(Pending) Result={Session,Checkpoint,Capture,true}; Pending=false; return true; }
    void CancelCapture(uint64, uint64) override { Pending=false; }
private: uint64 Session=0,Capture=0; int32 Checkpoint=0; bool Pending=false;
};
#include "HAL/IConsoleManager.h"

static void ApplyGraphitePostProcess(AGenesisBenchmarkCharacter* Character)
{
    if (!Character)
    {
        return;
    }

    UMaterialInterface* GrayscaleMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/GenesisGraphite/Materials/M_GenesisGraphite_GrayscalePost.M_GenesisGraphite_GrayscalePost"));
    UCameraComponent* Camera = Character->FindComponentByClass<UCameraComponent>();
    if (GrayscaleMaterial && Camera)
    {
        Camera->PostProcessSettings.WeightedBlendables.Array.Add(FWeightedBlendable(1.f, GrayscaleMaterial));
        UE_LOG(LogTemp, Display, TEXT("GN001 Graphite final grayscale enforcement: active"));
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("GN001 Graphite final grayscale enforcement: material or camera unavailable"));
    }
}

AGenesisBenchmarkGameMode::AGenesisBenchmarkGameMode()
{
    PrimaryActorTick.bCanEverTick = true;
    DefaultPawnClass = AGenesisBenchmarkCharacter::StaticClass();
    HUDClass = AGenesisBenchmarkHUD::StaticClass();
}

void AGenesisBenchmarkGameMode::BeginPlay()
{
    Super::BeginPlay();
    bCaptureSequence = FParse::Param(FCommandLine::Get(), TEXT("GN001Capture"));
    bSingleCapture = FParse::Param(FCommandLine::Get(), TEXT("GN001SingleCapture"));
    bR6BCapture = FParse::Param(FCommandLine::Get(), TEXT("GN001R6BCapture"));
    bR6BArtCapture = FParse::Param(FCommandLine::Get(), TEXT("GN001R6BArtCapture"));
    bR6CArtCapture = FParse::Param(FCommandLine::Get(), TEXT("GN001R6CArtCapture"));
    bUnlitCapture = FParse::Param(FCommandLine::Get(), TEXT("GN001Unlit"));
    bDevelopmentTelemetry = FParse::Param(FCommandLine::Get(), TEXT("GN001Telemetry"));
    bAuthoritativeVisualProof = FParse::Param(FCommandLine::Get(), TEXT("GENESIS_AUTHORITATIVE_VISUAL_PROOF"));
    FString ScreenPercentage;
    if (FParse::Value(FCommandLine::Get(), TEXT("GN001ScreenPercentage="), ScreenPercentage))
    {
        RequestedScreenPercentage = FMath::Clamp(FCString::Atof(*ScreenPercentage), 50.f, 100.f);
        bScreenPercentageRequested = true;
    }
    FString PerformanceSeconds;
    if (FParse::Value(FCommandLine::Get(), TEXT("GN001PerfSeconds="), PerformanceSeconds))
    {
        bPerformanceCapture = true;
        PerformanceMeasureSeconds = FMath::Max(1.f, FCString::Atof(*PerformanceSeconds));
        FParse::Value(FCommandLine::Get(), TEXT("GN001PerfLabel="), PerformanceLabel);
        if (PerformanceLabel.IsEmpty())
        {
            PerformanceLabel = TEXT("GN001_R5B");
        }
    }
    if (UWorld* World = GetWorld())
    {
        FActorSpawnParameters Params;
        World->SpawnActor<AGenesisBenchmarkStreet>(AGenesisBenchmarkStreet::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
        if (FParse::Param(FCommandLine::Get(), TEXT("GENESIS_LAB")))
        {
            World->SpawnActor<AGenesisSimulationHost>(AGenesisSimulationHost::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
        }
        if (bAuthoritativeVisualProof)
        {
            VisualHost = World->SpawnActor<AGenesisSimulationHost>(AGenesisSimulationHost::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
            VisualController = MakeUnique<FGenesisVisualProofController>();
            if (FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
            {
                VisualCaptureAdapter = MakeShared<FGenesisNullCaptureAdapter>();
                VisualController->SetCaptureAdapter(VisualCaptureAdapter);
                if (!VisualController->Start(VisualHost.Get()))
                {
                    UE_LOG(LogTemp, Error, TEXT("GENESIS_VISUAL_CONTROLLER failed to start"));
                }
                VisualTracePath = TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R2/physical_visual_trace.csv");
                IFileManager::Get().MakeDirectory(*FPaths::GetPath(VisualTracePath), true);
                FFileHelper::SaveStringToFile(TEXT("session_id,capture_id,frame_number,entity_id,world_tick,core_position_x_m,actual_proxy_x_cm,expected_proxy_x_cm,conversion_residual_cm,screenshot_filename,status\n"), *VisualTracePath);
            }
            else
            {
                bRealRhiVisualProof = true;
                bR3BPerformance = FParse::Param(FCommandLine::Get(), TEXT("GenesisR3BPerformance"));
                if (bR3BPerformance)
                {
                    // Keep the real laboratory workload long enough to sample both movement and the live paused viewport.
                    VisualController->ConfigureElapsedAdvancement(300);
                    R3BFrameCsv = TEXT("frame,viewport_x,viewport_y,controller_state,tick,frame_ms,game_ms,render_ms,gpu_ms,scheduler_ms,dispatches,process_working_set_bytes,gpu_texture_allocated_bytes\n");
                }
                FString EvidenceRoot = TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R4B");
                FString EvidenceOverride;
                if (FParse::Value(FCommandLine::Get(), TEXT("GenesisR4BEvidence="), EvidenceOverride))
                {
                    EvidenceRoot = EvidenceOverride;
                }
                VisualSessionDirectory = EvidenceRoot / FString::Printf(TEXT("session_%s_%llu"),
                    *FDateTime::UtcNow().ToString(TEXT("%Y%m%dT%H%M%SZ")), (unsigned long long)FPlatformTime::Cycles64());
                if (VisualHost.IsValid())
                {
                    // Warmup must not dispatch the authoritative scheduler. The production
                    // host only advances from Tick while it is still in realtime mode.
                    VisualHost->SetActorTickEnabled(false);
                }
                RealRhiAdapter = new FGenesisRealRhiCaptureAdapter(VisualSessionDirectory);
                RealRhiAdapter->Bind(VisualHost.Get(), VisualController.Get());
                VisualCaptureAdapter = MakeShareable(RealRhiAdapter);
                VisualController->SetCaptureAdapter(VisualCaptureAdapter);
                VisualWarmupStartSeconds = FPlatformTime::Seconds();
                VisualEndFrameHandle = FCoreDelegates::OnEndFrame.AddUObject(this, &AGenesisBenchmarkGameMode::HandleVisualEndFrame);
                UE_LOG(LogTemp, Display, TEXT("GENESIS_R4B real-RHI adapter bound; controller start deferred until shaders are idle. session=%s"), *VisualSessionDirectory);
            }
            UE_LOG(LogTemp, Display, TEXT("GENESIS_VISUAL_PROOF initialized fixed_scene=true chaos_disabled=true"));
        }

        if (APlayerController* PC = World->GetFirstPlayerController())
        {
            AGenesisBenchmarkCharacter* Character = Cast<AGenesisBenchmarkCharacter>(PC->GetPawn());
            if (!Character)
            {
                Character = World->SpawnActor<AGenesisBenchmarkCharacter>(AGenesisBenchmarkCharacter::StaticClass(), FVector(-1200.f, 0.f, 260.f), FRotator::ZeroRotator);
                if (Character)
                {
                    PC->Possess(Character);
                }
            }
            if (Character)
            {
                Character->SetActorLocation(FVector(0.f, 0.f, 200.f));
                Character->SetActorRotation(FRotator(0.f, 0.f, 0.f));
                PC->SetViewTarget(Character);
                if (FParse::Param(FCommandLine::Get(), TEXT("GN001Graphite")) || bAuthoritativeVisualProof)
                {
                    ApplyGraphitePostProcess(Character);
                }
                if (bRealRhiVisualProof)
                {
                    if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
                    {
                        Movement->StopMovementImmediately();
                        Movement->DisableMovement();
                        Movement->GravityScale = 0.f;
                    }
                    Character->SetActorLocation(FVector(75.f, -350.f, 90.f), false, nullptr, ETeleportType::TeleportPhysics);
                    Character->SetActorRotation(FRotator(0.f, 90.f, 0.f));
                    PC->SetControlRotation(FRotator(-20.f, 90.f, 0.f));
                    PC->SetIgnoreLookInput(true);
                    PC->SetIgnoreMoveInput(true);
                    if (UCameraComponent* ProofCamera = Character->FindComponentByClass<UCameraComponent>())
                    {
                        ProofCamera->PostProcessSettings.bOverride_AutoExposureMethod = true;
                        ProofCamera->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
                        ProofCamera->PostProcessSettings.bOverride_AutoExposureBias = true;
                        ProofCamera->PostProcessSettings.AutoExposureBias = 1.f;
                        ProofCamera->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
                        ProofCamera->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
                    }
                    UE_LOG(LogTemp, Display, TEXT("GENESIS_R4B laboratory camera locked at actor=%s rotation=%s"),
                        *Character->GetActorLocation().ToString(), *PC->GetControlRotation().ToString());
                }
                UE_LOG(LogTemp, Display, TEXT("GN001 camera pawn ready at %s; controller=%s; pawn=%s; view_target=%s"),
                    *Character->GetActorLocation().ToString(),
                    *PC->GetName(),
                    *GetNameSafe(PC->GetPawn()),
                    *GetNameSafe(PC->GetViewTarget()));
            }
        }
        UE_LOG(LogTemp, Display, TEXT("GN001 GameMode started on %s"), *World->GetMapName());
        UE_LOG(LogTemp, Display, TEXT("GN001 readiness: world=ready camera=deferred viewport=deferred material=%s graphite=%s capture=%s unlit=%s"),
            FParse::Param(FCommandLine::Get(), TEXT("GN001Graphite")) ? TEXT("graphite_instances") : TEXT("stock"),
            FParse::Param(FCommandLine::Get(), TEXT("GN001Graphite")) ? TEXT("enabled") : TEXT("bypassed"),
            bCaptureSequence ? TEXT("enabled") : TEXT("disabled"),
            bUnlitCapture ? TEXT("enabled") : TEXT("disabled"));
        if (bScreenPercentageRequested)
        {
            ApplyRuntimeScreenPercentage();
        }
        if (bDevelopmentTelemetry && GEngine)
        {
            GEngine->Exec(World, TEXT("stat unit"));
            UE_LOG(LogTemp, Display, TEXT("GN001 telemetry: enabled stat unit collector"));
        }
        if (bUnlitCapture && GEngine)
        {
            GEngine->Exec(World, TEXT("viewmode unlit"));
            UE_LOG(LogTemp, Display, TEXT("GN001 unlit view mode requested"));
        }
    }
}

void AGenesisBenchmarkGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bAuthoritativeVisualProof)
    {
        if (bRealRhiVisualProof && !bVisualControllerStarted)
        {
            TickRealRhiWarmup();
            return;
        }
        if (VisualController)
        {
            APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
            const bool bReady = Controller && Controller->GetPawn() && Controller->GetPawn()->FindComponentByClass<UCameraComponent>();
            VisualController->Tick(DeltaSeconds, bReady, GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport);
            if (bRealRhiVisualProof && !bVisualSessionFinished && (VisualController->IsComplete() || VisualController->IsFailed()))
            {
                FinishRealRhiSession();
            }
            return;
        }
        TickAuthoritativeVisualProof(DeltaSeconds);
        return;
    }
    RuntimeStateLogSeconds += DeltaSeconds;
    DevelopmentTelemetrySeconds += DeltaSeconds;
    if (bScreenPercentageRequested && !bScreenPercentageApplied && DevelopmentTelemetrySeconds >= 0.5f)
    {
        ApplyRuntimeScreenPercentage();
    }
    if (RuntimeStateLogSeconds >= 1.f)
    {
        RuntimeStateLogSeconds = 0.f;
        LogRuntimeState();
        if (bDevelopmentTelemetry)
        {
            EmitDevelopmentTelemetry();
        }
    }

    if (bCaptureSequence)
    {
        CaptureElapsedSeconds += DeltaSeconds;
        if (!PendingScreenshotPath.IsEmpty() && IFileManager::Get().FileExists(*PendingScreenshotPath))
        {
            UE_LOG(LogTemp, Display, TEXT("GN001 screenshot complete: path=%s frame=%llu"), *PendingScreenshotPath, GFrameCounter);
            PendingScreenshotPath.Empty();
        }
        if (CaptureElapsedSeconds >= 4.f && PendingScreenshotPath.IsEmpty())
        {
            CaptureElapsedSeconds = 0.f;
            RunCaptureStep();
        }
    }

    if (bPerformanceCapture)
    {
        UWorld* World = GetWorld();
        PerformanceElapsedSeconds += DeltaSeconds;
        if (!bPerformanceStarted && PerformanceElapsedSeconds >= 10.f)
        {
            if (GEngine && World)
            {
                GEngine->Exec(World, *FString::Printf(TEXT("StartFPSChart %s"), *PerformanceLabel));
                bPerformanceStarted = true;
                PerformanceElapsedSeconds = 0.f;
                UE_LOG(LogTemp, Display, TEXT("GN001 performance measurement started: label=%s warmup_seconds=10 measure_seconds=%.1f"), *PerformanceLabel, PerformanceMeasureSeconds);
            }
        }
        else if (bPerformanceStarted && PerformanceElapsedSeconds >= PerformanceMeasureSeconds)
        {
            if (GEngine && World)
            {
                GEngine->Exec(World, TEXT("StopFPSChart"));
                UE_LOG(LogTemp, Display, TEXT("GN001 performance measurement stopped: label=%s"), *PerformanceLabel);
            }
            bPerformanceCapture = false;
        }
    }
}

bool AGenesisBenchmarkGameMode::AdvanceHostToTick(uint64 TargetTick)
{
    AGenesisSimulationHost* Host = VisualHost.Get();
    if (!Host || TargetTick < VisualLastTick) return false;
    while (VisualLastTick < TargetTick)
    {
        const uint64 Step = FMath::Min<uint64>(64, TargetTick - VisualLastTick);
        if (!Host->AdvanceLogicalMicroseconds(Step * 1000)) return false;
        VisualLastTick += Step;
    }
    return true;
}

void AGenesisBenchmarkGameMode::TickAuthoritativeVisualProof(float DeltaSeconds)
{
    if (bVisualCapturePending)
    {
        if (IFileManager::Get().FileExists(*PendingScreenshotPath))
        {
            bVisualCapturePending = false;
            UE_LOG(LogTemp, Display, TEXT("GENESIS_VISUAL_PROOF capture_complete stage=%d tick=%llu path=%s"), VisualProofStage, (unsigned long long)VisualLastTick, *PendingScreenshotPath);
            if (VisualProofStage == 3) { ++VisualHoldFrames; if (VisualHoldFrames < 30) return; }
            ++VisualProofStage;
        }
        else return;
    }
    static const uint64 Targets[] = {0, 500, 1000, 1000, 1500};
    static const TCHAR* Names[] = {TEXT("01_tick0000_initial"), TEXT("02_tick0500_half_metre"), TEXT("03_tick1000_one_metre"), TEXT("04_tick1000_paused"), TEXT("05_tick1500_resumed")};
    if (VisualProofStage >= 5)
    {
        UE_LOG(LogTemp, Display, TEXT("GENESIS_VISUAL_PROOF complete"));
        bAuthoritativeVisualProof = false;
        FGenericPlatformMisc::RequestExit(false);
        return;
    }
    if (VisualProofStage == 3 && VisualLastTick == 1000)
    {
        if (VisualHoldFrames < 30) return;
    }
    if (!AdvanceHostToTick(Targets[VisualProofStage])) { UE_LOG(LogTemp, Error, TEXT("GENESIS_VISUAL_PROOF advancement failed stage=%d"), VisualProofStage); bAuthoritativeVisualProof = false; return; }
    const FString Directory = TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A_R2/Screenshots");
    IFileManager::Get().MakeDirectory(*Directory, true);
    PendingScreenshotPath = FPaths::Combine(Directory, FString(Names[VisualProofStage]) + TEXT(".png"));
    const float ActualCm = VisualHost.IsValid() ? VisualHost->GetActualProxyLocation().X : 0.f;
    const FString Row = FString::Printf(TEXT("r2, %s, %llu, host, %llu, %.9f, %.6f, %.6f, %.6f, %s, requested\n"), Names[VisualProofStage], (unsigned long long)GFrameCounter, (unsigned long long)VisualLastTick, VisualLastTick * 0.001, ActualCm, VisualLastTick * 0.1, ActualCm - VisualLastTick * 0.1, *PendingScreenshotPath);
    FFileHelper::SaveStringToFile(Row, *VisualTracePath, FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
    FScreenshotRequest::RequestScreenshot(PendingScreenshotPath, false, false, false, FIntRect(), false);
    bVisualCapturePending = true;
    UE_LOG(LogTemp, Display, TEXT("GENESIS_VISUAL_PROOF capture_requested stage=%d tick=%llu path=%s"), VisualProofStage, (unsigned long long)VisualLastTick, *PendingScreenshotPath);
}

void AGenesisBenchmarkGameMode::ApplyRuntimeScreenPercentage()
{
    IConsoleVariable* ScreenPercentageCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
    if (!ScreenPercentageCVar)
    {
        UE_LOG(LogTemp, Error, TEXT("GN001 scaling correction: r.ScreenPercentage CVar unavailable"));
        return;
    }

    ScreenPercentageCVar->Set(RequestedScreenPercentage, ECVF_SetByCode);
    bScreenPercentageApplied = true;
    const float EffectiveFraction = FLegacyScreenPercentageDriver::GetCVarResolutionFraction();
    UE_LOG(LogTemp, Display, TEXT("GN001 scaling correction: requested=%.2f effective_fraction=%.4f cvar=%.2f source=project_code"),
        RequestedScreenPercentage, EffectiveFraction, ScreenPercentageCVar->GetFloat());
}

void AGenesisBenchmarkGameMode::EmitDevelopmentTelemetry()
{
    UWorld* World = GetWorld();
    APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
    UGameViewportClient* ViewportClient = LocalPlayer ? LocalPlayer->ViewportClient : nullptr;
    FIntPoint OutputSize(0, 0);
    if (ViewportClient && ViewportClient->Viewport)
    {
        OutputSize = ViewportClient->Viewport->GetSizeXY();
    }

    const float EffectiveFraction = FLegacyScreenPercentageDriver::GetCVarResolutionFraction();
    const FIntPoint InternalSize(
        FMath::Max(1, FMath::RoundToInt(OutputSize.X * EffectiveFraction)),
        FMath::Max(1, FMath::RoundToInt(OutputSize.Y * EffectiveFraction)));
    const FStatUnitData* StatUnit = ViewportClient ? ViewportClient->GetStatUnitData() : nullptr;
    const int32 DrawCalls = GNumDrawCallsRHI[0];
    const int32 Primitives = GNumPrimitivesDrawnRHI[0];
    FTextureMemoryStats TextureMemory;
    RHIGetTextureMemoryStats(TextureMemory);

    int32 StaticMeshes = 0;
    int32 InstancedMeshes = 0;
    int32 CollisionComponents = 0;
    if (World)
    {
        for (TActorIterator<AActor> It(World); It; ++It)
        {
            TArray<UActorComponent*> Components;
            It->GetComponents(Components);
            for (UActorComponent* Component : Components)
            {
                if (UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Component))
                {
                    ++StaticMeshes;
                    if (Cast<UInstancedStaticMeshComponent>(Mesh))
                    {
                        ++InstancedMeshes;
                    }
                    if (Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision)
                    {
                        ++CollisionComponents;
                    }
                }
            }
        }
    }

    UE_LOG(LogTemp, Display, TEXT("GN001 telemetry: output=%dx%d internal=%dx%d screen_percentage=%.2f fraction=%.4f draw_calls=%d visible_primitives=%d triangles=NOT_AVAILABLE gpu_memory_bytes=NOT_AVAILABLE_INTEGRATED_RHI texture_memory_bytes=%llu static_mesh_components=%d instanced_mesh_components=%d collision_mesh_components=%d"),
        OutputSize.X, OutputSize.Y, InternalSize.X, InternalSize.Y, EffectiveFraction * 100.f, EffectiveFraction, DrawCalls, Primitives,
        TextureMemory.NonStreamingMemorySize + TextureMemory.StreamingMemorySize, StaticMeshes, InstancedMeshes, CollisionComponents);
    if (StatUnit)
    {
        UE_LOG(LogTemp, Display, TEXT("GN001 telemetry timing: frame_ms=%.3f game_ms=%.3f render_ms=%.3f render_critical_ms=%.3f rhi_ms=%.3f gpu_ms=%.3f gpu_usage=%.3f"),
            StatUnit->RawFrameTime, StatUnit->RawGameThreadTime, StatUnit->RawRenderThreadTime, StatUnit->RawRenderThreadTimeCriticalPath, StatUnit->RawRHITTime, StatUnit->RawGPUFrameTime[0], StatUnit->RawGPUUsageFraction[0]);
    }
    else
    {
        UE_LOG(LogTemp, Display, TEXT("GN001 telemetry timing: stat_unit_unavailable"));
    }
    if (GEngine && World && FMath::IsNearlyEqual(DevelopmentTelemetrySeconds, 1.f, 0.6f))
    {
        GEngine->Exec(World, TEXT("stat dumpframe -ms=0.5 -root=empty -depth=maxint"));
        UE_LOG(LogTemp, Display, TEXT("GN001 telemetry: requested stat dumpframe for supported hierarchical pass output"));
    }
}

void AGenesisBenchmarkGameMode::LogRuntimeState()
{
    UWorld* World = GetWorld();
    APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    UCameraComponent* Camera = Pawn ? Pawn->FindComponentByClass<UCameraComponent>() : nullptr;
    FVector2D ViewportSize(0.f, 0.f);
    if (PC && PC->GetLocalPlayer() && PC->GetLocalPlayer()->ViewportClient && PC->GetLocalPlayer()->ViewportClient->Viewport)
    {
        const FIntPoint Size = PC->GetLocalPlayer()->ViewportClient->Viewport->GetSizeXY();
        ViewportSize = FVector2D(Size.X, Size.Y);
    }

    UE_LOG(LogTemp, Display, TEXT("GN001 runtime state: map=%s game_mode=%s controller=%s pawn=%s view_target=%s"),
        World ? *World->GetMapName() : TEXT("<null>"),
        *GetNameSafe(World ? World->GetAuthGameMode() : nullptr),
        *GetNameSafe(PC),
        *GetNameSafe(Pawn),
        *GetNameSafe(PC ? PC->GetViewTarget() : nullptr));

    if (Camera)
    {
        UE_LOG(LogTemp, Display, TEXT("GN001 camera state: world_location=%s world_rotation=%s fov=%.2f near_clip=%.2f visible=%s viewport=%.0fx%.0f"),
            *Camera->GetComponentLocation().ToString(),
            *Camera->GetComponentRotation().ToString(),
            Camera->FieldOfView,
            Camera->OrthoNearClipPlane,
            Camera->IsVisible() ? TEXT("true") : TEXT("false"),
            ViewportSize.X,
            ViewportSize.Y);
        UE_LOG(LogTemp, Display, TEXT("GN001 shader readiness: pipeline_precompiling=%s remaining=%u"),
            FShaderPipelineCache::IsPrecompiling() ? TEXT("true") : TEXT("false"),
            FShaderPipelineCache::NumPrecompilesRemaining());
    }
    else
    {
        UE_LOG(LogTemp, Error, TEXT("GN001 camera state: no camera component found on possessed pawn"));
    }
}

void AGenesisBenchmarkGameMode::RequestCapture(const FString& Name, bool bShowUI)
{
    const FString Directory = FParse::Param(FCommandLine::Get(), TEXT("GENESIS_R3A_CAPTURE"))
        ? TEXT("G:/GENESIS/EVIDENCE/CORE003E_2_B2_R3A/Screenshots")
        : bR6CArtCapture
        ? TEXT("G:/GENESIS/EVIDENCE/GN001_R6C/screenshots")
        : bR6BArtCapture
        ? TEXT("G:/GENESIS/EVIDENCE/GN001_R6B/art_candidates")
        : bR6BCapture
        ? TEXT("G:/GENESIS/EVIDENCE/GN001_R6B/screenshots")
        : TEXT("G:/GENESIS/EVIDENCE/GN001_R6A/screenshots");
    IFileManager::Get().MakeDirectory(*Directory, true);
    PendingScreenshotPath = FPaths::Combine(Directory, Name + TEXT(".png"));
    UE_LOG(LogTemp, Display, TEXT("GN001 screenshot requested: path=%s ui=%s frame=%llu"), *PendingScreenshotPath, bShowUI ? TEXT("true") : TEXT("false"), GFrameCounter);
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &AGenesisBenchmarkGameMode::CaptureViewportPng, Name, bShowUI));
    }
}

void AGenesisBenchmarkGameMode::CaptureViewportPng(FString Name, bool bShowUI)
{
    FScreenshotRequest::RequestScreenshot(PendingScreenshotPath, bShowUI, false, false, FIntRect(), false);
    UE_LOG(LogTemp, Display, TEXT("GN001 screenshot delegated to UE capture path: path=%s frame=%llu ui=%s"),
        *PendingScreenshotPath, GFrameCounter, bShowUI ? TEXT("true") : TEXT("false"));
    // Retain the path until Tick observes the completed file. Clearing here
    // races the engine screenshot writer and loses the completion identity.
}

void AGenesisBenchmarkGameMode::RunCaptureStep()
{
    UWorld* World = GetWorld();
    APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    AGenesisBenchmarkCharacter* Character = PC ? Cast<AGenesisBenchmarkCharacter>(PC->GetPawn()) : nullptr;
    if (!Character || !PC)
    {
        UE_LOG(LogTemp, Error, TEXT("GN001 capture blocked: camera pawn or controller unavailable"));
        return;
    }

    AGenesisBenchmarkStreet* Street = nullptr;
    if (World)
    {
        for (TActorIterator<AGenesisBenchmarkStreet> It(World); It; ++It)
        {
            Street = *It;
            break;
        }
    }
    if (bR6CArtCapture)
    {
        Character->SetActorLocation(FVector(0.f, 0.f, 200.f));
        Character->SetActorRotation(FRotator::ZeroRotator);
        PC->SetControlRotation(FRotator::ZeroRotator);
        PC->SetViewTarget(Character);
        FString Ablation;
        FParse::Value(FCommandLine::Get(), TEXT("GN001Ablation="), Ablation);
        FString Profile;
        FParse::Value(FCommandLine::Get(), TEXT("GN001Profile="), Profile);
        FString View;
        FParse::Value(FCommandLine::Get(), TEXT("GN001R6CView="), View);
        FVector ViewLocation(0.f, 0.f, 200.f);
        FRotator ViewRotation = FRotator::ZeroRotator;
        if (View.Equals(TEXT("Concrete"), ESearchCase::IgnoreCase)) { ViewLocation = FVector(250.f, 0.f, 220.f); }
        else if (View.Equals(TEXT("Steel"), ESearchCase::IgnoreCase)) { ViewLocation = FVector(0.f, -650.f, 300.f); }
        else if (View.Equals(TEXT("Wood"), ESearchCase::IgnoreCase)) { ViewLocation = FVector(-1200.f, 280.f, 250.f); }
        else if (View.Equals(TEXT("Stone"), ESearchCase::IgnoreCase)) { ViewLocation = FVector(300.f, 0.f, 300.f); }
        else if (View.Equals(TEXT("Glass"), ESearchCase::IgnoreCase)) { ViewLocation = FVector(200.f, 650.f, 300.f); }
        else if (View.Equals(TEXT("Vegetation"), ESearchCase::IgnoreCase)) { ViewLocation = FVector(-1400.f, -500.f, 500.f); }
        else if (View.Equals(TEXT("WideCity"), ESearchCase::IgnoreCase)) { ViewLocation = FVector(0.f, 0.f, 200.f); }
        else if (View.Equals(TEXT("Architecture"), ESearchCase::IgnoreCase)) { ViewLocation = FVector(700.f, -1000.f, 350.f); ViewRotation = FRotator(0.f, 73.f, 0.f); }
        else if (View.Equals(TEXT("Machinery"), ESearchCase::IgnoreCase)) { ViewLocation = FVector(-500.f, -250.f, 260.f); ViewRotation = FRotator(0.f, 20.f, 0.f); }
        Character->SetActorLocation(ViewLocation);
        Character->SetActorRotation(ViewRotation);
        PC->SetControlRotation(ViewRotation);
        PC->SetViewTarget(Character);
        const FString Label = !View.IsEmpty() ? View : (!Ablation.IsEmpty() ? Ablation : (!Profile.IsEmpty() ? Profile : TEXT("AB13")));
        RequestCapture(FString::Printf(TEXT("R6C_%s_Static"), *Label), true);
        bCaptureSequence = false;
        return;
    }

    if (bR6BArtCapture)
    {
        Character->SetActorLocation(FVector(0.f, 0.f, 200.f));
        Character->SetActorRotation(FRotator::ZeroRotator);
        PC->SetControlRotation(FRotator::ZeroRotator);
        PC->SetViewTarget(Character);
        if (Street)
        {
            Street->SetR6BState(0);
        }
        FString Candidate;
        FParse::Value(FCommandLine::Get(), TEXT("GN001Candidate="), Candidate);
        RequestCapture(FString::Printf(TEXT("%s_Static"), Candidate.IsEmpty() ? TEXT("A0") : *Candidate), true);
        bCaptureSequence = false;
        return;
    }

    if (bR6BCapture)
    {
        static const TCHAR* Names[] = {
            TEXT("M01_Static"), TEXT("M02_CameraTranslation"), TEXT("M03_CameraRotation"),
            TEXT("M04_Approach"), TEXT("M05_Away"), TEXT("M06_ObjectTranslation"),
            TEXT("M07_ObjectRotation"), TEXT("M08_Simultaneous"), TEXT("M09_Gear"),
            TEXT("M10_DynamicLight"), TEXT("M11_NearFar"), TEXT("M12_Extended")
        };
        if (CaptureStep >= UE_ARRAY_COUNT(Names))
        {
            UE_LOG(LogTemp, Display, TEXT("GN001 R6B motion capture sequence complete"));
            bCaptureSequence = false;
            return;
        }

        const int32 State = CaptureStep;
        const FVector Locations[] = {
            FVector(0.f, 0.f, 200.f), FVector(300.f, 0.f, 220.f), FVector(0.f, 0.f, 200.f),
            FVector(250.f, -150.f, 220.f), FVector(1700.f, 500.f, 500.f), FVector(0.f, 0.f, 200.f),
            FVector(0.f, 0.f, 200.f), FVector(300.f, -250.f, 260.f), FVector(-500.f, -250.f, 260.f),
            FVector(0.f, 0.f, 200.f), FVector(1600.f, 500.f, 450.f), FVector(0.f, 0.f, 200.f)
        };
        const FRotator Rotations[] = {
            FRotator(0.f, 0.f, 0.f), FRotator(0.f, 0.f, 0.f), FRotator(0.f, 32.f, 0.f),
            FRotator(0.f, 0.f, 0.f), FRotator(0.f, 180.f, 0.f), FRotator(0.f, 0.f, 0.f),
            FRotator(0.f, 0.f, 0.f), FRotator(0.f, 42.f, 0.f), FRotator(0.f, 20.f, 0.f),
            FRotator(0.f, 0.f, 0.f), FRotator(0.f, 180.f, 0.f), FRotator(0.f, 0.f, 0.f)
        };
        Character->SetActorLocation(Locations[State]);
        Character->SetActorRotation(Rotations[State]);
        PC->SetControlRotation(Rotations[State]);
        PC->SetViewTarget(Character);
        if (Street)
        {
            Street->SetR6BState(State);
        }
        RequestCapture(FString::Printf(TEXT("R6B_%s"), Names[State]), true);
        ++CaptureStep;
        return;
    }

    FVector Location = FVector::ZeroVector;
    FRotator Rotation = FRotator::ZeroRotator;
    FString Name;
    if (bUnlitCapture)
    {
        if (CaptureStep > 0)
        {
            UE_LOG(LogTemp, Display, TEXT("GN001 capture sequence complete"));
            bCaptureSequence = false;
            return;
        }
        Name = TEXT("S01_Diagnostic_Unlit");
        Location = FVector(0.f, 0.f, 200.f);
        Rotation = FRotator::ZeroRotator;
    }
    else
    {
        switch (CaptureStep)
        {
        case 0: Name = TEXT("S02_Diagnostic_Illuminated"); Location = FVector(0.f, 0.f, 200.f); Rotation = FRotator::ZeroRotator; break;
        case 1: Name = TEXT("S03_Moving_Object"); Location = FVector(-800.f, -500.f, 300.f); Rotation = FRotator(0.f, 32.f, 0.f); break;
        case 2: Name = TEXT("S04_Ruined_City_Front"); Location = FVector(0.f, 0.f, 200.f); Rotation = FRotator::ZeroRotator; break;
        case 3: Name = TEXT("S05_Ruined_City_Alternate"); Location = FVector(700.f, -1000.f, 350.f); Rotation = FRotator(0.f, 73.f, 0.f); break;
        case 4: Name = TEXT("S06_Ruined_City_High"); Location = FVector(1700.f, 1300.f, 700.f); Rotation = FRotator(0.f, -137.f, 0.f); break;
        case 5: Name = TEXT("S07_HUD_Active_Viewport"); Location = FVector(0.f, 0.f, 200.f); Rotation = FRotator::ZeroRotator; break;
        default:
            UE_LOG(LogTemp, Display, TEXT("GN001 capture sequence complete"));
            bCaptureSequence = false;
            return;
        }
    }

    Character->SetActorLocation(Location);
    Character->SetActorRotation(Rotation);
    PC->SetControlRotation(Rotation);
    PC->SetViewTarget(Character);
    RequestCapture(Name, true);
    ++CaptureStep;
    if (bSingleCapture)
    {
        bCaptureSequence = false;
    }
}

void AGenesisBenchmarkGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (VisualEndFrameHandle.IsValid())
    {
        FCoreDelegates::OnEndFrame.Remove(VisualEndFrameHandle);
        VisualEndFrameHandle.Reset();
    }
#if WITH_DEV_AUTOMATION_TESTS
    if (bRealRhiVisualProof)
    {
        AGenesisSimulationHost::AutomationAdvanceObserver = nullptr;
    }
#endif
    Super::EndPlay(EndPlayReason);
}

void AGenesisBenchmarkGameMode::HandleVisualEndFrame()
{
    if (bR3BPerformance) SampleR3BFrame();
    if (bVisualControllerStarted && RealRhiAdapter)
    {
        RealRhiAdapter->ObserveEndFrame();
    }
}

void AGenesisBenchmarkGameMode::SampleR3BFrame()
{
    if (!GDynamicRHI || GUsingNullRHI || !VisualHost.IsValid() || !RealRhiAdapter ||
        !GEngine || !GEngine->GameViewport || !GEngine->GameViewport->Viewport || GFrameCounter == R3BLastFrame)
        return;
    const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
    if (Size.X <= 0 || Size.Y <= 0) return;
    const double Now = FPlatformTime::Seconds();
    const double Previous = R3BLastEndFrame;
    R3BLastEndFrame = Now;
    R3BLastFrame = GFrameCounter;
    if (!bVisualControllerStarted && bR3BRendererReady) ++R3BWarmupFrames;
    if (!bVisualControllerStarted || bVisualSessionFinished || Previous <= 0.) return;

    const uint64 Dispatches = RealRhiAdapter->GetDispatchCount();
    const uint32 GpuCycles = RHIGetGPUFrameCycles();
    const FString Gpu = GpuCycles ? FString::SanitizeFloat(FPlatformTime::ToMilliseconds(GpuCycles), 6) : TEXT("UNAVAILABLE");
    const FString Game = GGameThreadTime ? FString::SanitizeFloat(FPlatformTime::ToMilliseconds(GGameThreadTime), 6) : TEXT("UNAVAILABLE");
    const FString Render = GRenderThreadTime ? FString::SanitizeFloat(FPlatformTime::ToMilliseconds(GRenderThreadTime), 6) : TEXT("UNAVAILABLE");
    FString Scheduler = TEXT("UNAVAILABLE");
#if WITH_DEV_AUTOMATION_TESTS
    const double SchedulerSeconds = VisualHost->AutomationSchedulerSeconds;
    Scheduler = FString::SanitizeFloat((SchedulerSeconds - R3BLastSchedulerSeconds) * 1000., 6);
    R3BLastSchedulerSeconds = SchedulerSeconds;
#endif
    FTextureMemoryStats TextureMemory;
    RHIGetTextureMemoryStats(TextureMemory);
    const uint64 TextureBytes = TextureMemory.StreamingMemorySize + TextureMemory.NonStreamingMemorySize;
    R3BFrameCsv += FString::Printf(TEXT("%llu,%d,%d,%d,%llu,%.9f,%s,%s,%s,%s,%llu,%llu,%llu\n"),
        GFrameCounter, Size.X, Size.Y, int32(VisualController->GetState()), VisualHost->GetAuthoritativeTick(),
        (Now - Previous) * 1000., *Game, *Render, *Gpu, *Scheduler, Dispatches - R3BLastDispatch,
        uint64(FPlatformMemory::GetStats().UsedPhysical), TextureBytes);
    R3BLastDispatch = Dispatches;
    ++R3BFrameSamples;
}

void AGenesisBenchmarkGameMode::TickRealRhiWarmup()
{
    if (bVisualSessionFinished)
    {
        return;
    }
    uint64 TotalBytes = 0;
    uint64 FreeBytes = 0;
    FPlatformMisc::GetDiskTotalAndFreeSpace(TEXT("C:/"), TotalBytes, FreeBytes);
    constexpr uint64 StorageFloor = 15ull * 1024ull * 1024ull * 1024ull;
    if (FreeBytes > 0 && FreeBytes < StorageFloor)
    {
        RealRhiFailureOverride = TEXT("StorageFloor");
        UE_LOG(LogTemp, Error, TEXT("GENESIS_R4B C: free %llu bytes is below the 15 GiB floor"), (unsigned long long)FreeBytes);
        WriteRealRhiHardwareInventory();
        FinishRealRhiSession();
        return;
    }
    if (GDynamicRHI && GUsingNullRHI)
    {
        RealRhiFailureOverride = TEXT("NullRHIRejected");
        WriteRealRhiHardwareInventory();
        FinishRealRhiSession();
        return;
    }
    const bool bManagerCompiling = GShaderCompilingManager && GShaderCompilingManager->IsCompiling();
    const int32 ShaderJobs = GShaderCompilingManager ? GShaderCompilingManager->GetNumRemainingJobs() : 0;
    const bool bPipeline = FShaderPipelineCache::IsPrecompiling() || FShaderPipelineCache::NumPrecompilesRemaining() > 0;
    const bool bShadersIdle = GDynamicRHI && !bManagerCompiling && ShaderJobs == 0 && !bPipeline;
    FIntPoint ViewportSize(0, 0);
    if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
    {
        ViewportSize = GEngine->GameViewport->Viewport->GetSizeXY();
    }
    if (!bShadersIdle || ViewportSize.X <= 0 || ViewportSize.Y <= 0)
    {
        RealRhiIdleFrames = 0;
        R3BWarmupFrames = 0;
        bR3BRendererReady = false;
    }
    else
    {
        ++RealRhiIdleFrames;
        bR3BRendererReady = true;
    }
    const double Now = FPlatformTime::Seconds();
    if (Now - VisualLastWarmupLogSeconds >= 5.0 || ShaderJobs != LastLoggedShaderJobs)
    {
        VisualLastWarmupLogSeconds = Now;
        LastLoggedShaderJobs = ShaderJobs;
        uint64 GTotal = 0;
        uint64 GFree = 0;
        FPlatformMisc::GetDiskTotalAndFreeSpace(TEXT("G:/"), GTotal, GFree);
        const FString Line = FString::Printf(TEXT("%s,%d,%d,%d,%u,%d,%llu,%llu\n"),
            *FDateTime::UtcNow().ToIso8601(), ShaderJobs, bManagerCompiling ? 1 : 0, bPipeline ? 1 : 0,
            FShaderPipelineCache::NumPrecompilesRemaining(), RealRhiIdleFrames,
            (unsigned long long)FreeBytes, (unsigned long long)GFree);
        const FString Path = VisualSessionDirectory / TEXT("shader_compile_log.csv");
        if (!IFileManager::Get().FileExists(*Path))
        {
            FFileHelper::SaveStringToFile(TEXT("timestamp_utc,shader_jobs,manager_compiling,pipeline_precompiling,pipeline_remaining,idle_frames,c_free_bytes,g_free_bytes\n"), *Path);
        }
        FFileHelper::SaveStringToFile(Line, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
        UE_LOG(LogTemp, Display, TEXT("GENESIS_R4B warmup shaders_idle=%s jobs=%d pipeline_remaining=%u idle_frames=%d viewport=%dx%d c_free=%llu"),
            bShadersIdle ? TEXT("true") : TEXT("false"), ShaderJobs, FShaderPipelineCache::NumPrecompilesRemaining(),
            RealRhiIdleFrames, ViewportSize.X, ViewportSize.Y, (unsigned long long)FreeBytes);
    }
    if (bR3BPerformance ? R3BWarmupFrames >= 120 : RealRhiIdleFrames >= 30)
    {
        if (!VisualController->Start(VisualHost.Get()))
        {
            RealRhiFailureOverride = VisualController->GetFailureReason();
            WriteRealRhiHardwareInventory();
            FinishRealRhiSession();
            return;
        }
        bVisualControllerStarted = true;
        if (RealRhiAdapter)
        {
            RealRhiAdapter->ArmObservation(VisualController->GetSessionId());
        }
        WriteRealRhiHardwareInventory();
        UE_LOG(LogTemp, Display, TEXT("GENESIS_R4B controller started session=%llu"), (unsigned long long)VisualController->GetSessionId());
        return;
    }
    if (Now - VisualWarmupStartSeconds > 1200.0)
    {
        RealRhiFailureOverride = TEXT("RendererNotReady");
        WriteRealRhiHardwareInventory();
        FinishRealRhiSession();
    }
}

void AGenesisBenchmarkGameMode::WriteRealRhiHardwareInventory()
{
    if (VisualSessionDirectory.IsEmpty())
    {
        return;
    }
    const TCHAR* FeatureLevel = TEXT("unknown");
    switch (GMaxRHIFeatureLevel)
    {
    case ERHIFeatureLevel::ES3_1: FeatureLevel = TEXT("ES3_1"); break;
    case ERHIFeatureLevel::SM5: FeatureLevel = TEXT("SM5"); break;
    case ERHIFeatureLevel::SM6: FeatureLevel = TEXT("SM6"); break;
    default: break;
    }
    FIntPoint ViewportSize(0, 0);
    if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
    {
        ViewportSize = GEngine->GameViewport->Viewport->GetSizeXY();
    }
    FTextureMemoryStats Memory;
    if (GDynamicRHI)
    {
        GDynamicRHI->RHIGetTextureMemoryStats(Memory);
    }
    uint64 CTotal = 0, CFree = 0, GTotal = 0, GFree = 0;
    FPlatformMisc::GetDiskTotalAndFreeSpace(TEXT("C:/"), CTotal, CFree);
    FPlatformMisc::GetDiskTotalAndFreeSpace(TEXT("G:/"), GTotal, GFree);
    const FString Body = FString::Printf(TEXT(
        "gpu_adapter=%s\n"
        "gpu_driver_internal=%s\n"
        "gpu_driver_user=%s\n"
        "gpu_driver_date=%s\n"
        "gpu_vendor_id=%u\n"
        "gpu_device_id=%u\n"
        "rhi_name=%s\n"
        "feature_level=%s\n"
        "null_rhi=%s\n"
        "viewport_width=%d\n"
        "viewport_height=%d\n"
        "dedicated_video_memory_bytes=%lld\n"
        "dedicated_system_memory_bytes=%lld\n"
        "shared_system_memory_bytes=%lld\n"
        "total_graphics_memory_bytes=%lld\n"
        "integrated_gpu=%s\n"
        "c_free_bytes=%llu\n"
        "g_free_bytes=%llu\n"
        "session_directory=%s\n"
        "capture_mechanism=UGameViewportClient::ProcessScreenShots viewport readback via OnScreenshotCaptured\n"
        "laboratory_camera_actor_cm=75,-350,90\n"
        "laboratory_camera_rotation_pitch_yaw_roll=-20,90,0\n"
        "laboratory_exposure=manual_bias_1\n"
        "laboratory_movement=disabled\n"
        "world_to_unreal_cm_per_m=100\n"),
        *GRHIAdapterName, *GRHIAdapterInternalDriverVersion, *GRHIAdapterUserDriverVersion, *GRHIAdapterDriverDate,
        GRHIVendorId, GRHIDeviceId, GDynamicRHI ? GDynamicRHI->GetName() : TEXT("unavailable"), FeatureLevel,
        GUsingNullRHI ? TEXT("true") : TEXT("false"), ViewportSize.X, ViewportSize.Y,
        (long long)Memory.DedicatedVideoMemory, (long long)Memory.DedicatedSystemMemory,
        (long long)Memory.SharedSystemMemory, (long long)Memory.TotalGraphicsMemory,
        GRHIDeviceIsIntegrated ? TEXT("true") : TEXT("false"),
        (unsigned long long)CFree, (unsigned long long)GFree, *VisualSessionDirectory);
    FFileHelper::SaveStringToFile(Body, *(VisualSessionDirectory / TEXT("HARDWARE_INVENTORY.txt")));
    if (bR3BPerformance)
    {
        FString Inventory = FString::Printf(TEXT("cpu=%s\nram_bytes=%llu\nengine=%s\nfixed_frame_rate=%d\nsmooth_frame_rate=%d\nshader_idle_warmup_endframes=%d\n"),
            *FPlatformMisc::GetCPUBrand(), uint64(FPlatformMemory::GetConstants().TotalPhysical),
            *FEngineVersion::Current().ToString(), GEngine->bUseFixedFrameRate, GEngine->bSmoothFrameRate, R3BWarmupFrames);
        for (const TCHAR* Name : {TEXT("t.MaxFPS"), TEXT("r.VSync"), TEXT("rhi.SyncInterval"), TEXT("r.ScreenPercentage"),
            TEXT("r.DynamicRes.OperationMode"), TEXT("r.DynamicGlobalIlluminationMethod"), TEXT("r.ReflectionMethod"),
            TEXT("r.Nanite"), TEXT("r.AntiAliasingMethod"), TEXT("sg.ShadowQuality"), TEXT("sg.PostProcessQuality"),
            TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"), TEXT("sg.ViewDistanceQuality")})
        {
            const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
            Inventory += FString::Printf(TEXT("%s=%s\n"), Name, Var ? *Var->GetString() : TEXT("UNAVAILABLE"));
        }
        FFileHelper::SaveStringToFile(Inventory, *(VisualSessionDirectory / TEXT("RENDER_SETTINGS.txt")));
    }
}

void AGenesisBenchmarkGameMode::FinishRealRhiSession()
{
    if (bVisualSessionFinished)
    {
        return;
    }
    bVisualSessionFinished = true;
    if (bR3BPerformance && !VisualSessionDirectory.IsEmpty())
    {
        if (!FFileHelper::SaveStringToFile(R3BFrameCsv, *(VisualSessionDirectory / TEXT("PERFORMANCE_RAW.csv"))) ||
            (VisualController && VisualController->IsComplete() && R3BFrameSamples < 300))
            RealRhiFailureOverride = TEXT("PerformanceEvidenceIncomplete");
    }
    const bool bComplete = VisualController && VisualController->IsComplete() && RealRhiFailureOverride.IsEmpty();
    const FString Reason = !RealRhiFailureOverride.IsEmpty() ? RealRhiFailureOverride : (VisualController ? VisualController->GetFailureReason() : TEXT("NoController"));
    const FString Body = FString::Printf(TEXT("result=%s\nfailure_reason=%s\npaused_frames=%d\ndispatches=%llu\npublications=%llu\nsession_directory=%s\n"),
        bComplete ? TEXT("COMPLETE") : TEXT("FAILED"),
        *Reason,
        RealRhiAdapter ? RealRhiAdapter->GetPausedFrameCount() : 0,
        (unsigned long long)(RealRhiAdapter ? RealRhiAdapter->GetDispatchCount() : 0),
        (unsigned long long)(RealRhiAdapter ? RealRhiAdapter->GetPublicationCount() : 0),
        *VisualSessionDirectory);
    if (!VisualSessionDirectory.IsEmpty())
    {
        FFileHelper::SaveStringToFile(Body, *(VisualSessionDirectory / TEXT("SESSION_RESULT.txt")));
    }
    if (VisualEndFrameHandle.IsValid())
    {
        FCoreDelegates::OnEndFrame.Remove(VisualEndFrameHandle);
        VisualEndFrameHandle.Reset();
    }
#if WITH_DEV_AUTOMATION_TESTS
    AGenesisSimulationHost::AutomationAdvanceObserver = nullptr;
#endif
    UE_LOG(LogTemp, Display, TEXT("GENESIS_R4B session finished result=%s reason=%s"), bComplete ? TEXT("COMPLETE") : TEXT("FAILED"), *Reason);
    FPlatformMisc::RequestExit(false);
}
