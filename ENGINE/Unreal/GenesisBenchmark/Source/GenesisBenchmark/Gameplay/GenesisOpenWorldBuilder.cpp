#include "GenesisOpenWorldBuilder.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace GenesisOpenWorld
{
namespace
{
constexpr double ChunkSizeCm = 8000.0; // 80 m per chunk
constexpr int32 StreamRadius = 2;      // 5x5 = 25 active chunks max (400 m x 400 m sliding window)
constexpr int32 QuadsPerChunk = 16;
constexpr double UVScale = 1.0 / 400.0;

struct FLandmark
{
    const TCHAR* Name;
    double X;
    double Y;
    double RadiusCm;
};

constexpr FLandmark Landmarks[] = {
    { TEXT("LAB 01"),             365.0,      0.0,  1100.0 },
    { TEXT("MONOLITH ARRAY"),   -4800.0,   1200.0,  1800.0 },
    { TEXT("OBSERVATION RIDGE"),-2200.0,   7800.0,  1800.0 },
    { TEXT("FIELD STATION 02"), -3600.0,  -7200.0,  2200.0 },
    { TEXT("ARCHIVE VAULT"),    -2200.0,  18500.0,  2600.0 },
    { TEXT("CONTAINMENT ROTUNDA 03"), -10400.0, 1200.0, 2200.0 },
    { TEXT("FAR WEST BEACON"), -44000.0,      0.0,  2600.0 },
    { TEXT("RIFT CANYON OUTPOST"), 13000.0,   0.0,  3200.0 },
    { TEXT("BADLANDS OBSERVATORY"), -21000.0, -11000.0, 2600.0 },
    { TEXT("NORTH POLAR RELAY"), -2200.0,  32000.0, 2800.0 },
    { TEXT("INFINITE ARCHIVE SPIRE"), -14500.0, 16500.0, 2800.0 },
    { TEXT("BASALT CAVERN GROTTO"),  13000.0, -11000.0, 2800.0 },
    { TEXT("SUNKEN SEISMIC VAULT"), -24500.0,   9000.0, 2800.0 },
    { TEXT("APEX PANORAMA OVERLOOK"), -8000.0, -24500.0, 3200.0 },
    { TEXT("VAULTED DRAFTING GALLERY"), 16500.0, 15500.0, 3000.0 },
    { TEXT("CANTILEVER ARCHIVE CITADEL"), 22000.0, -19500.0, 3200.0 },
    { TEXT("MONOLITH PENDULUM ROTUNDA"), -26000.0, -22000.0, 3000.0 },
    { TEXT("SUBTERRANEAN CATWALK CONCOURSE"), 19500.0, 25500.0, 3000.0 },
    { TEXT("GANTRY DRYDOCK SLIP"), 33000.0, 9000.0, 3000.0 },
    { TEXT("GRAPHITE GEARWORKS HALL"), -36000.0, 21000.0, 3000.0 },
    { TEXT("VAULTED ARCHIVE READING ROOM"), 8000.0, 36000.0, 3000.0 },
    { TEXT("ANNULAR CONTROL GALLERY"), 42000.0, -22000.0, 3000.0 },
    { TEXT("TERRACED SPECIMEN LABORATORY"), -46000.0, -14000.0, 3000.0 },
    { TEXT("COLLAPSED STACK ALLEY"), 46000.0, 24000.0, 3000.0 },
    { TEXT("MOUNTAIN STREAM CROSSING"), 8000.0, -40000.0, 3200.0 },
    { TEXT("ROCKET FUEL DEPOT"), -28000.0, 40000.0, 3000.0 },
};

struct FStreamState
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<AActor> TerrainHost;
    TWeakObjectPtr<USceneComponent> TerrainRoot;
    TWeakObjectPtr<UMaterialInterface> Concrete;
    TWeakObjectPtr<UStaticMesh> Cube;
    TWeakObjectPtr<UMaterialInterface> Steel;
    TWeakObjectPtr<UMaterialInterface> Stone;
    TWeakObjectPtr<UExponentialHeightFogComponent> FogComp;
    struct FChunkPropSpec
    {
        FTransform Transform;
        bool bSteel = false;
    };
    TMap<FIntPoint, TWeakObjectPtr<UProceduralMeshComponent>> ActiveChunks;
    TMap<FIntPoint, TArray<FChunkPropSpec>> ChunkPropSpecs;
    TMap<TPair<UMaterialInterface*, bool>, TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>> StaticBatches;
    TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent> ChunkPropStoneISM;
    TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent> ChunkPropSteelISM;
    TSet<int32> DiscoveredSites;
    FIntPoint LastCenterChunk = FIntPoint(INT32_MAX, INT32_MAX);
    int32 TotalLoaded = 0;
    int32 TotalUnloaded = 0;
    int32 ActivePropsCount = 0;
    int32 TotalPropsUnloaded = 0;
    int32 TotalStaticInstances = 0;
    bool bChunkPropsDirty = false;
    TSet<int32> LoggedTerminals;
    TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent> DustISM;
    TArray<FVector> DustOffsets;
    double DustClock = 0.0;
    TSet<int32> CollectedSpecimens;
    int32 CarriedSpecimenIdx = -1;
    TSet<int32> MeasuredSpecimens;
    TSet<int32> DepletedResourceNodes;
    int32 ScrapMetalCount = 0;
    int32 StoneResourceCount = 0;
    int32 EnergyCellCount = 0;
    // CORE-006-B
    int32 SelectedInventoryKind = 0;
    struct FDroppedResourcePile
    {
        int32 Kind = 0;
        int32 Count = 0;
        FVector Location = FVector::ZeroVector;
        TWeakObjectPtr<AActor> Visual;
    };
    TArray<FDroppedResourcePile> DroppedPiles;
    // CORE-006-D
    double Stamina = 100.0;
    double EnergyReserve = 100.0;
    double CellRechargeCredit = 0.0;
    // CORE-006-E
    double SurvivalClockSeconds = 0.0;
    double Warmth = 100.0;
    double Hydration = 100.0;
    bool bColdExperienced = false;
    // CORE-006-F
    bool bWorkbenchRepaired = false;
    bool bWaterRecipeUnlocked = false;
    int32 InsulationCount = 0;
    int32 PurifiedWaterCount = 0;
    int32 SelectedRecipe = 0;
    // CORE-006-G: 0 = Simplified (default), 1 = Disabled.
    bool bSurvivalDisabled = false;
    int32 RecoveryCount = 0;
};


FStreamState GStream;

double SmoothStep(double Edge0, double Edge1, double X)
{
    const double T = FMath::Clamp((X - Edge0) / (Edge1 - Edge0), 0.0, 1.0);
    return T * T * (3.0 - 2.0 * T);
}

double RawTerrainCm(double X, double Y)
{
    const double Xm = X * 0.01;
    const double Ym = Y * 0.01;
    double H = 0.0;
    H += 220.0 * FMath::Sin(Xm * 0.045 + 0.4) * FMath::Cos(Ym * 0.041 - 0.2);
    H += 140.0 * FMath::Sin((Xm * 0.072 - Ym * 0.058) + 1.1);
    H += 65.0 * FMath::Cos(Xm * 0.14 + Ym * 0.12);
    // Broad outer-world macro undulations continuous to infinity
    H += 420.0 * FMath::Sin(Xm * 0.012 - 0.3) * FMath::Sin(Ym * 0.011 + 0.7);

    // North Observation Ridge plateau around (-2200, 7800) rising to ~10 m
    const double RidgeDx = (X - (-2200.0)) / 3600.0;
    const double RidgeDy = (Y - 7800.0) / 3000.0;
    H += 980.0 * FMath::Exp(-(RidgeDx * RidgeDx + RidgeDy * RidgeDy) * 1.15);

    // Gentle valley depression near South Field Station 02 (-3600, -7200)
    const double SouthDx = (X - (-3600.0)) / 4200.0;
    const double SouthDy = (Y - (-7200.0)) / 4200.0;
    H -= 220.0 * FMath::Exp(-(SouthDx * SouthDx + SouthDy * SouthDy));

    // Monolith Array gentle rise (-4800, 1200)
    const double MonoDx = (X - (-4800.0)) / 3200.0;
    const double MonoDy = (Y - 1200.0) / 3200.0;
    H += 280.0 * FMath::Exp(-(MonoDx * MonoDx + MonoDy * MonoDy));

    // Subtle geological strata terracing
    H += 24.0 * FMath::Sin(H * 0.025);

    // Biome 2: Fractured Badlands (X < -11000) â€” stepped graphite mesa strata
    const double BadlandsW = SmoothStep(-11000.0, -16500.0, X);
    if (BadlandsW > 0.001)
    {
        const double MesaRaw = H + 520.0 * FMath::Sin(Xm * 0.031 + 0.5) * FMath::Cos(Ym * 0.029 - 0.3);
        const double Stepped = FMath::RoundToDouble(MesaRaw / 180.0) * 180.0;
        H = FMath::Lerp(H, Stepped, BadlandsW * 0.85);
    }

    // Biome 3: Graphite Dunes (X > +4500) â€” long wind-sculpted ridge waves
    const double DunesW = SmoothStep(4500.0, 8200.0, X);
    if (DunesW > 0.001)
    {
        const double DuneWave = 310.0 * FMath::Sin(Xm * 0.068 + FMath::Sin(Ym * 0.028) * 1.45)
                              + 95.0 * FMath::Cos(Xm * 0.14 - Ym * 0.04);
        H = FMath::Lerp(H, 160.0 + DuneWave, DunesW * 0.88);
    }

    // Biome 4: The Rift Canyon (N-S carved canyon around X = 13000)
    const double CanyonCenterX = 13000.0 + 750.0 * FMath::Sin(Y * 0.00022);
    const double CanyonDx = FMath::Abs(X - CanyonCenterX);
    const double CanyonMask = 1.0 - SmoothStep(1800.0, 4200.0, CanyonDx);
    if (CanyonMask > 0.001)
    {
        const double CanyonFloor = -1350.0 + 45.0 * FMath::Sin(Ym * 0.08);
        H = FMath::Lerp(H, CanyonFloor, CanyonMask);
    }
    return H;
}

UHierarchicalInstancedStaticMeshComponent* GetOrCreateStaticBatch(UWorld* World, UStaticMesh* Cube, UMaterialInterface* Material, bool bSolid)
{
    const TPair<UMaterialInterface*, bool> Key(Material, bSolid);
    if (auto* Found = GStream.StaticBatches.Find(Key))
    {
        if (Found->IsValid()) return Found->Get();
    }
    AActor* Host = GStream.TerrainHost.Get();
    USceneComponent* Root = GStream.TerrainRoot.Get();
    if (!Host || !Root) return nullptr;
    auto* ISM = NewObject<UHierarchicalInstancedStaticMeshComponent>(Host);
    ISM->SetMobility(EComponentMobility::Static);
    ISM->SetStaticMesh(Cube);
    if (Material) ISM->SetMaterial(0, Material);
    ISM->SetCastShadow(false);
    ISM->SetCullDistances(0, 18000);
    ISM->bAffectDistanceFieldLighting = false;
    ISM->bAffectDynamicIndirectLighting = false;
    ISM->SetSimulatePhysics(false);
    ISM->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    if (bSolid) ISM->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
    ISM->SetupAttachment(Root);
    ISM->RegisterComponent();
    GStream.StaticBatches.Add(Key, ISM);
    return ISM;
}

void RebuildChunkPropBatches()
{
    if (!GStream.bChunkPropsDirty) return;
    GStream.bChunkPropsDirty = false;
    AActor* Host = GStream.TerrainHost.Get();
    USceneComponent* Root = GStream.TerrainRoot.Get();
    if (!Host || !Root || !GStream.Cube.IsValid()) return;

    auto EnsurePropISM = [&](TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>& Slot, UMaterialInterface* Mat) -> UHierarchicalInstancedStaticMeshComponent*
    {
        if (Slot.IsValid()) return Slot.Get();
        auto* ISM = NewObject<UHierarchicalInstancedStaticMeshComponent>(Host);
        ISM->SetMobility(EComponentMobility::Movable);
        ISM->SetStaticMesh(GStream.Cube.Get());
        if (Mat) ISM->SetMaterial(0, Mat);
        ISM->SetCastShadow(false);
    ISM->SetCullDistances(0, 10000);
    ISM->bAffectDistanceFieldLighting = false;
    ISM->bAffectDynamicIndirectLighting = false;
        ISM->SetSimulatePhysics(false);
        ISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        ISM->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
        ISM->SetupAttachment(Root);
        ISM->RegisterComponent();
        Slot = ISM;
        return ISM;
    };

    UHierarchicalInstancedStaticMeshComponent* StoneISM = EnsurePropISM(GStream.ChunkPropStoneISM, GStream.Stone.Get());
    UHierarchicalInstancedStaticMeshComponent* SteelISM = EnsurePropISM(GStream.ChunkPropSteelISM, GStream.Steel.Get());
    TArray<FTransform> StoneXforms, SteelXforms;
    for (const auto& Pair : GStream.ChunkPropSpecs)
    {
        for (const auto& Spec : Pair.Value)
        {
            if (Spec.bSteel) SteelXforms.Add(Spec.Transform);
            else StoneXforms.Add(Spec.Transform);
        }
    }
    StoneISM->ClearInstances();
    SteelISM->ClearInstances();
    if (StoneXforms.Num() > 0) StoneISM->AddInstances(StoneXforms, false, true);
    if (SteelXforms.Num() > 0) SteelISM->AddInstances(SteelXforms, false, true);
}

void SpawnBox(UWorld* World, UStaticMesh* Cube, const FVector& Centre, const FVector& Size,
    UMaterialInterface* Material, bool bSolid = true, const FRotator& Rotation = FRotator::ZeroRotator)
{
    if (auto* ISM = GetOrCreateStaticBatch(World, Cube, Material, bSolid))
    {
        ISM->AddInstance(FTransform(Rotation, Centre, Size / 100.0), true);
        ++GStream.TotalStaticInstances;
        return;
    }
    auto* Actor = World->SpawnActor<AStaticMeshActor>(Centre, Rotation);
    auto* Mesh = Actor->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Static);
    Mesh->SetStaticMesh(Cube);
    Mesh->SetWorldScale3D(Size / 100.0);
    if (Material) Mesh->SetMaterial(0, Material);
    Mesh->SetCastShadow(false);
    Mesh->bCastContactShadow = false;
    Mesh->SetCachedMaxDrawDistance(18000.f);
    Mesh->bAffectDistanceFieldLighting = false;
    Mesh->bAffectDynamicIndirectLighting = false;
    Mesh->SetSimulatePhysics(false);
    Mesh->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    if (bSolid) Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
}

void SpawnLabel(UWorld* World, const FVector& Centre, const FRotator& Rotation, const TCHAR* Text, float Size)
{
    auto* Actor = World->SpawnActor<AActor>(Centre, Rotation);
    auto* Label = NewObject<UTextRenderComponent>(Actor);
    Actor->SetRootComponent(Label);
    Label->RegisterComponent();
    Label->SetText(FText::FromString(Text));
    Label->SetWorldSize(Size);
    Label->SetTextRenderColor(FColor(232, 232, 232));
    Label->SetHorizontalAlignment(EHTA_Center);
    Label->SetVerticalAlignment(EVRTA_TextCenter);
    Label->SetCachedMaxDrawDistance(3800.f);
}

void SpawnLamp(UWorld* World, const FVector& Position, float Radius, float Intensity)
{
    auto* Fixture = World->SpawnActor<APointLight>(Position, FRotator::ZeroRotator);
    auto* Lamp = CastChecked<UPointLightComponent>(Fixture->GetLightComponent());
    Lamp->SetMobility(EComponentMobility::Movable);
    Lamp->SetLightColor(FLinearColor(1.f, 1.f, 1.f));
    Lamp->SetUseInverseSquaredFalloff(false);
    Lamp->SetIntensityUnits(ELightUnits::Unitless);
    Lamp->SetAttenuationRadius(Radius);
    Lamp->SetLightFalloffExponent(2.0f);
    Lamp->SetIntensity(Intensity);
    Lamp->SetCastShadows(false);
    Lamp->MaxDrawDistance = 4500.f;
    Lamp->MaxDistanceFadeRange = 2000.f;
}

const TCHAR* CardinalFromYaw(double YawDeg)
{
    double A = FMath::Fmod(YawDeg, 360.0);
    if (A < 0.0) A += 360.0;
    if (A < 22.5 || A >= 337.5) return TEXT("E");
    if (A < 67.5) return TEXT("SE");
    if (A < 112.5) return TEXT("S");
    if (A < 157.5) return TEXT("SW");
    if (A < 202.5) return TEXT("W");
    if (A < 247.5) return TEXT("NW");
    if (A < 292.5) return TEXT("N");
    return TEXT("NE");
}

void BuildChunk(const FIntPoint& Coord)
{
    if (!GStream.TerrainHost.IsValid() || !GStream.TerrainRoot.IsValid()) return;
    if (GStream.ActiveChunks.Contains(Coord)) return;

    auto* Mesh = NewObject<UProceduralMeshComponent>(
        GStream.TerrainHost.Get(),
        *FString::Printf(TEXT("StreamChunk_%d_%d"), Coord.X, Coord.Y));
    Mesh->SetupAttachment(GStream.TerrainRoot.Get());
    Mesh->SetMobility(EComponentMobility::Static);
    Mesh->bUseComplexAsSimpleCollision = true;
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
    Mesh->SetCastShadow(false);
    Mesh->bCastContactShadow = false;
    Mesh->SetCachedMaxDrawDistance(18000.f);
    Mesh->bAffectDistanceFieldLighting = false;
    Mesh->bAffectDynamicIndirectLighting = false;
    Mesh->RegisterComponent();

    constexpr int32 VertsPerSide = QuadsPerChunk + 1;
    constexpr double StepCm = ChunkSizeCm / QuadsPerChunk;
    TArray<FVector> Verts;
    TArray<FVector> Normals;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    TArray<FProcMeshTangent> Tangents;
    TArray<int32> Tris;
    Verts.Reserve(VertsPerSide * VertsPerSide);
    Normals.Reserve(VertsPerSide * VertsPerSide);
    UVs.Reserve(VertsPerSide * VertsPerSide);
    Tris.Reserve(QuadsPerChunk * QuadsPerChunk * 6);

    const double OriginX = Coord.X * ChunkSizeCm;
    const double OriginY = Coord.Y * ChunkSizeCm;

    for (int32 Iy = 0; Iy < VertsPerSide; ++Iy)
    {
        const double Y = OriginY + Iy * StepCm;
        for (int32 Ix = 0; Ix < VertsPerSide; ++Ix)
        {
            const double X = OriginX + Ix * StepCm;
            const double Z = SampleTerrainHeightCm(X, Y);
            Verts.Add(FVector(X, Y, Z));

            const double Eps = 60.0;
            const double Hx = SampleTerrainHeightCm(X + Eps, Y) - SampleTerrainHeightCm(X - Eps, Y);
            const double Hy = SampleTerrainHeightCm(X, Y + Eps) - SampleTerrainHeightCm(X, Y - Eps);
            FVector N(-Hx / (2.0 * Eps), -Hy / (2.0 * Eps), 1.0);
            N.Normalize();
            Normals.Add(N);
            UVs.Add(FVector2D(X * UVScale, Y * UVScale));
        }
    }

    for (int32 Iy = 0; Iy < QuadsPerChunk; ++Iy)
    {
        for (int32 Ix = 0; Ix < QuadsPerChunk; ++Ix)
        {
            const int32 I00 = Iy * VertsPerSide + Ix;
            const int32 I10 = I00 + 1;
            const int32 I01 = I00 + VertsPerSide;
            const int32 I11 = I01 + 1;
            Tris.Add(I00); Tris.Add(I01); Tris.Add(I10);
            Tris.Add(I10); Tris.Add(I01); Tris.Add(I11);
        }
    }

    Mesh->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, Colors, Tangents, true);
    const bool bOuterChunk = (FMath::Abs(Coord.X) >= 2 || FMath::Abs(Coord.Y) >= 2);
    Mesh->SetMaterial(0, bOuterChunk ? GStream.Stone.Get() : GStream.Concrete.Get());

    GStream.ActiveChunks.Add(Coord, Mesh);
    ++GStream.TotalLoaded;

    // Deterministic procedural graphite architectural ruins/pylons for outer streamed chunks
    if (bOuterChunk && GStream.World.IsValid() && GStream.Cube.IsValid())
    {
        const uint32 Hash = HashCombine(GetTypeHash(Coord.X * 73856093), GetTypeHash(Coord.Y * 19349663));
        const double Px = OriginX + 1800.0 + double(Hash % 4400);
        const double Py = OriginY + 1800.0 + double((Hash >> 12) % 4400);
        bool bClear = true;
        for (int32 i = 0; i < UE_ARRAY_COUNT(Landmarks); ++i)
        {
            if (FVector2D::Distance(FVector2D(Px, Py), FVector2D(Landmarks[i].X, Landmarks[i].Y)) < Landmarks[i].RadiusCm + 1200.0)
            {
                bClear = false;
                break;
            }
        }
        if (bClear)
        {
            const double Gz = SampleTerrainHeightCm(Px, Py);
            const double H = 480.0 + double((Hash >> 4) % 920);
            const double Yaw = double((Hash >> 8) % 180);
            TArray<FStreamState::FChunkPropSpec> Props;
            Props.Add({ FTransform(FRotator(0, Yaw, 0), FVector(Px, Py, Gz + H * 0.42), FVector(90, 180, H) / 100.0), false });
            if ((Hash & 1u) == 0u)
            {
                Props.Add({ FTransform(FRotator(0, Yaw, 0), FVector(Px + 140.0, Py, Gz + H * 0.72), FVector(380, 70, 56) / 100.0), true });
            }
            GStream.ActivePropsCount += Props.Num();
            GStream.ChunkPropSpecs.Add(Coord, MoveTemp(Props));
            GStream.bChunkPropsDirty = true;
        }
    }
}
} // namespace

