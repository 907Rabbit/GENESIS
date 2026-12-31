#include "GenesisOpenWorldBuilder.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"

namespace GenesisOpenWorld
{
namespace
{
struct FLandmark
{
    const TCHAR* Name;
    double X;
    double Y;
    double RadiusCm;
};

constexpr FLandmark Landmarks[] = {
    { TEXT("LAB 01"),             365.0,     0.0,  1100.0 },
    { TEXT("MONOLITH ARRAY"),   -4800.0,  1200.0,  1800.0 },
    { TEXT("OBSERVATION RIDGE"),-2200.0,  7800.0,  1800.0 },
    { TEXT("FIELD STATION 02"), -3600.0, -7200.0,  1600.0 },
};

double SmoothStep(double Edge0, double Edge1, double X)
{
    const double T = FMath::Clamp((X - Edge0) / (Edge1 - Edge0), 0.0, 1.0);
    return T * T * (3.0 - 2.0 * T);
}

double RawTerrainCm(double X, double Y)
{
    // Broad rolling graphite hills + subtle strata terraces + elevated northern ridge
    const double Xm = X * 0.01;
    const double Ym = Y * 0.01;
    double H = 0.0;
    H += 220.0 * FMath::Sin(Xm * 0.045 + 0.4) * FMath::Cos(Ym * 0.041 - 0.2);
    H += 140.0 * FMath::Sin((Xm * 0.072 - Ym * 0.058) + 1.1);
    H += 65.0 * FMath::Cos(Xm * 0.14 + Ym * 0.12);

    // North Observation Ridge plateau around (-2200, 7800) rising to ~9.5 m
    const double RidgeDx = (X - (-2200.0)) / 3600.0;
    const double RidgeDy = (Y - 7800.0) / 3000.0;
    const double RidgeR2 = RidgeDx * RidgeDx + RidgeDy * RidgeDy;
    H += 980.0 * FMath::Exp(-RidgeR2 * 1.15);

    // Gentle valley depression near South Field Station 02 (-3600, -7200)
    const double SouthDx = (X - (-3600.0)) / 4200.0;
    const double SouthDy = (Y - (-7200.0)) / 4200.0;
    H -= 220.0 * FMath::Exp(-(SouthDx * SouthDx + SouthDy * SouthDy));

    // Monolith Array gentle rise (-4800, 1200) to ~2.8 m
    const double MonoDx = (X - (-4800.0)) / 3200.0;
    const double MonoDy = (Y - 1200.0) / 3200.0;
    H += 280.0 * FMath::Exp(-(MonoDx * MonoDx + MonoDy * MonoDy));

    // Subtle geological strata terracing
    H += 24.0 * FMath::Sin(H * 0.025);

    // Encircling amphitheater ridges beyond r = 125 m (up to ~42 m)
    const double DistM = FMath::Sqrt(Xm * Xm + Ym * Ym);
    const double Rim = SmoothStep(120.0, 195.0, DistM);
    const double Angle = FMath::Atan2(Ym, Xm);
    const double RimDetail = 0.72 + 0.28 * FMath::Sin(Angle * 5.0 + 0.8) * FMath::Cos(Angle * 3.0 - 0.5);
    H += Rim * 4200.0 * RimDetail;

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
} // namespace

double SampleTerrainHeightCm(double X, double Y)
{
    // Smooth flat plateau around Laboratory 01 and its west portal apron
    const double Dx = FMath::Max(0.0, FMath::Max(-1100.0 - X, X - 1450.0));
    const double Dy = FMath::Max(0.0, FMath::Abs(Y) - 750.0);
    const double LabDist = FMath::Sqrt(Dx * Dx + Dy * Dy);
    const double Blend = SmoothStep(150.0, 1400.0, LabDist);
    const double LabBaseZ = -24.0;
    return FMath::Lerp(LabBaseZ, RawTerrainCm(X, Y), Blend);
}

bool IsOutdoors(const FVector& LocationCm)
{
    return LocationCm.X < -460.0 || LocationCm.X > 1190.0 || FMath::Abs(LocationCm.Y) > 430.0;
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
    return TEXT("GRAPHITE BASIN");
}

FString GetNearestLandmarkText(const FVector& LocationCm)
{
    int32 BestIdx = 0;
    double BestDist = TNumericLimits<double>::Max();
    const bool bOutside = IsOutdoors(LocationCm);
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Landmarks); ++Index)
    {
        if (!bOutside && Index == 0) continue; // Inside Lab 01, point toward exterior landmark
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

void BuildOpenWorld(
    UWorld* World,
    UStaticMesh* Cube,
    UMaterialInterface* Concrete,
    UMaterialInterface* Steel,
    UMaterialInterface* Wood,
    UMaterialInterface* Stone)
{
    if (!World || !Cube) return;

    // 1. Chunked 400m x 400m procedural graphite terrain (5x5 chunks, 16x16 quads/chunk)
    constexpr int32 ChunksPerSide = 5;
    constexpr int32 QuadsPerChunk = 16;
    constexpr double ChunkSizeCm = 8000.0; // 80 m per chunk -> 400 m total
    constexpr double WorldMinCm = -0.5 * ChunksPerSide * ChunkSizeCm;
    constexpr double StepCm = ChunkSizeCm / QuadsPerChunk;
    constexpr double UVScale = 1.0 / 400.0;

    auto* TerrainHost = World->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator);
    auto* Root = NewObject<USceneComponent>(TerrainHost, TEXT("TerrainRoot"));
    TerrainHost->SetRootComponent(Root);
    Root->RegisterComponent();

    for (int32 Cy = 0; Cy < ChunksPerSide; ++Cy)
    {
        for (int32 Cx = 0; Cx < ChunksPerSide; ++Cx)
        {
            auto* Mesh = NewObject<UProceduralMeshComponent>(
                TerrainHost, *FString::Printf(TEXT("TerrainChunk_%d_%d"), Cx, Cy));
            Mesh->SetupAttachment(Root);
            Mesh->SetMobility(EComponentMobility::Static);
            Mesh->bUseComplexAsSimpleCollision = true;
            Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
            Mesh->RegisterComponent();

            const int32 VertsPerSide = QuadsPerChunk + 1;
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

            const double OriginX = WorldMinCm + Cx * ChunkSizeCm;
            const double OriginY = WorldMinCm + Cy * ChunkSizeCm;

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
                    // Counter-clockwise winding facing +Z
                    Tris.Add(I00); Tris.Add(I01); Tris.Add(I10);
                    Tris.Add(I10); Tris.Add(I01); Tris.Add(I11);
                }
            }

            Mesh->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, Colors, Tangents, true);
            const bool bRimChunk = (Cx == 0 || Cx == ChunksPerSide - 1 || Cy == 0 || Cy == ChunksPerSide - 1);
            Mesh->SetMaterial(0, bRimChunk ? Stone : Concrete);
        }
    }

    // 2. Achromatic pale-graphite atmospheric horizon fog (strictly R == G == B)
    auto* Fog = World->SpawnActor<AExponentialHeightFog>(FVector(0.0, 0.0, 400.0), FRotator::ZeroRotator);
    if (auto* FogComp = Fog->GetComponent())
    {
        FogComp->SetFogDensity(0.0018f);
        FogComp->SetFogHeightFalloff(0.06f);
        FogComp->SetStartDistance(1500.f);
        FogComp->SetFogMaxOpacity(0.95f);
        FogComp->SetFogInscatteringColor(FLinearColor(0.56f, 0.56f, 0.56f));
        FogComp->SetDirectionalInscatteringColor(FLinearColor::Black);
    }

    // 3. Vaulted West Portal Exterior Apron, Arch Ribs, and Flanking Stone Debris
    // Gentle concrete ramp descending from Lab floor (Z=0 at X=-450) to basin plateau (Z=-24 at X=-950)
    SpawnBox(World, Cube, {-710, 0, -20}, {540, 460, 24}, Concrete, true, FRotator(2.5, 0, 0));
    // Exterior vaulted ribs framing the exit threshold
    for (int32 Rib = 0; Rib < 3; ++Rib)
    {
        const double Rx = -520.0 - Rib * 120.0;
        const double H = 370.0 - Rib * 18.0;
        SpawnBox(World, Cube, {Rx, -195, H * 0.5}, {36, 48, H}, Steel);
        SpawnBox(World, Cube, {Rx,  195, H * 0.5}, {36, 48, H}, Steel);
        SpawnBox(World, Cube, {Rx,    0, H + 18}, {36, 438, 36}, Steel);
    }
    // Exterior lab shell cladding so the laboratory looks monumental from outside
    SpawnBox(World, Cube, {365, 0, 462}, {1680, 900, 32}, Steel);
    SpawnBox(World, Cube, {1210, 0, 230}, {56, 890, 470}, Stone);
    SpawnLabel(World, {-485, 0, 415}, {0, 180, 0}, TEXT("LAB 01"), 26.f);

    // Scattered graphite stone blocks flanking the portal apron (echoing reference art)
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

    // Survey wayfinding pylons from Portal toward each connected landmark
    for (int32 Step = 1; Step <= 3; ++Step)
    {
        const double T = Step * 0.25;
        // Path to Monolith Array
        const double Mx = FMath::Lerp(-950.0, -4800.0, T);
        const double My = FMath::Lerp(0.0, 1200.0, T);
        SpawnBox(World, Cube, {Mx, My, SampleTerrainHeightCm(Mx, My) + 90.0}, {24, 24, 240}, Steel);
        // Path to Observation Ridge
        const double Rx = FMath::Lerp(-950.0, -2200.0, T);
        const double Ry = FMath::Lerp(0.0, 7800.0, T);
        SpawnBox(World, Cube, {Rx, Ry, SampleTerrainHeightCm(Rx, Ry) + 90.0}, {24, 24, 240}, Steel);
        // Path to Field Station 02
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

    // 5. Landmark 2: NORTH OBSERVATION RIDGE (-2200, 7800)
    {
        const double Cx = -2200.0, Cy = 7800.0;
        const double BaseZ = SampleTerrainHeightCm(Cx, Cy);
        const double DeckZ = BaseZ + 90.0;
        SpawnBox(World, Cube, {Cx, Cy, DeckZ}, {1100, 900, 36}, Concrete);
        // Support piers down into slope
        for (double Ox : {-460.0, 460.0})
            for (double Oy : {-360.0, 360.0})
                SpawnBox(World, Cube, {Cx + Ox, Cy + Oy, DeckZ - 260.0}, {65, 65, 520}, Steel);
        // Perimeter parapet rails + overhead frame looking south toward Lab 01
        SpawnBox(World, Cube, {Cx, Cy + 430, DeckZ + 68}, {1100, 24, 100}, Steel);
        SpawnBox(World, Cube, {Cx - 538, Cy, DeckZ + 68}, {24, 900, 100}, Steel);
        SpawnBox(World, Cube, {Cx + 538, Cy, DeckZ + 68}, {24, 900, 100}, Steel);
        SpawnBox(World, Cube, {Cx, Cy + 360, DeckZ + 380}, {900, 36, 40}, Steel);
        SpawnBox(World, Cube, {Cx - 430, Cy + 360, DeckZ + 200}, {36, 36, 360}, Steel);
        SpawnBox(World, Cube, {Cx + 430, Cy + 360, DeckZ + 200}, {36, 36, 360}, Steel);
        // South approach ramp
        SpawnBox(World, Cube, {Cx, Cy - 690, DeckZ - 60}, {340, 560, 28}, Concrete, true, FRotator(0, 0, -12.0));
        SpawnLabel(World, {Cx, Cy + 335, DeckZ + 305}, {0, -90, 0}, TEXT("OBSERVATION RIDGE"), 22.f);
    }

    // 6. Landmark 3: SOUTH FIELD STATION 02 (-3600, -7200)
    {
        const double Cx = -3600.0, Cy = -7200.0;
        const double BaseZ = SampleTerrainHeightCm(Cx, Cy);
        SpawnBox(World, Cube, {Cx, Cy, BaseZ - 30.0}, {1000, 800, 140}, Concrete);
        for (int32 Rib = -2; Rib <= 2; ++Rib)
        {
            const double Rx = Cx + Rib * 200.0;
            SpawnBox(World, Cube, {Rx, Cy - 340, BaseZ + 220}, {32, 40, 440}, Steel);
            SpawnBox(World, Cube, {Rx, Cy + 340, BaseZ + 220}, {32, 40, 440}, Steel);
            SpawnBox(World, Cube, {Rx, Cy, BaseZ + 430}, {32, 720, 36}, Steel);
        }
        SpawnBox(World, Cube, {Cx, Cy, BaseZ + 82}, {260, 110, 16}, Wood);
        SpawnBox(World, Cube, {Cx - 420, Cy, BaseZ + 560}, {28, 28, 1120}, Steel);
        SpawnLabel(World, {Cx, Cy + 315, BaseZ + 350}, {0, 90, 0}, TEXT("FIELD STATION 02"), 20.f);
    }

    // 7. Distant Horizon Megastructure Pylons (8 monumental architectural spires around R = 148 m)
    for (int32 Index = 0; Index < 8; ++Index)
    {
        const double Angle = (Index * 2.0 * PI) / 8.0 + 0.28;
        const double Px = 14800.0 * FMath::Cos(Angle);
        const double Py = 14800.0 * FMath::Sin(Angle);
        const double Gz = SampleTerrainHeightCm(Px, Py);
        const double Height = 3600.0 + (Index % 3) * 950.0;
        const double YawDeg = FMath::RadiansToDegrees(Angle) + 90.0;
        SpawnBox(World, Cube, {Px, Py, Gz + Height * 0.42}, {320, 140, Height}, Stone, true, FRotator(0, YawDeg, 0));
        // Crossbar lintel on every second pylon for megastructure silhouette
        if (Index % 2 == 0)
        {
            SpawnBox(World, Cube, {Px, Py, Gz + Height * 0.78}, {960, 110, 140}, Steel, true, FRotator(0, YawDeg, 0));
        }
    }
}
} // namespace GenesisOpenWorld
