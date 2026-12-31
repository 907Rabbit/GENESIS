#include "GenesisOpenWorldBuilder.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"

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
    TMap<FIntPoint, TWeakObjectPtr<UProceduralMeshComponent>> ActiveChunks;
    TMap<FIntPoint, TArray<TWeakObjectPtr<AActor>>> ChunkProps;
    TSet<int32> DiscoveredSites;
    FIntPoint LastCenterChunk = FIntPoint(INT32_MAX, INT32_MAX);
    int32 TotalLoaded = 0;
    int32 TotalUnloaded = 0;
    int32 ActivePropsCount = 0;
    int32 TotalPropsUnloaded = 0;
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
    return H;
}

void SpawnBox(UWorld* World, UStaticMesh* Cube, const FVector& Centre, const FVector& Size,
    UMaterialInterface* Material, bool bSolid = true, const FRotator& Rotation = FRotator::ZeroRotator)
{
    auto* Actor = World->SpawnActor<AStaticMeshActor>(Centre, Rotation);
    auto* Mesh = Actor->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Static);
    Mesh->SetStaticMesh(Cube);
    Mesh->SetWorldScale3D(Size / 100.0);
    if (Material) Mesh->SetMaterial(0, Material);
    Mesh->SetSimulatePhysics(false);
    Mesh->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    if (bSolid) Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
}

AActor* SpawnBoxActor(UWorld* World, UStaticMesh* Cube, const FVector& Centre, const FVector& Size,
    UMaterialInterface* Material, const FRotator& Rotation = FRotator::ZeroRotator)
{
    auto* Actor = World->SpawnActor<AStaticMeshActor>(Centre, Rotation);
    auto* Mesh = Actor->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Static);
    Mesh->SetStaticMesh(Cube);
    Mesh->SetWorldScale3D(Size / 100.0);
    if (Material) Mesh->SetMaterial(0, Material);
    Mesh->SetSimulatePhysics(false);
    Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
    return Actor;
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
            TArray<TWeakObjectPtr<AActor>> Props;
            Props.Add(SpawnBoxActor(GStream.World.Get(), GStream.Cube.Get(), {Px, Py, Gz + H * 0.42}, {90, 180, H}, GStream.Stone.Get(), FRotator(0, Yaw, 0)));
            if ((Hash & 1u) == 0u)
            {
                Props.Add(SpawnBoxActor(GStream.World.Get(), GStream.Cube.Get(), {Px + 140.0, Py, Gz + H * 0.72}, {380, 70, 56}, GStream.Steel.Get(), FRotator(0, Yaw, 0)));
            }
            GStream.ActivePropsCount += Props.Num();
            GStream.ChunkProps.Add(Coord, MoveTemp(Props));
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
    GStream.ActiveChunks.Empty();
    GStream.ChunkProps.Empty();
    GStream.DiscoveredSites.Empty();
    GStream.ActivePropsCount = 0;
    GStream.TotalPropsUnloaded = 0;
    GStream.Cube.Reset();
    GStream.Steel.Reset();
    GStream.World.Reset();
    GStream.TerrainHost.Reset();
    GStream.TerrainRoot.Reset();
    GStream.Concrete.Reset();
    GStream.Stone.Reset();
    GStream.LastCenterChunk = FIntPoint(INT32_MAX, INT32_MAX);
    GStream.TotalLoaded = 0;
    GStream.TotalUnloaded = 0;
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
        if (auto* Props = GStream.ChunkProps.Find(Coord))
        {
            for (auto& WeakProp : *Props)
            {
                if (WeakProp.IsValid()) WeakProp->Destroy();
                ++GStream.TotalPropsUnloaded;
                GStream.ActivePropsCount = FMath::Max(0, GStream.ActivePropsCount - 1);
            }
            GStream.ChunkProps.Remove(Coord);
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

    // 7. Landmark 4: ENTERABLE ARCHIVE VAULT (-2200, 18500) — Inspired by Reference Image 5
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

    // 7b. Landmark 4b: MEGASTRUCTURE CATWALK & CONTAINMENT ROTUNDA 03 (-10400, 1200) — Reference Images 1 & 2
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

    // 8. Landmark 5: FAR WEST HORIZON BEACON (-44000, 0) — 440 m west on chunk-streamed terrain
    {
        const double Cx = -44000.0, Cy = 0.0;
        const double BaseZ = 320.0;
        SpawnBox(World, Cube, {Cx, Cy, BaseZ - 40}, {1200, 1200, 140}, Concrete);
        SpawnBox(World, Cube, {Cx, Cy, BaseZ + 1750}, {240, 240, 3500}, Stone);
        SpawnBox(World, Cube, {Cx, Cy, BaseZ + 2800}, {1100, 140, 160}, Steel);
        SpawnLabel(World, {Cx + 150, Cy, BaseZ + 380}, {0, 0, 0}, TEXT("FAR WEST BEACON  /  440 M"), 24.f);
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
} // namespace GenesisOpenWorld