double SampleTerrainHeightCm(double X, double Y)
{
    double Z = RawTerrainCm(X, Y);

    // 1. Flat plateau around Laboratory 01 and its west portal apron
    {
        const double Dx = FMath::Max(0.0, FMath::Max(-1100.0 - X, X - 1450.0));
        const double Dy = FMath::Max(0.0, FMath::Abs(Y) - 750.0);
        const double Blend = SmoothStep(150.0, 1400.0, FMath::Sqrt(Dx * Dx + Dy * Dy));
        Z = FMath::Lerp(-24.0, Z, Blend);
    }
    // 2. Level pad around Field Station 02 & Outdoor Test Pad (-3600, -7500)
    {
        const double Dx = FMath::Max(0.0, FMath::Abs(X - (-3550.0)) - 950.0);
        const double Dy = FMath::Max(0.0, FMath::Abs(Y - (-7550.0)) - 750.0);
        const double Blend = SmoothStep(120.0, 1100.0, FMath::Sqrt(Dx * Dx + Dy * Dy));
        Z = FMath::Lerp(-220.0, Z, Blend);
    }
    // 3. Level plinth plateau for Enterable Archive Vault (-2200, 18500)
    {
        const double Dx = FMath::Max(0.0, FMath::Abs(X - (-2200.0)) - 1100.0);
        const double Dy = FMath::Max(0.0, FMath::Abs(Y - 18500.0) - 1800.0);
        const double Blend = SmoothStep(150.0, 1300.0, FMath::Sqrt(Dx * Dx + Dy * Dy));
        Z = FMath::Lerp(480.0, Z, Blend);
    }
    // 3b. Level plateau for Containment Rotunda 03 (-10400, 1200)
    {
        const double Dist = FVector2D::Distance(FVector2D(X, Y), FVector2D(-10400.0, 1200.0));
        const double Blend = SmoothStep(1200.0, 2600.0, Dist);
        Z = FMath::Lerp(120.0, Z, Blend);
    }
    // 4. Level plinth around Far West Horizon Beacon (-44000, 0)
    {
        const double Dist = FVector2D::Distance(FVector2D(X, Y), FVector2D(-44000.0, 0.0));
        const double Blend = SmoothStep(900.0, 2200.0, Dist);
        Z = FMath::Lerp(320.0, Z, Blend);
    }
    // 5. Rift Canyon Floor Outpost flat terrace (13000, 0) & Bridge Rim Abutments (8500,0) / (17500,0)
    {
        const double FloorD = FVector2D::Distance(FVector2D(X, Y), FVector2D(13000.0, 0.0));
        Z = FMath::Lerp(-1350.0, Z, SmoothStep(900.0, 1750.0, FloorD));
        const double WestRimD = FVector2D::Distance(FVector2D(X, Y), FVector2D(8200.0, 0.0));
        Z = FMath::Lerp(180.0, Z, SmoothStep(700.0, 1400.0, WestRimD));
        const double EastRimD = FVector2D::Distance(FVector2D(X, Y), FVector2D(17800.0, 0.0));
        Z = FMath::Lerp(180.0, Z, SmoothStep(700.0, 1400.0, EastRimD));
        const double BadObsD = FVector2D::Distance(FVector2D(X, Y), FVector2D(-21000.0, -11000.0));
        Z = FMath::Lerp(640.0, Z, SmoothStep(900.0, 1900.0, BadObsD));
        const double PolarD = FVector2D::Distance(FVector2D(X, Y), FVector2D(-2200.0, 32000.0));
        Z = FMath::Lerp(480.0, Z, SmoothStep(1300.0, 2400.0, PolarD));
        const double SpireD = FVector2D::Distance(FVector2D(X, Y), FVector2D(-14500.0, 16500.0));
        Z = FMath::Lerp(480.0, Z, SmoothStep(1350.0, 2450.0, SpireD));
        const double CavD = FVector2D::Distance(FVector2D(X, Y), FVector2D(13000.0, -11000.0));
        Z = FMath::Lerp(-1350.0, Z, SmoothStep(1200.0, 2200.0, CavD));
        const double SeisD = FVector2D::Distance(FVector2D(X, Y), FVector2D(-24500.0, 9000.0));
        Z = FMath::Lerp(-850.0, Z, SmoothStep(1150.0, 2300.0, SeisD));
        const double ApexD = FVector2D::Distance(FVector2D(X, Y), FVector2D(-8000.0, -24500.0));
        Z = FMath::Lerp(4200.0, Z, SmoothStep(1300.0, 3100.0, ApexD));
        const double DraftD = FVector2D::Distance(FVector2D(X, Y), FVector2D(16500.0, 15500.0));
        Z = FMath::Lerp(1200.0, Z, SmoothStep(1500.0, 2900.0, DraftD));
        const double CitD = FVector2D::Distance(FVector2D(X, Y), FVector2D(22000.0, -19500.0));
        Z = FMath::Lerp(2600.0, Z, SmoothStep(1500.0, 3000.0, CitD));
        const double PendD = FVector2D::Distance(FVector2D(X, Y), FVector2D(-26000.0, -22000.0));
        Z = FMath::Lerp(1800.0, Z, SmoothStep(1400.0, 2800.0, PendD));
        const double ConcD = FVector2D::Distance(FVector2D(X, Y), FVector2D(19500.0, 25500.0));
        Z = FMath::Lerp(-600.0, Z, SmoothStep(1600.0, 3200.0, ConcD));
        const double DryD = FVector2D::Distance(FVector2D(X, Y), FVector2D(33000.0, 9000.0));
        Z = FMath::Lerp(300.0, Z, SmoothStep(1800.0, 3400.0, DryD));
        const double GearD = FVector2D::Distance(FVector2D(X, Y), FVector2D(-36000.0, 21000.0));
        Z = FMath::Lerp(800.0, Z, SmoothStep(1800.0, 3400.0, GearD));
        const double ReadD = FVector2D::Distance(FVector2D(X, Y), FVector2D(8000.0, 36000.0));
        Z = FMath::Lerp(500.0, Z, SmoothStep(1800.0, 3400.0, ReadD));
        const double CtrlD = FVector2D::Distance(FVector2D(X, Y), FVector2D(42000.0, -22000.0));
        Z = FMath::Lerp(400.0, Z, SmoothStep(1800.0, 3400.0, CtrlD));
        const double LabD = FVector2D::Distance(FVector2D(X, Y), FVector2D(-46000.0, -14000.0));
        Z = FMath::Lerp(600.0, Z, SmoothStep(1800.0, 3400.0, LabD));
        const double AlleyD = FVector2D::Distance(FVector2D(X, Y), FVector2D(46000.0, 24000.0));
        Z = FMath::Lerp(200.0, Z, SmoothStep(1800.0, 3400.0, AlleyD));
        const double StreamD = FVector2D::Distance(FVector2D(X, Y), FVector2D(8000.0, -40000.0));
        Z = FMath::Lerp(300.0, Z, SmoothStep(1800.0, 3400.0, StreamD));
        const double DepotD = FVector2D::Distance(FVector2D(X, Y), FVector2D(-28000.0, 40000.0));
        Z = FMath::Lerp(400.0, Z, SmoothStep(1800.0, 3400.0, DepotD));
        if (Y > 19600.0 && Y < 31200.0)
        {
            const double CondDx = FMath::Abs(X - (-2200.0));
            Z = FMath::Lerp(480.0, Z, SmoothStep(420.0, 1100.0, CondDx));
        }
    }
    return Z;
}

bool IsOutdoors(const FVector& LocationCm)
{
    return LocationCm.X < -460.0 || LocationCm.X > 1190.0 || FMath::Abs(LocationCm.Y) > 430.0;
}

FVector GetFieldPadZeroLocationCm()
{
    // Field Station 02 outdoor test pad rail zero line (aligned along +X, matching Lab 01's 1.8m..10.8m rail)
    return FVector(-3920.0, -7880.0, -220.0 + 115.0);
}

bool IsNearFieldPad(const FVector& LocationCm)
{
    return FVector2D::Distance(FVector2D(LocationCm.X, LocationCm.Y), FVector2D(-3550.0, -7550.0)) <= 2400.0;
}

FString GetRegionName(const FVector& LocationCm)
{
    if (!IsOutdoors(LocationCm))
    {
        return TEXT("LAB 01 / INERTIA LABORATORY");
    }
    if (LocationCm.X >= -1450.0 && LocationCm.X < -460.0 && FMath::Abs(LocationCm.Y) <= 550.0)
    {
        return TEXT("WEST PORTAL APRON");
    }
    for (int32 Index = 1; Index < UE_ARRAY_COUNT(Landmarks); ++Index)
    {
        const double Dist = FVector2D::Distance(
            FVector2D(LocationCm.X, LocationCm.Y),
            FVector2D(Landmarks[Index].X, Landmarks[Index].Y));
        if (Dist <= Landmarks[Index].RadiusCm)
        {
            return Landmarks[Index].Name;
        }
    }
    const double DistOrigin = FVector2D::Distance(FVector2D(LocationCm.X, LocationCm.Y), FVector2D::ZeroVector);
    return DistOrigin > 22000.0 ? TEXT("OUTER GRAPHITE EXPANSE") : TEXT("GRAPHITE BASIN");
}

FString GetNearestLandmarkText(const FVector& LocationCm)
{
    int32 BestIdx = 0;
    double BestDist = TNumericLimits<double>::Max();
    const bool bOutside = IsOutdoors(LocationCm);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Landmarks); ++Index)
    {
        if (!bOutside && Index == 0) continue;
        const double Dist = FVector2D::Distance(
            FVector2D(LocationCm.X, LocationCm.Y),
            FVector2D(Landmarks[Index].X, Landmarks[Index].Y));
        if (Dist < BestDist)
        {
            BestDist = Dist;
            BestIdx = Index;
        }
    }
    const double Dx = Landmarks[BestIdx].X - LocationCm.X;
    const double Dy = Landmarks[BestIdx].Y - LocationCm.Y;
    const double Bearing = FMath::RadiansToDegrees(FMath::Atan2(Dy, Dx));
    return FString::Printf(TEXT("%s  %.0f m  %s"),
        Landmarks[BestIdx].Name, BestDist * 0.01, CardinalFromYaw(Bearing));
}

void ResetStreamingState()
{
    GStream.ActiveChunks.Reset();
    GStream.ChunkPropSpecs.Reset();
    GStream.StaticBatches.Reset();
    GStream.ChunkPropStoneISM.Reset();
    GStream.ChunkPropSteelISM.Reset();
    GStream.DiscoveredSites.Reset();
    GStream.TotalStaticInstances = 0;
    GStream.bChunkPropsDirty = false;
    GStream.ActivePropsCount = 0;
    GStream.TotalPropsUnloaded = 0;
    GStream.Cube.Reset();
    GStream.Steel.Reset();
    GStream.FogComp.Reset();
    GStream.World.Reset();
    GStream.TerrainHost.Reset();
    GStream.TerrainRoot.Reset();
    GStream.Concrete.Reset();
    GStream.Stone.Reset();
    GStream.LastCenterChunk = FIntPoint(INT32_MAX, INT32_MAX);
    GStream.TotalLoaded = 0;
    GStream.TotalUnloaded = 0;
    GStream.LoggedTerminals.Empty();
    GStream.DustISM.Reset();
    GStream.DustOffsets.Empty();
    GStream.DustClock = 0.0;
    GStream.CollectedSpecimens.Empty();
    GStream.CarriedSpecimenIdx = -1;
    GStream.MeasuredSpecimens.Empty();
    GStream.DepletedResourceNodes.Empty();
    GStream.ScrapMetalCount = 0;
    GStream.StoneResourceCount = 0;
    GStream.EnergyCellCount = 0;
    GStream.SelectedInventoryKind = 0;
    GStream.Stamina = 100.0;
    GStream.EnergyReserve = 100.0;
    GStream.CellRechargeCredit = 0.0;
    GStream.SurvivalClockSeconds = 0.0;
    GStream.Warmth = 100.0;
    GStream.Hydration = 100.0;
    GStream.bColdExperienced = false;
    GStream.bWorkbenchRepaired = false;
    GStream.bWaterRecipeUnlocked = false;
    GStream.InsulationCount = 0;
    GStream.PurifiedWaterCount = 0;
    GStream.SelectedRecipe = 0;
    for (FStreamState::FDroppedResourcePile& Pile : GStream.DroppedPiles)
    {
        if (AActor* Visual = Pile.Visual.Get()) Visual->Destroy();
    }
    GStream.DroppedPiles.Empty();
}

void UpdateTerrainStreaming(UWorld* World, const FVector& PlayerLocationCm)
{
    if (!World || GStream.World.Get() != World || !GStream.TerrainHost.IsValid()) return;

    const FIntPoint Center(
        FMath::FloorToInt(PlayerLocationCm.X / ChunkSizeCm),
        FMath::FloorToInt(PlayerLocationCm.Y / ChunkSizeCm));
    if (Center == GStream.LastCenterChunk) return;

    GStream.LastCenterChunk = Center;

    // 1. Unload chunks outside [Center.X - R .. Center.X + R] x [Center.Y - R .. Center.Y + R]
    TArray<FIntPoint> ToUnload;
    for (const auto& Pair : GStream.ActiveChunks)
    {
        if (FMath::Abs(Pair.Key.X - Center.X) > StreamRadius ||
            FMath::Abs(Pair.Key.Y - Center.Y) > StreamRadius)
        {
            ToUnload.Add(Pair.Key);
        }
    }
    for (const FIntPoint& Coord : ToUnload)
    {
        if (auto Found = GStream.ActiveChunks.Find(Coord))
        {
            if (Found->IsValid())
            {
                (*Found)->DestroyComponent();
            }
            GStream.ActiveChunks.Remove(Coord);
            ++GStream.TotalUnloaded;
        }
        if (auto* Props = GStream.ChunkPropSpecs.Find(Coord))
        {
            const int32 N = Props->Num();
            GStream.TotalPropsUnloaded += N;
            GStream.ActivePropsCount = FMath::Max(0, GStream.ActivePropsCount - N);
            GStream.ChunkPropSpecs.Remove(Coord);
            GStream.bChunkPropsDirty = true;
        }
    }

    // 2. Load missing chunks inside bounded 5x5 window
    for (int32 Dy = -StreamRadius; Dy <= StreamRadius; ++Dy)
    {
        for (int32 Dx = -StreamRadius; Dx <= StreamRadius; ++Dx)
        {
            BuildChunk(FIntPoint(Center.X + Dx, Center.Y + Dy));
        }
    }
    RebuildChunkPropBatches();
}

int32 GetActiveChunkCount() { return GStream.ActiveChunks.Num(); }
int32 GetTotalChunksLoaded() { return GStream.TotalLoaded; }
int32 GetTotalChunksUnloaded() { return GStream.TotalUnloaded; }
FIntPoint GetCurrentChunkCoord() { return GStream.LastCenterChunk; }

void UpdateDiscovery(const FVector& LocationCm, FString& OutNewlyDiscovered)
{
    OutNewlyDiscovered.Reset();
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Landmarks); ++Index)
    {
        if (GStream.DiscoveredSites.Contains(Index)) continue;
        const double Dist = FVector2D::Distance(
            FVector2D(LocationCm.X, LocationCm.Y),
            FVector2D(Landmarks[Index].X, Landmarks[Index].Y));
        if (Dist <= Landmarks[Index].RadiusCm)
        {
            GStream.DiscoveredSites.Add(Index);
            OutNewlyDiscovered = FString::Printf(TEXT("Site surveyed: %s (%d/%d)"),
                Landmarks[Index].Name, GStream.DiscoveredSites.Num(), UE_ARRAY_COUNT(Landmarks));
            return;
        }
    }
}

int32 GetDiscoveredSiteCount() { return GStream.DiscoveredSites.Num(); }
int32 GetTotalSiteCount() { return UE_ARRAY_COUNT(Landmarks); }
int32 GetActiveProceduralProps() { return GStream.ActivePropsCount; }
int32 GetTotalProceduralPropsUnloaded() { return GStream.TotalPropsUnloaded; }

