#include "GenesisLabCharacter.h"
#include "GenesisLabGameMode.h"
#include "GenesisOpenWorldBuilder.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInterface.h"

AGenesisLabCharacter::AGenesisLabCharacter()
{
    GetCapsuleComponent()->InitCapsuleSize(31.f, 88.f);
    bUseControllerRotationYaw = true;
    GetCharacterMovement()->bOrientRotationToMovement = false;
    GetCharacterMovement()->MaxWalkSpeed = 300.f;
    GetCharacterMovement()->JumpZVelocity = 350.f;
    auto* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("LaboratoryCamera"));
    Camera->SetupAttachment(RootComponent);
    Camera->SetRelativeLocation(FVector(0, 0, 63));
    Camera->bUsePawnControlRotation = true;
    Camera->FieldOfView = 80.f;
    auto& Post = Camera->PostProcessSettings;
    Post.bOverride_AutoExposureMethod = true;
    Post.AutoExposureMethod = AEM_Manual;
    Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
    Post.AutoExposureApplyPhysicalCameraExposure = false;
    Post.bOverride_AutoExposureBias = true;
    Post.AutoExposureBias = 1.f;
    auto* Grayscale = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/GenesisGraphite/Materials/M_GenesisGraphite_GrayscalePost.M_GenesisGraphite_GrayscalePost"));
    if (Grayscale) Post.AddBlendable(Grayscale, 1.f);
}

void AGenesisLabCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxis(TEXT("LabForward"), this, &AGenesisLabCharacter::MoveForward);
    Input->BindAxis(TEXT("LabRight"), this, &AGenesisLabCharacter::MoveRight);
    Input->BindAxis(TEXT("LabYaw"), this, &AGenesisLabCharacter::LookYaw);
    Input->BindAxis(TEXT("LabPitch"), this, &AGenesisLabCharacter::LookPitch);
    Input->BindAction(TEXT("LabJump"), IE_Pressed, this, &AGenesisLabCharacter::JumpPressed);
    Input->BindAction(TEXT("LabJump"), IE_Released, this, &AGenesisLabCharacter::StopJumping);
    Input->BindAction(TEXT("LabSprint"), IE_Pressed, this, &AGenesisLabCharacter::SprintPressed);
    Input->BindAction(TEXT("LabSprint"), IE_Released, this, &AGenesisLabCharacter::SprintReleased);
    Input->BindAction(TEXT("LabSelect"), IE_Pressed, this, &AGenesisLabCharacter::Select);
    Input->BindAction(TEXT("LabClear"), IE_Pressed, this, &AGenesisLabCharacter::ClearSelection);
    Input->BindAction(TEXT("LabSpawn"), IE_Pressed, this, &AGenesisLabCharacter::SpawnBody);
    Input->BindAction(TEXT("LabMass"), IE_Pressed, this, &AGenesisLabCharacter::ChangeMass);
    Input->BindAction(TEXT("LabImpulse"), IE_Pressed, this, &AGenesisLabCharacter::Impulse);
    Input->BindAction(TEXT("LabRemove"), IE_Pressed, this, &AGenesisLabCharacter::RemoveBody);
    Input->BindAction(TEXT("LabTime"), IE_Pressed, this, &AGenesisLabCharacter::ToggleTime);
    Input->BindAction(TEXT("LabStep"), IE_Pressed, this, &AGenesisLabCharacter::StepTime);
    Input->BindAction(TEXT("LabReset"), IE_Pressed, this, &AGenesisLabCharacter::Reset);
    Input->BindAction(TEXT("LabSave"), IE_Pressed, this, &AGenesisLabCharacter::Save);
    Input->BindAction(TEXT("LabRestore"), IE_Pressed, this, &AGenesisLabCharacter::Restore);
    Input->BindAction(TEXT("LabMenu"), IE_Pressed, this, &AGenesisLabCharacter::Menu);
    Input->BindAction(TEXT("LabSensitivityDown"), IE_Pressed, this, &AGenesisLabCharacter::SensitivityDown);
    Input->BindAction(TEXT("LabSensitivityUp"), IE_Pressed, this, &AGenesisLabCharacter::SensitivityUp);
    Input->BindAction(TEXT("LabExit"), IE_Pressed, this, &AGenesisLabCharacter::Exit);
    // CORE-005-R: bind exploration actions that were mapped in DefaultInput.ini but never bound
    Input->BindAction(TEXT("LabWaypoint"), IE_Pressed, this, &AGenesisLabCharacter::CycleWaypoint);
    Input->BindAction(TEXT("LabAtmosphere"), IE_Pressed, this, &AGenesisLabCharacter::CycleAtmosphere);
    Input->BindAction(TEXT("LabMap"), IE_Pressed, this, &AGenesisLabCharacter::ToggleSurveyMap);
    Input->BindAction(TEXT("LabGraphicsPreset"), IE_Pressed, this, &AGenesisLabCharacter::ToggleGraphicsPreset);
    Input->BindAction(TEXT("LabSurvivalMode"), IE_Pressed, this, &AGenesisLabCharacter::ToggleSurvivalMode);
    Input->BindAction(TEXT("LabFastTravel"), IE_Pressed, this, &AGenesisLabCharacter::FastTravelToWaypoint);
    Input->BindAction(TEXT("LabSurveyLog"), IE_Pressed, this, &AGenesisLabCharacter::ToggleSurveyLog);
    Input->BindAction(TEXT("LabSaveExploration"), IE_Pressed, this, &AGenesisLabCharacter::SaveExplorationProgress);
    Input->BindAction(TEXT("LabLoadExploration"), IE_Pressed, this, &AGenesisLabCharacter::LoadExplorationProgress);
    Input->BindAction(TEXT("LabCollectSpecimen"), IE_Pressed, this, &AGenesisLabCharacter::CollectOrLoadSpecimen);
    Input->BindAction(TEXT("LabSpecimenCatalog"), IE_Pressed, this, &AGenesisLabCharacter::ToggleSpecimenCatalog);
    Input->BindAction(TEXT("LabHelp"), IE_Pressed, this, &AGenesisLabCharacter::ToggleControlsHelp);
    Input->BindAction(TEXT("LabSunCycle"), IE_Pressed, this, &AGenesisLabCharacter::ToggleSunCycle);
    Input->BindAction(TEXT("LabNextUndiscovered"), IE_Pressed, this, &AGenesisLabCharacter::NextUndiscoveredWaypoint);
    Input->BindAction(TEXT("LabSurveyProgress"), IE_Pressed, this, &AGenesisLabCharacter::ToggleSurveyProgress);
    // CORE-006-B: inventory, stack selection and drop
    Input->BindAction(TEXT("LabInventory"), IE_Pressed, this, &AGenesisLabCharacter::ToggleInventory);
    Input->BindAction(TEXT("LabInventorySelect"), IE_Pressed, this, &AGenesisLabCharacter::CycleInventorySelection);
    Input->BindAction(TEXT("LabDropResource"), IE_Pressed, this, &AGenesisLabCharacter::DropSelectedResource);
}


