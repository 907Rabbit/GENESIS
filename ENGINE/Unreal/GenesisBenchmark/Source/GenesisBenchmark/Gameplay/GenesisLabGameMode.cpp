#include "GenesisLabGameMode.h"
#include "GenesisLabCharacter.h"
#include "GenesisLabDualShock3.h"
#include "GenesisLabHUD.h"
#include "GenesisOpenWorldBuilder.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/PointLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
constexpr int32 MaxSlotBytes = 256 * 1024;
constexpr uint32 SlotMagic = 0x314C4E47;
constexpr double RailLimitMetres = 10.8;
constexpr double LabTickSeconds = .001;

UMaterialInterface* Graphite(const TCHAR* Name)
{
    return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(
        TEXT("/Game/GenesisGraphite/Materials/MI_Graphite_%s.MI_Graphite_%s"), Name, Name));
}

void WriteText(FMemoryWriter& Writer, const FString& Text)
{
    const FTCHARToUTF8 Encoded(*Text);
    int32 Size = Encoded.Length();
    Writer << Size;
    Writer.Serialize(const_cast<ANSICHAR*>(Encoded.Get()), Size);
}

bool ReadText(FMemoryReader& Reader, FString& Text)
{
    int32 Size = 0;
    Reader << Size;
    if (Size <= 0 || Size > Reader.TotalSize() - Reader.Tell() || Reader.IsError()) return false;
    TArray<ANSICHAR> Bytes;
    Bytes.SetNumUninitialized(Size + 1);
    Reader.Serialize(Bytes.GetData(), Size);
    Bytes[Size] = 0;
    for (int32 Index = 0; Index < Size; ++Index)
        if (uint8(Bytes[Index]) == 0 || uint8(Bytes[Index]) > 127) return false;
    Text = UTF8_TO_TCHAR(Bytes.GetData());
    return !Reader.IsError();
}
}

AGenesisLabGameMode::AGenesisLabGameMode()
{
    DefaultPawnClass = AGenesisLabCharacter::StaticClass();
    HUDClass = AGenesisLabHUD::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
}

FTransform AGenesisLabGameMode::StartView()
{
    return FTransform(FRotator(0, 12, 0), FVector(-335, -180, 94));
}

void AGenesisLabGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    Start = GetWorld()->SpawnActor<APlayerStart>(StartView().GetLocation(), StartView().Rotator());
        SetGraphicsPreset(false); // Default: PERFORMANCE (~100+ FPS on Iris Xe)
    BuildLaboratory();
}

AActor* AGenesisLabGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
    return Start ? Start.Get() : Super::ChoosePlayerStart_Implementation(Player);
}

void AGenesisLabGameMode::BeginPlay()
{
    Super::BeginPlay();
    if (GEngine)
    {
        bPreviousScreenMessages = GEngine->bEnableOnScreenDebugMessages;
        GEngine->bEnableOnScreenDebugMessages = false;
    }
    SavePath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Lab/Experiment.gnl"));
    if (FParse::Value(FCommandLine::Get(), TEXT("GenesisLabEvidence="), EvidencePath))
    {
        IFileManager::Get().MakeDirectory(*EvidencePath, true);
        SavePath = FPaths::Combine(EvidencePath, TEXT("QualificationExperiment.gnl"));
    }
    // CORE-006-G: survival mode persists in GenesisSurvivalSettings.sav. Missing file means Simplified.
    GenesisOpenWorld::LoadSurvivalSettings();
    Host = GetWorld()->SpawnActor<AGenesisSimulationHost>();
    if (Host)
    {
        Lease = Host->AcquireControlledAdvancement();
        if (Lease && Host->ConfigureLab(Lease))
        {
            Host->SimulationProxy->SetMaterial(0, Steel);
            UE_LOG(LogTemp, Display, TEXT("CORE004_A laboratory ready"));
            return;
        }
        if (Lease) Host->ReleaseControlledAdvancement(Lease);
        Host->Destroy();
        Host = nullptr;
        Lease = 0;
    }
    bFaulted = true;
    Message = TEXT("The authoritative simulation could not start.");
    UE_LOG(LogTemp, Error, TEXT("CORE004_A laboratory initialization failed"));
}

void AGenesisLabGameMode::EndPlay(EEndPlayReason::Type Reason)
{
    GenesisOpenWorld::ResetStreamingState();
    if (IsValid(Host) && Lease)
    {
        const bool bReleased = Host->ReleaseControlledAdvancement(Lease);
        UE_LOG(LogTemp, Display, TEXT("CORE004_A lease released=%d"), bReleased);
        Host->Destroy();
    }
    Host = nullptr;
    Lease = 0;
    if (GEngine) GEngine->bEnableOnScreenDebugMessages = bPreviousScreenMessages;
    Super::EndPlay(Reason);
}

void AGenesisLabGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bSunCycleEnabled)
    {
        SunCyclePhase += DeltaSeconds * 0.45;
        LastSunPitchDeg = GenesisOpenWorld::UpdateVisualSunCycle(WorldSun.Get(), SunCyclePhase);
    }
    if (IsReady() && !IsPaused())
    {
        const uint64 Tick = Read().Tick;
        const uint64 Target = TravelTarget();
        if (Target == Tick)
        {
            PauseAtTravelLimit();
        }
        else
        {
            const auto Result = Host->AdvanceControlledFrame(Lease, Tick, Target, DeltaSeconds);
            using EAdvance = AGenesisSimulationHost::EControlledAdvance;
            if (Result != EAdvance::Advanced && Result != EAdvance::WaitingForTime)
            {
                bFaulted = true;
                Message = FString::Printf(TEXT("Simulation stopped at tick %llu (code %d)."), Read().Tick, int32(Result));
                UE_LOG(LogTemp, Error, TEXT("CORE004_A %s"), *Message);
                Host->ReleaseControlledAdvancement(Lease);
                Lease = 0;
            }
            else PauseAtTravelLimit();
        }
    }
    if (auto* Player = GetWorld()->GetFirstPlayerController())
    {
        if (APawn* Pawn = Player->GetPawn())
        {
            // CORE-006-D: stamina and energy freeze while the simulation is paused or the pause menu is open.
            // Reset restores both to full and does not delete inventory, dropped items or depleted nodes.
            auto* LabPawn = Cast<AGenesisLabCharacter>(Pawn);
            const bool bSprinting = LabPawn && LabPawn->IsSprintHeld();
            const bool bMoving = Pawn->GetVelocity().SizeSquared2D() > 25.0;
            const bool bFrozen = IsPaused() || IsMenuOpen();
            GenesisOpenWorld::UpdateStaminaAndEnergy(DeltaSeconds, bSprinting, bMoving, Pawn->GetActorLocation(), bFrozen);
            // CORE-006-E: explicit survival clock. [L] only changes the visual sun and does not drive this clock.
            GenesisOpenWorld::UpdateEnvironment(DeltaSeconds, Pawn->GetActorLocation(), bFrozen);
            // CORE-006-G: Simplified only. Incapacitated when energy is depleted and warmth or hydration is 0.
            // Recovery returns the player to the Lab 01 entry and restores meters. Saved progress is not rewritten.
            if (!bFrozen && GenesisOpenWorld::IsPlayerIncapacitated())
            {
                const FString ProgressPath = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GenesisExplorationProgress.sav"));
                FString SavedBefore;
                const bool bHadSave = FFileHelper::LoadFileToString(SavedBefore, *ProgressPath);
                GenesisOpenWorld::RecoverPlayerAtLab01();
                if (LabPawn)
                {
                    LabPawn->GetCharacterMovement()->StopMovementImmediately();
                    LabPawn->TeleportTo(StartView().GetLocation(), StartView().Rotator(), false, false);
                    Player->SetControlRotation(StartView().Rotator());
                    LabPawn->ApplySurvivalMovementSpeed();
                }
                FString SavedAfter;
                const bool bStillSave = FFileHelper::LoadFileToString(SavedAfter, *ProgressPath);
                if (bHadSave && (!bStillSave || SavedAfter != SavedBefore))
                {
                    Message = TEXT("Recovery warning: exploration save changed");
                }
                else
                {
                    Message = TEXT("Incapacitated. Recovered at Lab 01. Saved progress kept.");
                }
            }
            if (LabPawn) LabPawn->ApplySurvivalMovementSpeed();
            GenesisOpenWorld::UpdateTerrainStreaming(GetWorld(), Pawn->GetActorLocation());
            FString SurveyNote;
            GenesisOpenWorld::UpdateDiscovery(Pawn->GetActorLocation(), SurveyNote);
            if (!SurveyNote.IsEmpty())
            {
                Message = SurveyNote;
                DiscoveryToast = SurveyNote;
                DiscoveryToastUntil = GetWorld()->GetTimeSeconds() + 4.5;
            }
        }
    }
    SyncFieldProxy();
        if (!EvidencePath.IsEmpty()) TickQualification(DeltaSeconds);
    GenesisLabPollDualShock3();
}

bool AGenesisLabGameMode::IsDiscoveryToastVisible() const
{
    return !DiscoveryToast.IsEmpty() && GetWorld() && GetWorld()->GetTimeSeconds() <= DiscoveryToastUntil;
}

AGenesisSimulationHost::FLabReading AGenesisLabGameMode::Read() const
{
    return Host ? Host->ReadLab() : AGenesisSimulationHost::FLabReading{};
}

bool AGenesisLabGameMode::Reply(bool bAccepted, const TCHAR* Accepted, const TCHAR* Rejected)
{
    Message = bAccepted ? Accepted : Rejected;
    return bAccepted;
}

bool AGenesisLabGameMode::Select(APlayerController* Player)
{
    Selection = 0;
    if (IsReady() && Player && Player->GetPawn())
    {
        FVector Eye;
        FRotator Look;
        Player->GetPlayerViewPoint(Eye, Look);
        FCollisionQueryParams Params(SCENE_QUERY_STAT(LabSelection), false, Player->GetPawn());
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Look.Vector() * 1600.0, ECC_Visibility, Params) &&
            (Hit.GetComponent() == Host->SimulationProxy || (FieldProxy && Hit.GetComponent() == FieldProxy)))
            Selection = Read().Entity;
    }
    return Reply(Selection != 0, TEXT("Body selected. F applies the calibrated impulse."), TEXT("Aim at the sphere and try again."));
}

void AGenesisLabGameMode::ClearSelection()
{
    Selection = 0;
    Message = TEXT("Selection released.");
}

bool AGenesisLabGameMode::SpawnBody()
{
    return Reply(IsReady() && Host->SpawnLabBody(Lease, SpawnMass),
        TEXT("Body created at the zero line. Aim and select it."), TEXT("The rail already holds a body, or the host is unavailable."));
}

bool AGenesisLabGameMode::ApplyImpulse()
{
    return Reply(IsReady() && Selection && Host->ImpulseLabBody(Lease, Selection),
        TEXT("Applied +1.00 N s along the rail."), TEXT("Impulse refused. Select a live body within the rail's operating range."));
}

bool AGenesisLabGameMode::RemoveBody()
{
    if (!IsReady() || !Selection || !Host->RemoveLabBody(Lease, Selection))
        return Reply(false, TEXT(""), TEXT("Select the body before removing it."));
    Selection = 0;
    return Reply(true, TEXT("Body removed from the simulation."), TEXT(""));
}

bool AGenesisLabGameMode::ResetExperiment()
{
    if (!IsReady()) return Reply(false, TEXT(""), TEXT("Simulation host unavailable."));
    const uint64 Entity = Read().Entity;
    if (Entity && !Host->RemoveLabBody(Lease, Entity))
        return Reply(false, TEXT(""), TEXT("Reset failed. The experiment is still intact."));
    Selection = 0;
    if (auto* Player = GetWorld()->GetFirstPlayerController())
        if (auto* Pawn = Cast<AGenesisLabCharacter>(Player->GetPawn()))
        {
            Pawn->GetCharacterMovement()->StopMovementImmediately();
            Pawn->SprintReleased();
            GenesisOpenWorld::RestoreVitalsToFull();
            Pawn->TeleportTo(StartView().GetLocation(), StartView().Rotator(), false, false);
            Player->SetControlRotation(StartView().Rotator());
        }
    return Reply(true, TEXT("Experiment reset. Q loads a sample at the zero line."), TEXT(""));
}

bool AGenesisLabGameMode::ToggleTime()
{
    if (!IsReady()) return Reply(false, TEXT(""), TEXT("Simulation host unavailable."));
    if (bPaused && PauseAtTravelLimit()) return false;
    bPaused = !bPaused;
    Message = bPaused ? TEXT("Simulation paused. N advances exactly 1 ms.") : TEXT("Simulation running.");
    return true;
}

bool AGenesisLabGameMode::SingleStep()
{
    using EAdvance = AGenesisSimulationHost::EControlledAdvance;
    if (IsReady() && PauseAtTravelLimit()) return false;
    return Reply(IsReady() && bPaused && !bFaulted &&
        Host->AdvanceControlled(Lease, Read().Tick, 1, TravelTarget()) == EAdvance::Advanced,
        TEXT("Advanced one authoritative tick (1 ms)."), TEXT("Pause the simulation before single stepping."));
}