void BuildOpenWorld(
    UWorld* World,
    UStaticMesh* Cube,
    UMaterialInterface* Concrete,
    UMaterialInterface* Steel,
    UMaterialInterface* Wood,
    UMaterialInterface* Stone)
{
    if (!World || !Cube) return;

    // 1. Initialize bounded chunk-streaming terrain host around Lab 01 origin
    ResetStreamingState();
    auto* TerrainHost = World->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    auto* Root = NewObject<USceneComponent>(TerrainHost, TEXT("TerrainStreamRoot"));
    TerrainHost->SetRootComponent(Root);
    Root->RegisterComponent();

    GStream.World = World;
    GStream.TerrainHost = TerrainHost;
    GStream.TerrainRoot = Root;
    GStream.Cube = Cube;
    GStream.Concrete = Concrete;
    GStream.Steel = Steel;
    GStream.Stone = Stone;
    UpdateTerrainStreaming(World, FVector(-335.0, -180.0, 94.0));

    // 2. Achromatic pale-graphite atmospheric horizon fog (strictly R == G == B)
    auto* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0.0, 0.0, 400.0), FRotator::ZeroRotator);
    if (auto* FogComp = Fog->GetComponent())
    {
        GStream.FogComp = FogComp;
    }
    if (auto* FogComp = Fog->GetComponent())
    {
        FogComp->SetFogDensity(0.0014f);
        FogComp->SetFogHeightFalloff(0.055f);
        FogComp->SetStartDistance(1600.f);
        FogComp->SetFogMaxOpacity(0.95f);
        FogComp->SetFogInscatteringColor(FLinearColor(0.56f, 0.56f, 0.56f));
        FogComp->SetDirectionalInscatteringColor(FLinearColor::Black);
    }

    // 3. Vaulted West Portal Exterior Apron, Arch Ribs, and Flanking Stone Debris
    SpawnBox(World, Cube, {-710, 0, -20}, {540, 460, 24}, Concrete, true, FRotator(2.5, 0, 0));
    for (int32 Rib = 0; Rib < 3; ++Rib)
    {
        const double Rx = -520.0 - Rib * 120.0;
        const double H = 370.0 - Rib * 18.0;
        SpawnBox(World, Cube, {Rx, -195, H * 0.5}, {36, 48, H}, Steel);
        SpawnBox(World, Cube, {Rx,  195, H * 0.5}, {36, 48, H}, Steel);
        SpawnBox(World, Cube, {Rx,    0, H + 18}, {36, 438, 36}, Steel);
    }
    SpawnBox(World, Cube, {365, 0, 462}, {1680, 900, 32}, Steel);
    SpawnBox(World, Cube, {1210, 0, 230}, {56, 890, 470}, Stone);
    SpawnLabel(World, {-485, 0, 415}, {0, 180, 0}, TEXT("LAB 01"), 26.f);

    const FVector DebrisCoords[] = {
        {-1120, -240, 0}, {-1290, -180, 0}, {-1040, 255, 0}, {-1380, 210, 0},
        {-1650, -310, 0}, {-1820, 340, 0}, {-2150, -190, 0}, {-2450, 260, 0},
    };
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(DebrisCoords); ++Index)
    {
        const double Dx = DebrisCoords[Index].X;
        const double Dy = DebrisCoords[Index].Y;
        const double Gz = SampleTerrainHeightCm(Dx, Dy);
        const double W = 55.0 + (Index % 3) * 28.0;
        const double H = 32.0 + (Index % 4) * 18.0;
        SpawnBox(World, Cube, {Dx, Dy, Gz + H * 0.35}, {W, W * 0.78, H}, Stone, true, FRotator(0, Index * 31.0, 0));
    }

    // Wayfinding pylons from Portal toward Monolith Array, Observation Ridge, and Field Station 02
    for (int32 Step = 1; Step <= 3; ++Step)
    {
        const double T = Step * 0.25;
        const double Mx = FMath::Lerp(-950.0, -4800.0, T);
        const double My = FMath::Lerp(0.0, 1200.0, T);
        SpawnBox(World, Cube, {Mx, My, SampleTerrainHeightCm(Mx, My) + 90.0}, {24, 24, 240}, Steel);

        const double Rx = FMath::Lerp(-950.0, -2200.0, T);
        const double Ry = FMath::Lerp(0.0, 7800.0, T);
        SpawnBox(World, Cube, {Rx, Ry, SampleTerrainHeightCm(Rx, Ry) + 90.0}, {24, 24, 240}, Steel);

        const double Sx = FMath::Lerp(-950.0, -3600.0, T);
        const double Sy = FMath::Lerp(0.0, -7200.0, T);
        SpawnBox(World, Cube, {Sx, Sy, SampleTerrainHeightCm(Sx, Sy) + 90.0}, {24, 24, 240}, Steel);
    }

    // 4. Landmark 1: WEST MONOLITH ARRAY (-4800, 1200)
    {
        const double Cx = -4800.0, Cy = 1200.0;
        const double BaseZ = SampleTerrainHeightCm(Cx, Cy);
        SpawnBox(World, Cube, {Cx, Cy, BaseZ - 40.0}, {900, 900, 160}, Concrete);
        struct FSlab { double Ox, Oy, W, D, H, Yaw; };
        const FSlab Slabs[] = {
            { -280, -260, 110, 260, 1450,  12 },
            { -120,  280, 130, 310, 1820, -18 },
            {  220, -220,  95, 220, 1180,  24 },
            {  280,  210, 120, 240, 1560, -10 },
            { -360,   40,  85, 190,  960,   6 },
            {   40, -340, 100, 200, 1320, -22 },
            {   20,  340,  90, 180, 1080,  15 },
        };
        for (const auto& S : Slabs)
        {
            const double Gz = SampleTerrainHeightCm(Cx + S.Ox, Cy + S.Oy);
            SpawnBox(World, Cube, {Cx + S.Ox, Cy + S.Oy, Gz + S.H * 0.45}, {S.W, S.D, S.H}, Stone, true, FRotator(0, S.Yaw, 0));
        }
        SpawnBox(World, Cube, {Cx, Cy, BaseZ + 95.0}, {160, 160, 110}, Steel);
        SpawnLabel(World, {Cx + 90, Cy, BaseZ + 175.0}, {0, 0, 0}, TEXT("MONOLITH ARRAY"), 20.f);
    }

    // 5. Landmark 2: NORTH OBSERVATION RIDGE (-2200, 7800) + Arch Trail to Archive Vault
    {
        const double Cx = -2200.0, Cy = 7800.0;
        const double BaseZ = SampleTerrainHeightCm(Cx, Cy);
        const double DeckZ = BaseZ + 90.0;
        SpawnBox(World, Cube, {Cx, Cy, DeckZ}, {1100, 900, 36}, Concrete);
        for (double Ox : {-460.0, 460.0})
            for (double Oy : {-360.0, 360.0})
                SpawnBox(World, Cube, {Cx + Ox, Cy + Oy, DeckZ - 260.0}, {65, 65, 520}, Steel);
        SpawnBox(World, Cube, {Cx, Cy + 430, DeckZ + 68}, {1100, 24, 100}, Steel);
        SpawnBox(World, Cube, {Cx - 538, Cy, DeckZ + 68}, {24, 900, 100}, Steel);
        SpawnBox(World, Cube, {Cx + 538, Cy, DeckZ + 68}, {24, 900, 100}, Steel);
        SpawnBox(World, Cube, {Cx, Cy + 360, DeckZ + 380}, {900, 36, 40}, Steel);
        SpawnBox(World, Cube, {Cx - 430, Cy + 360, DeckZ + 200}, {36, 36, 360}, Steel);
        SpawnBox(World, Cube, {Cx + 430, Cy + 360, DeckZ + 200}, {36, 36, 360}, Steel);
        SpawnBox(World, Cube, {Cx, Cy - 690, DeckZ - 60}, {340, 560, 28}, Concrete, true, FRotator(0, 0, -12.0));
        SpawnLabel(World, {Cx, Cy + 335, DeckZ + 305}, {0, -90, 0}, TEXT("OBSERVATION RIDGE"), 22.f);

        // North landmark trail of tall graphite survey arches from Ridge to Archive Vault
        for (int32 Step = 1; Step <= 4; ++Step)
        {
            const double Ty = FMath::Lerp(9400.0, 16500.0, Step / 5.0);
            const double Tz = SampleTerrainHeightCm(Cx, Ty);
            SpawnBox(World, Cube, {Cx - 160, Ty, Tz + 180}, {28, 28, 420}, Steel);
            SpawnBox(World, Cube, {Cx + 160, Ty, Tz + 180}, {28, 28, 420}, Steel);
            SpawnBox(World, Cube, {Cx,       Ty, Tz + 390}, {348, 28, 28}, Steel);
        }
    }

    // 6. Landmark 3: SOUTH FIELD STATION 02 (-3600, -7200) + OUTDOOR AUTHORITATIVE TEST PAD
    {
        const double Cx = -3600.0, Cy = -7200.0;
        const double BaseZ = -220.0;
        // Main concrete apron spanning both the enterable shelter and the outdoor inertia rail pad
        SpawnBox(World, Cube, {Cx + 60, Cy - 350, BaseZ - 14}, {1500, 1400, 28}, Concrete);
        // Enterable vaulted shelter interior (north half)
        for (int32 Rib = -2; Rib <= 2; ++Rib)
        {
            const double Rx = Cx + Rib * 220.0;
            SpawnBox(World, Cube, {Rx, Cy - 280, BaseZ + 220}, {32, 40, 440}, Steel);
            SpawnBox(World, Cube, {Rx, Cy + 280, BaseZ + 220}, {32, 40, 440}, Steel);
            SpawnBox(World, Cube, {Rx, Cy,       BaseZ + 430}, {32, 600, 36}, Steel);
        }
        SpawnBox(World, Cube, {Cx, Cy + 295, BaseZ + 215}, {940, 22, 430}, Concrete); // Back wall
        SpawnBox(World, Cube, {Cx, Cy,       BaseZ + 450}, {960, 620, 20}, Concrete); // Roof
        SpawnBox(World, Cube, {Cx, Cy + 120, BaseZ + 82},  {280, 110, 16}, Wood);     // Field desk
        SpawnBox(World, Cube, {Cx - 480, Cy, BaseZ + 560}, {28, 28, 1120}, Steel);    // Survey mast
        SpawnLamp(World, {Cx, Cy, BaseZ + 330}, 700.f, 2.2f);
        SpawnLabel(World, {Cx, Cy + 275, BaseZ + 340}, {0, -90, 0}, TEXT("FIELD STATION 02"), 20.f);

        // Outdoor Authoritative Physics Test Pad (10.8 m marked rail aligned along +X)
        const FVector PadZero = GetFieldPadZeroLocationCm(); // (-3920, -7880, BaseZ + 115)
        const double RailCenterX = PadZero.X + 475.0; // spans 0..9 m + endstop cleanly
        const double RailY = PadZero.Y;
        SpawnBox(World, Cube, {RailCenterX, RailY, BaseZ + 82}, {1050, 123, 16}, Steel);
        for (double Ox : {-35.0, 180.0, 420.0, 660.0, 950.0})
            SpawnBox(World, Cube, {PadZero.X + Ox, RailY, BaseZ + 36}, {18, 106, 72}, Steel);
        SpawnBox(World, Cube, {RailCenterX, RailY + 46, BaseZ + 97}, {1050, 9, 14}, Stone);
        SpawnBox(World, Cube, {RailCenterX, RailY - 46, BaseZ + 92}, {1050, 6, 5}, Stone);
        for (int32 Meter = 0; Meter <= 9; ++Meter)
        {
            const double Mx = PadZero.X + Meter * 100.0;
            SpawnBox(World, Cube, {Mx, RailY - 27, BaseZ + 90.8}, {2, 25, 1.2}, Concrete, false);
            SpawnLabel(World, {Mx + 8, RailY - 64, BaseZ + 86}, {0, -90, 0}, *FString::Printf(TEXT("%d"), Meter), 10.f);
        }
        SpawnBox(World, Cube, {PadZero.X + 980.0, RailY, BaseZ + 115}, {20, 110, 70}, Steel);
        SpawnLabel(World, {PadZero.X + 300.0, RailY + 62, BaseZ + 165}, {0, -90, 0},
            TEXT("FIELD PAD 02  /  OUTDOOR AUTHORITATIVE RAIL"), 14.f);
    }

    // 7. Landmark 4: ENTERABLE ARCHIVE VAULT (-2200, 18500) â€” Inspired by Reference Image 5
    {
        const double Cx = -2200.0, Cy = 18500.0;
        const double BaseZ = 480.0;
        // Concrete floor slab & stone perimeter foundations
        SpawnBox(World, Cube, {Cx, Cy, BaseZ - 16}, {1500, 3200, 32}, Concrete);
        // Side walls with deep recessed archival bays
        SpawnBox(World, Cube, {Cx - 710, Cy, BaseZ + 440}, {50, 3100, 880}, Stone);
        SpawnBox(World, Cube, {Cx + 710, Cy, BaseZ + 440}, {50, 3100, 880}, Stone);
        // Vaulted upper ceiling & 7 monumental arched structural ribs
        SpawnBox(World, Cube, {Cx, Cy, BaseZ + 900}, {1500, 3160, 42}, Concrete);
        for (int32 Rib = -3; Rib <= 3; ++Rib)
        {
            const double Ry = Cy + Rib * 450.0;
            SpawnBox(World, Cube, {Cx - 640, Ry, BaseZ + 430}, {70, 56, 860}, Steel);
            SpawnBox(World, Cube, {Cx + 640, Ry, BaseZ + 430}, {70, 56, 860}, Steel);
            SpawnBox(World, Cube, {Cx,       Ry, BaseZ + 850}, {1360, 56, 70}, Steel);
            // Diagonal upper vault haunches
            SpawnBox(World, Cube, {Cx - 480, Ry, BaseZ + 740}, {320, 48, 48}, Steel, true, FRotator(0, 0, -32.0));
            SpawnBox(World, Cube, {Cx + 480, Ry, BaseZ + 740}, {320, 48, 48}, Steel, true, FRotator(0, 0,  32.0));
        }
        // Two parallel rows of tall skeletal archive specimen shelving (Reference Image 5)
        for (double Side : {-260.0, 260.0})
        {
            for (int32 Post = -3; Post <= 3; ++Post)
            {
                const double Py = Cy + Post * 360.0;
                SpawnBox(World, Cube, {Cx + Side - 40, Py, BaseZ + 300}, {14, 14, 600}, Steel);
                SpawnBox(World, Cube, {Cx + Side + 40, Py, BaseZ + 300}, {14, 14, 600}, Steel);
            }
            for (int32 Tier = 1; Tier <= 4; ++Tier)
            {
                const double Tz = BaseZ + Tier * 130.0;
                SpawnBox(World, Cube, {Cx + Side, Cy, Tz}, {96, 2240, 12}, Wood);
                // Stone archive specimens resting on shelves
                for (int32 Spec = -2; Spec <= 2; ++Spec)
                {
                    SpawnBox(World, Cube, {Cx + Side, Cy + Spec * 390.0 + Tier * 35.0, Tz + 24.0},
                        {44, 58, 36}, Stone, false, FRotator(0, Spec * 19.0 + Tier * 11.0, 0));
                }
            }
        }
        // Scattered floor stone samples along the central vaulted aisle
        for (int32 S = -3; S <= 3; ++S)
        {
            const double Sx = Cx + ((S % 2 == 0) ? -95.0 : 105.0);
            const double Sy = Cy + S * 340.0;
            SpawnBox(World, Cube, {Sx, Sy, BaseZ + 18.0}, {46, 38, 30}, Stone, true, FRotator(0, S * 27.0, 0));
        }
        // Interior neutral graphite lighting & signage
        for (double Ly : {Cy - 900.0, Cy, Cy + 900.0})
            SpawnLamp(World, {Cx, Ly, BaseZ + 680.0}, 1100.f, 2.4f);
        SpawnLabel(World, {Cx, Cy - 1540.0, BaseZ + 760.0}, {0, -90, 0}, TEXT("ARCHIVE VAULT  /  SECTOR NORTH"), 28.f);
    }

    // 7b. Landmark 4b: MEGASTRUCTURE CATWALK & CONTAINMENT ROTUNDA 03 (-10400, 1200) â€” Reference Images 1 & 2
    {
        // Elevated graphite megastructure catwalk bridge from West Monolith Array (-5300, 1200) to Rotunda entry (-9400, 1200)
        const double CatY = 1200.0;
        const double CatZ = 155.0;
        SpawnBox(World, Cube, {-7350, CatY, CatZ}, {4200, 320, 26}, Concrete);
        // Side railings & dramatic overhead megastructure conduit ribs every 5 m
        SpawnBox(World, Cube, {-7350, CatY - 155, CatZ + 62}, {4200, 18, 96}, Steel);
        SpawnBox(World, Cube, {-7350, CatY + 155, CatZ + 62}, {4200, 18, 96}, Steel);
        for (int32 Rib = 0; Rib <= 8; ++Rib)
        {
            const double Rx = -5400.0 - Rib * 480.0;
            const double Gz = SampleTerrainHeightCm(Rx, CatY);
            SpawnBox(World, Cube, {Rx, CatY - 150, (CatZ + Gz) * 0.5}, {36, 36, FMath::Max(200.0, CatZ - Gz + 180.0)}, Steel);
            SpawnBox(World, Cube, {Rx, CatY + 150, (CatZ + Gz) * 0.5}, {36, 36, FMath::Max(200.0, CatZ - Gz + 180.0)}, Steel);
            SpawnBox(World, Cube, {Rx, CatY - 165, CatZ + 220}, {32, 32, 420}, Steel);
            SpawnBox(World, Cube, {Rx, CatY + 165, CatZ + 220}, {32, 32, 420}, Steel);
            SpawnBox(World, Cube, {Rx, CatY,       CatZ + 425}, {32, 360, 32}, Steel);
        }
        // Approach ramp from Monolith Array onto the east end of the catwalk
        SpawnBox(World, Cube, {-5150, CatY, CatZ - 60}, {460, 300, 26}, Concrete, true, FRotator(-14.0, 0, 0));

        // Enterable Containment Rotunda 03 (-10400, 1200, BaseZ = 120)
        const double Cx = -10400.0, Cy = 1200.0, BaseZ = 120.0;
        SpawnBox(World, Cube, {Cx, Cy, BaseZ - 16}, {2000, 2000, 32}, Concrete);
        // Octagonal perimeter rotunda walls (leave east portal at angle 0 open for catwalk entry)
        for (int32 Seg = 0; Seg < 8; ++Seg)
        {
            const double Ang = (Seg * 2.0 * PI) / 8.0;
            const double Wx = Cx + 940.0 * FMath::Cos(Ang);
            const double Wy = Cy + 940.0 * FMath::Sin(Ang);
            const double Yaw = FMath::RadiansToDegrees(Ang) + 90.0;
            if (Seg == 0)
            {
                // Portal header over east entrance
                SpawnBox(World, Cube, {Wx, Wy, BaseZ + 660}, {760, 48, 360}, Concrete, true, FRotator(0, Yaw, 0));
                continue;
            }
            SpawnBox(World, Cube, {Wx, Wy, BaseZ + 420}, {780, 48, 840}, Concrete, true, FRotator(0, Yaw, 0));
            SpawnBox(World, Cube, {Wx, Wy, BaseZ + 420}, {60, 76, 840}, Steel, true, FRotator(0, Yaw, 0));
        }
        // Rotunda roof ring with central skylight opening
        SpawnBox(World, Cube, {Cx, Cy, BaseZ + 860}, {2020, 2020, 36}, Concrete);
        // Towering central multi-ring cylindrical containment core (Reference Image 2)
        SpawnBox(World, Cube, {Cx, Cy, BaseZ + 420}, {220, 220, 840}, Steel);
        for (int32 Ring = 0; Ring < 5; ++Ring)
        {
            const double Rz = BaseZ + 110.0 + Ring * 155.0;
            const double Sz = (Ring == 0 || Ring == 4) ? 540.0 : 440.0;
            SpawnBox(World, Cube, {Cx, Cy, Rz}, {Sz, Sz, 42}, Stone, true, FRotator(0, Ring * 22.5, 0));
        }
        // 4 Radial drafting/console workstations around the containment core
        for (int32 D = 1; D <= 3; ++D)
        {
            const double Ang = (D * 2.0 * PI) / 4.0;
            const double Dx = Cx + 560.0 * FMath::Cos(Ang);
            const double Dy = Cy + 560.0 * FMath::Sin(Ang);
            SpawnBox(World, Cube, {Dx, Dy, BaseZ + 78}, {220, 95, 16}, Wood, true, FRotator(0, FMath::RadiansToDegrees(Ang) + 90.0, 0));
        }
        for (int32 L = 0; L < 4; ++L)
        {
            const double Ang = (L * 2.0 * PI) / 4.0 + 0.4;
            SpawnLamp(World, {Cx + 520.0 * FMath::Cos(Ang), Cy + 520.0 * FMath::Sin(Ang), BaseZ + 650.0}, 1100.f, 2.3f);
        }
        SpawnLabel(World, {Cx + 900.0, Cy, BaseZ + 460.0}, {0, 0, 0}, TEXT("CONTAINMENT ROTUNDA 03"), 24.f);
    }

    // 8. Landmark 5: FAR WEST HORIZON BEACON (-44000, 0) â€” 440 m west on chunk-streamed terrain
    {
        const double Cx = -44000.0, Cy = 0.0;
        const double BaseZ = 320.0;
        SpawnBox(World, Cube, {Cx, Cy, BaseZ - 40}, {1200, 1200, 140}, Concrete);
        SpawnBox(World, Cube, {Cx, Cy, BaseZ + 1750}, {240, 240, 3500}, Stone);
        SpawnBox(World, Cube, {Cx, Cy, BaseZ + 2800}, {1100, 140, 160}, Steel);
        SpawnLabel(World, {Cx + 150, Cy, BaseZ + 380}, {0, 0, 0}, TEXT("FAR WEST BEACON  /  440 M"), 24.f);
    }

    // 8b. Landmark 6: RIFT CANYON SUSPENSION BRIDGE & FLOOR OUTPOST (13000, 0)
    {
        const double RimZ = 180.0;
        const double FloorZ = -1350.0;
        // Main 94 m suspension bridge deck spanning X=8300..17700 at Y=0, Z=180
        SpawnBox(World, Cube, {13000, 0, RimZ - 14}, {9400, 440, 28}, Concrete);
        // Bridge side steel trusses & parapets
        SpawnBox(World, Cube, {13000, -215, RimZ + 68}, {9400, 20, 110}, Steel);
        SpawnBox(World, Cube, {13000,  215, RimZ + 68}, {9400, 20, 110}, Steel);
        // Twin monumental bridge suspension towers anchored down to canyon walls/floor
        for (double Tx : {10600.0, 15400.0})
        {
            SpawnBox(World, Cube, {Tx, -260, (RimZ + FloorZ) * 0.5 + 900.0}, {140, 140, 3400}, Stone);
            SpawnBox(World, Cube, {Tx,  260, (RimZ + FloorZ) * 0.5 + 900.0}, {140, 140, 3400}, Stone);
            SpawnBox(World, Cube, {Tx,    0, RimZ + 1280}, {150, 660, 120}, Steel);
            SpawnBox(World, Cube, {Tx,    0, RimZ + 640},  {120, 640, 80}, Steel);
        }
        // Overhead structural ribs along bridge span every 10 m
        for (int32 B = -4; B <= 4; ++B)
        {
            const double Bx = 13000.0 + B * 1000.0;
            SpawnBox(World, Cube, {Bx, -220, RimZ + 220}, {30, 30, 420}, Steel);
            SpawnBox(World, Cube, {Bx,  220, RimZ + 220}, {30, 30, 420}, Steel);
            SpawnBox(World, Cube, {Bx,    0, RimZ + 430}, {30, 470, 30}, Steel);
        }
        SpawnLabel(World, {8550, 0, RimZ + 380}, {0, 180, 0}, TEXT("RIFT CANYON BRIDGE  /  +130 M E"), 22.f);

        // Walkable 3-flight switchback ramp descent from West Rim (8800, -450, 180) down to Canyon Floor (13000, 0, -1350)
        SpawnBox(World, Cube, {9700, -560, -80},  {1900, 260, 24}, Concrete, true, FRotator(-15.0, 0, 0));
        SpawnBox(World, Cube, {10650, -560, -340}, {480, 560, 28}, Concrete); // Landing 1
        SpawnBox(World, Cube, {11550, -820, -610}, {1900, 260, 24}, Concrete, true, FRotator(-15.0, 0, 0));
        SpawnBox(World, Cube, {12480, -820, -870}, {480, 560, 28}, Concrete); // Landing 2
        SpawnBox(World, Cube, {12750, -460, -1120}, {1500, 260, 24}, Concrete, true, FRotator(-16.0, 65.0, 0));

        // Rift Canyon Floor Outpost (13000, 0, Z = -1350)
        SpawnBox(World, Cube, {13000, 0, FloorZ - 16}, {1600, 1600, 32}, Concrete);
        // Central vertical survey shaft pylon rising up to meet the bridge underside
        SpawnBox(World, Cube, {13000, 420, (RimZ + FloorZ) * 0.5}, {120, 120, RimZ - FloorZ}, Steel);
        SpawnBox(World, Cube, {13000, -320, FloorZ + 82}, {260, 110, 16}, Wood);
        SpawnLamp(World, {13000, 0, FloorZ + 420}, 1400.f, 2.5f);
        SpawnLabel(World, {13000, 340, FloorZ + 260}, {0, -90, 0}, TEXT("RIFT CANYON OUTPOST  /  -13.5 M"), 20.f);
    }

    // 8c. Elevated East Dune Causeway connecting Lab 01 East (2400, 0) to Rift Canyon Bridge West Rim (8300, 0)
    {
        SpawnBox(World, Cube, {5350, 0, 166}, {5900, 280, 28}, Concrete);
        for (int32 P = 0; P < 6; ++P)
        {
            const double Px = 2800.0 + P * 1000.0;
            SpawnBox(World, Cube, {Px, -135, 90}, {24, 24, 340}, Steel);
            SpawnBox(World, Cube, {Px,  135, 90}, {24, 24, 340}, Steel);
        }
    }

    // 8d. Landmark 7 (Site #9): BADLANDS OBSERVATORY SPIRE (-21000, -11000) in Fractured Badlands
    {
        const double BaseZ = 640.0;
        const double DeckZ = 1650.0;
        // Terraced mesa foundation & central cantilevered concrete shaft
        SpawnBox(World, Cube, {-21000, -11000, BaseZ - 16}, {1600, 1600, 32}, Concrete);
        SpawnBox(World, Cube, {-21000, -11000, BaseZ + 620}, {460, 460, 1240}, Stone);
        // Upper Observatory Deck at Z = 1650 (+16.5 m)
        SpawnBox(World, Cube, {-21000, -11000, DeckZ - 16}, {1200, 1200, 32}, Concrete);
        // Deck parapets & cantilevered architectural drafting canopy
        SpawnBox(World, Cube, {-21000, -11590, DeckZ + 55}, {1200, 22, 110}, Steel);
        SpawnBox(World, Cube, {-21000, -10410, DeckZ + 55}, {1200, 22, 110}, Steel);
        SpawnBox(World, Cube, {-21590, -11000, DeckZ + 55}, {22, 1200, 110}, Steel);
        SpawnBox(World, Cube, {-20410, -11000, DeckZ + 55}, {22, 1200, 110}, Steel);
        // Towering 32 m spire ribs rising above deck
        for (double Ox : {-540.0, 540.0})
            for (double Oy : {-540.0, 540.0})
                SpawnBox(World, Cube, {-21000 + Ox, -11000 + Oy, DeckZ + 440}, {44, 44, 880}, Steel);
        SpawnBox(World, Cube, {-21000, -11000, DeckZ + 880}, {1180, 1180, 40}, Concrete);
        SpawnBox(World, Cube, {-21000, -11000, DeckZ + 1480}, {110, 110, 1200}, Steel);
        // Walkable exterior switchback ramp from mesa base (640) up to observatory deck (1650)
        SpawnBox(World, Cube, {-20400, -10350, BaseZ + 250}, {1400, 220, 24}, Concrete, true, FRotator(20.0, 0, 0));
        SpawnBox(World, Cube, {-21050, -10100, BaseZ + 505}, {500, 420, 26}, Concrete);
        SpawnBox(World, Cube, {-21650, -10550, BaseZ + 760}, {1400, 220, 24}, Concrete, true, FRotator(20.0, -90.0, 0));
        SpawnLamp(World, {-21000, -11000, DeckZ + 380}, 1500.f, 2.8f);
        SpawnLabel(World, {-21000, -10460, DeckZ + 240}, {0, -90, 0}, TEXT("BADLANDS OBSERVATORY  /  +16.5 M"), 20.f);
    }

    // 8e. Subterranean Archive Transit Conduit (Y = 20100 .. 30800 at X = -2200, Z = 480) & Site #10 NORTH POLAR RELAY (-2200, 32000)
    {
        const double BaseZ = 480.0;
        const double Cx = -2200.0;
        // 107 m vaulted concrete & steel-ribbed transit gallery connecting Archive Vault north exit to North Polar Relay
        SpawnBox(World, Cube, {Cx, 25450, BaseZ - 16}, {760, 10800, 32}, Concrete);
        SpawnBox(World, Cube, {Cx - 370, 25450, BaseZ + 280}, {42, 10800, 560}, Stone);
        SpawnBox(World, Cube, {Cx + 370, 25450, BaseZ + 280}, {42, 10800, 560}, Stone);
        SpawnBox(World, Cube, {Cx, 25450, BaseZ + 575}, {780, 10800, 34}, Concrete);
        for (int32 Rib = 0; Rib <= 9; ++Rib)
        {
            const double Ry = 20500.0 + Rib * 1100.0;
            SpawnBox(World, Cube, {Cx - 335, Ry, BaseZ + 275}, {36, 40, 550}, Steel);
            SpawnBox(World, Cube, {Cx + 335, Ry, BaseZ + 275}, {36, 40, 550}, Steel);
            SpawnBox(World, Cube, {Cx,       Ry, BaseZ + 545}, {710, 40, 36}, Steel);
        }
        SpawnLamp(World, {Cx, 23200, BaseZ + 490}, 2000.f, 2.2f);
        SpawnLamp(World, {Cx, 27600, BaseZ + 490}, 2000.f, 2.2f);
        SpawnLabel(World, {Cx, 20350, BaseZ + 420}, {0, -90, 0}, TEXT("NORTH TRANSIT CONDUIT  ->  POLAR RELAY"), 18.f);

        // Site #10: NORTH POLAR RELAY TOWER (-2200, 32000) — 48 m brutalist graphite transmission mast
        const double Py = 32000.0;
        SpawnBox(World, Cube, {Cx, Py, BaseZ - 18}, {2400, 2400, 36}, Concrete);
        SpawnBox(World, Cube, {Cx, Py, BaseZ + 12}, {1500, 1500, 24}, Stone);
        SpawnBox(World, Cube, {Cx, Py, BaseZ + 2400}, {220, 220, 4800}, Steel);
        for (int32 F = 0; F < 4; ++F)
        {
            const double Ang = F * 90.0 + 45.0;
            const double Rad = FMath::DegreesToRadians(Ang);
            const double Fx = Cx + FMath::Cos(Rad) * 620.0;
            const double Fy = Py + FMath::Sin(Rad) * 620.0;
            SpawnBox(World, Cube, {Fx, Fy, BaseZ + 1100}, {520, 64, 2200}, Concrete, true, FRotator(0, Ang, 0));
            SpawnBox(World, Cube, {Fx, Fy, BaseZ + 2240}, {660, 40, 120}, Steel, true, FRotator(0, Ang, 0));
        }
        for (double Rz : {BaseZ + 1400.0, BaseZ + 2600.0, BaseZ + 3800.0})
        {
            SpawnBox(World, Cube, {Cx, Py, Rz}, {980, 980, 48}, Stone, true, FRotator(0, 45.0, 0));
        }
        SpawnLamp(World, {Cx, Py - 650, BaseZ + 440}, 1800.f, 2.6f);
        SpawnLabel(World, {Cx, Py - 980, BaseZ + 320}, {0, -90, 0}, TEXT("NORTH POLAR RELAY  /  +320 M N"), 22.f);
    }

    // 8f. CORE-005-H: Climbable Lab 01 Rooftop Stairs + Observation Deck (Z = 480) & Long-Distance Pathway Network (all HISM-batched)
    {
        // Walkable exterior staircase along Lab 01 south wall rising from Z = 0 (-360, -520) up to Lab 01 Roof (Z = 478)
        for (int32 Step = 0; Step < 16; ++Step)
        {
            const double Sx = -240.0 + Step * 64.0;
            const double Sz = 15.0 + Step * 30.0;
            SpawnBox(World, Cube, {Sx, -540.0, Sz}, {74.0, 160.0, 30.0}, Concrete);
        }
        // Lab 01 Rooftop safety parapets around roof deck (X=-475..1205, Y=-450..450, Z=478)
        SpawnBox(World, Cube, {365,  445, 530}, {1680, 18, 104}, Steel);
        SpawnBox(World, Cube, {-470,   0, 530}, {18, 900, 104}, Steel);
        SpawnBox(World, Cube, {1200,   0, 530}, {18, 900, 104}, Steel);
        SpawnBox(World, Cube, {840, -445, 530}, {730, 18, 104}, Steel); // Leave gap at stairs top
        SpawnLabel(World, {365, 390, 620}, {0, -90, 0}, TEXT("LAB 01 ROOFTOP OBSERVATORY  /  +4.8 M"), 18.f);

        // Long-distance graphite pathway guide pylons connecting all 10 sites
        auto SpawnPylonRoute = [&](FVector2D A, FVector2D B, int32 Count)
        {
            for (int32 i = 1; i < Count; ++i)
            {
                const double T = double(i) / double(Count);
                const double Px = FMath::Lerp(A.X, B.X, T);
                const double Py = FMath::Lerp(A.Y, B.Y, T);
                const double Gz = SampleTerrainHeightCm(Px, Py);
                SpawnBox(World, Cube, {Px, Py, Gz + 110.0}, {22, 22, 220}, Steel);
                SpawnBox(World, Cube, {Px, Py, Gz + 225.0}, {68, 18, 18}, Concrete);
            }
        };
        // Containment Rotunda 03 -> Badlands Observatory
        SpawnPylonRoute({-10400, 1200}, {-21000, -11000}, 7);
        // Observation Ridge -> Archive Vault
        SpawnPylonRoute({-2200, 7800}, {-2200, 18500}, 5);
        // Containment Rotunda 03 -> Far West Beacon
        SpawnPylonRoute({-10400, 1200}, {-44000, 0}, 8);
    }

    // 8f2. CORE-005-J: Site #11 THE INFINITE ARCHIVE SPIRE (-14500, 16500) — 5-tier climbable vertical megastructure (+30 m interior atrium, HISM-batched)
    {
        const double Cx = -14500.0, Cy = 16500.0, BaseZ = 480.0;
        // Ground plaza foundation
        SpawnBox(World, Cube, {Cx, Cy, BaseZ - 18}, {2200, 2200, 36}, Concrete);
        // Four towering corner structural megacolumns rising 34 m
        for (double Ox : {-860.0, 860.0})
            for (double Oy : {-860.0, 860.0})
                SpawnBox(World, Cube, {Cx + Ox, Cy + Oy, BaseZ + 1700}, {160, 160, 3400}, Stone);
        // Exterior louvered facade walls (leaving grand south entry open at ground level)
        SpawnBox(World, Cube, {Cx, Cy + 900, BaseZ + 1700}, {1880, 44, 3400}, Concrete);
        SpawnBox(World, Cube, {Cx - 900, Cy, BaseZ + 1700}, {44, 1880, 3400}, Concrete);
        SpawnBox(World, Cube, {Cx + 900, Cy, BaseZ + 1700}, {44, 1880, 3400}, Concrete);
        SpawnBox(World, Cube, {Cx, Cy - 900, BaseZ + 2050}, {1880, 44, 2700}, Concrete); // Open ground portal below

        // 5 climbable interior mezzanine floors (+6 m, +12 m, +18 m, +24 m, +30 m) around an open central light-well atrium
        for (int32 Tier = 1; Tier <= 5; ++Tier)
        {
            const double Tz = BaseZ + Tier * 600.0;
            // Four perimeter gallery walkways around central 8 m x 8 m light-well
            SpawnBox(World, Cube, {Cx, Cy - 640, Tz - 14}, {1740, 460, 28}, Concrete);
            SpawnBox(World, Cube, {Cx, Cy + 640, Tz - 14}, {1740, 460, 28}, Concrete);
            SpawnBox(World, Cube, {Cx - 640, Cy, Tz - 14}, {460, 840, 28}, Concrete);
            SpawnBox(World, Cube, {Cx + 640, Cy, Tz - 14}, {460, 840, 28}, Concrete);
            // Atrium inner steel guardrails
            SpawnBox(World, Cube, {Cx, Cy - 415, Tz + 48}, {860, 16, 96}, Steel);
            SpawnBox(World, Cube, {Cx, Cy + 415, Tz + 48}, {860, 16, 96}, Steel);
            SpawnBox(World, Cube, {Cx - 415, Cy, Tz + 48}, {16, 860, 96}, Steel);
            SpawnBox(World, Cube, {Cx + 415, Cy, Tz + 48}, {16, 860, 96}, Steel);
            // Walkable switchback ramp climbing from (Tier-1) to Tier along alternating inner walls
            const double PrevZ = Tz - 600.0;
            const double MidZ = (PrevZ + Tz) * 0.5;
            if ((Tier & 1) == 1)
                SpawnBox(World, Cube, {Cx - 640, Cy, MidZ}, {240, 1280, 26}, Steel, true, FRotator(0, 0, 26.0));
            else
                SpawnBox(World, Cube, {Cx + 640, Cy, MidZ}, {240, 1280, 26}, Steel, true, FRotator(0, 0, -26.0));
        }
        // Summit cross-bridge across the +30 m atrium
        SpawnBox(World, Cube, {Cx, Cy, BaseZ + 3000 - 14}, {320, 1740, 28}, Steel);
        SpawnLamp(World, {Cx, Cy, BaseZ + 1200}, 2200.f, 2.4f);
        SpawnLamp(World, {Cx, Cy, BaseZ + 3250}, 2200.f, 2.6f);
        SpawnLabel(World, {Cx, Cy - 820, BaseZ + 3260}, {0, -90, 0}, TEXT("INFINITE ARCHIVE SPIRE  /  +30 M SUMMIT"), 20.f);
    }

    // 8f3. CORE-005-K: Site #12 BASALT CAVERN GROTTO (13000, -11000) — Stepped Procedural Overhang Cavern & 5 Field Specimen Plinths (HISM-batched)
    {
        const double Cx = 13000.0, Cy = -11000.0, FloorZ = -1350.0;
        // Cavern floor terrace & back canyon wall
        SpawnBox(World, Cube, {Cx + 600, Cy, FloorZ - 18}, {3200, 2600, 36}, Concrete);
        SpawnBox(World, Cube, {Cx + 2100, Cy, FloorZ + 620}, {180, 2600, 1240}, Stone);
        // Dramatic cantilevered stepped graphite rock overhang strata forming a vaulted cavern ceiling
        for (int32 Layer = 0; Layer < 6; ++Layer)
        {
            const double Lx = Cx + 1500.0 - Layer * 280.0;
            const double Lz = FloorZ + 520.0 + Layer * 155.0;
            const double Lw = 1400.0 + Layer * 340.0;
            SpawnBox(World, Cube, {Lx, Cy, Lz}, {Lw, 2500.0 - Layer * 120.0, 165.0}, Stone);
        }
        // Massive stepped cavern side buttresses & central basalt pillars
        for (double Sy : {-1120.0, 1120.0})
        {
            SpawnBox(World, Cube, {Cx + 700, Cy + Sy, FloorZ + 440}, {2600, 260, 880}, Stone);
            SpawnBox(World, Cube, {Cx + 200, Cy + Sy * 0.72, FloorZ + 380}, {220, 220, 760}, Steel);
        }
        SpawnLamp(World, {Cx + 750, Cy, FloorZ + 440}, 2200.f, 2.5f);
        SpawnLamp(World, {Cx + 1550, Cy, FloorZ + 380}, 1800.f, 2.2f);
        SpawnLabel(World, {Cx + 1850, Cy, FloorZ + 280}, {0, 180, 0}, TEXT("BASALT CAVERN GROTTO  /  -13.5 M"), 20.f);

        // 5 Collectible Field Specimen Plinths (1 kg / 2 kg authoritative test samples)
        struct FSpecDef { double X, Y, Z; const TCHAR* Tag; };
        const FSpecDef SpecDefs[] = {
            { 13450.0, -11000.0, -1350.0, TEXT("SPECIMEN 01: BASALT CORE (2 KG) [K]") },
            { 13000.0,    -450.0, -1350.0, TEXT("SPECIMEN 02: CANYON STRATA (1 KG) [K]") },
            {-20750.0, -11000.0,  1650.0, TEXT("SPECIMEN 03: BADLANDS MESA (2 KG) [K]") },
            { -2200.0,  31450.0,   480.0, TEXT("SPECIMEN 04: POLAR ALLOY (1 KG) [K]") },
            {-14500.0,  16250.0,  3480.0, TEXT("SPECIMEN 05: ARCHIVE PLATE (2 KG) [K]") },
        };
        for (const auto& S : SpecDefs)
        {
            SpawnBox(World, Cube, {S.X, S.Y, S.Z + 42.0}, {60, 60, 84}, Steel);
            SpawnBox(World, Cube, {S.X, S.Y, S.Z + 98.0}, {32, 32, 32}, Concrete, true, FRotator(0, 45.0, 0));
            SpawnLabel(World, {S.X, S.Y, S.Z + 145.0}, {0, 180, 0}, S.Tag, 10.f);
        }
    }

    // 8f4. CORE-005-L: Site #13 SUNKEN SEISMIC VAULT (-24500, +9000, Z = -850 cm) — Recessed Brutalist Overhang Basin (HISM-batched)
    {
        const double Vx = -24500.0, Vy = 9000.0, FloorZ = -850.0;
        // Sunken circular-stepped basin floor & retaining ring walls
        SpawnBox(World, Cube, {Vx, Vy, FloorZ - 18}, {2400, 2400, 36}, Concrete);
        for (int32 Side = 0; Side < 4; ++Side)
        {
            const double Angle = Side * 90.0;
            const double Rad = FMath::DegreesToRadians(Angle);
            const double Rx = Vx + FMath::Cos(Rad) * 1120.0;
            const double Ry = Vy + FMath::Sin(Rad) * 1120.0;
            const bool bEW = (Side % 2 == 0);
            SpawnBox(World, Cube, {Rx, Ry, FloorZ + 380.0}, bEW ? FVector(160, 2200, 760) : FVector(2200, 160, 760), Stone);
            // Cantilevered brutalist overhang baffles projecting inward over the basin
            const double Ox = Vx + FMath::Cos(Rad) * 760.0;
            const double Oy = Vy + FMath::Sin(Rad) * 760.0;
            SpawnBox(World, Cube, {Ox, Oy, FloorZ + 720.0}, bEW ? FVector(780, 1800, 110) : FVector(1800, 780, 110), Concrete);
        }
        // Central seismic resonance monoliths
        for (double Mx : {-260.0, 260.0})
        {
            SpawnBox(World, Cube, {Vx + Mx, Vy - 180.0, FloorZ + 290.0}, {120, 120, 580}, Steel);
            SpawnBox(World, Cube, {Vx + Mx, Vy + 180.0, FloorZ + 210.0}, {120, 120, 420}, Stone);
        }
        // Specimen #06 plinth at center of basin
        SpawnBox(World, Cube, {Vx, Vy, FloorZ + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Vx, Vy, FloorZ + 98.0}, {32, 32, 32}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Vx, Vy, FloorZ + 145.0}, {0, 180, 0}, TEXT("SPECIMEN 06: SEISMIC CORE (2 KG) [K]"), 10.f);
        SpawnLamp(World, {Vx, Vy, FloorZ + 520.0}, 2200.f, 2.5f);
        SpawnLabel(World, {Vx + 900.0, Vy, FloorZ + 320.0}, {0, 180, 0}, TEXT("SUNKEN SEISMIC VAULT  /  -8.5 M"), 20.f);
    }

    // 8f5. CORE-005-M: Site #14 APEX PANORAMA OVERLOOK (-8000, -24500, Z = +4200 cm) — High-Altitude Whole-Map Vista (HISM-batched)
    {
        const double Ax = -8000.0, Ay = -24500.0, Az = 4200.0;
        // Main concrete observation deck & cantilevered north vista balcony
        SpawnBox(World, Cube, {Ax, Ay, Az - 24}, {2600, 2200, 48}, Concrete);
        SpawnBox(World, Cube, {Ax, Ay + 1350.0, Az - 18}, {1800, 900, 36}, Steel);
        // Sweeping brutalist panoramic framing portal looking north across the entire map
        for (double Fx : {-760.0, 760.0})
        {
            SpawnBox(World, Cube, {Ax + Fx, Ay + 1650.0, Az + 380.0}, {140, 140, 760}, Concrete);
        }
        SpawnBox(World, Cube, {Ax, Ay + 1650.0, Az + 740.0}, {1720, 160, 120}, Steel);
        // Safety parapet rails along vista balcony
        SpawnBox(World, Cube, {Ax, Ay + 1780.0, Az + 55.0}, {1760, 28, 110}, Steel);
        // Survey rangefinder plinths
        for (double Px : {-380.0, 0.0, 380.0})
        {
            SpawnBox(World, Cube, {Ax + Px, Ay + 950.0, Az + 60.0}, {50, 50, 120}, Stone);
        }
        SpawnLamp(World, {Ax, Ay + 1100.0, Az + 520.0}, 2400.f, 2.6f);
        SpawnLabel(World, {Ax, Ay + 1520.0, Az + 620.0}, {0, -90, 0}, TEXT("APEX PANORAMA OVERLOOK  /  +42.0 M"), 22.f);
    }

    // 8f6. CORE-005-O: Site #15 VAULTED DRAFTING GALLERY (+16500, +15500, Z = +1200 cm) — Ribbed Brutalist Hall & Catwalk (HISM-batched)
    {
        const double Gx = 16500.0, Gy = 15500.0, Gz = 1200.0;
        // Main concrete hall floor (38 m x 22 m)
        SpawnBox(World, Cube, {Gx, Gy, Gz - 20}, {3800, 2200, 40}, Concrete);
        // 7 monumental ribbed concrete vault arches spanning the drafting nave
        for (int32 Rib = -3; Rib <= 3; ++Rib)
        {
            const double Rx = Gx + Rib * 520.0;
            SpawnBox(World, Cube, {Rx, Gy - 1020.0, Gz + 520.0}, {120, 160, 1040}, Stone);
            SpawnBox(World, Cube, {Rx, Gy + 1020.0, Gz + 520.0}, {120, 160, 1040}, Stone);
            SpawnBox(World, Cube, {Rx, Gy, Gz + 1060.0}, {130, 2200, 140}, Concrete);
            // Stepped haunch corbels inside each vault rib
            SpawnBox(World, Cube, {Rx, Gy - 820.0, Gz + 880.0}, {110, 320, 160}, Concrete);
            SpawnBox(World, Cube, {Rx, Gy + 820.0, Gz + 880.0}, {110, 320, 160}, Concrete);
        }
        // Suspended upper steel catwalk running the length of the nave (+5.4 m)
        SpawnBox(World, Cube, {Gx, Gy, Gz + 540.0}, {3400, 260, 24}, Steel);
        // Rows of architectural drafting tables along both sides of the gallery
        for (int32 T = -2; T <= 2; ++T)
        {
            const double Tx = Gx + T * 560.0;
            SpawnBox(World, Cube, {Tx, Gy - 520.0, Gz + 45.0}, {220, 110, 90}, Concrete);
            SpawnBox(World, Cube, {Tx, Gy + 520.0, Gz + 45.0}, {220, 110, 90}, Concrete);
        }
        // Specimen #07 plinth at center of drafting gallery
        SpawnBox(World, Cube, {Gx + 450.0, Gy, Gz + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Gx + 450.0, Gy, Gz + 98.0}, {32, 32, 32}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Gx + 450.0, Gy, Gz + 145.0}, {0, 180, 0}, TEXT("SPECIMEN 07: DRAFTING PRISM (1 KG) [K]"), 10.f);
        SpawnLamp(World, {Gx, Gy, Gz + 720.0}, 2400.f, 2.6f);
        SpawnLabel(World, {Gx + 1650.0, Gy, Gz + 360.0}, {0, 180, 0}, TEXT("VAULTED DRAFTING GALLERY  /  +12.0 M"), 20.f);
    }

    // 8f7. CORE-005-P: Site #16 CANTILEVER ARCHIVE CITADEL (+22000, -19500, Z = +2600 cm) — Twin Megastructure Towers & Sky-Catwalk (HISM-batched)
    {
        const double Cx = 22000.0, Cy = -19500.0, Cz = 2600.0;
        // Main citadel plinth terrace
        SpawnBox(World, Cube, {Cx, Cy, Cz - 22}, {4400, 2600, 44}, Concrete);
        // Twin stepped brutalist archive monolith towers (West Tower & East Tower)
        for (double Tx : {-1450.0, 1450.0})
        {
            SpawnBox(World, Cube, {Cx + Tx, Cy, Cz + 900.0}, {900, 1200, 1800}, Stone);
            SpawnBox(World, Cube, {Cx + Tx, Cy, Cz + 2050.0}, {1120, 1360, 520}, Concrete);
            // Cantilevered archive cornice fins
            SpawnBox(World, Cube, {Cx + Tx * 0.72, Cy, Cz + 1420.0}, {680, 960, 90}, Steel);
        }
        // 36 m suspended steel sky-catwalk linking the twin towers at ground/plaza deck & upper span (+11 m)
        SpawnBox(World, Cube, {Cx, Cy, Cz + 1120.0}, {2600, 340, 48}, Steel);
        SpawnBox(World, Cube, {Cx, Cy - 175.0, Cz + 1190.0}, {2600, 24, 110}, Concrete);
        SpawnBox(World, Cube, {Cx, Cy + 175.0, Cz + 1190.0}, {2600, 24, 110}, Concrete);
        // Monumental ground-level archive stacks flanking the central walkway
        for (int32 Stack = -2; Stack <= 2; ++Stack)
        {
            SpawnBox(World, Cube, {Cx + Stack * 360.0, Cy - 760.0, Cz + 240.0}, {140, 260, 480}, Concrete);
            SpawnBox(World, Cube, {Cx + Stack * 360.0, Cy + 760.0, Cz + 240.0}, {140, 260, 480}, Concrete);
        }
        // Specimen #08 plinth on central citadel promenade
        SpawnBox(World, Cube, {Cx + 350.0, Cy, Cz + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Cx + 350.0, Cy, Cz + 98.0}, {32, 32, 32}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Cx + 350.0, Cy, Cz + 145.0}, {0, 180, 0}, TEXT("SPECIMEN 08: CITADEL WEIGHT (2 KG) [K]"), 10.f);
        SpawnLamp(World, {Cx, Cy, Cz + 680.0}, 2400.f, 2.6f);
        SpawnLabel(World, {Cx + 1100.0, Cy, Cz + 420.0}, {0, 180, 0}, TEXT("CANTILEVER ARCHIVE CITADEL  /  +26.0 M"), 20.f);
    }

    // 8f8. CORE-005-Q: Site #17 MONOLITH PENDULUM ROTUNDA (-26000, -22000, Z = +1800 cm) — Brutalist Metrology Pavilion (HISM-batched)
    {
        const double Px = -26000.0, Py = -22000.0, Pz = 1800.0;
        // Octagonal-stepped concrete metrology floor & recessed pendulum calibration well
        SpawnBox(World, Cube, {Px, Py, Pz - 22}, {2800, 2800, 44}, Concrete);
        // 8 monumental perimeter columns arranged on an 11 m radius ring
        for (int32 i = 0; i < 8; ++i)
        {
            const double Rad = FMath::DegreesToRadians(i * 45.0);
            const double Cx = Px + FMath::Cos(Rad) * 1100.0;
            const double Cy = Py + FMath::Sin(Rad) * 1100.0;
            SpawnBox(World, Cube, {Cx, Cy, Pz + 700.0}, {190, 190, 1400}, Stone);
        }
        // Coffered upper concrete ring lintels (4 orthogonal crown beams)
        SpawnBox(World, Cube, {Px, Py - 1100.0, Pz + 1420.0}, {2200, 220, 180}, Concrete);
        SpawnBox(World, Cube, {Px, Py + 1100.0, Pz + 1420.0}, {2200, 220, 180}, Concrete);
        SpawnBox(World, Cube, {Px - 1100.0, Py, Pz + 1420.0}, {220, 2200, 180}, Concrete);
        SpawnBox(World, Cube, {Px + 1100.0, Py, Pz + 1420.0}, {220, 2200, 180}, Concrete);
        // Suspended central graphite-steel calibration pendulum shaft & bob descending from +14 m oculus
        SpawnBox(World, Cube, {Px, Py, Pz + 1420.0}, {2200, 140, 120}, Steel);
        SpawnBox(World, Cube, {Px, Py, Pz + 820.0}, {36, 36, 1180}, Steel);
        SpawnBox(World, Cube, {Px, Py, Pz + 210.0}, {180, 180, 180}, Stone, true, FRotator(0, 45.0, 0));
        // Specimen #09 plinth adjacent to pendulum well
        SpawnBox(World, Cube, {Px - 420.0, Py, Pz + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Px - 420.0, Py, Pz + 98.0}, {32, 32, 32}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Px - 420.0, Py, Pz + 145.0}, {0, 180, 0}, TEXT("SPECIMEN 09: PENDULUM MASS (1 KG) [K]"), 10.f);
        SpawnLamp(World, {Px, Py, Pz + 950.0}, 2200.f, 2.5f);
        SpawnLabel(World, {Px + 950.0, Py, Pz + 360.0}, {0, 180, 0}, TEXT("MONOLITH PENDULUM ROTUNDA  /  +18.0 M"), 20.f);
    }

    // 8f9. CORE-005-R: Site #18 SUBTERRANEAN CATWALK CONCOURSE (+19500, +25500, Z = -600 cm) - Sunken brutalist concourse (HISM-batched)
    {
        const double Kx = 19500.0, Ky = 25500.0, Kz = -600.0;
        SpawnBox(World, Cube, {Kx, Ky, Kz - 22}, {4200, 2600, 44}, Concrete);
        SpawnBox(World, Cube, {Kx, Ky - 1300.0, Kz + 450.0}, {4200, 120, 900}, Stone);
        SpawnBox(World, Cube, {Kx, Ky + 1300.0, Kz + 450.0}, {4200, 120, 900}, Stone);
        for (int32 Side = -1; Side <= 1; Side += 2)
        {
            const double Dy = Ky + Side * 520.0;
            SpawnBox(World, Cube, {Kx, Dy, Kz + 320.0}, {3800, 220, 24}, Steel);
            SpawnBox(World, Cube, {Kx, Dy - 105.0, Kz + 372.0}, {3800, 12, 80}, Steel);
            SpawnBox(World, Cube, {Kx, Dy + 105.0, Kz + 372.0}, {3800, 12, 80}, Steel);
            for (int32 i = -4; i <= 4; ++i)
            {
                SpawnBox(World, Cube, {Kx + i * 450.0, Dy, Kz + 160.0}, {40, 40, 320}, Steel);
            }
        }
        for (int32 i = -5; i <= 5; ++i)
        {
            SpawnBox(World, Cube, {Kx + i * 360.0, Ky, Kz + 900.0}, {70, 2500, 90}, Concrete);
        }
        SpawnBox(World, Cube, {Kx - 1700.0, Ky, Kz + 320.0}, {200, 1040, 24}, Steel);
        SpawnBox(World, Cube, {Kx + 1700.0, Ky, Kz + 320.0}, {200, 1040, 24}, Steel);
        for (int32 s = 0; s < 8; ++s)
        {
            SpawnBox(World, Cube, {Kx - 2300.0 + s * 75.0, Ky, Kz + 20.0 + s * 40.0}, {75, 200, 40.0 + s * 40.0}, Concrete, true);
        }
        SpawnBox(World, Cube, {Kx - 300.0, Ky, Kz + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Kx - 300.0, Ky, Kz + 100.0}, {36, 36, 36}, Stone, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Kx - 300.0, Ky, Kz + 145.0}, {0, 180, 0}, TEXT("SPECIMEN 10: CONCOURSE SLUG (2 KG) [K]"), 10.f);
        SpawnLamp(World, {Kx, Ky, Kz + 760.0}, 2400.f, 3.0f);
        SpawnLabel(World, {Kx + 900.0, Ky, Kz + 520.0}, {0, 180, 0}, TEXT("SUBTERRANEAN CATWALK CONCOURSE  /  -6.0 M"), 20.f);
    }

    // 8f10. CORE-005-S: Site #19 GANTRY DRYDOCK SLIP (+33000, +9000, Z = +300 cm) - Shipyard gantry & hull cradle (HISM-batched)
    {
        const double Dx = 33000.0, Dy = 9000.0, Dz = 300.0;
        // Drydock floor slab with a recessed central slip channel
        SpawnBox(World, Cube, {Dx, Dy, Dz - 22}, {4600, 3200, 44}, Concrete);
        SpawnBox(World, Cube, {Dx, Dy, Dz - 60.0}, {4000, 900, 40}, Stone);
        // Stepped hull cradle: curved-profile keel blocks rising toward both sides of the slip
        for (int32 i = -3; i <= 3; ++i)
        {
            const double Bx = Dx + i * 520.0;
            SpawnBox(World, Cube, {Bx, Dy, Dz + 30.0}, {160, 260, 60}, Steel);
            for (int32 Side = -1; Side <= 1; Side += 2)
            {
                SpawnBox(World, Cube, {Bx, Dy + Side * 330.0, Dz + 70.0}, {150, 200, 140}, Stone);
                SpawnBox(World, Cube, {Bx, Dy + Side * 560.0, Dz + 150.0}, {150, 220, 300}, Stone);
            }
        }
        // Hull rib arcs suggested by angled steel frames over the cradle
        for (int32 i = -2; i <= 2; ++i)
        {
            const double Bx = Dx + i * 780.0;
            SpawnBox(World, Cube, {Bx, Dy - 760.0, Dz + 520.0}, {60, 60, 760}, Steel, true, FRotator(0, 0, 22.0));
            SpawnBox(World, Cube, {Bx, Dy + 760.0, Dz + 520.0}, {60, 60, 760}, Steel, true, FRotator(0, 0, -22.0));
        }
        // Twin gantry towers flanking the slip, lattice cross-braced
        for (int32 Side = -1; Side <= 1; Side += 2)
        {
            const double Ty = Dy + Side * 1350.0;
            for (int32 End = -1; End <= 1; End += 2)
            {
                SpawnBox(World, Cube, {Dx + End * 1900.0, Ty, Dz + 1100.0}, {180, 180, 2200}, Stone);
            }
            for (int32 k = 0; k < 5; ++k)
            {
                SpawnBox(World, Cube, {Dx - 1500.0 + k * 750.0, Ty, Dz + 500.0 + k * 300.0}, {900, 40, 40}, Steel, true, FRotator(0, 0, (k % 2 == 0) ? 24.0 : -24.0));
            }
        }
        // Overhead gantry crane beam spanning the slip, with a hanging hoist block
        SpawnBox(World, Cube, {Dx, Dy, Dz + 2150.0}, {4200, 260, 160}, Steel);
        SpawnBox(World, Cube, {Dx + 600.0, Dy, Dz + 1700.0}, {30, 30, 800}, Steel);
        SpawnBox(World, Cube, {Dx + 600.0, Dy, Dz + 1260.0}, {160, 160, 120}, Steel);
        // Specimen #11 plinth on the north dock edge
        SpawnBox(World, Cube, {Dx - 300.0, Dy + 1000.0, Dz + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Dx - 300.0, Dy + 1000.0, Dz + 100.0}, {36, 36, 36}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Dx - 300.0, Dy + 1000.0, Dz + 145.0}, {0, 90, 0}, TEXT("SPECIMEN 11: DRYDOCK KEEL BLOCK (2 KG) [K]"), 10.f);
        SpawnLamp(World, {Dx, Dy, Dz + 1900.0}, 2600.f, 3.0f);
        SpawnLabel(World, {Dx - 1500.0, Dy + 1000.0, Dz + 420.0}, {0, 90, 0}, TEXT("GANTRY DRYDOCK SLIP  /  +3.0 M"), 20.f);
    }


    // 8f11. CORE-005-T: Site #20 GRAPHITE GEARWORKS HALL (-36000, +21000, Z = +800 cm) - Gear train machine hall (HISM-batched)
    {
        const double Gx = -36000.0, Gy = 21000.0, Gz = 800.0;
        SpawnBox(World, Cube, {Gx, Gy, Gz - 22.0}, {4200, 3000, 44}, Concrete);
        SpawnBox(World, Cube, {Gx - 2000.0, Gy + 200.0, Gz + 520.0}, {80, 2500, 1040}, Stone);
        SpawnBox(World, Cube, {Gx + 2000.0, Gy + 200.0, Gz + 520.0}, {80, 2500, 1040}, Stone);
        SpawnBox(World, Cube, {Gx, Gy + 1450.0, Gz + 620.0}, {4080, 80, 1240}, Stone);
        for (int32 i = -2; i <= 2; ++i)
        {
            SpawnBox(World, Cube, {Gx + i * 780.0, Gy + 200.0, Gz + 1280.0}, {70, 2500, 70}, Steel);
        }
        SpawnBox(World, Cube, {Gx, Gy + 350.0, Gz + 40.0}, {1800, 1100, 80}, Steel);
        const double HubX = Gx - 280.0, HubY = Gy + 280.0, HubZ = Gz + 520.0;
        SpawnBox(World, Cube, {HubX, HubY, HubZ}, {220, 90, 220}, Steel);
        for (int32 t = 0; t < 12; ++t)
        {
            const double Ang = FMath::DegreesToRadians(t * 30.0);
            const double Rx = FMath::Cos(Ang);
            const double Rz = FMath::Sin(Ang);
            SpawnBox(World, Cube, {HubX + Rx * 430.0, HubY, HubZ + Rz * 430.0}, {150, 70, 90}, Steel, true, FRotator(FMath::RadiansToDegrees(Ang), 0.0, 0.0));
            SpawnBox(World, Cube, {HubX + Rx * 250.0, HubY, HubZ + Rz * 250.0}, {280, 46, 36}, Concrete, true, FRotator(FMath::RadiansToDegrees(Ang), 0.0, 0.0));
        }
        const double SmX = Gx + 620.0, SmZ = Gz + 360.0;
        SpawnBox(World, Cube, {SmX, HubY, SmZ}, {140, 80, 140}, Steel);
        for (int32 t = 0; t < 8; ++t)
        {
            const double Ang = FMath::DegreesToRadians(t * 45.0 + 22.5);
            const double Rx = FMath::Cos(Ang);
            const double Rz = FMath::Sin(Ang);
            SpawnBox(World, Cube, {SmX + Rx * 250.0, HubY, SmZ + Rz * 250.0}, {110, 64, 70}, Steel, true, FRotator(FMath::RadiansToDegrees(Ang), 0.0, 0.0));
        }
        SpawnBox(World, Cube, {Gx - 1200.0, Gy + 900.0, Gz + 700.0}, {90, 90, 1200}, Steel);
        SpawnBox(World, Cube, {Gx + 1300.0, Gy + 900.0, Gz + 700.0}, {90, 90, 1200}, Steel);
        SpawnBox(World, Cube, {Gx + 50.0, Gy + 900.0, Gz + 1240.0}, {2600, 80, 80}, Steel);
        SpawnBox(World, Cube, {Gx - 700.0, Gy + 900.0, Gz + 980.0}, {70, 70, 520}, Steel);
        SpawnBox(World, Cube, {Gx + 280.0, Gy - 700.0, Gz + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Gx + 280.0, Gy - 700.0, Gz + 100.0}, {36, 36, 36}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Gx + 280.0, Gy - 700.0, Gz + 145.0}, {0, -90, 0}, TEXT("SPECIMEN 12: GEARWORKS PINION (1 KG) [K]"), 10.f);
        SpawnLamp(World, {Gx, Gy + 200.0, Gz + 1100.0}, 2400.f, 2.8f);
        SpawnLabel(World, {Gx - 900.0, Gy - 900.0, Gz + 280.0}, {0, -90, 0}, TEXT("GRAPHITE GEARWORKS HALL  /  +8.0 M"), 20.f);
    }


    // 8f12. CORE-005-U: Site #21 VAULTED ARCHIVE READING ROOM (+8000, +36000, Z = +500 cm) - Arched stacks and reading tables (HISM-batched)
    {
        const double Rx = 8000.0, Ry = 36000.0, Rz = 500.0;
        // Long reading-room floor, open toward the south entrance
        SpawnBox(World, Cube, {Rx, Ry, Rz - 22.0}, {2200, 4200, 44}, Concrete);
        // Side walls with tall archive stacks
        for (int32 Side = -1; Side <= 1; Side += 2)
        {
            const double Sx = Rx + Side * 900.0;
            SpawnBox(World, Cube, {Sx, Ry + 200.0, Rz + 520.0}, {70, 3400, 1040}, Stone);
            for (int32 Bay = -3; Bay <= 3; ++Bay)
            {
                const double By = Ry + 200.0 + Bay * 420.0;
                SpawnBox(World, Cube, {Rx + Side * 760.0, By, Rz + 480.0}, {180, 300, 900}, Concrete);
                for (int32 Shelf = 0; Shelf < 4; ++Shelf)
                {
                    SpawnBox(World, Cube, {Rx + Side * 680.0, By, Rz + 160.0 + Shelf * 200.0}, {160, 280, 18}, Steel);
                }
            }
        }
        // Repeated vault ribs over the aisle, open at the south end
        for (int32 i = -3; i <= 3; ++i)
        {
            const double Ay = Ry + i * 480.0;
            SpawnBox(World, Cube, {Rx - 620.0, Ay, Rz + 980.0}, {80, 70, 520}, Steel, true, FRotator(0, 0, 28.0));
            SpawnBox(World, Cube, {Rx + 620.0, Ay, Rz + 980.0}, {80, 70, 520}, Steel, true, FRotator(0, 0, -28.0));
            SpawnBox(World, Cube, {Rx, Ay, Rz + 1280.0}, {900, 70, 70}, Steel);
        }
        // Reading tables down the aisle
        for (int32 T = -1; T <= 1; ++T)
        {
            SpawnBox(World, Cube, {Rx, Ry + T * 700.0, Rz + 42.0}, {280, 140, 84}, Concrete);
        }
        // North end arch frame
        SpawnBox(World, Cube, {Rx - 520.0, Ry + 1750.0, Rz + 620.0}, {90, 90, 1240}, Stone);
        SpawnBox(World, Cube, {Rx + 520.0, Ry + 1750.0, Rz + 620.0}, {90, 90, 1240}, Stone);
        SpawnBox(World, Cube, {Rx, Ry + 1750.0, Rz + 1280.0}, {1130, 90, 90}, Stone);
        // Specimen #13 plinth near the south entrance
        SpawnBox(World, Cube, {Rx + 260.0, Ry - 1450.0, Rz + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Rx + 260.0, Ry - 1450.0, Rz + 100.0}, {36, 36, 36}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Rx + 260.0, Ry - 1450.0, Rz + 145.0}, {0, -90, 0}, TEXT("SPECIMEN 13: READING ROOM FOLIO (1 KG) [K]"), 10.f);
        SpawnLamp(World, {Rx, Ry, Rz + 1050.0}, 2400.f, 2.6f);
        SpawnLabel(World, {Rx - 500.0, Ry - 1600.0, Rz + 280.0}, {0, -90, 0}, TEXT("VAULTED ARCHIVE READING ROOM  /  +5.0 M"), 18.f);
    }


    // 8f13. CORE-005-V: Site #22 ANNULAR CONTROL GALLERY (+42000, -22000, Z = +400 cm) - Circular control room (HISM-batched)
    {
        const double Cx = 42000.0, Cy = -22000.0, Cz = 400.0;
        // Circular floor slab, open toward the south entrance
        SpawnBox(World, Cube, {Cx, Cy, Cz - 22.0}, {3400, 3400, 44}, Concrete);
        // Outer drum wall, south entrance left open
        for (int32 i = 0; i < 16; ++i)
        {
            const double Deg = i * 22.5;
            if (i == 12) continue; // south gap (270 deg)
            const double Rad = FMath::DegreesToRadians(Deg);
            const double Wx = Cx + FMath::Cos(Rad) * 1550.0;
            const double Wy = Cy + FMath::Sin(Rad) * 1550.0;
            SpawnBox(World, Cube, {Wx, Wy, Cz + 420.0}, {120, 640, 840}, Stone, true, FRotator(0.0, Deg + 90.0, 0.0));
        }
        // Upper gallery ring
        for (int32 i = 0; i < 16; ++i)
        {
            const double Deg = i * 22.5 + 11.25;
            const double Rad = FMath::DegreesToRadians(Deg);
            const double Wx = Cx + FMath::Cos(Rad) * 1280.0;
            const double Wy = Cy + FMath::Sin(Rad) * 1280.0;
            SpawnBox(World, Cube, {Wx, Wy, Cz + 520.0}, {180, 520, 28}, Steel, true, FRotator(0.0, Deg + 90.0, 0.0));
        }
        // Ring of operator consoles facing the core
        for (int32 i = 0; i < 8; ++i)
        {
            const double Deg = i * 45.0 + 22.5;
            const double Rad = FMath::DegreesToRadians(Deg);
            const double Wx = Cx + FMath::Cos(Rad) * 780.0;
            const double Wy = Cy + FMath::Sin(Rad) * 780.0;
            SpawnBox(World, Cube, {Wx, Wy, Cz + 48.0}, {90, 220, 96}, Concrete, true, FRotator(0.0, Deg + 90.0, 0.0));
            SpawnBox(World, Cube, {Wx, Wy, Cz + 108.0}, {70, 180, 16}, Steel, true, FRotator(-18.0, Deg + 90.0, 0.0));
        }
        // Central suspended core and ceiling ring
        SpawnBox(World, Cube, {Cx, Cy, Cz + 180.0}, {220, 220, 360}, Steel);
        SpawnBox(World, Cube, {Cx, Cy, Cz + 420.0}, {340, 340, 80}, Concrete);
        SpawnBox(World, Cube, {Cx, Cy, Cz + 980.0}, {520, 520, 40}, Steel);
        SpawnBox(World, Cube, {Cx, Cy, Cz + 760.0}, {70, 70, 420}, Steel);
        // Specimen #14 plinth near the south entrance
        SpawnBox(World, Cube, {Cx + 260.0, Cy - 1450.0, Cz + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Cx + 260.0, Cy - 1450.0, Cz + 100.0}, {36, 36, 36}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Cx + 260.0, Cy - 1450.0, Cz + 145.0}, {0, -90, 0}, TEXT("SPECIMEN 14: CONTROL GALLERY CORE SAMPLE (1 KG) [K]"), 10.f);
        SpawnLamp(World, {Cx, Cy, Cz + 900.0}, 2400.f, 2.6f);
        SpawnLabel(World, {Cx - 520.0, Cy - 1600.0, Cz + 280.0}, {0, -90, 0}, TEXT("ANNULAR CONTROL GALLERY  /  +4.0 M"), 18.f);
    }


    // 8f14. CORE-005-W: Site #23 TERRACED SPECIMEN LABORATORY (-46000, -14000, Z = +600 cm) - Laboratory sketch with stairs, benches and shelves (HISM-batched)
    {
        const double Lx = -46000.0, Ly = -14000.0, Lz = 600.0;
        SpawnBox(World, Cube, {Lx, Ly, Lz - 22.0}, {2800, 3600, 44}, Concrete);
        SpawnBox(World, Cube, {Lx - 1300.0, Ly + 100.0, Lz + 480.0}, {70, 3200, 960}, Stone);
        SpawnBox(World, Cube, {Lx + 1300.0, Ly + 100.0, Lz + 480.0}, {70, 3200, 960}, Stone);
        SpawnBox(World, Cube, {Lx, Ly + 1650.0, Lz + 480.0}, {2670, 70, 960}, Stone);
        for (int32 Step = 0; Step < 8; ++Step)
        {
            const double Sy = Ly - 200.0 + Step * 140.0;
            const double Sz = Lz + 18.0 + Step * 36.0;
            SpawnBox(World, Cube, {Lx, Sy, Sz}, {420, 140, 36}, Concrete);
        }
        SpawnBox(World, Cube, {Lx, Ly + 1100.0, Lz + 300.0}, {900, 420, 36}, Steel);
        for (int32 Side = -1; Side <= 1; Side += 2)
        {
            for (int32 Bench = -1; Bench <= 1; ++Bench)
            {
                const double Bx = Lx + Side * 820.0;
                const double By = Ly - 400.0 + Bench * 700.0;
                SpawnBox(World, Cube, {Bx, By, Lz + 42.0}, {220, 520, 84}, Concrete);
                SpawnBox(World, Cube, {Bx, By, Lz + 92.0}, {240, 540, 16}, Steel);
            }
            for (int32 Bay = -2; Bay <= 2; ++Bay)
            {
                const double By = Ly + 200.0 + Bay * 480.0;
                SpawnBox(World, Cube, {Lx + Side * 1120.0, By, Lz + 420.0}, {160, 360, 840}, Concrete);
                for (int32 Shelf = 0; Shelf < 4; ++Shelf)
                {
                    SpawnBox(World, Cube, {Lx + Side * 1040.0, By, Lz + 140.0 + Shelf * 180.0}, {140, 340, 16}, Steel);
                }
            }
        }
        SpawnBox(World, Cube, {Lx + 260.0, Ly - 1450.0, Lz + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Lx + 260.0, Ly - 1450.0, Lz + 100.0}, {36, 36, 36}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Lx + 260.0, Ly - 1450.0, Lz + 145.0}, {0, -90, 0}, TEXT("SPECIMEN 15: LABORATORY SAMPLE SLIDE (1 KG) [K]"), 10.f);
        SpawnLamp(World, {Lx, Ly, Lz + 860.0}, 2400.f, 2.6f);
        SpawnLabel(World, {Lx - 520.0, Ly - 1600.0, Lz + 280.0}, {0, -90, 0}, TEXT("TERRACED SPECIMEN LABORATORY  /  +6.0 M"), 18.f);
    }


    // 8f15. CORE-005-X: Site #24 COLLAPSED STACK ALLEY (+46000, +24000, Z = +200 cm) - Ruined stacked street (HISM-batched)
    {
        const double Ax = 46000.0, Ay = 24000.0, Az = 200.0;
        SpawnBox(World, Cube, {Ax, Ay, Az - 22.0}, {1800, 4200, 44}, Concrete);
        for (int32 Side = -1; Side <= 1; Side += 2)
        {
            for (int32 Bay = -3; Bay <= 3; ++Bay)
            {
                const double By = Ay + Bay * 520.0;
                const double Height = 620.0 + ((Bay + 3) % 3) * 180.0;
                SpawnBox(World, Cube, {Ax + Side * 760.0, By, Az + Height * 0.5}, {180, 420, Height}, Stone);
                if ((Bay % 2) == 0)
                {
                    SpawnBox(World, Cube, {Ax + Side * 620.0, By, Az + Height - 40.0}, {280, 360, 28}, Concrete);
                }
            }
        }
        // Broken floor slabs and fallen blocks along the alley
        SpawnBox(World, Cube, {Ax - 180.0, Ay - 200.0, Az + 18.0}, {260, 180, 36}, Concrete, true, FRotator(0, 18.0, 0));
        SpawnBox(World, Cube, {Ax + 220.0, Ay + 640.0, Az + 22.0}, {220, 160, 44}, Stone, true, FRotator(0, -24.0, 8.0));
        SpawnBox(World, Cube, {Ax - 80.0, Ay + 1280.0, Az + 16.0}, {300, 140, 32}, Concrete, true, FRotator(0, 32.0, 0));
        // Partial upper span across the alley
        SpawnBox(World, Cube, {Ax, Ay + 900.0, Az + 780.0}, {900, 80, 36}, Steel);
        SpawnBox(World, Cube, {Ax + 260.0, Ay - 1450.0, Az + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Ax + 260.0, Ay - 1450.0, Az + 100.0}, {36, 36, 36}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Ax + 260.0, Ay - 1450.0, Az + 145.0}, {0, -90, 0}, TEXT("SPECIMEN 16: COLLAPSED STACK FRAGMENT (1 KG) [K]"), 10.f);
        SpawnLamp(World, {Ax, Ay, Az + 900.0}, 2400.f, 2.6f);
        SpawnLabel(World, {Ax - 420.0, Ay - 1700.0, Az + 280.0}, {0, -90, 0}, TEXT("COLLAPSED STACK ALLEY  /  +2.0 M"), 18.f);
    }


    // 8f16. CORE-005-Y: Site #25 MOUNTAIN STREAM CROSSING (+8000, -40000, Z = +300 cm) - Rocky mountain stream (HISM-batched)
    {
        const double Sx = 8000.0, Sy = -40000.0, Sz = 300.0;
        // Stream bed running north-south, open at the south approach
        SpawnBox(World, Cube, {Sx, Sy, Sz - 40.0}, {900, 4200, 36}, Stone);
        // Raised banks
        SpawnBox(World, Cube, {Sx - 780.0, Sy, Sz + 40.0}, {520, 4000, 120}, Concrete);
        SpawnBox(World, Cube, {Sx + 780.0, Sy, Sz + 40.0}, {520, 4000, 120}, Concrete);
        // Stepped rock shelves along the stream
        for (int32 i = -3; i <= 3; ++i)
        {
            const double Ry = Sy + i * 480.0;
            SpawnBox(World, Cube, {Sx - 280.0, Ry, Sz + 10.0 + (i + 3) * 8.0}, {180, 220, 50}, Stone, true, FRotator(0, i * 12.0, 0));
            SpawnBox(World, Cube, {Sx + 300.0, Ry + 140.0, Sz + 16.0}, {150, 180, 44}, Stone, true, FRotator(0, -i * 9.0, 0));
        }
        // Low crossing bridge
        SpawnBox(World, Cube, {Sx, Sy + 200.0, Sz + 150.0}, {1700, 220, 28}, Steel);
        SpawnBox(World, Cube, {Sx - 700.0, Sy + 200.0, Sz + 70.0}, {80, 80, 160}, Concrete);
        SpawnBox(World, Cube, {Sx + 700.0, Sy + 200.0, Sz + 70.0}, {80, 80, 160}, Concrete);
        // Specimen #17 on the west bank near the south approach
        SpawnBox(World, Cube, {Sx - 620.0, Sy - 1450.0, Sz + 110.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Sx - 620.0, Sy - 1450.0, Sz + 168.0}, {36, 36, 36}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Sx - 620.0, Sy - 1450.0, Sz + 214.0}, {0, -90, 0}, TEXT("SPECIMEN 17: STREAM STONE (1 KG) [K]"), 10.f);
        SpawnLamp(World, {Sx, Sy, Sz + 700.0}, 2400.f, 2.6f);
        SpawnLabel(World, {Sx - 500.0, Sy - 1750.0, Sz + 280.0}, {0, -90, 0}, TEXT("MOUNTAIN STREAM CROSSING  /  +3.0 M"), 18.f);
    }


    // 8f17. CORE-005-Z: Site #26 ROCKET FUEL DEPOT (-28000, +40000, Z = +400 cm) - Roadside rocket fuel station (HISM-batched)
    {
        const double Dx = -28000.0, Dy = 40000.0, Dz = 400.0;
        SpawnBox(World, Cube, {Dx, Dy, Dz - 22.0}, {3200, 2800, 44}, Concrete);
        // Canopy over the pumps
        for (int32 i = -1; i <= 1; ++i)
        {
            SpawnBox(World, Cube, {Dx + i * 700.0, Dy + 200.0, Dz + 520.0}, {70, 70, 1040}, Steel);
        }
        SpawnBox(World, Cube, {Dx, Dy + 200.0, Dz + 1060.0}, {2200, 1400, 36}, Concrete);
        // Fuel pumps
        for (int32 i = -1; i <= 1; ++i)
        {
            SpawnBox(World, Cube, {Dx + i * 620.0, Dy + 200.0, Dz + 70.0}, {90, 70, 140}, Steel);
            SpawnBox(World, Cube, {Dx + i * 620.0, Dy + 200.0, Dz + 150.0}, {110, 50, 28}, Concrete);
        }
        // Station building behind the canopy
        SpawnBox(World, Cube, {Dx, Dy + 1100.0, Dz + 280.0}, {1800, 520, 560}, Stone);
        SpawnBox(World, Cube, {Dx, Dy + 820.0, Dz + 220.0}, {420, 40, 360}, Steel);
        // Upright rocket display beside the station
        SpawnBox(World, Cube, {Dx + 1200.0, Dy - 200.0, Dz + 420.0}, {140, 140, 840}, Steel);
        SpawnBox(World, Cube, {Dx + 1200.0, Dy - 200.0, Dz + 900.0}, {90, 90, 180}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnBox(World, Cube, {Dx + 1200.0, Dy - 200.0, Dz + 40.0}, {260, 260, 80}, Concrete);
        // Specimen #18 near the south approach
        SpawnBox(World, Cube, {Dx + 260.0, Dy - 1150.0, Dz + 42.0}, {60, 60, 84}, Steel);
        SpawnBox(World, Cube, {Dx + 260.0, Dy - 1150.0, Dz + 100.0}, {36, 36, 36}, Concrete, true, FRotator(0, 45.0, 0));
        SpawnLabel(World, {Dx + 260.0, Dy - 1150.0, Dz + 145.0}, {0, -90, 0}, TEXT("SPECIMEN 18: ROCKET FUEL COUPLING (1 KG) [K]"), 10.f);
        SpawnLamp(World, {Dx, Dy + 200.0, Dz + 900.0}, 2400.f, 2.6f);
        SpawnLabel(World, {Dx - 700.0, Dy - 1200.0, Dz + 280.0}, {0, -90, 0}, TEXT("ROCKET FUEL DEPOT  /  +4.0 M"), 18.f);
    }


    // CORE-006-F: one broken workbench in Lab 01, clear of the authoritative rail.
    {
        const double Wx = 120.0, Wy = -250.0, Wz = 0.0;
        SpawnBox(World, Cube, {Wx, Wy, Wz + 42.0}, {160, 70, 84}, Steel);
        SpawnBox(World, Cube, {Wx, Wy, Wz + 90.0}, {176, 82, 12}, Wood);
        SpawnLabel(World, {Wx, Wy, Wz + 140.0}, {0, -90, 0}, TEXT("WORKBENCH  [K]"), 12.f);
    }

    // CORE-006-A: finite resource nodes at existing sites, clear of specimen plinths.
    {
        struct FNodeVisual { double X, Y, Z; int32 Kind; const TCHAR* Label; };
        const FNodeVisual Nodes[] = {
            { 46000.0, 25800.0, 200.0, 0, TEXT("RN-SCRAP-01  SCRAP METAL  [K]") },
            { 7220.0, -38200.0, 400.0, 1, TEXT("RN-STONE-01  STONE  [K]") },
            { -29300.0, 40600.0, 400.0, 2, TEXT("RN-CELL-01  ENERGY CELLS  [K]") },
            { -44000.0, 0.0, SampleTerrainHeightCm(-44000.0, 0.0), 0, TEXT("RN-SCRAP-02  SCRAP METAL  [K]") },
        };
        for (const FNodeVisual& N : Nodes)
        {
            if (N.Kind == 0)
            {
                SpawnBox(World, Cube, {N.X, N.Y, N.Z + 40.0}, {150, 110, 80}, Steel, true, FRotator(0, 18.0, 0));
                SpawnBox(World, Cube, {N.X + 55.0, N.Y + 40.0, N.Z + 100.0}, {80, 60, 46}, Steel, true, FRotator(0, -22.0, 12.0));
            }
            else if (N.Kind == 1)
            {
                SpawnBox(World, Cube, {N.X, N.Y, N.Z + 50.0}, {160, 130, 100}, Stone, true, FRotator(0, 14.0, 0));
                SpawnBox(World, Cube, {N.X - 70.0, N.Y + 55.0, N.Z + 32.0}, {90, 70, 64}, Stone, true, FRotator(0, -30.0, 0));
            }
            else
            {
                SpawnBox(World, Cube, {N.X, N.Y, N.Z + 70.0}, {70, 70, 140}, Steel);
                SpawnBox(World, Cube, {N.X, N.Y, N.Z + 152.0}, {42, 42, 24}, Concrete);
            }
            SpawnLabel(World, {N.X, N.Y, N.Z + 210.0}, {0, -90, 0}, N.Label, 14.f);
        }
    }

    // 8g. CORE-005-I: 10 Discoverable Scientific Survey Terminals (all HISM-batched) & Ambient Graphite Dust Weather
    {
        for (int32 i = 0; i < UE_ARRAY_COUNT(Landmarks); ++i)
        {
            const FVector Ft = GetFastTravelLocationCm(i);
            const FVector Ped(Ft.X + 220.0, Ft.Y + 140.0, Ft.Z - 95.0);
            SpawnBox(World, Cube, {Ped.X, Ped.Y, Ped.Z + 55.0}, {46, 38, 110}, Steel);
            SpawnBox(World, Cube, {Ped.X, Ped.Y, Ped.Z + 114.0}, {60, 44, 12}, Concrete, true, FRotator(-24.0, 0.0, 0.0));
            const FString Tag = FString::Printf(TEXT("SURVEY LOG %02d [J]"), i + 1);
            SpawnLabel(World, {Ped.X, Ped.Y, Ped.Z + 160.0}, {0, 180, 0}, *Tag, 11.f);
        }

        // Single HISM for 48 strictly achromatic drifting graphite dust motes
        if (GStream.TerrainHost.IsValid() && GStream.TerrainRoot.IsValid())
        {
            auto* Dust = NewObject<UHierarchicalInstancedStaticMeshComponent>(GStream.TerrainHost.Get());
            Dust->SetMobility(EComponentMobility::Movable);
            Dust->SetStaticMesh(Cube);
            if (Concrete) Dust->SetMaterial(0, Concrete);
            Dust->SetCastShadow(false);
        Dust->SetCullDistances(0, 4500);
            Dust->bAffectDistanceFieldLighting = false;
            Dust->bAffectDynamicIndirectLighting = false;
            Dust->SetSimulatePhysics(false);
            Dust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Dust->SetupAttachment(GStream.TerrainRoot.Get());
            GStream.TerrainHost->AddInstanceComponent(Dust);
            Dust->RegisterComponent();
            GStream.DustISM = Dust;
            GStream.DustOffsets.Reserve(48);
            TArray<FTransform> InitXforms;
            InitXforms.Reserve(48);
            for (int32 D = 0; D < 48; ++D)
            {
                const uint32 H = HashCombine(GetTypeHash(D * 2654435761u), GetTypeHash(D * 2246822519u));
                const double Ox = double(int32(H % 2400) - 1200);
                const double Oy = double(int32((H >> 10) % 2400) - 1200);
                const double Oz = double(int32((H >> 20) % 600) - 100);
                GStream.DustOffsets.Add(FVector(Ox, Oy, Oz));
                const double Sc = 0.032 + 0.025 * double(D % 3);
                InitXforms.Add(FTransform(FRotator::ZeroRotator, FVector(Ox, Oy, Oz + 200.0), FVector(Sc, Sc, Sc)));
            }
            for (const FTransform& Xf : InitXforms) { Dust->AddInstance(Xf, true); }
        }
    }

    // 9. Horizon Megastructure Spires around R = 148 m
    for (int32 Index = 0; Index < 8; ++Index)
    {
        const double Angle = (Index * 2.0 * PI) / 8.0 + 0.28;
        const double Px = 14800.0 * FMath::Cos(Angle);
        const double Py = 14800.0 * FMath::Sin(Angle);
        const double Gz = SampleTerrainHeightCm(Px, Py);
        const double Height = 3600.0 + (Index % 3) * 950.0;
        const double YawDeg = FMath::RadiansToDegrees(Angle) + 90.0;
        SpawnBox(World, Cube, {Px, Py, Gz + Height * 0.42}, {320, 140, Height}, Stone, true, FRotator(0, YawDeg, 0));
        if (Index % 2 == 0)
        {
            SpawnBox(World, Cube, {Px, Py, Gz + Height * 0.78}, {960, 110, 140}, Steel, true, FRotator(0, YawDeg, 0));
        }
    }
}

