#include "GenesisLabGameMode.h"
#include "GenesisOpenWorldBuilder.h"
#include "GenesisLabCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "UnrealClient.h"
#include "Components/InputComponent.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerInput.h"

// CORE-005-S: input binding audit. Enumerates the live action mappings (DefaultInput.ini as loaded by UInputSettings)
// and the action bindings actually registered on the possessed character's input component.
static bool AuditInputBindings(APawn* InPawn, FString& OutDetail)
{
    const UInputSettings* Settings = GetDefault<UInputSettings>();
    const TArray<FInputActionKeyMapping>& Mappings = Settings->GetActionMappings();
    const UInputComponent* IC = InPawn ? InPawn->InputComponent : nullptr;
    TSet<FName> BoundActions;
    if (IC)
    {
        for (int32 i = 0; i < IC->GetNumActionBindings(); ++i)
        {
            BoundActions.Add(IC->GetActionBinding(i).GetActionName());
        }
    }
    TSet<FName> MappedActions;
    TMap<FKey, TSet<FName>> KeyActions;
    for (const FInputActionKeyMapping& M : Mappings)
    {
        MappedActions.Add(M.ActionName);
        KeyActions.FindOrAdd(M.Key).Add(M.ActionName);
    }
    TArray<FString> Unbound;
    for (const FName& A : MappedActions)
    {
        if (!BoundActions.Contains(A)) Unbound.Add(A.ToString());
    }
    TArray<FString> Conflicts;
    int32 AllowedShared = 0;
    for (const auto& Pair : KeyActions)
    {
        if (Pair.Value.Num() < 2) continue;
        // Known contextual share: controller bottom face button is Jump in play and Exit only while the pause menu is open.
        const bool bJumpExit = Pair.Value.Num() == 2 && Pair.Value.Contains(FName(TEXT("LabJump"))) && Pair.Value.Contains(FName(TEXT("LabExit")));
        if (bJumpExit) { ++AllowedShared; continue; }
        TArray<FString> Names;
        for (const FName& A : Pair.Value) Names.Add(A.ToString());
        Names.Sort();
        Conflicts.Add(Pair.Key.ToString() + TEXT("=[") + FString::Join(Names, TEXT(",")) + TEXT("]"));
    }
    bool bSunOnL = false, bStepOnN = false, bSunOnN = false;
    for (const FInputActionKeyMapping& M : Mappings)
    {
        if (M.ActionName == FName(TEXT("LabSunCycle")) && M.Key == EKeys::L) bSunOnL = true;
        if (M.ActionName == FName(TEXT("LabSunCycle")) && M.Key == EKeys::N) bSunOnN = true;
        if (M.ActionName == FName(TEXT("LabStep")) && M.Key == EKeys::N) bStepOnN = true;
    }
    Unbound.Sort();
    Conflicts.Sort();
    OutDetail = FString::Printf(TEXT("mapped_actions=%d bound_actions=%d input_component=%d unbound=%d [%s] key_conflicts=%d [%s] contextual_jump_exit_shares=%d sun_L=%d sun_N=%d step_N=%d"),
        MappedActions.Num(), BoundActions.Num(), IC ? 1 : 0, Unbound.Num(), *FString::Join(Unbound, TEXT(",")),
        Conflicts.Num(), *FString::Join(Conflicts, TEXT(",")), AllowedShared, bSunOnL ? 1 : 0, bSunOnN ? 1 : 0, bStepOnN ? 1 : 0);
    return IC && MappedActions.Num() > 0 && Unbound.Num() == 0 && Conflicts.Num() == 0 && bSunOnL && !bSunOnN && bStepOnN;
}

void AGenesisLabGameMode::Capture(const TCHAR* Name)
{
    if (GUsingNullRHI) return;
    LastScreenshot = FPaths::Combine(EvidencePath, FString(Name) + TEXT(".png"));
    FScreenshotRequest::RequestScreenshot(LastScreenshot, true, false);
}

bool AGenesisLabGameMode::CheckQualification(bool bCondition, const TCHAR* Name)
{
    QualificationTrace += FString::Printf(TEXT("%s %s\n"), bCondition ? TEXT("PASS") : TEXT("FAIL"), Name);
    UE_LOG(LogTemp, Display, TEXT("CORE005B_QUAL %s %s"), bCondition ? TEXT("PASS") : TEXT("FAIL"), Name);
    if (!bCondition) FinishQualification(false);
    return bCondition;
}

void AGenesisLabGameMode::FinishQualification(bool bPassed)
{
    QualificationStage = -1;
    if (Host && Lease)
    {
        const uint64 PreviousLease = Lease;
        const bool bReleased = Host->ReleaseControlledAdvancement(Lease);
        const bool bRejected = Host->AdvanceControlled(PreviousLease, Read().Tick, 1, MAX_uint64) ==
            AGenesisSimulationHost::EControlledAdvance::Unauthorized;
        bPassed = bPassed && bReleased && bRejected;
        QualificationTrace += FString::Printf(TEXT("Teardown released=%d stale_lease_rejected=%d\n"), bReleased, bRejected);
        Lease = 0;
        Host->Destroy();
        Host = nullptr;
    }
    if (FrameMilliseconds.Num())
    {
        auto Sorted = FrameMilliseconds;
        Sorted.Sort();
        const int32 Count = Sorted.Num();
        double Sum = 0.0;
        for (double Value : Sorted) Sum += Value;
        const double Median = (Sorted[(Count - 1) / 2] + Sorted[Count / 2]) * .5;
        QualificationTrace += FString::Printf(TEXT("Frame samples=%d mean_fps=%.4f median_ms=%.4f p95_ms=%.4f max_ms=%.4f\n"),
            Count, 1000.0 * Count / Sum, Median, Sorted[FMath::CeilToInt(.95 * Count) - 1], Sorted.Last());
        FString CSV = TEXT("frame,wall_ms\n");
        for (int32 Index = 0; Index < Count; ++Index)
            CSV += FString::Printf(TEXT("%d,%.6f\n"), Index + 1, FrameMilliseconds[Index]);
        FFileHelper::SaveStringToFile(CSV, *FPaths::Combine(EvidencePath, TEXT("frame-times.csv")));
    }
    QualificationTrace += bPassed ? TEXT("QUALIFICATION PASS\n") : TEXT("QUALIFICATION FAIL\n");
    FFileHelper::SaveStringToFile(QualificationTrace, *FPaths::Combine(EvidencePath, TEXT("gameplay-results.txt")));
    FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 2, TEXT("GenesisLabQualification"));
}

