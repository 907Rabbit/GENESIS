#pragma once

#include "CoreMinimal.h"

class UWorld;
class UStaticMesh;
class UMaterialInterface;

namespace GenesisOpenWorld
{
    /** Deterministic graphite basin heightfield in Unreal centimetres (100 cm = 1 m). */
    double SampleTerrainHeightCm(double X, double Y);

    /** Returns true when LocationCm lies outside the Laboratory 01 interior footprint. */
    bool IsOutdoors(const FVector& LocationCm);

    /** Returns the named open-world region or laboratory containing LocationCm. */
    FString GetRegionName(const FVector& LocationCm);

    /** Returns a compact nearest-landmark distance and cardinal bearing string. */
    FString GetNearestLandmarkText(const FVector& LocationCm);

    /** Spawns chunked procedural terrain, vaulted portal exterior, fog, and connected landmarks. */
    void BuildOpenWorld(
        UWorld* World,
        UStaticMesh* Cube,
        UMaterialInterface* Concrete,
        UMaterialInterface* Steel,
        UMaterialInterface* Wood,
        UMaterialInterface* Stone);
}