FString GetBiomeName(double X, double Y)
{
    const double CanyonCenterX = 13000.0 + 750.0 * FMath::Sin(Y * 0.00022);
    if (FMath::Abs(X - CanyonCenterX) < 3200.0) return TEXT("RIFT CANYON");
    if (X > 5500.0) return TEXT("GRAPHITE DUNES");
    if (X < -12000.0) return TEXT("FRACTURED BADLANDS");
    return TEXT("GRAPHITE BASIN");
}

int32 GetWaypointCount() { return UE_ARRAY_COUNT(Landmarks); }

FString GetWaypointName(int32 Index)
{
    const int32 Safe = ((Index % UE_ARRAY_COUNT(Landmarks)) + UE_ARRAY_COUNT(Landmarks)) % UE_ARRAY_COUNT(Landmarks);
    return Landmarks[Safe].Name;
}

FVector GetWaypointLocationCm(int32 Index)
{
    const int32 Safe = ((Index % UE_ARRAY_COUNT(Landmarks)) + UE_ARRAY_COUNT(Landmarks)) % UE_ARRAY_COUNT(Landmarks);
    const double X = Landmarks[Safe].X;
    const double Y = Landmarks[Safe].Y;
    return FVector(X, Y, SampleTerrainHeightCm(X, Y) + 350.0);
}

