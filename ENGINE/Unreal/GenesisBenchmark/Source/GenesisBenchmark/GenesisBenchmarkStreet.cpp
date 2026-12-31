#include "GenesisBenchmarkStreet.h"
#include "Components/PointLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/Parse.h"

AGenesisBenchmarkStreet::AGenesisBenchmarkStreet()
{
    PrimaryActorTick.bCanEverTick = true;
    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    RootComponent = SceneRoot;
}

void AGenesisBenchmarkStreet::BeginPlay()
{
    Super::BeginPlay();
    bUseGraphite = FParse::Param(FCommandLine::Get(), TEXT("GN001Graphite"));
    FParse::Value(FCommandLine::Get(), TEXT("GN001Candidate="), CandidateName);
    FParse::Value(FCommandLine::Get(), TEXT("GN001Ablation="), AblationName);
    FParse::Value(FCommandLine::Get(), TEXT("GN001Profile="), ProfileName);
    FParse::Value(FCommandLine::Get(), TEXT("GN001SceneOpt="), SceneOptimizationName);
    BuildStreet();
}

void AGenesisBenchmarkStreet::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (MovingGear)
    {
        MovingGear->AddLocalRotation(FRotator(0.f, 0.f, 85.f * DeltaSeconds));
    }
}

UMaterialInterface* AGenesisBenchmarkStreet::ResolveMaterial(const FName& Name) const
{
    if (!bUseGraphite)
    {
        return UMaterial::GetDefaultMaterial(MD_Surface);
    }

    FString MaterialName = TEXT("MI_Graphite_Concrete");
    const FString NameString = Name.ToString();
    if (NameString.Contains(TEXT("Metal")) || NameString.Contains(TEXT("Gear")))
    {
        MaterialName = TEXT("MI_Graphite_Steel");
    }
    else if (NameString.Contains(TEXT("Crate")))
    {
        MaterialName = TEXT("MI_Graphite_Wood");
    }
    else if (NameString.Contains(TEXT("Stone")) || NameString.Contains(TEXT("Tower")) || NameString.Contains(TEXT("Wall")) || NameString.Contains(TEXT("Roof")))
    {
        MaterialName = TEXT("MI_Graphite_Stone");
    }
    else if (NameString.Contains(TEXT("Foliage")))
    {
        MaterialName = TEXT("MI_Graphite_Vegetation");
    }
    else if (NameString.Contains(TEXT("Glass")))
    {
        MaterialName = TEXT("MI_Graphite_Glass");
    }

    if (!ProfileName.IsEmpty())
    {
        const FString MaterialSuffix = MaterialName.RightChop(12);
        MaterialName = FString::Printf(TEXT("MI_R6C_Profile_%s_%s"), *ProfileName, *MaterialSuffix);
    }
    else if (AblationName.Equals(TEXT("AB06"), ESearchCase::IgnoreCase))
    {
        MaterialName = TEXT("MI_Graphite_Concrete");
    }
    else if (AblationName.Equals(TEXT("AB00"), ESearchCase::IgnoreCase) || AblationName.Equals(TEXT("AB03"), ESearchCase::IgnoreCase) || AblationName.Equals(TEXT("AB09"), ESearchCase::IgnoreCase) || AblationName.Equals(TEXT("AB10"), ESearchCase::IgnoreCase) || AblationName.Equals(TEXT("AB12"), ESearchCase::IgnoreCase))
    {
        // These controls are either the frozen master or not active in the current graph.
    }
    else if (AblationName.Equals(TEXT("AB01"), ESearchCase::IgnoreCase))
    {
        const FString MaterialSuffix = MaterialName.RightChop(12);
        MaterialName = FString::Printf(TEXT("MI_R6B_A6_%s"), *MaterialSuffix);
    }
    else if (AblationName.StartsWith(TEXT("AB"), ESearchCase::IgnoreCase))
    {
        const FString MaterialSuffix = MaterialName.RightChop(12);
        MaterialName = FString::Printf(TEXT("MI_R6C_%s_%s"), *AblationName, *MaterialSuffix);
    }
    else if (!CandidateName.IsEmpty() && !CandidateName.Equals(TEXT("A0"), ESearchCase::IgnoreCase))
    {
        const FString MaterialSuffix = MaterialName.RightChop(12);
        MaterialName = FString::Printf(TEXT("MI_R6B_%s_%s"), *CandidateName, *MaterialSuffix);
    }

    const FString AssetPath = FString::Printf(TEXT("/Game/GenesisGraphite/Materials/%s.%s"), *MaterialName, *MaterialName);
    if (UMaterialInterface* GraphiteMaterial = LoadObject<UMaterialInterface>(nullptr, *AssetPath))
    {
        return GraphiteMaterial;
    }

    UE_LOG(LogTemp, Error, TEXT("GN001 graphite material missing: %s; falling back to stock surface"), *AssetPath);
    return UMaterial::GetDefaultMaterial(MD_Surface);
}