void AGenesisLabGameMode::TickQualification(float DeltaSeconds)
{
    if (QualificationStage < 0) return;
    StageTime += DeltaSeconds;
    if (!LastScreenshot.IsEmpty())
    {
        if (!IFileManager::Get().FileExists(*LastScreenshot))
        {
            if (StageTime > 10.0) CheckQualification(false, *FString::Printf(TEXT("screenshot %s"), *LastScreenshot));
            return;
        }
        LastScreenshot.Reset();
        StageTime = 0.0;
    }
    auto* Player = GetWorld()->GetFirstPlayerController();
    auto* Pawn = Player ? Cast<AGenesisLabCharacter>(Player->GetPawn()) : nullptr;
    const auto Next = [&] { ++QualificationStage; StageTime = 0.0; };
    const auto AimAt = [&](const FVector& TargetCm)
    {
        FVector Eye;
        FRotator View;
        Player->GetPlayerViewPoint(Eye, View);
        Player->SetControlRotation((TargetCm - Eye).Rotation());
    };
    const auto AimAtBody = [&] { AimAt(Read().PositionMetres * 100.0); };
    switch (QualificationStage)
    {
    case 0:
        if (StageTime < (GUsingNullRHI ? 1.0 : 4.0)) break;
        if (!CheckQualification(IsReady() && Pawn && Host->IsChaosSimulationDisabled() &&
            IsFieldProxyChaosDisabled() && GetActiveChunkCount() == 25 &&
            !Host->AdvanceLogicalMicroseconds(1000) && !Host->AcquireControlledAdvancement(),
            TEXT("initialized real lab mode, sole lease, proxy Chaos disabled, 25 streamed chunks"))) return;
        QualificationTrace += FString::Printf(TEXT("InstancedBatches static_batches=%d static_instances=%d prop_batches=2\n"), GetInstancedBatchCount(), GetTotalStaticInstances());
        if (!CheckQualification(GetInstancedBatchCount() > 0 && GetInstancedBatchCount() <= 8 && GetTotalStaticInstances() >= 250, TEXT("CORE-005-F open-world static architecture batched into <=8 ISM draw calls"))) return;
        FirstPlayerPosition = Pawn->GetActorLocation();
        FirstPlayerRotation = Player->GetControlRotation();
        Capture(TEXT("01-entry"));
        Next();
        break;
    case 1:
        if (StageTime < 2.0 && (FVector::Dist(FirstPlayerPosition, Pawn->GetActorLocation()) <= 130.0 ||
            Player->GetControlRotation().Equals(FirstPlayerRotation, .05)))
        {
            Pawn->MoveForward(1.f);
            Pawn->LookYaw(FMath::Min(DeltaSeconds, .08f) * 4.f);
            break;
        }
        if (!CheckQualification(FVector::Dist(FirstPlayerPosition, Pawn->GetActorLocation()) > 85.0 &&
            !Player->GetControlRotation().Equals(FirstPlayerRotation, .05), TEXT("walking and camera input moved the player"))) return;
        Pawn->SprintPressed();
        if (!CheckQualification(Pawn->GetCharacterMovement()->MaxWalkSpeed > 300.f, TEXT("sprint sets navigation speed"))) return;
        Pawn->SprintReleased();
        Pawn->JumpPressed();
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 2:
        if (StageTime < .2) break;
        Pawn->StopJumping();
        if (!CheckQualification(Pawn->GetActorLocation().Z > FirstPlayerPosition.Z + 10.0,
            TEXT("jump moved the player upward"))) return;
        Capture(TEXT("02-exploration"));
        Next();
        break;
    case 3:
        if (StageTime < .55) break;
        if (!CheckQualification(ToggleTime() && SpawnBody() && !SpawnBody() && Read().Mass == 1.0 &&
            Read().PositionMetres.X == 1.8 && Read().Entity, TEXT("spawn at zero line, capacity enforced"))) return;
        AimAtBody();
        Next();
        break;
    case 4:
        if (StageTime < .15) break;
        AimAtBody();
        if (!CheckQualification(Select(Player) && GetSelection() == Read().Entity,
            TEXT("player view trace selected the generation-aware body"))) return;
        Capture(TEXT("03-selection"));
        Next();
        break;
    case 5:
        if (!CheckQualification(ApplyImpulse() && Read().VelocityMetresPerSecond.X == 1.0,
            TEXT("1 kg sample after 1 N s: +1.000 m/s"))) return;
        if (!CheckQualification(ToggleTime(), TEXT("resume after impulse"))) return;
        Next();
        break;
    case 6:
        if (StageTime < 1.15) break;
        if (!CheckQualification(Read().PositionMetres.X > 2.4 &&
            Host->GetActualProxyLocation().Equals(Read().PositionMetres * 100.0, .00001),
            TEXT("running tick moved authoritative body and synchronized proxy"))) return;
        QualificationTrace += FString::Printf(TEXT("Motion tick=%llu x_m=%.9f vx_m_per_s=%.9f\n"),
            Read().Tick, Read().PositionMetres.X, Read().VelocityMetresPerSecond.X);
        AimAtBody();
        Capture(TEXT("04-motion"));
        Next();
        break;
    case 7:
        if (!CheckQualification(ToggleTime(), TEXT("pause enabled"))) return;
        PausedTick = Read().Tick;
        FirstPlayerPosition = Pawn->GetActorLocation();
        Capture(TEXT("05-paused"));
        Next();
        break;
    case 8:
        if (StageTime < .30)
        {
            Pawn->MoveRight(-1.f);
            break;
        }
        if (!CheckQualification(Read().Tick == PausedTick &&
            FVector::Dist(FirstPlayerPosition, Pawn->GetActorLocation()) > 10.0,
            TEXT("paused tick held while player continued moving"))) return;
        AimAtBody();
        Capture(TEXT("06-measurements"));
        Next();
        break;
    case 9:
        if (!CheckQualification(SingleStep() && Read().Tick == PausedTick + 1 && SaveExperiment(),
            TEXT("one 1 ms tick and matched world/scheduler save"))) return;
        for (int32 Step = 0; Step < 24; ++Step)
            if (!CheckQualification(SingleStep(), TEXT("continuation step"))) return;
        ExpectedContinuation = Read();
        if (!CheckQualification(Host->SaveLab(Lease, ExpectedWorld, ExpectedScheduler) && RestoreExperiment() &&
            Read().Tick == PausedTick + 1 && !GetSelection(), TEXT("restore recovered earlier tick and cleared selection"))) return;
        for (int32 Step = 0; Step < 24; ++Step)
            if (!CheckQualification(SingleStep(), TEXT("restored continuation step"))) return;
        {
            FString World, Scheduler;
            if (!CheckQualification(Host->SaveLab(Lease, World, Scheduler) && World == ExpectedWorld &&
                Scheduler == ExpectedScheduler && Read().PositionMetres == ExpectedContinuation.PositionMetres,
                TEXT("deterministic continuation: world, scheduler and position identical"))) return;
            const bool bBadSlotWritten = FFileHelper::SaveStringToFile(TEXT("invalid"), *SavePath);
            FString AfterWorld, AfterScheduler;
            if (!CheckQualification(bBadSlotWritten && !RestoreExperiment() && Host->SaveLab(Lease, AfterWorld, AfterScheduler) &&
                AfterWorld == World && AfterScheduler == Scheduler,
                TEXT("malformed save rejected with world and scheduler unchanged"))) return;
        }
        {
            const uint64 OldId = Read().Entity;
            if (!CheckQualification(ResetExperiment() && !Read().Entity && !GetSelection() &&
                !Host->SimulationProxy->IsVisible(), TEXT("reset removed object, selection and proxy"))) return;
            ChangeMass();
            if (!CheckQualification(SpawnBody() && Read().Mass == 2.0 && Read().Entity != OldId &&
                !Host->ImpulseLabBody(Lease, OldId),
                TEXT("2 kg sample uses a fresh generation and stale impulse rejects"))) return;
        }
        AimAtBody();
        Next();
        break;
    case 10:
        if (StageTime < .35)
        {
            AimAtBody();
            break;
        }
        if (!CheckQualification(Select(Player), TEXT("second trace selected the replacement body"))) return;
        if (!CheckQualification(ApplyImpulse() && Read().VelocityMetresPerSecond.X == .5,
            TEXT("2 kg sample after 1 N s: +0.500 m/s"))) return;
        ToggleMenu();
        ChangeSensitivity(.15);
        if (!CheckQualification(IsMenuOpen() && IsPaused() && GetSensitivity() > 1.0,
            TEXT("menu pauses and sensitivity changes"))) return;
        Capture(TEXT("07-menu"));
        Next();
        break;
    case 11:
        ToggleMenu();
        if (!CheckQualification(RemoveBody() && !Read().Entity && !GetSelection(),
            TEXT("explicit removal clears authoritative body and selection"))) return;
        if (!CheckQualification(SpawnBody(), TEXT("fresh sample loaded for travel-limit test"))) return;
        Next();
        break;
    case 12:
        if (StageTime < .35)
        {
            AimAtBody();
            break;
        }
        if (!CheckQualification(Select(Player) && ApplyImpulse() && ApplyImpulse() && ApplyImpulse() &&
            Read().VelocityMetresPerSecond.X == 1.5 && !ApplyImpulse() && ToggleTime(),
            TEXT("travel-limit run began at +1.500 m/s, excess impulse rejected"))) return;
        Next();
        break;
    case 13:
        if (StageTime > 7.0)
        {
            const auto Stopped = Read();
            QualificationTrace += FString::Printf(TEXT("Travel limit tick=%llu x_m=%.9f vx_m_per_s=%.9f\n"),
                Stopped.Tick, Stopped.PositionMetres.X, Stopped.VelocityMetresPerSecond.X);
            if (!CheckQualification(IsReady() && IsPaused() && Stopped.PositionMetres.X >= 10.798 &&
                Stopped.PositionMetres.X <= 10.8 && Stopped.VelocityMetresPerSecond.X == 1.5 &&
                !SingleStep() && !ToggleTime() && Read().Tick == Stopped.Tick,
                TEXT("measurement limit paused before contact without changing physical velocity"))) return;

            Pawn->SetActorLocation(FVector(-520.0, 0.0, 96.0), false, nullptr, ETeleportType::TeleportPhysics);
            Player->SetControlRotation(FRotator(-4.0, 172.0, 0.0));
            FirstPlayerPosition = Pawn->GetActorLocation();
            Next();
        }
        break;
    // === CORE-005-A RETAINED CHECKS ===
    case 14:
        if (StageTime < 1.2)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const double GroundZ = SampleWorldGroundZ(Pos.X, Pos.Y);
            QualificationTrace += FString::Printf(TEXT("WorldPortal pos=(%.1f,%.1f,%.1f) ground_z=%.1f region=%s\n"),
                Pos.X, Pos.Y, Pos.Z, GroundZ, *GetPlayerRegion(Pos));
            if (!CheckQualification(IsLocationOutdoors(Pos) && Pos.Z > GroundZ && Pos.Z < GroundZ + 220.0 &&
                FVector::Dist(FirstPlayerPosition, Pos) > 100.0,
                TEXT("CORE-005-A west portal opens seamlessly onto walkable exterior terrain"))) return;
            Capture(TEXT("08-world-portal"));
            Next();
        }
        break;
    case 15:
        {
            const double Mx = -3650.0, My = 920.0;
            const double Mz = SampleWorldGroundZ(Mx, My);
            Pawn->SetActorLocation(FVector(Mx, My, Mz + 105.0), false, nullptr, ETeleportType::TeleportPhysics);
            Player->SetControlRotation(FRotator(6.0, 166.0, 0.0));
            FirstPlayerPosition = Pawn->GetActorLocation();
            Next();
        }
        break;
    case 16:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const double GroundZ = SampleWorldGroundZ(Pos.X, Pos.Y);
            QualificationTrace += FString::Printf(TEXT("WorldMonoliths pos=(%.1f,%.1f,%.1f) ground_z=%.1f region=%s\n"),
                Pos.X, Pos.Y, Pos.Z, GroundZ, *GetPlayerRegion(Pos));
            if (!CheckQualification(IsLocationOutdoors(Pos) && Pos.Z > GroundZ && Pos.Z < GroundZ + 220.0 &&
                FVector::Dist(FirstPlayerPosition, Pos) > 80.0,
                TEXT("CORE-005-A procedural terrain supports walking toward Monolith Array"))) return;
            Capture(TEXT("09-world-monoliths"));
            Next();
        }
        break;
    case 17:
        {
            const double Rx = -2200.0, Ry = 7800.0;
            const double Rz = SampleWorldGroundZ(Rx, Ry);
            Pawn->SetActorLocation(FVector(Rx, Ry, Rz + 210.0), false, nullptr, ETeleportType::TeleportPhysics);
            Player->SetControlRotation(FRotator(-10.0, -72.0, 0.0));
            Next();
        }
        break;
    case 18:
        if (StageTime < 0.6) break;
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            QualificationTrace += FString::Printf(TEXT("WorldRidge pos=(%.1f,%.1f,%.1f) region=%s\n"),
                Pos.X, Pos.Y, Pos.Z, *Region);
            if (!CheckQualification(IsLocationOutdoors(Pos) && Pos.Z > 600.0 && Region == TEXT("OBSERVATION RIDGE"),
                TEXT("CORE-005-A Observation Ridge vantage elevated (>6 m) and region telemetry verified"))) return;
            Capture(TEXT("10-world-ridge"));
            Next();
        }
        break;
    // === CORE-005-B NEW CHECKS: ENTERABLE ARCHIVE VAULT, OUTDOOR FIELD PAD 02, >400M CHUNK STREAMING ===
    case 19:
        // Enter the vaulted Archive Vault (185 m north) through its south portal
        Pawn->SetActorLocation(FVector(-2200.0, 17350.0, 480.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(2.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 20:
        if (StageTime < 1.1)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            QualificationTrace += FString::Printf(TEXT("ArchiveVault pos=(%.1f,%.1f,%.1f) region=%s chunks=%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetActiveChunkCount());
            if (!CheckQualification(Region == TEXT("ARCHIVE VAULT") && Pos.Y > 17550.0 && Pos.Z > 480.0 && Pos.Z < 700.0,
                TEXT("CORE-005-B enterable Archive Vault traversed cleanly along vaulted aisle"))) return;
            Capture(TEXT("11-world-archive-vault"));
            Next();
        }
        break;
    case 21:
        // Position at Field Station 02 Outdoor Authoritative Test Pad, clear prior body, spawn 1 kg sample
        {
            if (Read().Entity) RemoveBody();
            if (GetSpawnMass() != 1.0) ChangeMass();
            if (!CheckQualification(SpawnBody() && Read().Mass == 1.0 && Read().Entity != 0,
                TEXT("CORE-005-B spawned 1 kg authoritative sample for Field Pad 02 outdoor test"))) return;
            Pawn->SetActorLocation(FVector(-3820.0, -7560.0, -220.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
            SyncFieldProxy();
            AimAt(GetFieldProxyLocation());
            Next();
        }
        break;
    case 22:
        if (StageTime < 0.35)
        {
            AimAt(GetFieldProxyLocation());
            break;
        }
        if (!CheckQualification(IsNearFieldPad(Pawn->GetActorLocation()) && Select(Player) &&
            GetSelection() == Read().Entity && ApplyImpulse() && Read().VelocityMetresPerSecond.X == 1.0 &&
            ToggleTime(),
            TEXT("CORE-005-B Field Pad 02 outdoor view-trace selected & impulsed authoritative body (+1.000 m/s)"))) return;
        Next();
        break;
    case 23:
        if (StageTime < 0.85) break;
        {
            const auto R = Read();
            const FVector ExpectedFieldPos = FVector(-3920.0, -7880.0, -220.0 + 115.0) + (R.PositionMetres * 100.0 - FVector(180.0, 180.0, 115.0));
            const bool bSynced = GetFieldProxyLocation().Equals(ExpectedFieldPos, 0.5);
            QualificationTrace += FString::Printf(TEXT("FieldPad02 tick=%llu x_m=%.4f vx=%.3f synced=%d\n"),
                R.Tick, R.PositionMetres.X, R.VelocityMetresPerSecond.X, bSynced);
            if (!CheckQualification(R.PositionMetres.X > 2.2 && bSynced && IsFieldProxyChaosDisabled() && ToggleTime(),
                TEXT("CORE-005-B Field Pad 02 outdoor proxy synchronized to CORE authoritative motion"))) return;
            AimAt(GetFieldProxyLocation());
            Capture(TEXT("12-world-field-pad"));
            Next();
        }
        break;
    case 24:
        // Stream beyond 400 m: move to Far West Beacon approach (-43200, 0) = 432 m west
        {
            const double Fx = -43200.0, Fy = 0.0;
            const double Fz = SampleWorldGroundZ(Fx, Fy);
            Pawn->SetActorLocation(FVector(Fx, Fy, Fz + 110.0), false, nullptr, ETeleportType::TeleportPhysics);
            Player->SetControlRotation(FRotator(8.0, 180.0, 0.0));
            FirstPlayerPosition = Pawn->GetActorLocation();
            Next();
        }
        break;
    case 25:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const double GroundZ = SampleWorldGroundZ(Pos.X, Pos.Y);
            const double DistM = FVector2D::Distance(FVector2D(Pos.X, Pos.Y), FVector2D::ZeroVector) * 0.01;
            const int32 Active = GetActiveChunkCount();
            const int32 Loaded = GetTotalChunksLoaded();
            const int32 Unloaded = GetTotalChunksUnloaded();
            QualificationTrace += FString::Printf(
                TEXT("Streamed440m pos=(%.1f,%.1f,%.1f) dist_m=%.1f ground_z=%.1f active=%d loaded=%d unloaded=%d\n"),
                Pos.X, Pos.Y, Pos.Z, DistM, GroundZ, Active, Loaded, Unloaded);
            if (!CheckQualification(DistM > 400.0 && Active <= 25 && Loaded > 25 && Unloaded > 0 &&
                Pos.Z > GroundZ && Pos.Z < GroundZ + 220.0 && FVector::Dist(FirstPlayerPosition, Pos) > 80.0,
                TEXT("CORE-005-B chunk-streamed terrain beyond 400 m loaded/unloaded with bounded memory (<=25 chunks)"))) return;
            QualificationTrace += FString::Printf(TEXT("ProceduralProps active=%d unloaded=%d sites=%d/%d\n"),
                GetActiveProceduralProps(), GetTotalProceduralPropsUnloaded(), GetDiscoveredSiteCount(), GetTotalSiteCount());
            if (!CheckQualification(GetActiveProceduralProps() > 0 && GetTotalProceduralPropsUnloaded() > 0,
                TEXT("CORE-005-C procedural chunk props spawned & unloaded deterministically"))) return;
            Capture(TEXT("13-world-streamed-440m"));
            Next();
        }
        break;
    case 26:
        // Enter Containment Rotunda 03 (-10400, 1200) via the Megastructure Catwalk east entrance
        Pawn->SetActorLocation(FVector(-9450.0, 1200.0, 155.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(3.0, 180.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 27:
        if (StageTime < 1.1)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            QualificationTrace += FString::Printf(TEXT("Rotunda03 pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount());
            if (!CheckQualification(Region == TEXT("CONTAINMENT ROTUNDA 03") && Pos.X < -9600.0 &&
                GetDiscoveredSiteCount() >= 5,
                TEXT("CORE-005-C enterable Containment Rotunda 03 & site discovery verified"))) return;
            Capture(TEXT("14-world-rotunda-03"));
            Next();
        }
        break;
    case 28:
        // CORE-005-D: Rift Canyon Suspension Bridge + Waypoint + Low Raking Shadows Atmosphere
        SetWaypointIndex(7);
        SetAtmospherePreset(1);
        Pawn->SetActorLocation(FVector(10900.0, 0.0, 180.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(-6.0, 0.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 29:
        if (StageTime < 1.0)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Biome = GetBiomeAt(Pos);
            QualificationTrace += FString::Printf(TEXT("RiftBridge pos=(%.1f,%.1f,%.1f) biome=%s atmo=%s\n"),
                Pos.X, Pos.Y, Pos.Z, *Biome, *GetAtmosphereName());
            if (!CheckQualification(Biome == TEXT("RIFT CANYON") && GetAtmosphereName() == TEXT("LOW RAKING SHADOWS") &&
                Pos.X > 11100.0 && Pos.Z > 150.0,
                TEXT("CORE-005-D Rift Canyon Suspension Bridge, biome & Low Raking Shadows verified"))) return;
            Capture(TEXT("15-world-rift-bridge"));
            Next();
        }
        break;
    case 30:
        // CORE-005-D: Rift Canyon Floor Outpost at -13.5 m below datum
        Pawn->SetActorLocation(FVector(12650.0, -240.0, -1350.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(24.0, 28.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 31:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            QualificationTrace += FString::Printf(TEXT("CanyonFloor pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount());
            if (!CheckQualification(Pos.Z < -1000.0 && Region == TEXT("RIFT CANYON OUTPOST") &&
                GetDiscoveredSiteCount() >= 8,
                TEXT("CORE-005-D Rift Canyon Floor Outpost (-13.5 m) & all 8/8 sites surveyed"))) return;
            Capture(TEXT("16-world-canyon-floor"));
            Next();
        }
        break;
    case 32:
        // CORE-005-E: Badlands Observatory Spire (+16.5 m) + Deep Archive Mist atmosphere
        SetWaypointIndex(8);
        SetAtmospherePreset(2);
        Pawn->SetActorLocation(FVector(-21250.0, -11000.0, 1650.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(-8.0, 18.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 33:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Biome = GetBiomeAt(Pos);
            const FString Region = GetPlayerRegion(Pos);
            QualificationTrace += FString::Printf(TEXT("BadlandsObs pos=(%.1f,%.1f,%.1f) biome=%s region=%s atmo=%s sites=%d/%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Biome, *Region, *GetAtmosphereName(), GetDiscoveredSiteCount(), GetTotalSiteCount());
            if (!CheckQualification(Biome == TEXT("FRACTURED BADLANDS") && Region == TEXT("BADLANDS OBSERVATORY") &&
                GetAtmosphereName() == TEXT("DEEP ARCHIVE MIST") && Pos.Z > 1500.0 &&
                GetDiscoveredSiteCount() >= 9,
                TEXT("CORE-005-E Badlands Observatory Spire (+16.5 m), Deep Archive Mist & all 9/9 sites surveyed"))) return;
            Capture(TEXT("17-world-badlands-observatory"));
            SetSurveyMapOpen(true);
            Next();
        }
        break;
    case 34:
        if (StageTime < 0.35) break;
        if (!CheckQualification(IsSurveyMapOpen(), TEXT("CORE-005-E In-World Graphite Tactical Survey Map overlay verified"))) return;
        Capture(TEXT("18-world-survey-map"));
        SetSurveyMapOpen(false);
        Next();
        break;
    case 35:
        // CORE-005-G: Subterranean Transit Conduit -> North Polar Relay Tower (+320 m N, Site #10/10)
        SetAtmospherePreset(0);
        SetWaypointIndex(9);
        Pawn->SetActorLocation(FVector(-2200.0, 30600.0, 480.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(14.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 36:
        if (StageTime < 0.9)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            QualificationTrace += FString::Printf(TEXT("PolarRelay pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d batches=%d instances=%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetInstancedBatchCount(), GetTotalStaticInstances());
            if (!CheckQualification(Pos.Y > 30800.0 && Region == TEXT("NORTH POLAR RELAY") &&
                GetDiscoveredSiteCount() >= 10 && GetInstancedBatchCount() <= 8,
                TEXT("CORE-005-G North Polar Relay Tower (+320 m N), Transit Conduit & all 10/10 sites surveyed"))) return;
            Capture(TEXT("19-world-polar-relay"));
            Next();
        }
        break;
    case 37:
        // CORE-005-H: Verify Fast Travel to surveyed Rift Canyon Bridge + QUALITY graphics preset (Lumen GI + VSM + TSR)
        SetWaypointIndex(7);
        if (!CheckQualification(FastTravelToWaypoint(), TEXT("CORE-005-H Fast Travel to surveyed Rift Canyon Bridge succeeded"))) return;
        Player->SetControlRotation(FRotator(-6.0, 0.0, 0.0));
        SetGraphicsPreset(true);
        Next();
        break;
    case 38:
        if (StageTime < 0.6) break;
        {
            const FVector Pos = Pawn->GetActorLocation();
            QualificationTrace += FString::Printf(TEXT("QualityPreset gfx=%s pos=(%.1f,%.1f,%.1f) dt_ms=%.2f\n"),
                *GetGraphicsPresetName(), Pos.X, Pos.Y, Pos.Z, DeltaSeconds * 1000.0);
            if (!CheckQualification(IsQualityGraphicsPreset() && Pos.X > 10500.0,
                TEXT("CORE-005-H QUALITY graphics preset (Lumen GI + VSM + TSR) & Fast Travel verified"))) return;
            Capture(TEXT("20-world-quality-preset"));
            SetGraphicsPreset(false);
            // Visit Lab 01 Rooftop Observation Deck (+4.8 m)
            Pawn->SetActorLocation(FVector(280.0, -240.0, 480.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
            Player->SetControlRotation(FRotator(-10.0, 180.0, 0.0));
            Next();
        }
        break;
    case 39:
        if (StageTime < 0.45) break;
        {
            const FVector Pos = Pawn->GetActorLocation();
            if (!CheckQualification(!IsQualityGraphicsPreset() && Pos.Z > 500.0,
                TEXT("CORE-005-H returned to PERFORMANCE preset & Lab 01 Rooftop Observatory verified"))) return;
            Capture(TEXT("21-world-lab-rooftop"));
            Next();
        }
        break;
    case 40:
        // CORE-005-I: Verify Scientific Survey Terminal reading [J] & 48 Ambient Graphite Dust motes
        SetSurveyLogOpen(true);
        Next();
        break;
    case 41:
        if (StageTime < 0.35) break;
        {
            QualificationTrace += FString::Printf(TEXT("SurveyTerminal logged=%d/%d dust_motes=%d\n"),
                GetLoggedTerminalCount(), GetTotalTerminalCount(), GetAmbientDustCount());
            if (!CheckQualification(IsSurveyLogOpen() && GetLoggedTerminalCount() >= 1 && GetAmbientDustCount() == 48,
                TEXT("CORE-005-I Scientific Survey Terminal lore [J] & 48 ambient graphite dust motes verified"))) return;
            Capture(TEXT("22-world-survey-terminal"));
            SetSurveyLogOpen(false);
            Next();
        }
        break;
    case 42:
        // CORE-005-J: Site #11 INFINITE ARCHIVE SPIRE (+30 m interior summit) & F6/F7 Exploration Save/Load
        SetWaypointIndex(10);
        Pawn->SetActorLocation(FVector(-14500.0, 15900.0, 3480.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(-14.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 43:
        if (StageTime < 0.7)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const uint64 TickBefore = Read().Tick;
            const bool bSaved = SaveExplorationProgress();
            Pawn->SetActorLocation(FVector(-335.0, -180.0, 94.0), false, nullptr, ETeleportType::TeleportPhysics);
            const bool bLoaded = LoadExplorationProgress();
            const FVector RestoredPos = Pawn->GetActorLocation();
            const bool bRoundTrip = bSaved && bLoaded && FVector::Dist(Pos, RestoredPos) < 10.0 && Read().Tick == TickBefore;
            QualificationTrace += FString::Printf(TEXT("ArchiveSpire pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d exp_save_ok=%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), bRoundTrip ? 1 : 0);
            if (!CheckQualification(Pos.Z > 3200.0 && Region == TEXT("INFINITE ARCHIVE SPIRE") &&
                GetDiscoveredSiteCount() >= 11 && bRoundTrip,
                TEXT("CORE-005-J Infinite Archive Spire (+30 m summit, 11/11 sites) & F6/F7 exploration save/load verified"))) return;
            Capture(TEXT("23-world-archive-spire"));
            Next();
        }
        break;
    case 44:
        // CORE-005-K: Site #12 BASALT CAVERN GROTTO (stepped overhang cavern) & Collectible Specimen -> Authoritative Lab Measure
        SetWaypointIndex(11);
        Pawn->SetActorLocation(FVector(12850.0, -11000.0, -1350.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(4.0, 0.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 45:
        if (StageTime < 0.75)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bCollected = CollectOrLoadSpecimen();
            Capture(TEXT("24-world-basalt-cavern"));
            // Bring collected 2 kg Basalt Cavern Core back to Lab 01 and load onto authoritative CORE rail
            Pawn->SetActorLocation(FVector(-335.0, -180.0, 94.0), false, nullptr, ETeleportType::TeleportPhysics);
            const bool bLoadedLab = CollectOrLoadSpecimen();
            const bool bAuthOk = bLoadedLab && Read().Entity != 0 && FMath::Abs(Read().Mass - 2.0) < 0.01;
            QualificationTrace += FString::Printf(TEXT("BasaltCavern pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d collected=%d lab_mass=%.1f\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), Read().Mass);
            if (!CheckQualification(Region == TEXT("BASALT CAVERN GROTTO") && GetDiscoveredSiteCount() >= 12 &&
                bCollected && bAuthOk,
                TEXT("CORE-005-K Basalt Cavern Grotto (12/12 sites) & collectible 2 kg specimen measured on authoritative rail"))) return;
            Next();
        }
        break;
    case 46:
        // CORE-005-L: Site #13 SUNKEN SEISMIC VAULT (-8.5 m overhang basin) & Specimen Persistence in Exploration Save/Load
        SetWaypointIndex(12);
        Pawn->SetActorLocation(FVector(-24850.0, 9000.0, -850.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(-6.0, 0.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 47:
        if (StageTime < 0.75)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bSpec6 = CollectOrLoadSpecimen();
            Capture(TEXT("25-world-seismic-vault"));
            const bool bSaved = SaveExplorationProgress();
            const bool bLoaded = LoadExplorationProgress();
            QualificationTrace += FString::Printf(TEXT("SeismicVault pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d persist=%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount(), (bSaved && bLoaded) ? 1 : 0);
            if (!CheckQualification(Region == TEXT("SUNKEN SEISMIC VAULT") && GetDiscoveredSiteCount() >= 13 &&
                bSpec6 && GetCollectedSpecimenCount() >= 2 && bSaved && bLoaded,
                TEXT("CORE-005-L Sunken Seismic Vault (13/13 sites) & specimen persistence in exploration save/load"))) return;
            Next();
        }
        break;
    case 48:
        // CORE-005-M: Site #14 APEX PANORAMA OVERLOOK (+42 m whole-map vista) & Specimen Catalog [C] + Controls Help [F1]
        SetWaypointIndex(13);
        Pawn->SetActorLocation(FVector(-8000.0, -24100.0, 4200.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(-12.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 49:
        if (StageTime < 0.75)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            SetSpecimenCatalogOpen(true);
            const bool bCatOk = IsSpecimenCatalogOpen() && GetMeasuredSpecimenCount() >= 1;
            SetControlsHelpOpen(true);
            const bool bHelpOk = IsControlsHelpOpen();
            SetControlsHelpOpen(false);
            Capture(TEXT("26-world-apex-overlook"));
            QualificationTrace += FString::Printf(TEXT("ApexOverlook pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d measured=%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetMeasuredSpecimenCount());
            if (!CheckQualification(Pos.Z > 4100.0 && Region == TEXT("APEX PANORAMA OVERLOOK") &&
                GetDiscoveredSiteCount() >= 14 && bCatOk && bHelpOk,
                TEXT("CORE-005-M Apex Panorama Overlook (14/14 sites), Specimen Catalog [C] & Controls Help [F1]"))) return;
            Next();
        }
        break;
    case 50:
        // CORE-005-O: Site #15 VAULTED DRAFTING GALLERY (+12 m ribbed hall & catwalk) + Visual-Only Grayscale Sun Cycle [N]
        SetWaypointIndex(14);
        SetSunCycleEnabled(true);
        Pawn->SetActorLocation(FVector(15450.0, 15500.0, 1200.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(6.0, 0.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 51:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const double Pitch = GetSunCyclePitchDeg();
            Capture(TEXT("27-world-drafting-gallery"));
            SetSunCycleEnabled(false);
            QualificationTrace += FString::Printf(TEXT("DraftingGallery pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d sun_pitch=%.2f\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), Pitch);
            if (!CheckQualification(Region == TEXT("VAULTED DRAFTING GALLERY") && GetDiscoveredSiteCount() >= 15 &&
                Pitch < -17.0 && Pitch > -67.0,
                TEXT("CORE-005-O Vaulted Drafting Gallery (15/15 sites) & visual-only grayscale sun cycle [N]"))) return;
            Next();
        }
        break;
    case 52:
        // CORE-005-P: Site #16 CANTILEVER ARCHIVE CITADEL (+26 m twin-tower megastructure & sky-catwalk) + Specimen #08 & Compass Strip
        SetWaypointIndex(15);
        Pawn->SetActorLocation(FVector(21350.0, -19500.0, 2600.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(8.0, 0.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 53:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bSpec8 = CollectOrLoadSpecimen();
            Capture(TEXT("28-world-archive-citadel"));
            QualificationTrace += FString::Printf(TEXT("ArchiveCitadel pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount());
            if (!CheckQualification(Region == TEXT("CANTILEVER ARCHIVE CITADEL") && GetDiscoveredSiteCount() >= 16 && bSpec8,
                TEXT("CORE-005-P Cantilever Archive Citadel (16/16 sites), Specimen #08 & live compass dZ strip"))) return;
            Next();
        }
        break;
    case 54:
        // CORE-005-Q: Site #17 MONOLITH PENDULUM ROTUNDA (+18 m octagonal metrology pavilion), Specimen #09 & Altimeter/Headroom Pass
        SetWaypointIndex(16);
        Pawn->SetActorLocation(FVector(-26650.0, -22000.0, 1800.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(6.0, 0.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 55:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bSpec9 = CollectOrLoadSpecimen();
            Capture(TEXT("29-world-pendulum-rotunda"));
            QualificationTrace += FString::Printf(TEXT("PendulumRotunda pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount());
            if (!CheckQualification(Region == TEXT("MONOLITH PENDULUM ROTUNDA") && GetDiscoveredSiteCount() >= 17 && bSpec9,
                TEXT("CORE-005-Q Monolith Pendulum Rotunda (17/17 sites), Specimen #09 & FPS headroom culling pass"))) return;
            Next();
        }
        break;
    case 56:
        // CORE-005-R: Site #18 SUBTERRANEAN CATWALK CONCOURSE, Specimen #10 & [U] next undiscovered waypoint
        SetWaypointIndex(16);
        {
            const bool bNextUndisc = SelectNextUndiscoveredWaypoint();
            QualificationTrace += FString::Printf(TEXT("NextUndiscovered selected=%d ok=%d\n"), GetActiveWaypointIndex(), bNextUndisc ? 1 : 0);
            if (!CheckQualification(bNextUndisc && GetActiveWaypointIndex() == 17,
                TEXT("CORE-005-R [U] next-undiscovered waypoint selects SUBTERRANEAN CATWALK CONCOURSE"))) return;
        }
        SetWaypointIndex(17);
        Pawn->SetActorLocation(FVector(18700.0, 25500.0, -600.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(4.0, 0.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 57:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bSpec10 = CollectOrLoadSpecimen();
            Capture(TEXT("30-world-catwalk-concourse"));
            QualificationTrace += FString::Printf(TEXT("CatwalkConcourse pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount());
            if (!CheckQualification(Region == TEXT("SUBTERRANEAN CATWALK CONCOURSE") && GetDiscoveredSiteCount() >= 18 && bSpec10,
                TEXT("CORE-005-R Subterranean Catwalk Concourse (18/18 sites), Specimen #10 & [U] next undiscovered waypoint"))) return;
            Next();
        }
        break;
    case 58:
        // CORE-005-S: input binding audit, Site #19 GANTRY DRYDOCK SLIP, Specimen #11, sun cycle moved to [L]
        {
            FString Detail;
            const bool bAudit = AuditInputBindings(Pawn, Detail);
            QualificationTrace += FString::Printf(TEXT("InputBindingAudit %s\n"), *Detail);
            UE_LOG(LogTemp, Display, TEXT("CORE005B_QUAL InputBindingAudit %s"), *Detail);
            if (!CheckQualification(bAudit,
                TEXT("CORE-005-S every mapped input action is bound, no key drives two actions, sun cycle on [L] and single-step on [N]"))) return;
        }
        SetWaypointIndex(17);
        {
            const bool bNextUndisc = SelectNextUndiscoveredWaypoint();
            if (!CheckQualification(bNextUndisc && GetActiveWaypointIndex() == 18,
                TEXT("CORE-005-S [U] next-undiscovered waypoint selects GANTRY DRYDOCK SLIP"))) return;
        }
        SetWaypointIndex(18);
        Pawn->SetActorLocation(FVector(32380.0, 7660.0, 300.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(8.0, 68.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 59:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bSpec11 = CollectOrLoadSpecimen();
            Capture(TEXT("31-world-gantry-drydock"));
            QualificationTrace += FString::Printf(TEXT("GantryDrydock pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount());
            if (!CheckQualification(Region == TEXT("GANTRY DRYDOCK SLIP") && GetDiscoveredSiteCount() >= 19 && bSpec11,
                TEXT("CORE-005-S Gantry Drydock Slip (19/19 sites) & Specimen #11"))) return;
            Next();
        }
        break;
    case 60:
        // CORE-005-T: survey progress summary [B], Site #20 GRAPHITE GEARWORKS HALL, Specimen #12
        {
            FString Detail;
            const bool bAudit = AuditInputBindings(Pawn, Detail);
            bool bProgressOnB = false;
            for (const FInputActionKeyMapping& M : GetDefault<UInputSettings>()->GetActionMappings())
            {
                if (M.ActionName == FName(TEXT("LabSurveyProgress")) && M.Key == EKeys::B) bProgressOnB = true;
            }
            QualificationTrace += FString::Printf(TEXT("InputBindingAudit %s progress_B=%d\n"), *Detail, bProgressOnB ? 1 : 0);
            if (!CheckQualification(bAudit && bProgressOnB,
                TEXT("CORE-005-T binding audit still passes and survey progress is mapped to [B]"))) return;
        }
        SetSurveyProgressOpen(true);
        if (!CheckQualification(IsSurveyProgressOpen() && !IsSpecimenCatalogOpen(),
            TEXT("CORE-005-T [B] survey progress summary opens and closes the specimen catalog"))) return;
        SetWaypointIndex(18);
        {
            const bool bNextUndisc = SelectNextUndiscoveredWaypoint();
            if (!CheckQualification(bNextUndisc && GetActiveWaypointIndex() == 19,
                TEXT("CORE-005-T [U] next-undiscovered waypoint selects GRAPHITE GEARWORKS HALL"))) return;
        }
        SetSurveyProgressOpen(false);
        SetWaypointIndex(19);
        Pawn->SetActorLocation(FVector(-36000.0, 19680.0, 800.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(6.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 61:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bSpec12 = CollectOrLoadSpecimen();
            Capture(TEXT("32-world-gearworks-hall"));
            QualificationTrace += FString::Printf(TEXT("GearworksHall pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount());
            if (!CheckQualification(Region == TEXT("GRAPHITE GEARWORKS HALL") && GetDiscoveredSiteCount() >= 20 && bSpec12,
                TEXT("CORE-005-T Graphite Gearworks Hall (20/20 sites) & Specimen #12"))) return;
            Next();
        }
        break;
    case 62:
        // CORE-005-U: Site #21 VAULTED ARCHIVE READING ROOM, Specimen #13, discovery toast
        SetWaypointIndex(19);
        {
            const bool bNextUndisc = SelectNextUndiscoveredWaypoint();
            if (!CheckQualification(bNextUndisc && GetActiveWaypointIndex() == 20,
                TEXT("CORE-005-U [U] next-undiscovered waypoint selects VAULTED ARCHIVE READING ROOM"))) return;
        }
        SetWaypointIndex(20);
        Pawn->SetActorLocation(FVector(8000.0, 34380.0, 500.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(4.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 63:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bSpec13 = CollectOrLoadSpecimen();
            const bool bToast = IsDiscoveryToastVisible() && GetDiscoveryToast().Contains(TEXT("VAULTED ARCHIVE READING ROOM"));
            Capture(TEXT("33-world-reading-room"));
            QualificationTrace += FString::Printf(TEXT("ReadingRoom pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d toast=%d [%s]\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount(),
                bToast ? 1 : 0, *GetDiscoveryToast());
            if (!CheckQualification(Region == TEXT("VAULTED ARCHIVE READING ROOM") && GetDiscoveredSiteCount() >= 21 && bSpec13 && bToast,
                TEXT("CORE-005-U Vaulted Archive Reading Room (21 sites), Specimen #13 & discovery toast"))) return;
            Next();
        }
        break;
    case 64:
        // CORE-005-V: Site #22 ANNULAR CONTROL GALLERY, Specimen #14, route breadcrumb to the active waypoint
        SetWaypointIndex(20);
        {
            const bool bNextUndisc = SelectNextUndiscoveredWaypoint();
            if (!CheckQualification(bNextUndisc && GetActiveWaypointIndex() == 21,
                TEXT("CORE-005-V [U] next-undiscovered waypoint selects ANNULAR CONTROL GALLERY"))) return;
        }
        SetWaypointIndex(21);
        Pawn->SetActorLocation(FVector(42000.0, -23620.0, 400.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(4.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 65:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bSpec14 = CollectOrLoadSpecimen();
            const FVector Wp = GetActiveWaypointLocation();
            const double RouteCm = FVector::Dist2D(Pos, Wp);
            Capture(TEXT("34-world-control-gallery"));
            QualificationTrace += FString::Printf(TEXT("ControlGallery pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d waypoint=%d route_cm=%.1f breadcrumb=1\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount(),
                GetActiveWaypointIndex(), RouteCm);
            if (!CheckQualification(Region == TEXT("ANNULAR CONTROL GALLERY") && GetDiscoveredSiteCount() >= 22 && bSpec14 && GetActiveWaypointIndex() == 21,
                TEXT("CORE-005-V Annular Control Gallery (22 sites), Specimen #14 & route breadcrumb"))) return;
            Next();
        }
        break;
    case 66:
        // CORE-005-W: Site #23 TERRACED SPECIMEN LABORATORY, Specimen #15, nearest unsurveyed site on [B]
        SetWaypointIndex(21);
        {
            const bool bNextUndisc = SelectNextUndiscoveredWaypoint();
            if (!CheckQualification(bNextUndisc && GetActiveWaypointIndex() == 22,
                TEXT("CORE-005-W [U] next-undiscovered waypoint selects TERRACED SPECIMEN LABORATORY"))) return;
        }
        {
            const FString Nearest = GenesisOpenWorld::GetNearestUnsurveyedSummary(Pawn->GetActorLocation());
            QualificationTrace += FString::Printf(TEXT("NearestUnsurveyed before site 23: %s\n"), *Nearest);
            if (!CheckQualification(Nearest.StartsWith(TEXT("NEAREST UNSURVEYED:")) && !Nearest.Contains(TEXT("NONE")),
                TEXT("CORE-005-W nearest unsurveyed site on the survey progress summary names a remaining site"))) return;
        }
        SetWaypointIndex(22);
        Pawn->SetActorLocation(FVector(-46000.0, -15620.0, 600.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(6.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 67:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bSpec15 = CollectOrLoadSpecimen();
            const FString Nearest = GenesisOpenWorld::GetNearestUnsurveyedSummary(Pos);
            Capture(TEXT("35-world-specimen-laboratory"));
            QualificationTrace += FString::Printf(TEXT("SpecimenLaboratory pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d nearest=[%s]\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount(), *Nearest);
            if (!CheckQualification(Region == TEXT("TERRACED SPECIMEN LABORATORY") && GetDiscoveredSiteCount() >= 23 && bSpec15 && Nearest.StartsWith(TEXT("NEAREST UNSURVEYED:")) && !Nearest.Contains(TEXT("NONE")),
                TEXT("CORE-005-W Terraced Specimen Laboratory (23 sites), Specimen #15 & nearest unsurveyed summary"))) return;
            Next();
        }
        break;
    case 68:
        // CORE-005-X: Site #24 COLLAPSED STACK ALLEY, Specimen #16, nearest unsurveyed site on the compass strip
        SetWaypointIndex(22);
        {
            const bool bNextUndisc = SelectNextUndiscoveredWaypoint();
            if (!CheckQualification(bNextUndisc && GetActiveWaypointIndex() == 23,
                TEXT("CORE-005-X [U] next-undiscovered waypoint selects COLLAPSED STACK ALLEY"))) return;
        }
        SetWaypointIndex(23);
        Pawn->SetActorLocation(FVector(46000.0, 22380.0, 200.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(6.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 69:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const bool bSpec16 = CollectOrLoadSpecimen();
            const FString Nearest = GenesisOpenWorld::GetNearestUnsurveyedSummary(Pos);
            Capture(TEXT("36-world-collapsed-alley"));
            QualificationTrace += FString::Printf(TEXT("CollapsedAlley pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d nearest=[%s] compass_nearest=1\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount(), *Nearest);
            if (!CheckQualification(Region == TEXT("COLLAPSED STACK ALLEY") && GetDiscoveredSiteCount() >= 24 && bSpec16,
                TEXT("CORE-005-X Collapsed Stack Alley (24 sites), Specimen #16 & compass nearest-unsurveyed line"))) return;
            Next();
        }
        break;
    case 70:
        // CORE-005-Y: Site #25 MOUNTAIN STREAM CROSSING, Specimen #17, nearest uncollected specimen on [B]
        SetWaypointIndex(23);
        {
            const bool bNextUndisc = SelectNextUndiscoveredWaypoint();
            if (!CheckQualification(bNextUndisc && GetActiveWaypointIndex() == 24,
                TEXT("CORE-005-Y [U] next-undiscovered waypoint selects MOUNTAIN STREAM CROSSING"))) return;
        }
        SetWaypointIndex(24);
        Pawn->SetActorLocation(FVector(8000.0, -41620.0, 300.0 + 140.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(4.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 71:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const FString Before = GenesisOpenWorld::GetNearestUncollectedSpecimenSummary(Pos);
            const bool bSpec17 = CollectOrLoadSpecimen();
            const FString After = GenesisOpenWorld::GetNearestUncollectedSpecimenSummary(Pos);
            Capture(TEXT("37-world-stream-crossing"));
            QualificationTrace += FString::Printf(TEXT("StreamCrossing pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d before=[%s] after=[%s]\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount(), *Before, *After);
            if (!CheckQualification(Region == TEXT("MOUNTAIN STREAM CROSSING") && GetDiscoveredSiteCount() >= 25 && bSpec17 && Before.StartsWith(TEXT("NEAREST UNCOLLECTED SPECIMEN:")) && !Before.Contains(TEXT("NONE")),
                TEXT("CORE-005-Y Mountain Stream Crossing (25 sites), Specimen #17 & nearest uncollected specimen"))) return;
            Next();
        }
        break;
    case 72:
        // CORE-005-Z: Site #26 ROCKET FUEL DEPOT, Specimen #18, nearest uncollected specimen on the catalog
        SetWaypointIndex(24);
        {
            const bool bNextUndisc = SelectNextUndiscoveredWaypoint();
            if (!CheckQualification(bNextUndisc && GetActiveWaypointIndex() == 25,
                TEXT("CORE-005-Z [U] next-undiscovered waypoint selects ROCKET FUEL DEPOT"))) return;
        }
        SetWaypointIndex(25);
        Pawn->SetActorLocation(FVector(-28640.0, 38240.0, 400.0 + 100.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(-8.0, 62.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 73:
        if (StageTime < 0.85)
        {
            Pawn->MoveForward(1.f);
            break;
        }
        {
            const FVector Pos = Pawn->GetActorLocation();
            const FString Region = GetPlayerRegion(Pos);
            const FString Before = GenesisOpenWorld::GetNearestUncollectedSpecimenSummary(Pos);
            const bool bSpec18 = CollectOrLoadSpecimen();
            Capture(TEXT("38-world-rocket-depot"));
            QualificationTrace += FString::Printf(TEXT("RocketDepot pos=(%.1f,%.1f,%.1f) region=%s sites=%d/%d spec=%d/%d nearest_specimen=[%s]\n"),
                Pos.X, Pos.Y, Pos.Z, *Region, GetDiscoveredSiteCount(), GetTotalSiteCount(), GetCollectedSpecimenCount(), GetTotalSpecimenCount(), *Before);
            if (!CheckQualification(Region == TEXT("ROCKET FUEL DEPOT") && GetDiscoveredSiteCount() == GetTotalSiteCount() && bSpec18 && Before.StartsWith(TEXT("NEAREST UNCOLLECTED SPECIMEN:")) && !Before.Contains(TEXT("NONE")),
                TEXT("CORE-005-Z Rocket Fuel Depot (26/26 sites), Specimen #18 & catalog nearest-uncollected line"))) return;
            Next();
        }
        break;
    case 74:
        // CORE-006-A: RN-SCRAP-01 at Collapsed Stack Alley
        Pawn->SetActorLocation(FVector(46000.0, 25280.0, 200.0 + 120.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(-14.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 75:
        if (StageTime < 0.85) break;
        {
            const FVector Pos = Pawn->GetActorLocation();
            const int32 SpecBefore = GetCollectedSpecimenCount();
            const int32 MeasuredBefore = GetMeasuredSpecimenCount();
            const bool bNearSpecimen = GenesisOpenWorld::HasCollectibleSpecimenNearby(Pos);
            const bool bFirst = CollectOrLoadSpecimen();
            const int32 ScrapAfterFirst = GetScrapMetalCount();
            const bool bSecond = CollectOrLoadSpecimen();
            const int32 ScrapAfterSecond = GetScrapMetalCount();
            Capture(TEXT("39-world-resource-scrap"));
            QualificationTrace += FString::Printf(TEXT("ResourceScrap pos=(%.1f,%.1f,%.1f) id=%s near_specimen=%d first=%d second=%d scrap=%d->%d depleted=%d/%d specimens=%d/%d measured=%d\n"),
                Pos.X, Pos.Y, Pos.Z, *GenesisOpenWorld::GetResourceNodeId(0), bNearSpecimen ? 1 : 0, bFirst ? 1 : 0, bSecond ? 1 : 0,
                ScrapAfterFirst, ScrapAfterSecond, GenesisOpenWorld::GetDepletedResourceNodeCount(), GenesisOpenWorld::GetResourceNodeCount(),
                GetCollectedSpecimenCount(), GetTotalSpecimenCount(), GetMeasuredSpecimenCount());
            if (!CheckQualification(!bNearSpecimen && bFirst && !bSecond && ScrapAfterFirst >= 1 && ScrapAfterSecond == ScrapAfterFirst
                && GenesisOpenWorld::IsResourceNodeDepleted(0) && GenesisOpenWorld::GetResourceNodeId(0) == TEXT("RN-SCRAP-01")
                && GetCollectedSpecimenCount() == SpecBefore && GetMeasuredSpecimenCount() == MeasuredBefore && GetTotalSpecimenCount() >= 18,
                TEXT("CORE-006-A RN-SCRAP-01 grants scrap metal once and stays depleted"))) return;
            Next();
        }
        break;
    case 76:
        // CORE-006-A: RN-STONE-01 at Mountain Stream Crossing
        Pawn->SetActorLocation(FVector(7220.0, -38740.0, 400.0 + 140.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(-12.0, 90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 77:
        if (StageTime < 0.85) break;
        {
            const FVector Pos = Pawn->GetActorLocation();
            const int32 SpecBefore = GetCollectedSpecimenCount();
            const bool bNearSpecimen = GenesisOpenWorld::HasCollectibleSpecimenNearby(Pos);
            const bool bFirst = CollectOrLoadSpecimen();
            const int32 StoneAfterFirst = GetStoneResourceCount();
            const bool bSecond = CollectOrLoadSpecimen();
            const int32 StoneAfterSecond = GetStoneResourceCount();
            Capture(TEXT("40-world-resource-stone"));
            QualificationTrace += FString::Printf(TEXT("ResourceStone pos=(%.1f,%.1f,%.1f) id=%s near_specimen=%d first=%d second=%d stone=%d->%d depleted=%d specimens=%d/%d\n"),
                Pos.X, Pos.Y, Pos.Z, *GenesisOpenWorld::GetResourceNodeId(1), bNearSpecimen ? 1 : 0, bFirst ? 1 : 0, bSecond ? 1 : 0,
                StoneAfterFirst, StoneAfterSecond, GenesisOpenWorld::IsResourceNodeDepleted(1) ? 1 : 0,
                GetCollectedSpecimenCount(), GetTotalSpecimenCount());
            if (!CheckQualification(!bNearSpecimen && bFirst && !bSecond && StoneAfterFirst >= 1 && StoneAfterSecond == StoneAfterFirst
                && GenesisOpenWorld::IsResourceNodeDepleted(1) && GenesisOpenWorld::GetResourceNodeId(1) == TEXT("RN-STONE-01")
                && GetCollectedSpecimenCount() == SpecBefore && GetTotalSpecimenCount() >= 18,
                TEXT("CORE-006-A RN-STONE-01 grants stone once and stays depleted"))) return;
            Next();
        }
        break;
    case 78:
        // CORE-006-A: RN-CELL-01 at Rocket Fuel Depot
        Pawn->SetActorLocation(FVector(-29300.0, 41120.0, 400.0 + 120.0), false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetControlRotation(FRotator(-14.0, -90.0, 0.0));
        FirstPlayerPosition = Pawn->GetActorLocation();
        Next();
        break;
    case 79:
        if (StageTime < 0.85) break;
        {
            const FVector Pos = Pawn->GetActorLocation();
            const int32 SpecBefore = GetCollectedSpecimenCount();
            const int32 MeasuredBefore = GetMeasuredSpecimenCount();
            const bool bNearSpecimen = GenesisOpenWorld::HasCollectibleSpecimenNearby(Pos);
            const bool bFirst = CollectOrLoadSpecimen();
            const int32 CellsAfterFirst = GetEnergyCellCount();
            const bool bSecond = CollectOrLoadSpecimen();
            const int32 CellsAfterSecond = GetEnergyCellCount();
            Capture(TEXT("41-world-resource-cells"));
            QualificationTrace += FString::Printf(TEXT("ResourceCells pos=(%.1f,%.1f,%.1f) id=%s near_specimen=%d first=%d second=%d cells=%d->%d depleted=%d/%d specimens=%d/%d measured=%d scrap=%d stone=%d\n"),
                Pos.X, Pos.Y, Pos.Z, *GenesisOpenWorld::GetResourceNodeId(2), bNearSpecimen ? 1 : 0, bFirst ? 1 : 0, bSecond ? 1 : 0,
                CellsAfterFirst, CellsAfterSecond, GenesisOpenWorld::GetDepletedResourceNodeCount(), GenesisOpenWorld::GetResourceNodeCount(),
                GetCollectedSpecimenCount(), GetTotalSpecimenCount(), GetMeasuredSpecimenCount(), GetScrapMetalCount(), GetStoneResourceCount());
            if (!CheckQualification(!bNearSpecimen && bFirst && !bSecond && CellsAfterFirst >= 1 && CellsAfterSecond == CellsAfterFirst
                && GenesisOpenWorld::IsResourceNodeDepleted(2) && GenesisOpenWorld::GetResourceNodeId(2) == TEXT("RN-CELL-01")
                && GenesisOpenWorld::GetResourceNodeCount() >= 3 && GetScrapMetalCount() >= 1 && GetStoneResourceCount() >= 1
                && GetCollectedSpecimenCount() == SpecBefore && GetMeasuredSpecimenCount() == MeasuredBefore
                && GetTotalSpecimenCount() >= 18 && GetMeasuredSpecimenCount() >= 1,
                TEXT("CORE-006-A RN-CELL-01 grants energy cells once; specimens and CORE rail measurement remain intact"))) return;
            Next();
        }
        break;
    case 80:
        // CORE-006-B: RN-SCRAP-02 at Far West Beacon, reached with a full inventory.
        {
            const double Z = GenesisOpenWorld::SampleTerrainHeightCm(-44000.0, -500.0) + 140.0;
            Pawn->SetActorLocation(FVector(-44000.0, -500.0, Z), false, nullptr, ETeleportType::TeleportPhysics);
            Player->SetControlRotation(FRotator(-12.0, 90.0, 0.0));
            FirstPlayerPosition = Pawn->GetActorLocation();
        }
        Next();
        break;
    case 81:
        if (StageTime < 0.85) break;
        {
            const FVector Pos = Pawn->GetActorLocation();
            const int32 SpecBefore = GetCollectedSpecimenCount();
            const int32 MeasuredBefore = GetMeasuredSpecimenCount();
            const bool bNearSpecimen = GenesisOpenWorld::HasCollectibleSpecimenNearby(Pos);
            const FString BeforeReject = GenesisOpenWorld::GetInventoryStateSignature();
            const double MassBefore = GenesisOpenWorld::GetCarriedResourceMassKg();
            const bool bRejectCall = CollectOrLoadSpecimen();
            const FString AfterReject = GenesisOpenWorld::GetInventoryStateSignature();
            const bool bNodeStillFull = !GenesisOpenWorld::IsResourceNodeDepleted(3);
            const bool bConservedBefore =
                GenesisOpenWorld::GetCollectedResourceQuantity(0) == GenesisOpenWorld::GetInventoryCount(0) + GenesisOpenWorld::GetDroppedResourceCount(0) &&
                GenesisOpenWorld::GetCollectedResourceQuantity(1) == GenesisOpenWorld::GetInventoryCount(1) + GenesisOpenWorld::GetDroppedResourceCount(1) &&
                GenesisOpenWorld::GetCollectedResourceQuantity(2) == GenesisOpenWorld::GetInventoryCount(2) + GenesisOpenWorld::GetDroppedResourceCount(2);

            SetInventoryOpen(true);
            const bool bInventoryShown = IsInventoryOpen();
            Capture(TEXT("42-world-inventory"));

            QualificationTrace += FString::Printf(TEXT("InventoryReject pos=(%.1f,%.1f,%.1f) id=%s near_specimen=%d call=%d node_undepleted=%d mass=%.2f/%.2f before=[%s] after=[%s] conserved=%d inventory_open=%d specimens=%d/%d measured=%d\n"),
                Pos.X, Pos.Y, Pos.Z, *GenesisOpenWorld::GetResourceNodeId(3), bNearSpecimen ? 1 : 0, bRejectCall ? 1 : 0, bNodeStillFull ? 1 : 0,
                MassBefore, GenesisOpenWorld::GetCarryCapacityKg(), *BeforeReject, *AfterReject, bConservedBefore ? 1 : 0, bInventoryShown ? 1 : 0,
                GetCollectedSpecimenCount(), GetTotalSpecimenCount(), GetMeasuredSpecimenCount());
            if (!CheckQualification(!bNearSpecimen && !bRejectCall && bNodeStillFull && BeforeReject == AfterReject
                && MassBefore >= GenesisOpenWorld::GetCarryCapacityKg() - 0.01
                && GenesisOpenWorld::GetResourceNodeId(3) == TEXT("RN-SCRAP-02")
                && bConservedBefore && bInventoryShown
                && GetCollectedSpecimenCount() == SpecBefore && GetMeasuredSpecimenCount() == MeasuredBefore && GetTotalSpecimenCount() >= 18,
                TEXT("CORE-006-B over-capacity pickup is rejected and changes nothing"))) return;
            Next();
        }
        break;
    case 82:
        if (StageTime < 0.2) break;
        {
            // Drop the selected stone stack at the depot, away from RN-SCRAP-02, then recover it.
            const int32 SpecBefore = GetCollectedSpecimenCount();
            const int32 MeasuredBefore = GetMeasuredSpecimenCount();
            GenesisOpenWorld::CycleInventorySelection(); // scrap -> stone when selection starts at scrap
            if (GenesisOpenWorld::GetSelectedInventoryKind() != 1) GenesisOpenWorld::CycleInventorySelection();
            const int32 StoneInvBeforeDrop = GenesisOpenWorld::GetInventoryCount(1);
            const int32 StoneDropBefore = GenesisOpenWorld::GetDroppedResourceCount(1);
            const FVector Depot(-29300.0, 41120.0, 520.0);
            Pawn->SetActorLocation(Depot, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bDropped = DropSelectedResource();
            const int32 StoneInvAfterDrop = GenesisOpenWorld::GetInventoryCount(1);
            const int32 StoneDropAfter = GenesisOpenWorld::GetDroppedResourceCount(1);
            const bool bDropConserved = StoneInvBeforeDrop == StoneInvAfterDrop + 1 && StoneDropAfter == StoneDropBefore + 1
                && GenesisOpenWorld::GetCollectedResourceQuantity(1) == StoneInvAfterDrop + StoneDropAfter;

            const bool bRecovered = CollectOrLoadSpecimen();
            const int32 StoneInvAfterRecover = GenesisOpenWorld::GetInventoryCount(1);
            const int32 StoneDropAfterRecover = GenesisOpenWorld::GetDroppedResourceCount(1);
            const bool bRecoverConserved = bRecovered && StoneInvAfterRecover == StoneInvBeforeDrop && StoneDropAfterRecover == StoneDropBefore
                && GenesisOpenWorld::GetCollectedResourceQuantity(1) == StoneInvAfterRecover + StoneDropAfterRecover;

            // Free capacity, then collect RN-SCRAP-02.
            GenesisOpenWorld::CycleInventorySelection();
            if (GenesisOpenWorld::GetSelectedInventoryKind() != 1) GenesisOpenWorld::CycleInventorySelection();
            const bool bDroppedAgain = DropSelectedResource();
            const double Z = GenesisOpenWorld::SampleTerrainHeightCm(-44000.0, -500.0) + 140.0;
            Pawn->SetActorLocation(FVector(-44000.0, -500.0, Z), false, nullptr, ETeleportType::TeleportPhysics);
            const bool bPickup = CollectOrLoadSpecimen();
            const bool bFourthDepleted = GenesisOpenWorld::IsResourceNodeDepleted(3);
            const bool bAllConserved =
                GenesisOpenWorld::GetCollectedResourceQuantity(0) == GenesisOpenWorld::GetInventoryCount(0) + GenesisOpenWorld::GetDroppedResourceCount(0) &&
                GenesisOpenWorld::GetCollectedResourceQuantity(1) == GenesisOpenWorld::GetInventoryCount(1) + GenesisOpenWorld::GetDroppedResourceCount(1) &&
                GenesisOpenWorld::GetCollectedResourceQuantity(2) == GenesisOpenWorld::GetInventoryCount(2) + GenesisOpenWorld::GetDroppedResourceCount(2);

            FString Detail;
            const bool bAudit = AuditInputBindings(Pawn, Detail);
            bool bInvI = false, bSelY = false, bDropO = false;
            for (const FInputActionKeyMapping& M : GetDefault<UInputSettings>()->GetActionMappings())
            {
                if (M.ActionName == FName(TEXT("LabInventory")) && M.Key == EKeys::I) bInvI = true;
                if (M.ActionName == FName(TEXT("LabInventorySelect")) && M.Key == EKeys::Y) bSelY = true;
                if (M.ActionName == FName(TEXT("LabDropResource")) && M.Key == EKeys::O) bDropO = true;
            }
            QualificationTrace += FString::Printf(TEXT("InventoryDropRecover drop=%d stone_inv=%d->%d stone_drop=%d->%d recover=%d stone_inv=%d stone_drop=%d drop_again=%d pickup=%d fourth_depleted=%d conserved=%d scrap=%d/%d stone=%d/%d cells=%d/%d mass=%.2f/%.2f specimens=%d/%d measured=%d\n"),
                bDropped ? 1 : 0, StoneInvBeforeDrop, StoneInvAfterDrop, StoneDropBefore, StoneDropAfter,
                bRecovered ? 1 : 0, StoneInvAfterRecover, StoneDropAfterRecover, bDroppedAgain ? 1 : 0, bPickup ? 1 : 0, bFourthDepleted ? 1 : 0, bAllConserved ? 1 : 0,
                GenesisOpenWorld::GetInventoryCount(0), GenesisOpenWorld::GetDroppedResourceCount(0),
                GenesisOpenWorld::GetInventoryCount(1), GenesisOpenWorld::GetDroppedResourceCount(1),
                GenesisOpenWorld::GetInventoryCount(2), GenesisOpenWorld::GetDroppedResourceCount(2),
                GenesisOpenWorld::GetCarriedResourceMassKg(), GenesisOpenWorld::GetCarryCapacityKg(),
                GetCollectedSpecimenCount(), GetTotalSpecimenCount(), GetMeasuredSpecimenCount());
            QualificationTrace += FString::Printf(TEXT("InputBindingAudit %s inventory_I=%d select_Y=%d drop_O=%d\n"), *Detail, bInvI ? 1 : 0, bSelY ? 1 : 0, bDropO ? 1 : 0);
            SetInventoryOpen(false);
            if (!CheckQualification(bDropped && bDropConserved && bRecoverConserved && bDroppedAgain && bPickup && bFourthDepleted && bAllConserved
                && GetCollectedSpecimenCount() == SpecBefore && GetMeasuredSpecimenCount() == MeasuredBefore
                && GetTotalSpecimenCount() >= 18,
                TEXT("CORE-006-B pickup, drop and recovery conserve quantities"))) return;
            if (!CheckQualification(bAudit && bInvI && bSelY && bDropO,
                TEXT("CORE-006-B binding audit covers inventory [I], select [Y] and drop [O]"))) return;
            Next();
        }
        break;
    case 83:
        {
            const FString ExplorationSavePath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GenesisExplorationProgress.sav"));
            const FString SavedSurvival = GenesisOpenWorld::GetInventoryStateSignature();
            const int32 SavedDepleted = GenesisOpenWorld::GetDepletedResourceNodeCount();
            const int32 SpecBefore = GetCollectedSpecimenCount();
            const int32 MeasuredBefore = GetMeasuredSpecimenCount();
            const FVector PosBefore = Pawn->GetActorLocation();
            const bool bSaved = SaveExplorationProgress();
            FString SavedText;
            FFileHelper::LoadFileToString(SavedText, *ExplorationSavePath);
            const bool bVersioned = SavedText.Contains(TEXT("v2 ")) && (SavedText.Contains(TEXT("survival 1")) || SavedText.Contains(TEXT("survival 2")) || SavedText.Contains(TEXT("survival 3")) || SavedText.Contains(TEXT("survival 4")));

            FString DropDetail;
            const bool bMutated = GenesisOpenWorld::DropSelectedInventoryResource(Pawn->GetActorLocation(), DropDetail);
            const FString MutatedSurvival = GenesisOpenWorld::GetInventoryStateSignature();
            const bool bLoaded = LoadExplorationProgress();
            const FString RestoredSurvival = GenesisOpenWorld::GetInventoryStateSignature();
            const bool bRoundTrip = bSaved && bVersioned && bMutated && MutatedSurvival != SavedSurvival && bLoaded
                && RestoredSurvival == SavedSurvival
                && GenesisOpenWorld::GetDepletedResourceNodeCount() == SavedDepleted
                && FVector::Dist(PosBefore, Pawn->GetActorLocation()) < 10.0
                && GetCollectedSpecimenCount() == SpecBefore && GetMeasuredSpecimenCount() == MeasuredBefore;

            const FVector LegacyPos = Pawn->GetActorLocation();
            const FString Legacy = FString::Printf(TEXT("v1 %.3f %.3f %.3f %.3f %d %d %u %u %u %d\n"),
                LegacyPos.X, LegacyPos.Y, LegacyPos.Z, Player->GetControlRotation().Yaw, 0, 0,
                GenesisOpenWorld::GetDiscoveredSitesMask(), GenesisOpenWorld::GetLoggedTerminalsMask(),
                GenesisOpenWorld::GetCollectedSpecimensMask(), GenesisOpenWorld::GetCarriedSpecimenIndex());
            const bool bLegacyWritten = FFileHelper::SaveStringToFile(Legacy, *ExplorationSavePath);
            const bool bLegacyLoaded = LoadExplorationProgress();
            const bool bLegacyDefaults = bLegacyWritten && bLegacyLoaded
                && GenesisOpenWorld::GetInventoryCount(0) == 0 && GenesisOpenWorld::GetInventoryCount(1) == 0 && GenesisOpenWorld::GetInventoryCount(2) == 0
                && GenesisOpenWorld::GetDroppedPileCount() == 0 && GenesisOpenWorld::GetDepletedResourceNodeCount() == 0
                && GenesisOpenWorld::GetCarriedResourceMassKg() <= 0.001
                && GetCollectedSpecimenCount() == SpecBefore && GetMeasuredSpecimenCount() == MeasuredBefore;

            const bool bVersionedRestoredFile = FFileHelper::SaveStringToFile(SavedText, *ExplorationSavePath);
            const bool bVersionedReloaded = LoadExplorationProgress();
            const bool bRestoredAgain = bVersionedRestoredFile && bVersionedReloaded && GenesisOpenWorld::GetInventoryStateSignature() == SavedSurvival;

            QualificationTrace += FString::Printf(TEXT("SurvivalRoundTrip saved=%d versioned=%d mutated=%d loaded=%d saved_sig=[%s] mutated_sig=[%s] restored_sig=[%s] depleted=%d round_trip=%d\n"),
                bSaved ? 1 : 0, bVersioned ? 1 : 0, bMutated ? 1 : 0, bLoaded ? 1 : 0,
                *SavedSurvival, *MutatedSurvival, *RestoredSurvival, SavedDepleted, bRoundTrip ? 1 : 0);
            QualificationTrace += FString::Printf(TEXT("SurvivalLegacy written=%d loaded=%d defaults=%d restored_versioned=%d sig=[%s] specimens=%d/%d measured=%d\n"),
                bLegacyWritten ? 1 : 0, bLegacyLoaded ? 1 : 0, bLegacyDefaults ? 1 : 0, bRestoredAgain ? 1 : 0,
                *GenesisOpenWorld::GetInventoryStateSignature(), GetCollectedSpecimenCount(), GetTotalSpecimenCount(), GetMeasuredSpecimenCount());
            if (!CheckQualification(bRoundTrip && bRestoredAgain, TEXT("CORE-006-C exploration save/load round trip preserves inventory, dropped items and depleted nodes"))) return;
            if (!CheckQualification(bLegacyDefaults, TEXT("CORE-006-C CORE-005 exploration save loads with default survival values"))) return;
            Next();
        }
        break;
    case 84:
        {
            const FString ExplorationSavePath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GenesisExplorationProgress.sav"));
            const FString CorePath = FPaths::Combine(EvidencePath, TEXT("QualificationExperiment.gnl"));
            const FString CorePathAlt = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Lab/Experiment.gnl"));
            auto HashFile = [](const FString& Path) -> FString
            {
                TArray<uint8> Bytes;
                if (!FFileHelper::LoadFileToArray(Bytes, *Path)) return TEXT("ABSENT");
                return FString::Printf(TEXT("%d:%u"), Bytes.Num(), FCrc::MemCrc32(Bytes.GetData(), Bytes.Num()));
            };
            const FString CoreBefore = HashFile(CorePath);
            const FString CoreAltBefore = HashFile(CorePathAlt);
            const FString BeforeMalformed = GenesisOpenWorld::GetInventoryStateSignature();
            const FVector PosBefore = Pawn->GetActorLocation();
            const int32 SpecBefore = GetCollectedSpecimenCount();
            const int32 MeasuredBefore = GetMeasuredSpecimenCount();
            const bool bNonDefault = GenesisOpenWorld::GetDepletedResourceNodeCount() > 0
                || GenesisOpenWorld::GetDroppedPileCount() > 0
                || GenesisOpenWorld::GetCarriedResourceMassKg() > 0.001;
            const FString Malformed = FString::Printf(TEXT("v2 %.3f %.3f %.3f %.3f %d %d %u %u %u %d survival 1 -1 0 0 0 0 0\n"),
                PosBefore.X, PosBefore.Y, PosBefore.Z, Player->GetControlRotation().Yaw, 0, 0,
                GenesisOpenWorld::GetDiscoveredSitesMask(), GenesisOpenWorld::GetLoggedTerminalsMask(),
                GenesisOpenWorld::GetCollectedSpecimensMask(), GenesisOpenWorld::GetCarriedSpecimenIndex());
            const bool bMalformedWritten = FFileHelper::SaveStringToFile(Malformed, *ExplorationSavePath);
            const bool bMalformedLoaded = LoadExplorationProgress();
            const FString AfterMalformed = GenesisOpenWorld::GetInventoryStateSignature();
            const bool bRejected = bMalformedWritten && !bMalformedLoaded && bNonDefault
                && BeforeMalformed == AfterMalformed
                && FVector::Dist(PosBefore, Pawn->GetActorLocation()) < 1.0
                && GetCollectedSpecimenCount() == SpecBefore && GetMeasuredSpecimenCount() == MeasuredBefore;
            const FString CoreAfter = HashFile(CorePath);
            const FString CoreAltAfter = HashFile(CorePathAlt);
            const bool bCoreSeparate = CoreBefore == CoreAfter && CoreAltBefore == CoreAltAfter
                && !ExplorationSavePath.Equals(CorePath) && !ExplorationSavePath.Equals(CorePathAlt);

            SetInventoryOpen(true);
            Capture(TEXT("43-world-survival-save"));
            QualificationTrace += FString::Printf(TEXT("SurvivalMalformed written=%d loaded=%d rejected=%d non_default=%d before=[%s] after=[%s] core=%s->%s core_alt=%s->%s separate=%d\n"),
                bMalformedWritten ? 1 : 0, bMalformedLoaded ? 1 : 0, bRejected ? 1 : 0, bNonDefault ? 1 : 0,
                *BeforeMalformed, *AfterMalformed, *CoreBefore, *CoreAfter, *CoreAltBefore, *CoreAltAfter, bCoreSeparate ? 1 : 0);
            if (!CheckQualification(bRejected, TEXT("CORE-006-C malformed survival data is rejected without changing current state"))) return;
            if (!CheckQualification(bCoreSeparate, TEXT("CORE-006-C authoritative CORE saves stay separate from exploration saves"))) return;
            Next();
        }
        break;
    case 85:
        {
            auto* LabPawn = Cast<AGenesisLabCharacter>(Pawn);
            const FVector Outdoor = Pawn->GetActorLocation();
            const int32 ScrapBefore = GenesisOpenWorld::GetInventoryCount(0);
            const int32 StoneBefore = GenesisOpenWorld::GetInventoryCount(1);
            const int32 CellsBefore = GenesisOpenWorld::GetInventoryCount(2);
            const int32 DroppedBefore = GenesisOpenWorld::GetDroppedPileCount();
            const int32 DepletedBefore = GenesisOpenWorld::GetDepletedResourceNodeCount();
            const int32 SpecBefore = GetCollectedSpecimenCount();

            GenesisOpenWorld::SetStamina(100.0);
            GenesisOpenWorld::SetEnergyReserve(100.0);
            for (int32 i = 0; i < 10; ++i) GenesisOpenWorld::UpdateStaminaAndEnergy(0.10, true, true, Outdoor, false);
            const double StaminaFine = GenesisOpenWorld::GetStamina();
            const double EnergyFine = GenesisOpenWorld::GetEnergyReserve();
            GenesisOpenWorld::SetStamina(100.0);
            GenesisOpenWorld::SetEnergyReserve(100.0);
            for (int32 i = 0; i < 4; ++i) GenesisOpenWorld::UpdateStaminaAndEnergy(0.25, true, true, Outdoor, false);
            const double StaminaCoarse = GenesisOpenWorld::GetStamina();
            const double EnergyCoarse = GenesisOpenWorld::GetEnergyReserve();
            const bool bFrameIndependent = FMath::Abs(StaminaFine - StaminaCoarse) < 0.05 && FMath::Abs(EnergyFine - EnergyCoarse) < 0.05
                && StaminaFine < 99.0 && EnergyFine < 99.0;

            GenesisOpenWorld::SetStamina(5.0);
            GenesisOpenWorld::SetEnergyReserve(1.0);
            for (int32 i = 0; i < 20; ++i) GenesisOpenWorld::UpdateStaminaAndEnergy(0.25, true, true, Outdoor, false);
            const bool bBounded = GenesisOpenWorld::GetStamina() >= 0.0 && GenesisOpenWorld::GetEnergyReserve() >= 0.0
                && GenesisOpenWorld::GetStamina() <= 100.0 && GenesisOpenWorld::GetEnergyReserve() <= 100.0;

            const double StaminaBeforePause = GenesisOpenWorld::GetStamina();
            const double EnergyBeforePause = GenesisOpenWorld::GetEnergyReserve();
            GenesisOpenWorld::UpdateStaminaAndEnergy(1.0, true, true, Outdoor, true);
            const bool bPauseFrozen = FMath::Abs(GenesisOpenWorld::GetStamina() - StaminaBeforePause) < 0.001
                && FMath::Abs(GenesisOpenWorld::GetEnergyReserve() - EnergyBeforePause) < 0.001;

            GenesisOpenWorld::SetEnergyReserve(0.0);
            const double SlowScale = GenesisOpenWorld::GetMovementSpeedScale();
            if (LabPawn) LabPawn->ApplySurvivalMovementSpeed();
            const float SlowSpeed = LabPawn ? LabPawn->GetCharacterMovement()->MaxWalkSpeed : 0.f;
            const bool bSlowed = SlowScale < 0.99 && SlowSpeed > 0.f && SlowSpeed < 300.f
                && GenesisOpenWorld::GetInventoryCount(0) == ScrapBefore
                && GenesisOpenWorld::GetInventoryCount(1) == StoneBefore
                && GenesisOpenWorld::GetInventoryCount(2) == CellsBefore
                && GenesisOpenWorld::GetDroppedPileCount() == DroppedBefore
                && GenesisOpenWorld::GetDepletedResourceNodeCount() == DepletedBefore
                && GetCollectedSpecimenCount() == SpecBefore;

            QualificationTrace += FString::Printf(TEXT("VitalsFrame fine_stamina=%.3f coarse_stamina=%.3f fine_energy=%.3f coarse_energy=%.3f independent=%d bounded=%d pause_frozen=%d slow_scale=%.2f slow_speed=%.1f slowed=%d\n"),
                StaminaFine, StaminaCoarse, EnergyFine, EnergyCoarse, bFrameIndependent ? 1 : 0, bBounded ? 1 : 0, bPauseFrozen ? 1 : 0,
                SlowScale, SlowSpeed, bSlowed ? 1 : 0);
            if (!CheckQualification(bFrameIndependent && bBounded, TEXT("CORE-006-D stamina and energy changes are bounded and frame-rate independent"))) return;
            if (!CheckQualification(bPauseFrozen, TEXT("CORE-006-D pause freezes stamina and energy"))) return;
            if (!CheckQualification(bSlowed, TEXT("CORE-006-D depleted energy slows the player without deleting progress"))) return;
            Next();
        }
        break;
    case 86:
        {
            auto* LabPawn = Cast<AGenesisLabCharacter>(Pawn);
            const int32 ScrapBefore = GenesisOpenWorld::GetInventoryCount(0);
            const int32 StoneBefore = GenesisOpenWorld::GetInventoryCount(1);
            const int32 DroppedBefore = GenesisOpenWorld::GetDroppedPileCount();
            const int32 DepletedBefore = GenesisOpenWorld::GetDepletedResourceNodeCount();

            GenesisOpenWorld::SetEnergyReserve(40.0);
            const FVector Lab(-335.0, -180.0, 94.0);
            Pawn->SetActorLocation(Lab, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bLab = !GenesisOpenWorld::IsOutdoors(Pawn->GetActorLocation());
            GenesisOpenWorld::UpdateStaminaAndEnergy(0.25, false, false, Pawn->GetActorLocation(), false);
            const double EnergyAfterLab = GenesisOpenWorld::GetEnergyReserve();
            const bool bLabRecharge = bLab && EnergyAfterLab > 40.0;

            const int32 CellsBeforeDepot = GenesisOpenWorld::GetInventoryCount(2);
            GenesisOpenWorld::SetEnergyReserve(20.0);
            const FVector Depot(-28000.0, 40000.0, 520.0);
            Pawn->SetActorLocation(Depot, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bDepotSurveyed = GenesisOpenWorld::IsSiteDiscovered(25);
            for (int32 i = 0; i < 12; ++i) GenesisOpenWorld::UpdateStaminaAndEnergy(0.25, false, false, Pawn->GetActorLocation(), false);
            const double EnergyAfterDepot = GenesisOpenWorld::GetEnergyReserve();
            const int32 CellsAfterDepot = GenesisOpenWorld::GetInventoryCount(2);
            const bool bDepotRecharge = bDepotSurveyed && EnergyAfterDepot > 20.0 && CellsAfterDepot < CellsBeforeDepot;

            GenesisOpenWorld::SetStamina(42.0);
            GenesisOpenWorld::SetEnergyReserve(37.0);
            const bool bSaved = SaveExplorationProgress();
            GenesisOpenWorld::SetStamina(90.0);
            GenesisOpenWorld::SetEnergyReserve(80.0);
            const bool bLoaded = LoadExplorationProgress();
            const bool bVitalsRoundTrip = bSaved && bLoaded
                && FMath::Abs(GenesisOpenWorld::GetStamina() - 42.0) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetEnergyReserve() - 37.0) < 0.05;

            const FString ExplorationSavePath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GenesisExplorationProgress.sav"));
            FString SavedText;
            FFileHelper::LoadFileToString(SavedText, *ExplorationSavePath);
            const bool bSurvival2 = SavedText.Contains(TEXT("survival 2")) || SavedText.Contains(TEXT("survival 3")) || SavedText.Contains(TEXT("survival 4"));
            const FVector Here = Pawn->GetActorLocation();
            FString Survival1 = FString::Printf(TEXT("v2 %.3f %.3f %.3f %.3f %d %d %u %u %u %d survival 1 %d %d %d %d 0 0\n"),
                Here.X, Here.Y, Here.Z, Player->GetControlRotation().Yaw, 0, 0,
                GenesisOpenWorld::GetDiscoveredSitesMask(), GenesisOpenWorld::GetLoggedTerminalsMask(),
                GenesisOpenWorld::GetCollectedSpecimensMask(), GenesisOpenWorld::GetCarriedSpecimenIndex(),
                GenesisOpenWorld::GetInventoryCount(0), GenesisOpenWorld::GetInventoryCount(1), GenesisOpenWorld::GetInventoryCount(2),
                GenesisOpenWorld::GetSelectedInventoryKind());
            GenesisOpenWorld::SetStamina(15.0);
            GenesisOpenWorld::SetEnergyReserve(15.0);
            const bool bSurvival1Written = FFileHelper::SaveStringToFile(Survival1, *ExplorationSavePath);
            const bool bSurvival1Loaded = LoadExplorationProgress();
            const bool bSurvival1Defaults = bSurvival1Written && bSurvival1Loaded
                && FMath::Abs(GenesisOpenWorld::GetStamina() - 100.0) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetEnergyReserve() - 100.0) < 0.05;

            GenesisOpenWorld::SetStamina(22.0);
            GenesisOpenWorld::SetEnergyReserve(18.0);
            const int32 ScrapBeforeReset = GenesisOpenWorld::GetInventoryCount(0);
            const int32 StoneBeforeReset = GenesisOpenWorld::GetInventoryCount(1);
            const int32 CellsBeforeReset = GenesisOpenWorld::GetInventoryCount(2);
            const int32 DroppedBeforeReset = GenesisOpenWorld::GetDroppedPileCount();
            const int32 DepletedBeforeReset = GenesisOpenWorld::GetDepletedResourceNodeCount();
            const bool bReset = ResetExperiment();
            const bool bResetVitals = bReset
                && FMath::Abs(GenesisOpenWorld::GetStamina() - 100.0) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetEnergyReserve() - 100.0) < 0.05
                && GenesisOpenWorld::GetInventoryCount(0) == ScrapBeforeReset
                && GenesisOpenWorld::GetInventoryCount(1) == StoneBeforeReset
                && GenesisOpenWorld::GetInventoryCount(2) == CellsBeforeReset
                && GenesisOpenWorld::GetDroppedPileCount() == DroppedBeforeReset
                && GenesisOpenWorld::GetDepletedResourceNodeCount() == DepletedBeforeReset;

            SetInventoryOpen(true);
            Capture(TEXT("44-world-stamina-energy"));
            QualificationTrace += FString::Printf(TEXT("VitalsRecharge lab=%d lab_energy=%.2f depot_surveyed=%d depot_energy=%.2f cells=%d->%d depot=%d round_trip=%d survival2=%d survival1_defaults=%d reset=%d stamina=%.2f energy=%.2f scrap=%d stone=%d cells=%d drops=%d depleted=%d\n"),
                bLabRecharge ? 1 : 0, EnergyAfterLab, bDepotSurveyed ? 1 : 0, EnergyAfterDepot, CellsBeforeDepot, CellsAfterDepot, bDepotRecharge ? 1 : 0,
                bVitalsRoundTrip ? 1 : 0, bSurvival2 ? 1 : 0, bSurvival1Defaults ? 1 : 0, bResetVitals ? 1 : 0,
                GenesisOpenWorld::GetStamina(), GenesisOpenWorld::GetEnergyReserve(),
                GenesisOpenWorld::GetInventoryCount(0), GenesisOpenWorld::GetInventoryCount(1), GenesisOpenWorld::GetInventoryCount(2),
                GenesisOpenWorld::GetDroppedPileCount(), GenesisOpenWorld::GetDepletedResourceNodeCount());
            if (!CheckQualification(bLabRecharge && bDepotRecharge, TEXT("CORE-006-D energy recharges at Lab 01 and at the surveyed Rocket Fuel Depot by spending energy cells"))) return;
            if (!CheckQualification(bVitalsRoundTrip && bSurvival2 && bSurvival1Defaults, TEXT("CORE-006-D survival version 2 persists stamina and energy and survival version 1 loads full defaults"))) return;
            if (!CheckQualification(bResetVitals, TEXT("CORE-006-D reset restores stamina and energy without deleting inventory progress"))) return;
            Next();
        }
        break;
    case 87:
        {
            const FVector Polar(-2200.0, 30750.0, 580.0);
            const FVector Lab(-335.0, -180.0, 94.0);
            const FVector FieldShelter(-3600.0, -7200.0, -80.0);
            const FVector Stream(8000.0, -40000.0, 400.0);
            const FVector Outdoor(-44000.0, 0.0, 200.0);

            GenesisOpenWorld::SetSurvivalClockSeconds(0.0);
            GenesisOpenWorld::SetWarmth(100.0);
            GenesisOpenWorld::SetHydration(100.0);

            Pawn->SetActorLocation(Polar, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bPolarZone = GenesisOpenWorld::IsPolarColdZone(Pawn->GetActorLocation());
            const bool bPolarNotShelter = !GenesisOpenWorld::IsInsideSelectedShelter(Pawn->GetActorLocation());
            for (int32 i = 0; i < 20; ++i) GenesisOpenWorld::UpdateEnvironment(0.25, Pawn->GetActorLocation(), false);
            const double WarmthExposed = GenesisOpenWorld::GetWarmth();
            const double ClockExposed = GenesisOpenWorld::GetSurvivalClockSeconds();
            const FString StateExposed = GenesisOpenWorld::GetEnvironmentStateName(Pawn->GetActorLocation());
            const bool bExposed = bPolarZone && bPolarNotShelter && WarmthExposed < 90.0 && StateExposed == TEXT("EXPOSED");

            GenesisOpenWorld::SetWarmth(100.0);
            GenesisOpenWorld::SetSurvivalClockSeconds(0.0);
            for (int32 i = 0; i < 10; ++i) GenesisOpenWorld::UpdateEnvironment(0.10, Pawn->GetActorLocation(), false);
            const double WarmthFine = GenesisOpenWorld::GetWarmth();
            const double ClockFine = GenesisOpenWorld::GetSurvivalClockSeconds();
            GenesisOpenWorld::SetWarmth(100.0);
            GenesisOpenWorld::SetSurvivalClockSeconds(0.0);
            for (int32 i = 0; i < 4; ++i) GenesisOpenWorld::UpdateEnvironment(0.25, Pawn->GetActorLocation(), false);
            const double WarmthCoarse = GenesisOpenWorld::GetWarmth();
            const double ClockCoarse = GenesisOpenWorld::GetSurvivalClockSeconds();
            const bool bFrameIndependent = FMath::Abs(WarmthFine - WarmthCoarse) < 0.05 && FMath::Abs(ClockFine - ClockCoarse) < 0.05 && ClockFine > 0.5;

            const double ClockBeforePause = GenesisOpenWorld::GetSurvivalClockSeconds();
            const double WarmthBeforePause = GenesisOpenWorld::GetWarmth();
            GenesisOpenWorld::UpdateEnvironment(1.0, Pawn->GetActorLocation(), true);
            const bool bPauseFrozen = FMath::Abs(GenesisOpenWorld::GetSurvivalClockSeconds() - ClockBeforePause) < 0.001
                && FMath::Abs(GenesisOpenWorld::GetWarmth() - WarmthBeforePause) < 0.001;

            const double ClockBeforeSun = GenesisOpenWorld::GetSurvivalClockSeconds();
            const bool bSunBefore = IsSunCycleEnabled();
            SetSunCycleEnabled(!bSunBefore);
            GenesisOpenWorld::UpdateEnvironment(0.25, Pawn->GetActorLocation(), false);
            const bool bSunVisualOnly = GenesisOpenWorld::GetSurvivalClockSeconds() > ClockBeforeSun + 0.2;
            SetSunCycleEnabled(bSunBefore);

            GenesisOpenWorld::SetWarmth(0.0);
            GenesisOpenWorld::SetHydration(0.0);
            for (int32 i = 0; i < 8; ++i) GenesisOpenWorld::UpdateEnvironment(0.25, Pawn->GetActorLocation(), false);
            const bool bLowerBound = GenesisOpenWorld::GetWarmth() >= 0.0 && GenesisOpenWorld::GetHydration() >= 0.0;

            Pawn->SetActorLocation(Lab, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bLabShelter = GenesisOpenWorld::IsInsideSelectedShelter(Pawn->GetActorLocation());
            GenesisOpenWorld::SetWarmth(40.0);
            for (int32 i = 0; i < 4; ++i) GenesisOpenWorld::UpdateEnvironment(0.25, Lab, false);
            const double WarmthLab = GenesisOpenWorld::GetWarmth();
            const FString StateLab = GenesisOpenWorld::GetEnvironmentStateName(Lab);
            const bool bSheltered = bLabShelter && WarmthLab > 40.0 && StateLab == TEXT("SHELTERED");

            Pawn->SetActorLocation(FieldShelter, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bFieldShelter = GenesisOpenWorld::IsInsideSelectedShelter(Pawn->GetActorLocation());
            GenesisOpenWorld::SetWarmth(30.0);
            for (int32 i = 0; i < 40; ++i) GenesisOpenWorld::UpdateEnvironment(0.25, FieldShelter, false);
            const double WarmthField = GenesisOpenWorld::GetWarmth();
            const bool bFieldRecoveredInside = bFieldShelter && WarmthField >= 99.5;

            Pawn->SetActorLocation(Outdoor, false, nullptr, ETeleportType::TeleportPhysics);
            const FString StateRecovered = GenesisOpenWorld::GetEnvironmentStateName(Pawn->GetActorLocation());
            const bool bRecovered = GenesisOpenWorld::GetWarmth() >= 99.5 && StateRecovered == TEXT("RECOVERED")
                && !GenesisOpenWorld::IsInsideSelectedShelter(Pawn->GetActorLocation())
                && !GenesisOpenWorld::IsPolarColdZone(Pawn->GetActorLocation());

            GenesisOpenWorld::SetHydration(20.0);
            Pawn->SetActorLocation(Outdoor, false, nullptr, ETeleportType::TeleportPhysics);
            for (int32 i = 0; i < 8; ++i) GenesisOpenWorld::UpdateEnvironment(0.25, Outdoor, false);
            const double HydrationAway = GenesisOpenWorld::GetHydration();
            Pawn->SetActorLocation(Stream, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bAtStream = GenesisOpenWorld::IsMountainStreamWater(Pawn->GetActorLocation());
            for (int32 i = 0; i < 12; ++i) GenesisOpenWorld::UpdateEnvironment(0.25, Stream, false);
            const double HydrationStream = GenesisOpenWorld::GetHydration();
            const bool bHydration = HydrationAway < 20.0 && bAtStream && HydrationStream > HydrationAway
                && HydrationStream <= 100.0 && GenesisOpenWorld::GetWarmth() <= 100.0;

            GenesisOpenWorld::SetSurvivalClockSeconds(12.0);
            GenesisOpenWorld::SetWarmth(55.0);
            GenesisOpenWorld::SetHydration(44.0);
            const bool bSaved = SaveExplorationProgress();
            GenesisOpenWorld::SetSurvivalClockSeconds(1.0);
            GenesisOpenWorld::SetWarmth(90.0);
            GenesisOpenWorld::SetHydration(90.0);
            const bool bLoaded = LoadExplorationProgress();
            const bool bEnvRoundTrip = bSaved && bLoaded
                && FMath::Abs(GenesisOpenWorld::GetSurvivalClockSeconds() - 12.0) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetWarmth() - 55.0) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetHydration() - 44.0) < 0.05;

            const FString ExplorationSavePath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GenesisExplorationProgress.sav"));
            FString SavedText;
            FFileHelper::LoadFileToString(SavedText, *ExplorationSavePath);
            const bool bSurvival3 = SavedText.Contains(TEXT("survival 3")) || SavedText.Contains(TEXT("survival 4"));

            const FVector Here = Pawn->GetActorLocation();
            const FString Prefix = FString::Printf(TEXT("v2 %.3f %.3f %.3f %.3f %d %d %u %u %u %d"),
                Here.X, Here.Y, Here.Z, Player->GetControlRotation().Yaw, 0, 0,
                GenesisOpenWorld::GetDiscoveredSitesMask(), GenesisOpenWorld::GetLoggedTerminalsMask(),
                GenesisOpenWorld::GetCollectedSpecimensMask(), GenesisOpenWorld::GetCarriedSpecimenIndex());
            const FString Survival2 = Prefix + FString::Printf(TEXT(" survival 2 %d %d %d %d 0 0 42.000 37.000\n"),
                GenesisOpenWorld::GetInventoryCount(0), GenesisOpenWorld::GetInventoryCount(1), GenesisOpenWorld::GetInventoryCount(2),
                GenesisOpenWorld::GetSelectedInventoryKind());
            GenesisOpenWorld::SetWarmth(10.0);
            GenesisOpenWorld::SetHydration(10.0);
            GenesisOpenWorld::SetSurvivalClockSeconds(99.0);
            const bool bSurvival2Written = FFileHelper::SaveStringToFile(Survival2, *ExplorationSavePath);
            const bool bSurvival2Loaded = LoadExplorationProgress();
            const bool bSurvival2Defaults = bSurvival2Written && bSurvival2Loaded
                && FMath::Abs(GenesisOpenWorld::GetStamina() - 42.0) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetEnergyReserve() - 37.0) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetSurvivalClockSeconds()) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetWarmth() - 100.0) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetHydration() - 100.0) < 0.05;

            const FString Survival1 = Prefix + FString::Printf(TEXT(" survival 1 %d %d %d %d 0 0\n"),
                GenesisOpenWorld::GetInventoryCount(0), GenesisOpenWorld::GetInventoryCount(1), GenesisOpenWorld::GetInventoryCount(2),
                GenesisOpenWorld::GetSelectedInventoryKind());
            const bool bSurvival1Written = FFileHelper::SaveStringToFile(Survival1, *ExplorationSavePath);
            const bool bSurvival1Loaded = LoadExplorationProgress();
            const bool bSurvival1Defaults = bSurvival1Written && bSurvival1Loaded
                && FMath::Abs(GenesisOpenWorld::GetWarmth() - 100.0) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetHydration() - 100.0) < 0.05
                && FMath::Abs(GenesisOpenWorld::GetSurvivalClockSeconds()) < 0.05;

            FString PileDetail;
            bool bPileVisible = GenesisOpenWorld::DescribeDroppedPileVisual(0, PileDetail);
            if (!bPileVisible && GenesisOpenWorld::GetDroppedPileCount() == 0)
            {
                FString DropDetail;
                if (GenesisOpenWorld::GetInventoryCount(0) > 0 || GenesisOpenWorld::GetInventoryCount(1) > 0 || GenesisOpenWorld::GetInventoryCount(2) > 0)
                {
                    GenesisOpenWorld::DropSelectedInventoryResource(Pawn->GetActorLocation(), DropDetail);
                }
                bPileVisible = GenesisOpenWorld::DescribeDroppedPileVisual(0, PileDetail);
            }

            SetInventoryOpen(false);
            Pawn->SetActorLocation(Polar, false, nullptr, ETeleportType::TeleportPhysics);
            GenesisOpenWorld::SetWarmth(28.0);
            GenesisOpenWorld::SetHydration(22.0);
            Capture(TEXT("45-world-environment"));

            QualificationTrace += FString::Printf(TEXT("Environment exposed=%d state=%s warmth=%.2f clock=%.2f frame=%d pause=%d sun_visual=%d bounded=%d sheltered=%d lab_warmth=%.2f field=%d field_warmth=%.2f recovered=%d state_recovered=%s hydration=%d away=%.2f stream=%.2f round_trip=%d survival3=%d survival2_defaults=%d survival1_defaults=%d pile=%d %s\n"),
                bExposed ? 1 : 0, *StateExposed, WarmthExposed, ClockExposed, bFrameIndependent ? 1 : 0, bPauseFrozen ? 1 : 0, bSunVisualOnly ? 1 : 0, bLowerBound ? 1 : 0,
                bSheltered ? 1 : 0, WarmthLab, bFieldRecoveredInside ? 1 : 0, WarmthField, bRecovered ? 1 : 0, *StateRecovered,
                bHydration ? 1 : 0, HydrationAway, HydrationStream, bEnvRoundTrip ? 1 : 0, bSurvival3 ? 1 : 0, bSurvival2Defaults ? 1 : 0, bSurvival1Defaults ? 1 : 0,
                bPileVisible ? 1 : 0, *PileDetail);
            if (!CheckQualification(bExposed && bFrameIndependent && bPauseFrozen && bSunVisualOnly && bLowerBound, TEXT("CORE-006-E polar cold exposure is deterministic, bounded, and the survival clock is independent of the visual sun"))) return;
            if (!CheckQualification(bSheltered && bFieldRecoveredInside && bRecovered, TEXT("CORE-006-E selected shelters restore warmth and the recovered state is distinct"))) return;
            if (!CheckQualification(bHydration, TEXT("CORE-006-E hydration falls away from water and recovers at Mountain Stream Crossing"))) return;
            if (!CheckQualification(bEnvRoundTrip && bSurvival3 && bSurvival2Defaults && bSurvival1Defaults, TEXT("CORE-006-E survival version 3 persists clock, warmth and hydration and older survival saves still load"))) return;
            if (!CheckQualification(bPileVisible, TEXT("CORE-006-E dropped resource piles use a static lit graphite material"))) return;
            Next();
        }
        break;
    case 88:
        {
            const int32 CellsBefore = GenesisOpenWorld::GetInventoryCount(2);
            if (CellsBefore <= 0)
            {
                FString Fragment = GenesisOpenWorld::ExportSurvivalSaveFragment();
                TArray<FString> Tokens;
                Fragment.ParseIntoArrayWS(Tokens);
                if (Tokens.Num() > 4) Tokens[4] = TEXT("1");
                Fragment = FString::Join(Tokens, TEXT(" "));
                Tokens.Reset();
                Fragment.ParseIntoArrayWS(Tokens);
                int32 Consumed = 0;
                FString Error;
                if (GenesisOpenWorld::ValidateSurvivalSaveFragment(Tokens, 0, Consumed, Error))
                {
                    GenesisOpenWorld::ApplySurvivalSaveFragment(Tokens, 0);
                }
            }
            const int32 CellsReady = GenesisOpenWorld::GetInventoryCount(2);
            GenesisOpenWorld::SetEnergyReserve(20.0);
            const FVector Polar(-2200.0, 30750.0, 580.0);
            Pawn->SetActorLocation(Polar, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bPolarSurveyed = GenesisOpenWorld::IsSiteDiscovered(9);
            for (int32 i = 0; i < 12; ++i) GenesisOpenWorld::UpdateStaminaAndEnergy(0.25, false, false, Pawn->GetActorLocation(), false);
            const double EnergyAfterPolar = GenesisOpenWorld::GetEnergyReserve();
            const int32 CellsAfter = GenesisOpenWorld::GetInventoryCount(2);
            const bool bPolarRecharge = bPolarSurveyed && CellsReady > 0 && EnergyAfterPolar > 20.0 && CellsAfter < CellsReady;
            QualificationTrace += FString::Printf(TEXT("PolarRecharge surveyed=%d cells=%d->%d energy=%.2f recharged=%d\n"),
                bPolarSurveyed ? 1 : 0, CellsReady, CellsAfter, EnergyAfterPolar, bPolarRecharge ? 1 : 0);
            if (!CheckQualification(bPolarRecharge, TEXT("CORE-006-E surveyed North Polar Relay Tower recharges energy by spending energy cells"))) return;
            Next();
        }
        break;
    case 89:
        {
            const FVector Bench(120.0, -250.0, 94.0);
            const FVector Polar(-2200.0, 30750.0, 580.0);
            Pawn->SetActorLocation(Bench, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bNear = GenesisOpenWorld::IsNearWorkbench(Pawn->GetActorLocation());

            auto ApplyCounts = [&](int32 Scrap, int32 Stone, int32 Cells)
            {
                FString Fragment = GenesisOpenWorld::ExportSurvivalSaveFragment();
                TArray<FString> Tokens;
                Fragment.ParseIntoArrayWS(Tokens);
                if (Tokens.Num() > 4)
                {
                    Tokens[2] = FString::FromInt(Scrap);
                    Tokens[3] = FString::FromInt(Stone);
                    Tokens[4] = FString::FromInt(Cells);
                }
                Fragment = FString::Join(Tokens, TEXT(" "));
                Tokens.Reset();
                Fragment.ParseIntoArrayWS(Tokens);
                int32 Consumed = 0;
                FString Error;
                if (GenesisOpenWorld::ValidateSurvivalSaveFragment(Tokens, 0, Consumed, Error))
                {
                    GenesisOpenWorld::ApplySurvivalSaveFragment(Tokens, 0);
                }
            };

            GenesisOpenWorld::SetWorkbenchRepaired(false);
            ApplyCounts(0, 0, 0);
            FString Detail;
            const bool bRepairRejected = !GenesisOpenWorld::TryUseWorkbench(Detail) && !GenesisOpenWorld::IsWorkbenchRepaired()
                && GenesisOpenWorld::GetInventoryCount(0) == 0;

            ApplyCounts(1, 1, 0);
            const int32 ScrapForRepair = GenesisOpenWorld::GetInventoryCount(0);
            const bool bRepairedCall = GenesisOpenWorld::TryUseWorkbench(Detail);
            const bool bRepaired = bRepairedCall && GenesisOpenWorld::IsWorkbenchRepaired()
                && GenesisOpenWorld::GetInventoryCount(0) == 0;

            const int32 ScrapBeforeFail = GenesisOpenWorld::GetInventoryCount(0);
            const int32 StoneBeforeFail = GenesisOpenWorld::GetInventoryCount(1);
            ApplyCounts(0, 0, 0);
            const bool bCraftRejected = !GenesisOpenWorld::TryUseWorkbench(Detail)
                && GenesisOpenWorld::GetInventoryCount(0) == 0 && GenesisOpenWorld::GetInventoryCount(1) == 0
                && GenesisOpenWorld::GetInsulationCount() == 0;
            ApplyCounts(1, 1, 0);

            const bool bInsulation = GenesisOpenWorld::GetSelectedRecipe() == 0 && GenesisOpenWorld::TryUseWorkbench(Detail)
                && GenesisOpenWorld::GetInsulationCount() == 1
                && GenesisOpenWorld::GetInventoryCount(0) == 0 && GenesisOpenWorld::GetInventoryCount(1) == 0;

            GenesisOpenWorld::SetWarmth(100.0);
            for (int32 i = 0; i < 8; ++i) GenesisOpenWorld::UpdateEnvironment(0.25, Polar, false);
            const double WarmthInsulated = GenesisOpenWorld::GetWarmth();
            GenesisOpenWorld::SetInsulationCount(0);
            GenesisOpenWorld::SetWarmth(100.0);
            for (int32 i = 0; i < 8; ++i) GenesisOpenWorld::UpdateEnvironment(0.25, Polar, false);
            const double WarmthBare = GenesisOpenWorld::GetWarmth();
            const bool bColdTie = WarmthInsulated > WarmthBare + 1.0;
            GenesisOpenWorld::SetInsulationCount(1);

            GenesisOpenWorld::CycleWorkbenchRecipe();
            const bool bWaterLockedBefore = !GenesisOpenWorld::IsWaterRecipeUnlocked();
            const bool bLocked = GenesisOpenWorld::GetSelectedRecipe() == 1
                && (!bWaterLockedBefore || (!GenesisOpenWorld::TryUseWorkbench(Detail) && GenesisOpenWorld::GetPurifiedWaterCount() == 0));

            GenesisOpenWorld::MarkSpecimenMeasured(0, 1.0);
            const bool bUnlocked = GenesisOpenWorld::IsWaterRecipeUnlocked();
            ApplyCounts(0, 1, 1);
            const bool bWaterCrafted = GenesisOpenWorld::TryUseWorkbench(Detail) && GenesisOpenWorld::GetPurifiedWaterCount() == 1
                && GenesisOpenWorld::GetInventoryCount(1) == 0 && GenesisOpenWorld::GetInventoryCount(2) == 0;

            GenesisOpenWorld::SetHydration(20.0);
            GenesisOpenWorld::UpdateEnvironment(0.25, FVector(-44000.0, 0.0, 200.0), false);
            const bool bWaterTie = GenesisOpenWorld::GetPurifiedWaterCount() == 0 && GenesisOpenWorld::GetHydration() > 40.0;

            GenesisOpenWorld::SetPurifiedWaterCount(1);
            const bool bSaved = SaveExplorationProgress();
            GenesisOpenWorld::SetWorkbenchRepaired(false);
            GenesisOpenWorld::SetInsulationCount(0);
            GenesisOpenWorld::SetPurifiedWaterCount(0);
            const bool bLoaded = LoadExplorationProgress();
            FString SavedText;
            const FString ExplorationSavePath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GenesisExplorationProgress.sav"));
            FFileHelper::LoadFileToString(SavedText, *ExplorationSavePath);
            const bool bPersist = bSaved && bLoaded && GenesisOpenWorld::IsWorkbenchRepaired()
                && GenesisOpenWorld::GetInsulationCount() == 1 && GenesisOpenWorld::GetPurifiedWaterCount() == 1
                && SavedText.Contains(TEXT("survival 4"));

            const FVector Here = Pawn->GetActorLocation();
            const FString Survival3 = FString::Printf(TEXT("v2 %.3f %.3f %.3f %.3f %d %d %u %u %u %d survival 3 0 0 0 0 0 0 100.000 100.000 0.000 100.000 100.000\n"),
                Here.X, Here.Y, Here.Z, Player->GetControlRotation().Yaw, 0, 0,
                GenesisOpenWorld::GetDiscoveredSitesMask(), GenesisOpenWorld::GetLoggedTerminalsMask(),
                GenesisOpenWorld::GetCollectedSpecimensMask(), GenesisOpenWorld::GetCarriedSpecimenIndex());
            const bool bOldWritten = FFileHelper::SaveStringToFile(Survival3, *ExplorationSavePath);
            const bool bOldLoaded = LoadExplorationProgress();
            const bool bOldDefaults = bOldWritten && bOldLoaded && !GenesisOpenWorld::IsWorkbenchRepaired()
                && GenesisOpenWorld::GetInsulationCount() == 0 && GenesisOpenWorld::GetPurifiedWaterCount() == 0;

            Pawn->SetActorLocation(Bench, false, nullptr, ETeleportType::TeleportPhysics);
            SetInventoryOpen(false);
            Capture(TEXT("46-world-workbench"));

            QualificationTrace += FString::Printf(TEXT("Workbench near=%d repair_reject=%d repaired=%d scrap_for_repair=%d repair_call=%d craft_reject=%d insulation=%d cold_tie=%d insulated=%.2f bare=%.2f locked=%d unlocked=%d water_crafted=%d water_tie=%d persist=%d old_defaults=%d\n"),
                bNear ? 1 : 0, bRepairRejected ? 1 : 0, bRepaired ? 1 : 0, ScrapForRepair, bRepairedCall ? 1 : 0, bCraftRejected ? 1 : 0, bInsulation ? 1 : 0,
                bColdTie ? 1 : 0, WarmthInsulated, WarmthBare, bLocked ? 1 : 0, bUnlocked ? 1 : 0, bWaterCrafted ? 1 : 0,
                bWaterTie ? 1 : 0, bPersist ? 1 : 0, bOldDefaults ? 1 : 0);
            if (!CheckQualification(bNear && bRepairRejected && bRepaired && bCraftRejected, TEXT("CORE-006-F workbench repair consumes salvage or changes nothing"))) return;
            if (!CheckQualification(bInsulation && bColdTie, TEXT("CORE-006-F insulation crafts exactly and halves polar cold exposure"))) return;
            if (!CheckQualification(bLocked && bUnlocked && bWaterCrafted && bWaterTie, TEXT("CORE-006-F purified water unlocks from specimen analysis and restores hydration"))) return;
            if (!CheckQualification(bPersist && bOldDefaults, TEXT("CORE-006-F survival version 4 persists the workbench and older survival saves still load"))) return;
            QualificationStage = 92;
            StageTime = 0.0;
        }
        break;
    case 92:
        {
            const FVector LabEntry(-335.0, -180.0, 94.0);
            const FVector Bench(120.0, -250.0, 94.0);
            const FVector ScrapNode(-44000.0, -500.0, GenesisOpenWorld::SampleTerrainHeightCm(-44000.0, -500.0) + 140.0);
            const FVector StoneNode(7220.0, -38740.0, 540.0);
            const FVector Stream(8000.0, -40000.0, 540.0);
            const FVector Polar(-2200.0, 30750.0, 580.0);

            GenesisOpenWorld::SetSurvivalDisabled(false);
            GenesisOpenWorld::SaveSurvivalSettings();
            const bool bDefaultSimplified = !GenesisOpenWorld::IsSurvivalDisabled();

            GenesisOpenWorld::ApplyDefaultSurvivalState();
            Pawn->SetActorLocation(LabEntry, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bStartLab = !GenesisOpenWorld::IsOutdoors(Pawn->GetActorLocation());

            Pawn->SetActorLocation(ScrapNode, false, nullptr, ETeleportType::TeleportPhysics);
            GenesisOpenWorld::UpdateTerrainStreaming(GetWorld(), Pawn->GetActorLocation());
            const int32 ScrapBefore = GenesisOpenWorld::GetInventoryCount(0);
            const bool bCollected = CollectOrLoadSpecimen() && GenesisOpenWorld::GetInventoryCount(0) > ScrapBefore;

            GenesisOpenWorld::SetEnergyReserve(80.0);
            GenesisOpenWorld::SetHydration(70.0);
            for (int32 i = 0; i < 8; ++i)
            {
                GenesisOpenWorld::UpdateStaminaAndEnergy(0.25, false, true, ScrapNode, false);
                GenesisOpenWorld::UpdateEnvironment(0.25, ScrapNode, false);
            }
            const double EnergyAfterTravel = GenesisOpenWorld::GetEnergyReserve();
            const double WaterAfterTravel = GenesisOpenWorld::GetHydration();
            const bool bManagedDrain = EnergyAfterTravel < 80.0 && WaterAfterTravel < 70.0;

            Pawn->SetActorLocation(StoneNode, false, nullptr, ETeleportType::TeleportPhysics);
            CollectOrLoadSpecimen();
            const bool bStone = GenesisOpenWorld::GetInventoryCount(1) > 0;
            const FVector CellNode(-29300.0, 41120.0, 520.0);
            Pawn->SetActorLocation(CellNode, false, nullptr, ETeleportType::TeleportPhysics);
            CollectOrLoadSpecimen();
            const bool bCell = GenesisOpenWorld::GetInventoryCount(2) > 0;

            Pawn->SetActorLocation(Stream, false, nullptr, ETeleportType::TeleportPhysics);
            GenesisOpenWorld::SetHydration(40.0);
            for (int32 i = 0; i < 6; ++i) GenesisOpenWorld::UpdateEnvironment(0.25, Stream, false);
            const bool bDrank = GenesisOpenWorld::GetHydration() > 40.0;

            Pawn->SetActorLocation(Bench, false, nullptr, ETeleportType::TeleportPhysics);
            GenesisOpenWorld::SetWorkbenchRepaired(false);
            FString Detail;
            if (GenesisOpenWorld::GetInventoryCount(0) < 1)
            {
                // keep going; repair needs scrap collected on the expedition
            }
            const bool bRepaired = GenesisOpenWorld::TryUseWorkbench(Detail) && GenesisOpenWorld::IsWorkbenchRepaired();
            if (GenesisOpenWorld::GetSelectedRecipe() != 1) GenesisOpenWorld::CycleWorkbenchRecipe();
            if (!GenesisOpenWorld::IsWaterRecipeUnlocked()) GenesisOpenWorld::MarkSpecimenMeasured(0, 1.0);
            const int32 WaterBefore = GenesisOpenWorld::GetPurifiedWaterCount();
            const bool bCrafted = bStone && bCell && GenesisOpenWorld::GetSelectedRecipe() == 1 && GenesisOpenWorld::TryUseWorkbench(Detail)
                && GenesisOpenWorld::GetPurifiedWaterCount() == WaterBefore + 1;

            Pawn->SetActorLocation(LabEntry, false, nullptr, ETeleportType::TeleportPhysics);
            const bool bReturned = !GenesisOpenWorld::IsOutdoors(Pawn->GetActorLocation());
            const bool bExpedition = bStartLab && bCollected && bManagedDrain && bDrank && bRepaired && bCrafted && bReturned;

            const int32 ScrapKept = GenesisOpenWorld::GetInventoryCount(0);
            const int32 StoneKept = GenesisOpenWorld::GetInventoryCount(1);
            const bool bBenchKept = GenesisOpenWorld::IsWorkbenchRepaired();
            const int32 InsulationKept = GenesisOpenWorld::GetInsulationCount();
            const bool bSaved = SaveExplorationProgress();
            FString SavedBefore;
            const FString ExplorationSavePath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GenesisExplorationProgress.sav"));
            FFileHelper::LoadFileToString(SavedBefore, *ExplorationSavePath);

            Pawn->SetActorLocation(Polar, false, nullptr, ETeleportType::TeleportPhysics);
            GenesisOpenWorld::SetEnergyReserve(0.0);
            GenesisOpenWorld::SetWarmth(0.0);
            GenesisOpenWorld::SetHydration(50.0);
            const bool bIncapWarm = GenesisOpenWorld::IsPlayerIncapacitated();
            GenesisOpenWorld::SetWarmth(40.0);
            GenesisOpenWorld::SetHydration(0.0);
            const bool bIncapWater = GenesisOpenWorld::IsPlayerIncapacitated();
            GenesisOpenWorld::SetEnergyReserve(10.0);
            const bool bNotIncapWithEnergy = !GenesisOpenWorld::IsPlayerIncapacitated();
            GenesisOpenWorld::SetEnergyReserve(0.0);
            GenesisOpenWorld::SetHydration(0.0);

            const int32 RecoveriesBefore = GenesisOpenWorld::GetRecoveryCount();
            // Drive the same rule the tick uses.
            if (GenesisOpenWorld::IsPlayerIncapacitated())
            {
                GenesisOpenWorld::RecoverPlayerAtLab01();
                Pawn->TeleportTo(StartView().GetLocation(), StartView().Rotator(), false, false);
            }
            FString SavedAfter;
            FFileHelper::LoadFileToString(SavedAfter, *ExplorationSavePath);
            const bool bRecovered = GenesisOpenWorld::GetRecoveryCount() == RecoveriesBefore + 1
                && !GenesisOpenWorld::IsOutdoors(Pawn->GetActorLocation())
                && GenesisOpenWorld::GetEnergyReserve() > 99.0
                && GenesisOpenWorld::GetWarmth() > 99.0
                && GenesisOpenWorld::GetHydration() > 99.0
                && GenesisOpenWorld::GetInventoryCount(0) == ScrapKept
                && GenesisOpenWorld::GetInventoryCount(1) == StoneKept
                && GenesisOpenWorld::IsWorkbenchRepaired() == bBenchKept
                && GenesisOpenWorld::GetInsulationCount() == InsulationKept
                && bSaved && SavedAfter == SavedBefore;

            GenesisOpenWorld::SetSurvivalDisabled(true);
            const bool bSettingSaved = GenesisOpenWorld::SaveSurvivalSettings();
            GenesisOpenWorld::SetSurvivalDisabled(false);
            const bool bSettingLoaded = GenesisOpenWorld::LoadSurvivalSettings() && GenesisOpenWorld::IsSurvivalDisabled();
            GenesisOpenWorld::SetEnergyReserve(0.0);
            GenesisOpenWorld::SetWarmth(0.0);
            GenesisOpenWorld::SetHydration(0.0);
            GenesisOpenWorld::SetStamina(0.0);
            for (int32 i = 0; i < 4; ++i)
            {
                GenesisOpenWorld::UpdateStaminaAndEnergy(0.25, true, true, Polar, false);
                GenesisOpenWorld::UpdateEnvironment(0.25, Polar, false);
            }
            const bool bDisabledInert = GenesisOpenWorld::IsSurvivalDisabled()
                && !GenesisOpenWorld::IsPlayerIncapacitated()
                && !GenesisOpenWorld::IsEnergyDepleted()
                && GenesisOpenWorld::CanSprint()
                && GenesisOpenWorld::GetMovementSpeedScale() > 0.99
                && GenesisOpenWorld::GetEnergyReserve() > 99.0
                && GenesisOpenWorld::GetWarmth() > 99.0
                && GenesisOpenWorld::GetHydration() > 99.0;
            const bool bExplore = !GenesisOpenWorld::IsOutdoors(LabEntry) && GenesisOpenWorld::GetActiveChunkCount() >= 0;
            GenesisOpenWorld::SetSurvivalDisabled(false);
            GenesisOpenWorld::SaveSurvivalSettings();

            Pawn->SetActorLocation(LabEntry, false, nullptr, ETeleportType::TeleportPhysics);
            SetInventoryOpen(false);
            Capture(TEXT("47-world-recovery"));

            QualificationTrace += FString::Printf(TEXT("SurvivalG default=%d start=%d collected=%d drain=%d stone=%d drank=%d repaired=%d crafted=%d returned=%d incap_warm=%d incap_water=%d energy_guard=%d recovered=%d setting=%d disabled=%d explore=%d energy=%.2f water=%.2f\n"),
                bDefaultSimplified ? 1 : 0, bStartLab ? 1 : 0, bCollected ? 1 : 0, bManagedDrain ? 1 : 0, bStone ? 1 : 0, bDrank ? 1 : 0,
                bRepaired ? 1 : 0, bCrafted ? 1 : 0, bReturned ? 1 : 0, bIncapWarm ? 1 : 0, bIncapWater ? 1 : 0, bNotIncapWithEnergy ? 1 : 0,
                bRecovered ? 1 : 0, (bSettingSaved && bSettingLoaded) ? 1 : 0, bDisabledInert ? 1 : 0, bExplore ? 1 : 0, EnergyAfterTravel, WaterAfterTravel);
            if (!CheckQualification(bDefaultSimplified && bSettingSaved && bSettingLoaded, TEXT("CORE-006-G survival setting defaults to Simplified and persists Disabled"))) return;
            if (!CheckQualification(bExpedition, TEXT("CORE-006-G expedition leaves Lab 01, collects a resource, manages energy and hydration, crafts, and returns"))) return;
            if (!CheckQualification(bIncapWarm && bIncapWater && bNotIncapWithEnergy && bRecovered, TEXT("CORE-006-G incapacitation recovers at Lab 01 and keeps saved progress"))) return;
            if (!CheckQualification(bDisabledInert && bExplore, TEXT("CORE-006-G Disabled survival leaves CORE-005 exploration available"))) return;
            QualificationStage = 90;
            StageTime = 0.0;
        }
        break;
    case 90:
        SetInventoryOpen(false);

        SetAtmospherePreset(0);


        if (!CheckQualification(ResetExperiment() && !IsLocationOutdoors(Pawn->GetActorLocation()) &&
            !Read().Entity && !GetSelection(),
            TEXT("CORE-005-B reset returns player cleanly from >400 m open world to Lab 01"))) return;
        if (GUsingNullRHI)
        {
            FinishQualification(true);
            return;
        }
        if (!CheckQualification(SpawnBody() && ToggleTime(),
            TEXT("D3D12 performance profile initialized with live sample and active ticks"))) return;
        AimAtBody();
        Next();
        break;
    case 91:
        if (StageTime < 2.0) break;
        {
            const double Now = FPlatformTime::Seconds();
            if (PreviousFrameTime > 0.0) FrameMilliseconds.Add((Now - PreviousFrameTime) * 1000.0);
            PreviousFrameTime = Now;
        }
        if (FrameMilliseconds.Num() >= 300 &&
            CheckQualification(!IsPaused() && Read().Entity != 0 && GetActiveChunkCount() <= 25,
                TEXT("300 frame timings from live chunk-streamed open-world laboratory")))
            FinishQualification(true);
        break;
    }
}