FString FormatWaypointText(int32 Index, const FVector& PlayerLocationCm)
{
    const int32 Safe = ((Index % UE_ARRAY_COUNT(Landmarks)) + UE_ARRAY_COUNT(Landmarks)) % UE_ARRAY_COUNT(Landmarks);
    const double Dx = Landmarks[Safe].X - PlayerLocationCm.X;
    const double Dy = Landmarks[Safe].Y - PlayerLocationCm.Y;
    const double DistM = FMath::Sqrt(Dx * Dx + Dy * Dy) * 0.01;
    const double Bearing = FMath::RadiansToDegrees(FMath::Atan2(Dy, Dx));
    return FString::Printf(TEXT("%s  %.0f m %s"), Landmarks[Safe].Name, DistM, CardinalFromYaw(Bearing));
}

const TCHAR* GetAtmosphereName(int32 PresetIndex)
{
    switch (((PresetIndex % 3) + 3) % 3)
    {
    case 1: return TEXT("LOW RAKING SHADOWS");
    case 2: return TEXT("DEEP ARCHIVE MIST");
    default: return TEXT("HIGH DRAFTING");
    }
}

void ApplyAtmospherePreset(int32 PresetIndex, UDirectionalLightComponent* Sun)
{
    const int32 Mode = ((PresetIndex % 3) + 3) % 3;
    FRotator SunRot(-57.0, -28.0, 0.0);
    float SunInt = 1.45f;
    float FogTone = 0.56f;
    float FogDens = 0.0014f;
    if (Mode == 1)
    {
        SunRot = FRotator(-18.0, -58.0, 0.0);
        SunInt = 1.85f;
        FogTone = 0.42f;
        FogDens = 0.0018f;
    }
    else if (Mode == 2)
    {
        SunRot = FRotator(-72.0, -15.0, 0.0);
        SunInt = 0.95f;
        FogTone = 0.68f;
        FogDens = 0.0032f;
    }
    if (Sun)
    {
        if (AActor* Owner = Sun->GetOwner()) Owner->SetActorRotation(SunRot);
        Sun->SetIntensity(SunInt);
        Sun->SetLightColor(FLinearColor(1.f, 1.f, 1.f));
    }
    if (GStream.FogComp.IsValid())
    {
        GStream.FogComp->SetFogInscatteringColor(FLinearColor(FogTone, FogTone, FogTone));
        GStream.FogComp->SetDirectionalInscatteringColor(FLinearColor::Black);
        GStream.FogComp->SetFogDensity(FogDens);
    }
}