void AGenesisBenchmarkStreet::SetR6BState(int32 State)
{
    if (!MovingGear)
    {
        return;
    }

    const FVector BaseGearLocation(-250.f, -200.f, 270.f);
    FVector GearLocation = BaseGearLocation;
    FRotator GearRotation = FRotator::ZeroRotator;
    if (State == 5 || State == 7)
    {
        GearLocation += FVector(260.f, 80.f, 0.f);
    }
    if (State == 6 || State == 7 || State == 8)
    {
        GearRotation = FRotator(0.f, 0.f, 65.f);
    }
    MovingGear->SetRelativeLocation(GearLocation);
    MovingGear->SetRelativeRotation(GearRotation);

    if (DynamicLight)
    {
        const float Intensity = State == 9 ? 38000.f : (State == 10 ? 7000.f : 22000.f);
        DynamicLight->SetIntensity(Intensity);
        DynamicLight->SetRelativeLocation(State == 10 ? FVector(-900.f, 300.f, 700.f) : FVector(0.f, 0.f, 900.f));
    }
}

UStaticMeshComponent* AGenesisBenchmarkStreet::AddShape(const FName& Name, const FVector& Location, const FVector& Scale, const FLinearColor& Ink, bool bSphere, bool bCylinder)
{
    const TCHAR* MeshPath = bSphere ? TEXT("/Engine/BasicShapes/Sphere.Sphere") : (bCylinder ? TEXT("/Engine/BasicShapes/Cylinder.Cylinder") : TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
    if (!Mesh)
    {
        return nullptr;
    }

    UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this, Name);
    Component->SetupAttachment(SceneRoot);
    Component->SetStaticMesh(Mesh);
    Component->SetRelativeLocation(Location);
    Component->SetRelativeScale3D(Scale);
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Component->RegisterComponent();

    Component->SetMaterial(0, ResolveMaterial(Name));
    return Component;
}