AGenesisLabGameMode* AGenesisLabCharacter::Lab() const { return GetWorld()->GetAuthGameMode<AGenesisLabGameMode>(); }
bool AGenesisLabCharacter::CanNavigate() const { const auto* Mode = Lab(); return Mode && !Mode->IsMenuOpen(); }
void AGenesisLabCharacter::MoveForward(float Value) { if (Value && CanNavigate()) AddMovementInput(GetActorForwardVector(), Value); }
void AGenesisLabCharacter::MoveRight(float Value) { if (Value && CanNavigate()) AddMovementInput(GetActorRightVector(), Value); }
void AGenesisLabCharacter::LookYaw(float Value) { if (Value && CanNavigate()) AddControllerYawInput(Value * Lab()->GetSensitivity()); }
void AGenesisLabCharacter::LookPitch(float Value) { if (Value && CanNavigate()) AddControllerPitchInput(Value * Lab()->GetSensitivity()); }
void AGenesisLabCharacter::JumpPressed() { if (CanNavigate()) Jump(); }
void AGenesisLabCharacter::SprintPressed() { if (CanNavigate()) { bSprintHeld = true; ApplySurvivalMovementSpeed(); } }
void AGenesisLabCharacter::SprintReleased() { bSprintHeld = false; ApplySurvivalMovementSpeed(); }
void AGenesisLabCharacter::ApplySurvivalMovementSpeed()
{
    const bool bSprint = bSprintHeld && GenesisOpenWorld::CanSprint();
    const float Base = bSprint ? 560.f : 300.f;
    GetCharacterMovement()->MaxWalkSpeed = Base * static_cast<float>(GenesisOpenWorld::GetMovementSpeedScale());
}
void AGenesisLabCharacter::Select() { if (CanNavigate()) Lab()->Select(Cast<APlayerController>(Controller)); }
void AGenesisLabCharacter::ClearSelection() { if (CanNavigate()) Lab()->ClearSelection(); }
void AGenesisLabCharacter::SpawnBody() { if (CanNavigate()) Lab()->SpawnBody(); }
void AGenesisLabCharacter::ChangeMass() { if (CanNavigate()) Lab()->ChangeMass(); }
void AGenesisLabCharacter::Impulse() { if (CanNavigate()) Lab()->ApplyImpulse(); }
void AGenesisLabCharacter::RemoveBody() { if (CanNavigate()) Lab()->RemoveBody(); }
void AGenesisLabCharacter::ToggleTime() { if (CanNavigate()) Lab()->ToggleTime(); }
void AGenesisLabCharacter::StepTime() { if (CanNavigate()) Lab()->SingleStep(); }
void AGenesisLabCharacter::Reset() { if (auto* Mode = Lab()) Mode->ResetExperiment(); }
void AGenesisLabCharacter::Save() { if (auto* Mode = Lab()) Mode->SaveExperiment(); }
void AGenesisLabCharacter::Restore() { if (auto* Mode = Lab()) Mode->RestoreExperiment(); }
void AGenesisLabCharacter::Menu() { if (auto* Mode = Lab()) Mode->ToggleMenu(); }
void AGenesisLabCharacter::SensitivityDown() { if (auto* Mode = Lab()) Mode->ChangeSensitivity(-.15); }
void AGenesisLabCharacter::SensitivityUp() { if (auto* Mode = Lab()) Mode->ChangeSensitivity(.15); }
void AGenesisLabCharacter::Exit()
{
    if (const auto* Mode = Lab(); Mode && Mode->IsMenuOpen())
        UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(Controller), EQuitPreference::Quit, false);
}