bool IsSiteDiscovered(int32 Index)
{
    return GStream.DiscoveredSites.Contains(Index);
}

FString GetNearestUnsurveyedSummary(const FVector& LocationCm)
{
    int32 Best = -1;
    double BestDist = TNumericLimits<double>::Max();
    for (int32 i = 0; i < UE_ARRAY_COUNT(Landmarks); ++i)
    {
        if (IsSiteDiscovered(i)) continue;
        const double Dist = FVector2D::Distance(FVector2D(LocationCm.X, LocationCm.Y), FVector2D(Landmarks[i].X, Landmarks[i].Y));
        if (Dist < BestDist)
        {
            BestDist = Dist;
            Best = i;
        }
    }
    if (Best < 0) return TEXT("NEAREST UNSURVEYED: NONE");
    return FString::Printf(TEXT("NEAREST UNSURVEYED: %s  %.0f m"), Landmarks[Best].Name, BestDist * 0.01);
}

int32 GetInstancedBatchCount() { return GStream.StaticBatches.Num(); }
int32 GetTotalStaticInstances() { return GStream.TotalStaticInstances; }

FVector GetFastTravelLocationCm(int32 SiteIndex)
{
    const int32 Safe = ((SiteIndex % UE_ARRAY_COUNT(Landmarks)) + UE_ARRAY_COUNT(Landmarks)) % UE_ARRAY_COUNT(Landmarks);
    switch (Safe)
    {
    case 0: return FVector(-335.0, -180.0, 94.0);             // LAB 01
    case 1: return FVector(-4200.0, 1000.0, SampleTerrainHeightCm(-4200.0, 1000.0) + 110.0);
    case 2: return FVector(-2200.0, 7800.0, SampleTerrainHeightCm(-2200.0, 7800.0) + 120.0);
    case 3: return FVector(-3600.0, -7200.0, SampleTerrainHeightCm(-3600.0, -7200.0) + 110.0);
    case 4: return FVector(-2200.0, 17650.0, 580.0);          // ARCHIVE VAULT aisle
    case 5: return FVector(-9800.0, 1200.0, 220.0);           // CONTAINMENT ROTUNDA 03
    case 6: return FVector(-43400.0, 0.0, 440.0);             // FAR WEST BEACON
    case 7: return FVector(11000.0, 0.0, 280.0);              // RIFT CANYON BRIDGE
    case 8: return FVector(-21200.0, -11000.0, 1750.0);       // BADLANDS OBSERVATORY deck
    case 9: return FVector(-2200.0, 30750.0, 580.0);          // NORTH POLAR RELAY plaza
    case 10: return FVector(-14500.0, 15900.0, 3480.0 + 100.0); // INFINITE ARCHIVE SPIRE summit
    case 11: return FVector(12750.0, -11000.0, -1350.0 + 100.0); // BASALT CAVERN GROTTO
    case 12: return FVector(-24950.0, 9000.0, -850.0 + 100.0); // SUNKEN SEISMIC VAULT
    case 13: return FVector(-8000.0, -24200.0, 4200.0 + 100.0); // APEX PANORAMA OVERLOOK
    case 14: return FVector(15400.0, 15500.0, 1200.0 + 100.0); // VAULTED DRAFTING GALLERY
    case 15: return FVector(21200.0, -19500.0, 2600.0 + 100.0); // CANTILEVER ARCHIVE CITADEL
    case 16: return FVector(-26750.0, -22000.0, 1800.0 + 100.0); // MONOLITH PENDULUM ROTUNDA
    case 17: return FVector(18800.0, 25500.0, -600.0 + 100.0); // SUBTERRANEAN CATWALK CONCOURSE
    case 18: return FVector(33000.0, 7900.0, 300.0 + 100.0); // GANTRY DRYDOCK SLIP
    case 19: return FVector(-36000.0, 19850.0, 800.0 + 100.0); // GRAPHITE GEARWORKS HALL
    case 20: return FVector(8000.0, 34450.0, 500.0 + 100.0); // VAULTED ARCHIVE READING ROOM
    case 21: return FVector(42000.0, -23550.0, 400.0 + 100.0); // ANNULAR CONTROL GALLERY
    case 22: return FVector(-46000.0, -15550.0, 600.0 + 100.0); // TERRACED SPECIMEN LABORATORY
    case 23: return FVector(46000.0, 22450.0, 200.0 + 100.0); // COLLAPSED STACK ALLEY
    case 24: return FVector(8000.0, -41550.0, 300.0 + 100.0); // MOUNTAIN STREAM CROSSING
    case 25: return FVector(-28000.0, 38650.0, 400.0 + 100.0); // ROCKET FUEL DEPOT
    default: return FVector(-335.0, -180.0, 94.0);
    }
}

namespace
{
constexpr const TCHAR* SurveyLogBodies[] = {
    TEXT("LOG 01 / LAB 01: Primary fixed-point 1 kHz authoritative inertia rail calibrated. Zero Chaos drift confirmed across 10,000 ticks."),
    TEXT("LOG 02 / MONOLITH ARRAY: Nine drafted basalt-graphite resonance pillars aligned to the basin datum. Acoustic echoes decay in 1.4 s."),
    TEXT("LOG 03 / OBSERVATION RIDGE: +10 m elevated geodetic benchmark. Clear sightline across Basin, West Portal, and North Vault."),
    TEXT("LOG 04 / FIELD STATION 02: Outdoor authoritative test rail synchronized directly with CORE simulation host under open sky."),
    TEXT("LOG 05 / ARCHIVE VAULT: Ribbed concrete specimen gallery storing 48 baseline graphite reference artifacts and survey plates."),
    TEXT("LOG 06 / CONTAINMENT ROTUNDA 03: Octagonal five-ring core housing drafting consoles and elevated catwalk link to Monolith Array."),
    TEXT("LOG 07 / FAR WEST BEACON: 440 m outer-expanse streaming verification spire. Terrain chunks recycle smoothly within 25-chunk bound."),
    TEXT("LOG 08 / RIFT CANYON OUTPOST: -13.5 m dry tectonic trench spanned by 94 m suspension truss bridge and 3-flight switchback descent."),
    TEXT("LOG 09 / BADLANDS OBSERVATORY: +16.5 m cantilevered spire overlooking terraced Fractured Badlands mesa strata."),
    TEXT("LOG 10 / NORTH POLAR RELAY: +320 m N 48 m transmission mast linked underground via the 107 m Subterranean Archive Transit Conduit."),
    TEXT("LOG 11 / INFINITE ARCHIVE SPIRE: Five-tier +30 m vertical concrete atrium housing upper geodetic sky-bridge and archive galleries."),
    TEXT("LOG 12 / BASALT CAVERN GROTTO: Stepped overhang cavern carved at -13.5 m into the east Rift Canyon wall; rich in 2 kg dense basalt cores."),
    TEXT("LOG 13 / SUNKEN SEISMIC VAULT: Recessed -8.5 m concrete baffle basin in the NW Badlands monitoring deep crust inertial stability."),
    TEXT("LOG 14 / APEX PANORAMA OVERLOOK: +42 m southern high-altitude vista deck framing Lab 01, Rift Canyon, Badlands, and Polar Relay."),
    TEXT("LOG 15 / VAULTED DRAFTING GALLERY: Seven-bay cathedral-scale brutalist drafting hall with suspended steel inspection catwalk and 1 kg prism."),
    TEXT("LOG 16 / CANTILEVER ARCHIVE CITADEL: Twin-tower SE brutalist megastructure joined by a 36 m suspended steel sky-catwalk and 2 kg calibration weight."),
    TEXT("LOG 17 / MONOLITH PENDULUM ROTUNDA: Octagonal SW metrology pavilion housing a 14 m suspended steel calibration pendulum and 1 kg reference mass."),
    TEXT("LOG 18 / SUBTERRANEAN CATWALK CONCOURSE: Sunken NE concourse with twin parallel elevated steel catwalks beneath rhythmic overhead acoustic ribs and a 2 kg inertial slug."),
    TEXT("LOG 19 / GANTRY DRYDOCK SLIP: East shipyard drydock with a stepped hull cradle, twin lattice gantry towers and an overhead crane beam carrying a 2 kg keel block."),
    TEXT("LOG 20 / GRAPHITE GEARWORKS HALL: Northwest machine hall with a large drive gear, a meshing pinion, overhead pipe runs and a 1 kg gearworks pinion."),
    TEXT("LOG 21 / VAULTED ARCHIVE READING ROOM: North reading room with arched ribs, tall archive stacks on both sides of the aisle, reading tables and a 1 kg folio."),
    TEXT("LOG 22 / ANNULAR CONTROL GALLERY: Southeast circular control room with a ring of operator consoles, an upper gallery, a suspended central core and a 1 kg core sample."),
    TEXT("LOG 23 / TERRACED SPECIMEN LABORATORY: Southwest laboratory with a central stair, side work benches, bookshelf stacks and a 1 kg sample slide."),
    TEXT("LOG 24 / COLLAPSED STACK ALLEY: Northeast ruined street with stacked broken floors, fallen slabs and a 1 kg stack fragment."),
    TEXT("LOG 25 / MOUNTAIN STREAM CROSSING: Southern rocky stream with stepped stones, raised banks, a low crossing bridge and a 1 kg stream stone."),
    TEXT("LOG 26 / ROCKET FUEL DEPOT: Northern roadside fuel station with a pump canopy, a station building, an upright rocket display and a 1 kg fuel coupling."),
};
} // namespace

bool ReadNearestSurveyLog(const FVector& PlayerLocationCm, FString& OutTitle, FString& OutBody)
{
    int32 BestIdx = 0;
    double BestDist = TNumericLimits<double>::Max();
    for (int32 i = 0; i < UE_ARRAY_COUNT(Landmarks); ++i)
    {
        const double D = FVector2D::Distance(FVector2D(PlayerLocationCm.X, PlayerLocationCm.Y),
            FVector2D(Landmarks[i].X, Landmarks[i].Y));
        if (D < BestDist) { BestDist = D; BestIdx = i; }
    }
    GStream.LoggedTerminals.Add(BestIdx);
    OutTitle = FString::Printf(TEXT("SCIENTIFIC SURVEY LOG %02d / %s"), BestIdx + 1, Landmarks[BestIdx].Name);
    OutBody = SurveyLogBodies[BestIdx];
    return true;
}

int32 GetLoggedTerminalCount() { return GStream.LoggedTerminals.Num(); }
int32 GetTotalTerminalCount() { return UE_ARRAY_COUNT(Landmarks); }
int32 GetAmbientDustCount() { return GStream.DustISM.IsValid() ? GStream.DustISM->GetInstanceCount() : 0; }

void UpdateAmbientDust(const FVector& PlayerLocationCm, double DeltaSeconds)
{
    if (!GStream.DustISM.IsValid() || GStream.DustOffsets.Num() == 0) return;
    GStream.DustClock += DeltaSeconds;
    const bool bOut = IsOutdoors(PlayerLocationCm);
    GStream.DustISM->SetVisibility(bOut);
    if (!bOut) return;

    TArray<FTransform> Xforms;
    Xforms.SetNumUninitialized(GStream.DustOffsets.Num());
    for (int32 i = 0; i < GStream.DustOffsets.Num(); ++i)
    {
        FVector& Off = GStream.DustOffsets[i];
        Off.X += DeltaSeconds * (45.0 + 18.0 * (i % 3));
        Off.Y += DeltaSeconds * (16.0 * FMath::Sin(GStream.DustClock * 0.4 + i));
        if (Off.X > 1200.0) Off.X -= 2400.0;
        if (Off.Y > 1200.0) Off.Y -= 2400.0;
        if (Off.Y < -1200.0) Off.Y += 2400.0;
        const double FloatZ = 35.0 * FMath::Sin(GStream.DustClock * 0.9 + i * 0.7);
        const FVector Pos(PlayerLocationCm.X + Off.X, PlayerLocationCm.Y + Off.Y, PlayerLocationCm.Z + Off.Z + FloatZ);
        const double Sc = 0.032 + 0.025 * double(i % 3);
        Xforms[i] = FTransform(FRotator(0.0, GStream.DustClock * 18.0 + i * 23.0, 0.0), Pos, FVector(Sc, Sc, Sc));
    }
    GStream.DustISM->BatchUpdateInstancesTransforms(0, Xforms, true, true, true);
}

uint32 GetDiscoveredSitesMask()
{
    uint32 M = 0;
    for (int32 Idx : GStream.DiscoveredSites) if (Idx >= 0 && Idx < 31) M |= (1u << Idx);
    return M;
}

uint32 GetLoggedTerminalsMask()
{
    uint32 M = 0;
    for (int32 Idx : GStream.LoggedTerminals) if (Idx >= 0 && Idx < 31) M |= (1u << Idx);
    return M;
}

void RestoreSurveyMasks(uint32 DiscoveredMask, uint32 LoggedMask)
{
    GStream.DiscoveredSites.Empty();
    GStream.LoggedTerminals.Empty();
    for (int32 i = 0; i < UE_ARRAY_COUNT(Landmarks); ++i)
    {
        if (DiscoveredMask & (1u << i)) GStream.DiscoveredSites.Add(i);
        if (LoggedMask & (1u << i)) GStream.LoggedTerminals.Add(i);
    }
}

namespace
{
struct FFieldSpecimen
{
    const TCHAR* Name;
    double X, Y, MassKg;
};
constexpr FFieldSpecimen FieldSpecimens[] = {
    { TEXT("BASALT CAVERN CORE"),   13450.0, -11000.0, 2.0 },
    { TEXT("RIFT CANYON STRATA"),   13000.0,   -450.0, 1.0 },
    { TEXT("BADLANDS MESA SAMPLE"),-20750.0, -11000.0, 2.0 },
    { TEXT("POLAR RELAY ALLOY"),    -2200.0,  31450.0, 1.0 },
    { TEXT("ARCHIVE SPIRE PLATE"), -14500.0,  16250.0, 2.0 },
    { TEXT("SEISMIC RESONATOR CORE"), -24500.0,  9000.0, 2.0 },
    { TEXT("GRAPHITE DRAFTING PRISM"), 16950.0, 15500.0, 1.0 },
    { TEXT("CITADEL CALIBRATION WEIGHT"), 22350.0, -19500.0, 2.0 },
    { TEXT("PENDULUM CALIBRATION MASS"), -26420.0, -22000.0, 1.0 },
    { TEXT("CONCOURSE INERTIAL SLUG"), 19200.0, 25500.0, 2.0 },
    { TEXT("DRYDOCK KEEL BLOCK"), 32700.0, 10000.0, 2.0 },
    { TEXT("GEARWORKS PINION"), -35720.0, 20300.0, 1.0 },
    { TEXT("READING ROOM FOLIO"), 8260.0, 34550.0, 1.0 },
    { TEXT("CONTROL GALLERY CORE SAMPLE"), 42260.0, -23450.0, 1.0 },
    { TEXT("LABORATORY SAMPLE SLIDE"), -45740.0, -15450.0, 1.0 },
    { TEXT("COLLAPSED STACK FRAGMENT"), 46260.0, 22550.0, 1.0 },
    { TEXT("STREAM STONE"), 7380.0, -41450.0, 1.0 },
    { TEXT("ROCKET FUEL COUPLING"), -27740.0, 38850.0, 1.0 },
};
} // namespace

bool TryCollectNearestSpecimen(const FVector& PlayerLocationCm, FString& OutName, double& OutMassKg)
{
    int32 Best = -1;
    double BestDist = 2200.0; // within 22 m of specimen plinth
    for (int32 i = 0; i < UE_ARRAY_COUNT(FieldSpecimens); ++i)
    {
        const double D = FVector2D::Distance(FVector2D(PlayerLocationCm.X, PlayerLocationCm.Y),
            FVector2D(FieldSpecimens[i].X, FieldSpecimens[i].Y));
        if (D < BestDist) { BestDist = D; Best = i; }
    }
    if (Best < 0) return false;
    GStream.CollectedSpecimens.Add(Best);
    GStream.CarriedSpecimenIdx = Best;
    OutName = FieldSpecimens[Best].Name;
    OutMassKg = FieldSpecimens[Best].MassKg;
    return true;
}

int32 GetCollectedSpecimenCount() { return GStream.CollectedSpecimens.Num(); }
int32 GetTotalSpecimenCount() { return UE_ARRAY_COUNT(FieldSpecimens); }
FString GetCarriedSpecimenName()
{
    return (GStream.CarriedSpecimenIdx >= 0 && GStream.CarriedSpecimenIdx < UE_ARRAY_COUNT(FieldSpecimens))
        ? FString(FieldSpecimens[GStream.CarriedSpecimenIdx].Name) : TEXT("NONE");
}
double GetCarriedSpecimenMassKg()
{
    return (GStream.CarriedSpecimenIdx >= 0 && GStream.CarriedSpecimenIdx < UE_ARRAY_COUNT(FieldSpecimens))
        ? FieldSpecimens[GStream.CarriedSpecimenIdx].MassKg : 0.0;
}

uint32 GetCollectedSpecimensMask()
{
    uint32 M = 0;
    for (int32 Idx : GStream.CollectedSpecimens) { if (Idx >= 0 && Idx < 32) M |= (1u << Idx); }
    return M;
}
int32 GetCarriedSpecimenIndex() { return GStream.CarriedSpecimenIdx; }
void RestoreSpecimenState(uint32 CollectedMask, int32 CarriedIdx)
{
    GStream.CollectedSpecimens.Empty();
    for (int32 i = 0; i < UE_ARRAY_COUNT(FieldSpecimens); ++i)
    {
        if (CollectedMask & (1u << i)) GStream.CollectedSpecimens.Add(i);
    }
    GStream.CarriedSpecimenIdx = (CarriedIdx >= 0 && CarriedIdx < UE_ARRAY_COUNT(FieldSpecimens)) ? CarriedIdx : -1;
}

FString GetSpecimenNameByIndex(int32 Index)
{
    return (Index >= 0 && Index < UE_ARRAY_COUNT(FieldSpecimens)) ? FString(FieldSpecimens[Index].Name) : TEXT("UNKNOWN");
}
double GetSpecimenMassByIndex(int32 Index)
{
    return (Index >= 0 && Index < UE_ARRAY_COUNT(FieldSpecimens)) ? FieldSpecimens[Index].MassKg : 0.0;
}
bool IsSpecimenCollected(int32 Index) { return GStream.CollectedSpecimens.Contains(Index); }