uint64 AGenesisLabGameMode::TravelTarget() const
{
    const auto Reading = Read();
    const double Velocity = Reading.VelocityMetresPerSecond.X;
    if (!Reading.Entity || Velocity <= 0.0) return MAX_uint64;
    const double Remaining = RailLimitMetres - Reading.PositionMetres.X;
    // Bound only the upcoming dispatch. Long travel distances do not need conversion.
    const double Ticks = Remaining / (Velocity * LabTickSeconds);
    const uint64 Budget = uint64(FMath::Clamp(FMath::FloorToDouble(Ticks), 0.0, 64.0));
    return Reading.Tick + FMath::Min(Budget, MAX_uint64 - Reading.Tick);
}

bool AGenesisLabGameMode::PauseAtTravelLimit()
{
    if (TravelTarget() != Read().Tick) return false;
    bPaused = true;
    bPausedBeforeMenu = true;
    Message = TEXT("End of measurement range. Record the reading, then R to reset.");
    return true;
}

void AGenesisLabGameMode::ToggleMenu()
{
    bMenu = !bMenu;
    if (bMenu)
    {
        bPausedBeforeMenu = bPaused;
        bPaused = true;
        if (auto* Player = GetWorld()->GetFirstPlayerController())
            if (auto* Pawn = Cast<AGenesisLabCharacter>(Player->GetPawn()))
                Pawn->GetCharacterMovement()->StopMovementImmediately();
    }
    else bPaused = bPausedBeforeMenu;
}

void AGenesisLabGameMode::ChangeMass()
{
    SpawnMass = SpawnMass == 1.0 ? 2.0 : 1.0;
    Message = FString::Printf(TEXT("Next sample mass: %.0f kg."), SpawnMass);
}

void AGenesisLabGameMode::ChangeSensitivity(double Offset)
{
    Sensitivity = FMath::Clamp(Sensitivity + Offset, .25, 2.5);
    Message = FString::Printf(TEXT("Look sensitivity: %.2fx."), Sensitivity);
}

bool AGenesisLabGameMode::SaveExperiment()
{
    FString World, Scheduler;
    if (!IsReady() || !Host->SaveLab(Lease, World, Scheduler))
        return Reply(false, TEXT(""), TEXT("Save failed. Simulation host unavailable."));
    TArray<uint8> Bytes;
    FMemoryWriter Writer(Bytes, true);
    auto Ledger = Host->GetControlledElapsedLedger();
    auto Reading = Read();
    uint32 Magic = SlotMagic;
    uint8 Paused = bMenu ? bPausedBeforeMenu : bPaused;
    Writer << Magic << Reading.Entity << Reading.Tick << Ledger.AcceptedMicroseconds
        << Ledger.PendingMicroseconds << Ledger.FractionalMicroseconds << SpawnMass << Sensitivity << Paused;
    WriteText(Writer, World);
    WriteText(Writer, Scheduler);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(SavePath), true);
    const FString Pending = SavePath + TEXT(".pending");
    return Reply(Bytes.Num() <= MaxSlotBytes && !Writer.IsError() &&
        FFileHelper::SaveArrayToFile(Bytes, *Pending) && IFileManager::Get().Move(*SavePath, *Pending, true),
        TEXT("Experiment and simulation timing saved."), TEXT("The experiment slot could not be written."));
}

bool AGenesisLabGameMode::RestoreExperiment()
{
    const int64 Size = IFileManager::Get().FileSize(*SavePath);
    TArray<uint8> Bytes;
    if (!IsReady() || Size <= 0 || Size > MaxSlotBytes || !FFileHelper::LoadFileToArray(Bytes, *SavePath) ||
        Bytes.Num() != Size) return Reply(false, TEXT(""), TEXT("No readable experiment slot."));
    FMemoryReader Reader(Bytes, true);
    uint32 Magic = 0;
    uint64 Entity = 0, Tick = 0;
    uint8 Paused = 0;
    double Mass = 0.0, SavedSensitivity = 0.0;
    AGenesisSimulationHost::FElapsedLedger Ledger;
    Reader << Magic << Entity << Tick << Ledger.AcceptedMicroseconds
        << Ledger.PendingMicroseconds << Ledger.FractionalMicroseconds << Mass << SavedSensitivity << Paused;
    FString World, Scheduler;
    if (Magic != SlotMagic || (Mass != 1.0 && Mass != 2.0) || Paused > 1 ||
        !FMath::IsFinite(SavedSensitivity) || SavedSensitivity < .25 || SavedSensitivity > 2.5 ||
        !ReadText(Reader, World) || !ReadText(Reader, Scheduler) || !Reader.AtEnd() ||
        !Host->RestoreLab(Lease, World, Scheduler, Entity, Tick, Ledger))
        return Reply(false, TEXT(""), TEXT("Invalid experiment slot. Current state preserved."));
    Selection = 0;
    SpawnMass = Mass;
    Sensitivity = SavedSensitivity;
    bPausedBeforeMenu = Paused != 0;
    bPaused = bMenu || bPausedBeforeMenu;
    return Reply(true, TEXT("Experiment restored. Select the body again to inspect it."), TEXT(""));
}

