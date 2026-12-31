#include "GenesisBenchmarkCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"

AGenesisBenchmarkCharacter::AGenesisBenchmarkCharacter()
{
    GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);
    bUseControllerRotationYaw = true;
    GetCharacterMovement()->bOrientRotationToMovement = false;
    GetCharacterMovement()->MaxWalkSpeed = 440.f;

    USpringArmComponent* Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("ViewArm"));
    Arm->SetupAttachment(RootComponent);
    Arm->TargetArmLength = 0.f;
    Arm->bUsePawnControlRotation = true;

    UCameraComponent* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);
    Camera->bUsePawnControlRotation = false;
    Camera->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
}

void AGenesisBenchmarkCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    PlayerInputComponent->BindAxis(TEXT("MoveForward"), this, &AGenesisBenchmarkCharacter::MoveForward);
    PlayerInputComponent->BindAxis(TEXT("MoveRight"), this, &AGenesisBenchmarkCharacter::MoveRight);
    PlayerInputComponent->BindAxis(TEXT("Turn"), this, &APawn::AddControllerYawInput);
    PlayerInputComponent->BindAxis(TEXT("LookUp"), this, &APawn::AddControllerPitchInput);
}

void AGenesisBenchmarkCharacter::MoveForward(float Value)
{
    if (Controller && Value != 0.f)
    {
        AddMovementInput(GetActorForwardVector(), Value);
    }
}

void AGenesisBenchmarkCharacter::MoveRight(float Value)
{
    if (Controller && Value != 0.f)
    {
        AddMovementInput(GetActorRightVector(), Value);
    }
}