FString GetNearestUncollectedSpecimenSummary(const FVector& LocationCm)
{
    int32 Best = -1;
    double BestDist = TNumericLimits<double>::Max();
    for (int32 i = 0; i < UE_ARRAY_COUNT(FieldSpecimens); ++i)
    {
        if (IsSpecimenCollected(i)) continue;
        const double Dist = FVector2D::Distance(FVector2D(LocationCm.X, LocationCm.Y), FVector2D(FieldSpecimens[i].X, FieldSpecimens[i].Y));
        if (Dist < BestDist)
        {
            BestDist = Dist;
            Best = i;
        }
    }
    if (Best < 0) return TEXT("NEAREST UNCOLLECTED SPECIMEN: NONE");
    return FString::Printf(TEXT("NEAREST UNCOLLECTED SPECIMEN: %s  %.0f m"), FieldSpecimens[Best].Name, BestDist * 0.01);
}
void MarkSpecimenMeasured(int32 Index, double /*MeasuredMassKg*/)
{
    if (Index >= 0 && Index < UE_ARRAY_COUNT(FieldSpecimens)) GStream.MeasuredSpecimens.Add(Index);
    if (GStream.MeasuredSpecimens.Num() > 0) GStream.bWaterRecipeUnlocked = true;
}
bool IsSpecimenMeasured(int32 Index) { return GStream.MeasuredSpecimens.Contains(Index); }
int32 GetMeasuredSpecimenCount() { return GStream.MeasuredSpecimens.Num(); }

double UpdateVisualSunCycle(UDirectionalLightComponent* Sun, double PhaseRad)
{
    const double Wave = 0.5 - 0.5 * FMath::Cos(PhaseRad);
    const double Pitch = FMath::Lerp(-18.0, -66.0, Wave);
    const double Yaw = -35.0 + FMath::Sin(PhaseRad * 0.5) * 28.0;
    if (Sun)
    {
        Sun->SetWorldRotation(FRotator(Pitch, Yaw, 0.0));
        Sun->SetLightColor(FLinearColor::White);
        Sun->SetIntensity(static_cast<float>(FMath::Lerp(3.2, 5.4, Wave)));
    }
    if (GStream.FogComp.IsValid())
    {
        GStream.FogComp->SetFogDensity(static_cast<float>(FMath::Lerp(0.00055, 0.00018, Wave)));
        GStream.FogComp->SetFogInscatteringColor(FLinearColor(0.55f, 0.55f, 0.55f, 1.0f));
    }
    return Pitch;
}

namespace
{
enum class ENodeResource : uint8 { ScrapMetal = 0, Stone = 1, EnergyCell = 2 };
struct FResourceNode
{
    const TCHAR* Id;
    const TCHAR* ResourceName;
    ENodeResource Kind;
    double X, Y;
    int32 Yield;
};
constexpr FResourceNode ResourceNodes[] = {
    { TEXT("RN-SCRAP-01"), TEXT("SCRAP METAL"), ENodeResource::ScrapMetal, 46000.0, 25800.0, 1 },
    { TEXT("RN-STONE-01"), TEXT("STONE"), ENodeResource::Stone, 7220.0, -38200.0, 1 },
    { TEXT("RN-CELL-01"), TEXT("ENERGY CELLS"), ENodeResource::EnergyCell, -29300.0, 40600.0, 1 },
    // CORE-006-B: extra scrap node at Far West Beacon so an over-capacity pickup can be rejected on a real node.
    { TEXT("RN-SCRAP-02"), TEXT("SCRAP METAL"), ENodeResource::ScrapMetal, -44000.0, 0.0, 1 },
};
constexpr double ResourceUnitMassKg[] = { 2.0, 3.0, 1.0 }; // scrap, stone, energy cell
constexpr double CarryCapacityKg = 6.0;
constexpr double DropRecoverRadiusCm = 450.0;
constexpr double DropMergeRadiusCm = 180.0;

int32* InventorySlot(int32 Kind)
{
    switch (Kind)
    {
    case 0: return &GStream.ScrapMetalCount;
    case 1: return &GStream.StoneResourceCount;
    case 2: return &GStream.EnergyCellCount;
    default: return nullptr;
    }
}

int32 KindIndex(ENodeResource Kind) { return static_cast<int32>(Kind); }

double CarriedMassKg()
{
    return GStream.ScrapMetalCount * ResourceUnitMassKg[0]
        + GStream.StoneResourceCount * ResourceUnitMassKg[1]
        + GStream.EnergyCellCount * ResourceUnitMassKg[2];
}

bool CanAddToInventory(int32 Kind, int32 Count)
{
    if (Kind < 0 || Kind > 2 || Count <= 0) return false;
    return CarriedMassKg() + ResourceUnitMassKg[Kind] * Count <= CarryCapacityKg + 0.001;
}

void RefreshDroppedVisual(FStreamState::FDroppedResourcePile& Pile)
{
    UWorld* World = GStream.World.Get();
    UStaticMesh* Cube = GStream.Cube.Get();
    if (!World || !Cube) return;
    if (AActor* Existing = Pile.Visual.Get()) Existing->Destroy();
    Pile.Visual.Reset();
    const double Height = 28.0 + 10.0 * FMath::Clamp(Pile.Count, 1, 6);
    const double PileHeight = FMath::Max(Height, 46.0);
    const FVector Centre(Pile.Location.X, Pile.Location.Y, Pile.Location.Z + PileHeight * 0.5);
    // CORE-006-E: spawn deferred and keep Static mobility, matching the lit graphite world boxes.
    // Concrete is the lighter existing graphite material so a dropped pile reads as grayscale.
    const FTransform PileTransform(FRotator::ZeroRotator, Centre);
    auto* Actor = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), PileTransform);
    if (!Actor) return;
    auto* Mesh = Actor->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Static);
    Mesh->SetStaticMesh(Cube);
    Mesh->SetWorldScale3D(FVector(0.90, 0.72, PileHeight / 100.0));
    UMaterialInterface* Mat = GStream.Concrete.Get();
    if (!Mat) Mat = (Pile.Kind == 1 ? GStream.Stone.Get() : GStream.Steel.Get());
    if (Mat) Mesh->SetMaterial(0, Mat);
    Mesh->SetCastShadow(false);
    Mesh->bCastContactShadow = false;
    Mesh->bAffectDistanceFieldLighting = false;
    Mesh->bAffectDynamicIndirectLighting = false;
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Actor->FinishSpawning(PileTransform);
    Pile.Visual = Actor;
}

constexpr double ResourceCollectRadiusCm = 900.0;
constexpr double SpecimenCollectRadiusCm = 2200.0;
}

bool HasCollectibleSpecimenNearby(const FVector& PlayerLocationCm)
{
    for (int32 i = 0; i < UE_ARRAY_COUNT(FieldSpecimens); ++i)
    {
        const double D = FVector2D::Distance(FVector2D(PlayerLocationCm.X, PlayerLocationCm.Y),
            FVector2D(FieldSpecimens[i].X, FieldSpecimens[i].Y));
        if (D < SpecimenCollectRadiusCm) return true;
    }
    return false;
}

EResourceCollectResult TryCollectNearestResourceNode(const FVector& PlayerLocationCm, FString& OutId, FString& OutResourceName, int32& OutYield)
{
    int32 Best = -1;
    double BestDist = ResourceCollectRadiusCm;
    for (int32 i = 0; i < UE_ARRAY_COUNT(ResourceNodes); ++i)
    {
        const double D = FVector2D::Distance(FVector2D(PlayerLocationCm.X, PlayerLocationCm.Y),
            FVector2D(ResourceNodes[i].X, ResourceNodes[i].Y));
        if (D < BestDist) { BestDist = D; Best = i; }
    }
    if (Best < 0) return EResourceCollectResult::None;
    OutId = ResourceNodes[Best].Id;
    OutResourceName = ResourceNodes[Best].ResourceName;
    OutYield = ResourceNodes[Best].Yield;
    if (GStream.DepletedResourceNodes.Contains(Best)) return EResourceCollectResult::AlreadyDepleted;
    const int32 Kind = KindIndex(ResourceNodes[Best].Kind);
    // CORE-006-B: reject an over-capacity pickup before any state changes.
    if (!CanAddToInventory(Kind, ResourceNodes[Best].Yield)) return EResourceCollectResult::OverCapacity;
    GStream.DepletedResourceNodes.Add(Best);
    *InventorySlot(Kind) += ResourceNodes[Best].Yield;
    return EResourceCollectResult::Granted;
}

int32 GetResourceNodeCount() { return UE_ARRAY_COUNT(ResourceNodes); }
int32 GetDepletedResourceNodeCount() { return GStream.DepletedResourceNodes.Num(); }
bool IsResourceNodeDepleted(int32 Index) { return GStream.DepletedResourceNodes.Contains(Index); }
FString GetResourceNodeId(int32 Index)
{
    return (Index >= 0 && Index < UE_ARRAY_COUNT(ResourceNodes)) ? FString(ResourceNodes[Index].Id) : TEXT("UNKNOWN");
}
FVector GetResourceNodeLocationCm(int32 Index)
{
    if (Index < 0 || Index >= UE_ARRAY_COUNT(ResourceNodes)) return FVector::ZeroVector;
    return FVector(ResourceNodes[Index].X, ResourceNodes[Index].Y, 0.0);
}
int32 GetScrapMetalCount() { return GStream.ScrapMetalCount; }
int32 GetStoneResourceCount() { return GStream.StoneResourceCount; }
int32 GetEnergyCellCount() { return GStream.EnergyCellCount; }
FString GetResourceCountSummary()
{
    return FString::Printf(TEXT("RESOURCES  SCRAP %d   STONE %d   ENERGY CELLS %d   NODES DEPLETED %d/%d"),
        GStream.ScrapMetalCount, GStream.StoneResourceCount, GStream.EnergyCellCount,
        GStream.DepletedResourceNodes.Num(), static_cast<int32>(UE_ARRAY_COUNT(ResourceNodes)));
}


int32 GetInventoryResourceKindCount() { return 3; }

int32 GetInventoryCount(int32 Kind)
{
    int32* Slot = InventorySlot(Kind);
    return Slot ? *Slot : 0;
}

int32 GetDroppedResourceCount(int32 Kind)
{
    int32 Total = 0;
    for (const FStreamState::FDroppedResourcePile& Pile : GStream.DroppedPiles)
    {
        if (Pile.Kind == Kind) Total += Pile.Count;
    }
    return Total;
}

int32 GetDroppedPileCount() { return GStream.DroppedPiles.Num(); }

int32 GetCollectedResourceQuantity(int32 Kind)
{
    int32 Total = 0;
    for (int32 i = 0; i < UE_ARRAY_COUNT(ResourceNodes); ++i)
    {
        if (GStream.DepletedResourceNodes.Contains(i) && KindIndex(ResourceNodes[i].Kind) == Kind)
            Total += ResourceNodes[i].Yield;
    }
    return Total;
}

double GetResourceUnitMassKg(int32 Kind) { return (Kind >= 0 && Kind < 3) ? ResourceUnitMassKg[Kind] : 0.0; }
double GetCarriedResourceMassKg() { return CarriedMassKg(); }
double GetCarryCapacityKg() { return CarryCapacityKg; }
int32 GetSelectedInventoryKind() { return GStream.SelectedInventoryKind; }

void CycleInventorySelection()
{
    GStream.SelectedInventoryKind = (GStream.SelectedInventoryKind + 1) % 3;
}

const TCHAR* GetInventoryResourceName(int32 Kind)
{
    switch (Kind)
    {
    case 0: return TEXT("SCRAP METAL");
    case 1: return TEXT("STONE");
    case 2: return TEXT("ENERGY CELLS");
    default: return TEXT("UNKNOWN");
    }
}

bool HasRecoverableDropNearby(const FVector& PlayerLocationCm)
{
    for (const FStreamState::FDroppedResourcePile& Pile : GStream.DroppedPiles)
    {
        const double D = FVector2D::Distance(FVector2D(PlayerLocationCm.X, PlayerLocationCm.Y), FVector2D(Pile.Location.X, Pile.Location.Y));
        if (D <= DropRecoverRadiusCm) return true;
    }
    return false;
}

bool DropSelectedInventoryResource(const FVector& PlayerLocationCm, FString& OutDetail)
{
    int32 Kind = GStream.SelectedInventoryKind;
    int32* Slot = InventorySlot(Kind);
    if (!Slot || *Slot <= 0)
    {
        Kind = -1;
        for (int32 i = 0; i < 3; ++i)
        {
            const int32 Candidate = (GStream.SelectedInventoryKind + i) % 3;
            if (GetInventoryCount(Candidate) > 0) { Kind = Candidate; break; }
        }
        if (Kind < 0)
        {
            OutDetail = TEXT("Nothing in the inventory to drop");
            return false;
        }
        GStream.SelectedInventoryKind = Kind;
        Slot = InventorySlot(Kind);
    }
    *Slot -= 1;
    const FVector DropAt(PlayerLocationCm.X, PlayerLocationCm.Y, SampleTerrainHeightCm(PlayerLocationCm.X, PlayerLocationCm.Y));
    int32 Merge = -1;
    for (int32 i = 0; i < GStream.DroppedPiles.Num(); ++i)
    {
        const FStreamState::FDroppedResourcePile& Pile = GStream.DroppedPiles[i];
        if (Pile.Kind != Kind) continue;
        const double D = FVector2D::Distance(FVector2D(DropAt.X, DropAt.Y), FVector2D(Pile.Location.X, Pile.Location.Y));
        if (D <= DropMergeRadiusCm) { Merge = i; break; }
    }
    if (Merge >= 0)
    {
        GStream.DroppedPiles[Merge].Count += 1;
        RefreshDroppedVisual(GStream.DroppedPiles[Merge]);
    }
    else
    {
        FStreamState::FDroppedResourcePile Pile;
        Pile.Kind = Kind;
        Pile.Count = 1;
        Pile.Location = DropAt;
        GStream.DroppedPiles.Add(Pile);
        RefreshDroppedVisual(GStream.DroppedPiles.Last());
    }
    OutDetail = FString::Printf(TEXT("Dropped 1 %s  |  carrying %.1f / %.1f kg"),
        GetInventoryResourceName(Kind), CarriedMassKg(), CarryCapacityKg);
    return true;
}

bool TryRecoverNearestDroppedResource(const FVector& PlayerLocationCm, FString& OutDetail)
{
    int32 Best = -1;
    double BestDist = DropRecoverRadiusCm;
    for (int32 i = 0; i < GStream.DroppedPiles.Num(); ++i)
    {
        const FStreamState::FDroppedResourcePile& Pile = GStream.DroppedPiles[i];
        const double D = FVector2D::Distance(FVector2D(PlayerLocationCm.X, PlayerLocationCm.Y), FVector2D(Pile.Location.X, Pile.Location.Y));
        if (D <= BestDist) { BestDist = D; Best = i; }
    }
    if (Best < 0)
    {
        OutDetail = TEXT("No dropped resource nearby");
        return false;
    }
    FStreamState::FDroppedResourcePile& Pile = GStream.DroppedPiles[Best];
    if (!CanAddToInventory(Pile.Kind, Pile.Count))
    {
        OutDetail = FString::Printf(TEXT("Cannot recover %s: carrying %.1f / %.1f kg"),
            GetInventoryResourceName(Pile.Kind), CarriedMassKg(), CarryCapacityKg);
        return false;
    }
    *InventorySlot(Pile.Kind) += Pile.Count;
    const int32 Recovered = Pile.Count;
    const int32 Kind = Pile.Kind;
    if (AActor* Visual = Pile.Visual.Get()) Visual->Destroy();
    GStream.DroppedPiles.RemoveAt(Best);
    OutDetail = FString::Printf(TEXT("Recovered %d %s  |  carrying %.1f / %.1f kg"),
        Recovered, GetInventoryResourceName(Kind), CarriedMassKg(), CarryCapacityKg);
    return true;
}

FString GetInventoryStateSignature()
{
    return FString::Printf(TEXT("inv=%d/%d/%d drop=%d/%d/%d piles=%d depleted=%d mass=%.2f selected=%d"),
        GStream.ScrapMetalCount, GStream.StoneResourceCount, GStream.EnergyCellCount,
        GetDroppedResourceCount(0), GetDroppedResourceCount(1), GetDroppedResourceCount(2),
        GStream.DroppedPiles.Num(), GStream.DepletedResourceNodes.Num(), CarriedMassKg(), GStream.SelectedInventoryKind);
}


namespace
{
bool ParseStrictInt64(const FString& Text, int64& Out)
{
    if (Text.IsEmpty()) return false;
    int32 Index = 0;
    if (Text[0] == TCHAR('-') || Text[0] == TCHAR('+')) Index = 1;
    if (Index >= Text.Len()) return false;
    for (; Index < Text.Len(); ++Index)
    {
        if (!FChar::IsDigit(Text[Index])) return false;
    }
    Out = FCString::Atoi64(*Text);
    return true;
}

bool ParseStrictDouble(const FString& Text, double& Out)
{
    if (Text.IsEmpty()) return false;
    bool bDigit = false;
    bool bDot = false;
    for (int32 Index = 0; Index < Text.Len(); ++Index)
    {
        const TCHAR C = Text[Index];
        if (Index == 0 && (C == TCHAR('-') || C == TCHAR('+'))) continue;
        if (C == TCHAR('.'))
        {
            if (bDot) return false;
            bDot = true;
            continue;
        }
        if (!FChar::IsDigit(C)) return false;
        bDigit = true;
    }
    if (!bDigit) return false;
    Out = FCString::Atod(*Text);
    return FMath::IsFinite(Out);
}

void ClearDroppedPiles()
{
    for (FStreamState::FDroppedResourcePile& Pile : GStream.DroppedPiles)
    {
        if (AActor* Visual = Pile.Visual.Get()) Visual->Destroy();
    }
    GStream.DroppedPiles.Empty();
}
}

FString ExportSurvivalSaveFragment()
{
    FString Out = FString::Printf(TEXT("survival 1 %d %d %d %d %u %d"),
        GStream.ScrapMetalCount, GStream.StoneResourceCount, GStream.EnergyCellCount,
        GStream.SelectedInventoryKind, 0u, GStream.DroppedPiles.Num());
    uint32 Mask = 0;
    for (int32 i = 0; i < UE_ARRAY_COUNT(ResourceNodes); ++i)
    {
        if (GStream.DepletedResourceNodes.Contains(i)) Mask |= (1u << i);
    }
    Out = FString::Printf(TEXT("survival 4 %d %d %d %d %u %d"),
        GStream.ScrapMetalCount, GStream.StoneResourceCount, GStream.EnergyCellCount,
        GStream.SelectedInventoryKind, Mask, GStream.DroppedPiles.Num());
    for (const FStreamState::FDroppedResourcePile& Pile : GStream.DroppedPiles)
    {
        Out += FString::Printf(TEXT(" %d %d %.3f %.3f %.3f"), Pile.Kind, Pile.Count, Pile.Location.X, Pile.Location.Y, Pile.Location.Z);
    }
    Out += FString::Printf(TEXT(" %.3f %.3f"), GStream.Stamina, GStream.EnergyReserve);
    Out += FString::Printf(TEXT(" %.3f %.3f %.3f"), GStream.SurvivalClockSeconds, GStream.Warmth, GStream.Hydration);
    Out += FString::Printf(TEXT(" %d %d %d %d %d"),
        GStream.bWorkbenchRepaired ? 1 : 0,
        GStream.bWaterRecipeUnlocked ? 1 : 0,
        GStream.InsulationCount,
        GStream.PurifiedWaterCount,
        GStream.SelectedRecipe);
    return Out;
}

bool ValidateSurvivalSaveFragment(const TArray<FString>& Tokens, int32 StartIndex, int32& OutConsumed, FString& OutError)
{
    OutConsumed = 0;
    if (StartIndex < 0 || StartIndex + 7 > Tokens.Num() || Tokens[StartIndex] != TEXT("survival"))
    {
        OutError = TEXT("missing survival block");
        return false;
    }
    int64 Version = 0, Scrap = 0, Stone = 0, Cells = 0, Selected = 0, Mask = 0, Piles = 0;
    if (!ParseStrictInt64(Tokens[StartIndex + 1], Version) || (Version != 1 && Version != 2 && Version != 3 && Version != 4))
    {
        OutError = TEXT("unsupported survival version");
        return false;
    }
    if (!ParseStrictInt64(Tokens[StartIndex + 2], Scrap) || !ParseStrictInt64(Tokens[StartIndex + 3], Stone) ||
        !ParseStrictInt64(Tokens[StartIndex + 4], Cells) || !ParseStrictInt64(Tokens[StartIndex + 5], Selected) ||
        !ParseStrictInt64(Tokens[StartIndex + 6], Mask) || !ParseStrictInt64(Tokens[StartIndex + 7], Piles))
    {
        OutError = TEXT("survival counts are not integers");
        return false;
    }
    if (Scrap < 0 || Stone < 0 || Cells < 0 || Scrap > 1000 || Stone > 1000 || Cells > 1000)
    {
        OutError = TEXT("inventory count out of range");
        return false;
    }
    if (Selected < 0 || Selected > 2)
    {
        OutError = TEXT("selected stack out of range");
        return false;
    }
    const uint32 AllowedMask = (UE_ARRAY_COUNT(ResourceNodes) >= 32) ? 0xffffffffu : ((1u << UE_ARRAY_COUNT(ResourceNodes)) - 1u);
    if (Mask < 0 || static_cast<uint64>(Mask) > AllowedMask)
    {
        OutError = TEXT("depleted node mask out of range");
        return false;
    }
    if (Piles < 0 || Piles > 64)
    {
        OutError = TEXT("dropped pile count out of range");
        return false;
    }
    const double Mass = Scrap * ResourceUnitMassKg[0] + Stone * ResourceUnitMassKg[1] + Cells * ResourceUnitMassKg[2];
    if (Mass > CarryCapacityKg + 0.001)
    {
        OutError = TEXT("inventory exceeds carrying mass");
        return false;
    }
    int32 Cursor = StartIndex + 8;
    for (int64 i = 0; i < Piles; ++i)
    {
        if (Cursor + 4 >= Tokens.Num())
        {
            OutError = TEXT("dropped pile truncated");
            return false;
        }
        int64 Kind = 0, Count = 0;
        double X = 0, Y = 0, Z = 0;
        if (!ParseStrictInt64(Tokens[Cursor], Kind) || !ParseStrictInt64(Tokens[Cursor + 1], Count) ||
            !ParseStrictDouble(Tokens[Cursor + 2], X) || !ParseStrictDouble(Tokens[Cursor + 3], Y) || !ParseStrictDouble(Tokens[Cursor + 4], Z))
        {
            OutError = TEXT("dropped pile is malformed");
            return false;
        }
        if (Kind < 0 || Kind > 2 || Count <= 0 || Count > 1000)
        {
            OutError = TEXT("dropped pile contents out of range");
            return false;
        }
        Cursor += 5;
    }
    if (Version == 2)
    {
        if (Cursor + 1 >= Tokens.Num())
        {
            OutError = TEXT("stamina and energy missing");
            return false;
        }
        double Stamina = 0.0, Energy = 0.0;
        if (!ParseStrictDouble(Tokens[Cursor], Stamina) || !ParseStrictDouble(Tokens[Cursor + 1], Energy))
        {
            OutError = TEXT("stamina or energy is malformed");
            return false;
        }
        if (Stamina < 0.0 || Stamina > 100.0 || Energy < 0.0 || Energy > 100.0)
        {
            OutError = TEXT("stamina or energy out of range");
            return false;
        }
        Cursor += 2;
    }
    if (Version == 3)
    {
        if (Cursor + 1 >= Tokens.Num())
        {
            OutError = TEXT("stamina and energy missing");
            return false;
        }
        double Stamina = 0.0, Energy = 0.0;
        if (!ParseStrictDouble(Tokens[Cursor], Stamina) || !ParseStrictDouble(Tokens[Cursor + 1], Energy))
        {
            OutError = TEXT("stamina or energy is malformed");
            return false;
        }
        if (Stamina < 0.0 || Stamina > 100.0 || Energy < 0.0 || Energy > 100.0)
        {
            OutError = TEXT("stamina or energy out of range");
            return false;
        }
        Cursor += 2;
        if (Cursor + 2 >= Tokens.Num())
        {
            OutError = TEXT("survival clock, warmth or hydration missing");
            return false;
        }
        double Clock = 0.0, Warmth = 0.0, Hydration = 0.0;
        if (!ParseStrictDouble(Tokens[Cursor], Clock) || !ParseStrictDouble(Tokens[Cursor + 1], Warmth) || !ParseStrictDouble(Tokens[Cursor + 2], Hydration))
        {
            OutError = TEXT("survival clock, warmth or hydration is malformed");
            return false;
        }
        if (Clock < 0.0 || Warmth < 0.0 || Warmth > 100.0 || Hydration < 0.0 || Hydration > 100.0)
        {
            OutError = TEXT("survival clock, warmth or hydration out of range");
            return false;
        }
        Cursor += 3;
    }
    if (Version == 4)
    {
        if (Cursor + 1 >= Tokens.Num())
        {
            OutError = TEXT("stamina and energy missing");
            return false;
        }
        double Stamina = 0.0, Energy = 0.0;
        if (!ParseStrictDouble(Tokens[Cursor], Stamina) || !ParseStrictDouble(Tokens[Cursor + 1], Energy))
        {
            OutError = TEXT("stamina or energy is malformed");
            return false;
        }
        if (Stamina < 0.0 || Stamina > 100.0 || Energy < 0.0 || Energy > 100.0)
        {
            OutError = TEXT("stamina or energy out of range");
            return false;
        }
        Cursor += 2;
        if (Cursor + 2 >= Tokens.Num())
        {
            OutError = TEXT("survival clock, warmth or hydration missing");
            return false;
        }
        double Clock = 0.0, Warmth = 0.0, Hydration = 0.0;
        if (!ParseStrictDouble(Tokens[Cursor], Clock) || !ParseStrictDouble(Tokens[Cursor + 1], Warmth) || !ParseStrictDouble(Tokens[Cursor + 2], Hydration))
        {
            OutError = TEXT("survival clock, warmth or hydration is malformed");
            return false;
        }
        if (Clock < 0.0 || Warmth < 0.0 || Warmth > 100.0 || Hydration < 0.0 || Hydration > 100.0)
        {
            OutError = TEXT("survival clock, warmth or hydration out of range");
            return false;
        }
        Cursor += 3;
        if (Cursor + 4 >= Tokens.Num())
        {
            OutError = TEXT("workbench state missing");
            return false;
        }
        int64 Repaired = 0, Unlocked = 0, Insulation = 0, Water = 0, Recipe = 0;
        if (!ParseStrictInt64(Tokens[Cursor], Repaired) || !ParseStrictInt64(Tokens[Cursor + 1], Unlocked) ||
            !ParseStrictInt64(Tokens[Cursor + 2], Insulation) || !ParseStrictInt64(Tokens[Cursor + 3], Water) ||
            !ParseStrictInt64(Tokens[Cursor + 4], Recipe))
        {
            OutError = TEXT("workbench state is malformed");
            return false;
        }
        if ((Repaired != 0 && Repaired != 1) || (Unlocked != 0 && Unlocked != 1) ||
            Insulation < 0 || Insulation > 1000 || Water < 0 || Water > 1000 || Recipe < 0 || Recipe > 1)
        {
            OutError = TEXT("workbench state out of range");
            return false;
        }
        Cursor += 5;
    }
    if (Cursor != Tokens.Num())
    {
        OutError = TEXT("unexpected trailing survival data");
        return false;
    }
    OutConsumed = Cursor - StartIndex;
    return true;
}