void AGenesisLabGameMode::Box(const FVector& Centre, const FVector& Size, UMaterialInterface* Material, bool bSolid)
{
    if (!Cube) return;
    auto* Actor = GetWorld()->SpawnActor<AStaticMeshActor>(Centre, FRotator::ZeroRotator);
    auto* Mesh = Actor->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(Cube);
    Mesh->SetMaterial(0, Material);
    Mesh->SetWorldScale3D(Size / 100.0);
    Mesh->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void AGenesisLabGameMode::Label(const FVector& Centre, const FRotator& Rotation, const TCHAR* Text, float Size)
{
    auto* Actor = GetWorld()->SpawnActor<AActor>(Centre, Rotation);
    auto* Type = NewObject<UTextRenderComponent>(Actor);
    Actor->SetRootComponent(Type);
    Type->SetWorldLocationAndRotation(Centre, Rotation);
    Type->SetText(FText::FromString(Text));
    Type->SetWorldSize(Size);
    Type->SetTextRenderColor(FColor(222, 222, 222));
    Type->RegisterComponent();
}

void AGenesisLabGameMode::BuildLaboratory()
{
    Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    Concrete = Graphite(TEXT("Concrete"));
    Steel = Graphite(TEXT("Steel"));
    Wood = Graphite(TEXT("Wood"));
    Stone = Graphite(TEXT("Stone"));
    Box({365, 0, -12}, {1600, 820, 24}, Concrete);
    Box({365, 414, 216}, {1600, 28, 432}, Concrete);
    Box({365, -414, 216}, {1600, 28, 432}, Concrete);
    // West wall vaulted portal opening out to the CORE-005 Graphite Open World
    Box({-448, -287.5, 216}, {28, 275, 432}, Concrete);
    Box({-448,  287.5, 216}, {28, 275, 432}, Concrete);
    Box({-448, 0, 381}, {28, 310, 102}, Concrete);
    // Stepped graphite portal frame & interior signage
    Box({-436, -158, 165}, {36, 26, 330}, Steel);
    Box({-436,  158, 165}, {36, 26, 330}, Steel);
    Box({-436, 0, 338}, {36, 342, 26}, Steel);
    Label({-416, 0, 368}, {0, 0, 0}, TEXT("WEST PORTAL  /  OPEN WORLD"), 14.f);
    Box({1178, 0, 216}, {28, 850, 432}, Concrete);
    Box({365, 0, 437}, {1600, 820, 18}, Concrete);
    for (int32 Index = -1; Index <= 4; ++Index)
    {
        const int32 X = Index * 280;
        Box({double(X), 394, 210}, {28, 44, 420}, Steel);
        Box({double(X), -394, 210}, {28, 44, 420}, Steel);
        Box({double(X), 0, 405}, {28, 808, 38}, Steel);
        Box({double(X + 114), 0, 418}, {154, 244, 10}, Concrete);
    }
    for (int32 Row = -3; Row <= 3; ++Row)
        Box({365, double(Row * 115), 0.3}, {1550, 1.5, 0.6}, Steel, false);
    Box({655, 180, 82}, {1050, 123, 16}, Steel);
    for (int32 X : {145, 360, 600, 840, 1130})
        Box({double(X), 180, 36}, {18, 106, 72}, Steel);
    Box({655, 226, 97}, {1050, 9, 14}, Stone);
    Box({655, 134, 92}, {1050, 6, 5}, Stone);
    for (int32 Index = 0; Index <= 9; ++Index)
    {
        const double X = 180 + 100 * Index;
        Box({X, 153, 90.8}, {2, 25, 1.2}, Concrete, false);
        Label({X + 8, 116, 86}, {0, -90, 0}, *FString::Printf(TEXT("%d"), Index), 10.f);
    }
    Box({1160, 180, 115}, {20, 110, 70}, Steel);
    Box({1080, 178, 90.85}, {5, 88, 1.3}, Concrete, false);
    Box({213, 313, 171}, {162, 11, 71}, Steel);
    Label({140, 306, 199}, {0, -90, 0}, TEXT("01   INERTIA RAIL"), 14.f);
    Label({140, 306, 174}, {0, -90, 0}, TEXT("1 N s / +X"), 11.f);
    Box({-130, 302, 105}, {125, 20, 56}, Steel);
    Label({-184, 290, 124}, {0, -90, 0}, TEXT("SAMPLE  /  01"), 12.f);
    Box({-135, 302, 68}, {130, 85, 12}, Wood);
    Box({-135, 302, 31}, {18, 69, 62}, Steel);
    Box({530, -312, 85}, {235, 90, 14}, Wood);
    for (int32 X : {425, 630}) Box({double(X), -312, 39}, {15, 78, 78}, Steel);
    Box({528, -345, 137}, {200, 12, 90}, Steel);
    Label({440, -337, 167}, {0, 90, 0}, TEXT("OBSERVATION"), 14.f);
    Label({440, -337, 141}, {0, 90, 0}, TEXT("RECORD   COMPARE"), 10.f);
    Box({680, 395, 285}, {350, 6, 104}, Steel);
    Label({520, 390, 322}, {0, -90, 0}, TEXT("GENESIS"), 33.f);
    Label({520, 390, 270}, {0, -90, 0}, TEXT("PHYSICAL SCIENCES / LAB 01"), 13.f);
    Box({986, -335, 147}, {15, 126, 292}, Stone);
    Box({1021, -322, 65}, {58, 73, 130}, Steel);

    auto* Sun = GetWorld()->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-57, -28, 0));
    Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    auto* SunLight = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    SunLight->SetIntensity(1.45f);
    SunLight->SetLightColor(FLinearColor(1.f, 1.f, 1.f));
    SunLight->SetCastShadows(false);
    WorldSun = SunLight;
    GenesisOpenWorld::BuildOpenWorld(GetWorld(), Cube, Concrete, Steel, Wood, Stone);
    BuildFieldProxy();
    for (double X : {-220.0, 125.0, 475.0, 825.0, 1100.0})
    {
        auto* Fixture = GetWorld()->SpawnActor<APointLight>(FVector(X, -45, 324), FRotator::ZeroRotator);
        auto* Lamp = CastChecked<UPointLightComponent>(Fixture->GetLightComponent());
        Lamp->SetMobility(EComponentMobility::Movable);
        Lamp->SetUseInverseSquaredFalloff(false);
        Lamp->SetIntensityUnits(ELightUnits::Unitless);
        Lamp->SetAttenuationRadius(615.f);
        Lamp->SetLightFalloffExponent(2.0f);
        Lamp->SetIntensity(2.4f);
        Lamp->SetCastShadows(false);
    }
}


FString AGenesisLabGameMode::GetPlayerRegion(const FVector& Location) const
{
    return GenesisOpenWorld::GetRegionName(Location);
}

FString AGenesisLabGameMode::GetNearestLandmark(const FVector& Location) const
{
    return GenesisOpenWorld::GetNearestLandmarkText(Location);
}

bool AGenesisLabGameMode::IsLocationOutdoors(const FVector& Location) const
{
    return GenesisOpenWorld::IsOutdoors(Location);
}

double AGenesisLabGameMode::SampleWorldGroundZ(double X, double Y) const
{
    return GenesisOpenWorld::SampleTerrainHeightCm(X, Y);
}


void AGenesisLabGameMode::BuildFieldProxy()
{
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (!Sphere) return;
    auto* Actor = GetWorld()->SpawnActor<AStaticMeshActor>(GenesisOpenWorld::GetFieldPadZeroLocationCm(), FRotator::ZeroRotator);
    FieldProxy = Actor->GetStaticMeshComponent();
    FieldProxy->SetMobility(EComponentMobility::Movable);
    FieldProxy->SetStaticMesh(Sphere);
    FieldProxy->SetWorldScale3D(FVector(0.32));
    if (Steel) FieldProxy->SetMaterial(0, Steel);
    FieldProxy->SetSimulatePhysics(false);
    FieldProxy->SetEnableGravity(false);
    FieldProxy->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    FieldProxy->SetCollisionResponseToAllChannels(ECR_Ignore);
    FieldProxy->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    FieldProxy->SetVisibility(false);
}