void AGenesisLabCharacter::CycleWaypoint() { if (CanNavigate()) Lab()->CycleWaypoint(); }
void AGenesisLabCharacter::CycleAtmosphere() { if (CanNavigate()) Lab()->CycleAtmosphere(); }

void AGenesisLabCharacter::ToggleSurveyMap() { if (CanNavigate()) Lab()->ToggleSurveyMap(); }

void AGenesisLabCharacter::ToggleGraphicsPreset() { if (CanNavigate()) Lab()->ToggleGraphicsPreset(); }
void AGenesisLabCharacter::ToggleSurvivalMode() { if (auto* Mode = Lab()) Mode->ToggleSurvivalMode(); }
void AGenesisLabCharacter::FastTravelToWaypoint() { if (CanNavigate()) Lab()->FastTravelToWaypoint(); }

void AGenesisLabCharacter::ToggleSurveyLog() { if (CanNavigate()) Lab()->ToggleSurveyLog(); }

void AGenesisLabCharacter::SaveExplorationProgress() { if (CanNavigate()) Lab()->SaveExplorationProgress(); }
void AGenesisLabCharacter::LoadExplorationProgress() { if (CanNavigate()) Lab()->LoadExplorationProgress(); }

void AGenesisLabCharacter::CollectOrLoadSpecimen() { if (CanNavigate()) Lab()->CollectOrLoadSpecimen(); }

void AGenesisLabCharacter::ToggleSpecimenCatalog() { if (CanNavigate()) Lab()->ToggleSpecimenCatalog(); }
void AGenesisLabCharacter::ToggleControlsHelp() { if (CanNavigate()) Lab()->ToggleControlsHelp(); }

void AGenesisLabCharacter::ToggleSunCycle() { if (CanNavigate()) Lab()->ToggleSunCycle(); }

void AGenesisLabCharacter::NextUndiscoveredWaypoint() { if (CanNavigate()) Lab()->SelectNextUndiscoveredWaypoint(); }
void AGenesisLabCharacter::ToggleSurveyProgress() { if (CanNavigate()) Lab()->ToggleSurveyProgress(); }
void AGenesisLabCharacter::ToggleInventory() { if (CanNavigate()) Lab()->ToggleInventory(); }
void AGenesisLabCharacter::CycleInventorySelection() { if (CanNavigate()) Lab()->CycleInventorySelection(); }
void AGenesisLabCharacter::DropSelectedResource() { if (CanNavigate()) Lab()->DropSelectedResource(); }