void ApplySurvivalSaveFragment(const TArray<FString>& Tokens, int32 StartIndex)
{
    ClearDroppedPiles();
    GStream.ScrapMetalCount = FCString::Atoi(*Tokens[StartIndex + 2]);
    GStream.StoneResourceCount = FCString::Atoi(*Tokens[StartIndex + 3]);
    GStream.EnergyCellCount = FCString::Atoi(*Tokens[StartIndex + 4]);
    GStream.SelectedInventoryKind = FCString::Atoi(*Tokens[StartIndex + 5]);
    const uint32 Mask = static_cast<uint32>(FCString::Atoi64(*Tokens[StartIndex + 6]));
    GStream.DepletedResourceNodes.Empty();
    for (int32 i = 0; i < UE_ARRAY_COUNT(ResourceNodes); ++i)
    {
        if (Mask & (1u << i)) GStream.DepletedResourceNodes.Add(i);
    }
    const int32 Piles = FCString::Atoi(*Tokens[StartIndex + 7]);
    int32 Cursor = StartIndex + 8;
    for (int32 i = 0; i < Piles; ++i)
    {
        FStreamState::FDroppedResourcePile Pile;
        Pile.Kind = FCString::Atoi(*Tokens[Cursor]);
        Pile.Count = FCString::Atoi(*Tokens[Cursor + 1]);
        Pile.Location = FVector(FCString::Atod(*Tokens[Cursor + 2]), FCString::Atod(*Tokens[Cursor + 3]), FCString::Atod(*Tokens[Cursor + 4]));
        GStream.DroppedPiles.Add(Pile);
        RefreshDroppedVisual(GStream.DroppedPiles.Last());
        Cursor += 5;
    }
    const int64 Version = FCString::Atoi64(*Tokens[StartIndex + 1]);
    if ((Version == 2 || Version == 3 || Version == 4) && Cursor + 1 < Tokens.Num())
    {
        GStream.Stamina = FMath::Clamp(FCString::Atod(*Tokens[Cursor]), 0.0, 100.0);
        GStream.EnergyReserve = FMath::Clamp(FCString::Atod(*Tokens[Cursor + 1]), 0.0, 100.0);
        Cursor += 2;
    }
    else
    {
        GStream.Stamina = 100.0;
        GStream.EnergyReserve = 100.0;
    }
    if ((Version == 3 || Version == 4) && Cursor + 2 < Tokens.Num())
    {
        GStream.SurvivalClockSeconds = FMath::Max(0.0, FCString::Atod(*Tokens[Cursor]));
        GStream.Warmth = FMath::Clamp(FCString::Atod(*Tokens[Cursor + 1]), 0.0, 100.0);
        GStream.Hydration = FMath::Clamp(FCString::Atod(*Tokens[Cursor + 2]), 0.0, 100.0);
        GStream.bColdExperienced = GStream.Warmth < 99.5;
        Cursor += 3;
    }
    else
    {
        GStream.SurvivalClockSeconds = 0.0;
        GStream.Warmth = 100.0;
        GStream.Hydration = 100.0;
        GStream.bColdExperienced = false;
    }
    if (Version == 4 && Cursor + 4 < Tokens.Num())
    {
        GStream.bWorkbenchRepaired = FCString::Atoi(*Tokens[Cursor]) != 0;
        GStream.bWaterRecipeUnlocked = FCString::Atoi(*Tokens[Cursor + 1]) != 0;
        GStream.InsulationCount = FCString::Atoi(*Tokens[Cursor + 2]);
        GStream.PurifiedWaterCount = FCString::Atoi(*Tokens[Cursor + 3]);
        GStream.SelectedRecipe = FCString::Atoi(*Tokens[Cursor + 4]);
    }
    else
    {
        GStream.bWorkbenchRepaired = false;
        GStream.bWaterRecipeUnlocked = false;
        GStream.InsulationCount = 0;
        GStream.PurifiedWaterCount = 0;
        GStream.SelectedRecipe = 0;
    }
    GStream.CellRechargeCredit = 0.0;
}

void ApplyDefaultSurvivalState()
{
    ClearDroppedPiles();
    GStream.ScrapMetalCount = 0;
    GStream.StoneResourceCount = 0;
    GStream.EnergyCellCount = 0;
    GStream.SelectedInventoryKind = 0;
    GStream.DepletedResourceNodes.Empty();
    GStream.Stamina = 100.0;
    GStream.EnergyReserve = 100.0;
    GStream.CellRechargeCredit = 0.0;
    GStream.SurvivalClockSeconds = 0.0;
    GStream.Warmth = 100.0;
    GStream.Hydration = 100.0;
    GStream.bColdExperienced = false;
    GStream.bWorkbenchRepaired = false;
    GStream.bWaterRecipeUnlocked = false;
    GStream.InsulationCount = 0;
    GStream.PurifiedWaterCount = 0;
    GStream.SelectedRecipe = 0;
}


constexpr double MaxStaminaValue = 100.0;
constexpr double MaxEnergyValue = 100.0;
constexpr double StaminaDrainPerSecond = 18.0;
constexpr double StaminaRegenPerSecond = 12.0;
constexpr double EnergySprintDrainPerSecond = 2.0;
constexpr double EnergyMoveDrainPerSecond = 0.35;
constexpr double LabRechargePerSecond = 20.0;
constexpr double CellRechargePerSecond = 12.0;
constexpr double EnergyPerCell = 25.0;
constexpr double DepletedEnergySpeedScale = 0.55;

double GetStamina() { return GStream.Stamina; }
double GetEnergyReserve() { return GStream.EnergyReserve; }
double GetMaxStamina() { return MaxStaminaValue; }
double GetMaxEnergyReserve() { return MaxEnergyValue; }
bool IsEnergyDepleted() { return !GStream.bSurvivalDisabled && GStream.EnergyReserve <= 0.001; }

void SetStamina(double Value) { GStream.Stamina = FMath::Clamp(Value, 0.0, MaxStaminaValue); }
void SetEnergyReserve(double Value) { GStream.EnergyReserve = FMath::Clamp(Value, 0.0, MaxEnergyValue); }

void RestoreVitalsToFull()
{
    GStream.Stamina = MaxStaminaValue;
    GStream.EnergyReserve = MaxEnergyValue;
    GStream.CellRechargeCredit = 0.0;
    GStream.SurvivalClockSeconds = 0.0;
    GStream.Warmth = 100.0;
    GStream.Hydration = 100.0;
    GStream.bColdExperienced = false;
    GStream.bWorkbenchRepaired = false;
    GStream.bWaterRecipeUnlocked = false;
    GStream.InsulationCount = 0;
    GStream.PurifiedWaterCount = 0;
    GStream.SelectedRecipe = 0;
}

bool CanSprint() { return GStream.bSurvivalDisabled || (GStream.Stamina > 0.001 && GStream.EnergyReserve > 0.001); }

double GetMovementSpeedScale()
{
    return IsEnergyDepleted() ? DepletedEnergySpeedScale : 1.0;
}

void UpdateStaminaAndEnergy(double DeltaSeconds, bool bSprinting, bool bMoving, const FVector& PlayerLocationCm, bool bFrozen)
{
    if (GStream.bSurvivalDisabled)
    {
        GStream.Stamina = MaxStaminaValue;
        GStream.EnergyReserve = MaxEnergyValue;
        return;
    }
    if (bFrozen || DeltaSeconds <= 0.0) return;
    const double Dt = FMath::Min(DeltaSeconds, 0.25);
    const bool bSprintActive = bSprinting && bMoving && CanSprint();
    if (bSprintActive)
    {
        GStream.Stamina = FMath::Max(0.0, GStream.Stamina - StaminaDrainPerSecond * Dt);
        GStream.EnergyReserve = FMath::Max(0.0, GStream.EnergyReserve - EnergySprintDrainPerSecond * Dt);
    }
    else
    {
        GStream.Stamina = FMath::Min(MaxStaminaValue, GStream.Stamina + StaminaRegenPerSecond * Dt);
        if (bMoving)
        {
            GStream.EnergyReserve = FMath::Max(0.0, GStream.EnergyReserve - EnergyMoveDrainPerSecond * Dt);
        }
    }

    const bool bInLab = !IsOutdoors(PlayerLocationCm);
    if (bInLab)
    {
        GStream.EnergyReserve = FMath::Min(MaxEnergyValue, GStream.EnergyReserve + LabRechargePerSecond * Dt);
        return;
    }

    const bool bDepot = IsSiteDiscovered(25) && FVector2D::Distance(FVector2D(PlayerLocationCm.X, PlayerLocationCm.Y), FVector2D(-28000.0, 40000.0)) <= 3000.0;
    const bool bPolar = IsSiteDiscovered(9) && FVector2D::Distance(FVector2D(PlayerLocationCm.X, PlayerLocationCm.Y), FVector2D(-2200.0, 32000.0)) <= 2800.0;
    if ((bDepot || bPolar) && GStream.EnergyReserve < MaxEnergyValue && GStream.EnergyCellCount > 0)
    {
        const double Gain = FMath::Min(CellRechargePerSecond * Dt, MaxEnergyValue - GStream.EnergyReserve);
        GStream.CellRechargeCredit += Gain;
        while (GStream.CellRechargeCredit >= EnergyPerCell && GStream.EnergyCellCount > 0)
        {
            GStream.EnergyCellCount -= 1;
            GStream.CellRechargeCredit -= EnergyPerCell;
        }
        GStream.EnergyReserve = FMath::Min(MaxEnergyValue, GStream.EnergyReserve + Gain);
        if (GStream.EnergyCellCount <= 0) GStream.CellRechargeCredit = 0.0;
    }
}

FString GetVitalsSummary()
{
    return FString::Printf(TEXT("STAMINA %.0f/%.0f   ENERGY %.0f/%.0f%s"),
        GStream.Stamina, MaxStaminaValue, GStream.EnergyReserve, MaxEnergyValue,
        IsEnergyDepleted() ? TEXT("   ENERGY DEPLETED - SLOWED") : TEXT(""));
}

constexpr double MaxEnvironmentValue = 100.0;
constexpr double HydrationDrainPerSecond = 0.35;
constexpr double StreamDrinkPerSecond = 10.0;
constexpr double PolarColdPerSecond = 4.0;
constexpr double ShelterWarmthPerSecond = 8.0;

bool IsInsideSelectedShelter(const FVector& LocationCm)
{
    if (!IsOutdoors(LocationCm)) return true;
    return LocationCm.X >= -4080.0 && LocationCm.X <= -3120.0
        && LocationCm.Y >= -7480.0 && LocationCm.Y <= -6920.0;
}

bool IsPolarColdZone(const FVector& LocationCm)
{
    return FVector2D::Distance(FVector2D(LocationCm.X, LocationCm.Y), FVector2D(-2200.0, 32000.0)) <= 2800.0;
}

bool IsMountainStreamWater(const FVector& LocationCm)
{
    return FVector2D::Distance(FVector2D(LocationCm.X, LocationCm.Y), FVector2D(8000.0, -40000.0)) <= 2400.0;
}

double GetSurvivalClockSeconds() { return GStream.SurvivalClockSeconds; }
double GetWarmth() { return GStream.Warmth; }
double GetHydration() { return GStream.Hydration; }

void SetSurvivalClockSeconds(double Value) { GStream.SurvivalClockSeconds = FMath::Max(0.0, Value); }
void SetWarmth(double Value) { GStream.Warmth = FMath::Clamp(Value, 0.0, MaxEnvironmentValue); }
void SetHydration(double Value) { GStream.Hydration = FMath::Clamp(Value, 0.0, MaxEnvironmentValue); }

FString GetEnvironmentStateName(const FVector& PlayerLocationCm)
{
    if (IsInsideSelectedShelter(PlayerLocationCm)) return TEXT("SHELTERED");
    if (IsPolarColdZone(PlayerLocationCm)) return TEXT("EXPOSED");
    if (GStream.bColdExperienced && GStream.Warmth >= 99.5) return TEXT("RECOVERED");
    return TEXT("STABLE");
}

void UpdateEnvironment(double DeltaSeconds, const FVector& PlayerLocationCm, bool bFrozen)
{
    if (GStream.bSurvivalDisabled)
    {
        GStream.Warmth = MaxEnvironmentValue;
        GStream.Hydration = MaxEnvironmentValue;
        return;
    }
    if (bFrozen || DeltaSeconds <= 0.0) return;
    const double Dt = FMath::Min(DeltaSeconds, 0.25);
    GStream.SurvivalClockSeconds += Dt;

    if (IsMountainStreamWater(PlayerLocationCm))
    {
        GStream.Hydration = FMath::Min(MaxEnvironmentValue, GStream.Hydration + StreamDrinkPerSecond * Dt);
    }
    else
    {
        GStream.Hydration = FMath::Max(0.0, GStream.Hydration - HydrationDrainPerSecond * Dt);
    }

    if (IsInsideSelectedShelter(PlayerLocationCm))
    {
        GStream.Warmth = FMath::Min(MaxEnvironmentValue, GStream.Warmth + ShelterWarmthPerSecond * Dt);
    }
    else if (IsPolarColdZone(PlayerLocationCm))
    {
        const double ColdRate = GStream.InsulationCount > 0 ? PolarColdPerSecond * 0.5 : PolarColdPerSecond;
        GStream.Warmth = FMath::Max(0.0, GStream.Warmth - ColdRate * Dt);
        GStream.bColdExperienced = true;
    }
    if (GStream.PurifiedWaterCount > 0 && GStream.Hydration < 40.0 && !IsMountainStreamWater(PlayerLocationCm))
    {
        GStream.PurifiedWaterCount -= 1;
        GStream.Hydration = FMath::Min(MaxEnvironmentValue, GStream.Hydration + 40.0);
    }
    GStream.Warmth = FMath::Clamp(GStream.Warmth, 0.0, MaxEnvironmentValue);
    GStream.Hydration = FMath::Clamp(GStream.Hydration, 0.0, MaxEnvironmentValue);
}

FString GetEnvironmentSummary(const FVector& PlayerLocationCm)
{
    if (GStream.bSurvivalDisabled)
    {
        return TEXT("SURVIVAL DISABLED");
    }
    const FString State = GetEnvironmentStateName(PlayerLocationCm);
    FString Warning;
    if (GStream.Warmth < 40.0) Warning += TEXT("   COLD");
    if (GStream.Hydration < 30.0) Warning += TEXT("   LOW WATER");
    return FString::Printf(TEXT("CLOCK %.0fs   WARMTH %.0f   WATER %.0f   %s%s"),
        GStream.SurvivalClockSeconds, GStream.Warmth, GStream.Hydration, *State, *Warning);
}

bool DescribeDroppedPileVisual(int32 Index, FString& OutDetail)
{
    if (!GStream.DroppedPiles.IsValidIndex(Index))
    {
        OutDetail = TEXT("no dropped pile");
        return false;
    }
    AActor* Actor = GStream.DroppedPiles[Index].Visual.Get();
    if (!Actor)
    {
        OutDetail = TEXT("dropped pile visual missing");
        return false;
    }
    auto* MeshActor = Cast<AStaticMeshActor>(Actor);
    auto* Mesh = MeshActor ? MeshActor->GetStaticMeshComponent() : nullptr;
    if (!Mesh)
    {
        OutDetail = TEXT("dropped pile visual missing");
        return false;
    }
    UMaterialInterface* Mat = Mesh->GetMaterial(0);
    const FString MatName = Mat ? Mat->GetPathName() : TEXT("none");
    const bool bStatic = Mesh->Mobility == EComponentMobility::Static;
    const bool bGraphite = MatName.Contains(TEXT("Graphite"));
    OutDetail = FString::Printf(TEXT("mobility=%s material=%s graphite=%d"),
        bStatic ? TEXT("Static") : TEXT("Movable"), *MatName, bGraphite ? 1 : 0);
    return bStatic && bGraphite;
}


bool IsNearWorkbench(const FVector& LocationCm)
{
    return !IsOutdoors(LocationCm) && FVector2D::Distance(FVector2D(LocationCm.X, LocationCm.Y), FVector2D(120.0, -250.0)) <= 280.0;
}

bool IsWorkbenchRepaired() { return GStream.bWorkbenchRepaired; }
bool IsWaterRecipeUnlocked() { return GStream.bWaterRecipeUnlocked || GStream.MeasuredSpecimens.Num() > 0; }
int32 GetInsulationCount() { return GStream.InsulationCount; }
int32 GetPurifiedWaterCount() { return GStream.PurifiedWaterCount; }
int32 GetSelectedRecipe() { return GStream.SelectedRecipe; }

void SetWorkbenchRepaired(bool bRepaired) { GStream.bWorkbenchRepaired = bRepaired; }
void SetInsulationCount(int32 Count) { GStream.InsulationCount = FMath::Max(0, Count); }
void SetPurifiedWaterCount(int32 Count) { GStream.PurifiedWaterCount = FMath::Max(0, Count); }

void CycleWorkbenchRecipe()
{
    GStream.SelectedRecipe = (GStream.SelectedRecipe + 1) % 2;
}

bool TryUseWorkbench(FString& OutDetail)
{
    if (!GStream.bWorkbenchRepaired)
    {
        if (GStream.ScrapMetalCount < 1)
        {
            OutDetail = TEXT("Workbench repair needs 1 scrap metal. Nothing changed.");
            return false;
        }
        GStream.ScrapMetalCount -= 1;
        GStream.bWorkbenchRepaired = true;
        OutDetail = TEXT("Workbench repaired with 1 scrap metal. [Y] selects a recipe, [K] crafts.");
        return true;
    }

    if (GStream.SelectedRecipe == 0)
    {
        if (GStream.ScrapMetalCount < 1 || GStream.StoneResourceCount < 1)
        {
            OutDetail = TEXT("Insulation needs 1 scrap metal and 1 stone. Nothing changed.");
            return false;
        }
        GStream.ScrapMetalCount -= 1;
        GStream.StoneResourceCount -= 1;
        GStream.InsulationCount += 1;
        OutDetail = TEXT("Crafted insulation. Polar cold exposure is halved while insulation is carried.");
        return true;
    }

    if (!IsWaterRecipeUnlocked())
    {
        OutDetail = TEXT("Purified-water recipe is locked until a specimen is analyzed on the CORE rail. Nothing changed.");
        return false;
    }
    if (GStream.StoneResourceCount < 1 || GStream.EnergyCellCount < 1)
    {
        OutDetail = TEXT("Purified water needs 1 stone and 1 energy cell. Nothing changed.");
        return false;
    }
    GStream.StoneResourceCount -= 1;
    GStream.EnergyCellCount -= 1;
    GStream.PurifiedWaterCount += 1;
    OutDetail = TEXT("Crafted purified-water supply. It restores hydration when water is low.");
    return true;
}

FString GetWorkbenchSummary(const FVector& LocationCm)
{
    if (!IsNearWorkbench(LocationCm)) return FString();
    if (!GStream.bWorkbenchRepaired)
    {
        return TEXT("WORKBENCH BROKEN   [K] REPAIR WITH 1 SCRAP");
    }
    const TCHAR* Recipe = GStream.SelectedRecipe == 0 ? TEXT("INSULATION") : TEXT("PURIFIED WATER");
    return FString::Printf(TEXT("WORKBENCH READY   RECIPE %s   [Y] SELECT   [K] CRAFT   INSULATION %d   WATER %d%s"),
        Recipe, GStream.InsulationCount, GStream.PurifiedWaterCount,
        IsWaterRecipeUnlocked() ? TEXT("") : TEXT("   WATER RECIPE LOCKED"));
}




bool IsSurvivalDisabled() { return GStream.bSurvivalDisabled; }
const TCHAR* GetSurvivalModeName() { return GStream.bSurvivalDisabled ? TEXT("DISABLED") : TEXT("SIMPLIFIED"); }

void SetSurvivalDisabled(bool bDisabled)
{
    GStream.bSurvivalDisabled = bDisabled;
    if (bDisabled)
    {
        GStream.Stamina = 100.0;
        GStream.EnergyReserve = 100.0;
        GStream.Warmth = 100.0;
        GStream.Hydration = 100.0;
    }
}

bool ToggleSurvivalMode()
{
    SetSurvivalDisabled(!GStream.bSurvivalDisabled);
    return SaveSurvivalSettings();
}

FString SurvivalSettingsPath()
{
    return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("GenesisSurvivalSettings.sav"));
}

bool SaveSurvivalSettings()
{
    const FString Data = GStream.bSurvivalDisabled ? TEXT("survival_mode disabled\n") : TEXT("survival_mode simplified\n");
    return FFileHelper::SaveStringToFile(Data, *SurvivalSettingsPath());
}

bool LoadSurvivalSettings()
{
    FString Data;
    if (!FFileHelper::LoadFileToString(Data, *SurvivalSettingsPath()))
    {
        GStream.bSurvivalDisabled = false;
        return false;
    }
    GStream.bSurvivalDisabled = Data.Contains(TEXT("disabled"));
    if (GStream.bSurvivalDisabled) SetSurvivalDisabled(true);
    return true;
}

bool IsPlayerIncapacitated()
{
    if (GStream.bSurvivalDisabled) return false;
    const bool bEnergyGone = GStream.EnergyReserve <= 0.001;
    const bool bWarmthGone = GStream.Warmth <= 0.001;
    const bool bWaterGone = GStream.Hydration <= 0.001;
    return bEnergyGone && (bWarmthGone || bWaterGone);
}

void RecoverPlayerAtLab01()
{
    // Restore only the survival meters. Inventory, drops, depleted nodes, workbench and discoveries stay.
    GStream.Stamina = 100.0;
    GStream.EnergyReserve = 100.0;
    GStream.Warmth = 100.0;
    GStream.Hydration = 100.0;
    GStream.CellRechargeCredit = 0.0;
    ++GStream.RecoveryCount;
}

int32 GetRecoveryCount() { return GStream.RecoveryCount; }

} // namespace GenesisOpenWorld