void AGenesisLabGameMode::SyncFieldProxy()
{
    if (!FieldProxy) return;
    const auto Reading = Read();
    const bool bVisible = IsReady() && Reading.Entity != 0;
    FieldProxy->SetVisibility(bVisible);
    FieldProxy->SetCollisionEnabled(bVisible ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
    if (bVisible)
    {
        const FVector LabOriginCm(180.0, 180.0, 115.0);
        const FVector OffsetCm = Reading.PositionMetres * 100.0 - LabOriginCm;
        FieldProxy->SetWorldLocation(GenesisOpenWorld::GetFieldPadZeroLocationCm() + OffsetCm);
    }
}

int32 AGenesisLabGameMode::GetActiveChunkCount() const { return GenesisOpenWorld::GetActiveChunkCount(); }
int32 AGenesisLabGameMode::GetTotalChunksLoaded() const { return GenesisOpenWorld::GetTotalChunksLoaded(); }
int32 AGenesisLabGameMode::GetTotalChunksUnloaded() const { return GenesisOpenWorld::GetTotalChunksUnloaded(); }
FIntPoint AGenesisLabGameMode::GetCurrentChunkCoord() const { return GenesisOpenWorld::GetCurrentChunkCoord(); }
bool AGenesisLabGameMode::IsNearFieldPad(const FVector& Location) const { return GenesisOpenWorld::IsNearFieldPad(Location); }
FVector AGenesisLabGameMode::GetFieldProxyLocation() const { return FieldProxy ? FieldProxy->GetComponentLocation() : FVector::ZeroVector; }
bool AGenesisLabGameMode::IsFieldProxyChaosDisabled() const { return FieldProxy && !FieldProxy->IsSimulatingPhysics(); }

int32 AGenesisLabGameMode::GetDiscoveredSiteCount() const { return GenesisOpenWorld::GetDiscoveredSiteCount(); }
int32 AGenesisLabGameMode::GetTotalSiteCount() const { return GenesisOpenWorld::GetTotalSiteCount(); }
int32 AGenesisLabGameMode::GetActiveProceduralProps() const { return GenesisOpenWorld::GetActiveProceduralProps(); }
int32 AGenesisLabGameMode::GetTotalProceduralPropsUnloaded() const { return GenesisOpenWorld::GetTotalProceduralPropsUnloaded(); }

FString AGenesisLabGameMode::GetBiomeAt(const FVector& Location) const
{
    return GenesisOpenWorld::GetBiomeName(Location.X, Location.Y);
}

void AGenesisLabGameMode::CycleWaypoint()
{
    SetWaypointIndex((ActiveWaypointIndex + 1) % GenesisOpenWorld::GetWaypointCount());
}

bool AGenesisLabGameMode::SelectNextUndiscoveredWaypoint()
{
    const int32 Count = GenesisOpenWorld::GetWaypointCount();
    for (int32 Step = 1; Step <= Count; ++Step)
    {
        const int32 Idx = (ActiveWaypointIndex + Step) % Count;
        if (!GenesisOpenWorld::IsSiteDiscovered(Idx))
        {
            SetWaypointIndex(Idx);
            Message = FString::Printf(TEXT("[U] Next undiscovered site: %s (%d/%d surveyed)"),
                *GenesisOpenWorld::GetWaypointName(Idx), GenesisOpenWorld::GetDiscoveredSiteCount(), Count);
            return true;
        }
    }
    Message = FString::Printf(TEXT("[U] All %d sites surveyed"), Count);
    return false;
}

void AGenesisLabGameMode::SetWaypointIndex(int32 Index)
{
    const int32 Count = GenesisOpenWorld::GetWaypointCount();
    ActiveWaypointIndex = ((Index % Count) + Count) % Count;
    Message = FString::Printf(TEXT("Waypoint set: %s"), *GenesisOpenWorld::GetWaypointName(ActiveWaypointIndex));
}

FString AGenesisLabGameMode::GetWaypointSummary(const FVector& Location) const
{
    return GenesisOpenWorld::FormatWaypointText(ActiveWaypointIndex, Location);
}

FVector AGenesisLabGameMode::GetActiveWaypointLocation() const
{
    return GenesisOpenWorld::GetWaypointLocationCm(ActiveWaypointIndex);
}

void AGenesisLabGameMode::CycleAtmosphere()
{
    SetAtmospherePreset((AtmospherePreset + 1) % 3);
}

void AGenesisLabGameMode::SetAtmospherePreset(int32 Index)
{
    AtmospherePreset = ((Index % 3) + 3) % 3;
    GenesisOpenWorld::ApplyAtmospherePreset(AtmospherePreset, WorldSun.Get());
    Message = FString::Printf(TEXT("Atmosphere: %s"), GenesisOpenWorld::GetAtmosphereName(AtmospherePreset));
}

FString AGenesisLabGameMode::GetAtmosphereName() const
{
    return GenesisOpenWorld::GetAtmosphereName(AtmospherePreset);
}

void AGenesisLabGameMode::ToggleSurveyMap()
{
    SetSurveyMapOpen(!bSurveyMapOpen);
}

void AGenesisLabGameMode::SetSurveyMapOpen(bool bOpen)
{
    bSurveyMapOpen = bOpen;
    if (bOpen) bInventoryOpen = false;
    Message = bSurveyMapOpen ? TEXT("Tactical Survey Map opened [G]") : TEXT("Tactical Survey Map closed");
}

bool AGenesisLabGameMode::IsSiteDiscovered(int32 Index) const { return GenesisOpenWorld::IsSiteDiscovered(Index); }
FString AGenesisLabGameMode::GetSiteName(int32 Index) const { return GenesisOpenWorld::GetWaypointName(Index); }
FVector AGenesisLabGameMode::GetSiteLocation(int32 Index) const { return GenesisOpenWorld::GetWaypointLocationCm(Index); }

int32 AGenesisLabGameMode::GetInstancedBatchCount() const { return GenesisOpenWorld::GetInstancedBatchCount(); }
int32 AGenesisLabGameMode::GetTotalStaticInstances() const { return GenesisOpenWorld::GetTotalStaticInstances(); }

void AGenesisLabGameMode::ToggleGraphicsPreset()
{
    SetGraphicsPreset(!bQualityGraphics);
}

void AGenesisLabGameMode::SetGraphicsPreset(bool bQuality)
{
    bQualityGraphics = bQuality;
    auto SetCVarInt = [](const TCHAR* Name, int32 Val)
    {
        if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
        {
            Var->Set(Val, ECVF_SetByCode);
        }
    };
    if (bQualityGraphics)
    {
        SetCVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), 1);
        SetCVarInt(TEXT("r.ReflectionMethod"), 1);
        SetCVarInt(TEXT("r.Shadow.Virtual.Enable"), 1);
        SetCVarInt(TEXT("r.AntiAliasingMethod"), 4);
        SetCVarInt(TEXT("r.MotionBlurQuality"), 0);
        SetCVarInt(TEXT("r.BloomQuality"), 0);
        SetCVarInt(TEXT("r.AmbientOcclusionLevels"), 2);
        SetCVarInt(TEXT("r.Shadow.MaxCSMResolution"), 2048);
        SetCVarInt(TEXT("r.Shadow.CSM.MaxCascades"), 4);
        SetCVarInt(TEXT("r.Shadow.MaxResolution"), 2048);
        SetCVarInt(TEXT("r.PostProcessAAQuality"), 4);
        SetCVarInt(TEXT("r.DetailMode"), 2);
        SetCVarInt(TEXT("r.MaterialQualityLevel"), 1);
        SetCVarInt(TEXT("r.ShadowQuality"), 3);
        SetCVarInt(TEXT("r.SeparateTranslucency"), 1);
        SetCVarInt(TEXT("r.HZBOcclusion"), 1);
        SetCVarInt(TEXT("r.Tonemapper.Quality"), 5);
        SetCVarInt(TEXT("r.ScreenPercentage"), 100);
        Message = TEXT("Graphics Preset: QUALITY (Lumen GI + VSM + TSR)");
    }
    else
    {
        SetCVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), 0);
        SetCVarInt(TEXT("r.ReflectionMethod"), 0);
        SetCVarInt(TEXT("r.Shadow.Virtual.Enable"), 0);
        SetCVarInt(TEXT("r.AntiAliasingMethod"), 1);
        SetCVarInt(TEXT("r.MotionBlurQuality"), 0);
        SetCVarInt(TEXT("r.BloomQuality"), 0);
        SetCVarInt(TEXT("r.AmbientOcclusionLevels"), 0);
        SetCVarInt(TEXT("r.DefaultFeature.AmbientOcclusion"), 0);
        SetCVarInt(TEXT("r.DistanceFieldAO"), 0);
        SetCVarInt(TEXT("r.SSR.Quality"), 0);
        SetCVarInt(TEXT("r.Shadow.MaxCSMResolution"), 512);
        SetCVarInt(TEXT("r.Shadow.CSM.MaxCascades"), 1);
        SetCVarInt(TEXT("r.Shadow.MaxResolution"), 512);
        SetCVarInt(TEXT("r.ContactShadows"), 0);
        SetCVarInt(TEXT("r.VolumetricFog"), 0);
        SetCVarInt(TEXT("r.VolumetricCloud"), 0);
        SetCVarInt(TEXT("r.SkyAtmosphere.FastSkyLUT"), 1);
        SetCVarInt(TEXT("r.SkyAtmosphere.SampleCountMax"), 8);
        SetCVarInt(TEXT("r.DepthOfFieldQuality"), 0);
        SetCVarInt(TEXT("r.LensFlareQuality"), 0);
        SetCVarInt(TEXT("r.LightShaftQuality"), 0);
        SetCVarInt(TEXT("r.SceneColorFringeQuality"), 0);
        SetCVarInt(TEXT("r.EyeAdaptationQuality"), 0);
        SetCVarInt(TEXT("r.TranslucencyLightingVolume.Dim"), 16);
        SetCVarInt(TEXT("r.PostProcessAAQuality"), 1);
        SetCVarInt(TEXT("r.ShadowQuality"), 1);
        SetCVarInt(TEXT("r.SeparateTranslucency"), 0);
        SetCVarInt(TEXT("r.HZBOcclusion"), 0);
        SetCVarInt(TEXT("r.Tonemapper.Quality"), 2);
        SetCVarInt(TEXT("r.SkyAtmosphere.AerialPerspectiveLUT.FastApplyOnOpaque"), 1);
        SetCVarInt(TEXT("r.SkyAtmosphere.AerialPerspectiveLUT.Width"), 16);
        SetCVarInt(TEXT("r.ScreenPercentage"), 75);
        SetCVarInt(TEXT("r.DetailMode"), 0);
        SetCVarInt(TEXT("r.MaterialQualityLevel"), 0);
        SetCVarInt(TEXT("r.RefractionQuality"), 0);
        SetCVarInt(TEXT("r.ParticleLightQuality"), 0);
        Message = TEXT("Graphics Preset: PERFORMANCE (FXAA, High FPS)");
    }
}