void AGenesisBenchmarkStreet::BuildStreet()
{
    if (bBuilt)
    {
        return;
    }
    bBuilt = true;

    const FLinearColor Paper(0.82f, 0.80f, 0.75f, 1.f);
    const FLinearColor Graphite(0.06f, 0.055f, 0.05f, 1.f);
    const FLinearColor GraphiteMid(0.20f, 0.19f, 0.17f, 1.f);
    const FLinearColor GraphiteLight(0.48f, 0.46f, 0.42f, 1.f);

    AddShape(TEXT("PaperGround"), FVector(0.f, 0.f, -35.f), FVector(28.f, 28.f, 0.25f), Paper);
    AddShape(TEXT("DiagnosticCube"), FVector(500.f, 0.f, 120.f), FVector(1.5f, 1.5f, 1.5f), GraphiteLight);
    AddShape(TEXT("DiagnosticSphere"), FVector(800.f, 0.f, 150.f), FVector(1.5f, 1.5f, 1.5f), GraphiteMid, true);
    AddShape(TEXT("DiagnosticBackstop"), FVector(1100.f, 0.f, 300.f), FVector(0.25f, 8.f, 4.f), Graphite);
    AddShape(TEXT("StoneWall"), FVector(1000.f, 0.f, 240.f), FVector(0.35f, 12.f, 2.4f), GraphiteMid);
    AddShape(TEXT("WallCap"), FVector(940.f, 0.f, 520.f), FVector(1.0f, 13.f, 0.18f), Graphite);
    AddShape(TEXT("GothicTower"), FVector(1500.f, 650.f, 500.f), FVector(3.0f, 3.0f, 5.0f), Graphite);
    AddShape(TEXT("TowerRoof"), FVector(1500.f, 650.f, 1120.f), FVector(3.8f, 3.8f, 1.2f), Graphite, false, true);
    AddShape(TEXT("MetalPanel"), FVector(450.f, -650.f, 180.f), FVector(0.12f, 4.5f, 1.8f), GraphiteLight);
    AddShape(TEXT("Crate"), FVector(-350.f, 280.f, 90.f), FVector(1.2f, 1.2f, 0.9f), GraphiteMid);
    AddShape(TEXT("GlassWindow"), FVector(700.f, 650.f, 260.f), FVector(0.08f, 3.0f, 2.0f), GraphiteLight);
    AddShape(TEXT("FoliageTrunk"), FVector(-900.f, -500.f, 300.f), FVector(0.35f, 0.35f, 3.f), GraphiteMid, false, true);
    AddShape(TEXT("FoliageCrown"), FVector(-900.f, -500.f, 720.f), FVector(3.2f, 3.2f, 2.2f), GraphiteLight, true);
    MovingGear = AddShape(TEXT("MovingGear"), FVector(-250.f, -200.f, 270.f), FVector(2.2f, 0.35f, 2.2f), Graphite, true);

    for (int32 i = -5; i <= 5; ++i)
    {
        const FVector Location(i * 230.f, 70.f, 8.f);
        const FVector Scale(0.018f, 8.f, 0.018f);
        if (SceneOptimizationName.Equals(TEXT("INSTANCED_INK"), ESearchCase::IgnoreCase))
        {
            if (!InstancedInkStrokes)
            {
                UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
                if (Mesh)
                {
                    InstancedInkStrokes = NewObject<UInstancedStaticMeshComponent>(this, TEXT("InstancedInkStrokes"));
                    InstancedInkStrokes->SetupAttachment(SceneRoot);
                    InstancedInkStrokes->SetStaticMesh(Mesh);
                    InstancedInkStrokes->SetMobility(EComponentMobility::Static);
                    InstancedInkStrokes->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
                    InstancedInkStrokes->SetMaterial(0, ResolveMaterial(TEXT("InkStroke")));
                    InstancedInkStrokes->RegisterComponent();
                }
            }
            if (InstancedInkStrokes)
            {
                InstancedInkStrokes->AddInstance(FTransform(FRotator::ZeroRotator, Location, Scale));
            }
        }
        else
        {
            AddShape(FName(*FString::Printf(TEXT("InkStroke_%d"), i)), Location, Scale, Graphite);
        }
    }

    if (!SceneOptimizationName.Equals(TEXT("NO_DYNAMIC_LIGHT"), ESearchCase::IgnoreCase))
    {
        DynamicLight = NewObject<UPointLightComponent>(this, TEXT("DynamicLight"));
        DynamicLight->SetupAttachment(SceneRoot);
        DynamicLight->SetRelativeLocation(FVector(0.f, 0.f, 900.f));
        DynamicLight->SetIntensity(22000.f);
        DynamicLight->SetLightColor(FLinearColor::White);
        DynamicLight->SetAttenuationRadius(4500.f);
        DynamicLight->RegisterComponent();
    }

    UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(this, TEXT("GraphiteSun"));
    Sun->SetupAttachment(SceneRoot);
    Sun->SetRelativeRotation(FRotator(-48.f, -32.f, 0.f));
    Sun->SetIntensity(4.f);
    Sun->SetLightColor(FLinearColor::White);
    Sun->RegisterComponent();

    UE_LOG(LogTemp, Display, TEXT("GN001 street built: wall, tower, metal, crate, glass, foliage, moving gear, lights; graphite=%s candidate=%s ablation=%s profile=%s scene_opt=%s instanced_ink_instances=%d"),
        bUseGraphite ? TEXT("enabled") : TEXT("disabled"), CandidateName.IsEmpty() ? TEXT("A0") : *CandidateName, AblationName.IsEmpty() ? TEXT("none") : *AblationName, ProfileName.IsEmpty() ? TEXT("none") : *ProfileName, SceneOptimizationName.IsEmpty() ? TEXT("none") : *SceneOptimizationName, InstancedInkStrokes ? InstancedInkStrokes->GetInstanceCount() : 0);
}