bool AGenesisLabGameMode::FastTravelToWaypoint()
{
    if (!GenesisOpenWorld::IsSiteDiscovered(ActiveWaypointIndex))
    {
        Message = FString::Printf(TEXT("Fast travel locked: %s not yet surveyed"), *GenesisOpenWorld::GetWaypointName(ActiveWaypointIndex));
        return false;
    }
    auto* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn) return false;
    const FVector Dest = GenesisOpenWorld::GetFastTravelLocationCm(ActiveWaypointIndex);
    GenesisOpenWorld::UpdateTerrainStreaming(GetWorld(), Dest);
    Pawn->SetActorLocation(Dest, false, nullptr, ETeleportType::TeleportPhysics);
    bSurveyMapOpen = false;
    Message = FString::Printf(TEXT("Fast traveled to %s"), *GenesisOpenWorld::GetWaypointName(ActiveWaypointIndex));
    return true;
}

void AGenesisLabGameMode::ToggleSurveyLog()
{
    SetSurveyLogOpen(!bSurveyLogOpen);
}

void AGenesisLabGameMode::SetSurveyLogOpen(bool bOpen)
{
    if (bOpen)
    {
        auto* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
        APawn* Pawn = PC ? PC->GetPawn() : nullptr;
        const FVector Loc = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
        GenesisOpenWorld::ReadNearestSurveyLog(Loc, ActiveSurveyLogTitle, ActiveSurveyLogBody);
        bSurveyLogOpen = true;
        bInventoryOpen = false;
        Message = FString::Printf(TEXT("Archived %s (%d/%d)"), *ActiveSurveyLogTitle,
            GetLoggedTerminalCount(), GetTotalTerminalCount());
    }
    else
    {
        bSurveyLogOpen = false;
    }
}

int32 AGenesisLabGameMode::GetLoggedTerminalCount() const { return GenesisOpenWorld::GetLoggedTerminalCount(); }
int32 AGenesisLabGameMode::GetTotalTerminalCount() const { return GenesisOpenWorld::GetTotalTerminalCount(); }
int32 AGenesisLabGameMode::GetAmbientDustCount() const { return GenesisOpenWorld::GetAmbientDustCount(); }

bool AGenesisLabGameMode::SaveExplorationProgress()
{
    auto* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn || !PC) return false;
    const FVector P = Pawn->GetActorLocation();
    const double Yaw = PC->GetControlRotation().Yaw;
    // CORE-006-C: v2 exploration save appends versioned survival data. Authoritative CORE saves stay separate.
    const FString Data = FString::Printf(TEXT("v2 %.3f %.3f %.3f %.3f %d %d %u %u %u %d %s\n"),
        P.X, P.Y, P.Z, Yaw, ActiveWaypointIndex, AtmospherePreset,
        GenesisOpenWorld::GetDiscoveredSitesMask(), GenesisOpenWorld::GetLoggedTerminalsMask(),
        GenesisOpenWorld::GetCollectedSpecimensMask(), GenesisOpenWorld::GetCarriedSpecimenIndex(),
        *GenesisOpenWorld::ExportSurvivalSaveFragment());
    const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GenesisExplorationProgress.sav"));
    const bool bOk = FFileHelper::SaveStringToFile(Data, *Path);
    Message = bOk ? TEXT("Exploration progress saved [F6] (authoritative physics separate)") : TEXT("Failed to save exploration progress");
    return bOk;
}

bool AGenesisLabGameMode::LoadExplorationProgress()
{
    auto* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn || !PC) return false;
    const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GenesisExplorationProgress.sav"));
    FString Data;
    if (!FFileHelper::LoadFileToString(Data, *Path))
    {
        Message = TEXT("No exploration save found [F6 to save]");
        return false;
    }
    TArray<FString> Tok;
    Data.TrimStartAndEnd().ParseIntoArrayWS(Tok);
    const bool bLegacy = Tok.Num() >= 1 && Tok[0] == TEXT("v1");
    const bool bCurrent = Tok.Num() >= 1 && Tok[0] == TEXT("v2");
    if ((!bLegacy && !bCurrent) || Tok.Num() < 9)
    {
        Message = TEXT("Exploration save rejected: unrecognized format");
        return false;
    }
    if (bLegacy && Tok.Num() > 11)
    {
        Message = TEXT("Exploration save rejected: unexpected legacy data");
        return false;
    }
    if (bCurrent && Tok.Num() < 11)
    {
        Message = TEXT("Exploration save rejected: incomplete v2 save");
        return false;
    }
    int32 SurvivalStart = INDEX_NONE;
    int32 SurvivalConsumed = 0;
    if (bCurrent)
    {
        SurvivalStart = 11;
        FString SurvivalError;
        if (!GenesisOpenWorld::ValidateSurvivalSaveFragment(Tok, SurvivalStart, SurvivalConsumed, SurvivalError))
        {
            Message = FString::Printf(TEXT("Exploration save rejected: %s"), *SurvivalError);
            return false;
        }
    }
    const FVector P(FCString::Atod(*Tok[1]), FCString::Atod(*Tok[2]), FCString::Atod(*Tok[3]));
    const double Yaw = FCString::Atod(*Tok[4]);
    const int32 Wp = FCString::Atoi(*Tok[5]);
    const int32 Atmo = FCString::Atoi(*Tok[6]);
    const uint32 DiscMask = (uint32)FCString::Atoi64(*Tok[7]);
    const uint32 LogMask = (uint32)FCString::Atoi64(*Tok[8]);
    GenesisOpenWorld::RestoreSurveyMasks(DiscMask, LogMask);
    if (Tok.Num() >= 11)
    {
        const uint32 SpecMask = static_cast<uint32>(FCString::Atoi64(*Tok[9]));
        const int32 CarriedIdx = FCString::Atoi(*Tok[10]);
        GenesisOpenWorld::RestoreSpecimenState(SpecMask, CarriedIdx);
    }
    if (bLegacy)
    {
        // CORE-005 exploration saves have no survival block. Load them with default survival values.
        GenesisOpenWorld::ApplyDefaultSurvivalState();
    }
    else
    {
        GenesisOpenWorld::ApplySurvivalSaveFragment(Tok, SurvivalStart);
    }
    GenesisOpenWorld::UpdateTerrainStreaming(GetWorld(), P);
    Pawn->SetActorLocation(P, false, nullptr, ETeleportType::TeleportPhysics);
    PC->SetControlRotation(FRotator(0.0, Yaw, 0.0));
    SetWaypointIndex(Wp);
    SetAtmospherePreset(Atmo);
    Message = TEXT("Exploration progress restored [F7]");
    return true;
}

bool AGenesisLabGameMode::CollectOrLoadSpecimen()
{
    auto* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn) return false;
    const FVector Loc = Pawn->GetActorLocation();

    // CORE-006-F: [K] uses the Lab 01 workbench when the player is beside it and is not loading a specimen.
    if (GenesisOpenWorld::IsNearWorkbench(Loc) && GenesisOpenWorld::GetCarriedSpecimenMassKg() <= 0.5)
    {
        FString Detail;
        const bool bUsed = GenesisOpenWorld::TryUseWorkbench(Detail);
        Message = Detail;
        return bUsed;
    }

    // 1. If inside Lab 01 or at Field Station 02 Pad and carrying a field specimen, load it onto the authoritative CORE rail!
    const bool bAtLabOrPad = !GenesisOpenWorld::IsOutdoors(Loc) || GenesisOpenWorld::IsNearFieldPad(Loc);
    const double CarriedMass = GenesisOpenWorld::GetCarriedSpecimenMassKg();
    if (bAtLabOrPad && CarriedMass > 0.5)
    {
        if (Read().Entity) RemoveBody();
        if (FMath::Abs(GetSpawnMass() - CarriedMass) > 0.1) ChangeMass();
        const bool bSpawned = SpawnBody();
        if (bSpawned)
        {
            GenesisOpenWorld::MarkSpecimenMeasured(GenesisOpenWorld::GetCarriedSpecimenIndex(), CarriedMass);
            Message = FString::Printf(TEXT("Measured field specimen [%s, %.0f kg] on authoritative rail [C: Catalog]"),
                *GenesisOpenWorld::GetCarriedSpecimenName(), CarriedMass);
        }
        return bSpawned;
    }

    // 2. Otherwise collect nearest field specimen within 22 m.
    // CORE-006-A: a specimen in range keeps the existing [K] specimen behavior.
    // Resource nodes are collected with [K] only when no specimen is within 22 m.
    // CORE-006-B: a dropped resource pile within 4.5 m is recovered with [K] before a node is collected.
    FString SpecName;
    double SpecMass = 0.0;
    if (!GenesisOpenWorld::HasCollectibleSpecimenNearby(Loc))
    {
        if (GenesisOpenWorld::HasRecoverableDropNearby(Loc))
        {
            FString Detail;
            const bool bRecovered = GenesisOpenWorld::TryRecoverNearestDroppedResource(Loc, Detail);
            Message = Detail + TEXT("  |  ") + GenesisOpenWorld::GetResourceCountSummary();
            return bRecovered;
        }
        FString NodeId, ResourceName;
        int32 Yield = 0;
        const auto Result = GenesisOpenWorld::TryCollectNearestResourceNode(Loc, NodeId, ResourceName, Yield);
        if (Result == GenesisOpenWorld::EResourceCollectResult::Granted)
        {
            Message = FString::Printf(TEXT("Collected %s +%d from %s  |  carrying %.1f / %.1f kg  |  %s"),
                *ResourceName, Yield, *NodeId, GenesisOpenWorld::GetCarriedResourceMassKg(), GenesisOpenWorld::GetCarryCapacityKg(),
                *GenesisOpenWorld::GetResourceCountSummary());
            return true;
        }
        if (Result == GenesisOpenWorld::EResourceCollectResult::AlreadyDepleted)
        {
            Message = FString::Printf(TEXT("%s is depleted  |  %s"), *NodeId, *GenesisOpenWorld::GetResourceCountSummary());
            return false;
        }
        if (Result == GenesisOpenWorld::EResourceCollectResult::OverCapacity)
        {
            Message = FString::Printf(TEXT("Cannot carry %s from %s: carrying %.1f / %.1f kg  |  %s"),
                *ResourceName, *NodeId, GenesisOpenWorld::GetCarriedResourceMassKg(), GenesisOpenWorld::GetCarryCapacityKg(),
                *GenesisOpenWorld::GetResourceCountSummary());
            return false;
        }
    }
    if (GenesisOpenWorld::TryCollectNearestSpecimen(Loc, SpecName, SpecMass))
    {
        Message = FString::Printf(TEXT("Collected specimen: %s (%.0f kg) [%d/%d] — bring to Lab 01 or Field Pad 02 [K]"),
            *SpecName, SpecMass, GetCollectedSpecimenCount(), GetTotalSpecimenCount());
        return true;
    }
    Message = TEXT("No field specimen nearby (explore sites or return to Lab 01 / Field Pad 02 with a specimen)");
    return false;
}

int32 AGenesisLabGameMode::GetCollectedSpecimenCount() const { return GenesisOpenWorld::GetCollectedSpecimenCount(); }
int32 AGenesisLabGameMode::GetTotalSpecimenCount() const { return GenesisOpenWorld::GetTotalSpecimenCount(); }
FString AGenesisLabGameMode::GetCarriedSpecimenName() const { return GenesisOpenWorld::GetCarriedSpecimenName(); }

void AGenesisLabGameMode::ToggleSpecimenCatalog() { SetSpecimenCatalogOpen(!bSpecimenCatalogOpen); }
void AGenesisLabGameMode::SetSpecimenCatalogOpen(bool bOpen)
{
    bSpecimenCatalogOpen = bOpen;
    if (bOpen) { bControlsHelpOpen = false; bSurveyProgressOpen = false; bSurveyLogOpen = false; bSurveyMapOpen = false; bInventoryOpen = false; }
}
void AGenesisLabGameMode::ToggleSurveyProgress() { SetSurveyProgressOpen(!bSurveyProgressOpen); }
void AGenesisLabGameMode::SetSurveyProgressOpen(bool bOpen)
{
    bSurveyProgressOpen = bOpen;
    if (bOpen) { bSpecimenCatalogOpen = false; bControlsHelpOpen = false; bSurveyLogOpen = false; bSurveyMapOpen = false; bInventoryOpen = false; }
}
void AGenesisLabGameMode::ToggleControlsHelp() { SetControlsHelpOpen(!bControlsHelpOpen); }
void AGenesisLabGameMode::SetControlsHelpOpen(bool bOpen)
{
    bControlsHelpOpen = bOpen;
    if (bOpen) { bSpecimenCatalogOpen = false; bSurveyProgressOpen = false; bSurveyLogOpen = false; bSurveyMapOpen = false; bInventoryOpen = false; }
}
int32 AGenesisLabGameMode::GetMeasuredSpecimenCount() const { return GenesisOpenWorld::GetMeasuredSpecimenCount(); }
int32 AGenesisLabGameMode::GetScrapMetalCount() const { return GenesisOpenWorld::GetScrapMetalCount(); }
int32 AGenesisLabGameMode::GetStoneResourceCount() const { return GenesisOpenWorld::GetStoneResourceCount(); }
int32 AGenesisLabGameMode::GetEnergyCellCount() const { return GenesisOpenWorld::GetEnergyCellCount(); }
FString AGenesisLabGameMode::GetResourceCountSummary() const { return GenesisOpenWorld::GetResourceCountSummary(); }

void AGenesisLabGameMode::ToggleInventory() { SetInventoryOpen(!bInventoryOpen); }
void AGenesisLabGameMode::SetInventoryOpen(bool bOpen)
{
    bInventoryOpen = bOpen;
    if (bOpen)
    {
        bSpecimenCatalogOpen = false;
        bControlsHelpOpen = false;
        bSurveyProgressOpen = false;
        bSurveyLogOpen = false;
        bSurveyMapOpen = false;
    }
    Message = bInventoryOpen ? TEXT("Inventory opened [I]") : TEXT("Inventory closed");
}
void AGenesisLabGameMode::CycleInventorySelection()
{
    auto* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (Pawn && GenesisOpenWorld::IsNearWorkbench(Pawn->GetActorLocation()) && GenesisOpenWorld::IsWorkbenchRepaired())
    {
        GenesisOpenWorld::CycleWorkbenchRecipe();
        Message = GenesisOpenWorld::GetSelectedRecipe() == 0
            ? TEXT("Workbench recipe: insulation")
            : TEXT("Workbench recipe: purified water");
        return;
    }
    GenesisOpenWorld::CycleInventorySelection();
    Message = FString::Printf(TEXT("Selected inventory stack: %s"), GenesisOpenWorld::GetInventoryResourceName(GenesisOpenWorld::GetSelectedInventoryKind()));
}
bool AGenesisLabGameMode::DropSelectedResource()
{
    auto* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn) return false;
    FString Detail;
    const bool bDropped = GenesisOpenWorld::DropSelectedInventoryResource(Pawn->GetActorLocation(), Detail);
    Message = Detail;
    return bDropped;
}

void AGenesisLabGameMode::ToggleSunCycle() { SetSunCycleEnabled(!bSunCycleEnabled); }
void AGenesisLabGameMode::SetSunCycleEnabled(bool bEnable)
{
    bSunCycleEnabled = bEnable;
    Message = bEnable
        ? TEXT("Visual-only grayscale sun cycle ON [L] (authoritative CORE time unaffected)")
        : TEXT("Visual-only grayscale sun cycle OFF [L]");
}

void AGenesisLabGameMode::ToggleSurvivalMode()
{
    GenesisOpenWorld::ToggleSurvivalMode();
    Message = FString::Printf(TEXT("Survival mode: %s [F3]"), GenesisOpenWorld::GetSurvivalModeName());
}
